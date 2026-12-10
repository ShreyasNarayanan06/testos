#include "terminal.h"
#include "keyboard.h"
#include "heap.h"
#include "disk.h"
#include "rtos.h"
#include "string.h"

static void task_shell(void) {
    while (1) {
        if (keyboard_process_pending() == 0) {
            sys_yield();
        }
    }
}

static void task_monitor(void) {
    uint32_t last_t = 0xFFFFFFFFu, last_k = 0xFFFFFFFFu, last_sw = 0xFFFFFFFFu, last_w = 0xFFFFFFFFu;
    char bar[41];
    while (1) {
        uint32_t t  = rtos_timer_irqs;
        uint32_t k  = rtos_kbd_irqs;
        uint32_t sw = rtos_sw_irqs;
        uint32_t w  = rtos_worker_iters >> 4;
        if (t != last_t || k != last_k || sw != last_sw || w != last_w) {
            last_t = t; last_k = k; last_sw = sw; last_w = w;
            rtos_format_status(bar, sizeof(bar));
            terminal_draw_status_bar(bar, VGA_COLOR_YELLOW, VGA_COLOR_DARK_GREY);
        }
        sys_yield();
    }
}

static void task_worker(void) {
    while (1) {
        for (volatile int i = 0; i < 64; i++) {}
        rtos_worker_iters++;
        sys_yield();
    }
}

void kernel_main(void) {
    heap_init();
    terminal_clear_TE();
    terminal_draw_status_bar("RTOS booting...", VGA_COLOR_YELLOW, VGA_COLOR_DARK_GREY);
    terminal_writestring("testos-riscv v0.2 (RTOS + IRQ)\n");
    disk_init();
    terminal_enter();

    rtos_init();
    rtos_create_task("shell",   task_shell);
    rtos_create_task("monitor", task_monitor);
    rtos_create_task("worker",  task_worker);
    rtos_start();

    while (1) {}
}
