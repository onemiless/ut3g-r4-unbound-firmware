#ifndef ATTACH_SUPERVISOR_H
#define ATTACH_SUPERVISOR_H

#include "types.h"

typedef enum {
  ATTACH_DECISION_PROBE = 0,
  ATTACH_DECISION_NATIVE = 1,
  ATTACH_DECISION_RAW_RESET = 2,
} attach_decision_t;
_Static_assert(sizeof(attach_decision_t) == 1, "attach_decision_t must be one byte");

#define ATTACH_SUPERVISOR_XDATA_ADDRESS 0x0BFBu
#define ATTACH_NATIVE_PROBE_TICK_LIMIT 12u

void attach_supervisor_init(void);
attach_decision_t attach_supervisor_observe(bool usb_mode_entered);
uint8_t attach_supervisor_probe_ticks(void);
attach_decision_t attach_supervisor_last_decision(void);

#endif /* ATTACH_SUPERVISOR_H */
