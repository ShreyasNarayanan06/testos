#include "disk.h"
#include "heap.h"
#include "string.h"
#include "terminal.h"

static uint8_t ramdisk[DISK_NUM_SECTORS * DISK_SECTOR_SIZE];

struct superblock *sb;
uint32_t *disk_bitmap;
struct directory *directories;

void mem_cpy(uint32_t *src, uint32_t *dest, uint32_t size) {
    for (uint32_t i = 0; i < size; i++) {
        dest[i] = src[i];
    }
}

uint16_t *disk_read(uint32_t LBA, uint32_t sector_count) {
    if (LBA + sector_count > DISK_NUM_SECTORS) return NULL;
    uint32_t bytes = sector_count * DISK_SECTOR_SIZE;
    uint16_t *buf = (uint16_t *)kmalloc(bytes);
    memcpy(buf, &ramdisk[LBA * DISK_SECTOR_SIZE], bytes);
    return buf;
}

void disk_write(uint32_t LBA, uint32_t sector_count, uint16_t *buffer) {
    if (LBA + sector_count > DISK_NUM_SECTORS) return;
    uint32_t bytes = sector_count * DISK_SECTOR_SIZE;
    memcpy(&ramdisk[LBA * DISK_SECTOR_SIZE], buffer, bytes);
}

void format_disk(void) {
    uint32_t sector_count = DISK_NUM_SECTORS;
    uint32_t bitmap_size_bytes = (sector_count + 7u) >> 3;
    if (bitmap_size_bytes & 3u) {
        bitmap_size_bytes += 4u - (bitmap_size_bytes & 3u);
    }

    sb = (struct superblock *)kmalloc(DISK_SECTOR_SIZE);
    memset(sb, 0, DISK_SECTOR_SIZE);

    disk_bitmap = (uint32_t *)kmalloc(DISK_SECTOR_SIZE);
    memset(disk_bitmap, 0, DISK_SECTOR_SIZE);
    /* Sectors 0..3 reserved (0: boot, 1: superblock, 2: bitmap, 3: dirs) */
    disk_bitmap[0] = 0x0Fu;

    sb->disk_bitmap_LBA = 2;
    sb->total_disk_size = sector_count;
    sb->magic_number    = FS_MAGIC;
    sb->directories_LBA = 3;
    sb->num_inodes      = 1;

    directories = (struct directory *)kmalloc(DISK_SECTOR_SIZE);
    memset(directories, 0, DISK_SECTOR_SIZE);
    strcpy(directories[0].name, "root");
    directories[0].inode.permission = 1;
    directories[0].inode.type       = 0;
    directories[0].inode.size       = 0;

    disk_write(1, 1, (uint16_t *)sb);
    disk_write(sb->disk_bitmap_LBA, 1, (uint16_t *)disk_bitmap);
    disk_write(sb->directories_LBA, 1, (uint16_t *)directories);
}

void disk_init(void) {
    sb = (struct superblock *)disk_read(1, 1);
    if (sb && sb->magic_number == FS_MAGIC) {
        terminal_writestring("Filesystem detected.\n");
        disk_bitmap = (uint32_t *)disk_read(2, 1);
        directories = (struct directory *)disk_read(3, 1);
    } else {
        kfree((uint32_t *)sb);
        terminal_writestring("No filesystem. Formatting RAM-disk...\n");
        format_disk();
    }
}

static uint32_t alloc_sector(void) {
    for (uint32_t s = 4; s < DISK_NUM_SECTORS; s++) {
        uint32_t word = s >> 5;
        uint32_t bit  = s & 31u;
        if ((disk_bitmap[word] & (1u << bit)) == 0) {
            disk_bitmap[word] |= (1u << bit);
            return s;
        }
    }
    return 0;
}

int fs_create_file(const char *name, const char *data, uint32_t size) {
    if (!name || name[0] == '\0') return -1;
    if (sb->num_inodes >= MAX_DIRS) return -1;

    uint32_t idx = sb->num_inodes;
    for (uint32_t i = 1; i < sb->num_inodes; i++) {
        if (str_cmp(directories[i].name, name)) {
            idx = i;
            break;
        }
    }

    if (idx == sb->num_inodes) {
        sb->num_inodes++;
        uint32_t lba = alloc_sector();
        if (lba == 0) return -1;
        directories[idx].inode.blocks[0] = lba;
    }

    size_t copy_len = strlen(name);
    if (copy_len > 31) copy_len = 31;
    memcpy(directories[idx].name, name, copy_len);
    directories[idx].name[copy_len] = '\0';

    if (size > DISK_SECTOR_SIZE) size = DISK_SECTOR_SIZE;
    directories[idx].inode.type       = 1;
    directories[idx].inode.permission = 1;
    directories[idx].inode.size       = size;

    uint8_t sec[DISK_SECTOR_SIZE];
    memset(sec, 0, DISK_SECTOR_SIZE);
    memcpy(sec, data, size);
    disk_write(directories[idx].inode.blocks[0], 1, (uint16_t *)sec);
    disk_write(1, 1, (uint16_t *)sb);
    disk_write(sb->disk_bitmap_LBA, 1, (uint16_t *)disk_bitmap);
    disk_write(sb->directories_LBA, 1, (uint16_t *)directories);
    return 0;
}

void fs_list(void) {
    for (uint32_t i = 0; i < sb->num_inodes; i++) {
        terminal_writestring(directories[i].inode.type ? "[FILE] " : "[DIR]  ");
        terminal_writestring(directories[i].name);
        terminal_writestring(" (");
        terminal_writenumber(directories[i].inode.size);
        terminal_writestring("B)");
        terminal_enter_no_prompt();
    }
}

int fs_read_file(const char *name) {
    for (uint32_t i = 1; i < sb->num_inodes; i++) {
        if (str_cmp(directories[i].name, name)) {
            uint16_t *sec = disk_read(directories[i].inode.blocks[0], 1);
            char *txt = (char *)sec;
            for (uint32_t j = 0; j < directories[i].inode.size; j++) {
                terminal_putchar(txt[j]);
            }
            kfree((uint32_t *)sec);
            return 0;
        }
    }
    return -1;
}
