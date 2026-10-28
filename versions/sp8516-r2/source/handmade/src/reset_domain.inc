static void reset_domain_quiesce(void) {
  IE &= (uint8_t)~IE_EA;
#ifdef RECOVERY_RAW_ONLY
  raw_runtime_quiesce();
#else
  if (boot_mode_current_persona() == BOOT_PERSONA_RAW) raw_runtime_quiesce();
  else native_runtime_quiesce();
#endif
  /* Reset Domain is the only cross-persona owner of the final hard stop. */
  REG_PCIE_PERST_CTRL = PCIE_PERST_ASSERT;
  REG_TUNNEL_LINK_STATE = 0x00;
  REG_PHY_TIMER_CTRL_E764 = 0x00;
  REG_PCIE_LANE_CTRL_C659 &= (uint8_t)~0x01;
  REG_HDDPC_CTRL &= (uint8_t)~0x20;
}

#ifdef RECOVERY_USERFW
void reset_domain_hold_physical_detach(void) {
  reset_domain_quiesce();
  led_set_rgb(true, false, false);
}
#endif

#ifndef RECOVERY_RAW_ONLY
void reset_domain_restart_raw_after_native_timeout(void) {
  uart_puts("[Reset RAW timeout]\n");
  event_trace_record_reset(RESET_REASON_NATIVE_PROBE_TIMEOUT);
#ifdef RECOVERY_DUAL_PERSONA
  native_failure_journal_capture_once();
#endif
  reset_domain_quiesce();
#ifdef RECOVERY_DUAL_PERSONA
  recovery_handoff_request_raw_fast_boot();
#endif
  boot_mode_request_raw_once(RESET_REASON_NATIVE_PROBE_TIMEOUT);
  REG_CPU_RESET = CPU_RESET_TRIGGER;
  while (1) { }
}
#endif

void reset_domain_restart_supervisor(reset_reason_t reason) {
  uart_puts("[Reset supervisor]\n");
  event_trace_record_reset(reason);
  reset_domain_quiesce();
#ifdef RECOVERY_USERFW
  if (reason == RESET_REASON_PHYSICAL_DETACH) {
#ifdef FACTORY_FRONT_CHAINLOAD_RAW
    factory_front_request_factory_after_detach();
#else
#ifdef RECOVERY_DUAL_PERSONA
    recovery_handoff_request_supervisor_fast_boot();
#else
    recovery_handoff_request_raw_fast_boot();
#endif
#endif
  }
#endif
  boot_mode_clear_cookie();
  REG_CPU_RESET = CPU_RESET_TRIGGER;
  while (1) { }
}
