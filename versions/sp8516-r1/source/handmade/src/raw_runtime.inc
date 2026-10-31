/* Trace-only: Timer2 is unused by the RAW runtime. E5 5c00=1 resets
 * capture; =2 records, =0 freezes. 60 entries stop rather than overwrite. */
typedef struct { uint16_t tick; uint8_t event, phase, slot, count_hi, count_lo, dma; } upload_trace_entry_t;
typedef struct { uint8_t enabled, count; uint16_t clock; upload_trace_entry_t entries[60]; } upload_trace_t;
static volatile __xdata __at(0x5C00) upload_trace_t upload_trace;
_Static_assert(sizeof(upload_trace_t) <= 512, "upload trace overlaps retained trace");
static uint16_t upload_clock(void) {
  uint8_t hi, lo;
  do { hi = XDATA_REG8V(0xCC20); lo = XDATA_REG8V(0xCC21); } while (hi != XDATA_REG8V(0xCC20));
  return 0xFFFFu - (((uint16_t)hi << 8) | lo);
}
static void upload_record(uint8_t event) {
  uint8_t n;
  if (upload_trace.enabled == 1) {
    REG_TIMER2_CSR = TIMER_CSR_CLEAR;
    REG_TIMER2_CSR = TIMER_CSR_EXPIRED;
    REG_TIMER2_DIV &= 0xF8;
    REG_TIMER2_THRESHOLD_LO = 0xFF;
    REG_TIMER2_THRESHOLD_HI = 0xFF;
    REG_TIMER2_CSR = TIMER_CSR_ENABLE;
    upload_trace.count = 0; upload_trace.enabled = 2;
  }
  if (upload_trace.enabled != 2 || upload_trace.count >= 60) return;
  n = upload_trace.count;
  upload_trace.entries[n].tick = upload_clock();
  upload_trace.entries[n].event = event;
  upload_trace.entries[n].phase = REG_USB_CTRL_PHASE;
  upload_trace.entries[n].slot = REG_NVME_CMD_PARAM;
  upload_trace.entries[n].count_hi = REG_NVME_SECTOR_COUNT_HI;
  upload_trace.entries[n].count_lo = REG_NVME_SECTOR_COUNT_LO;
  upload_trace.entries[n].dma = REG_NVME_CTRL_STATUS;
  upload_trace.count = n + 1;
}


/* RAW-only streaming state and hardware-status ABI. */
static uint32_t __xdata dma_dwords;
/* Software ownership only; 3/4 mark hardware SRAM DMA and must never be
 * serviced by the CPU PIO bulk handlers. No retained/trace RAM is allocated. */
static __xdata uint8_t raw_stream_mode;
static __xdata uint8_t raw_f0_pending;
static __xdata uint8_t raw_fault_active;
static __xdata uint8_t raw_fault_last;
static __xdata uint8_t raw_fault_detail;

static void raw_record_fault(uint8_t code, uint8_t detail) {
  raw_fault_active = 1;
  raw_fault_last = code;
  raw_fault_detail = detail;
}

static void raw_cancel_pio(uint8_t code, uint8_t detail) {
  raw_record_fault(code, detail);
  dma_dwords = 0;
  raw_stream_mode = 0;
  /* These are documented cancellation commands, NOT bulk STALL commands.
   * Do not arm a partially filled IN packet; the host observes transfer
   * cancellation/timeout and can still read C2 or issue CLEAR_FEATURE. */
  REG_USB_EP_CFG2 = USB_EP_CFG2_CLEAR_IN;
  REG_USB_EP_CFG2 = USB_EP_CFG2_CLEAR_OUT;
}

static void raw_reject_control(uint8_t code) {
  raw_record_fault(code, REG_USB_SETUP_BREQ);
  /* 9092 STALL belongs to EP0 only. Do not disturb an unrelated SRAM DMA. */
  REG_USB_DMA_TRIGGER = USB_DMA_STALL;
}

#ifdef RECOVERY_USERFW
typedef enum {
  RAW_AUTO_F3_DISABLED = 0,
  RAW_AUTO_F3_WAIT_CONFIG = 1,
  RAW_AUTO_F3_PENDING = 2,
} raw_auto_f3_state_t;
_Static_assert(sizeof(raw_auto_f3_state_t) == 1, "raw auto F3 state must be one byte");
static __xdata raw_auto_f3_state_t raw_auto_f3_state;

static void raw_runtime_auto_f3_arm(void) {
  if (raw_auto_f3_state == RAW_AUTO_F3_WAIT_CONFIG)
    raw_auto_f3_state = RAW_AUTO_F3_PENDING;
}
#endif

typedef struct {
  uint16_t voltage_mv;
  int16_t current_ma;
  bool supply_fault;
} hw_status_t;
_Static_assert(sizeof(hw_status_t) == 5, "official SP C0 ABI must be five bytes");

#ifdef RECOVERY_USERFW
static __xdata uint16_t hw_status_shunt_raw;
static __xdata uint16_t hw_status_bus_raw;
#endif

static void hw_status_read(__xdata hw_status_t *status) {
#ifdef RECOVERY_USERFW
  hw_status_shunt_raw = 0;
  hw_status_bus_raw = 0;
  status->supply_fault = !ina231_read_u16(INA231_REG_SHUNT, &hw_status_shunt_raw);
  status->supply_fault |= !ina231_read_u16(INA231_REG_BUS, &hw_status_bus_raw);
  status->voltage_mv = (uint16_t)(((uint32_t)hw_status_bus_raw * 125) / 100);
  status->current_ma = (int16_t)(((int32_t)(int16_t)hw_status_shunt_raw * 2500) /
                                 INA231_SHUNT_UOHM);
#else
  uint16_t shunt_raw = 0, bus_raw = 0;
  status->supply_fault = !ina231_read_u16(INA231_REG_SHUNT, &shunt_raw);
  status->supply_fault |= !ina231_read_u16(INA231_REG_BUS, &bus_raw);
  status->voltage_mv = (uint16_t)(((uint32_t)bus_raw * 125) / 100);
  status->current_ma = (int16_t)(((int32_t)(int16_t)shunt_raw * 2500) /
                                 INA231_SHUNT_UOHM);
#endif
  status->supply_fault |= !gpio_read(GPIO_BOB_FLT_N);
}

static void do_usb_bulk_in(void) {
  uint16_t max_dwords = is_usb2 ? (512/4) : (1024/4);
  uint16_t chunk = (dma_dwords > max_dwords) ? max_dwords : (uint16_t)dma_dwords;
  uint8_t result;
  if (chunk == 0 || raw_stream_mode != 2) return;
  result = pcie_read_chunk((__xdata uint8_t *)0x8000, chunk);
  if (result != 0) {
    raw_cancel_pio(result, REG_PCIE_CPL_HDR_HI);
    return;
  }
  uint16_t nbytes = chunk * 4;
  REG_USB_BULK_IN_LEN_H = nbytes >> 8;
  REG_USB_BULK_IN_LEN_L = nbytes & 0xFF;
  dma_dwords -= chunk;
  REG_USB_EP_CFG2 = USB_EP_CFG2_ARM_IN;
}


/*=== USB Control Handler ===*/

static void raw_handle_usb_control(void) {
  uint8_t phase;
  phase = REG_USB_CTRL_PHASE;
  if (phase & USB_CTRL_PHASE_SETUP) {
    uint8_t bmReq, bReq, wValL, wValH;
    uint16_t wLen;
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_SETUP;
    bmReq = REG_USB_SETUP_BMREQ; bReq = REG_USB_SETUP_BREQ;
    wValL = REG_USB_SETUP_WVAL_L; wValH = REG_USB_SETUP_WVAL_H;
    wLen = ((uint16_t)REG_USB_SETUP_WLEN_H << 8) | REG_USB_SETUP_WLEN_L;
    /* A fresh setup always invalidates an unfinished F0 control payload. */
    raw_f0_pending = 0;

    if (!(bmReq & USB_SETUP_TYPE_VENDOR)) {
      uart_puts("[C ");
      uart_puthex(bmReq);
      uart_puts(" ");
      uart_puthex(bReq);
      uart_puts(" ");
      uart_puthex(wLen >> 8); uart_puthex(wLen & 0xFF);
      uart_puts("]\n");
    }

    if (bmReq == USB_SETUP_DIR_HOST_TO_DEV && bReq == USB_REQ_SET_ADDRESS) {
      usb_handle_set_address(wValL);
      uart_puts("[A]\n");
    } else if (bmReq == USB_SETUP_DIR_DEV_TO_HOST && bReq == USB_REQ_GET_DESCRIPTOR) {
      usb_handle_get_descriptor(is_usb2, true, wValH, wValL, wLen);
    } else if ((bmReq == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_RECIP_DEVICE) ||
                bmReq == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_RECIP_INTERFACE) ||
                bmReq == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_RECIP_ENDPOINT)) &&
               bReq == USB_REQ_GET_STATUS && wValL == 0x00 && wValH == 0x00 &&
               wLen == 2) {
      DESC_BUF[0] = (bmReq == USB_SETUP_DIR_DEV_TO_HOST) ? 0x01 : 0x00;
      DESC_BUF[1] = 0x00;
      usb_send_data(2);
    } else if (bmReq == USB_SETUP_RECIP_ENDPOINT && bReq == USB_REQ_CLEAR_FEATURE && wValL == 0x00) {
      /* CLEAR_FEATURE(ENDPOINT_HALT) — reset bulk endpoint and cancel streaming.
       * bmRequestType=0x02 (host-to-dev, standard, endpoint), wValue=0 (ENDPOINT_HALT),
       * wIndex = endpoint address (0x02=OUT, 0x81=IN). */
      uint8_t ep_addr = REG_USB_SETUP_WIDX_L;
      if (wValH != 0 || wLen != 0 || REG_USB_SETUP_WIDX_H != 0 ||
          (ep_addr != 0x02 && ep_addr != 0x81)) {
        raw_reject_control(0x10);
        return;
      }
      if (ep_addr == 0x02) {
        REG_USB_EP_CFG2 = USB_EP_CFG2_CLEAR_OUT;
      } else if (ep_addr == 0x81) {
        REG_USB_EP_CFG2 = USB_EP_CFG2_CLEAR_IN;
      }
      dma_dwords = 0;
      raw_stream_mode = 0;
      raw_fault_active = 0;
      usb_send_zlp();
    } else if (bmReq == USB_SETUP_DIR_HOST_TO_DEV && bReq == USB_REQ_SET_CONFIGURATION) {
      if (REG_NVME_CMD_STATUS_50 != 0) {
        REG_NVME_DOORBELL |= NVME_DOORBELL_BIT0;
        REG_USB_MSC_CFG |= USB_MSC_CFG_ENABLE;
        REG_NVME_DOORBELL |= NVME_DOORBELL_BIT3;
        REG_NVME_DOORBELL &= (uint8_t)~NVME_DOORBELL_BIT0;
        REG_USB_MSC_CFG &= (uint8_t)~USB_MSC_CFG_ENABLE;
        REG_NVME_DOORBELL &= (uint8_t)~NVME_DOORBELL_BIT3;
        REG_PCIE_TUNNEL_CFG |= PCIE_TLP_CTRL_DMA_RESET;
        REG_PCIE_TUNNEL_CFG &= (uint8_t)~PCIE_TLP_CTRL_DMA_RESET;
      }
      REG_USB_MSC_CFG = 0x00;
      REG_USB_EP_CFG2 = USB_EP_CFG2_CLEAR_IN;
      REG_USB_EP_CFG2 = USB_EP_CFG2_CLEAR_OUT;
      dma_dwords = 0;
      raw_stream_mode = 0;
      raw_fault_active = 0;
      /* Normal ed4 cold boot inherits 0x9006.4 set at power-on.  A recovery
       * bootstub epoch can clear it during DFU/USB reinitialization, which
       * accepts the first (phase-1) C4 completion but rejects the next
       * phase-0 completion.  Recreate the upstream 493a973 invariant on every
       * RAW configuration without touching Native/Supervisor ownership. */
      REG_USB_EP0_CONFIG |= USB_EP0_CONFIG_CQ_PHASE0;
#ifdef RECOVERY_USERFW
      /* Complete EP0 promptly.  The main RAW loop owns the blocking PCIe
       * power/train sequence so control-transfer ISR latency stays bounded. */
      raw_runtime_auto_f3_arm();
#endif
      usb_send_zlp();
      uart_puts("[*** SET CONFIG ***]\n");
    } else if (bmReq == (USB_SETUP_DIR_HOST_TO_DEV | USB_SETUP_RECIP_INTERFACE) && bReq == USB_REQ_SET_INTERFACE) {
      REG_USB_EP_CFG2 = USB_EP_CFG2_CLEAR_IN;
      REG_USB_EP_CFG2 = USB_EP_CFG2_CLEAR_OUT;
      dma_dwords = 0;
      raw_stream_mode = 0;
      raw_fault_active = 0;
      usb_send_zlp();
    } else if (bmReq == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_TYPE_VENDOR) && bReq == 0xC0) {
      /* 0xC0 IN: hw_status_t */
      hw_status_read((__xdata hw_status_t *)DESC_BUF);
      usb_send_data(sizeof(hw_status_t));
    } else if (bmReq == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_TYPE_VENDOR) && bReq == 0xC2 && wLen == 8) {
      /* Read-only A3.1 fault ABI: version, active, last reason, last detail,
       * stream owner (0 idle/1 PIO OUT/2 PIO IN/3 DMA OUT/4 DMA IN), reserved.
       * Read does not clear the latch. New legal transactions/CLEAR_FEATURE
       * clear active only; last reason/detail survive for diagnosis. */
      DESC_BUF[0] = 1;
      DESC_BUF[1] = raw_fault_active;
      DESC_BUF[2] = raw_fault_last;
      DESC_BUF[3] = raw_fault_detail;
      DESC_BUF[4] = raw_stream_mode;
      DESC_BUF[5] = 0;
      DESC_BUF[6] = 0;
      DESC_BUF[7] = 0;
      usb_send_data(8);
#ifdef RECOVERY_USERFW
    } else if (bmReq == (USB_SETUP_DIR_HOST_TO_DEV | USB_SETUP_TYPE_VENDOR) &&
               bReq == 0xC1 && wLen == 0) {
      event_trace_record(EVENT_TRACE_EVENT_HOST_MARKER, wValL);
      usb_send_zlp();
#endif
    } else if (bmReq == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_TYPE_VENDOR) && bReq == 0xE4) {
      /* Vendor read XDATA via control.  wValue=addr, wLength=size.
       * wIndex high byte selects bank (0=normal, 1=PHY/switch via DPX). */
      uint16_t addr = ((uint16_t)wValH << 8) | wValL;
      uint8_t bank = REG_USB_SETUP_WIDX_H;
      upload_trace.clock = upload_clock();
      uint16_t maxlen = is_usb2 ? 64 : 512;
      uint16_t rlen = (wLen > maxlen) ? maxlen : wLen;
      uint16_t vi;
      for (vi = 0; vi < rlen; vi++) {
        if (bank) DPX = bank;
        uint8_t val = XDATA_REG8(addr + vi);
        if (bank) DPX = 0x00;
        DESC_BUF[vi] = val;
      }
      usb_send_data(rlen);
    } else if (bmReq == (USB_SETUP_DIR_HOST_TO_DEV | USB_SETUP_TYPE_VENDOR) && bReq == 0xE5) {
      /* Vendor write XDATA via control.  wValue=addr, wIndex low=val.
       * wIndex high byte selects bank (0=normal, 1=PHY/switch via DPX). */
      uint16_t addr = ((uint16_t)wValH << 8) | wValL;
      uint8_t bank = REG_USB_SETUP_WIDX_H;
      uint8_t val = REG_USB_SETUP_WIDX_L;
      if (bank) DPX = bank;
      XDATA_REG8(addr) = val;
      if (bank) DPX = 0x00;
      usb_send_zlp();
    } else if (bmReq == (USB_SETUP_DIR_HOST_TO_DEV | USB_SETUP_TYPE_VENDOR) && bReq == 0xF2) {
      upload_record(1);
      /* 0xF2: SRAM DMA — init DMA engine and arm for bulk transfer.
      *   wValue bit 15 = direction: 0=BULK OUT (host→SRAM), 1=BULK IN (SRAM→host)
      *   wValue bits 0-14 = total sector count (C426:C427)
      *   wIndex low  = start slot (slot_sel for C429, C414 base)
      *   wIndex high = number of slots (for C415 end range; 0 means 1 slot) */
      uint8_t bulk_in = wValH & 0x80;  /* bit 15 of wValue = direction flag */
      uint16_t sectors = (((uint16_t)(wValH & 0x7F)) << 8) | wValL;
      uint8_t slot_sel = REG_USB_SETUP_WIDX_L;
      uint8_t num_slots = REG_USB_SETUP_WIDX_H;
      if (num_slots == 0) num_slots = 1;
      /* SRAM is 512 KiB: 32 slots of 16 KiB, 32 sectors per slot.
       * Use subtraction after validating slot_sel so uint8_t cannot wrap. */
      if (wLen != 0 || slot_sel >= 32 || num_slots > (32 - slot_sel) ||
          sectors == 0 || sectors > ((uint16_t)num_slots << 5)) {
        raw_reject_control(0x11);
        return;
      }
      dma_dwords = 0;
      raw_stream_mode = bulk_in ? 4 : 3;
      raw_fault_active = 0;
      /* DMA_INIT sequence for SRAM DMA */
      REG_NVME_DOORBELL       = 0x0;
      REG_NVME_SECTOR_SIZE_HI = 0x02;
      REG_NVME_SECTOR_SIZE_LO = 0x00;
      REG_NVME_SLOT_START = NVME_SLOT_ENABLE | slot_sel;
      REG_NVME_SLOT_END   = num_slots + slot_sel;
      REG_NVME_SECTOR_COUNT_HI = (uint8_t)(sectors >> 8);
      REG_NVME_SECTOR_COUNT_LO = (uint8_t)(sectors & 0xFF);
      REG_NVME_CTRL_STATUS = NVME_CTRL_DMA_START | (bulk_in ? 0 : NVME_CTRL_WRITE_DIR);
      REG_NVME_CMD_PARAM   = slot_sel;
      upload_record(2);
      usb_send_zlp();
      upload_record(3);
    } else if (bmReq == (USB_SETUP_DIR_HOST_TO_DEV | USB_SETUP_TYPE_VENDOR) && bReq == 0xF3) {
      /* 0xF3: PCIe power control.
       *   wValue low bit 0 = 0 power off, 1 power on. */
      if (wValL & 0x01) {
        raw_runtime_pcie_power_on();
      } else {
        raw_runtime_pcie_power_off();
      }
      usb_send_zlp();
    } else if (bmReq == (USB_SETUP_DIR_HOST_TO_DEV | USB_SETUP_TYPE_VENDOR) && bReq == 0xF0) {
      /* 0xF0 OUT: PCIe TLP engine.
      *   wValue = fmt_type | (byte_enable << 8)
      *   wIndex low[1:0] = mode (0=single TLP, 1=stream write, 2=stream read)
      *   wIndex low[7:2] = dwords per read chunk (0 → 128 for writes)
      *   DATA_OUT: 12 bytes = addr_lo[4 LE] + addr_hi[4 LE] + value[4 LE] */
      /* Don't configure yet — wait for DATA_OUT phase.
       * SETUP params (wValue/wIndex) are readable from registers in DATA_OUT. */
      if (wLen != 12 || REG_USB_SETUP_WIDX_H != 0 ||
          (REG_USB_SETUP_WIDX_L & 0x03) == 3) {
        raw_reject_control(0x10);
        return;
      }
      raw_f0_pending = 1;
    } else if (bmReq == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_TYPE_VENDOR) && bReq == 0xF0) {
      /* 0xF0 IN: read TLP completion (mode=0 only). Returns 8 bytes. */
      uint8_t ret_status = 0xFF;
      uint32_t t;
      for (t = 0; t < 500000; t++) {
        uint8_t s = REG_PCIE_STATUS;
        if (s & PCIE_STATUS_ERROR) {
          REG_PCIE_STATUS = PCIE_STATUS_ERROR;
          ret_status = 1;
          break;
        }
        if (s & PCIE_STATUS_COMPLETE) {
          ret_status = 0;
          break;
        }
      }
      if (ret_status == 0) {
        DESC_BUF[0] = REG_PCIE_DATA_3;
        DESC_BUF[1] = REG_PCIE_DATA_2;
        DESC_BUF[2] = REG_PCIE_DATA_1;
        DESC_BUF[3] = REG_PCIE_DATA_0;
        DESC_BUF[4] = REG_PCIE_CPL_HDR_HI;
        DESC_BUF[5] = REG_PCIE_CPL_HDR_LO;
        DESC_BUF[6] = REG_PCIE_COMPL_STATUS;
      } else {
        if (ret_status == 0xFF) uart_puts("[PCIE TIMEOUT]\n");
        int i;
        for (i = 0; i < 7; i++) DESC_BUF[i] = 0;
      }
      DESC_BUF[7] = ret_status;
      usb_send_data(8);
    } else {
      if (wLen == 0) usb_send_zlp();
    }
  } else if (phase & USB_CTRL_PHASE_STAT_OUT) {
    REG_USB_DMA_TRIGGER = USB_DMA_RECV;
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_STAT_OUT;
  } else if (phase & USB_CTRL_PHASE_DATA_IN || phase & USB_CTRL_PHASE_STAT_IN) {
    upload_record(4);
    // USB_CTRL_PHASE_DATA_IN on USB 2.0, USB_CTRL_PHASE_STAT_IN on USB 3.0
    if (REG_USB_SETUP_BMREQ == (USB_SETUP_DIR_HOST_TO_DEV | USB_SETUP_TYPE_VENDOR) &&
        REG_USB_SETUP_BREQ == 0xF0 && raw_f0_pending) {
      /* 0xF0 DATA_OUT: 12 bytes at DESC_BUF (0x9E00).
       *   [0-3]  address low (LE), [4-7] address high (LE), [8-11] value (LE)
       * Read SETUP params now and configure everything atomically. */
      uint8_t fmt_type = REG_USB_SETUP_WVAL_L;
      uint8_t byte_en  = REG_USB_SETUP_WVAL_H;
      uint8_t widx_l   = REG_USB_SETUP_WIDX_L;
      uint8_t mode  = widx_l & 0x03;
      raw_f0_pending = 0;
      /* Reject an empty PIO stream before changing any prior ownership or
       * registers, including an unrelated hardware F2 transfer. */
      if (mode != 0 && !(DESC_BUF[8] | DESC_BUF[9] | DESC_BUF[10] | DESC_BUF[11])) {
        raw_reject_control(0x12);
        REG_USB_CTRL_PHASE = USB_CTRL_PHASE_DATA_IN | USB_CTRL_PHASE_STAT_IN;
        return;
      }
      /* Validate the pending F0 payload before acknowledging USB3 status.
       * Otherwise an empty stream can already have succeeded on the host
       * before the later EP0 STALL command is issued. */
      if (phase & USB_CTRL_PHASE_STAT_IN) REG_USB_DMA_TRIGGER = USB_DMA_STATUS_COMPLETE;

      /* Reset any in-flight streaming transfer so stale ISRs are no-ops. */
      dma_dwords = 0;
      raw_fault_active = 0;

      /* Configure PCIe TLP engine */
      REG_PCIE_FMT_TYPE   = fmt_type;
      REG_PCIE_BYTE_EN    = byte_en;
      REG_PCIE_ADDR_0     = DESC_BUF[3];
      REG_PCIE_ADDR_1     = DESC_BUF[2];
      REG_PCIE_ADDR_2     = DESC_BUF[1];
      REG_PCIE_ADDR_3     = DESC_BUF[0];
      REG_PCIE_ADDR_HIGH   = DESC_BUF[7];
      REG_PCIE_ADDR_HIGH_1 = DESC_BUF[6];
      REG_PCIE_ADDR_HIGH_2 = DESC_BUF[5];
      REG_PCIE_ADDR_HIGH_3 = DESC_BUF[4];

      if (mode == 0) {
        /* Single TLP: fire with data from DESC_BUF[8-11] (LE: [8]=LSB, [11]=MSB) */
        if (fmt_type & PCIE_FMT_HAS_DATA) {
          REG_PCIE_DATA_3 = DESC_BUF[8];
          REG_PCIE_DATA_2 = DESC_BUF[9];
          REG_PCIE_DATA_1 = DESC_BUF[10];
          REG_PCIE_DATA_0 = DESC_BUF[11];
        }
        REG_PCIE_STATUS  = PCIE_STATUS_ERROR;
        REG_PCIE_STATUS  = PCIE_STATUS_COMPLETE;
        REG_PCIE_STATUS  = PCIE_STATUS_KICK;
        REG_PCIE_TRIGGER = PCIE_TRIGGER_EXEC;
      } else {
        /* Streaming: read dword count from value field (LE), ADDR regs already set above */
        dma_dwords = ((uint32_t)DESC_BUF[11] << 24) | ((uint32_t)DESC_BUF[10] << 16) |
                     ((uint32_t)DESC_BUF[9] << 8) | DESC_BUF[8];
        raw_stream_mode = mode;
        if (dma_dwords > 0) {
          if (mode == 1) {
            // host to device, we arm the OUT endpoint
            REG_USB_EP_CFG2 = USB_EP_CFG2_ARM_OUT;
          }
          if (mode == 2) {
            // device to host, we do the first IN
            do_usb_bulk_in();
          }
        }
      }
      usb_send_zlp();
    } else if (phase & USB_CTRL_PHASE_STAT_IN) {
      /* Preserve the original status handling for every non-pending-F0 path. */
      REG_USB_DMA_TRIGGER = USB_DMA_STATUS_COMPLETE;
    }
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_DATA_IN | USB_CTRL_PHASE_STAT_IN;
  } else if (phase & USB_CTRL_PHASE_DATA_OUT) {
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_DATA_OUT;
  } else {
    uart_puts("[UNHANDLED CONTROL ");
    uart_puthex(phase);
    uart_puts("]\n");
  }
}

/*=== ISR ===*/

void handle_usb_bulk_data(void) {
  upload_record(5);
  uint8_t bulk_cfg1, bulk_cfg2;
  bulk_cfg1 = REG_USB_EP_CFG1;
  bulk_cfg2 = REG_USB_EP_CFG2;
  /*uart_puts("[BULK ");
  uart_puthex(bulk_cfg1); uart_puts(" "); uart_puthex(bulk_cfg2);
  uart_puts("]\n");*/
  if (bulk_cfg1 & USB_EP_CFG1_BULK_OUT_COMPLETE) {
    REG_USB_EP_CFG1 = USB_EP_CFG1_BULK_OUT_COMPLETE;
    uint16_t byte_count = ((uint16_t)REG_USB_BULK_OUT_BC_H << 8) | REG_USB_BULK_OUT_BC_L;
    uint16_t dword_count = byte_count >> 2;
    /* Hardware SRAM DMA has its own completion path, not CPU PIO. */
    if (raw_stream_mode >= 3) return;
    /* Bound the CPU's landing-buffer read by its documented 4 KiB window.
     * A completion may aggregate packets: USB wMaxPacketSize does not define
     * the byte count delivered by this hardware completion interrupt. */
    if (raw_stream_mode != 1 || byte_count == 0 || (byte_count & 3) ||
        byte_count > FLASH_BUFFER_SIZE || dma_dwords < dword_count) {
      raw_cancel_pio(0x12, (uint8_t)byte_count);
      return;
    }
    pcie_write_chunk((__xdata uint8_t *)0x7000, dword_count);
    dma_dwords -= dword_count;
    if (dma_dwords > 0) REG_USB_EP_CFG2 = USB_EP_CFG2_ARM_OUT; // re-arm OUT
  } else if (bulk_cfg1 & USB_EP_CFG1_BULK_IN_COMPLETE) {
    REG_USB_EP_CFG1 = USB_EP_CFG1_BULK_IN_COMPLETE;
    if (raw_stream_mode == 2 && dma_dwords > 0) do_usb_bulk_in();
    return;
  }
}

#ifdef RECOVERY_USERFW
static void raw_runtime_prepare_pcie(void) {
  REG_PCIE_TLP_CTRL = 0x01;
  REG_PCIE_TLP_LENGTH = 0x20;
  pcie_apply_x2_rxphy_tuning();
}
#endif

void raw_runtime_pcie_power_off(void) {
  event_trace_record(EVENT_TRACE_EVENT_F3_OFF, REG_USB_PERIPH_STATUS);
  REG_PCIE_PERST_CTRL = PCIE_PERST_ASSERT;
  REG_TUNNEL_LINK_STATE = 0x00;
  REG_PHY_TIMER_CTRL_E764 = 0x00;
  REG_PCIE_LANE_CTRL_C659 &= (uint8_t)~0x01;
  REG_HDDPC_CTRL &= (uint8_t)~0x20;
  led_set_rgb(false, false, true);
}

/* Preserve the ed4e39b7 RAW link-training sequence exactly.  In particular,
 * do not use the USB4 branch's PIPE helpers or RXPHY lane-commit writes here. */
void raw_runtime_pcie_power_on(void) {
  event_trace_record(EVENT_TRACE_EVENT_F3_ON_REQUEST, REG_USB_PERIPH_STATUS);
#ifdef RECOVERY_USERFW
  /* A bootstub handoff is not a cold hardware epoch. Do not touch PCIe until
   * unchanged tinygrad explicitly requests F3; then canonicalize the whole
   * RAW link sequence before applying power. */
  raw_runtime_prepare_pcie();
  raw_runtime_pcie_power_off();
#endif
  REG_PCIE_PERST_CTRL = PCIE_PERST_ASSERT;
  REG_TUNNEL_CTRL_B403 = 0x01;
  REG_TUNNEL_LINK_STATE &= (uint8_t)~0x01;
  DPX = 0x01;
  REG_PHY_TLP_ROUTING |= PHY_TLP_ROUTING_ENABLE;
  DPX = 0x00;
  REG_HDDPC_CTRL |= 0x20;
  sleep(100);
  REG_CPU_CTRL_CA81 = 0x0E;
  REG_CPU_MODE_NEXT = 0x21;
  REG_TUNNEL_LINK_STATUS = PCIE_LINK_WIDTH_x2;
  REG_PHY_TIMER_CTRL_E764 = 0x1C;
  REG_PCIE_LANE_CTRL_C659 |= 0x01;
  REG_PCIE_TUNNEL_CFG |= PCIE_TLP_CTRL_TUNNEL;
  REG_PCIE_PERST_CTRL = 0x00;

  {
    uint8_t stable_samples = 0;
    uint8_t attempts;
    for (attempts = 0; attempts < 20 && stable_samples < 3; attempts++) {
      uint8_t ltssm_state = REG_PCIE_LTSSM_STATE;
      DPX = 0x01;
      {
        uint8_t link_info = REG_PHY_PCIE_LINK_INFO;
        DPX = 0x00;
        uart_puts("[RAW PCIe "); uart_puthex(ltssm_state);
        uart_puts(" Gen"); uart_puthex(link_info & 0x0F);
        uart_puts(" x"); uart_puthex((link_info >> 4) & 0x0F);
        uart_puts("]\n");
      }
      if (ltssm_state == 0x78) stable_samples++;
      else stable_samples = 0;
      sleep(100);
    }
    if (stable_samples >= 3)
      event_trace_record(EVENT_TRACE_EVENT_F3_ON_L0, REG_USB_PERIPH_STATUS);
    else
      event_trace_record(EVENT_TRACE_EVENT_F3_ON_FAULT, REG_USB_PERIPH_STATUS);
    led_set_rgb(stable_samples < 3, stable_samples >= 3, false);
  }
}

#ifdef RECOVERY_USERFW
void raw_runtime_service_auto_f3(void) {
  if (raw_auto_f3_state != RAW_AUTO_F3_PENDING) return;
  /* Disable before the synchronous power/train call so a later setup packet
   * cannot schedule a duplicate attempt in this attachment epoch.  Success
   * and failure are already recorded by raw_runtime_pcie_power_on(). */
  raw_auto_f3_state = RAW_AUTO_F3_DISABLED;
  raw_runtime_pcie_power_on();
}
#endif

void raw_runtime_start(void) {
  upload_trace.enabled = 0;
  upload_trace.count = 0;
  event_trace_record(EVENT_TRACE_EVENT_RAW_START, REG_USB_PERIPH_STATUS);
  is_usb2 = 0;
  dma_dwords = 0;
  raw_stream_mode = 0;
  raw_f0_pending = 0;
  raw_fault_active = 0;
  raw_fault_last = 0;
  raw_fault_detail = 0;
#ifdef RECOVERY_USERFW
  raw_auto_f3_state = RAW_AUTO_F3_WAIT_CONFIG;
#endif
#ifndef RECOVERY_USERFW
  gpio_set(GPIO_BOB_FLT_N, GPIO_INPUT);
#endif
  usb_phy_tune();
#ifndef RECOVERY_USERFW
  REG_PCIE_TLP_CTRL = 0x01;
  REG_PCIE_TLP_LENGTH = 0x20;
  pcie_apply_x2_rxphy_tuning();
  raw_runtime_pcie_power_off();
  raw_runtime_pcie_power_on();
#endif
  usb_init_controller(0);
}

void raw_runtime_quiesce(void) {
  dma_dwords = 0;
  raw_stream_mode = 0;
  raw_f0_pending = 0;
  raw_fault_active = 0;
#ifdef RECOVERY_USERFW
  raw_auto_f3_state = RAW_AUTO_F3_DISABLED;
#endif
  REG_USB_EP_CFG2 = USB_EP_CFG2_CLEAR_IN;
  REG_USB_EP_CFG2 = USB_EP_CFG2_CLEAR_OUT;
  REG_USB_MSC_CFG = 0;
  REG_NVME_CTRL_STATUS = 0;
}

void raw_runtime_aux_irq(void) {
  uart_puts("[MSC]\n");
  REG_USB_MSC_CTRL = 1;
  REG_USB_MSC_STATUS = 0;
}

void raw_runtime_usb_irq(uint8_t periph_status) {
  /* Preserve the stock/ed4 ISR ordering from 1c3a575.  0x9302.5 is a
   * sticky W1C event and must be serviced before RAW 0x9302.2, 0x9300,
   * control, or bulk handling; otherwise the next F2/EP81 epoch can inherit
   * a completed event and stop receiving interrupts.  Keep this RAW-owned:
   * Native and Supervisor have independent event consumers. */
  if (REG_BUF_CFG_9302 & 0x20) REG_BUF_CFG_9302 = 0x20;
  if (periph_status & USB_PERIPH_BUS_RESET) {
    event_trace_record(EVENT_TRACE_EVENT_USB_BUS_RESET, periph_status);
    uint8_t link_event = REG_USB_PHY_CTRL_91D1;
    REG_USB_PHY_CTRL_91D1 = link_event;
    uart_puts("[RAW RST "); uart_puthex(link_event); uart_puts("]\n");
  } else if (periph_status & USB_PERIPH_CONTROL) {
    raw_handle_usb_control();
  } else if (periph_status & USB_PERIPH_ALT_LINK) {
    uint8_t status = REG_BUF_CFG_9301;
    REG_BUF_CFG_9301 = status;
  } else if (periph_status & USB_PERIPH_BULK_DATA) {
    handle_usb_bulk_data();
  } else if (periph_status & USB_PERIPH_EP_COMPLETE) {
    uint8_t ep = REG_USB_EP_READY;
    upload_record(6);
    REG_USB_EP_READY = ep;
  } else if (periph_status & USB_PERIPH_LINK_EVENT) {
    event_trace_record(EVENT_TRACE_EVENT_USB_LINK, periph_status);
    hotplug_shadow_latch_link_loss();
    if (REG_BUF_CFG_9302 & 0x04) REG_BUF_CFG_9302 = 0x04;
    {
      uint8_t ep = REG_BUF_CFG_9300;
      if (ep & BUF_CFG_9300_SS_FAIL) {
        event_trace_record(EVENT_TRACE_EVENT_USB_SS_FAIL, periph_status);
        hotplug_shadow_latch_link_loss();
        event_trace_record(EVENT_TRACE_EVENT_USB2_FALLBACK_PRE, periph_status);
        uart_puts("[USB2 fallback]\n");
        is_usb2 = 1;
        REG_CPU_MODE = CPU_MODE_USB2;
        REG_USB_PHY_CTRL_91C0 = 0x10;
        event_trace_record(EVENT_TRACE_EVENT_USB2_FALLBACK_APPLIED, periph_status);
      }
      REG_BUF_CFG_9300 = ep;
    }
  } else if (periph_status & USB_PERIPH_CBW_RECEIVED) {
    uint8_t ep = REG_USB_MODE;
    REG_USB_MODE = ep;
    REG_USB_BULK_EP_CMD = USB_BULK_EP_CMD_CBW;
  } else {
    uart_puts("[RAW INT0 "); uart_puthex(periph_status); uart_puts("]\n");
  }
}
