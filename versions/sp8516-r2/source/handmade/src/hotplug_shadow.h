#ifndef HOTPLUG_SHADOW_H
#define HOTPLUG_SHADOW_H

#include "types.h"

#define HOTPLUG_SHADOW_SCRATCH_ADDRESS 0x5D50u
#define HOTPLUG_SHADOW_STATE_ADDRESS 0x5D70u
#define HOTPLUG_SHADOW_CORRELATION_MS 128u

typedef enum {
  HOTPLUG_PHASE_DISARMED = 0,
  HOTPLUG_PHASE_ARMED = 1,
  HOTPLUG_PHASE_MODE3_PENDING = 2,
  HOTPLUG_PHASE_SHADOW_CONFIRMED = 3,
} hotplug_phase_t;
_Static_assert(sizeof(hotplug_phase_t) == 1, "hotplug phase must be one byte");

typedef struct {
  uint32_t mode3_since;
  uint32_t last_link_tick;
#ifdef RECOVERY_DUAL_PERSONA
  uint32_t sample_tick;
#endif
  uint8_t phase;
  uint8_t raw_ss_epoch_valid;
  uint8_t link_valid;
} hotplug_shadow_state_t;
#ifdef RECOVERY_DUAL_PERSONA
_Static_assert(sizeof(hotplug_shadow_state_t) == 15,
               "dual hotplug shadow state must be 15 bytes");
#else
_Static_assert(sizeof(hotplug_shadow_state_t) == 11,
               "hotplug shadow state must be 11 bytes");
#endif

typedef struct {
  uint32_t duration;
  uint32_t ab;
  uint32_t ba;
  uint32_t tick;
  uint8_t mode;
} hotplug_shadow_scratch_t;
_Static_assert(sizeof(hotplug_shadow_scratch_t) == 17,
               "hotplug shadow scratch must be 17 bytes");
_Static_assert(HOTPLUG_SHADOW_SCRATCH_ADDRESS + sizeof(hotplug_shadow_scratch_t) <=
                 HOTPLUG_SHADOW_STATE_ADDRESS,
               "hotplug shadow scratch overlaps state");

#define HOTPLUG_SHADOW_REGION_END \
  (HOTPLUG_SHADOW_STATE_ADDRESS + (uint16_t)sizeof(hotplug_shadow_state_t))
_Static_assert(HOTPLUG_SHADOW_REGION_END <= EVENT_TRACE_XDATA_ADDRESS,
               "hotplug shadow overlaps retained trace");

#ifdef RECOVERY_USERFW
static void hotplug_shadow_reset_state(void);
#define hotplug_shadow_init() hotplug_shadow_reset_state()
void hotplug_shadow_poll(void);
void hotplug_shadow_latch_link_loss(void);
#else
#define hotplug_shadow_init() do { } while (0)
#define hotplug_shadow_poll() do { } while (0)
#define hotplug_shadow_latch_link_loss() do { } while (0)
#endif

#endif /* HOTPLUG_SHADOW_H */
