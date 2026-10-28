volatile __xdata __at(HOTPLUG_SHADOW_SCRATCH_ADDRESS)
  hotplug_shadow_scratch_t hotplug_shadow_scratch;
volatile __xdata __at(HOTPLUG_SHADOW_STATE_ADDRESS)
  hotplug_shadow_state_t hotplug_shadow_state;

static void hotplug_shadow_reset_state(void) {
  hotplug_shadow_state.phase = HOTPLUG_PHASE_DISARMED;
  hotplug_shadow_state.raw_ss_epoch_valid = 0;
  hotplug_shadow_state.link_valid = 0;
#ifdef RECOVERY_DUAL_PERSONA
  hotplug_shadow_state.sample_tick = 0;
#endif
}

void hotplug_shadow_latch_link_loss(void) {
#ifdef RECOVERY_DUAL_PERSONA
  hotplug_shadow_scratch.tick = hotplug_shadow_state.sample_tick;
#else
  hotplug_shadow_scratch.tick = event_trace_storage.header.sample_tick;
#endif
  hotplug_shadow_state.last_link_tick = hotplug_shadow_scratch.tick;
  hotplug_shadow_state.link_valid = 1;
}

void hotplug_shadow_poll(void) {
#ifdef RECOVERY_DUAL_PERSONA
  hotplug_shadow_state.sample_tick++;
  hotplug_shadow_scratch.tick = hotplug_shadow_state.sample_tick;
#else
  hotplug_shadow_scratch.tick = event_trace_storage.header.sample_tick;
#endif
  hotplug_shadow_scratch.mode = (REG_PHY_MODE_E302 >> 4) & 0x03;
  if (boot_mode_current_persona() != BOOT_PERSONA_RAW) {
    hotplug_shadow_reset_state();
    return;
  }
  if (hotplug_shadow_state.phase == HOTPLUG_PHASE_SHADOW_CONFIRMED) {
    if (hotplug_shadow_scratch.mode == 1)
      reset_domain_restart_supervisor(RESET_REASON_PHYSICAL_DETACH);
    return;
  }
  if ((REG_USB_LINK_STATUS & USB_LINK_STATUS_MASK) >= USB_SPEED_SUPER &&
      (REG_USB_PHY_CTRL_91C0 & USB_PHY_91C0_LINK_UP) &&
      hotplug_shadow_scratch.mode == 1)
    hotplug_shadow_state.raw_ss_epoch_valid = 1;

  if (!hotplug_shadow_state.raw_ss_epoch_valid) {
    hotplug_shadow_reset_state();
    return;
  }
  if (hotplug_shadow_state.phase == HOTPLUG_PHASE_DISARMED) {
    if (hotplug_shadow_scratch.mode == 1) hotplug_shadow_state.phase = HOTPLUG_PHASE_ARMED;
    return;
  }
  if (hotplug_shadow_state.phase == HOTPLUG_PHASE_ARMED) {
    if (hotplug_shadow_scratch.mode == 3) {
      hotplug_shadow_state.phase = HOTPLUG_PHASE_MODE3_PENDING;
      hotplug_shadow_state.mode3_since = hotplug_shadow_scratch.tick;
      event_trace_record(EVENT_TRACE_EVENT_MODE3_EDGE, 0);
    }
    return;
  }
  if (hotplug_shadow_scratch.mode != 3) {
    hotplug_shadow_state.phase = hotplug_shadow_scratch.mode == 1 ?
      HOTPLUG_PHASE_ARMED : HOTPLUG_PHASE_DISARMED;
    return;
  }
  hotplug_shadow_scratch.ab = hotplug_shadow_state.mode3_since -
                              hotplug_shadow_state.last_link_tick;
  hotplug_shadow_scratch.ba = hotplug_shadow_state.last_link_tick -
                              hotplug_shadow_state.mode3_since;
  if (!hotplug_shadow_state.link_valid ||
      (hotplug_shadow_scratch.ab < hotplug_shadow_scratch.ba ?
        hotplug_shadow_scratch.ab : hotplug_shadow_scratch.ba) >
          HOTPLUG_SHADOW_CORRELATION_MS) return;

  /* A real unplug drops the SS link. Suspected cause of the C3 drop under
   * heavy F0 traffic (2026-10-27): mode 3 plus a link event while the host was
   * still talking to us. Never confirm detach while SS link is still up. */
  if (REG_USB_PHY_CTRL_91C0 & USB_PHY_91C0_LINK_UP) return;
  hotplug_shadow_scratch.duration = hotplug_shadow_scratch.tick -
                                    hotplug_shadow_state.mode3_since;
  if (hotplug_shadow_scratch.duration >= 64u) {
#ifdef FACTORY_FRONT_CHAINLOAD_RAW
    /* RAW->RAW had to wait for mode 1 before resetting. The factory front-end
     * is instead proven to accept a cable inserted after it starts, so return
     * PD/CC ownership while the cable is still absent. */
    hotplug_shadow_state.phase = HOTPLUG_PHASE_SHADOW_CONFIRMED;
    event_trace_record(EVENT_TRACE_EVENT_LED_WOULD_RED, 0);
    reset_domain_restart_supervisor(RESET_REASON_PHYSICAL_DETACH);
#else
    /* Hold the data plane down while detached. Reset only after mode 1 proves
     * that the physical cable is present again. */
    hotplug_shadow_state.phase = HOTPLUG_PHASE_SHADOW_CONFIRMED;
    event_trace_record(EVENT_TRACE_EVENT_LED_WOULD_RED, 0);
    reset_domain_hold_physical_detach();
#endif
  }
}
