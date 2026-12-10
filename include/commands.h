#pragma once
#include <stddef.h>

extern char command_buffer[128];
extern size_t curr_size;

void check_command(void);
void command_help(void);
void command_info(void);
void command_usr(void);
void command_shutdown(void);
