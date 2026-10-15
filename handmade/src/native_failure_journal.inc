volatile __xdata __at(NATIVE_FAILURE_JOURNAL_ADDRESS)
  native_failure_journal_t native_failure_journal;
static uint8_t native_failure_journal_active;

void native_failure_journal_checkpoint(native_stage_t stage) {
  uint8_t flags;
  if (!native_failure_journal_active) return;
  flags =
    (u4_boot.pd_seen ? NATIVE_FAILURE_PD_SEEN : 0) |
    (u4_pd.enter_usb_accepted ? NATIVE_FAILURE_ENTER_USB : 0) |
    (u4_boot.sb_asserted ? NATIVE_FAILURE_SIDEBAND : 0) |
    (u4_entered_usb_mode ? NATIVE_FAILURE_MODE_ENTERED : 0) |
    (u4_pd.usb3_fallback_flag ? NATIVE_FAILURE_USB3_FALLBACK : 0) |
    (u4_boot.tunnel_up_done ? NATIVE_FAILURE_TUNNEL_UP : 0) |
    (u4_sb.conn_consequence_done ? NATIVE_FAILURE_CONN_DONE : 0) |
    (u4_pd.connect_route_latch ? NATIVE_FAILURE_TBT_ENTERED : 0);
  /* Invalidate first and commit magic last so a reset cannot expose a torn
   * checkpoint as valid. */
  native_failure_journal.magic = 0;
  native_failure_journal.stage = (uint8_t)stage;
  native_failure_journal.flags = flags;
  native_failure_journal.pd_state =
    (uint8_t)((u4_pd.contract_state << 4) | (u4_pd.msg_substate & 0x0F));
  native_failure_journal.magic = NATIVE_STAGE_JOURNAL_MAGIC;
}

void native_failure_journal_begin(void) {
  native_failure_journal_active = 0;
  /* A valid v2/v3 record belongs to the previous boot. Preserve it until the
   * host explicitly clears byte 0. This lets the first Windows boot survive a
   * later CPU reset and C3 RAW recovery without being overwritten. */
  if (native_failure_journal.magic == NATIVE_FAILURE_JOURNAL_V2_MAGIC ||
      native_failure_journal.magic == NATIVE_STAGE_JOURNAL_MAGIC) return;
  native_failure_journal_active = 1;
  native_failure_journal_checkpoint(NATIVE_STAGE_BOOT);
}

void native_failure_journal_capture_once(void) {
  native_failure_journal_checkpoint(NATIVE_STAGE_RAW_RESET);
}
