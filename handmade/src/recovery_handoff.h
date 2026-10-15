#ifndef RECOVERY_HANDOFF_H
#define RECOVERY_HANDOFF_H

#include "types.h"

#define RECOVERY_HANDOFF_MODE_COOKIE_ADDRESS 0x5FFCu
#define RECOVERY_HANDOFF_MODE_USB3_MAGIC 0xB0070003UL
#define RECOVERY_HANDOFF_MODE_USB4_MAGIC 0xB0070004UL
#ifdef RECOVERY_DUAL_PERSONA
#define RECOVERY_HANDOFF_RAW_ONCE_ADDRESS 0x5FF0u
#define RECOVERY_HANDOFF_RAW_ONCE_MAGIC 0x31574152UL  /* "RAW1" */
#define recovery_handoff_request_raw_fast_boot() do { \
  *(volatile __xdata uint32_t *)RECOVERY_HANDOFF_RAW_ONCE_ADDRESS = \
    RECOVERY_HANDOFF_RAW_ONCE_MAGIC; \
  *(volatile __xdata uint32_t *)RECOVERY_HANDOFF_MODE_COOKIE_ADDRESS = \
    RECOVERY_HANDOFF_MODE_USB3_MAGIC; \
} while (0)
#define recovery_handoff_request_supervisor_fast_boot() do { \
  *(volatile __xdata uint32_t *)RECOVERY_HANDOFF_RAW_ONCE_ADDRESS = 0; \
  *(volatile __xdata uint32_t *)RECOVERY_HANDOFF_MODE_COOKIE_ADDRESS = \
    RECOVERY_HANDOFF_MODE_USB4_MAGIC; \
} while (0)
#else
#define recovery_handoff_request_raw_fast_boot() do { \
  *(volatile __xdata uint32_t *)RECOVERY_HANDOFF_MODE_COOKIE_ADDRESS = \
    RECOVERY_HANDOFF_MODE_USB3_MAGIC; \
} while (0)
#endif

boot_persona_t recovery_handoff_take_persona(void);
void recovery_handoff_prepare_raw_power_domain(void);
#ifndef RECOVERY_RAW_ONLY
void recovery_handoff_prepare_native_power_domain(void);
#else
void recovery_handoff_hold_unsupported_mode(void);
#endif
void recovery_handoff_reattach_usb(void);

#endif /* RECOVERY_HANDOFF_H */
