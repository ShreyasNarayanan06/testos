#include "mmio.h"
#include "terminal.h"
#include "keyboard.h"
#include "heap.h"
#include "disk.h"
#include "rtos.h"
#include "string.h"

#define GRAPH_BORDER_Y 216u
#define GRAPH_TOP_Y    217u
#define GRAPH_REF_Y    228u
#define GRAPH_BOT_Y    240u
#define GRAPH_COLS     80u

static inline uint32_t gpack4(uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3) {
    return (uint32_t)b0 | ((uint32_t)b1 << 8) | ((uint32_t)b2 << 16) | ((uint32_t)b3 << 24);
}

static void ipc_graph_init(void) {
    volatile uint32_t *fb32 = (volatile uint32_t *)FRAMEBUFFER_BASE;
    uint32_t border_w = gpack4(VGA_COLOR_DARK_GREY, VGA_COLOR_DARK_GREY,
                               VGA_COLOR_DARK_GREY, VGA_COLOR_DARK_GREY);
    uint32_t ref_w    = gpack4(VGA_COLOR_DARK_GREY, VGA_COLOR_DARK_GREY,
                               VGA_COLOR_BLACK, VGA_COLOR_BLACK);

    uint32_t row_border = GRAPH_BORDER_Y * (FB_WIDTH >> 2);
    for (uint32_t c = 0; c < GRAPH_COLS; c++) {
        fb32[row_border + c] = border_w;
    }

    for (uint32_t y = GRAPH_TOP_Y; y < GRAPH_BOT_Y; y++) {
        uint32_t row_off = y * (FB_WIDTH >> 2);
        uint32_t w = (y == GRAPH_REF_Y) ? ref_w : 0u;
        for (uint32_t c = 0; c < GRAPH_COLS; c++) {
            fb32[row_off + c] = w;
        }
    }
}

static void ipc_graph_plot_col(uint32_t col, uint32_t ipc_x100) {
    volatile uint32_t *fb32 = (volatile uint32_t *)FRAMEBUFFER_BASE;
    uint32_t h = rtos_udiv32(ipc_x100 * 11u + 50u, 100u);
    if (h > 22u) h = 22u;
    uint32_t bar_top = GRAPH_BOT_Y - h;

    uint8_t color = (ipc_x100 >= 100u) ? VGA_COLOR_LIGHT_GREEN :
                    (ipc_x100 >= 60u)  ? VGA_COLOR_YELLOW :
                                         VGA_COLOR_LIGHT_RED;

    uint32_t bar_w  = gpack4(color, color, color, VGA_COLOR_BLACK);
    uint32_t ref_w  = gpack4(VGA_COLOR_DARK_GREY, VGA_COLOR_DARK_GREY,
                             VGA_COLOR_BLACK, VGA_COLOR_BLACK);
    uint32_t next_c = (col + 1u == GRAPH_COLS) ? 0u : col + 1u;
    uint32_t cur_w  = gpack4(VGA_COLOR_WHITE, VGA_COLOR_BLACK, VGA_COLOR_BLACK, VGA_COLOR_BLACK);
    uint32_t cur_rw = gpack4(VGA_COLOR_WHITE, VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK, VGA_COLOR_BLACK);

    for (uint32_t y = GRAPH_TOP_Y; y < GRAPH_BOT_Y; y++) {
        uint32_t row_off = y * (FB_WIDTH >> 2);
        fb32[row_off + col]    = (y >= bar_top) ? bar_w : ((y == GRAPH_REF_Y) ? ref_w : 0u);
        fb32[row_off + next_c] = (y == GRAPH_REF_Y) ? cur_rw : cur_w;
    }
}

static void task_shell(void) {
    while (1) {
        if (keyboard_process_pending() == 0) {
            sys_yield();
        }
    }
}

static void task_monitor(void) {
    uint32_t last_t = 0xFFFFFFFFu, last_k = 0xFFFFFFFFu, last_sw = 0xFFFFFFFFu, last_ipc = 0xFFFFFFFFu;
    char bar[41];
    while (1) {
        uint32_t t   = rtos_timer_irqs;
        uint32_t k   = rtos_kbd_irqs;
        uint32_t sw  = rtos_sw_irqs;
        uint32_t ipc = rtos_last_ipc_x100;
        if (t != last_t || k != last_k || sw != last_sw || ipc != last_ipc) {
            last_t = t; last_k = k; last_sw = sw; last_ipc = ipc;
            rtos_format_status(bar, sizeof(bar));
            terminal_draw_status_bar(bar, VGA_COLOR_YELLOW, VGA_COLOR_DARK_GREY);
        }
        sys_yield();
    }
}

static void task_worker(void) {
    uint32_t prev_cyc  = read_mcycle();
    uint32_t prev_inst = read_minstret();
    uint32_t col = 0;

    while (1) {
        uint32_t cyc  = read_mcycle();
        uint32_t inst = read_minstret();
        uint32_t d_cyc  = cyc - prev_cyc;
        uint32_t d_inst = inst - prev_inst;

        if (d_cyc >= 16384u) {
            if (d_inst > 40000000u) {
                d_inst >>= 8;
                d_cyc  >>= 8;
            }
            uint32_t ipc_x100 = rtos_udiv32(d_inst * 100u, d_cyc);
            rtos_last_ipc_x100 = ipc_x100;
            ipc_graph_plot_col(col, ipc_x100);
            col = (col + 1u == GRAPH_COLS) ? 0u : col + 1u;
            rtos_worker_iters++;
            prev_cyc  = cyc;
            prev_inst = inst;
        }
        sys_yield();
    }
}

void kernel_main(void) {
    heap_init();
    terminal_clear_TE();
    terminal_draw_status_bar("RTOS booting...", VGA_COLOR_YELLOW, VGA_COLOR_DARK_GREY);
    ipc_graph_init();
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
