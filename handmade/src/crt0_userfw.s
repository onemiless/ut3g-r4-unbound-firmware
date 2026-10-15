; Relocated userfw startup. Recovery bootstub vectors trampoline to 0x2400+.

    .module crt0_userfw
    .globl  _main
    .globl  _int0_isr
    .globl  _int1_isr
    .globl  __start__stack

    .area   VECTOR  (ABS,CODE)

    .org    0x2400
__reset:
    ljmp    __sdcc_program_startup

    .org    0x2403
__ext0_vector:
    ljmp    _int0_isr

    .org    0x240B
    ljmp    _int1_isr

    .org    0x2413
__ext1_vector:
    ljmp    _int1_isr

    .org    0x241B
    reti

    .org    0x2423
    reti

    .org    0x242B
    reti

    .area   HOME    (CODE)
__sdcc_program_startup:
    mov     r0, #0xff
    clr     a
clear_ram_loop:
    mov     @r0, a
    djnz    r0, clear_ram_loop

    mov     sp, #(__start__stack - 1)
    mov     0x96, #0x00
    mov     0xA8, #0x00
    ljmp    _main

    .area   GSINIT  (CODE)
    .area   GSFINAL (CODE)
    .area   HOME    (CODE)
