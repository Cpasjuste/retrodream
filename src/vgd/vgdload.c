// Virtual GD-ROM: starts a disc image (.gdi, .cdi, .iso) of the G1-ATA hard drive. See drv.c for how it works.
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

// boot.bin (incbin in launch.S), for the images of a gd-rom and of a cd. its configuration is after the first 16 bytes
extern uint32_t vgd_boot[], vgd_boot_end[], vgd_boot_cd[], vgd_boot_cd_end[];
static uint32_t *boot = vgd_boot, *boot_end = vgd_boot_end;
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

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24; }

// the data track of an .iso or .cdi: position of its first byte of data in the file, size of its sectors, and how many
typedef struct {
    file_t fd;
    uint32_t pos, stride, sectors;
} track_t;

static int read_sector(const track_t *t, uint32_t sector, uint8_t *buf) {
    return sector < t->sectors && fs_seek64(t->fd, (_off64_t) sector * t->stride + t->pos, SEEK_SET) >= 0
           && fs_read(t->fd, buf, 2048) == 2048;
}

// is it a directory which begins with itself ("."), at this position of the disc ?
static int is_directory(const uint8_t *p, uint32_t lba) {
    return p[0] >= 34 && le32(p + 2) == lba && (p[25] & 2) && p[32] == 1 && !p[33];
}

// Checks that the track contains a program which can be started: the boot stage can't show an error.
// An .iso doesn't contain the position of its track on the disc (start = -1). The directories contain positions from the
// beginning of the disc: the one of the root and its place in the file give the position of the track
static int check_track(const track_t *t, int32_t *start) {
    uint8_t ip[2048] __attribute__((aligned(32))), buf[2048] __attribute__((aligned(32)));

    if (!read_sector(t, 0, ip) || memcmp(ip, "SEGA SEGAKATANA", 15) != 0
        || !read_sector(t, 16, buf) || buf[0] != 1 || memcmp(buf + 1, "CD001", 5) != 0) {
        return VGD_ERR_FORMAT;
    }
    const uint32_t root = le32(buf + 158), size = le32(buf + 166);

    // gd-rom, disc image made for an emulator or a loader, then anything else (second session of a cd)
    static const uint32_t usual[] = {45000, 0};
    uint32_t sector = root - *start;
    int found = *start >= 0 && read_sector(t, sector, buf) && is_directory(buf, root);
    for (uint32_t i = 0; *start < 0 && !found && i < 2 + 512; i++) {
        sector = i < 2 ? root - usual[i] : 17 + i - 2;
        found = sector <= root && read_sector(t, sector, buf) && is_directory(buf, root);
    }
    if (!found) {
        return VGD_ERR_FORMAT;
    }
    *start = (int32_t) (root - sector);

    // the program must be there: many games of gd-roms have it in another track, the last one
    int len = 16;
    while (len && ip[0x60 + len - 1] == ' ') {
        len--;
    }
    for (uint32_t s = 0; len && s < (size + 2047) >> 11 && read_sector(t, sector + s, buf); s++) {
        for (uint32_t o = 0; o < 2048 - 33 && buf[o]; o += buf[o]) {
            const uint8_t *e = buf + o;
            if (e[32] >= len && o + 33 + len < 2048 && !strncasecmp((const char *) e + 33, (const char *) ip + 0x60, len)
                && (e[32] == len || e[33 + len] == ';')) {
                const uint32_t first = le32(e + 2) - *start;
                return first < t->sectors && first + ((le32(e + 10) + 2047) >> 11) <= t->sectors ? VGD_OK : VGD_ERR_TRACK;
            }
        }
    }
    return VGD_ERR_TRACK;
}

static void set_track(vgd_track_t *t, uint32_t fad, uint32_t flags, uint32_t lba) {
    t->fad = fad | flags << 24;
    t->lba = lba;
}

// the file which contains all the tracks of a cd (see vgd_track_t)
static int locate_cd(vgd_config_t *c, file_t fd, uint32_t size, uint32_t *map) {
    uint32_t lba;
    int fragmented, ret = locate(c, fd, size, map, &lba, &fragmented);
    if (ret == VGD_OK && !fragmented) {
        vgd_frag_t *f = (vgd_frag_t *) c->t + c->tracks;
        f->sector = 0;
        f->lba = lba;
    }
    return ret;
}

static int parse_iso(file_t fd, uint32_t size, uint32_t *map, vgd_config_t *c, int *cd) {
    const track_t t = {fd, 0, 2048, size >> 11};
    int32_t start = -1;
    int ret = check_track(&t, &start);
    if (ret != VGD_OK) {
        return ret;
    }
    if (start > 45000) {
        return VGD_ERR_FORMAT;
    }

    // the missing tracks only exist in the table of contents
    const uint32_t first = start + 150;
    c->last = first + t.sectors;
    *cd = start != 45000;
    if (!*cd) {
        uint32_t lba = 0;
        int fragmented = 0;
        c->tracks = 3;
        ret = locate(c, fd, size, map, &lba, &fragmented);
        const uint32_t frag = fragmented ? TRK_FRAG : 0;
        set_track(c->t, 150, 0x41 | frag, lba);
        set_track(c->t + 1, 750, 0x01 | frag, lba);
        set_track(c->t + 2, first, 0x41 | frag, lba);
        c->leadout = 549300;
        c->leadout0 = 750 + 302;
        return ret;
    }

    // as it was on a cd-r: one session, or an audio track then the data in a second session
    c->tracks = start ? 2 : 1;
    if (start) {
        set_track(c->t, 150, 0x01, 0);
        c->session = 2;
    }
    set_track(c->t + c->tracks - 1, first, 0x41, 0);
    c->leadout = c->last;
    c->leadout0 = !start ? c->last : start >= 11400 + 302 ? first - 11400 : first;
    return locate_cd(c, fd, size, map);
}

// .cdi: the sectors of all the tracks, then their description. It is read with these functions, which stop at its end
typedef struct {
    const uint8_t *p, *end;
} reader_t;

static const uint8_t *skip(reader_t *r, uint32_t n) {
    static const uint8_t zero[256];
    const uint8_t *p = r->p;
    if ((uint32_t) (r->end - p) < n) {
        r->p = r->end;
        return zero;
    }
    r->p += n;
    return p;
}

static uint32_t next16(reader_t *r) { const uint8_t *p = skip(r, 2); return p[0] | p[1] << 8; }

static uint32_t next32(reader_t *r) { return le32(skip(r, 4)); }

static int parse_cdi(file_t fd, uint32_t size, uint32_t *map, vgd_config_t *c) {
    static const uint8_t mark[] = {0, 0, 1, 0, 0, 0, 0xff, 0xff, 0xff, 0xff};
    uint8_t end[8];
    if (size < 8 || fs_seek64(fd, (_off64_t) size - 8, SEEK_SET) < 0 || fs_read(fd, end, 8) != 8) {
        return VGD_ERR_FILE;
    }

    // version 2, 3 or 3.5
    const uint32_t version = le32(end), offset = le32(end + 4), pos = version == 0x80000006 ? size - offset : offset;
    if (version < 0x80000004 || version > 0x80000006 || pos >= size || size - pos > 256 * 1024) {
        return VGD_ERR_FORMAT;
    }
    uint8_t *text = (uint8_t *) malloc(size - pos);
    if (!text) {
        return VGD_ERR_MEMORY;
    }
    if (fs_seek64(fd, pos, SEEK_SET) < 0 || fs_read(fd, text, size - pos) != (ssize_t) (size - pos)) {
        free(text);
        return VGD_ERR_FILE;
    }

    reader_t r = {text, text + size - pos};
    track_t data = {fd, 0, 0, 0};
    uint64_t at = 0;
    int ok = 1, number = 0;
    const int sessions = (int) next16(&r);
    for (int s = 0; ok && s < sessions; s++) {
        int tracks = (int) next16(&r);
        // the last session is the one which is started. The previous ones are seen as only one
        if (tracks && number) {
            c->session = number + 1;
            c->leadout0 = c->last;
        }
        for (; ok && tracks; tracks--) {
            if (next32(&r)) skip(&r, 8);
            ok = number < 99 && !memcmp(skip(&r, 10), mark, 10) && !memcmp(skip(&r, 10), mark, 10);
            skip(&r, 4);
            skip(&r, *skip(&r, 1));                         // name of the original file
            skip(&r, 19);
            if (next32(&r) == 0x80000000) skip(&r, 8);
            skip(&r, 2);
            const uint32_t gap = next32(&r), length = next32(&r);
            skip(&r, 6);
            const uint32_t mode = next32(&r);
            skip(&r, 12);
            const uint32_t first = next32(&r) + gap, total = next32(&r);
            skip(&r, 16);
            const uint32_t type = next32(&r);
            skip(&r, 29);
            if (version != 0x80000004) {
                skip(&r, 5);
                if (next32(&r) == 0xffffffff) skip(&r, 78);
            }

            // sectors of 2048, 2336 or 2352 bytes. Their header is before the data
            const uint32_t stride = type == 0 ? 2048 : type == 1 ? 2336 : 2352;
            const uint32_t head = !mode || !type ? 0 : type == 1 ? 8 : mode == 1 ? 16 : 24;
            ok = ok && mode <= 2 && type <= 2 && (mode || type == 2) && length && length <= total && gap <= total - length
                 && first >= 150 && first >= c->last && first + length < 0x1000000 && at + (uint64_t) total * stride <= pos;
            if (!ok) {
                break;
            }
            data.pos = (uint32_t) at + gap * stride + head;
            data.stride = stride;
            data.sectors = mode ? length : 0;
            set_track(c->t + number++, first, !mode ? 0x01 : 0x41 | (type == 1 ? TRK_2336 : type == 2 ? TRK_RAW : 0), data.pos);
            c->last = first + length;
            at += (uint64_t) total * stride;
        }
        skip(&r, version == 0x80000004 ? 12 : 13);
    }
    free(text);
    if (!ok || !number) {
        return VGD_ERR_FORMAT;
    }

    c->tracks = number;
    c->leadout = c->last;
    if (!c->session) {
        c->leadout0 = c->last;
    }
    int32_t start = (int32_t) (c->t[number - 1].fad & 0xffffff) - 150;
    const int ret = check_track(&data, &start);
    return ret == VGD_OK ? locate_cd(c, fd, size, map) : ret;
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
    const size_t len = strlen(path);
    const char *ext = len > 4 ? path + len - 4 : "";
    int cd = 0;                                 // another driver, for the images of a cd
    static vgd_config_t config;
    vgd_config_t *c = &config;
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
    c->leadout = 549300;                        // the same for all the gd-roms
    if (!map) {
        ret = VGD_ERR_MEMORY;
    } else if (!strcasecmp(ext, ".iso")) {
        ret = parse_iso(fd, size, map, c, &cd);
    } else if (!strcasecmp(ext, ".cdi")) {
        ret = parse_cdi(fd, size, map, c);
        cd = 1;
    } else if (size < 65536 && (text = calloc(1, size + 1))) {
        ret = fs_read(fd, text, size) == (ssize_t) size ? parse(path, text, map, c) : VGD_ERR_FILE;
    }
    fs_close(fd);
    free(text);
    free(map);

    c->device = 0x10;                           // the hard drive is the slave, the gd-rom drive is the master
    c->lba48 = mode == 48;
    c->flags = (paced ? VGD_PACED : 0) | (is_dreamboot() ? VGD_LOADER : 0);
    boot = cd ? vgd_boot_cd : vgd_boot;
    boot_end = cd ? vgd_boot_cd_end : vgd_boot_end;
    memcpy(boot + 4, c, sizeof(*c));
    dbglog(DBG_INFO, "vgd: %s: %d tracks, %d pieces, lba%d, error %d\n", path, c->tracks, pieces, mode, ret);

    return ret;
}

void vgd_start(void) {
    dcache_wback_all();
    irq_disable();
    arch_shutdown();
    vgd_launch(boot, VGD_BOOT, boot_end - boot);
}

const char *vgd_error(int error) {
    switch (error) {
        case VGD_OK: return "OK";
        case VGD_ERR_FILE: return "COULD NOT READ THE IMAGE";
        case VGD_ERR_FORMAT: return "UNKNOWN IMAGE FORMAT";
        case VGD_ERR_TRACK: return "MISSING TRACK";
        case VGD_ERR_DISK: return "NOT ON THE HARD DRIVE";
        case VGD_ERR_DMA: return "NO DMA SUPPORT";
        case VGD_ERR_PIECES: return "FILES TOO FRAGMENTED, COPY THE GAME AGAIN";
        default: return "NOT ENOUGH MEMORY";
    }
}
