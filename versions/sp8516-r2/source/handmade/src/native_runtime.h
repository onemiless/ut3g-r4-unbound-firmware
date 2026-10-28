#ifndef NATIVE_RUNTIME_H
#define NATIVE_RUNTIME_H

#include "types.h"

void native_runtime_start_probe(void);
void native_runtime_run(void);
void supervisor_usb_irq(uint8_t periph_status);
void native_runtime_usb_irq(uint8_t periph_status);
void native_runtime_int1_irq(void);
void native_runtime_quiesce(void);

#endif /* NATIVE_RUNTIME_H */
