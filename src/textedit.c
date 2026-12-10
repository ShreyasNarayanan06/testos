#include "terminal.h"
#include "keyboard.h"
#include "textedit.h"
#include "buffer.h"
#include "disk.h"

char text_buffer[128];
size_t text_buffer_size = 0;

char filename_buffer[128];
size_t filename_buffer_size = 0;

void textedit(void) {
    clear_buffer(&text_buffer_size, text_buffer);
    clear_buffer(&filename_buffer_size, filename_buffer);
    curr_buffer = TEXT_BUFFER;
    terminal_clear_TE();
}

void return_to_terminal(void) {
    curr_buffer = COMMAND_BUFFER;
    terminal_initialize();
}

void close_file(void) {
    terminal_set_cursor(0, (int)TERM_BOTTOM_ROW - 2);
    terminal_writestring("Enter filename: ");
    curr_buffer = FILENAME_BUFFER;
}

void save_and_exit_file(void) {
    fs_create_file(filename_buffer, text_buffer, (uint32_t)text_buffer_size);
    return_to_terminal();
}
