#pragma once
#include <stdint.h>
#include <stddef.h>

#define TERM_COLS    40u
#define TERM_ROWS    30u
#define TERM_TOP_ROW    1u
#define TERM_BOTTOM_ROW 27u
#define VGA_WIDTH    TERM_COLS
#define VGA_HEIGHT   TERM_ROWS

/* Palette indices matched to doom_palette.hex */
enum vga_color {
    VGA_COLOR_BLACK         = 0,
    VGA_COLOR_BLUE          = 203,
    VGA_COLOR_GREEN         = 120,
    VGA_COLOR_CYAN          = 117,
    VGA_COLOR_RED           = 183,
    VGA_COLOR_MAGENTA       = 253,
    VGA_COLOR_BROWN         = 223,
    VGA_COLOR_LIGHT_GREY    = 90,
    VGA_COLOR_DARK_GREY     = 103,
    VGA_COLOR_LIGHT_BLUE    = 197,
    VGA_COLOR_LIGHT_GREEN   = 113,
    VGA_COLOR_LIGHT_CYAN    = 194,
    VGA_COLOR_LIGHT_RED     = 173,
    VGA_COLOR_LIGHT_MAGENTA = 250,
    VGA_COLOR_YELLOW        = 229,
    VGA_COLOR_WHITE         = 4
};

extern size_t t_row;
extern size_t t_col;
extern uint8_t t_fg;
extern uint8_t t_bg;

void terminal_initialize(void);
void terminal_setcolor(uint8_t fg, uint8_t bg);
void terminal_putchar(char c);
void terminal_write(const char *data, size_t size);
void terminal_writestring(const char *data);
void terminal_writenumber(uint32_t n);
void terminal_removechar(void);
void terminal_enter(void);
void terminal_enter_no_prompt(void);
void terminal_arrow_right(void);
void terminal_arrow_left(void);
void terminal_arrow_up(void);
void terminal_arrow_down(void);
void terminal_clear(void);
void terminal_clear_TE(void);
void terminal_set_background(uint8_t bg_color);
void update_cursor(int x, int y);
void terminal_set_cursor(int x, int y);
void terminal_draw_status_bar(const char *text, uint8_t fg, uint8_t bg);
