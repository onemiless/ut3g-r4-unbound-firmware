typedef struct {
  uint8_t probe_ticks;
  uint8_t native_committed;
  uint8_t last_decision;
  uint8_t reserved0;
  uint8_t reserved1;
} attach_supervisor_state_t;
_Static_assert(sizeof(attach_supervisor_state_t) == 5,
               "attach_supervisor_state_t must fill 0x0BFB..0x0BFF");

volatile __xdata __at(ATTACH_SUPERVISOR_XDATA_ADDRESS)
  attach_supervisor_state_t attach_supervisor_state;

void attach_supervisor_init(void) {
  attach_supervisor_state.probe_ticks = 0;
  attach_supervisor_state.native_committed = 0;
  attach_supervisor_state.last_decision = ATTACH_DECISION_PROBE;
  attach_supervisor_state.reserved0 = 0;
  attach_supervisor_state.reserved1 = 0;
}

attach_decision_t attach_supervisor_observe(bool usb_mode_entered) {
  attach_decision_t decision = ATTACH_DECISION_PROBE;
#ifdef RECOVERY_DUAL_PERSONA
  bool native_protocol_evidence =
    u4_pd.enter_usb_accepted || u4_pd.connect_route_latch;
#endif
  if (boot_mode_current_persona() != BOOT_PERSONA_SUPERVISOR)
    return decision;

#ifdef RECOVERY_DUAL_PERSONA
  /* USB4 Enter_USB and Thunderbolt SVID 0x8087 Enter Mode are both accepted
   * protocol evidence. Native still requires established sideband. Product
   * strings, VID/PID, speed and history are not evidence. */
  if (native_protocol_evidence && u4_boot.sb_asserted) {
    boot_mode_commit_native();
    attach_supervisor_state.native_committed = 1;
    decision = ATTACH_DECISION_NATIVE;
  } else if (usb_mode_entered && !u4_boot.pd_seen) {
    decision = ATTACH_DECISION_RAW_RESET;
  } else if (u4_boot.pd_seen) {
    /* Every partial-evidence state is bounded. Previously enter_usb=true with
     * sideband=false matched no branch and remained in Probe forever. */
    if (u4_pd.usb3_fallback_flag ||
        attach_supervisor_state.probe_ticks >= ATTACH_NATIVE_PROBE_TICK_LIMIT) {
      decision = ATTACH_DECISION_RAW_RESET;
    } else {
      attach_supervisor_state.probe_ticks++;
    }
  }
#else
  /* Stable non-dual builds retain the prior byte-exact predicate. */
  if (u4_pd.enter_usb_accepted && u4_boot.sb_asserted) {
    boot_mode_commit_native();
    attach_supervisor_state.native_committed = 1;
    decision = ATTACH_DECISION_NATIVE;
  } else if (usb_mode_entered && !u4_boot.pd_seen) {
    decision = ATTACH_DECISION_RAW_RESET;
  } else if (u4_boot.pd_seen && !u4_pd.enter_usb_accepted && !u4_boot.sb_asserted) {
    if (u4_pd.usb3_fallback_flag ||
        attach_supervisor_state.probe_ticks >= ATTACH_NATIVE_PROBE_TICK_LIMIT) {
      decision = ATTACH_DECISION_RAW_RESET;
    } else {
      attach_supervisor_state.probe_ticks++;
    }
  }
#endif
  attach_supervisor_state.last_decision = decision;
  return decision;
}

uint8_t attach_supervisor_probe_ticks(void) { return attach_supervisor_state.probe_ticks; }
attach_decision_t attach_supervisor_last_decision(void) {
  return (attach_decision_t)attach_supervisor_state.last_decision;
}
