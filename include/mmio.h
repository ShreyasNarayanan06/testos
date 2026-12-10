#pragma once
#include <stdint.h>

#define FRAMEBUFFER_BASE 0x10040000u
#define FB_WIDTH         320u
#define FB_HEIGHT        240u
#define FB_SIZE_BYTES    (FB_WIDTH * FB_HEIGHT)
#define FB_SIZE_WORDS    (FB_SIZE_BYTES / 4u)

#define KEYBOARD_BASE    0x10000300u
#define KBD_KEYS_HELD    (KEYBOARD_BASE + 0x00u)
#define KBD_KEY_EVENT    (KEYBOARD_BASE + 0x04u)

#define KBD_EV_VALID     (1u << 31)
#define KBD_EV_OVERFLOW  (1u << 30)
#define KBD_EV_EXTENDED  (1u << 9)
#define KBD_EV_RELEASED  (1u << 8)
#define KBD_EV_CODE_MASK 0xFFu

#define CLINT_BASE        0x10010000u
#define CLINT_MSIP        (CLINT_BASE + 0x0000u)
#define CLINT_MTIMECMP_LO (CLINT_BASE + 0x4000u)
#define CLINT_MTIMECMP_HI (CLINT_BASE + 0x4004u)
#define CLINT_MTIME_LO    (CLINT_BASE + 0xBFF8u)
#define CLINT_MTIME_HI    (CLINT_BASE + 0xBFFCu)

static inline uint32_t mmio_read32(uint32_t addr) {
    return *(volatile uint32_t *)addr;
}

static inline void mmio_write32(uint32_t addr, uint32_t val) {
    *(volatile uint32_t *)addr = val;
}
