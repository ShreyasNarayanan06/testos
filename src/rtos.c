#include "rtos.h"
#include "mmio.h"
#include "keyboard.h"
#include <stddef.h>

extern void trap_entry(void);
extern void rtos_start_first_task(uint32_t first_sp);

struct tcb tasks[MAX_TASKS];
static uint32_t task_stacks[MAX_TASKS][STACK_WORDS] __attribute__((aligned(16)));
static int num_tasks = 0;

volatile int curr_task = 0;
volatile uint32_t rtos_timer_irqs = 0;
volatile uint32_t rtos_kbd_irqs   = 0;
volatile uint32_t rtos_sw_irqs    = 0;
volatile uint32_t rtos_ecalls     = 0;
volatile uint32_t rtos_worker_iters = 0;
volatile uint32_t rtos_last_ipc_x100 = 0;

static void task_exit(void) {
    while (1) {
        sys_yield();
    }
}

static uint64_t clint_read_mtime(void) {
    uint32_t hi1, lo, hi2;
    do {
        hi1 = mmio_read32(CLINT_MTIME_HI);
        lo  = mmio_read32(CLINT_MTIME_LO);
        hi2 = mmio_read32(CLINT_MTIME_HI);
    } while (hi1 != hi2);
    return ((uint64_t)hi1 << 32) | (uint64_t)lo;
}

static void clint_set_next_tick(uint32_t delta) {
    uint64_t target = clint_read_mtime() + (uint64_t)delta;
    mmio_write32(CLINT_MTIMECMP_HI, 0xFFFFFFFFu);
    mmio_write32(CLINT_MTIMECMP_LO, (uint32_t)(target & 0xFFFFFFFFu));
    mmio_write32(CLINT_MTIMECMP_HI, (uint32_t)(target >> 32));
}

static uint32_t schedule_next(uint32_t cur_sp) {
    tasks[curr_task].sp = cur_sp;
    for (int step = 1; step <= num_tasks; step++) {
        int nxt = curr_task + step;
        if (nxt >= num_tasks) nxt -= num_tasks;
        if (tasks[nxt].active) {
            if (nxt != curr_task) {
                curr_task = nxt;
                tasks[curr_task].switches++;
            }
            return tasks[curr_task].sp;
        }
    }
    return cur_sp;
}

uint32_t trap_dispatch(uint32_t mcause, uint32_t mepc, uint32_t sp) {
    uint32_t *frame = (uint32_t *)sp;

    if (mcause == 0x8000000Bu) {
        /* External IRQ: PS/2 keyboard FIFO non-empty */
        uint32_t ev;
        while ((ev = mmio_read32(KBD_KEY_EVENT)) & KBD_EV_VALID) {
            keyboard_enqueue_irq(ev);
            rtos_kbd_irqs++;
        }
        return sp;
    }

    if (mcause == 0x80000007u) {
        /* CLINT Timer IRQ: preemptive round-robin tick */
        rtos_timer_irqs++;
        clint_set_next_tick(TICK_DELTA);
        return schedule_next(sp);
    }

    if (mcause == 0x80000003u) {
        /* CLINT Software IRQ */
        mmio_write32(CLINT_MSIP, 0u);
        rtos_sw_irqs++;
        return sp;
    }

    if (mcause == 11u) {
        /* Synchronous M-mode ECALL */
        rtos_ecalls++;
        frame[0] = mepc + 4u;
        uint32_t sysno = frame[17]; /* a7 = x17 */
        if (sysno == SYS_YIELD) {
            return schedule_next(sp);
        }
        return sp;
    }

    return sp;
}

void rtos_init(void) {
    num_tasks = 0;
    curr_task = 0;
    for (int i = 0; i < MAX_TASKS; i++) {
        tasks[i].sp       = 0;
        tasks[i].name     = NULL;
        tasks[i].switches = 0;
        tasks[i].active   = 0;
    }
}

int rtos_create_task(const char *name, void (*entry)(void)) {
    if (num_tasks >= MAX_TASKS) return -1;
    int idx = num_tasks++;
    uint32_t *sp = &task_stacks[idx][STACK_WORDS];
    sp -= 32;
    for (int i = 0; i < 32; i++) sp[i] = 0;

    uint32_t gp_val = 0;
    asm volatile("mv %0, gp" : "=r"(gp_val));

    sp[0] = (uint32_t)entry;     /* mepc */
    sp[1] = (uint32_t)task_exit; /* ra */
    sp[3] = gp_val;              /* gp */

    tasks[idx].sp       = (uint32_t)sp;
    tasks[idx].name     = name;
    tasks[idx].switches = (idx == 0) ? 1u : 0u;
    tasks[idx].active   = 1;
    return idx;
}

void rtos_start(void) {
    uint32_t tv = (uint32_t)trap_entry;
    asm volatile("csrw mtvec, %0" : : "r"(tv));

    mmio_write32(CLINT_MSIP, 0u);
    clint_set_next_tick(TICK_DELTA);

    uint32_t mie_val = (1u << 11) | (1u << 7) | (1u << 3); /* MEIE | MTIE | MSIE */
    asm volatile("csrw mie, %0" : : "r"(mie_val));

    curr_task = 0;
    rtos_start_first_task(tasks[0].sp);
}

void sys_yield(void) {
    asm volatile(
        "li a7, 1\n"
        "ecall\n"
        : : : "a7", "memory"
    );
}

void sys_ecall_nop(void) {
    asm volatile(
        "li a7, 0\n"
        "ecall\n"
        : : : "a7", "memory"
    );
}

void rtos_trigger_sw_irq(void) {
    mmio_write32(CLINT_MSIP, 1u);
}

uint32_t read_mcycle(void) {
    uint32_t v;
    asm volatile("csrr %0, mcycle" : "=r"(v));
    return v;
}

uint32_t read_minstret(void) {
    uint32_t v;
    asm volatile("csrr %0, minstret" : "=r"(v));
    return v;
}

static void fmt_str(char *buf, int *pos, int max_len, const char *s) {
    for (int i = 0; s[i] != '\0' && *pos < max_len - 1; i++) {
        buf[(*pos)++] = s[i];
    }
}

static void fmt_u32(char *buf, int *pos, int max_len, uint32_t n) {
    static const uint32_t pow10[10] = {
        1000000000u, 100000000u, 10000000u, 1000000u, 100000u,
        10000u, 1000u, 100u, 10u, 1u
    };
    if (n == 0) {
        if (*pos < max_len - 1) buf[(*pos)++] = '0';
        return;
    }
    int started = 0;
    for (int i = 0; i < 10; i++) {
        uint32_t d = 0, p = pow10[i];
        while (n >= p) { n -= p; d++; }
        if (d > 0 || started) {
            started = 1;
            if (*pos < max_len - 1) buf[(*pos)++] = (char)('0' + d);
        }
    }
}

uint32_t rtos_udiv32(uint32_t num, uint32_t den) {
    if (den == 0u) return 0u;
    uint32_t quot = 0u;
    uint32_t rem  = 0u;
    for (int i = 31; i >= 0; i--) {
        rem = (rem << 1) | ((num >> i) & 1u);
        if (rem >= den) {
            rem  -= den;
            quot |= (1u << i);
        }
    }
    return quot;
}

void rtos_format_status(char *out, int max_len) {
    int pos = 0;
    uint32_t ipc = rtos_last_ipc_x100;
    uint32_t whole = 0u;
    while (ipc >= 100u) {
        ipc -= 100u;
        whole++;
    }
    uint32_t tens = 0u;
    while (ipc >= 10u) {
        ipc -= 10u;
        tens++;
    }
    fmt_str(out, &pos, max_len, "RTOS T:");
    fmt_u32(out, &pos, max_len, rtos_timer_irqs);
    fmt_str(out, &pos, max_len, " K:");
    fmt_u32(out, &pos, max_len, rtos_kbd_irqs);
    fmt_str(out, &pos, max_len, " SW:");
    fmt_u32(out, &pos, max_len, rtos_sw_irqs);
    fmt_str(out, &pos, max_len, " IPC:");
    fmt_u32(out, &pos, max_len, whole);
    if (pos < max_len - 1) out[pos++] = '.';
    if (pos < max_len - 1) out[pos++] = (char)('0' + tens);
    if (pos < max_len - 1) out[pos++] = (char)('0' + ipc);
    out[pos] = '\0';
}
