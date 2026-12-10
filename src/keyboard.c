#include <stdint.h>
#include "mmio.h"
#include "keyboard.h"
#include "terminal.h"
#include "commands.h"
#include "buffer.h"
#include "textedit.h"

extern void reboot_cpu(void);

#define KBD_RING_SIZE 256u
static volatile uint32_t kbd_ring[KBD_RING_SIZE];
static volatile uint32_t kbd_head = 0;
static volatile uint32_t kbd_tail = 0;

enum buffer_type curr_buffer = COMMAND_BUFFER;
int shift_pressed = 0;
int caps_lock = 0;
int ctrl_pressed = 0;

char *buffer = command_buffer;
size_t *buffer_size = &curr_size;

void reboot(void) {
    asm volatile("csrci mstatus, 8");
    reboot_cpu();
}

void set_buffer(void) {
    if (curr_buffer == TEXT_BUFFER) {
        buffer = text_buffer;
        buffer_size = &text_buffer_size;
    } else if (curr_buffer == COMMAND_BUFFER) {
        buffer = command_buffer;
        buffer_size = &curr_size;
    } else {
        buffer = filename_buffer;
        buffer_size = &filename_buffer_size;
    }
}

static void emit_char(char ch) {
    fill_buffer(ch, buffer_size, buffer);
    terminal_putchar(ch);
}

void process_keyboard_event(uint32_t ev) {
    uint8_t code     = (uint8_t)(ev & KBD_EV_CODE_MASK);
    int released     = (ev & KBD_EV_RELEASED) != 0;
    int extended     = (ev & KBD_EV_EXTENDED) != 0;

    set_buffer();

    /* Modifiers (PS/2 Set 2) */
    if (!extended && (code == 0x12 || code == 0x59)) {
        shift_pressed = !released;
        return;
    }
    if (code == 0x14) {
        ctrl_pressed = !released;
        return;
    }
    if (!extended && code == 0x58) {
        if (!released) caps_lock = !caps_lock;
        return;
    }

    if (released) return;

    /* Extended keys */
    if (extended) {
        switch (code) {
            case 0x75: if (curr_buffer == TEXT_BUFFER) terminal_arrow_up(); break;
            case 0x72: if (curr_buffer == TEXT_BUFFER) terminal_arrow_down(); break;
            case 0x6B: terminal_arrow_left(); break;
            case 0x74: terminal_arrow_right(); break;
            case 0x5A: goto handle_enter;
            case 0x4A: emit_char('/'); break;
            default: break;
        }
        return;
    }

    /* Normal keys (PS/2 Set 2) */
    int upper = shift_pressed ^ caps_lock;
    switch (code) {
        /* Numbers */
        case 0x45: emit_char(shift_pressed ? ')' : '0'); break;
        case 0x16: emit_char(shift_pressed ? '!' : '1'); break;
        case 0x1E: emit_char(shift_pressed ? '@' : '2'); break;
        case 0x26: emit_char(shift_pressed ? '#' : '3'); break;
        case 0x25: emit_char(shift_pressed ? '$' : '4'); break;
        case 0x2E: emit_char(shift_pressed ? '%' : '5'); break;
        case 0x36: emit_char(shift_pressed ? '^' : '6'); break;
        case 0x3D: emit_char(shift_pressed ? '&' : '7'); break;
        case 0x3E: emit_char(shift_pressed ? '*' : '8'); break;
        case 0x46: emit_char(shift_pressed ? '(' : '9'); break;

        /* Letters */
        case 0x1C: emit_char(upper ? 'A' : 'a'); break;
        case 0x32: emit_char(upper ? 'B' : 'b'); break;
        case 0x21: emit_char(upper ? 'C' : 'c'); break;
        case 0x23: emit_char(upper ? 'D' : 'd'); break;
        case 0x24: emit_char(upper ? 'E' : 'e'); break;
        case 0x2B: emit_char(upper ? 'F' : 'f'); break;
        case 0x34: emit_char(upper ? 'G' : 'g'); break;
        case 0x33: emit_char(upper ? 'H' : 'h'); break;
        case 0x43: emit_char(upper ? 'I' : 'i'); break;
        case 0x3B: emit_char(upper ? 'J' : 'j'); break;
        case 0x42: emit_char(upper ? 'K' : 'k'); break;
        case 0x4B: emit_char(upper ? 'L' : 'l'); break;
        case 0x3A: emit_char(upper ? 'M' : 'm'); break;
        case 0x31: emit_char(upper ? 'N' : 'n'); break;
        case 0x44: emit_char(upper ? 'O' : 'o'); break;
        case 0x4D: emit_char(upper ? 'P' : 'p'); break;
        case 0x15:
            if (ctrl_pressed && curr_buffer == TEXT_BUFFER) {
                close_file();
            } else {
                emit_char(upper ? 'Q' : 'q');
            }
            break;
        case 0x2D: emit_char(upper ? 'R' : 'r'); break;
        case 0x1B: emit_char(upper ? 'S' : 's'); break;
        case 0x2C: emit_char(upper ? 'T' : 't'); break;
        case 0x3C: emit_char(upper ? 'U' : 'u'); break;
        case 0x2A: emit_char(upper ? 'V' : 'v'); break;
        case 0x1D: emit_char(upper ? 'W' : 'w'); break;
        case 0x22: emit_char(upper ? 'X' : 'x'); break;
        case 0x35: emit_char(upper ? 'Y' : 'y'); break;
        case 0x1A: emit_char(upper ? 'Z' : 'z'); break;

        /* Special */
        case 0x29: emit_char(' '); break;
        case 0x5A:
        handle_enter:
            if (curr_buffer == TEXT_BUFFER) {
                fill_buffer('\n', buffer_size, buffer);
                terminal_enter_no_prompt();
            } else if (curr_buffer == FILENAME_BUFFER) {
                save_and_exit_file();
            } else {
                check_command();
                clear_buffer(buffer_size, buffer);
            }
            break;
        case 0x66: terminal_removechar(); break;
        case 0x0D: terminal_writestring("   "); break;
        case 0x76: reboot(); break;

        /* Punctuation */
        case 0x41: emit_char(shift_pressed ? '<' : ','); break;
        case 0x49: emit_char(shift_pressed ? '>' : '.'); break;
        case 0x4A: emit_char(shift_pressed ? '?' : '/'); break;
        case 0x4E: emit_char(shift_pressed ? '_' : '-'); break;
        case 0x55: emit_char(shift_pressed ? '+' : '='); break;
        case 0x54: emit_char(shift_pressed ? '{' : '['); break;
        case 0x5B: emit_char(shift_pressed ? '}' : ']'); break;
        case 0x5D: emit_char(shift_pressed ? '|' : '\\'); break;
        case 0x4C: emit_char(shift_pressed ? ':' : ';'); break;
        case 0x52: emit_char(shift_pressed ? '"' : '\''); break;
        case 0x0E: emit_char(shift_pressed ? '~' : '`'); break;
        default: break;
    }
}

void keyboard_enqueue_irq(uint32_t ev) {
    uint32_t next = (kbd_head + 1u) & (KBD_RING_SIZE - 1u);
    if (next != kbd_tail) {
        kbd_ring[kbd_head] = ev;
        kbd_head = next;
    }
}

int keyboard_process_pending(void) {
    int count = 0;
    while (kbd_tail != kbd_head) {
        uint32_t ev = kbd_ring[kbd_tail];
        kbd_tail = (kbd_tail + 1u) & (KBD_RING_SIZE - 1u);
        process_keyboard_event(ev);
        count++;
    }
    return count;
}
