#include <stddef.h>
#include <stdint.h>
#include "mmio.h"
#include "font8x8.h"
#include "terminal.h"
#include "commands.h"
#include "buffer.h"
#include "textedit.h"
#include "keyboard.h"

#define PROMPT "naray % "
#define PROMPT_LENGTH 8u
#define WORDS_PER_TEXT_ROW (8u * (FB_WIDTH >> 2))

size_t t_row = TERM_TOP_ROW;
size_t t_col = 0;
uint8_t t_fg = VGA_COLOR_LIGHT_GREY;
uint8_t t_bg = VGA_COLOR_BLACK;

static char term_chars[TERM_ROWS][TERM_COLS];
static uint8_t term_fgs[TERM_ROWS][TERM_COLS];
static size_t cursor_row = TERM_TOP_ROW;
static size_t cursor_col = 0;
static int cursor_drawn = 0;

static inline uint32_t pack4(uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3) {
    return (uint32_t)b0 | ((uint32_t)b1 << 8) | ((uint32_t)b2 << 16) | ((uint32_t)b3 << 24);
}

static void draw_glyph(size_t col, size_t row, char c, uint8_t fg, uint8_t bg) {
    volatile uint32_t *fb32 = (volatile uint32_t *)FRAMEBUFFER_BASE;
    uint8_t uc = (uint8_t)c;
    if (uc < 0x20 || uc > 0x7E) uc = ' ';
    const uint8_t *glyph = font8x8[uc - 0x20];

    uint32_t base_y = (uint32_t)(row << 3);
    uint32_t word_x = (uint32_t)(col << 1);

    for (uint32_t py = 0; py < 8u; py++) {
        uint8_t bits = glyph[py];
        uint8_t p0 = (bits & 0x80) ? fg : bg;
        uint8_t p1 = (bits & 0x40) ? fg : bg;
        uint8_t p2 = (bits & 0x20) ? fg : bg;
        uint8_t p3 = (bits & 0x10) ? fg : bg;
        uint8_t p4 = (bits & 0x08) ? fg : bg;
        uint8_t p5 = (bits & 0x04) ? fg : bg;
        uint8_t p6 = (bits & 0x02) ? fg : bg;
        uint8_t p7 = (bits & 0x01) ? fg : bg;

        uint32_t row_words = (base_y + py) * (FB_WIDTH >> 2) + word_x;
        fb32[row_words]     = pack4(p0, p1, p2, p3);
        fb32[row_words + 1] = pack4(p4, p5, p6, p7);
    }
}

void terminal_draw_status_bar(const char *text, uint8_t fg, uint8_t bg) {
    size_t c = 0;
    while (c < TERM_COLS && text[c] != '\0') {
        draw_glyph(c, 0, text[c], fg, bg);
        c++;
    }
    while (c < TERM_COLS) {
        draw_glyph(c, 0, ' ', fg, bg);
        c++;
    }
}

static void erase_cursor(void) {
    if (!cursor_drawn) return;
    if (cursor_row >= TERM_TOP_ROW && cursor_row < TERM_BOTTOM_ROW && cursor_col < TERM_COLS) {
        draw_glyph(cursor_col, cursor_row,
                   term_chars[cursor_row][cursor_col],
                   term_fgs[cursor_row][cursor_col],
                   t_bg);
    }
    cursor_drawn = 0;
}

void update_cursor(int x, int y) {
    erase_cursor();
    if (x < 0) x = 0;
    if (y < (int)TERM_TOP_ROW) y = (int)TERM_TOP_ROW;
    if ((size_t)x >= TERM_COLS) x = TERM_COLS - 1;
    if ((size_t)y >= TERM_BOTTOM_ROW) y = TERM_BOTTOM_ROW - 1;
    cursor_col = (size_t)x;
    cursor_row = (size_t)y;
    draw_glyph(cursor_col, cursor_row,
               term_chars[cursor_row][cursor_col],
               t_bg, t_fg);
    cursor_drawn = 1;
}

static void clear_body_fb_solid(uint8_t bg) {
    volatile uint32_t *fb32 = (volatile uint32_t *)FRAMEBUFFER_BASE;
    uint32_t w = pack4(bg, bg, bg, bg);
    uint32_t start = TERM_TOP_ROW * WORDS_PER_TEXT_ROW;
    uint32_t end = TERM_BOTTOM_ROW * WORDS_PER_TEXT_ROW;
    for (uint32_t i = start; i < end; i++) {
        fb32[i] = w;
    }
}

void terminal_scroll(void) {
    erase_cursor();
    for (size_t r = TERM_TOP_ROW; r < TERM_BOTTOM_ROW - 1; r++) {
        for (size_t c = 0; c < TERM_COLS; c++) {
            char nc = term_chars[r + 1][c];
            uint8_t nf = term_fgs[r + 1][c];
            if (term_chars[r][c] != nc || term_fgs[r][c] != nf) {
                term_chars[r][c] = nc;
                term_fgs[r][c]   = nf;
                draw_glyph(c, r, nc, nf, t_bg);
            }
        }
    }
    for (size_t c = 0; c < TERM_COLS; c++) {
        if (term_chars[TERM_BOTTOM_ROW - 1][c] != ' ' || term_fgs[TERM_BOTTOM_ROW - 1][c] != t_fg) {
            term_chars[TERM_BOTTOM_ROW - 1][c] = ' ';
            term_fgs[TERM_BOTTOM_ROW - 1][c]   = t_fg;
            draw_glyph(c, TERM_BOTTOM_ROW - 1, ' ', t_fg, t_bg);
        }
    }
    t_row = TERM_BOTTOM_ROW - 1;
}

void terminal_initialize(void) {
    t_row = TERM_TOP_ROW;
    t_col = 0;
    t_fg = VGA_COLOR_LIGHT_GREY;
    t_bg = VGA_COLOR_BLACK;
    cursor_drawn = 0;

    for (size_t r = TERM_TOP_ROW; r < TERM_BOTTOM_ROW; r++) {
        for (size_t c = 0; c < TERM_COLS; c++) {
            term_chars[r][c] = ' ';
            term_fgs[r][c]   = t_fg;
        }
    }
    clear_body_fb_solid(t_bg);
    terminal_writestring(PROMPT);
    update_cursor((int)t_col, (int)t_row);
}

void terminal_setcolor(uint8_t fg, uint8_t bg) {
    t_fg = fg;
    t_bg = bg;
}

void terminal_putentryat(char c, uint8_t fg, size_t x, size_t y) {
    if (x >= TERM_COLS || y < TERM_TOP_ROW || y >= TERM_BOTTOM_ROW) return;
    term_chars[y][x] = c;
    term_fgs[y][x]   = fg;
    draw_glyph(x, y, c, fg, t_bg);
}

void terminal_putchar(char c) {
    if (c == '\n') {
        terminal_enter_no_prompt();
        return;
    }
    erase_cursor();
    terminal_putentryat(c, t_fg, t_col, t_row);
    if (++t_col == TERM_COLS) {
        t_col = 0;
        if (++t_row == TERM_BOTTOM_ROW) {
            terminal_scroll();
        }
    }
    update_cursor((int)t_col, (int)t_row);
}

void terminal_write(const char *data, size_t size) {
    for (size_t i = 0; i < size; i++) {
        terminal_putchar(data[i]);
    }
}

void terminal_writestring(const char *data) {
    for (size_t i = 0; data[i] != '\0'; i++) {
        terminal_putchar(data[i]);
    }
}

void terminal_writenumber(uint32_t n) {
    static const uint32_t pow10[10] = {
        1000000000u, 100000000u, 10000000u, 1000000u, 100000u,
        10000u, 1000u, 100u, 10u, 1u
    };
    if (n == 0) {
        terminal_putchar('0');
        return;
    }
    int started = 0;
    for (int i = 0; i < 10; i++) {
        uint32_t d = 0;
        uint32_t p = pow10[i];
        while (n >= p) {
            n -= p;
            d++;
        }
        if (d > 0 || started) {
            started = 1;
            terminal_putchar((char)('0' + d));
        }
    }
}

void terminal_removechar(void) {
    size_t limit = (curr_buffer == TEXT_BUFFER) ? 0 :
                   (curr_buffer == FILENAME_BUFFER) ? 16 : PROMPT_LENGTH;
    if (t_col > limit) {
        erase_cursor();
        t_col--;
        terminal_putentryat(' ', t_fg, t_col, t_row);
        command_buffer_removechar(buffer_size, buffer);
        update_cursor((int)t_col, (int)t_row);
    }
}

void terminal_enter(void) {
    erase_cursor();
    if (t_row >= TERM_BOTTOM_ROW - 1) {
        terminal_scroll();
    } else {
        t_row++;
    }
    t_col = 0;
    clear_buffer(&curr_size, command_buffer);
    terminal_writestring(PROMPT);
    update_cursor((int)t_col, (int)t_row);
}

void terminal_enter_no_prompt(void) {
    erase_cursor();
    if (t_row >= TERM_BOTTOM_ROW - 1) {
        terminal_scroll();
    } else {
        t_row++;
    }
    t_col = 0;
    update_cursor((int)t_col, (int)t_row);
}

void terminal_arrow_right(void) {
    if (t_col == TERM_COLS - 1) t_col = 0;
    else t_col++;
    update_cursor((int)t_col, (int)t_row);
}

void terminal_arrow_left(void) {
    if (t_col == 0) t_col = TERM_COLS - 1;
    else t_col--;
    update_cursor((int)t_col, (int)t_row);
}

void terminal_arrow_up(void) {
    if (t_row <= TERM_TOP_ROW) t_row = TERM_BOTTOM_ROW - 1;
    else t_row--;
    update_cursor((int)t_col, (int)t_row);
}

void terminal_arrow_down(void) {
    if (t_row >= TERM_BOTTOM_ROW - 1) t_row = TERM_TOP_ROW;
    else t_row++;
    update_cursor((int)t_col, (int)t_row);
}

void terminal_clear(void) {
    cursor_drawn = 0;
    for (size_t r = TERM_TOP_ROW; r < TERM_BOTTOM_ROW; r++) {
        for (size_t c = 0; c < TERM_COLS; c++) {
            term_chars[r][c] = ' ';
            term_fgs[r][c]   = t_fg;
        }
    }
    clear_body_fb_solid(t_bg);
    t_row = TERM_TOP_ROW;
    t_col = 0;
    terminal_writestring(PROMPT);
    update_cursor((int)t_col, (int)t_row);
}

void terminal_clear_TE(void) {
    cursor_drawn = 0;
    for (size_t r = TERM_TOP_ROW; r < TERM_BOTTOM_ROW; r++) {
        for (size_t c = 0; c < TERM_COLS; c++) {
            term_chars[r][c] = ' ';
            term_fgs[r][c]   = t_fg;
        }
    }
    clear_body_fb_solid(t_bg);
    t_row = TERM_TOP_ROW;
    t_col = 0;
    update_cursor((int)t_col, (int)t_row);
}

void terminal_set_background(uint8_t bg_color) {
    t_bg = bg_color;
    erase_cursor();
    clear_body_fb_solid(t_bg);
    for (size_t r = TERM_TOP_ROW; r < TERM_BOTTOM_ROW; r++) {
        for (size_t c = 0; c < TERM_COLS; c++) {
            if (term_chars[r][c] != ' ') {
                draw_glyph(c, r, term_chars[r][c], term_fgs[r][c], t_bg);
            }
        }
    }
    update_cursor((int)t_col, (int)t_row);
}

void terminal_set_cursor(int x, int y) {
    if (x < 0) x = 0;
    if (y < (int)TERM_TOP_ROW) y = (int)TERM_TOP_ROW;
    if ((size_t)x >= TERM_COLS) x = TERM_COLS - 1;
    if ((size_t)y >= TERM_BOTTOM_ROW) y = TERM_BOTTOM_ROW - 1;
    t_col = (size_t)x;
    t_row = (size_t)y;
    update_cursor((int)t_col, (int)t_row);
}
