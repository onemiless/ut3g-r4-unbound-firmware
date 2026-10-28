#include "types.h"
#include "registers.h"
#include "usb.h"
#include "gpio.h"

__sfr __at(0x93) DPX;
__sfr __at(0xA8) IE;

#define IE_EA  0x80
#define IE_EX0 0x01

static uint8_t is_usb2;

static void delay_ms(uint16_t milliseconds) {
  uint16_t threshold = 2 * milliseconds;
  REG_TIMER1_CSR = TIMER_CSR_CLEAR;
  REG_TIMER1_CSR = TIMER_CSR_EXPIRED;
  REG_TIMER1_DIV = (REG_TIMER1_DIV & 0xF8) | 0x04;
  REG_TIMER1_THRESHOLD_HI = threshold >> 8;
  REG_TIMER1_THRESHOLD_LO = threshold;
  REG_TIMER1_CSR = TIMER_CSR_ENABLE;
  { uint32_t guard = 0;
    while (!(REG_TIMER1_CSR & TIMER_CSR_EXPIRED) && ++guard < 4000000UL); }
  REG_TIMER1_CSR = TIMER_CSR_CLEAR;
}

static void control(void) {
  uint8_t phase = REG_USB_CTRL_PHASE;
  if (phase & USB_CTRL_PHASE_SETUP) {
    uint8_t bm_req = REG_USB_SETUP_BMREQ;
    uint8_t request = REG_USB_SETUP_BREQ;
    uint8_t value_lo = REG_USB_SETUP_WVAL_L;
    uint8_t value_hi = REG_USB_SETUP_WVAL_H;
    uint16_t length = ((uint16_t)REG_USB_SETUP_WLEN_H << 8) | REG_USB_SETUP_WLEN_L;
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_SETUP;
    if (bm_req == USB_SETUP_DIR_HOST_TO_DEV && request == USB_REQ_SET_ADDRESS) {
      usb_handle_set_address(value_lo);
    } else if (bm_req == USB_SETUP_DIR_DEV_TO_HOST && request == USB_REQ_GET_DESCRIPTOR) {
      usb_handle_get_descriptor(is_usb2, true, value_hi, value_lo, length);
    } else if ((bm_req == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_RECIP_DEVICE) ||
                bm_req == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_RECIP_INTERFACE) ||
                bm_req == (USB_SETUP_DIR_DEV_TO_HOST | USB_SETUP_RECIP_ENDPOINT)) &&
               request == USB_REQ_GET_STATUS && length == 2) {
      DESC_BUF[0] = bm_req == USB_SETUP_DIR_DEV_TO_HOST ? 1 : 0;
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
    if (phase & USB_CTRL_PHASE_STAT_IN) REG_USB_DMA_TRIGGER = USB_DMA_STATUS_COMPLETE;
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_DATA_IN | USB_CTRL_PHASE_STAT_IN;
  } else if (phase & USB_CTRL_PHASE_DATA_OUT) {
    REG_USB_CTRL_PHASE = USB_CTRL_PHASE_DATA_OUT;
  }
}

void int0_isr(void) __interrupt(0) {
  if (!(REG_INT_USB_STATUS & INT_USB_GATE)) return;
  uint8_t status = REG_USB_PERIPH_STATUS;
  if (status & USB_PERIPH_BUS_RESET) {
    uint8_t event = REG_USB_PHY_CTRL_91D1;
    REG_USB_PHY_CTRL_91D1 = event;
  } else if (status & USB_PERIPH_CONTROL) {
    control();
  } else if (status & USB_PERIPH_LINK_EVENT) {
    uint8_t event = REG_BUF_CFG_9300;
    if (event & BUF_CFG_9300_SS_FAIL) {
      is_usb2 = 1;
      REG_CPU_MODE = CPU_MODE_USB2;
      REG_USB_PHY_CTRL_91C0 = 0x10;
    }
    REG_BUF_CFG_9300 = event;
  } else if (status & USB_PERIPH_ALT_LINK) {
    uint8_t event = REG_BUF_CFG_9301;
    REG_BUF_CFG_9301 = event;
  } else if (status & USB_PERIPH_EP_COMPLETE) {
    uint8_t event = REG_USB_EP_READY;
    REG_USB_EP_READY = event;
  }
}

void int1_isr(void) __interrupt(1) { }

void main(void) {
  IE = 0;
  DPX = 0;
  REG_UART_LCR &= (uint8_t)~LCR_PARITY_MASK;
  led_set_rgb(false, false, true);
  flash_init();

  REG_POWER_CTRL_92C6 = 0x05;
  REG_POWER_CTRL_92C7 = 0;
  REG_USB_CTRL_9201 &= (uint8_t)~0x03;
  REG_CLOCK_ENABLE |= 0x03;
  REG_USB_CTRL_920C &= (uint8_t)~0x03;
  REG_PHY_LINK_CONFIG_C20C |= 0x40;
  REG_PHY_LINK_CTRL_C208 &= (uint8_t)~0x10;
  REG_POWER_ENABLE |= 0x01;
  REG_PHY_POWER |= 0x04;
  REG_USB_PHY_CONFIG_9241 |= 0xD0;

  is_usb2 = 0;
  usb_phy_tune();
  usb_init_controller(0);
  IE = IE_EA | IE_EX0;
  REG_USB_POWER_CYCLE = 0;
  delay_ms(25);
  REG_USB_POWER_CYCLE = USB_POWER_CYCLE_TRIGGER;
  delay_ms(25);
  led_set_rgb(false, true, false);
  while (1) { }
}
