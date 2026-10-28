void native_runtime_start_probe(void) {
  native_failure_journal_checkpoint(NATIVE_STAGE_STATE_PREPARE_BEGIN);
  usb4_state_prepare();
  native_failure_journal_checkpoint(NATIVE_STAGE_STATE_PREPARE_DONE);
  usb_pipe_engine_init();
  native_failure_journal_checkpoint(NATIVE_STAGE_USB_PIPE_DONE);
  usb4_phy_arm();
  native_failure_journal_checkpoint(NATIVE_STAGE_USB4_PHY_ARM_DONE);
  usb4_policy_enable();
  native_failure_journal_checkpoint(NATIVE_STAGE_POLICY_ENABLE_DONE);
  REG_USB_INT_MASK_9090 &= 0x7F;
}

static void native_link_event(void) {
  if (REG_BUF_CFG_9302 & 0x04) {
    REG_BUF_CFG_9302 = 0x04;
    u4c_lane_reinit_gate(1);
  }
  {
    uint8_t ep = REG_BUF_CFG_9300;
    REG_BUF_CFG_9300 = ep;
  }
}

static void native_bus_reset(void) {
  uint8_t link_event = REG_USB_PHY_CTRL_91D1;
  if (link_event & USB_91D1_FLAG) {
    REG_USB_PHY_CTRL_91D1 = USB_91D1_FLAG;
    u4c_lane_reinit_gate(0);
  } else {
    REG_USB_PHY_CTRL_91D1 = link_event;
  }
}

static void supervisor_reject_control(void) {
  if (REG_USB_CTRL_PHASE & USB_CTRL_PHASE_SETUP) {
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_SETUP;
    REG_USB_DMA_TRIGGER = USB_DMA_STALL;
  }
}

static void native_runtime_control(void) {
  uint8_t phase = REG_USB_CTRL_PHASE;
  if (phase & USB_CTRL_PHASE_SETUP) {
    uint8_t bm_req, request, value_lo, value_hi;
    uint16_t length;
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_SETUP;
    bm_req = REG_USB_SETUP_BMREQ;
    request = REG_USB_SETUP_BREQ;
    value_lo = REG_USB_SETUP_WVAL_L;
    value_hi = REG_USB_SETUP_WVAL_H;
    length = ((uint16_t)REG_USB_SETUP_WLEN_H << 8) | REG_USB_SETUP_WLEN_L;

    if ((bm_req & 0x60u) == USB_SETUP_TYPE_VENDOR) {
      REG_USB_DMA_TRIGGER = USB_DMA_STALL;
    } else if (bm_req == USB_SETUP_DIR_HOST_TO_DEV && request == USB_REQ_SET_ADDRESS) {
      usb_handle_set_address(value_lo);
    } else if (bm_req == USB_SETUP_DIR_DEV_TO_HOST && request == USB_REQ_GET_DESCRIPTOR) {
      usb_handle_get_descriptor(is_usb2, false, value_hi, value_lo, length);
    } else if ((bm_req == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_RECIP_DEVICE) ||
                bm_req == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_RECIP_INTERFACE) ||
                bm_req == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_RECIP_ENDPOINT)) &&
               request == USB_REQ_GET_STATUS && value_lo == 0 && value_hi == 0 &&
               length == 2) {
      DESC_BUF[0] = (bm_req == USB_SETUP_DIR_DEV_TO_HOST) ? 0x01 : 0x00;
      DESC_BUF[1] = 0;
      usb_send_data(2);
    } else if ((bm_req == USB_SETUP_DIR_HOST_TO_DEV &&
                request == USB_REQ_SET_CONFIGURATION) ||
               (bm_req == (USB_SETUP_DIR_HOST_TO_DEV | USB_SETUP_RECIP_INTERFACE) &&
                request == USB_REQ_SET_INTERFACE)) {
      usb_send_zlp();
    } else {
      REG_USB_DMA_TRIGGER = USB_DMA_STALL;
    }
  } else if (phase & USB_CTRL_PHASE_STAT_OUT) {
    REG_USB_DMA_TRIGGER = USB_DMA_RECV;
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_STAT_OUT;
  } else if (phase & (USB_CTRL_PHASE_DATA_IN | USB_CTRL_PHASE_STAT_IN)) {
    if (phase & USB_CTRL_PHASE_STAT_IN)
      REG_USB_DMA_TRIGGER = USB_DMA_STATUS_COMPLETE;
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_DATA_IN | USB_CTRL_PHASE_STAT_IN;
  } else if (phase & USB_CTRL_PHASE_DATA_OUT) {
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_DATA_OUT;
  } else {
    REG_USB_DMA_TRIGGER = USB_DMA_STALL;
  }
}

void native_runtime_quiesce(void) {
  REG_USB_INT_MASK_9090 &= 0x7F;
  REG_PHY_LINK_CTRL = 0;
  u4_cfg.mode_flag = 0;
}

void supervisor_usb_irq(uint8_t periph_status) {
  if (periph_status & USB_PERIPH_BUS_RESET) native_bus_reset();
  else if (periph_status & USB_PERIPH_LINK_EVENT) native_link_event();
  else if (periph_status & USB_PERIPH_ALT_LINK) {
    uint8_t status = REG_BUF_CFG_9301;
    REG_BUF_CFG_9301 = status;
  } else if (periph_status & USB_PERIPH_EP_COMPLETE) {
    uint8_t ep = REG_USB_EP_READY;
    REG_USB_EP_READY = ep;
  } else if (periph_status & USB_PERIPH_CONTROL) supervisor_reject_control();
  else if (periph_status & (USB_PERIPH_BULK_DATA | USB_PERIPH_CBW_RECEIVED))
    reset_domain_restart_supervisor(RESET_REASON_NATIVE_RECOVERY_FAILED);
}

void native_runtime_usb_irq(uint8_t periph_status) {
  if (periph_status & USB_PERIPH_BUS_RESET) native_bus_reset();
  else if (periph_status & USB_PERIPH_LINK_EVENT) native_link_event();
  else if (periph_status & USB_PERIPH_ALT_LINK) {
    uint8_t status = REG_BUF_CFG_9301;
    REG_BUF_CFG_9301 = status;
  } else if (periph_status & USB_PERIPH_EP_COMPLETE) {
    uint8_t ep = REG_USB_EP_READY;
    REG_USB_EP_READY = ep;
  } else if (periph_status & USB_PERIPH_CONTROL) native_runtime_control();
  else if (periph_status & (USB_PERIPH_BULK_DATA | USB_PERIPH_CBW_RECEIVED))
    reset_domain_restart_supervisor(RESET_REASON_NATIVE_RECOVERY_FAILED);
}

void native_runtime_int1_irq(void) {
  if (REG_INT_SYSTEM & INT_SYSTEM_EVENT) cc_pd_timer_tick();
  if (REG_CPU_EXEC_STATUS_2 & CPU_EXEC_STATUS_2_INT)
    REG_CPU_EXEC_STATUS_2 = CPU_EXEC_STATUS_2_INT;
  if (REG_INT_PCIE_NVME & INT_PCIE_NVME_STATUS) pd_rx_isr();
  usb4_int_demux();
}

void native_runtime_run(void) {
  uint8_t kicks = 0;
  uint8_t usb4_usb_inited = 0;
  native_failure_journal_checkpoint(NATIVE_STAGE_RUNTIME_LOOP);
  while (1) {
    if (IS_USB4()) {
      attach_decision_t attach_decision = attach_supervisor_observe(u4_entered_usb_mode != 0);
      if (attach_decision == ATTACH_DECISION_RAW_RESET) {
        reset_domain_restart_raw_after_native_timeout();
      } else if (attach_decision == ATTACH_DECISION_NATIVE) {
        native_failure_journal_checkpoint(NATIVE_STAGE_NATIVE_COMMITTED);
        uart_puts("[Native committed]\n");
      }
#ifdef RECOVERY_DUAL_PERSONA
      /* The factory TBT path defers connect until after the Enter Mode ACK has
       * left the PD TX engine. The 48f8eae cleanup dropped this consumer,
       * leaving connect_route_latch set but never asserting sideband. */
      if (u4_pd.connect_pending) {
        u4_pd.connect_pending = 0;
        usb4_connect_u4();
      }
#endif
      /* Poll cc_pd_timer_tick from the main loop when PD hasn't connected yet.
       * The 1s DMA timeout arms the USB4 mode entry fallback for USB3-only hosts
       * where PD never arrives.  Once PD is seen, INT1 services cc_pd_timer_tick. */
      if (!u4_boot.pd_seen) {
        CRITICAL_ENTER();
        cc_pd_timer_tick();
        CRITICAL_EXIT();
      }
      /* After the 1s timeout commits USB4 mode on a USB3-only host (where PD
       * never arrives), reinit PCIe/USB for USB3 mode.  Gated on !pd_seen
       * so the USB4 card never enters this path. */
      if (u4_entered_usb_mode && !usb4_usb_inited && !u4_boot.pd_seen) {
        reset_domain_restart_raw_after_native_timeout();
      }
      /* On the USB4 card, after the sideband connection is fully established
       * (sb_asserted), do the RX PLL reset to connect the USB function to
       * the USB4 tunnel (stock fw usb_ss_link_train_engine / rst_rx_pll). */
      if (u4_boot.sb_asserted && !usb4_usb_inited) {
        usb4_usb_inited = 1;
        native_failure_journal_checkpoint(NATIVE_STAGE_RXPLL_BEGIN);
        /* RX PLL reset + PHY link mode switch to USB4 tunnel path.
         * The USB function was already configured at boot by usb_pipe_engine_init.
         * Just need to switch the PHY link to tunnel mode (4) and reset RX PLL. */
        uart_puts("[RstRxpll...]");
        { uint8_t b = REG_PHY_RXPLL_RESET; REG_PHY_RXPLL_RESET = b | 0x04; }
        phy_cc10_cmd_wait(0, 2, 0);
        REG_PHY_RXPLL_RESET = 0;
        phy_cc10_cmd_wait(0, 2, 0);
        uart_puts("[Done]");
        boot_phy_set_link_mode(4);
        REG_POWER_STATUS &= ~0x40;
        uart_puts("[CDRV ok]");
        native_failure_journal_checkpoint(NATIVE_STAGE_RXPLL_DONE);
      }
      if (u4_boot.pd_seen && !u4_pd.enter_usb_accepted && !u4_boot.sb_asserted) {
        /* The Attach Supervisor owns the bounded fallback decision. */
      }
      if (u4_sb.conn_consequence_done) {
        CRITICAL_ENTER();
        if (u4_sb.state != U4FSM_IDLE) {
          uint16_t cur = u4lb_read_lane_width_cnt();
          uint16_t snap = ((uint16_t)u4_sb.walk_throttle_snap_hi << 8) | u4_sb.walk_throttle_snap_lo;  /* 0x076A:0x076B */
          if ((uint16_t)(snap - cur) >= 3) {
            u4lb_fsm_step();
            cur = u4lb_read_lane_width_cnt();
            u4_sb.walk_throttle_snap_hi = (uint8_t)(cur >> 8);
            u4_sb.walk_throttle_snap_lo = (uint8_t)cur;
          }
        }
        if (u4_sb.routerop_resp_armed != 0) sb_routerop_response(u4lb_routerop_poll());
        CRITICAL_EXIT();
      }

      CRITICAL_ENTER();
      sb_connect_reservice();
      u4c_native_routerop_service();
      CRITICAL_EXIT();

      if (SB_RD(0x26) & 0x02) {
        CRITICAL_ENTER();
        sb_routerop_pending();
        if (SB_RD(0x26) & 0x02) SB_WR(0x26, 0x02);   // W1C SB[0x26].1 after response, like a066
        CRITICAL_EXIT();
      }

      if (u4_sb.conn_consequence_done) {
        continue;
      }
      if (u4_boot.sb_asserted) { uint32_t b; for (b = 0; b < 60000UL; b++) { __asm nop __endasm; } }
      else             { sleep(500); }
      /* Give the host a settle window before each Hard Reset kick. Repeated immediate kicks can keep
       * power-cycling the device before the PD contract completes. */
      { static uint8_t pd_settle = 0;
        if (!u4_boot.pd_seen) {
          if (pd_settle < 12) { pd_settle++; }
          else if (kicks < 8) { pd_attach_hard_reset(); kicks++; pd_settle = 0; }
        }
      }
    }
  }
}
