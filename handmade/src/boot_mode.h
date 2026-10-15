#ifndef BOOT_MODE_H
#define BOOT_MODE_H

#include "types.h"

/* A persona owns the USB/PCIe data plane for one physical attachment epoch. */
typedef enum {
  BOOT_PERSONA_SUPERVISOR = 0,
  BOOT_PERSONA_RAW = 1,
  BOOT_PERSONA_NATIVE = 2,
} boot_persona_t;
_Static_assert(sizeof(boot_persona_t) == 1, "boot_persona_t must be one byte");

typedef enum {
  RESET_REASON_POWER_ON = 0,
  RESET_REASON_NATIVE_PROBE_TIMEOUT = 1,
  RESET_REASON_PHYSICAL_DETACH = 2,
  RESET_REASON_NATIVE_RECOVERY_FAILED = 3,
  RESET_REASON_RAW_RECOVERY_FAILED = 4,
  RESET_REASON_BOOTSTUB_FORCED_RAW = 5,
  RESET_REASON_NATIVE_DIAGNOSTIC = 6,
} reset_reason_t;
_Static_assert(sizeof(reset_reason_t) == 1, "reset_reason_t must be one byte");

typedef struct {
  uint16_t magic;
  uint8_t requested_mode;
  uint8_t reset_reason;
  uint16_t magic_inverse;
  uint8_t crc8;
  uint8_t generation;
} mode_cookie_t;
_Static_assert(sizeof(mode_cookie_t) == 8, "mode_cookie_t must be eight bytes");

#define MODE_COOKIE_XDATA_ADDRESS 0x0BF0u

/* Consume at the earliest point in main. The cookie is always cleared before
 * the function returns, including malformed or stale values. */
boot_persona_t boot_mode_consume_cookie(void);

/* Request exactly one RAW boot after the native-probe timeout.  The commit is
 * torn-write safe: magic is cleared first and written last. */
#ifndef RECOVERY_RAW_ONLY
void boot_mode_request_raw_once(reset_reason_t reason);
#endif

void boot_mode_clear_cookie(void);
bool boot_mode_cookie_valid(void);
reset_reason_t boot_mode_last_reason(void);
uint8_t boot_mode_last_generation(void);
boot_persona_t boot_mode_current_persona(void);
#ifndef RECOVERY_RAW_ONLY
void boot_mode_commit_native(void);
#endif
#ifdef NATIVE_ONLY_DIAGNOSTIC
void boot_mode_force_native_diagnostic(void);
#endif
#ifdef RECOVERY_USERFW
void boot_mode_commit_raw_handoff(void);
#endif

#endif /* BOOT_MODE_H */
