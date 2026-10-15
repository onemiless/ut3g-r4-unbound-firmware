#ifndef RAW_RUNTIME_H
#define RAW_RUNTIME_H

#include "types.h"

void raw_runtime_start(void);
void raw_runtime_pcie_power_on(void);
void raw_runtime_pcie_power_off(void);
void raw_runtime_usb_irq(uint8_t periph_status);
void raw_runtime_aux_irq(void);
void raw_runtime_quiesce(void);

#endif /* RAW_RUNTIME_H */
