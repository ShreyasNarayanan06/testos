#pragma once
#include <stdint.h>
#include <stddef.h>

enum buffer_type {
    COMMAND_BUFFER,
    TEXT_BUFFER,
    FILENAME_BUFFER
};

extern enum buffer_type curr_buffer;
extern int shift_pressed;
extern int caps_lock;
extern int ctrl_pressed;
extern char *buffer;
extern size_t *buffer_size;

void set_buffer(void);
void process_keyboard_event(uint32_t ev);
void keyboard_enqueue_irq(uint32_t ev);
int  keyboard_process_pending(void);
void reboot(void);
