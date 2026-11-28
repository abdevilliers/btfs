/* disk.h - an abstract block device
 */
#ifndef DISK_H
#define DISK_H

#include <stdint.h>

#define BLOCK_SIZE 4096u   /* bytes per block */
#define NBLOCKS    1024u   /* blocks per disk -> a 4 MiB disk */

typedef struct Disk Disk;

typedef struct DiskOps {
    void (*read)(Disk *, uint32_t blk, void *buf);
    void (*write)(Disk *, uint32_t blk, const void *buf);
    void (*flush)(Disk *);
    void (*destroy)(Disk *);
} DiskOps;                       // ops struct for each disk

struct Disk {
    const DiskOps *ops;
    uint32_t nblocks;
    unsigned long reads, writes; // number of reads and writes per disk
};

void disk_read(Disk *d, uint32_t blk, void *buf);
void disk_write(Disk *d, uint32_t blk, const void *buf);
void disk_flush(Disk *d);
void disk_destroy(Disk *d);

Disk *ramdisk_create(void);                          // create a "disk" in memory
Disk *filedisk_open(const char *path, int *existed); // 

#endif
