// Virtual GD-ROM: starts a disc image (.gdi) of the G1-ATA hard drive. See drv.c for how it works.
#include <errno.h>
#include <kos.h>
#include <dc/g1ata.h>
#include <stdlib.h>
#include <string.h>
#include <fatfs.h>
#include "vgd.h"
#include "vgdload.h"

#define VGD_BOOT        0x8cff0000              // address of the boot stage
#define LINK_MAP_SIZE   (16 * 1024)             // ioctl FATFS_IOCTL_GET_FD_LINK_MAP

// boot.bin (incbin in launch.S). its configuration is after the first 16 bytes
extern uint32_t vgd_boot[], vgd_boot_end[];
void vgd_launch(const void *src, uint32_t dst, uint32_t words) __attribute__((noreturn));
void arch_shutdown(void);

// pieces of the files that are not contiguous, after the tracks in the table
static int pieces;

// position of a file on the disk: its first sector, or the index of its first piece
static int locate(vgd_config_t *c, file_t fd, uint32_t size, uint32_t *map, uint32_t *lba, int *fragmented) {
    uint64_t first = 0;
    uint32_t clusters = 0, count = 0, per_cluster, sector = 0;
    vgd_frag_t *f = (vgd_frag_t *) c->t;

    if (fs_ioctl(fd, FATFS_IOCTL_GET_FD_LBA, &first) < 0 || !first
        || fs_ioctl(fd, FATFS_IOCTL_GET_FD_LINK_MAP, map) < 0 || !map[0]) {
        return VGD_ERR_DISK;
    }

    // link map: size, then the number of clusters and the first cluster of each piece, then 0
    for (uint32_t *p = map + 1; *p; p += 2) {
        clusters += *p;
        count++;
    }
    *fragmented = count > 1;
    *lba = (uint32_t) first;
    if (count < 2) {
        return VGD_OK;
    }
    if (c->tracks + pieces + count + 1 > VGD_TABLE) {
        return VGD_ERR_PIECES;
    }

    // sectors per cluster: the smallest that can hold the file
    for (per_cluster = 1; per_cluster < 65536 && ((uint64_t) clusters * per_cluster) << 9 < size; per_cluster <<= 1);
    *lba = c->tracks + pieces;
    for (uint32_t *p = map + 1; *p; p += 2) {
        f[c->tracks + pieces].sector = sector;
        f[c->tracks + pieces++].lba = (uint32_t) first + (p[1] - map[2]) * per_cluster;
        sector += p[0] * per_cluster;
    }
    return VGD_OK;
}

static int parse(const char *path, char *text, uint32_t *map, vgd_config_t *c) {
    char file[600], name[256];
    const char *slash = strrchr(path, '/');
    char *line = text, *next;
    int track = -1;

    for (; line && *line; line = next) {
        int num, start, ctrl, ssize;
        if ((next = strchr(line, '\n'))) {
            *next++ = 0;
        }
        if (track < 0) {
            // number of tracks: the gd-rom area needs at least 3 of them
            if (sscanf(line, "%d", &num) != 1) {
                continue;
            }
            if (num < 3 || num > 99) {
                return VGD_ERR_FORMAT;
            }
            c->tracks = num;
            track = 0;
            continue;
        }
        if (track == c->tracks) {
            break;
        }
        if (sscanf(line, "%d %d %d %d \"%255[^\"]\"", &num, &start, &ctrl, &ssize, name) != 5
            && sscanf(line, "%d %d %d %d %255s", &num, &start, &ctrl, &ssize, name) != 5) {
            continue;
        }
        if (num != track + 1 || (ssize != 2352 && (ssize != 2048 || !ctrl)) || (track == 2 && start != 45000)) {
            return VGD_ERR_FORMAT;
        }

        snprintf(file, sizeof(file), "%.*s/%s", (int) (slash - path), path, name);
        file_t fd = fs_open(file, O_RDONLY);
        if (fd == FILEHND_INVALID) {
            dbglog(DBG_ERROR, "vgd: can't open %s\n", file);
            return VGD_ERR_TRACK;
        }
        uint32_t size = fs_total(fd), lba = 0;
        int fragmented = 0, err = size < (uint32_t) ssize ? VGD_ERR_TRACK : locate(c, fd, size, map, &lba, &fragmented);
        fs_close(fd);
        if (err) {
            dbglog(DBG_ERROR, "vgd: %s: error %d\n", file, err);
            return err;
        }

        uint32_t flags = ctrl ? 0x41 : 0x01;
        if (ctrl && ssize == 2352) {
            flags |= TRK_RAW;
        }
        if (fragmented) {
            flags |= TRK_FRAG;
        }
        c->t[track].fad = (start + 150) | flags << 24;
        c->t[track].lba = lba;
        c->last = start + 150 + size / ssize;
        if (track == 1) {
            c->leadout0 = c->last;
        }
        track++;
    }

    return track == c->tracks ? VGD_OK : VGD_ERR_FORMAT;
}

// the chip is on the same bus as the drives: read it once, when nothing else uses the bus
static int is_dreamboot(void) {
    static const char name[] = "DREAMBOOT BOOTLOADER";
    static int found = -1;
    uint32_t data[16 + 8];

    if (found >= 0) {
        return found;
    }
    found = 0;
    if (*(const volatile uint16_t *) 0xa0000000 != 0xe6ff) {
        return 0;
    }
    memset(data, 0, sizeof(data));
    g1_ata_mutex_lock();
    for (uint32_t a = 0xa0010000; a < 0xa0100000 && !found; a += 64) {
        memcpy(data, data + 16, 32);            // the end of the previous block
        for (int i = 0; i < 16; i++) {
            data[8 + i] = ((const volatile uint32_t *) a)[i];
        }
        found = memmem(data, sizeof(data), name, sizeof(name) - 1) != NULL;
    }
    g1_ata_mutex_unlock();
    return found;
}

int vgd_load(const char *path, int paced) {
    vgd_config_t *c = (vgd_config_t *) (vgd_boot + 4);
    const int mode = g1_ata_lba_mode();
    int ret = VGD_ERR_MEMORY;
    char *text = NULL;
    uint32_t *map;

    memset(c, 0, sizeof(*c));
    pieces = 0;

    if (strncmp(path, "/ide", 4) != 0 || mode <= 0) {
        return VGD_ERR_DISK;
    }

    // kos checks the support of dma first, then refuses this sector: nothing is read
    if (g1_ata_read_lba_dma(1ULL << 62, 1, (void *) 0x8c010000, 0) < 0 && errno == EPERM) {
        return VGD_ERR_DMA;
    }

    file_t fd = fs_open(path, O_RDONLY);
    if (fd == FILEHND_INVALID) {
        return VGD_ERR_FILE;
    }
    const uint32_t size = fs_total(fd);
    map = (uint32_t *) aligned_alloc(32, LINK_MAP_SIZE);
    if (size < 65536 && (text = calloc(1, size + 1)) && map) {
        ret = fs_read(fd, text, size) == (ssize_t) size ? parse(path, text, map, c) : VGD_ERR_FILE;
    }
    fs_close(fd);
    free(text);
    free(map);

    c->device = 0x10;                           // the hard drive is the slave, the gd-rom drive is the master
    c->lba48 = mode == 48;
    c->flags = (paced ? VGD_PACED : 0) | (is_dreamboot() ? VGD_LOADER : 0);
    c->leadout = 549300;                        // the same for all the gd-roms
    dbglog(DBG_INFO, "vgd: %s: %d tracks, %d pieces, lba%d, error %d\n", path, c->tracks, pieces, mode, ret);

    return ret;
}

void vgd_start(void) {
    dcache_wback_all();
    irq_disable();
    arch_shutdown();
    vgd_launch(vgd_boot, VGD_BOOT, vgd_boot_end - vgd_boot);
}

const char *vgd_error(int error) {
    switch (error) {
        case VGD_OK: return "OK";
        case VGD_ERR_FILE: return "COULD NOT READ THE GDI FILE";
        case VGD_ERR_FORMAT: return "UNKNOWN GDI FORMAT";
        case VGD_ERR_TRACK: return "MISSING TRACK";
        case VGD_ERR_DISK: return "NOT ON THE HARD DRIVE";
        case VGD_ERR_DMA: return "NO DMA SUPPORT";
        case VGD_ERR_PIECES: return "FILES TOO FRAGMENTED, COPY THE GAME AGAIN";
        default: return "NOT ENOUGH MEMORY";
    }
}
