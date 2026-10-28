#include "types.h"
#include "registers.h"
#include "gpio.h"

__sfr __at(0x93) DPX;
__sfr __at(0xA8) IE;

void int0_isr(void) __interrupt(0) { }
void int1_isr(void) __interrupt(1) { }

void main(void) {
  IE = 0;
  DPX = 0;
  REG_UART_LCR &= (uint8_t)~LCR_PARITY_MASK;
  led_set_rgb(true, false, true);
  while (1) { }
}
