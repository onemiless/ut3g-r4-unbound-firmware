static volatile __xdata uint32_t *recovery_handoff_cookie(void) {
  return (volatile __xdata uint32_t *)RECOVERY_HANDOFF_MODE_COOKIE_ADDRESS;
}

boot_persona_t recovery_handoff_take_persona(void) {
  uint32_t requested = *recovery_handoff_cookie();
#ifdef RECOVERY_DUAL_PERSONA
  uint32_t raw_once =
    *(volatile __xdata uint32_t *)RECOVERY_HANDOFF_RAW_ONCE_ADDRESS;
  *(volatile __xdata uint32_t *)RECOVERY_HANDOFF_RAW_ONCE_ADDRESS = 0;
#endif
  *recovery_handoff_cookie() = 0;
#ifdef RECOVERY_DUAL_PERSONA
  /* The installed bootstub writes USB3 for both its cold recovery default and
   * an explicit RAW handoff, so the USB3 cookie is not sufficient evidence by
   * itself.  Only a userfw-written RAW1 marker may bypass the Attach
   * Supervisor.  A cold boot or a physical reattach enters Supervisor and
   * lets real PD/Enter_USB/sideband evidence choose Native; USB3 hosts then
   * receive one explicit RAW fallback reset. */
  if (requested == RECOVERY_HANDOFF_MODE_USB3_MAGIC &&
      raw_once == RECOVERY_HANDOFF_RAW_ONCE_MAGIC)
    return BOOT_PERSONA_RAW;
  return BOOT_PERSONA_SUPERVISOR;
#else
  /* The recovery shell defaults fail-safe to RAW. Native must be explicitly
   * selected through the bootstub B6 one-shot request. */
  return requested == RECOVERY_HANDOFF_MODE_USB4_MAGIC ? BOOT_PERSONA_SUPERVISOR : BOOT_PERSONA_RAW;
#endif
}

void recovery_handoff_prepare_raw_power_domain(void) {
  REG_POWER_CTRL_92C6 = 0x05;
  REG_POWER_CTRL_92C7 = 0x00;
  REG_USB_CTRL_9201 &= (uint8_t)~0x03;
  REG_CLOCK_ENABLE |= 0x03;
  REG_USB_CTRL_920C &= (uint8_t)~0x03;
  REG_PHY_LINK_CONFIG_C20C |= 0x40;
  REG_PHY_LINK_CTRL_C208 &= (uint8_t)~0x10;
  REG_POWER_ENABLE |= 0x01;
  REG_PHY_POWER |= 0x04;
  REG_USB_PHY_CONFIG_9241 |= 0xD0;

#ifndef RECOVERY_DIAG_NO_CANONICAL
  /* The recovery shell hands off from an already-running USB controller,
   * unlike a true mask-ROM cold boot. Restore the complete canonical USB3
   * PHY/mode epoch used by the previously silicon-proven b13ad userfw. */
#ifdef RECOVERY_RAW_ONLY
  recovery_raw_canonicalize_usb3();
#else
  usb_pipe_engine_init();
  REG_CPU_MODE = CPU_MODE_USB3;
  REG_CPU_MODE_NEXT &= 0x1F;
  REG_CPU_CTRL_CA81 &= (uint8_t)~0x01;
  boot_phy_set_link_mode(0);
  boot_phy_lane_power(0x0F);
  boot_phy_set_lane_width(0x0F);
  u4lb_pcie_set_link_width(PCIE_LINK_WIDTH_x2);
#endif
#endif
}

#ifndef RECOVERY_RAW_ONLY
void recovery_handoff_prepare_native_power_domain(void) {
  REG_PCIE_PERST_CTRL = PCIE_PERST_ASSERT;
  REG_TUNNEL_LINK_STATE = 0;
  REG_PHY_TIMER_CTRL_E764 = 0;
  REG_PCIE_LANE_CTRL_C659 &= (uint8_t)~0x01;
  REG_HDDPC_CTRL &= (uint8_t)~0x20;
}
#else
void recovery_handoff_hold_unsupported_mode(void) {
  REG_PCIE_PERST_CTRL = PCIE_PERST_ASSERT;
  REG_TUNNEL_LINK_STATE = 0;
  REG_PHY_TIMER_CTRL_E764 = 0;
  REG_PCIE_LANE_CTRL_C659 &= (uint8_t)~0x01;
  REG_HDDPC_CTRL &= (uint8_t)~0x20;
  led_set_rgb(true, false, false);
}
#endif

void recovery_handoff_reattach_usb(void) {
  REG_USB_POWER_CYCLE = 0;
  sleep(25);
  REG_TIMER1_CSR = TIMER_CSR_CLEAR;
  REG_USB_POWER_CYCLE = USB_POWER_CYCLE_TRIGGER;
  sleep(25);
  REG_TIMER1_CSR = TIMER_CSR_CLEAR;
}
