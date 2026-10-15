typedef struct {
  uint8_t usb_periph;
  uint8_t usb_phy_91c0;
  uint8_t usb_link_91d1;
  uint8_t usb_buf_9300;
  uint8_t usb_status_9100;
  uint8_t cc81;
  uint8_t cc91;
  uint8_t cc99;
  uint8_t phy_mode_e302;
  uint8_t int_c806;
  uint8_t int_c80a;
  uint8_t ltssm;
  uint8_t perst;
  uint8_t dma;
} event_trace_signature_t;
_Static_assert(sizeof(event_trace_signature_t) == 14,
               "event trace signature must be 14 bytes");

volatile __xdata __at(EVENT_TRACE_XDATA_ADDRESS)
  event_trace_storage_t event_trace_storage;
static __xdata __at(EVENT_TRACE_LAST_SIGNATURE_ADDRESS)
  event_trace_signature_t event_trace_last_signature;
static __xdata __at(EVENT_TRACE_WORK_SIGNATURE_ADDRESS)
  event_trace_signature_t event_trace_work_signature;
volatile __xdata __at(EVENT_TRACE_COMMAND_ADDRESS)
  event_trace_command_t event_trace_command;

static bool event_trace_header_valid(void) {
  return event_trace_storage.header.magic == EVENT_TRACE_MAGIC &&
         event_trace_storage.header.magic_inverse == EVENT_TRACE_MAGIC_INVERSE &&
         event_trace_storage.header.version == EVENT_TRACE_VERSION &&
         event_trace_storage.header.entry_size == sizeof(event_trace_entry_t) &&
         event_trace_storage.header.capacity == EVENT_TRACE_CAPACITY &&
         event_trace_storage.header.write_index < EVENT_TRACE_CAPACITY &&
         event_trace_storage.header.count <= EVENT_TRACE_CAPACITY;
}

static void event_trace_capture_signature(__xdata event_trace_signature_t *s) {
  /* EP0 E4 trace reads assert USB_PERIPH_CONTROL themselves.  USB IRQ hooks
   * already record the original peripheral status, so exclude only that
   * self-observation bit from the low-frequency change signature. */
  s->usb_periph = REG_USB_PERIPH_STATUS & (uint8_t)~USB_PERIPH_CONTROL;
  s->usb_phy_91c0 = REG_USB_PHY_CTRL_91C0;
  s->usb_link_91d1 = REG_USB_PHY_CTRL_91D1;
  s->usb_buf_9300 = REG_BUF_CFG_9300;
  s->usb_status_9100 = REG_USB_LINK_STATUS;
  s->cc81 = REG_CPU_INT_CTRL;
  s->cc91 = REG_CPU_DMA_INT;
  s->cc99 = REG_XFER_DMA_CFG;
  s->phy_mode_e302 = REG_PHY_MODE_E302;
  s->int_c806 = REG_INT_SYSTEM;
  s->int_c80a = REG_INT_PCIE_NVME;
  s->ltssm = REG_PCIE_LTSSM_STATE;
  s->perst = REG_PCIE_PERST_CTRL;
  s->dma = REG_XFER_DMA_CMD;
}

static bool event_trace_signature_equal(__xdata const event_trace_signature_t *a,
                                        __xdata const event_trace_signature_t *b) {
  __xdata const uint8_t *ap = (__xdata const uint8_t *)a;
  __xdata const uint8_t *bp = (__xdata const uint8_t *)b;
  uint8_t i;
  for (i = 0; i < sizeof(event_trace_signature_t); i++)
    if (ap[i] != bp[i]) return false;
  return true;
}

static void event_trace_copy_signature(__xdata event_trace_signature_t *dst,
                                       __xdata const event_trace_signature_t *src) {
  __xdata uint8_t *dp = (__xdata uint8_t *)dst;
  __xdata const uint8_t *sp = (__xdata const uint8_t *)src;
  uint8_t i;
  for (i = 0; i < sizeof(event_trace_signature_t); i++) dp[i] = sp[i];
}

void event_trace_init(void) {
  if (!event_trace_header_valid()) {
    __xdata uint8_t *p = (__xdata uint8_t *)&event_trace_storage;
    uint16_t i;
    for (i = 0; i < sizeof(event_trace_storage_t); i++) p[i] = 0;
    event_trace_storage.header.magic = 0;
    event_trace_storage.header.magic_inverse = EVENT_TRACE_MAGIC_INVERSE;
    event_trace_storage.header.version = EVENT_TRACE_VERSION;
    event_trace_storage.header.entry_size = sizeof(event_trace_entry_t);
    event_trace_storage.header.capacity = EVENT_TRACE_CAPACITY;
    event_trace_storage.header.boot_epoch = 1;
    event_trace_storage.header.magic = EVENT_TRACE_MAGIC;
  } else {
    event_trace_storage.header.boot_epoch++;
    if (event_trace_storage.header.boot_epoch == 0)
      event_trace_storage.header.boot_epoch = 1;
  }
  event_trace_capture_signature(&event_trace_last_signature);
}

void event_trace_record_pending(void) {
  uint8_t index;
  if (!event_trace_header_valid()) return;
  index = event_trace_storage.header.write_index;
  event_trace_capture_signature(&event_trace_work_signature);
  event_trace_storage.entries[index].tick = event_trace_storage.header.sample_tick;
  event_trace_storage.entries[index].event = event_trace_command.event;
  event_trace_storage.entries[index].persona = (uint8_t)boot_mode_current_persona();
  event_trace_storage.entries[index].reset_reason = event_trace_command.reset_reason;
  event_trace_storage.entries[index].usb_periph = event_trace_command.usb_periph;
  event_trace_storage.entries[index].usb_phy_91c0 = event_trace_work_signature.usb_phy_91c0;
  event_trace_storage.entries[index].usb_link_91d1 = event_trace_work_signature.usb_link_91d1;
  event_trace_storage.entries[index].usb_buf_9300 = event_trace_work_signature.usb_buf_9300;
  event_trace_storage.entries[index].usb_status_9100 = event_trace_work_signature.usb_status_9100;
  event_trace_storage.entries[index].cc81 = event_trace_work_signature.cc81;
  event_trace_storage.entries[index].cc91 = event_trace_work_signature.cc91;
  event_trace_storage.entries[index].cc99 = event_trace_work_signature.cc99;
  event_trace_storage.entries[index].phy_mode_e302 = event_trace_work_signature.phy_mode_e302;
  event_trace_storage.entries[index].int_c806 = event_trace_work_signature.int_c806;
  event_trace_storage.entries[index].int_c80a = event_trace_work_signature.int_c80a;
  event_trace_storage.entries[index].ltssm = event_trace_work_signature.ltssm;
  event_trace_storage.entries[index].perst = event_trace_work_signature.perst;
  event_trace_storage.entries[index].dma = event_trace_work_signature.dma;
  event_trace_storage.entries[index].flags =
    (REG_CPU_MODE == CPU_MODE_USB2 ? 0x01u : 0x00u) |
    (is_usb2 ? 0x02u : 0x00u);

  index++;
  if (index >= EVENT_TRACE_CAPACITY) index = 0;
  event_trace_storage.header.write_index = index;
  if (event_trace_storage.header.count < EVENT_TRACE_CAPACITY)
    event_trace_storage.header.count++;
  else
    event_trace_storage.header.dropped++;
}

void event_trace_record_reset(reset_reason_t reason) {
  uint8_t index = event_trace_storage.header.write_index;
  event_trace_command.reset_reason = (uint8_t)reason;
  event_trace_record(EVENT_TRACE_EVENT_RESET_REQUEST, REG_USB_PERIPH_STATUS);
  if (index < EVENT_TRACE_CAPACITY)
    event_trace_storage.entries[index].reset_reason = (uint8_t)reason;
}

void event_trace_poll(void) {
  uint8_t saved_ie = IE;
  IE &= (uint8_t)~IE_EA;
  event_trace_storage.header.sample_tick++;
  event_trace_capture_signature(&event_trace_work_signature);
  if (!event_trace_signature_equal(&event_trace_work_signature,
                                   &event_trace_last_signature)) {
    event_trace_record(EVENT_TRACE_EVENT_POLL_CHANGE,
                       event_trace_work_signature.usb_periph);
    event_trace_copy_signature(&event_trace_last_signature,
                               &event_trace_work_signature);
  }
  IE = saved_ie;
}
