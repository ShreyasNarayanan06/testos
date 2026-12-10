#pragma once
#include <stddef.h>

#define CMD_BUF_MAX 128

void fill_buffer(char c, size_t *curr_size, char *buffer);
void clear_buffer(size_t *curr_size, char *buffer);
void command_buffer_removechar(size_t *curr_size, char *buffer);
