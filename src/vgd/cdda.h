// CD audio. The sectors are copied from the hard drive to a ring in the sound memory, played by two channels of the AICA.
// Both read the same interleaved samples at twice the rate, starting one sample apart: nothing to convert.
// The ring is a part of the sound memory the game doesn't use (the same value in a whole kilobyte), checked again before each write.
//
// The position is only known from a clock of the processor, compared once with the one of the sound chip when the game is
// started (cfg.rate). The sound chip has a register for it, but the channel to observe is chosen by another one, which the
// sound drivers of most games change thousands of times per second: both would read the position of a wrong channel.

#define AICA(r)     (0xa0700000 + (r))
#define ARAM        0xa0800000
#define PMCR2       0xff000088      // performance counter 2: elapsed cpu cycles
#define PMCTR2L     0xff100010
#define FULL        255             // sectors of 512 bytes (128 samples): 0.74 s, limit of the length of a loop

static struct {
    u32 ring, size;                 // address, sectors
    u32 bad;                        // the memory from here to the end was overwritten: 0 if it wasn't
    u32 wr;                         // sectors written since the beginning of the playback
    u32 played, loop;               // samples played, and when the current turn of the ring began
    u32 clk, frac;
    u32 from, base;                 // fad of the sample "base"
    u32 next;                       // sector where the next repetition begins
    u32 stop;                       // sector where the sound ends
    u32 vol[2];
    u8  ch, on;
    u8  chk[FULL];                  // part of what each sector of the ring contains
#ifndef VGD_CD
    u32 old;                        // size of the last ring
#endif
} A;

static u32 g2_lock(void)
{
    u32 sr = irq_off();
    R32(0xa05f781c) = R32(0xa05f783c) = R32(0xa05f785c) = 1;
    while (R32(0xa05f688c) & 0x30);
    return sr;
}

static void g2_unlock(u32 sr)
{
    R32(0xa05f781c) = R32(0xa05f783c) = R32(0xa05f785c) = 0;
    irq_on(sr);
}

static void g2_fifo(void) { while (R32(0xa05f688c) & 0x11); }

static u32 g2_read(u32 a) { u32 sr = g2_lock(), v = R32(a); g2_unlock(sr); return v; }

static void g2_write(u32 a, u32 v) { u32 sr = g2_lock(); g2_fifo(); R32(a) = v; g2_unlock(sr); }

// 512 bytes from the drive (or silence) to the sound memory
static void g2_sector(u32 a, u32 drive)
{
    for (u32 i = 0; i < 4; i++) {
        u32 sr = g2_lock();
        for (u32 j = 0; j < 32; j++, a += 4) {
            u32 v = 0;
            if (!(j & 7)) g2_fifo();
            if (drive) { v = R16(ATA_DATA); v |= R16(ATA_DATA) << 16; }
            R32(a) = v;
        }
        g2_unlock(sr);
    }
}

static u32 chan(u32 i) { return AICA((A.ch + i) << 7); }

// The sound library of Sega stops any channel which reached the end of its samples, also the ones it doesn't know: here each
// time the ring begins again. With a release rate of 0 the sound of a stopped channel goes on, at the same level
static u32 ours(void)
{
    for (u32 i = 0; i < 2; i++)
        if ((u16) g2_read(chan(i) + 4) != (u16) (A.ring + i * 2) || g2_read(chan(i) + 0x14) & 0x1f) return 0;
    return 1;
}

static void key_off(void)
{
    if (!A.on) return;
    A.on = 0;
    if (!ours()) return;
    for (u32 i = 0; i < 2; i++) g2_write(chan(i) + 0x14, 0x3c1f);
    g2_write(chan(0), 0);
    g2_write(chan(1), 0x8000);
}

static void volume(void)
{
    for (u32 i = 0; i < 2; i++) {
        u32 v = g2_read(AICA(0x2040 + i * 4)) & 0xf1f;  // level and pan of the CD input
        if (v != A.vol[i]) { A.vol[i] = v; g2_write(chan(i) + 0x24, v); }
    }
}

static void key_on(void)
{
    static const u16 r[] = { 0, 0, 0x1f, 0x3c00, 0x800, 0, 0, 0, 0x24 };
    for (A.ch = 62; A.ch > 46; A.ch -= A.ch == 62 ? 4 : 12)
        if (!((g2_read(chan(0)) | g2_read(chan(1))) & 0x4000)) break;
    for (u32 i = 0; i < 2; i++) {
        u32 c = chan(i), sa = (A.ring & 0x1fffff) + i * 2;
        g2_write(c + 4, sa & 0xffff);
        for (u32 j = 0; j < 9; j++) g2_write(c + 8 + j * 4, j == 1 ? A.size << 8 : r[j]);
        A.vol[i] = 0;
    }
    volume();
    u32 sa = A.ring >> 16 & 0x1f;
    g2_write(chan(1), 0x4200 | sa);
    g2_write(chan(0), 0xc200 | sa);
    A.on = 1;
    A.played = A.loop = A.frac = 0;
}

static u32 ring_ok(u32 i);

#ifndef VGD_CD      // no room for it in this one
// the game wrote in the ring, and there is no other place: clears what is left of it, to find it again as free memory. Not the
// sectors next to an overwritten one: the game may have written a part of them
static void ring_free(void)
{
    for (u32 i = 0, ok = 1; i <= A.old; i++) {
        ok = i == A.old || ring_ok(i) ? ok + 1 : 0;
        if (ok > 2) g2_sector(A.ring + ((i - 1) << 9), 0);
    }
}
#endif

// looks for a free part in the sound memory. The library of most games works below 0x15000, also in the parts which look free.
// The reverb writes to its memory all the time, which looks free when nothing can be heard. The register with its address can't
// be read, but these are 16 bits floating point numbers, and the exponent of a silence is 12 (0 is written 0x6000). When the
// game has just cleared it nothing shows it: it is in the first 256 KB in most games, used only if there is nothing else
static void find_ring(void)
{
    u32 best, run, at = 0, low = 256;
again:
    best = run = 0;
    for (u32 kb = A.bad ? (A.bad - ARAM) >> 10 : 2047; kb >= low && best < 130; kb--) {
        u32 a = ARAM + (kb << 10), sr = g2_lock(), w = R32(a);
        u32 ok = w == R32(a + 340) && w == R32(a + 680) && w == R32(a + 1020) && (w & 0x7800) != 0x6000;
        g2_unlock(sr);
        run = ok ? run + 1 : 0;
        if (run > best) { best = run; at = a; }
    }
    if (best < 34) {
#ifndef VGD_CD
        // not if the last ring was overwritten at once: it would be again
        if (A.bad && A.wr > 512) { ring_free(); A.bad = 0; goto again; }
#endif
        if (low == 256) { low = 84; goto again; }
    }
    A.size = 0;
    if (best < 8) { A.bad = 0; return; }
    A.ring = at + 1024;
    A.size = (best - 2) << 1;
    if (A.size > FULL) A.size = FULL;
#ifndef VGD_CD
    A.old = A.size;
#endif
    for (u32 i = 0; i < A.size; i++) A.chk[i] = g2_read(A.ring + (i << 9) + 256);
}

static u32 ring_ok(u32 i) { return (u8) g2_read(A.ring + (i << 9) + 256) == A.chk[i]; }

static u32 ring_index(u32 s) { s -= A.loop >> 7; while (s >= A.size) s -= A.size; return s; }

// elapsed cpu cycles. No game measures the time with this counter. The first versions of Windows CE let it count something
// else and never read it
static u32 clock(void)
{
    if ((R16(PMCR2) & 0xc03f) != 0xc023) {
        R16(PMCR2) = 0x2000;
        R16(PMCR2) = 0xc023;
        A.clk = D.clk = 0;
    }
    return R32(PMCTR2L);
}

static void tick(void)
{
    u32 c = clock(), n = A.size << 7;
    A.frac += (u64) (c - A.clk) * cfg.rate >> 32;       // 1/4096 sample
    A.clk = c;
    A.played += A.frac >> 12;
    A.frac &= 4095;
    while (n && A.played - A.loop >= n) A.loop += n;
}

static u32 position(void)
{
    if (D.audio != CD_PLAYING) return D.audio == CD_PAUSED ? D.cur : D.last;
    return A.from + ((u64) (A.played - A.base) * 7304302u >> 32);       // / 588
}

// end of the audio data of a track (fad)
static u32 track_end(const vgd_track_t *t)
{
    u32 i = t - cfg.t + 1;
#ifdef VGD_CD
    if (i + 1 == cfg.session) return cfg.leadout0;
#else
    if (i == 2) return cfg.leadout0;
#endif
    if (i == cfg.tracks) return cfg.last;
    return fad_of(t + 1) - (t[1].fad >> 24 & TRK_DATA ? 150 : 0);
}

static void audio_from(u32 fad)
{
    const vgd_track_t *t = track_at(fad);
    pio_seek(t, ((fad - fad_of(t)) * 2352 + TRK_POS(t)) & ~511);
}

// next sector of the ring: 0 if the drive isn't ready
static u32 feed(void)
{
    u32 i = ring_index(A.wr), quiet = A.stop;
    while (!quiet) {
        u32 e = track_end(D.trk), last = 0;
        if (e >= D.end) { e = D.end; last = 1; }
        if (D.trk->fad >> 24 & TRK_DATA) { quiet = A.stop = A.wr + 1; break; }
        if (D.pos + 512 <= (e - fad_of(D.trk)) * 2352 + TRK_POS(D.trk)) break;
        if (!last) {
            if (D.trk - cfg.t + 1 < cfg.tracks) { pio_seek(D.trk + 1, TRK_POS(D.trk + 1) & ~511); continue; }
        } else if (D.repeat && D.start < D.end) {
            if (A.next) return 0;
            A.next = A.wr;
            audio_from(D.start);
            continue;
        }
        quiet = A.stop = A.wr + 1;
    }
    u32 a = A.ring + (i << 9);
    if (quiet) g2_sector(a, 0);
    else {
        s32 r = pio_sector((void *) a);
        if (!r) return 0;
        if (r < 0) { pio_seek(D.trk, D.pos + 512); g2_sector(a, 0); }
        else D.pos += 512;
    }
    A.chk[i] = g2_read(a + 256);
    A.wr++;
    return 1;
}

static void fill(u32 until, u32 n, u32 patience)
{
    for (u32 w = 0; A.wr < until && n;)
        if (feed()) { n--; w = 0; } else if (++w > patience) break;
}

static void audio_off(void)
{
    key_off();
    while (D.cmdleft) if (pio_sector(0) < 0) break;
}

// the sound begins once there is enough of it. Windows CE only calls the driver twice per second: wait for the drive
static void audio_begin(void)
{
    u32 ce = cfg.flags & VGD_WINCE, n = A.size - 1;
    if (!ce && n > 64) n = 64;
    fill(n, n, ce ? 5000 : 10);
    if (A.wr < n) return;
    key_on();
    A.clk = clock();
}

// (re)starts the sound from a position
static void audio_start(u32 fad)
{
    audio_off();
    for (u32 i = 0; i < A.size; i++) if (!ring_ok(i)) { A.size = 0; A.bad = A.ring; break; }
    if (!A.size) find_ring();
    R8(ATA_CTL) = 2;
    A.wr = A.next = A.stop = A.base = A.played = A.loop = 0;
    A.from = fad;
    A.clk = clock();
    if (!A.size) return;
    audio_from(fad);
    audio_begin();
}

static void audio_stop(void)
{
    if (D.audio == CD_PLAYING || D.audio == CD_PAUSED) D.last = position();
    D.audio = CD_NONE;
    audio_off();
}
static void audio_play(void)
{
    audio_off();
    if (A.size < FULL) {                                // maybe there is more room now
#ifdef VGD_CD
        for (u32 i = 0; i < A.size; i++) if (ring_ok(i)) g2_sector(A.ring + (i << 9), 0);
#else
        ring_free();
#endif
        A.size = 0;
    }
    D.audio = CD_PLAYING; D.drive = GD_PLAY;
    audio_start(D.start);
}
static void audio_pause(void)
{
    if (D.audio == CD_PLAYING) { D.cur = position(); audio_off(); D.audio = CD_PAUSED; }
    D.drive = GD_PAUSE;
}
static void audio_resume(void) { if (D.audio == CD_PAUSED) { D.audio = CD_PLAYING; D.drive = GD_PLAY; audio_start(D.cur); } }
static void audio_seek(u32 fad)
{
    audio_off();
    D.cur = D.start = fad ? fad : 150;
    D.audio = fad ? CD_PAUSED : CD_ENDED;
    D.drive = fad ? GD_PAUSE : GD_STANDBY;
    D.last = D.cur;
}

static void audio_service(void)
{
    if (D.audio != CD_PLAYING || (D.run == RUN_WAIT && !D.cmdleft)) return;     // not before the interrupt of answer() was seen
    if (A.size && !A.on) { audio_begin(); return; }
    u32 before = A.played;
    tick();
    u32 s = A.played >> 7;
    if (A.next && s >= A.next) {                        // a repetition begins
        A.base = A.next << 7;
        A.from = D.start;
        A.next = 0;
        if (D.repeat != 15) D.repeat--;
    }
    if (A.size ? A.stop && s >= A.stop : position() >= D.end) {
        audio_off();
        D.audio = CD_ENDED;
        D.drive = GD_PAUSE;
        D.last = D.end;
        return;
    }
    if (!A.size) return;
    // late, or something else uses the channels or the memory: start again from here
    if (s >= A.wr || !ours() || !ring_ok(ring_index(s + 1 < A.wr ? s + 1 : s)) || (A.wr >= A.size && !ring_ok(ring_index(A.wr)))) {
        u32 p = position();
#ifndef VGD_CD
        if (p >= D.end && D.repeat) {                   // late at the end of a repetition
            p = D.start;
            if (D.repeat != 15) D.repeat--;
        }
#endif
        audio_start(p);
        return;
    }
    volume();
    // not up to the last sector: the position is an estimate, the sound chip may still play what is behind it
    fill(s + A.size - 1 - (A.size >> 4), ((A.played - before) >> 7) + 16, cfg.flags & VGD_WINCE ? 5000 : 10);
}
