#pragma once
#include <stdint.h>

#define MAX_TASKS   3
#define STACK_WORDS 512u
#define TICK_DELTA  150u

#define SYS_NOP   0u
#define SYS_YIELD 1u

struct tcb {
    uint32_t sp;
    const char *name;
    uint32_t switches;
    int active;
};

extern struct tcb tasks[MAX_TASKS];
extern volatile int curr_task;
extern volatile uint32_t rtos_timer_irqs;
extern volatile uint32_t rtos_kbd_irqs;
extern volatile uint32_t rtos_sw_irqs;
extern volatile uint32_t rtos_ecalls;
extern volatile uint32_t rtos_worker_iters;
extern volatile uint32_t rtos_last_ipc_x100;

void rtos_init(void);
int  rtos_create_task(const char *name, void (*entry)(void));
void rtos_start(void);
void sys_yield(void);
void sys_ecall_nop(void);
void rtos_trigger_sw_irq(void);
uint32_t read_mcycle(void);
uint32_t read_minstret(void);
uint32_t rtos_udiv32(uint32_t num, uint32_t den);
void rtos_format_status(char *out, int max_len);
