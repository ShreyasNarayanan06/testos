#include "buffer.h"

void fill_buffer(char c, size_t *curr_size, char *buffer) {
    if (*curr_size < CMD_BUF_MAX - 1) {
        buffer[*curr_size] = c;
        (*curr_size)++;
        buffer[*curr_size] = '\0';
    }
}

void clear_buffer(size_t *curr_size, char *buffer) {
    for (size_t i = 0; i < *curr_size; i++) {
        buffer[i] = '\0';
    }
    *curr_size = 0;
}

void command_buffer_removechar(size_t *curr_size, char *buffer) {
    if (*curr_size > 0) {
        (*curr_size)--;
        buffer[*curr_size] = '\0';
    }
}
