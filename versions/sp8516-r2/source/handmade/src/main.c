/*
 * ASM2464PD USB 3.0/USB4 Vendor-Class Firmware
 * Bulk IN/OUT via MSC engine, control transfers for enumeration + vendor cmds.
 */

#include "types.h"
#include "util.h"
#include "registers.h"
#if defined(RECOVERY_RAW_ONLY) && !defined(RECOVERY_USERFW)
#error RECOVERY_RAW_ONLY requires RECOVERY_USERFW
#endif
#if defined(RECOVERY_RAW_ONLY) && defined(RECOVERY_DUAL_PERSONA)
#error RECOVERY_RAW_ONLY and RECOVERY_DUAL_PERSONA are mutually exclusive
#endif
#if defined(RECOVERY_RAW_ONLY) && defined(NATIVE_ONLY_DIAGNOSTIC)
#error RECOVERY_RAW_ONLY and NATIVE_ONLY_DIAGNOSTIC are mutually exclusive
#endif

#ifndef RECOVERY_RAW_ONLY
#include "usb4_state.h"
#endif
#include "boot_mode.h"
#include "boot_mode.inc"
#include "event_trace.h"
#include "hotplug_shadow.h"
#ifndef RECOVERY_RAW_ONLY
#include "attach_supervisor.h"
#include "native_failure_journal.h"
#endif
#include "reset_domain.h"
#include "raw_runtime.h"
#ifndef RECOVERY_RAW_ONLY
#include "native_runtime.h"
#endif
#ifdef RECOVERY_USERFW
#include "recovery_handoff.h"
#endif
#ifdef FACTORY_FRONT_CHAINLOAD_RAW
#include "factory_front_handoff.h"
#endif
#include "usb.h"
#include "gpio.h"

__sfr __at(0x93) DPX;   /* DPTR bank select — DPX=1 accesses internal PHY regs */
__sfr __at(0xA8) IE;
__sfr __at(0x88) TCON;

#define IE_EX1  0x04
#define IE_ET0  0x02
#define IE_EX0  0x01

void uart_putc(uint8_t ch) { REG_UART_THR = ch; }
void uart_puts(__code const char *str) { while (*str) uart_putc(*str++); }
static void uart_puthex(uint8_t val) {
  static __code const char hex[] = "0123456789ABCDEF";
  uart_putc(hex[val >> 4]);
  uart_putc(hex[val & 0x0F]);
}

#define TIMER1_MODE_HALF_MS     0x04U
/* Millisecond busy-sleep on Timer1; must never touch the CC10-CC13 PHY/PD mailbox. */
static void sleep(uint16_t milliseconds) {
  REG_TIMER1_CSR = TIMER_CSR_CLEAR;
  REG_TIMER1_CSR = TIMER_CSR_EXPIRED;
  REG_TIMER1_DIV = (REG_TIMER1_DIV & 0xF8) | TIMER1_MODE_HALF_MS;
  uint16_t threshold = 2*milliseconds;
  REG_TIMER1_THRESHOLD_HI = threshold >> 8;
  REG_TIMER1_THRESHOLD_LO = threshold & 0xFF;
  REG_TIMER1_CSR = TIMER_CSR_ENABLE;
  { uint32_t g = 0; while (!(REG_TIMER1_CSR & TIMER_CSR_EXPIRED) && ++g < 4000000UL); }
}

static uint8_t is_usb2;

#include "pcie_pio.h"
#include "pcie_tuning.h"
#include "i2c.h"
#ifndef RECOVERY_RAW_ONLY
#include "pd.h"
/* sb.h uses this USB4 UART-drain leaf; its implementation remains in usb4.h
 * after the sideband declarations it depends on. */
static void u4c_uart_drain_wait(void);
#include "sb.h"
#include "usb4.h"
#include "usb4_lanebond.h"
#include "attach_supervisor.inc"
#else
#include "recovery_raw_canonical.inc"
#endif
#ifdef RECOVERY_DUAL_PERSONA
#include "native_failure_journal.inc"
#endif
#if defined(RECOVERY_USERFW) && !defined(RECOVERY_DUAL_PERSONA)
#include "event_trace.inc"
#endif
#ifdef RECOVERY_USERFW
#include "hotplug_shadow.inc"
#endif

#include "reset_domain.inc"
#include "raw_runtime.inc"
#ifndef RECOVERY_RAW_ONLY
#include "native_runtime.inc"
#endif
#ifdef RECOVERY_USERFW
#include "recovery_handoff.inc"
#endif

void int0_isr(void) __interrupt(0) {
  uint8_t int0_type = REG_INT_USB_STATUS;
  if (int0_type & INT_USB_GATE) {
    uint8_t periph_status = REG_USB_PERIPH_STATUS;
#ifdef RECOVERY_RAW_ONLY
    raw_runtime_usb_irq(periph_status);
#else
    boot_persona_t persona = boot_mode_current_persona();
    if (persona == BOOT_PERSONA_RAW) raw_runtime_usb_irq(periph_status);
    else if (persona == BOOT_PERSONA_NATIVE) native_runtime_usb_irq(periph_status);
    else supervisor_usb_irq(periph_status);
#endif
  }
  if (int0_type & INT_USB_CTRL_PENDING) {
#ifdef RECOVERY_RAW_ONLY
    raw_runtime_aux_irq();
#else
    if (boot_mode_current_persona() == BOOT_PERSONA_RAW) raw_runtime_aux_irq();
    else reset_domain_restart_supervisor(RESET_REASON_NATIVE_RECOVERY_FAILED);
#endif
  }
  if (int0_type & ~(INT_USB_GATE | INT_USB_CTRL_PENDING)) {
    uart_puts("[UNHANDLED INT0 TYPE ");
    uart_puthex(int0_type);
    uart_puts("]\n");
  }
}

/* INT1 / EX1: the PD / USB4 / system interrupt aggregate (C806/C80A/EC06). */
void int1_isr(void) __interrupt(1) {
  uint8_t saved_dpx = DPX;
  DPX = 0x00;
#ifdef RECOVERY_RAW_ONLY
  if (REG_CPU_EXEC_STATUS_2 & CPU_EXEC_STATUS_2_INT)
    REG_CPU_EXEC_STATUS_2 = CPU_EXEC_STATUS_2_INT;
#else
  if (boot_mode_current_persona() == BOOT_PERSONA_RAW) {
    if (REG_CPU_EXEC_STATUS_2 & CPU_EXEC_STATUS_2_INT)
      REG_CPU_EXEC_STATUS_2 = CPU_EXEC_STATUS_2_INT;
  } else {
    native_runtime_int1_irq();
  }
#endif
  DPX = saved_dpx;
}

void main(void) {

  // without this, UART has parity
  REG_UART_LCR &= ~LCR_PARITY_MASK;

  uart_puts("\n[BOOT]\n");
  led_set_rgb(false, false, true);

  // flash controller — needed for the USB serial OTP read on enumeration
  flash_init();
#ifdef RECOVERY_USERFW
  event_trace_init();
  hotplug_shadow_init();
#endif

  boot_persona_t requested_persona = boot_mode_consume_cookie();
#ifdef RECOVERY_USERFW
#ifdef RECOVERY_DUAL_PERSONA
  {
    boot_persona_t recovery_requested = recovery_handoff_take_persona();
    if (requested_persona != BOOT_PERSONA_RAW)
      requested_persona = recovery_requested;
  }
#else
  requested_persona = recovery_handoff_take_persona();
#endif
#ifdef RECOVERY_RAW_ONLY
  if (requested_persona != BOOT_PERSONA_RAW) {
    recovery_handoff_hold_unsupported_mode();
    while (1) { }
  }
#endif
  if (requested_persona == BOOT_PERSONA_RAW) boot_mode_commit_raw_handoff();
#ifdef FACTORY_FRONT_CHAINLOAD_RAW
  if (!factory_front_state_valid() ||
      FACTORY_FRONT_STATE.stage != FACTORY_FRONT_STAGE_RAW_READY) {
    IE = 0;
    while (1) { }
  }
  factory_front_state_commit(FACTORY_FRONT_STAGE_RAW_ACTIVE);
#endif
#endif
#ifdef NATIVE_ONLY_DIAGNOSTIC
  /* Offline/bench-only seam: isolate Native runtime bring-up from automatic
   * protocol classification. Persistent targets remain disabled. */
  boot_mode_force_native_diagnostic();
  requested_persona = BOOT_PERSONA_NATIVE;
#endif
#ifndef RECOVERY_RAW_ONLY
  if (requested_persona == BOOT_PERSONA_RAW) {
    u4_cfg.mode_flag = USB4_MODE_USB3_DIRECT;
  } else {
    u4_cfg.mode_flag = USB4_MODE_FLAGS;
  }
#endif
  uart_puts("[Persona ");
  uart_puthex((uint8_t)boot_mode_current_persona());
  uart_puts(" Reason ");
  uart_puthex((uint8_t)boot_mode_last_reason());
  uart_puts(" Gen ");
  uart_puthex(boot_mode_last_generation());
  uart_puts("]\n");
  uart_puts("[Mode ");
#ifdef RECOVERY_RAW_ONLY
  uart_puthex(0x01);
#else
  uart_puthex(u4_cfg.mode_flag);
#endif
  uart_puts("]\n");
#ifndef RECOVERY_RAW_ONLY
  u4_entered_usb_mode = 0;
  attach_supervisor_init();
#endif
#ifdef RECOVERY_DUAL_PERSONA
  if (IS_USB4()) native_failure_journal_begin();
#endif
#ifdef RECOVERY_USERFW
  event_trace_record(EVENT_TRACE_EVENT_BOOT, REG_USB_PERIPH_STATUS);
#endif

#ifdef RECOVERY_DIAG_STOP_AFTER_SELECT
  while (1) { }
#endif

#ifdef RECOVERY_RAW_ONLY
  recovery_handoff_prepare_raw_power_domain();
  raw_runtime_start();
#else
  if (IS_USB4()) {
#ifdef RECOVERY_USERFW
    recovery_handoff_prepare_native_power_domain();
#endif
    native_runtime_start_probe();
  } else {
#ifdef RECOVERY_USERFW
    recovery_handoff_prepare_raw_power_domain();
#endif
    raw_runtime_start();
  }
#endif

#ifdef RECOVERY_DIAG_STOP_AFTER_RUNTIME
  while (1) { }
#endif

  // enable interrupts (EX1 = PD/USB4 INT1)
#ifdef RECOVERY_DIAG_NO_INTERRUPTS
  IE = 0;
#else
#ifdef RECOVERY_RAW_ONLY
  IE = (uint8_t)(IE_EA | IE_EX0);
#else
  IE = (uint8_t)(IE_EA | IE_EX0 | (IS_USB4() ? (IE_EX1 | IE_ET0) : 0));
#endif
#endif

#ifdef RECOVERY_USERFW
#ifdef RECOVERY_DUAL_PERSONA
  if (IS_USB4()) native_failure_journal_checkpoint(NATIVE_STAGE_USB_REATTACH_BEGIN);
#endif
  recovery_handoff_reattach_usb();
#ifdef RECOVERY_DUAL_PERSONA
  if (IS_USB4()) native_failure_journal_checkpoint(NATIVE_STAGE_USB_REATTACH_DONE);
#endif
#endif

#ifdef RECOVERY_DIAG_STOP_AFTER_REATTACH
  while (1) { }
#endif

  // INA231 power monitor: init in both modes so the 0xC0 hw_status vendor
  // request works over USB3 and over the USB4-tunneled USB function.
#ifndef RECOVERY_USERFW
  i2c_init();
  ina231_init();
#endif

#ifdef RECOVERY_RAW_ONLY
  while (1) {
    sleep(1);
    event_trace_poll();
    hotplug_shadow_poll();
    raw_runtime_service_auto_f3();
  }
#else
  if (IS_USB4()) native_runtime_run();
  else {
#ifdef RECOVERY_USERFW
    while (1) {
      sleep(1);
      event_trace_poll();
      hotplug_shadow_poll();
      raw_runtime_service_auto_f3();
    }
#else
    while (1) { }
#endif
  }
#endif
}
