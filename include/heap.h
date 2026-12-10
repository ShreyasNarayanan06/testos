#pragma once
#include <stdint.h>

struct heap_header {
    uint32_t size;
    struct heap_header *next;
    struct heap_header *prev;
    int is_free;
};

void heap_init(void);
uint32_t *kmalloc(uint32_t size);
void kfree(uint32_t *data_ptr);
