#ifndef NATIVE_FAILURE_JOURNAL_H
#define NATIVE_FAILURE_JOURNAL_H

#include "types.h"

/* 0x5FF4..0x5FF7 is retained across CPU reset and does not overlap the
 * installed bootstub's RAW1 (0x5FF0), DFU (0x5FF8) or mode (0x5FFC)
 * cookies. Complete power loss intentionally clears this diagnostic. */
#define NATIVE_FAILURE_JOURNAL_ADDRESS 0x5FF4u
#define NATIVE_FAILURE_JOURNAL_V2_MAGIC 0xD8u
#define NATIVE_STAGE_JOURNAL_MAGIC      0xD9u

#define NATIVE_FAILURE_PD_SEEN       0x01u
#define NATIVE_FAILURE_ENTER_USB     0x02u
#define NATIVE_FAILURE_SIDEBAND      0x04u
#define NATIVE_FAILURE_MODE_ENTERED  0x08u
#define NATIVE_FAILURE_USB3_FALLBACK 0x10u
#define NATIVE_FAILURE_TUNNEL_UP     0x20u
#define NATIVE_FAILURE_CONN_DONE     0x40u
#define NATIVE_FAILURE_TBT_ENTERED   0x80u

typedef struct {
  uint8_t magic;
  uint8_t stage;
  uint8_t flags;
  uint8_t pd_state;
} native_failure_journal_t;
_Static_assert(sizeof(native_failure_journal_t) == 4,
               "native failure journal must be four bytes");

typedef enum {
  NATIVE_STAGE_BOOT                    = 0x10,
  NATIVE_STAGE_STATE_PREPARE_BEGIN     = 0x11,
  NATIVE_STAGE_STATE_PREPARE_DONE      = 0x12,
  NATIVE_STAGE_USB_PIPE_DONE           = 0x13,
  NATIVE_STAGE_USB4_PHY_ARM_DONE       = 0x14,
  NATIVE_STAGE_POLICY_ENABLE_DONE      = 0x15,
  NATIVE_STAGE_USB_REATTACH_BEGIN      = 0x16,
  NATIVE_STAGE_USB_REATTACH_DONE       = 0x17,
  NATIVE_STAGE_RUNTIME_LOOP            = 0x20,
  NATIVE_STAGE_ENTER_USB_ACCEPTED      = 0x30,
  NATIVE_STAGE_TBT_ENTER_MODE_ACCEPTED = 0x31,
  NATIVE_STAGE_CONNECT_U4_BEGIN        = 0x32,
  NATIVE_STAGE_SB_ASSERT_BEGIN         = 0x33,
  NATIVE_STAGE_SB_ASSERT_DONE          = 0x34,
  NATIVE_STAGE_NATIVE_COMMITTED        = 0x35,
  NATIVE_STAGE_RXPLL_BEGIN             = 0x36,
  NATIVE_STAGE_RXPLL_DONE              = 0x37,
  NATIVE_STAGE_CONNECTION_DONE         = 0x40,
  NATIVE_STAGE_TUNNEL_UP               = 0x41,
  NATIVE_STAGE_RAW_RESET               = 0x50,
} native_stage_t;

#ifdef RECOVERY_DUAL_PERSONA
extern volatile __xdata __at(NATIVE_FAILURE_JOURNAL_ADDRESS)
  native_failure_journal_t native_failure_journal;
void native_failure_journal_begin(void);
void native_failure_journal_checkpoint(native_stage_t stage);
void native_failure_journal_capture_once(void);
#else
#define native_failure_journal_begin() do { } while (0)
#define native_failure_journal_checkpoint(stage) do { (void)(stage); } while (0)
#define native_failure_journal_capture_once() do { } while (0)
#endif

#endif /* NATIVE_FAILURE_JOURNAL_H */
