#ifndef FACTORY_FRONT_HANDOFF_H
#define FACTORY_FRONT_HANDOFF_H

#include "types.h"

/* Retained across CC31 CPU reset.  Factory 251209 contains no direct DPTR
 * reference into 0x5ff0..0x5fff; the existing recovery design already
 * reserves the same window for one-shot handoff state. */
#define FACTORY_FRONT_STATE_ADDRESS       0x5FF0u
#define FACTORY_FRONT_CANDIDATE_ADDRESS   0x5FFCu
#define FACTORY_FRONT_MAGIC               0x31524646UL  /* "FFR1" */
#define FACTORY_FRONT_TAG                 0xA5u
#define FACTORY_FRONT_TAG_INVERSE         0x5Au
#define FACTORY_FRONT_CANDIDATE_MAGIC     0xB0070003UL

typedef enum {
  FACTORY_FRONT_STAGE_MARKED = 0x10,
  FACTORY_FRONT_STAGE_REQUEST = 0x11,
  FACTORY_FRONT_STAGE_VALIDATING = 0x22,
  FACTORY_FRONT_STAGE_PREPARED = 0x23,
  FACTORY_FRONT_STAGE_COPYING_RAW = 0x24,
  FACTORY_FRONT_STAGE_RAW_READY = 0x25,
  FACTORY_FRONT_STAGE_RAW_ACTIVE = 0x33,
  FACTORY_FRONT_STAGE_RAW_TO_FACTORY = 0x44,
  FACTORY_FRONT_STAGE_RESTORING_FACTORY = 0x55,
  FACTORY_FRONT_STAGE_FACTORY_PENDING = 0x66,
  FACTORY_FRONT_STAGE_FAILBACK_LATCH = 0x77,
} factory_front_stage_t;

#ifdef __SDCC
typedef uint32_t factory_front_magic_t;
#else
/* The project-local uint32_t is unsigned long for 8051; unsigned long is
 * 64-bit on LP64 host compilers used by the contract harness. */
typedef unsigned int factory_front_magic_t;
#endif

typedef struct factory_front_state {
  factory_front_magic_t magic;
  uint8_t stage;
  uint8_t stage_inverse;
  uint8_t tag;
  uint8_t tag_inverse;
} factory_front_state_t;

_Static_assert(sizeof(factory_front_state_t) == 8,
               "factory-front state must be eight bytes");

#ifndef FACTORY_FRONT_STATE
#define FACTORY_FRONT_STATE \
  (*(__xdata volatile factory_front_state_t *)FACTORY_FRONT_STATE_ADDRESS)
#endif
#ifndef FACTORY_FRONT_CANDIDATE
#define FACTORY_FRONT_CANDIDATE \
  (*(__xdata volatile uint32_t *)FACTORY_FRONT_CANDIDATE_ADDRESS)
#endif

static bool factory_front_state_valid(void) {
  return FACTORY_FRONT_STATE.magic == FACTORY_FRONT_MAGIC &&
         FACTORY_FRONT_STATE.stage_inverse ==
           (uint8_t)~FACTORY_FRONT_STATE.stage &&
         FACTORY_FRONT_STATE.tag == FACTORY_FRONT_TAG &&
         FACTORY_FRONT_STATE.tag_inverse == FACTORY_FRONT_TAG_INVERSE;
}

/* Torn-write-safe within the limits of retained XDATA: invalidate magic,
 * publish the checked payload, then commit magic last. */
static void factory_front_state_commit(factory_front_stage_t stage) {
  FACTORY_FRONT_STATE.magic = 0;
  FACTORY_FRONT_STATE.stage = (uint8_t)stage;
  FACTORY_FRONT_STATE.stage_inverse = (uint8_t)~stage;
  FACTORY_FRONT_STATE.tag = FACTORY_FRONT_TAG;
  FACTORY_FRONT_STATE.tag_inverse = FACTORY_FRONT_TAG_INVERSE;
  FACTORY_FRONT_STATE.magic = FACTORY_FRONT_MAGIC;
}

static void factory_front_state_clear(void) {
  FACTORY_FRONT_STATE.magic = 0;
  FACTORY_FRONT_STATE.stage = 0;
  FACTORY_FRONT_STATE.stage_inverse = 0;
  FACTORY_FRONT_STATE.tag = 0;
  FACTORY_FRONT_STATE.tag_inverse = 0;
}

#ifdef FACTORY_FRONT_CHAINLOAD_RAW
static void factory_front_request_factory_after_detach(void) {
  FACTORY_FRONT_CANDIDATE = 0;
  factory_front_state_commit(FACTORY_FRONT_STAGE_RAW_TO_FACTORY);
}
#endif

#endif /* FACTORY_FRONT_HANDOFF_H */
