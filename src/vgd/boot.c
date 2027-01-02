// boot stage: installs the virtual GD-ROM, loads the game from it and starts it in the state left by the BIOS
#include "vgd.h"
#include "state.h"
#define R8(a)  (*(volatile u8  *)(a))
#define R16(a) (*(volatile u16 *)(a))
#define R32(a) (*(volatile u32 *)(a))
extern vgd_config_t config;
extern const u32 drv[], drv_end[];
void enter(void);
#ifdef VGD_CD
extern u32 first[];                                 // address of the boot code of the disc
#endif

static u32 gdc(u32 a, u32 b, u32 f)
{
    return ((u32 (*)(u32, u32, u32, u32)) R32(0x8c0000c0))(a, b, 0, f);
}

static s32 command(u32 c, const u32 *p)
{
    u32 s[4], id = gdc(c, (u32) p, 0);
    s32 r;
    do { gdc(0, 0, 2); r = gdc(id, (u32) s, 1); } while (r == 1 || r == 4);
    return r == 2 ? 0 : -1;
}

static s32 read(void *d, u32 fad, u32 n)
{
    u32 p[4] = { fad, n, (u32) d & 0x1fffffff, 0 };
    return command(17, p);
}

static void fail(u32 color) { R32(0xa05f8040) = color; for (;;); }

#ifdef VGD_CD
#define DATA_FAD    (config.t[config.tracks - 1].fad & 0xffffff)    // start of the data: the last track
#else
#define DATA_FAD    45150
#endif

static u32 up(u32 c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

// European games which only start with the PAL standard, even if the console has another one (region changers)
static const char pal_only[][11] = {
    "T-9709D-50",       // San Francisco Rush 2049
    "T-8112D-50",       // South Park Rally
    "T7014D  50",       // Super Runabout
    "T10001D 50",       // MTV Sports - Skateboarding
    "MK-5101050",       // Snow Surfers
    "12502D-50 ",       // Caesars Palace 2000
    "T46605D 80",       // Evil Twin
    "T36808D 09",       // Sydney 2000
    "T17718D 50",       // Dinosaur
};

// and the other way
static const char ntsc_only[][11] = {
    "T-9702D-50",       // Hydro Thunder
};

static u32 listed(const u8 *ip, const char (*list)[11], u32 n)
{
    u32 k;
    while (n--) {
        for (k = 0; k < 10 && ip[0x40 + k] == list[n][k]; k++);
        if (k == 10) return 1;
    }
    return 0;
}
#define LISTED(ip, l) listed(ip, l, sizeof(l) / sizeof(l[0]))

// region and tv standard for the game: those of the console if they are supported by the game
static void set_region(const u8 *ip, volatile vgd_config_t *c)
{
    static const char symbols[] = "JUE";
    u32 i, k, all = 0;
    ((u32 (*)(u32, u32, u32, u32)) 0x8c003c00)(0, 0, 0, 0);                 // reads the ones of the console
    c->region = R8(0x8c000072);
    c->standard = R8(0x8c000074);
    for (i = 0; i < 8; i++) for (k = 0; k < 3; k++) if (ip[0x30 + i] == symbols[k]) all |= 1 << k;
    if (!all) return;
    k = c->region - '0';
    if (k > 2 || !(all >> k & 1)) c->region = all & 2 ? '1' : all & 4 ? '2' : '0';
    if (!(all & 4)) c->standard = '0';
    if (LISTED(ip, pal_only)) c->standard = '1';
    if (LISTED(ip, ntsc_only)) c->standard = '0';
    R8(0x8c000072) = c->region;
    R8(0x8c000074) = c->standard;
}

// San Francisco Rush 2049 adds up the code of the GD-ROM driver of the BIOS, in two functions. With another driver, the first one
// changes a value in the stack, and the second one locks the main menu. Both now return 0 at once, as with the original driver
static void patch_rush(const u8 *ip, u32 size)
{
    if (ip[0x40] != 'T' || ip[0x41] != '-' || ip[0x42] != '9' || ip[0x43] != '7' || ip[0x44] != '0') return;
    for (volatile u16 *p = (volatile u16 *) 0xac010000, *e = p + size / 2 - 16; p < e; p += 2) {
        if (p[0] != 0xe18c || p[2] != 0x4128 || p[4] != 0x4118 || p[6] != 0x321c || p[7] != 0x6125 || p[8] != 0x4310) continue;
        p[0] = 0xe000;                                  // mov #0, r0
        p[1] = 0x000b;                                  // rts
        p[2] = 0x0009;
    }
}

// uncached, and without the instruction cache: eight words at a time to read less code
static void clear(u32 from, u32 to)
{
    for (volatile u32 *p = (volatile u32 *) from; p < (volatile u32 *) to; p += 8) {
        p[0] = 0; p[1] = 0; p[2] = 0; p[3] = 0; p[4] = 0; p[5] = 0; p[6] = 0; p[7] = 0;
    }
}

#ifdef VGD_CD
// The BIOS scrambles the program of a cd: each part of 2 MB, 1 MB, 512 KB... is a mix of slices of 32 bytes. The images may contain
// it as on the disc, or ready to run. In a program, many instructions read an address which is close to them: these are only
// found if the slices are in the right order. Counts them in the first 256 KB
static u32 readable(u32 size)
{
    u32 hits = 0, n = (size > 0x40000 ? 0x40000 : size) >> 1;
    const volatile u16 *p = (const volatile u16 *) 0xac010000;
    for (u32 i = 0; i < n; i++) {
        u32 v = p[i];
        if (v >> 12 != 0xd) continue;                   // mov.l @(disp, pc), rn
        u32 a = (i & ~1) + 2 + ((v & 255) << 1);
        if (a + 1 >= n || a >> 4 == i >> 4) continue;   // the same slice: always in the right order
        v = p[a + 1] >> 8;
        hits += v == 0x8c || v == 0xac || v == 0x0c || v == 0xa0 || v == 0xff;
    }
    return hits;
}

static u32 contains(u32 from, u32 size, const u8 *what, u32 len)
{
    for (u32 i = 0; i < size; i += 4) {
        u32 v = R32(from + i);
        for (u32 k = 0; k < 4; k++, v >>= 8) if ((v & 255) == what[0]) {
            const volatile u8 *p = (const volatile u8 *) from + i + k;
            u32 n = 1;
            while (n < len && p[n] == what[n]) n++;
            if (n == len) return 1;
        }
    }
    return 0;
}

// The program of some discs isn't scrambled, and their boot code puts it back in order after the BIOS. To do it, this code must
// contain the two constants of the formula
static u32 scrambles(const volatile u16 *ip)
{
    u32 found = 0;
    for (u32 i = 0x100; i < 0x4000; i++) found |= ip[i] == 2109 ? 1 : ip[i] == 9273 ? 2 : 0;
    return found == 3;
}

#define SPARE   0xacd00000u                             // 2 MB, then the order of the slices
static void unscramble(u32 size)
{
    volatile u32 *d = (volatile u32 *) 0xac010000, *t = (volatile u32 *) SPARE;
    volatile u16 *order = (volatile u16 *) (SPARE + 0x200000);
    u32 seed = size & 0xffff, i, x, v;
    for (u32 part = 0x200000; part >= 32; part >>= 1) while (size >= part) {
        u32 n = part >> 5;
        for (i = 0; i < part >> 2; i += 8) {
            t[i] = d[i]; t[i + 1] = d[i + 1]; t[i + 2] = d[i + 2]; t[i + 3] = d[i + 3];
            t[i + 4] = d[i + 4]; t[i + 5] = d[i + 5]; t[i + 6] = d[i + 6]; t[i + 7] = d[i + 7];
        }
        for (i = 0; i < n; i++) order[i] = i;
        const volatile u32 *s = t;
        for (i = n; i--; s += 8) {
            seed = (seed * 2109 + 9273) & 0x7fff;
            x = ((seed + 0xc000) & 0xffff) * i >> 16;
            v = order[i]; order[i] = order[x]; order[x] = v;
            volatile u32 *o = d + (order[i] << 3);
            o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; o[3] = s[3]; o[4] = s[4]; o[5] = s[5]; o[6] = s[6]; o[7] = s[7];
        }
        d += part >> 2;
        size -= part;
    }
}
#endif

// video timings left by the BIOS: state.h has those of a NTSC television
static const u32 video[][3] = {     // register, vga cable, pal television
    { 0xa05f8044, 0x0080000d, 0x0000000d },
    { 0xa05f8054, 0x00200000, 0x00200a00 },
    { 0xa05f805c, 0x00177e7f, 0x2813be7f },
    { 0xa05f8064, 0x00600000, 0x00600a00 },
    { 0xa05f80c8, 0x03450000, 0x034b0000 },
    { 0xa05f80d0, 0x00000100, 0x00000190 },
    { 0xa05f80d4, 0x007e0345, 0x008d034b },
    { 0xa05f80d8, 0x020c0359, 0x0270035f },
    { 0xa05f80dc, 0x00280208, 0x002c026c },
    { 0xa05f80e0, 0x03f1933f, 0x07d6a53f },
    { 0xa05f80ec, 0x000000a8, 0x000000ae },
    { 0xa05f80f0, 0x00280028, 0x002e002d },
};

static void set_video(void)
{
    R32(0xff80002c) = (R32(0xff80002c) & 0xfff0ffff) | 0x000a0000;
    u32 i, m = !(R16(0xff800030) >> 8 & 3) ? 1 : R8(0x8c000074) == '1' ? 2 : 0;
    if (m) for (i = 0; i < sizeof(video) / sizeof(video[0]); i++) R32(video[i][0]) = video[i][m];
}

static inline __attribute__((always_inline)) void aica(u32 reg, u32 v)
{
    while (R32(0xa05f688c) & 0x11);                     // the sound chip is slow: waits for the previous writes
    R32(0xa0700000 + reg) = v;
}

// The sound chip and the processor have different crystals. Their speeds are compared during 0.1 s, with a silent sound: the
// driver then knows where the music is without the help of the sound chip (see cdda.h)
static u32 measure_rate(void)
{
    u32 c0, c1, t0, t, n, q = 0;
    for (n = 4; n < 0x48; n += 4) aica(n, n == 0x0c ? 0x8000 : n == 0x10 || n == 0x14 ? 0x1f : 0);
    aica(0x280c, 0);                                                // observed channel
    aica(0, 0xc200);
    R16(0xff000088) = 0x2000;                                       // performance counter 2: elapsed cycles
    R16(0xff000088) = 0xc023;
#define CYCLES R32(0xff100010)
#define SAMPLE (R32(0xa0702814) & 0xffff)
    do c0 = SAMPLE; while (c0 < 16 && CYCLES < 20000000);
    while ((c1 = SAMPLE) == c0 && CYCLES < 20000000);               // the beginning of a sample
    t0 = CYCLES;
    while ((n = SAMPLE) < c1 + 4410 && CYCLES < 60000000);
    t = CYCLES - t0;
    n = (n - c1) << 12;
    R16(0xff000088) = 0;
    for (u32 i = 0; i < 32; i++) {                                  // n * 2^44 / t
        n <<= 1;
        q <<= 1;
        if (n >= t) { n -= t; q |= 1; }
    }
    return q > 3800000000u && q < 3980000000u ? q : 3888825136u;    // 199.5 MHz
}

// the parts of the processor and of the sound chip which were used by the front end, as the BIOS leaves them.
// The timer 0 is important: the BIOS lets it run, and some games measure the time with it without starting it
// (Magforce Racing, UEFA Dream Soccer: all their delays were over at once)
static void reset_hardware(void)
{
    u32 i, r;
    for (i = 0; i < 64; i++) aica(i << 7 | 0x14, 0x1f);             // fast release, and stops the channels
    for (i = 0; i < 64; i++) aica(i << 7, i == 63 ? 0x8000 : 0);
    for (i = 0; i < 64; i++) for (r = 4; r < 0x48; r += 4) if (r != 0x14) aica(i << 7 | r, 0);
    aica(0x2040, 0);                                                // level of the CD input
    aica(0x2044, 0);
    R16(0xff000084) = 0;                                            // performance counter 0
    R16(0xffe80008) = 0;                                            // serial port
    R16(0xffe80018) = 0;
    R32(0xff000024) = 0x20;
    R32(0xff000038) = 0;                                            // store queues
    R32(0xff00003c) = 0;
    R8(0xffd80004) = 0;                                             // timers
    R8(0xffd80000) = 0;
    for (i = 0; i < 3; i++) {
        R32(0xffd80008 + i * 12) = 0xffffffff;
        R32(0xffd8000c + i * 12) = 0xffffffff;
        R16(0xffd80010 + i * 12) = i ? 0 : 2;
    }
    R8(0xffd80004) = 1;
}

// Leaves the game: starts DreamBoot from the BIOS chip, with the functions of the BIOS restored in RAM as when the console is
// turned on. DreamBoot then starts the front end. A restart of the console does the same with another BIOS, but with this one
// the hard drive can't be used afterwards.
// Called by the driver from a copy in uncached memory, with the interrupts disabled: no function calls, no data
__attribute__((section(".leave"))) void leave(void)
{
#define ROM(a) R32(0xa0000000 + (a))
#define RAM(a) R32(0xac000000 + (a))
    u32 i, moved = ROM(0x1ffa0c) == 0xd09f2f06 ? 0x1ffa0c - 0x100 : 0;      // a custom BIOS moves the first functions
    while (R32(0xa05f7418) & 1);                                            // the drive
    // the music is read in parts: if the rest of its command is never read, the drive refuses everything. A limit, as it may not answer
    i = R8((DRV_CFG | 0x20000000) + __builtin_offsetof(vgd_config_t, device));
    if ((R8(0xa05f7098) ^ i) & 0x10) R8(0xa05f7098) = 0xe0 | i;
    for (i = 0x200000; i; i--) {
        for (u32 j = 0; j < 4; j++) (void) R8(0xa05f7018);                  // 400 ns
        u32 st = R8(0xa05f7018);
        if (!(st & 0x88)) break;
        if (!(st & 0x80)) (void) R16(0xa05f7080);
    }
    (void) R8(0xa05f709c);                                                  // its interrupt
    R8(0xa05f7018) = 0;
    R32(0xa05f6c14) = 0;                                                    // controllers, sound and video transfers
    R32(0xa05f7814) = 0;
    R32(0xa05f7c14) = 0;
    for (i = 0xffa0000c; i < 0xffa00040; i += 16) R32(i) = 0;               // dma controller of the processor: it must stay on,
    R32(0xffa00040) = 0x8201;                                               // without it nothing works, not even the controllers
    R32(0xff000010) = 0;                                                    // mmu (Windows CE)
    R32(0xff00001c) = 0x808;                                                // caches
    __asm__ volatile("stc sr, %0\n\tand %1, %0\n\tldc %0, sr" : "=&r"(i) : "r"(~0x8000));     // floating point unit on (Windows CE turns it off)
    aica(0x2c00, 1);                                                        // the processor and the channels of the sound chip
    for (i = 0; i < 64; i++) {
        aica(i << 7 | 0x14, 0x1f);
        aica(i << 7, 0x8000);
    }
    if (!(R8((DRV_CFG | 0x20000000) + __builtin_offsetof(vgd_config_t, flags)) & VGD_LOADER)) for (;;) R32(0xa05f6890) = 0x7611;
    for (i = 0x100; i < 0x100000; i += 4) {
        if (i == 0x40c) moved = 0;
        if (i == 0x4000) i = 0x10000;
        RAM(i) = ROM(i + moved);
    }
    RAM(0xb0) = 0x8c003c00;
    RAM(0xb4) = 0x8c003b80;
    RAM(0xb8) = 0x8c003d00;
    RAM(0xbc) = 0x8c001000;
    RAM(0xc0) = 0x8c0010f0;
    RAM(0xe0) = 0x8c000800;
    ((void (*)(void)) 0xac010000)();
    for (;;);
}

#ifdef VGD_CHD
#define CHD_BOOT_WORK 0x8cfc0000u                       // during the start, this program is at the end of the RAM
#define CHD_BOOT_CACHE 0x8cfd0000u
extern const chd_index_t chd_index;

static void index_to(volatile u32 *p) { for (u32 i = 0; i < sizeof(chd_index) / 4; i++) p[i] = ((const u32 *) &chd_index)[i]; }

static void chd_work(u32 a, u32 cache)
{
    chd_info_t *info = CHD_INFO((vgd_config_t *) (DRV_CFG | 0x20000000));
    volatile chd_work_t *w = (volatile chd_work_t *) (a | 0x20000000);
    *(volatile u32 *) &info->work = a;
    *(volatile u16 *) &info->cache = cache >> 8;
    index_to((volatile u32 *) &w->index);
    w->mark1 = w->mark2 = CHD_MARK;
}

__attribute__((noinline)) static void caches(u32 v)     // called in uncached memory
{
    R32(0xff00001c) = v;
    for (u32 i = 0; i < 8; i++) __asm__ volatile("nop");
}
#endif

void boot(void)
{
    u32 i, n;
    R32(0xff00001c) = 0x0808;                           // caches off while the memory is prepared
    for (i = 0; i < 8; i++) __asm__ volatile("nop");
    // the whole memory of the game, except the BIOS area and this program
    clear(0xac004000, 0xacff0000);
    u32 *d = (u32 *) (VGD_BASE | 0x20000000);
    for (const u32 *s = drv; d < (u32 *) (VGD_END | 0x20000000); s++) *d++ = s < drv_end ? *s : 0;
    d = (u32 *) ((DRV_CFG) | 0x20000000);
    for (i = 0; i < sizeof(config) / 4; i++) d[i] = ((u32 *) &config)[i];
    volatile u8 *flags = (volatile u8 *) ((DRV_CFG | 0x20000000) + __builtin_offsetof(vgd_config_t, flags));
    *flags = 0;                                         // full speed until the game starts
    for (i = 0; i < sizeof(sysvars) / 4; i += 2) R32(0xac000000 | sysvars[i]) = sysvars[i + 1];
    R32(0xac0000e0) = DRV_MISC;
    for (i = 0; i < VGD_EXIT_SIZE; i += 4) R32(VGD_EXIT + i) = R32((u32) leave + i);
    R32(0xac0000b0) = DRV_SYS;
    R32(0xac0000b8) = DRV_FLASH;

#ifdef VGD_CHD
    // the decompression needs the caches. Nothing is only written in them (write-through): they can be turned off at any time
    chd_work(CHD_BOOT_WORK, CHD_BOOT_CACHE);
    ((void (*)(u32)) ((u32) caches | 0x20000000))(0x90b);
#endif
    gdc(0, 0, 3);
    if (command(24, 0)) fail(0xff0000);
    u8 *ip = (u8 *) 0xac008000, *tmp = (u8 *) 0xacfe0000;
    if (read(ip, DATA_FAD, 16)) fail(0xff0000);
    if (read(tmp, DATA_FAD + 16, 1)) fail(0xff00ff);
#define LE(q) ((q)[0] | (q)[1] << 8 | (q)[2] << 16 | (u32) (q)[3] << 24)
    u32 dir = LE(tmp + 158), len = LE(tmp + 166), lba = 0, size = 0;
    if (len > 0xf000) len = 0xf000;
    if (read(tmp, dir + 150, (len + 2047) >> 11)) fail(0xff00ff);
    for (i = 0; i < len && !lba;) {
        u8 *e = tmp + i;
        if (!e[0]) { i = (i + 2048) & ~2047; continue; }
        for (n = 0; n < 16 && ip[0x60 + n] > ' ' && up(e[33 + n]) == up(ip[0x60 + n]); n++);
        if (n && (n == 16 || ip[0x60 + n] <= ' ') && (n == e[32] || e[33 + n] == ';')) { lba = LE(e + 2); size = LE(e + 10); }
        i += e[0];
    }
    if (!lba) fail(0xffff00);
    // Windows CE: a header of one sector, with the address and the position of the program
    if (read(tmp, lba + 150, 1)) fail(0x00ffff);
    if (LE(tmp + 20) == 0x0c010000 && LE(tmp + 24) == 2048) { lba++; size -= 2048; }
    n = (size + 2047) >> 11;
    if (read((void *) 0x8c010000, lba + 150, n)) fail(0x00ffff);
#ifdef VGD_CD
    if (size < SPARE - 0xac010000) {
        i = readable(size);
        unscramble(size);
        // it was ready to run
        if (i >= readable(size) * 2 && !scrambles((u16 *) ip) && read((void *) 0x8c010000, lba + 150, n)) fail(0x00ffff);
        clear(SPARE, SPARE + 0x220000);
    }
#endif
#ifdef VGD_CD
    // the games sold on gd-roms need the speed of a real drive, see drv.c
    // Nearly all homebrew uses KallistiOS, which contains its own name
    static const u8 kos[] = "KallistiOS";
    if (contains(0xac010000, size, kos, sizeof(kos) - 1)) config.flags &= ~VGD_PACED;
    // These games only start from a gd-rom. To run from a cd, some of them look for the instructions of the BIOS which find the
    // type of the disc (the same in all its versions) and replace them
    static const u8 type[] = {0x7c, 0x67, 0x20, 0x35, 0x01, 0x8d, 0x0f, 0xe3, 0x73, 0x65};
    if (contains(0xac008000, size + 0x8000, type, sizeof(type))) config.flags |= VGD_GDROM;
    // Some programs ask the console to check its whole BIOS chip again. A custom BIOS only passes with its first 1024 bytes, and
    // the hard drive is locked until the console is turned off. The check was already done: write to its result instead, which
    // can only be read. Not found if the program is encrypted (Xenocider): it needs a BIOS with a valid checksum (DreamBoot 1.3.1)
    for (i = 0; i < size + 0x8000; i += 4) if (R32(0xac008000 + i) == 0xa05f74e4) R32(0xac008000 + i) = 0xa05f74ec;
#endif
#ifdef VGD_CHD
    // For the game: the places that none of these games uses, except KenJu (T0019M) which has a big free part
    ((void (*)(u32)) ((u32) caches | 0x20000000))(0x808);
    clear(CHD_BOOT_WORK | 0x20000000, (CHD_BOOT_WORK | 0x20000000) + sizeof(chd_work_t));
    clear(CHD_BOOT_CACHE | 0x20000000, (CHD_BOOT_CACHE | 0x20000000) + sizeof(chd_cache_t));
    if (R32(0xac008040) == 0x31303054 && R32(0xac008044) == 0x20204d39) chd_work(0x8c210000, 0x8c220000);
    else chd_work(0x8cfec800, 0x8cfd2f00);
    chd_copy_t *copy = (chd_copy_t *) (CHD_COPY | 0x20000000);
    index_to((volatile u32 *) &copy->index);
    *(volatile u32 *) &copy->mark = CHD_MARK;
#endif
    patch_rush(ip, size);
    clear(0xa5000000, 0xa5800000);                      // video memory: the last picture would be visible around the one of some games
    u32 wince = R32(0xac008060) == 0x4e495730 || R32(0xac010040) == 0x43454345 ? VGD_WINCE : 0;
    gdc(0, 0, 3);
    R32(0xa05f6900) = 0xffffffff;
    for (i = 0; i < sizeof(regs) / 4; i += 2) R32(regs[i]) = regs[i + 1];
#ifdef VGD_CD
    if (R32(0xac00e004) == 0xac010000)                  // the boot code of homebrew has instructions here
#endif
    R32(0xac00e004) = 0x8c010000;
#ifdef VGD_CD
    // the first part of the boot code isn't useful, except when it was replaced by something else
    i = R32(0xac00b800);
    if (i != 0x6f03d005 && i != 0x402bd006) *(volatile u32 *) ((u32) first | 0x20000000) = 0xac00b800;
#endif
    command(24, 0);                                     // the drive must be ready: Knights of Valour reads without an init
    set_region(ip, (volatile vgd_config_t *) (DRV_CFG | 0x20000000));
    *flags = config.flags | wince;
    ((volatile vgd_config_t *) (DRV_CFG | 0x20000000))->rate = measure_rate();
    set_video();
    reset_hardware();
    ((void (*)(void)) ((u32) enter | 0x20000000))();
}
