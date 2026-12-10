.section .text.boot, "ax"
.align 4
.global _start
.global reboot_cpu

_start:
    la sp, _stack_top
    mv s0, sp
    .option push
    .option norelax
    la gp, __global_pointer$
    .option pop

    /* Zero .bss */
    la t0, _fbss
    la t1, _ebss
1:
    bgeu t0, t1, 2f
    sw zero, 0(t0)
    addi t0, t0, 4
    j 1b
2:
    call kernel_main

halt_loop:
    wfi
    j halt_loop

reboot_cpu:
    j _start
