#include <stddef.h>
#include "mmio.h"
#include "terminal.h"
#include "string.h"
#include "disk.h"
#include "textedit.h"
#include "commands.h"
#include "rtos.h"

char command_buffer[128];
size_t curr_size = 0;

static char command[128];
static char arg[128];

static void parse_input(void) {
    int argflag = 0;
    int cmd_idx = 0;
    int arg_idx = 0;

    for (size_t i = 0; i < curr_size; i++) {
        if (command_buffer[i] == ' ' && !argflag) {
            argflag = 1;
            continue;
        }
        if (!argflag) {
            command[cmd_idx++] = command_buffer[i];
        } else {
            arg[arg_idx++] = command_buffer[i];
        }
    }
    command[cmd_idx] = '\0';
    arg[arg_idx]     = '\0';
}

void command_help(void) {
    terminal_enter_no_prompt();
    terminal_writestring("Commands: help clear echo info usr");
    terminal_enter_no_prompt();
    terminal_writestring("  theme <c> | te | ls | cat <f>");
    terminal_enter_no_prompt();
    terminal_writestring("  ps | irqtest | uptime | shutdown");
    terminal_enter();
}

static void command_echo(void) {
    terminal_enter_no_prompt();
    terminal_writestring(arg);
    terminal_enter();
}

void command_info(void) {
    terminal_enter_no_prompt();
    terminal_writestring("testos-riscv | RTOS+IRQ | naray");
    terminal_enter();
}

void command_usr(void) {
    terminal_enter_no_prompt();
    terminal_writestring("User: naray");
    terminal_enter();
}

void command_shutdown(void) {
    asm volatile("csrci mstatus, 8");
    char bar[41];
    rtos_format_status(bar, sizeof(bar));
    terminal_draw_status_bar(bar, VGA_COLOR_YELLOW, VGA_COLOR_DARK_GREY);

    terminal_enter_no_prompt();
    terminal_writestring("Shutting down...");
    terminal_enter_no_prompt();
    disk_write(1, 1, (uint16_t *)sb);
    asm volatile("wfi");
    while (1) { asm volatile("wfi"); }
}

static void command_theme(void) {
    if (str_cmp(arg, "red")) {
        terminal_set_background(VGA_COLOR_RED);
    } else if (str_cmp(arg, "blue")) {
        terminal_set_background(VGA_COLOR_BLUE);
    } else if (str_cmp(arg, "green")) {
        terminal_set_background(VGA_COLOR_GREEN);
    } else if (str_cmp(arg, "magenta")) {
        terminal_set_background(VGA_COLOR_MAGENTA);
    } else if (str_cmp(arg, "cyan")) {
        terminal_set_background(VGA_COLOR_CYAN);
    } else if (str_cmp(arg, "white")) {
        terminal_set_background(VGA_COLOR_WHITE);
    } else if (str_cmp(arg, "black")) {
        terminal_set_background(VGA_COLOR_BLACK);
    }
    terminal_enter();
}

static void command_ls(void) {
    terminal_enter_no_prompt();
    fs_list();
    terminal_enter();
}

static void command_cat(void) {
    terminal_enter_no_prompt();
    if (fs_read_file(arg) != 0) {
        terminal_writestring("File not found: ");
        terminal_writestring(arg);
    }
    terminal_enter();
}

static void command_uptime(void) {
    uint32_t ticks = mmio_read32(CLINT_MTIME_LO);
    terminal_enter_no_prompt();
    terminal_writestring("mtime ticks: ");
    terminal_writenumber(ticks);
    terminal_enter();
}

static void command_ps(void) {
    terminal_enter_no_prompt();
    for (int i = 0; i < MAX_TASKS; i++) {
        if (!tasks[i].active) continue;
        terminal_writestring("PID ");
        terminal_writenumber((uint32_t)i);
        terminal_putchar(' ');
        terminal_writestring(tasks[i].name);
        terminal_writestring(" sw=");
        terminal_writenumber(tasks[i].switches);
        terminal_enter_no_prompt();
    }
    terminal_writestring("IRQ T=");
    terminal_writenumber(rtos_timer_irqs);
    terminal_writestring(" K=");
    terminal_writenumber(rtos_kbd_irqs);
    terminal_writestring(" SW=");
    terminal_writenumber(rtos_sw_irqs);
    terminal_writestring(" EC=");
    terminal_writenumber(rtos_ecalls);
    terminal_enter_no_prompt();
    terminal_writestring("cyc=");
    terminal_writenumber(read_mcycle());
    terminal_writestring(" inst=");
    terminal_writenumber(read_minstret());
    terminal_enter();
}

static void command_irqtest(void) {
    uint32_t sw0 = rtos_sw_irqs;
    uint32_t ec0 = rtos_ecalls;

    rtos_trigger_sw_irq();
    for (volatile int i = 0; i < 64 && rtos_sw_irqs == sw0; i++) {}
    sys_ecall_nop();

    uint32_t sw1 = rtos_sw_irqs;
    uint32_t ec1 = rtos_ecalls;

    terminal_enter_no_prompt();
    terminal_writestring("SW IRQ: ");
    terminal_writenumber(sw0);
    terminal_writestring("->");
    terminal_writenumber(sw1);
    terminal_writestring(" ECALL: ");
    terminal_writenumber(ec0);
    terminal_writestring("->");
    terminal_writenumber(ec1);
    terminal_enter_no_prompt();
    terminal_writestring((sw1 > sw0 && ec1 > ec0) ? "irqtest: PASS" : "irqtest: FAIL");
    terminal_enter();
}

void check_command(void) {
    parse_input();

    if (str_cmp(command_buffer, "clear")) {
        terminal_clear();
    } else if (str_cmp(command_buffer, "help")) {
        command_help();
    } else if (str_cmp(command, "echo")) {
        command_echo();
    } else if (str_cmp(command, "info")) {
        command_info();
    } else if (str_cmp(command, "usr")) {
        command_usr();
    } else if (str_cmp(command, "shutdown")) {
        command_shutdown();
    } else if (str_cmp(command, "theme")) {
        command_theme();
    } else if (str_cmp(command, "te")) {
        textedit();
    } else if (str_cmp(command, "ls")) {
        command_ls();
    } else if (str_cmp(command, "cat")) {
        command_cat();
    } else if (str_cmp(command, "uptime")) {
        command_uptime();
    } else if (str_cmp(command, "ps")) {
        command_ps();
    } else if (str_cmp(command, "irqtest")) {
        command_irqtest();
    } else if (curr_size == 0) {
        terminal_enter();
    } else {
        terminal_enter_no_prompt();
        terminal_writestring("Command Not Found: ");
        terminal_writestring(command_buffer);
        terminal_enter();
    }
}
