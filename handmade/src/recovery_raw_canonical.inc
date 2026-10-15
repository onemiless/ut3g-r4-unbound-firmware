/* Minimal RAW-only extraction of the silicon-proven recovery handoff leaves.
 * Keep the register ordering aligned with boot_phy_* and
 * u4lb_pcie_set_link_width() without linking the Native PD/SB/USB4 runtime. */

static uint8_t recovery_raw_p1_read(uint16_t off) {
  uint8_t value;
  DPX = 0x01;
  value = XDATA_REG8V(off);
  DPX = 0x00;
  return value;
}

static void recovery_raw_p1_write(uint16_t off, uint8_t value) {
  DPX = 0x01;
  XDATA_REG8V(off) = value;
  DPX = 0x00;
}

static void recovery_raw_phy_cc11_ack(void) {
  REG_TIMER0_CSR = TIMER_CSR_CLEAR;
  REG_TIMER0_CSR = TIMER_CSR_EXPIRED;
}

static void recovery_raw_phy_cc10_cmd_wait(uint8_t subcmd, uint8_t cc12, uint8_t cc13) {
  recovery_raw_phy_cc11_ack();
  REG_TIMER0_DIV = (REG_TIMER0_DIV & 0xF8) | (subcmd & 0x07);
  REG_TIMER0_THRESHOLD_HI = cc12;
  REG_TIMER0_THRESHOLD_LO = cc13;
  REG_TIMER0_CSR = TIMER_CSR_ENABLE;
  while (!(REG_TIMER0_CSR & TIMER_CSR_EXPIRED)) { }
  REG_TIMER0_CSR = TIMER_CSR_EXPIRED;
}

static void recovery_raw_pcie_lane_slot_mask(uint8_t newmask) {
  uint8_t i;
  uint8_t slot;
  for (i = 0; i < 4; i++) {
    slot = recovery_raw_p1_read(P1_PCIE_LANE_SLOT(i)) & 0x7F;
    recovery_raw_p1_write(
      P1_PCIE_LANE_SLOT(i),
      (uint8_t)(((newmask & (1u << i)) ? 0x80 : 0x00) | slot));
  }
}

static void recovery_raw_pcie_lane_ramp(uint8_t target) {
  __xdata uint8_t curmask = (uint8_t)(REG_PCIE_LINK_STATE & 0x0F);
  __xdata uint8_t roundbit = 0x01;
  __xdata uint8_t round = 0;
  do {
    __xdata uint8_t newmask;
    if (target < 0x0F) {
      if (curmask == target) return;
      newmask = (uint8_t)((uint8_t)(target | (uint8_t)(roundbit ^ 0x0F)) & curmask);
    } else {
      if (curmask == 0x0F) return;
      newmask = (uint8_t)(roundbit | curmask);
    }
    curmask = newmask;
    REG_PCIE_LINK_STATE = (uint8_t)(newmask | (uint8_t)(REG_PCIE_LINK_STATE & 0xF0));
    recovery_raw_pcie_lane_slot_mask(newmask);
    recovery_raw_phy_cc10_cmd_wait(2, 0, 0xC7);
    roundbit = (uint8_t)(roundbit << 1);
    round++;
  } while (round < 4);
}

static void recovery_raw_pcie_set_link_width(uint8_t mask) {
  __xdata uint8_t saved_b402_1 = (uint8_t)(REG_PCIE_CTRL_B402 & 0x02);
  REG_PCIE_CTRL_B402 = (uint8_t)(REG_PCIE_CTRL_B402 & 0xFD);
  recovery_raw_pcie_lane_ramp(mask);
  if (mask != 0x0F) {
    REG_PCIE_TUNNEL_CTRL = (uint8_t)((REG_PCIE_TUNNEL_CTRL & 0xFE) | 0x01);
    REG_PCIE_TUNNEL_CTRL = (uint8_t)(REG_PCIE_TUNNEL_CTRL & 0xFE);
  }
  if (saved_b402_1 != 0)
    REG_PCIE_CTRL_B402 = (uint8_t)((REG_PCIE_CTRL_B402 & 0xFD) | 0x02);
  REG_PCIE_LANE_CONFIG =
    (uint8_t)((REG_PCIE_LANE_CONFIG & 0xF0) | (uint8_t)(mask & 0x0E));
  REG_PCIE_LANE_CONFIG = (uint8_t)(
    (REG_PCIE_LANE_CONFIG & 0x0F) |
    (uint8_t)(((uint8_t)(REG_PCIE_LINK_PARAM_B404 & 0x0F) ^ 0x0F) << 4));
}

static void recovery_raw_canonicalize_usb3(void) {
  usb_pipe_engine_init();
  REG_CPU_MODE = CPU_MODE_USB3;
  REG_CPU_MODE_NEXT &= 0x1F;
  REG_CPU_CTRL_CA81 &= (uint8_t)~0x01;

  /* boot_phy_set_link_mode(0) */
  REG_PHY_LINK_CTRL = 0x00;

  /* boot_phy_lane_power(0x0F) */
  REG_POWER_CTRL_B432 = (REG_POWER_CTRL_B432 & 0xF8) | 0x07;
  REG_PCIE_LINK_PARAM_B404 =
    (REG_PCIE_LINK_PARAM_B404 & 0xF0) | 0x0F;

  /* boot_phy_set_lane_width(0x0F) */
  REG_PCIE_LINK_STATE = 0x0F;
  REG_PCIE_LANE_CONFIG = (REG_PCIE_LANE_CONFIG & 0xF0) | 0x0F;

  recovery_raw_pcie_set_link_width(PCIE_LINK_WIDTH_x2);
}
