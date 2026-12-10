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
    terminal_writestring("  theme <c> | te | ls | cat <f> | ps");
    terminal_enter_no_prompt();
    terminal_writestring("  irqtest | spike | uptime | shutdown");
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

static void command_spike(void) {
    terminal_enter_no_prompt();
    terminal_writestring("Running high-ILP ALU burst...");

    uint32_t c0 = read_mcycle();
    uint32_t i0 = read_minstret();

    uint32_t cnt = 30000u;
    asm volatile(
        "li t0, 1\n"
        "li t1, 2\n"
        "li t2, 3\n"
        "li t3, 4\n"
        "li t4, 5\n"
        "li t5, 6\n"
        "1:\n"
        "addi t0, t0, 1\n"
        "addi t1, t1, 2\n"
        "addi t2, t2, 3\n"
        "addi t3, t3, 4\n"
        "addi t4, t4, 5\n"
        "addi t5, t5, 6\n"
        "xor  t0, t0, t1\n"
        "add  t1, t1, t2\n"
        "sub  t2, t2, t3\n"
        "xor  t3, t3, t4\n"
        "add  t4, t4, t5\n"
        "sub  t5, t5, t0\n"
        "addi t0, t0, 7\n"
        "addi t1, t1, 8\n"
        "addi t2, t2, 9\n"
        "addi t3, t3, 10\n"
        "addi t4, t4, 11\n"
        "addi t5, t5, 12\n"
        "add  t0, t0, t3\n"
        "add  t1, t1, t4\n"
        "add  t2, t2, t5\n"
        "xor  t3, t3, t0\n"
        "xor  t4, t4, t1\n"
        "xor  t5, t5, t2\n"
        "addi %0, %0, -1\n"
        "bnez %0, 1b\n"
        : "+r"(cnt)
        :
        : "t0", "t1", "t2", "t3", "t4", "t5"
    );

    uint32_t c1 = read_mcycle();
    uint32_t i1 = read_minstret();
    uint32_t d_cyc  = c1 - c0;
    uint32_t d_inst = i1 - i0;
    uint32_t sc_inst = d_inst;
    uint32_t sc_cyc  = d_cyc;
    if (sc_inst > 40000000u) {
        sc_inst >>= 8;
        sc_cyc  >>= 8;
    }
    uint32_t ipc = rtos_udiv32(sc_inst * 100u, sc_cyc);
    uint32_t whole = 0u, tens = 0u;
    while (ipc >= 100u) { ipc -= 100u; whole++; }
    while (ipc >= 10u)  { ipc -= 10u;  tens++;  }

    terminal_enter_no_prompt();
    terminal_writestring("spike: IPC=");
    terminal_writenumber(whole);
    terminal_putchar('.');
    terminal_putchar((char)('0' + tens));
    terminal_putchar((char)('0' + ipc));
    terminal_enter_no_prompt();
    terminal_writestring("  cyc=");
    terminal_writenumber(d_cyc);
    terminal_writestring(" inst=");
    terminal_writenumber(d_inst);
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
    } else if (str_cmp(command, "spike")) {
        command_spike();
    } else if (curr_size == 0) {
        terminal_enter();
    } else {
        terminal_enter_no_prompt();
        terminal_writestring("Command Not Found: ");
        terminal_writestring(command_buffer);
        terminal_enter();
    }
}
