#include "filesystem.h"
#include <string.h>

static FdTable g_fdt; // global fd table

static page_t file_page(uint32_t inode_slot, uint32_t k) {
    return (DATA_PAGE + inode_slot * PAGEPERFILE + k);
}

static void load_inodes(Volume *v, InodeTable *it) {
    uint8_t buf[BLOCK_SIZE] = {0};
    vol_read_page(&v->live, INODE_PAGE, buf);
    memcpy(it, buf, sizeof(*it));
}

static void save_inodes(Volume *v, const InodeTable *it) {
    uint8_t buf[BLOCK_SIZE] = {0};
    memcpy(buf, it, sizeof(*it));
    vol_write_page(v, INODE_PAGE, buf);
}

static void load_dentries(Volume *v, DentryTable *dt) {
    uint8_t buf[BLOCK_SIZE] = {0};
    vol_read_page(&v->live, DENTRY_PAGE, buf);
    memcpy(dt, buf, sizeof(*dt));
}

static void save_dentries(Volume *v, const DentryTable *dt) {
    uint8_t buf[BLOCK_SIZE] = {0};
    memcpy(buf, dt, sizeof(*dt));
    vol_write_page(v, DENTRY_PAGE, buf);
}

static int dentry_find(const DentryTable *dt, const char *name) {
    for (int i = 0; i < MAXDENTRIES; i++) {
        if (!dt->entries[i].used) continue;
        if (!strcmp(dt->entries[i].name, name)) return i;
    }
    return -1;
}

static int dentry_alloc(const DentryTable *dt) {
    for (int i = 0; i < MAXDENTRIES; i++) {
        if (dt->entries[i].used == 0) return i;
    }
    return -1;
}

static int inode_alloc(const InodeTable *it) {
    for (int i = 0; i < MAXFILES; i++) {
        if (it->entries[i].type == INODE_FREE) return i;
    }
    return -1;
}

static int fd_alloc(void) {
    for (int i = 0; i < MAXOPENFILES; i++) {
        if (g_fdt.slots[i].used == 0) return i;
    }
    return -1;
}

static FsFile *fd_get(int fd) {
    if (fd < 0 || fd >= MAXOPENFILES || !g_fdt.slots[fd].used) return NULL;
    return &g_fdt.slots[fd];
}

int bfopen(Volume *v, const char *name, int flags) {
    if (!v || !name || name[0] == '\0' || strlen(name) >= NAMELEN) return -1;

    InodeTable it;
    DentryTable dt;
    load_inodes(v, &it);
    load_dentries(v, &dt);

    int idx = dentry_find(&dt, name);
    int inoslot;

    if (idx < 0) {
        if (!(flags & BF_O_CREAT)) return -1;
        inoslot = inode_alloc(&it);
        int dslot = dentry_alloc(&dt);
        if (inoslot == -1 || dslot == -1) return -1;

        it.entries[inoslot].ino = FIRSTINO + inoslot;
        it.entries[inoslot].type = INODE_FILE;
        it.entries[inoslot].size = 0;
        it.entries[inoslot].nlink = 1;
        it.entries[inoslot].mode = 0644;

        dt.entries[dslot].used = 1;
        dt.entries[dslot].inode_slot = inoslot;
        strncpy(dt.entries[dslot].name, name, NAMELEN - 1);
        dt.entries[dslot].name[NAMELEN - 1] = '\0';

        save_inodes(v, &it);
        save_dentries(v, &dt);
    } else {
        inoslot = dt.entries[idx].inode_slot;
        if (flags & BF_O_TRUNC) {
            it.entries[inoslot].size = 0;
            for (int k = 0; k < PAGEPERFILE; k++)
                cowtree_set(&v->live, file_page(inoslot, k), 0);
            save_inodes(v, &it);
        }
    }

    int fd = fd_alloc();
    if (fd < 0) return -1;

    g_fdt.slots[fd].used = 1;
    g_fdt.slots[fd].vol = v;
    g_fdt.slots[fd].inode_slot = inoslot;
    g_fdt.slots[fd].flags = flags;
    g_fdt.slots[fd].offset = (flags & BF_O_APPEND) ? it.entries[inoslot].size : 0;
    g_fdt.slots[fd].fops = NULL;

    return fd;
}

int bfcreat(Volume *v, const char *name, uint32_t mode) {
    (void)mode;
    return bfopen(v, name, BF_O_WRONLY | BF_O_CREAT | BF_O_TRUNC);
}

int32_t bflseek(int fd, int32_t offset, int whence) {
    FsFile *f = fd_get(fd);
    if (!f) return -1;

    int64_t new_off = 0;
    switch (whence) {
        case BF_SEEK_SET:
            new_off = offset;
            break;
        case BF_SEEK_CUR:
            new_off = (int64_t)f->offset + offset;
            break;
        case BF_SEEK_END: {
            InodeTable it;
            load_inodes(f->vol, &it);
            new_off = (int64_t)it.entries[f->inode_slot].size + offset;
            break;
        }
        default:
            return -1;
    }

    if (new_off < 0 || new_off > MAXFILESIZE) return -1;
    f->offset = (uint32_t)new_off;
    return (int32_t)new_off;
}

int bfclose(int fd) {
    FsFile *f = fd_get(fd);
    if (!f) return -1;

    memset(f, 0, sizeof(*f));
    return 0;
}