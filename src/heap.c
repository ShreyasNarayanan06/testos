#include "heap.h"
#include "terminal.h"
#include <stddef.h>

extern char _heap_start[];
extern char _heap_end[];

static uint32_t *next_free;
static uint32_t *heap_start;
static uint32_t *heap_end;
static struct heap_header *prev_free = NULL;

void heap_init(void) {
    heap_start = (uint32_t *)_heap_start;
    heap_end   = (uint32_t *)_heap_end;
    next_free  = heap_start;
    prev_free  = NULL;
}

uint32_t *kmalloc(uint32_t size) {
    struct heap_header *header = (struct heap_header *)next_free;
    uint32_t addr = (uint32_t)next_free + sizeof(struct heap_header) + size;

    if (addr & 7u) {
        addr += 8u - (addr & 7u);
    }

    if ((uint32_t *)addr > heap_end) {
        terminal_writestring("Out of memory\n");
        while (1) { }
    }

    header->is_free = 0;
    header->size    = size;
    header->prev    = prev_free;
    header->next    = NULL;
    prev_free       = header;
    next_free       = (uint32_t *)addr;

    return (uint32_t *)(header + 1);
}

void kfree(uint32_t *data_ptr) {
    if (!data_ptr) return;
    struct heap_header *header = (struct heap_header *)data_ptr - 1;
    header->is_free = 1;

    if (header->next != NULL && header->next->is_free) {
        header->size += header->next->size + sizeof(struct heap_header);
        header->next = header->next->next;
        if (header->next) header->next->prev = header;
    }
}
