#pragma once
#include <stdint.h>

#define DISK_SECTOR_SIZE 512u
#define DISK_NUM_SECTORS 64u
#define MAX_DIRS         8u
#define FS_MAGIC         0x19671972u

struct inode {
    uint32_t blocks[12];
    uint32_t size;
    int type;       /* 1 = file, 0 = directory */
    int permission; /* 1 = r/w, 0 = read only */
};

struct directory {
    char name[32];
    struct inode inode;
};

struct superblock {
    uint32_t directories_LBA;
    uint32_t disk_bitmap_LBA;
    uint32_t total_disk_size;
    uint32_t num_inodes;
    uint32_t magic_number;
};

extern struct superblock *sb;
extern uint32_t *disk_bitmap;
extern struct directory *directories;

void mem_cpy(uint32_t *src, uint32_t *dest, uint32_t size);
uint16_t *disk_read(uint32_t LBA, uint32_t sector_count);
void disk_write(uint32_t LBA, uint32_t sector_count, uint16_t *buffer);
void format_disk(void);
void disk_init(void);
int fs_create_file(const char *name, const char *data, uint32_t size);
void fs_list(void);
int fs_read_file(const char *name);
