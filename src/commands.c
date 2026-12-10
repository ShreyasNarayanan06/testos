#include <stddef.h>
#include "mmio.h"
#include "terminal.h"
#include "string.h"
#include "disk.h"
#include "textedit.h"
#include "commands.h"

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
    terminal_writestring("Available Commands:");
    terminal_enter_no_prompt();
    terminal_writestring("help      - show commands");
    terminal_enter_no_prompt();
    terminal_writestring("clear     - clear screen");
    terminal_enter_no_prompt();
    terminal_writestring("echo <t>  - print text");
    terminal_enter_no_prompt();
    terminal_writestring("info      - OS version info");
    terminal_enter_no_prompt();
    terminal_writestring("usr       - current user");
    terminal_enter_no_prompt();
    terminal_writestring("theme <c> - red/blue/green/black/...");
    terminal_enter_no_prompt();
    terminal_writestring("te        - text editor (Ctrl+Q save)");
    terminal_enter_no_prompt();
    terminal_writestring("ls        - list RAM-disk files");
    terminal_enter_no_prompt();
    terminal_writestring("cat <f>   - print file contents");
    terminal_enter_no_prompt();
    terminal_writestring("uptime    - CLINT mtime ticks");
    terminal_enter_no_prompt();
    terminal_writestring("shutdown  - flush disk & halt CPU");
    terminal_enter();
}

static void command_echo(void) {
    terminal_enter_no_prompt();
    terminal_writestring(arg);
    terminal_enter();
}

void command_info(void) {
    terminal_enter_no_prompt();
    terminal_writestring("testos-riscv | v0.1 | naray");
    terminal_enter();
}

void command_usr(void) {
    terminal_enter_no_prompt();
    terminal_writestring("User: naray");
    terminal_enter();
}

void command_shutdown(void) {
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
    } else if (curr_size == 0) {
        terminal_enter();
    } else {
        terminal_enter_no_prompt();
        terminal_writestring("Command Not Found: ");
        terminal_writestring(command_buffer);
        terminal_enter();
    }
}
