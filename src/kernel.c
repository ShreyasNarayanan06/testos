#include "terminal.h"
#include "keyboard.h"
#include "heap.h"
#include "disk.h"

void kernel_main(void) {
    heap_init();
    terminal_clear_TE();
    terminal_writestring("testos-riscv v0.1 (RV32IM)\n");
    disk_init();
    terminal_enter();

    while (1) {
        keyboard_poll();
    }
}
