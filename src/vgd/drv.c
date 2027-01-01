// Virtual GD-ROM: replaces the GD-ROM driver of the BIOS (same place, same entry points, same behaviour) and reads the
// disc image from a hard drive on the same (G1) bus. As with the real drive, the data is transferred by the G1 DMA and
// ends with the same interrupts.
//
// Runs on the stack of the game, sometimes from its interrupt handlers: keep the stack usage low, never use the FPU.
#include "vgd.h"

#define R8(a)  (*(volatile u8  *)(a))
#define R16(a) (*(volatile u16 *)(a))
#define R32(a) (*(volatile u32 *)(a))

#define ATA_CTL     0xa05f7018      // read: alternate status
#define ATA_DATA    0xa05f7080
#define ATA_COUNT   0xa05f7088
#define ATA_LBA0    0xa05f708c
#define ATA_LBA1    0xa05f7090
#define ATA_LBA2    0xa05f7094
#define ATA_DEV     0xa05f7098
#define ATA_CMD     0xa05f709c      // read: status, acknowledges the interrupt
#define G1_ADDR     0xa05f7404
#define G1_LEN      0xa05f7408
#define G1_DIR      0xa05f740c
#define G1_EN       0xa05f7414
#define G1_ST       0xa05f7418
#define G1_PROT     0xa05f74b8
#define G1_DONE     0xa05f74f8
#define ISTNRM      0xa05f6900
#define ISTEXT      0xa05f6904
#define IML2NRM     0xa05f6910      // +0x10: level 4, +0x20: level 6
#define G1_LOCK     0x8c00002d      // shared with the flash rom functions of the BIOS

#define BSY 0x80
#define DF  0x20
#define DRQ 0x08
#define ERR 0x01

// status of a request
enum { ST_IDLE, ST_RUN, ST_REQ, ST_DONE, ST_STREAM };
// what the server is doing
#define READ_AHEAD  (65536u * 80)   // paced dma, in cpu cycles
enum { RUN_NONE, RUN_WAIT, RUN_DMA, RUN_HOLD, RUN_PIO, RUN_DSTREAM, RUN_PSTREAM };
// status of the drive
enum { GD_BUSY, GD_PAUSE, GD_STANDBY, GD_PLAY, GD_SEEK };
// status of the audio playback
enum { CD_PLAYING = 0x11, CD_PAUSED, CD_ENDED, CD_NONE = 0x15 };

extern vgd_config_t cfg;            // written by the boot stage

#ifdef VGD_CD
#define DISC_TYPE   0x20            // cd-rom xa
#define RAW_SIZE    D.stride
#define RAW_HEAD    0               // the positions are the ones of the data
#define IN_HEAD(o)  0
#define TRK_POS(t)  (t)->lba        // position of the track in the file
#else
#define DISC_TYPE   0x80            // gd-rom
#define RAW_SIZE    2352
#define RAW_HEAD    16
#define IN_HEAD(o)  ((o) < RAW_HEAD)
#define TRK_POS(t)  0
#endif

static struct {
    volatile u8 lock;
    u8  run, abort, unit, drive, audio, repeat, raw;
    volatile u32 status;
    u32 cmd, err, err2, id;
    u32 p[4];
    u32 done, wait;                 // reported by GetCmdStat
    u32 mode, size;                 // sector type and size (ChangeDataType)
    u32 left;                       // stream: bytes not requested yet
    u32 dst, req;                   // pio: destination, bytes to copy
    void (*cb)(u32); u32 cbarg;     // pio stream callback
    u8  cbdue, hidden;
    u32 total;                      // bytes still to read by the command
    const vgd_track_t *trk;
    u32 pos;                        // position in the file (bytes)
    u32 part;                       // dma: size of the transfer in progress
    u32 cur, start, end;            // audio position (fad)
    u32 last;                       // last sector read
    u32 cmdleft;                    // pio: sectors left in the ata command
    u32 bufpos;                     // pio: position in the sector buffer
    u32 posh;                       // pio: sector of the next ata command
    u32 rawpos;                     // position in a 2352 bytes sector
    u32 clk;                        // paced dma: time of the request
    u32 fix, lead;                  // dma of 2352 bytes sectors: how many, and position of the first one
    u32 hwmode[4];                  // speed, standby time, read flags, retries
#ifdef VGD_CD
    u32 stride;                     // size of the sectors in the file
    u32 sel;                        // drive selected by the last command
#endif
#ifdef VGD_CHD
    volatile u32 want;              // bytes that the game still waits for
    u32 via, fly;                   // written around the cache, transfer in progress
    u32 group;                      // part of the map in memory. From here: see forget
    u32 have, outid;                // decompressed block, and the one it is a copy of
    u32 inid, busy;                 // block read from the drive, block which is being decompressed
    u32 sector[CHD_SECTORS];        // last sectors of the small requests
    u32 next, newid, kind;
    const u8 *input;
    u8 *stop;                       // end of the decompressed data
#endif
} D;
#ifndef VGD_CHD
static u8 buf[512] __attribute__((aligned(32)));
#endif

static void copy(void *d, const void *s, u32 n) { u8 *a = d; const u8 *b = s; while (n--) *a++ = *b++; }

// ---------------------------------------------------------------------------------------------------- disc image

static u32 fad_of(const vgd_track_t *t) { return t->fad & 0xffffff; }

static const vgd_track_t *track_at(u32 fad)
{
    const vgd_track_t *t = cfg.t + cfg.tracks - 1;
    while (t > cfg.t && fad_of(t) > fad) t--;
    return t;
}

// disk sector of a sector of the file, and how many follow it
static u32 map(const vgd_track_t *t, u32 sector, u32 *run)
{
    *run = ~0u;
#if defined(VGD_CD) || defined(VGD_CHD)
    const vgd_frag_t *f = (const vgd_frag_t *) cfg.t + cfg.tracks;
#else
    if (!(t->fad >> 24 & TRK_FRAG)) return t->lba + sector;
    const vgd_frag_t *f = (const vgd_frag_t *) cfg.t + t->lba;
#endif
    while (f[1].sector && f[1].sector <= sector) f++;
    if (f[1].sector) *run = f[1].sector - sector;
    return f->lba + sector - f->sector;
}

// ---------------------------------------------------------------------------------------------------- hard drive

static u32 irq_off(void)
{
    u32 sr;
    __asm__ volatile("stc sr, %0" : "=r"(sr));
    __asm__ volatile("ldc %0, sr" :: "r"(sr | 0xf0));
    return sr;
}

static void irq_on(u32 sr) { __asm__ volatile("ldc %0, sr" :: "r"(sr)); }

static u32 drive_idle(void)
{
    u32 n = 400;                    // the status follows the end of the dma
    while (R8(ATA_CTL) & (BSY | DRQ)) if (!--n) return 0;
    return 1;
}

static void drive_command(u32 lba, u32 n, u32 cmd)
{
    while (R8(ATA_CTL) & (BSY | DRQ));
#ifdef VGD_CD
    D.sel = (cfg.device | (cfg.lba48 ? 0 : lba >> 24)) & 0x1f;
    R8(ATA_DEV) = 0xe0 | D.sel;
#else
    R8(ATA_DEV) = 0xe0 | cfg.device | (cfg.lba48 ? 0 : lba >> 24);
#endif
    for (u32 i = 0; i < 4; i++) (void) R8(ATA_CTL);     // 400 ns
    while (R8(ATA_CTL) & (BSY | DRQ));
    if (cfg.lba48) {
        R8(ATA_COUNT) = n >> 8;
        R8(ATA_LBA0) = lba >> 24;
        R8(ATA_LBA1) = 0;
        R8(ATA_LBA2) = 0;
        cmd = cmd == 0x20 ? 0x24 : 0x25;
    }
    R8(ATA_COUNT) = n;
    R8(ATA_LBA0) = lba;
    R8(ATA_LBA1) = lba >> 8;
    R8(ATA_LBA2) = lba >> 16;
    R8(ATA_CMD) = cmd;
}

// the intermediate transfers of a request don't exist for the game
static void hide(void)
{
#ifdef VGD_CHD
    u32 m = D.hidden | 0x80;                        // the game may have changed them: this takes longer
#else
    if (D.hidden) return;
    u32 m = 0x80;
#endif
    for (u32 i = 0; i < 3; i++) {
        volatile u32 *r = (volatile u32 *) (IML2NRM + i * 16);
        if (*r & 0x4000) { m |= 1 << i; *r &= ~0x4000; }
    }
    D.hidden = m;
    R8(ATA_CTL) = 2;
}

static void unhide(void)
{
    u32 m = D.hidden;
    if (!m) return;
    R32(ISTNRM) = 0x4000;
    for (u32 i = 0; i < 3; i++) if (m >> i & 1) R32(IML2NRM + i * 16) |= 0x4000;
    D.hidden = 0;
    R8(ATA_CTL) = 0;
}

static void dma_start(u32 dst, u32 lba, u32 bytes)
{
    R8(G1_LOCK) = 1;
    drive_command(lba, bytes >> 9, 0xc8);
    R32(G1_PROT) = 0x8843407f;
    R32(G1_ADDR) = dst;
    R32(G1_LEN) = bytes;
    R32(G1_DIR) = 1;
    R32(G1_EN) = 1;
    R32(G1_ST) = 1;
}

// reads the status of the drive (and acknowledges its interrupt) once a dma is finished: 0 not yet, 1 done, -1 error
static s32 dma_end(void)
{
    if (R32(G1_ST) & 1) return 0;
#ifdef VGD_CHD
    if (!drive_idle()) {
        // stopped by the game (see step): the drive must send the rest
        if (!(R32(G1_EN) & 1)) {
            const u32 n = R32(G1_DONE);
            if (D.run == RUN_DSTREAM) D.abort = 2;
            R32(G1_ADDR) += n;
            R32(G1_LEN) -= n;
            R32(G1_EN) = 1;
            R32(G1_ST) = 1;
        }
        return 0;
    }
#else
    if (!drive_idle()) return 0;
#endif
    R8(G1_LOCK) = 0;
#ifndef VGD_CHD
    // 2352 bytes sectors: only keep their 2048 bytes of data
    u32 *d = (u32 *) (D.dst | 0xa0000000), *p = (u32 *) ((u32) d + D.lead + RAW_HEAD);
    for (; D.fix; D.fix--, p += (RAW_SIZE - 2048) >> 2) for (u32 i = 0; i < 512; i++) *d++ = *p++;
#endif
    return R8(ATA_CMD) & (ERR | DF) ? -1 : 1;
}

#ifndef VGD_CHD
static void g2_sector(u32 a, u32 drive);

// next 512 bytes of the file: 0 not ready, 1 done, -1 error
static s32 pio_sector(void *dst)
{
#ifdef VGD_CD
    // KallistiOS selects the gd-rom drive before each call, also while the music is read: back to the hard drive, and if it
    // forgot the command, the next call sends it again
    if (D.cmdleft && (R8(ATA_DEV) & 0x1f) != D.sel) {
        R8(ATA_DEV) = 0xe0 | D.sel;
        for (u32 i = 0; i < 4; i++) (void) R8(ATA_CTL);
        if (!(R8(ATA_CTL) & (BSY | DRQ))) { D.cmdleft = 0; return 0; }
    }
#endif
    if (!D.cmdleft) {
        if (R8(ATA_CTL) & (BSY | DRQ)) return 0;
        u32 run, lba = map(D.trk, D.posh, &run), n = (u32) dst >> 24 == 0xa0 ? 64 : 16;
        if (n > run) n = run;
        drive_command(lba, n, 0x20);
        D.cmdleft = n;
    }
    u32 n = 60, s;
    while ((s = R8(ATA_CTL)) & BSY) if (!--n) return 0;
    s = R8(ATA_CMD);
    if (s & (ERR | DF)) { D.cmdleft = 0; return -1; }
    if (!(s & DRQ)) return 0;
    if (!dst) for (n = 256; n; n--) (void) R16(ATA_DATA);
    else if ((u32) dst >> 24 == 0xa0) g2_sector((u32) dst, 1);
    else if ((u32) dst & 1) {
        u8 *d = dst;
        for (n = 256; n; n--) { s = R16(ATA_DATA); *d++ = s; *d++ = s >> 8; }
    } else {
        u16 *d = dst;
        for (n = 256; n; n--) *d++ = R16(ATA_DATA);
    }
    D.cmdleft--;
    D.posh++;
    return 1;
}

static void pio_seek(const vgd_track_t *t, u32 pos)
{
    while (D.cmdleft) if (pio_sector(0) < 0) break;
    D.trk = t;
    D.pos = pos;
    D.posh = pos >> 9;
    D.bufpos = 512;
}

// reads the next bytes of the file, returns what could be read without waiting for the drive, or -1
static s32 pio_read(u32 dst, u32 n)
{
    u32 got = 0;
    while (got < n) {
        u32 o = D.pos & 511, k = 512 - o;
        s32 r;
        if (D.bufpos == 512 && !o && n - got >= 512) {
            if ((r = pio_sector((void *) (dst ? dst + got : 0))) <= 0) return r < 0 ? r : (s32) got;
        } else {
            if (D.bufpos == 512) {
                if ((r = pio_sector(buf)) <= 0) return r < 0 ? r : (s32) got;
                D.bufpos = 0;
            }
            if (k > n - got) k = n - got;
            if (dst) copy((void *) (dst + got), buf + o, k);
            if (o + k == 512) D.bufpos = 512;
        }
        got += k;
        D.pos += k;
    }
    return got;
}

// ---------------------------------------------------------------------------------------------------- data sectors

// sets the position of a sector in the image. D.raw: the headers of the sectors must be skipped
static void data_seek(void)
{
    u32 fad = D.p[0], count = D.p[1];
    const vgd_track_t *t = track_at(fad);
    u32 f = t->fad >> 24, s = fad - fad_of(t);
#ifdef VGD_CD
    D.stride = f & TRK_2336 ? 2336 : (f & (TRK_DATA | TRK_RAW)) == TRK_DATA ? 2048 : 2352;
    s = s * D.stride + t->lba;
    D.raw = D.size == 2048 && ((D.stride - 2048) | (s & 511));      // the cpu or dma_end must move the data
    D.rawpos = 0;
    if (D.size != 2048 && (f & (TRK_RAW | TRK_2336))) s -= D.size == 2336 ? 8 : 24;     // with the headers
#else
    D.raw = 0;
    if ((f & TRK_DATA) && !(f & TRK_RAW)) s <<= 11;
    else { s *= 2352; D.raw = D.size == 2048; D.rawpos = 0; }
#endif
    D.total = count * D.size;
    D.last = fad + count - 1;
    D.done = 0;
    pio_seek(t, s);
}

// copies bytes of the requested sectors, without waiting for the drive
static s32 data_read(u32 dst, u32 n)
{
    u32 got = 0;
    if (!D.raw) return pio_read(dst, n);
    while (got < n) {
        u32 o = D.rawpos, k = IN_HEAD(o) ? RAW_HEAD - o : o < RAW_HEAD + 2048 ? RAW_HEAD + 2048 - o : RAW_SIZE - o, d = 0;
        if (!IN_HEAD(o) && o < RAW_HEAD + 2048) {
            if (k > n - got) k = n - got;
            d = dst + got;
        }
        s32 r = pio_read(d, k);
        if (r < 0) return r;
        D.rawpos = o + r == RAW_SIZE ? 0 : o + r;
        if (d) got += r;
        if (r < (s32) k) break;
    }
    return got;
}

// next dma transfer, up to n bytes: as much as possible directly from the drive, otherwise by the cpu, followed by a
// dummy transfer for the interrupt
static s32 dma_next(u32 dst, u32 n)
{
    u32 run, lba = map(D.trk, D.pos >> 9, &run);
    D.part = n;
    if (!((D.pos | n) & 511) && !D.raw) {
        u32 max = cfg.lba48 ? 0x10000 : 0x100;
        if (max > run) max = run;
        max <<= 9;
        if (n > max) { D.part = max; hide(); } else unhide();
        D.pos += D.part;
        dma_start(dst, lba, D.part);
        return 1;
    }
    if (D.raw && D.rawpos >= RAW_HEAD + 2048) {                    // after the data of a sector
        D.pos += RAW_SIZE - D.rawpos;
        D.rawpos = 0;
        lba = map(D.trk, D.pos >> 9, &run);
    }
    if (D.raw && !D.rawpos && n >= 8192) {
        // whole 2352 bytes sectors, as many as the rest of the buffer can hold: see dma_end
        u32 max = n > 0x10000 ? 0x10000 : n, k = 0, size = D.pos & 511;
        D.lead = size;
        while (size + RAW_SIZE <= max) { size += RAW_SIZE; k++; }
        size = (size + 511) >> 9;
        if (size <= run) {
            D.fix = k;
            D.part = k << 11;
            D.pos += k * RAW_SIZE;
            hide();
            dma_start(dst, lba, size << 9);
            return 1;
        }
    }
    R8(ATA_CTL) = 2;
    D.posh = D.pos >> 9;
    while (n) {
        s32 r = data_read(dst | 0xa0000000, n);
        if (r < 0) return r;
        dst += r;
        n -= r;
    }
    while (D.cmdleft) if (pio_sector(0) < 0) break;
    D.bufpos = 512;
    for (u32 i = 0; i < 512; i += 32) __asm__ volatile("ocbi @%0" :: "r"(buf + i));
    unhide();
    R8(ATA_CTL) = 0;
    dma_start((u32) buf & 0x1fffffff, lba, 512);
    return 1;
}

// starts a request and waits for all its transfers, except the last one
static s32 dma_all(u32 n)
{
    s32 r;
    while ((r = dma_next(D.dst, n)) > 0 && D.part < n) {
        while (!(r = dma_end()));
        if (r < 0) break;
        n -= D.part;
        D.dst += D.part;
        D.done += D.part;
        D.total -= D.part;
    }
    return r;
}

// ---------------------------------------------------------------------------------------------------- audio

#include "cdda.h"

#else
#include "chd.h"
#endif

// ---------------------------------------------------------------------------------------------------- commands

static void finish(u32 err, u32 err2)
{
    unhide();
    D.err = err;
    D.err2 = err2;
    D.run = RUN_NONE;
#ifdef VGD_CHD
    D.status = D.abort == 2 ? ST_IDLE : ST_DONE;    // 2: the game already forgot this request
    D.abort = 0;
#else
    D.abort = 0;
    D.status = ST_DONE;
#endif
    if (D.drive == GD_PLAY && D.audio != CD_PLAYING) D.drive = GD_PAUSE;
}

// commands without data on the disc: done at the next call, with the interrupt of the drive if the game waits for it
static void answer(u32 n)
{
    D.done = n;
    D.wait = 1;
    D.run = RUN_WAIT;
    if (!D.cmdleft && (R32(IML2NRM + 4) | R32(IML2NRM + 0x14) | R32(IML2NRM + 0x24)) & 1) {
        if (!drive_idle()) return;
        R8(ATA_DEV) = 0xe0 | cfg.device;
        R8(ATA_CTL) = 0;
        R8(ATA_CMD) = 0xe5;         // check power mode
    }
}

static u32 toc_entry(const vgd_track_t *t) { return t->fad & 0xf1ffffff; }

// table of contents of an area, as read from the drive: 99 tracks, first, last, lead out
static u32 toc(u32 area, u32 i)
{
#ifdef VGD_CD
    const u32 a = 0, b = cfg.tracks;                // only one area
    area = 1;
#else
    u32 a = area ? 2 : 0, b = area ? cfg.tracks : 2;
#endif
    if (i < 99) return i >= a && i < b ? toc_entry(cfg.t + i) : ~0u;
    if (i == 99) return (cfg.t[a].fad & 0xf1000000) | (a + 1) << 16;
    if (i == 100) return (cfg.t[b - 1].fad & 0xf1000000) | b << 16;
    return 0x41000000 | (area ? cfg.leadout : cfg.leadout0);
}

#define OUT(i) (*(u32 *) D.p[i])

#ifndef VGD_CHD                                     // sub channels: only for the music
static void put24(u8 *p, u32 v) { p[0] = v >> 16; p[1] = v >> 8; p[2] = v; }

static u32 bcd(u32 v) { u32 t = 0; while (v >= 10) { v -= 10; t += 16; } return t | v; }

static u32 msf(u32 v)
{
    u32 m = 0, s = 0;
    while (v >= 4500) { v -= 4500; m++; }
    while (v >= 75) { v -= 75; s++; }
    return bcd(m) << 16 | bcd(s) << 8 | bcd(v);
}

// sub channel: raw, position, catalog number or isrc
static u32 subcode(u8 *o, u32 max)
{
    u8 b[24];
    u32 fad = position(), fmt = D.p[0] & 15, n;
    const vgd_track_t *t = track_at(fad);
    for (n = 0; n < sizeof(b); n++) b[n] = 0;
    b[1] = D.audio;
    b[4] = toc_entry(t) >> 24;
    b[5] = t - cfg.t + 1;
    b[6] = 1;
    if (fmt == 0) {
        u8 q[12];
        u32 crc = 0;
        q[0] = b[4];
        q[1] = bcd(b[5]);
        q[2] = 1;
        put24(q + 3, msf(fad - fad_of(t)));
        q[6] = 0;
        put24(q + 7, msf(fad));
        for (n = 0; n < 10; n++) {
            crc ^= q[n] << 8;
            for (u32 i = 0; i < 8; i++) crc = crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1;
        }
        crc = ~crc;
        q[10] = crc >> 8;
        q[11] = crc;
        b[3] = 100;
        if (max > 100) max = 100;
        for (n = 0; n < max; n++) o[n] = n < 4 ? b[n] : q[(n - 4) >> 3] >> (7 - ((n - 4) & 7)) & 1 ? 0x40 : 0;
        return max;
    }
    if (fmt == 2 || fmt == 3) {
        b[3] = 24;
        b[4] = fmt;
        b[5] = b[6] = 0;
        for (n = 9; n < 22; n++) b[n] = fmt == 2 || n >= 14 ? '0' : 0;
        if (fmt == 3) b[21] = 0;
        n = 24;
    } else {
        b[3] = 14;
        put24(b + 7, fad - fad_of(t));
        put24(b + 11, fad);
        n = 14;
    }
    if (n > max) n = max;
    copy(o, b, n);
    return n;
}
#endif

#ifndef VGD_CHD
static void play(u32 start, u32 end, u32 repeat)
{
    D.start = D.cur = start;
    D.end = end;
    D.repeat = repeat & 15;
    audio_play();
    answer(0);
}
#endif

static void start(void)
{
    u32 c = D.cmd, i, n;
    D.err = D.err2 = D.done = D.req = 0;
    if (D.unit && c != 24) { finish(6, 0); return; }
    switch (c) {
    case 16: case 17:                               // read: pio, dma
    case 28: case 37: case 38: case 39:             // the same, in parts requested by the game
        audio_stop();
        if (!D.p[1]) { finish(5, 0x26); return; }
        D.drive = GD_PLAY;
#ifdef VGD_CHD
        read_start(c);
#else
        data_seek();
        R8(ATA_CTL) = 0;
        if (c == 17) {
            D.run = RUN_HOLD;
            D.dst = D.p[2];
            D.wait = 1;
            // some games fail when they are loaded faster than any disc drive could do it (Expendable checks the memory
            // card at the end of a load, before it is ready): the transfer starts when such a drive would have read the data.
            // It reads 64 KB ahead while the game does something else: no delay for small reads from time to time
            if ((cfg.flags & (VGD_PACED | VGD_WINCE)) == VGD_PACED) {
                n = clock() - READ_AHEAD;
                if (n - D.clk < 0u - READ_AHEAD) D.clk = n;
                D.clk += D.total * 80;
            }
            // Windows CE waits for the interrupt of the last transfer before it calls the driver again
            if (cfg.flags & VGD_WINCE) {
                D.run = RUN_DMA;
                if (dma_all(D.total) < 0) finish(3, 0);
            }
        } else if (c == 16) {
            D.run = RUN_PIO;
            D.dst = D.p[2];
            D.wait = 1;
        } else {
            D.left = D.total;
            D.req = D.part = 0;
            D.cbdue = 1;
            D.run = c == 28 || c == 38 ? RUN_DSTREAM : RUN_PSTREAM;
            D.status = ST_STREAM;
        }
#endif
        return;
    case 18: {                                      // table of contents, tracks only
#ifdef VGD_CD
        if (D.p[0]) { finish(5, 0); return; }       // no high density area
#endif
        u8 *o = (u8 *) D.p[1];
        n = *o = toc(D.p[0], 100) >> 16;
        for (i = 0; i < n; i++) o[i + 1] = toc(D.p[0], i) >> 24;
        break;
    }
    case 19:                                        // table of contents
#ifdef VGD_CD
        if (D.p[0]) { finish(5, 0); return; }
#endif
        for (i = 0; i < 102; i++) ((u32 *) D.p[1])[i] = toc(D.p[0], i);
        break;
#ifdef VGD_CHD
    case 20: case 21: audio_play(); answer(0); return;
#else
    case 20: {                                      // play tracks
        const vgd_track_t *a = cfg.t + D.p[0] - 1;
#ifdef VGD_CD
        u32 b = D.p[1], e = cfg.leadout0 + 150;        // up to the end of the first session
#else
        u32 b = D.p[1], e = D.p[0] >= 3 ? cfg.leadout : cfg.leadout0;
#endif
        if (!D.p[0] || D.p[0] > cfg.tracks || (a->fad >> 24 & TRK_DATA) || (b && b <= cfg.tracks && (cfg.t[b - 1].fad >> 24 & TRK_DATA))) {
            finish(5, 0);
            return;
        }
#ifdef VGD_CD
        if (b && b < cfg.tracks && b + 1 != cfg.session) {
#else
        if (b && b < cfg.tracks && b != 2) {
#endif
            e = fad_of(cfg.t + b);
            if (b >= 3 && (cfg.t[b].fad >> 24 & TRK_DATA)) e -= 75;
        }
        play(fad_of(a), e - 150, D.p[2]);
        return;
    }
    case 21: play(D.p[0], D.p[1] ? D.p[1] : cfg.leadout, D.p[2]); return;
#endif
    case 22: audio_pause(); answer(0); return;
    case 23: audio_resume(); answer(0); return;
    case 27: audio_seek(D.p[0]); answer(0); return;
    case 33: audio_seek(0); answer(0); return;
    case 24:                                        // init
        audio_stop();
        D.unit = 0;
        D.drive = GD_PAUSE;
        answer(0x198);
        return;
    case 30: {                                      // mode of the drive
        u32 *o = (u32 *) D.p[0];
        for (i = 0; i < 4; i++) o[i] = D.hwmode[i];
        answer(10);
        return;
    }
    case 31: for (i = 0; i < 4; i++) D.hwmode[i] = D.p[i]; answer(10); return;
#ifndef VGD_CHD
    case 34: answer(subcode((u8 *) D.p[2], D.p[1])); return;
#endif
    case 35:                                        // sessions
        i = D.p[0];
#ifdef VGD_CD
        n = i == 1 ? 1 : i == 2 ? cfg.session : 0;  // first track
        OUT(1) = i ? n : cfg.session ? 2 : 1;
        OUT(2) = !i ? cfg.leadout : n ? fad_of(cfg.t + n - 1) : 0;
#else
        OUT(1) = i == 0 ? 2 : i == 1 ? 1 : i == 2 ? 3 : 0;
        OUT(2) = i == 0 ? cfg.leadout : i == 1 ? fad_of(cfg.t) : i == 2 ? fad_of(cfg.t + 2) : 0;
#endif
        answer(6);
        return;
    case 36: {                                      // status
        u32 fad = position();
        const vgd_track_t *t = track_at(fad);
        OUT(0) = D.drive | D.repeat << 8;
        OUT(1) = t - cfg.t + 1;
        OUT(2) = (toc_entry(t) & 0xff000000) | fad;
        OUT(3) = 1;
        answer(10);
        return;
    }
    case 40:                                        // version, text of the BIOS
        copy((void *) D.p[0], (void *) 0x8c003b60, 27);
        ((u8 *) D.p[0])[27] = 2;
        break;
    case 2: case 4: case 25: case 26: case 29: case 32:
        break;
    default:
        finish(5, 0);
        return;
    }
    finish(0, 0);
}

#ifndef VGD_CHD
// what the coroutine of the original driver does between two yields
static void step(void)
{
    s32 r;
    u32 n;
    switch (D.run) {
    case RUN_WAIT:
        if (!D.cmdleft) (void) R8(ATA_CMD);
        R8(ATA_CTL) = 2;                            // the music is read without interrupts: nothing would acknowledge them
        D.wait = D.cmd == 24 ? DISC_TYPE : 0;
        finish(0, 0);
        break;
    case RUN_DMA:
        n = R32(G1_ST) & 1 ? R32(G1_DONE) : D.part;
        if (n > D.part) n = D.part;
        D.req = D.done + n;
        r = dma_end();
        if (!r) break;
        if (r < 0) { finish(3, 0); break; }
        D.done += D.part;
        D.dst += D.part;
        D.total -= D.part;
        if (D.abort || !D.total) { D.wait = 0; finish(0, 0); }
        else if (dma_next(D.dst, D.total) < 0) finish(3, 0);
        break;
    case RUN_NONE:
        if (D.status == ST_REQ) start();
        if (D.run != RUN_HOLD) break;
        // fall through
    case RUN_HOLD:                                  // 80 cycles for a byte, and the transfer itself: about 2 MB/s
        if (D.abort) { D.wait = 0; finish(0, 0); break; }
        if (cfg.flags & VGD_PACED && (s32) (clock() - D.clk) < 0) break;
        D.run = RUN_DMA;
        if (dma_next(D.dst, D.total) < 0) finish(3, 0);
        break;
    case RUN_PIO:
        if (!D.abort) {
            n = D.total > 8192 ? 8192 : D.total;
            r = data_read(D.dst, n);
            if (r < 0) { finish(3, 0); break; }
            D.dst += r;
            D.done += r;
            D.total -= r;
        }
        if (D.abort || !D.total) { pio_seek(D.trk, 0); D.wait = 0; finish(0, 0); }
        break;
    case RUN_DSTREAM:
        if (D.part) {
            u32 sr = irq_off();                     // an interrupt of the game may request the next part
            r = dma_end();
            if (r) { D.done = D.req; D.part = 0; }
            irq_on(sr);
            if (!r) break;
            if (r < 0) { finish(3, 0); break; }
        }
        if (D.abort || !D.left) { D.wait = 0; finish(0, 0); }
        break;
    case RUN_PSTREAM:
        for (;;) {
            if (D.abort || !D.total) {
                // never done in the call which reads the last data, even if the drive is fast enough: as with a disc, there is one
                // more interrupt. Two threads of Windows CE use this function, it is an error if both of them see the end
                pio_seek(D.trk, 0);
                answer(D.done);
                break;
            }
            if (!D.req) {
                if (!D.cb || !D.cbdue) break;
                D.cbdue = 0;
                D.cb(D.cbarg);
                if (!D.req) break;
            }
            r = data_read(D.dst, D.req);
            if (r < 0) { finish(3, 0); break; }
            D.dst += r;
            D.req -= r;
            D.done += r;
            D.total -= r;
            if (D.req) break;
            D.cbdue = 1;
        }
        break;
    }
}
#endif

// ---------------------------------------------------------------------------------------------------- functions

static u32 tas(volatile u8 *p)
{
    u32 r;
    __asm__ volatile("tas.b @%1\n\tmovt %0" : "=r"(r) : "r"(p) : "t", "memory");
    return r;
}

static const u8 nparams[] = { 4, 4, 2, 2, 3, 3, 0, 0, 0, 0, 0, 1, 2, 4, 1, 4, 2, 0, 3, 3, 4, 2, 3, 3, 1 };

static u32 req_cmd(u32 cmd, const u32 *p)
{
    u32 id = 0;
    if (!tas(&D.lock)) return 0;
#ifdef VGD_CHD
    if (D.status == ST_STREAM && !(R32(G1_EN) & 1)) step();
#endif
    if (D.status == ST_IDLE) {
        D.cmd = cmd;
        for (u32 i = 0, n = cmd - 16 < sizeof(nparams) ? nparams[cmd - 16] : 0; i < n; i++) D.p[i] = p[i];
        D.status = ST_REQ;
        if (!++D.id) D.id++;
        id = D.id;
    }
    D.lock = 0;
    return id;
}

static s32 get_stat(u32 id, u32 *s)
{
    s32 r = 0;
    if (!tas(&D.lock)) return 4;
    s[0] = s[1] = s[2] = s[3] = 0;
    if (!id) r = D.status != ST_IDLE;
    else if (id != D.id) { s[0] = 5; r = -1; }
    else if (D.status != ST_IDLE) {
#ifdef VGD_CHD
        s[2] = D.run == RUN_DMA ? D.req - D.want : D.done;
#else
        s[2] = D.run == RUN_DMA ? D.req : D.done;
#endif
        s[3] = D.wait;
        if (D.status < ST_DONE) r = 1;
        else {
            r = D.status - 1;
            if (D.err) { s[0] = D.err; s[1] = D.err2; r = -1; }
            if (D.status == ST_DONE) D.status = ST_IDLE;
        }
    }
    D.lock = 0;
    return r;
}

static void exec_server(void)
{
    if (!tas(&D.lock)) return;
    step();
    if (D.run != RUN_WAIT || D.cmdleft) audio_service();    // not before the interrupt of answer() was seen
    D.lock = 0;
}

static void init_system(void)
{
    u32 id = D.id;
    audio_stop();
    while (R32(G1_ST) & 1);
    unhide();
    for (u32 i = 0; i < sizeof(D); i++) ((u8 *) &D)[i] = 0;
    (void) id;
    D.id = 1;
    D.mode = 0x2400;
    D.size = 2048;
    D.bufpos = 512;
    D.drive = GD_PAUSE;
    D.audio = CD_NONE;
    D.trk = cfg.t;
    D.last = 149;
    D.hwmode[1] = 0xb4;
    D.hwmode[2] = 0x19;
    D.hwmode[3] = 8;
#ifdef VGD_CHD
    forget();
#endif
}

static u32 drv_stat(u32 *s)
{
    if (!tas(&D.lock)) return 4;
    audio_service();
    s[0] = R32(G1_ST) & 1 ? GD_PLAY : D.drive;
#ifdef VGD_CD
    s[1] = cfg.flags & VGD_GDROM ? 0x80 : DISC_TYPE;
#else
    s[1] = DISC_TYPE;
#endif
    D.lock = 0;
    return 0;
}

static void dma_ack(void (*f)(u32), u32 arg)
{
    R32(ISTNRM) = 0x4000;
    if (f) f(arg);
}

static u32 valid(u32 id) { return id == D.id && D.status == ST_STREAM; }

static s32 req_dma(u32 id, const u32 *p)
{
    u32 n = p[1];
    if (!valid(id) || D.left < n) return -1;
#ifdef VGD_CHD
    if (D.want) return -1;
    while (D.part && !dma_end());
    if (!n) n = D.left;
    D.left -= n;
    want(p[0], n, 1);
    return 0;
#else
    // the server must not see a transfer which isn't started yet, if an interrupt of the game calls it
    u32 own = tas(&D.lock);
    while (D.part && !dma_end());
    if (!n) n = D.left;                             // a length of 0 is no limit for the hardware (Pro Pinball Trilogy)
    D.left -= n;
    D.dst = p[0];
    D.req = n;
    s32 r = dma_all(n);
    if (own) D.lock = 0;
    return r < 0 ? -1 : 0;
#endif
}

static s32 check_dma(u32 id, u32 *out)
{
    if (!valid(id)) return -1;
#ifdef VGD_CHD
    if (D.want) exec_server();                      // some games may only call this one
    if (D.want || R32(G1_ST) & 1) { *out = D.req - D.want; return 1; }
#else
    if (R32(G1_ST) & 1) { *out = R32(G1_DONE); return 1; }
#endif
    *out = D.left;
    return 0;
}

static s32 abort_cmd(u32 id)
{
    if (id != D.id || D.abort) return -1;
    u32 c = D.cmd;
    if (c < 16 || c > 39 || !(0xe73873u >> (c - 16) & 1)) return -1;
    if (D.status != ST_IDLE && D.status != ST_DONE) D.abort = 1;
    return 0;
}

static void reset(void)
{
    audio_stop();
    while (R32(G1_ST) & 1);
    R8(G1_LOCK) = 0;
    D.drive = GD_PAUSE;
}

static s32 data_type(u32 *p)
{
    s32 r = 0;
    if (!tas(&D.lock)) return 4;
    if (!p[0]) {
        if (!(p[1] & 0x1000) && ((p[2] & 0x1ff) || p[2] > 0xc00)) r = -1;
        else { D.mode = p[1] | p[2]; D.size = p[3]; }
    } else if (p[0] == 1) {
        p[1] = D.mode & 0xf000;
        p[2] = D.mode & 0xe00;
        p[3] = D.size;
    } else r = -1;
    D.lock = 0;
    return r;
}

#ifndef VGD_CHD                                     // never used by these games
static void pio_callback(void (*f)(u32), u32 arg) { D.cb = f; D.cbarg = f ? arg : 0; }

static s32 req_pio(u32 id, const u32 *p)
{
    if (!valid(id) || D.left < p[1]) return -1;
    D.left -= p[1];
    D.dst = p[0];
    D.req = p[1];
    return 0;
}

static s32 check_pio(u32 id, u32 *out)
{
    if (!valid(id)) return -1;
    if (D.req) { *out = D.done; return 1; }
    *out = D.left;
    return 0;
}
#endif

static void nothing(void) { D.err = 5; }

void *const functions[16] __attribute__((section(".table"))) = {
    req_cmd, get_stat, exec_server, init_system, drv_stat, dma_ack, req_dma, check_dma, abort_cmd, reset, data_type,
#ifdef VGD_CHD
    nothing, nothing, nothing, nothing, nothing
#else
    pio_callback, req_pio, check_pio, nothing, nothing
#endif
};

// "system information" vector of the BIOS. Each program calls it once (function 0) when it starts: the right time to fix
// the ones that restore the driver of the BIOS from the rom (Phantasy Star Online): they copy the current one on itself
u32 sysinfo(u32 a, u32 b, u32 c, u32 f)
{
#ifndef VGD_CHD
    if (!f) {
        for (u32 *p = (u32 *) 0x8c010000; p < (u32 *) 0x8c800000; p++)
            if (p[0] == 0xa0001000 && p[1] == VGD_BASE) p[0] = VGD_BASE;
    }
#endif
    a = ((u32 (*)(u32, u32, u32, u32)) 0x8c003c00)(a, b, c, f);
    // function 0 reads them from the flash rom: the game must see a console of its own region
    R8(0x8c000072) = cfg.region;
    R8(0x8c000074) = cfg.standard;
    return a;
}

// The flash memory is on the same bus as the drive: it can't be read during a dma. The functions of the BIOS refuse to do it, but
// they can be interrupted, and the program which interrupts them may start a dma (threads of Windows CE). This never happens
// with a disc, the drive is busy nearly all the time. They only read up to 64 bytes: without interrupts here
u32 flash(u32 a, u32 b, u32 c, u32 f)
{
    u32 sr = irq_off();
    a = ((u32 (*)(u32, u32, u32, u32)) 0x8c003d00)(a, b, c, f);
    irq_on(sr);
    return a;
}

// function 1 of the BIOS "misc" vector goes back to its menu: here to the front end
u32 misc(u32 f, u32 a, u32 b, u32 c)
{
    if (f == 1) {                                   // see leave() in boot.c. It replaces this memory: runs from a copy
        irq_off();
        for (u32 i = 0; i < VGD_EXIT_SIZE; i += 4) R32(0xac00c000 + i) = R32(VGD_EXIT + i);
        // with its own stack: the one of a Windows CE game can't be used any more when the mmu is off
        __asm__ volatile("mov %1, r15\n\tjmp @%0\n\tnop" :: "r"(0xac00c000), "r"(0xac00fff0));
    }
    return ((u32 (*)(u32, u32, u32, u32)) 0x8c000800)(f, a, b, c);
}
