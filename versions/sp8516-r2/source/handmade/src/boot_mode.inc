#define MODE_COOKIE_MAGIC 0xA64Du
#define MODE_COOKIE_MAGIC_INVERSE ((uint16_t)~MODE_COOKIE_MAGIC)
#define MODE_COOKIE_CRC_POLY 0x07u

/* 0x0BF0..0x0BF7 is outside the compiler XSEG (currently ending at 0x0BE7)
 * and inside the 0x0B60..0x0BFF retained low-CM window already used by the
 * USB4 branch.  The build tests enforce both facts. */
volatile __xdata __at(MODE_COOKIE_XDATA_ADDRESS) mode_cookie_t mode_cookie;
typedef struct {
  uint8_t persona;
  uint8_t reset_reason;
  uint8_t generation;
} boot_runtime_state_t;
volatile __xdata __at(0x0BF8) boot_runtime_state_t boot_runtime_state;

static uint8_t cookie_crc_byte(uint8_t crc, uint8_t value) {
  uint8_t bit;
  crc ^= value;
  for (bit = 0; bit < 8; bit++)
    crc = (uint8_t)((crc & 0x80u) ? ((crc << 1) ^ MODE_COOKIE_CRC_POLY) : (crc << 1));
  return crc;
}

static uint8_t cookie_crc(uint8_t requested_mode, uint8_t reset_reason,
                          uint8_t generation) {
  uint8_t crc = 0;
  crc = cookie_crc_byte(crc, (uint8_t)MODE_COOKIE_MAGIC);
  crc = cookie_crc_byte(crc, (uint8_t)(MODE_COOKIE_MAGIC >> 8));
  crc = cookie_crc_byte(crc, requested_mode);
  crc = cookie_crc_byte(crc, reset_reason);
  crc = cookie_crc_byte(crc, (uint8_t)MODE_COOKIE_MAGIC_INVERSE);
  crc = cookie_crc_byte(crc, (uint8_t)(MODE_COOKIE_MAGIC_INVERSE >> 8));
  crc = cookie_crc_byte(crc, generation);
  return crc;
}

bool boot_mode_cookie_valid(void) {
  if (mode_cookie.magic != MODE_COOKIE_MAGIC ||
      mode_cookie.magic_inverse != MODE_COOKIE_MAGIC_INVERSE)
    return false;
  if (mode_cookie.requested_mode != BOOT_PERSONA_RAW ||
      mode_cookie.reset_reason != RESET_REASON_NATIVE_PROBE_TIMEOUT ||
      mode_cookie.generation == 0)
    return false;
  return mode_cookie.crc8 == cookie_crc(mode_cookie.requested_mode,
                                         mode_cookie.reset_reason,
                                         mode_cookie.generation);
}

void boot_mode_clear_cookie(void) {
  mode_cookie.magic = 0;
  mode_cookie.requested_mode = 0;
  mode_cookie.reset_reason = 0;
  mode_cookie.magic_inverse = 0;
  mode_cookie.crc8 = 0;
  mode_cookie.generation = 0;
}

boot_persona_t boot_mode_consume_cookie(void) {
  bool valid = boot_mode_cookie_valid();
  boot_runtime_state.persona = valid ? BOOT_PERSONA_RAW : BOOT_PERSONA_SUPERVISOR;
  boot_runtime_state.reset_reason = valid ? mode_cookie.reset_reason : RESET_REASON_POWER_ON;
  boot_runtime_state.generation = valid ? mode_cookie.generation : 0;
  boot_mode_clear_cookie();
  return (boot_persona_t)boot_runtime_state.persona;
}

#ifndef RECOVERY_RAW_ONLY
void boot_mode_request_raw_once(reset_reason_t reason) {
  uint8_t generation = (uint8_t)(boot_runtime_state.generation + 1u);
  if (generation == 0) generation = 1;
  if (reason != RESET_REASON_NATIVE_PROBE_TIMEOUT) {
    boot_mode_clear_cookie();
    return;
  }

  /* Invalidate first.  A reset or power loss before the final magic write can
   * only produce an invalid cookie and therefore returns to the supervisor. */
  mode_cookie.magic = 0;
  mode_cookie.requested_mode = BOOT_PERSONA_RAW;
  mode_cookie.reset_reason = reason;
  mode_cookie.magic_inverse = MODE_COOKIE_MAGIC_INVERSE;
  mode_cookie.generation = generation;
  mode_cookie.crc8 = cookie_crc(mode_cookie.requested_mode,
                                mode_cookie.reset_reason,
                                mode_cookie.generation);
  mode_cookie.magic = MODE_COOKIE_MAGIC;
}
#endif

reset_reason_t boot_mode_last_reason(void) { return (reset_reason_t)boot_runtime_state.reset_reason; }
uint8_t boot_mode_last_generation(void) { return boot_runtime_state.generation; }
boot_persona_t boot_mode_current_persona(void) { return (boot_persona_t)boot_runtime_state.persona; }

#ifndef RECOVERY_RAW_ONLY
void boot_mode_commit_native(void) {
  if (boot_runtime_state.persona == BOOT_PERSONA_SUPERVISOR)
    boot_runtime_state.persona = BOOT_PERSONA_NATIVE;
}
#endif

#ifdef NATIVE_ONLY_DIAGNOSTIC
void boot_mode_force_native_diagnostic(void) {
  /* Bench-only override: a recovery bootstub defaults to a RAW handoff before
   * this compile-time seam runs.  Do not weaken the production
   * Supervisor->Native transition; replace ownership only in this diagnostic
   * build and leave generation zero for the current attachment epoch. */
  boot_runtime_state.persona = BOOT_PERSONA_NATIVE;
  boot_runtime_state.reset_reason = RESET_REASON_NATIVE_DIAGNOSTIC;
  boot_runtime_state.generation = 0;
}
#endif

#ifdef RECOVERY_USERFW
void boot_mode_commit_raw_handoff(void) {
  boot_runtime_state.persona = BOOT_PERSONA_RAW;
  boot_runtime_state.reset_reason = RESET_REASON_BOOTSTUB_FORCED_RAW;
  boot_runtime_state.generation = 0;
}
#endif
