// The .chd version of the driver (VGD_CHD), for the ports of Atomiswave games: included by drv.c in place of the reading of raw
// sectors and of the music (these games never play any). The blocks of 8 sectors are decompressed in memory that these games
// never use (see boot.c), a part of them at each call of the driver: the game polls it until the end of its request
#include "chdlz.h"

#define INFO        CHD_INFO(&cfg)
#define W           ((chd_work_t *) INFO->work)
#define CACHE       CHD_CACHE(INFO)
#define NONE        0xffffffffu
#define PMCR2       0xff000088          // performance counter 2: elapsed cycles
#define PMCTR2L     0xff100010
#define MS          200000u             // cpu cycles

static void finish(u32 err, u32 err2);
static void answer(u32 n);

static u32 clock(void)
{
    if ((R16(PMCR2) & 0xc03f) != 0xc023) {
        R16(PMCR2) = 0x2000;
        R16(PMCR2) = 0xc023;
    }
    return R32(PMCTR2L);
}

// no music, but the commands exist
static u32 position(void) { return D.last; }
static void audio_service(void) { }
static void audio_stop(void) { D.audio = CD_NONE; }
static void audio_play(void) { D.audio = CD_ENDED; D.drive = GD_PAUSE; }
static void audio_pause(void) { D.drive = GD_PAUSE; }
static void audio_resume(void) { }
static void audio_seek(u32 fad) { D.last = fad ? fad : 150; D.audio = CD_ENDED; D.drive = fad ? GD_PAUSE : GD_STANDBY; }

static void invalidate(const void *p, u32 n)
{
    for (u32 a = (u32) p & ~31, e = (u32) p + n; a < e; a += 32) __asm__ volatile("ocbi @%0" :: "r"(a) : "memory");
}

static u32 lost(void) { return W->mark1 != CHD_MARK || W->mark2 != CHD_MARK; }

// nothing is in memory
static void forget(void)
{
    const chd_copy_t *c = (const chd_copy_t *) CHD_COPY;
    if (lost()) {
        copy(&W->index, &c->index, sizeof(c->index));
        if (c->mark != CHD_MARK) INFO->blocks = 0;              // errors, and not wrong data
    }
    for (u32 *p = &D.group; p < D.sector + CHD_SECTORS;) *p++ = NONE;
    invalidate(W->in, CHD_IN);      // zeros of the game, which would be written after the transfer
    W->mark1 = W->mark2 = CACHE->mark = CHD_MARK;
}

// waits for the transfer in progress
static s32 fly_end(void)
{
    s32 r = 1;
    if (D.fly) {
        while (!(r = dma_end()));
        D.fly = 0;
    }
    return r;
}

// starts to read bytes of the file in the input buffer, returns their address (0: error)
static const u8 *load(u32 pos, u32 n)
{
    u32 s = pos >> 9, k = ((pos + n + 511) >> 9) - s, dst = (u32) W->in & 0x1fffffff, run;
    if (k > CHD_IN >> 9 || fly_end() < 0) return 0;
    D.inid = NONE;
    for (;;) {
        u32 lba = map(0, s, &run);
        if (run > k) run = k;
        hide();
        dma_start(dst, lba, run << 9);
        D.fly = 1;
        s += run;
        dst += run << 9;
        if (!(k -= run)) return W->in + (pos & 511);
        if (fly_end() < 0) return 0;
    }
}

// the bits of the map from this one
static u32 load_bits(bits_t *b, u32 at, u32 n)
{
    b->in = load(INFO->map + (at >> 3), n);
    if (!b->in || fly_end() < 0) return 0;
    invalidate(W->in, CHD_IN);
    b->end = b->in + n;
    b->n = 0;
    high_bits(b, at & 7);
    return 1;
}

static u32 map_type(bits_t *b)
{
    u32 c = 1, v;
    do c = c << 1 | high_bits(b, 1); while (!(v = W->index.code[c]) && c < 256);
    return v & 15;
}

// The map of the file is compressed, and too big for the memory: only one group of blocks is kept. The launcher made the
// index, with the state of the map at the beginning of each group
static u32 group_load(u32 g)
{
    const chd_group_t *q = &W->index.g[g];
    u32 i, n, last = q->types >> 19 & 15, rep = q->types >> 23, same = q->same, *b = W->block;
    bits_t r;
    D.group = NONE;
    if (!load_bits(&r, q->types & 0x7ffff, CHD_GROUP + 8)) return 0;
    for (i = 0; i < CHD_GROUP; i++) {
        if (rep) rep--;
        else {
            n = map_type(&r);
            if (n == 7) rep = 2 + map_type(&r);
            else if (n == 8) { rep = 18 + (map_type(&r) << 4); rep += map_type(&r); }
            else last = n;
        }
        b[i] = last;
    }
    if (!load_bits(&r, q->data, CHD_GROUP * 5 + 8)) return 0;
    for (i = 0; i < CHD_GROUP; i++) {
        u32 t = b[i];
        n = 0;
        if (t < 4) { n = high_bits(&r, INFO->lenbits); high_bits(&r, 16); }
        else if (t == 4) { n = CHD_BLOCK; high_bits(&r, 16); }
        else if (t == 5) n = same = high_bits(&r, INFO->selfbits);
        else if (t == 9 || t == 10) { n = same += t - 9; t = 5; }
        b[i] = t << 28 | n;
    }
    D.group = g;
    return 1;
}

// finds a block: its type and its size, its position in the file, and its number if it is the same as a previous one
static u32 block(u32 h, u32 *pos, u32 *id)
{
    for (u32 k = 0; k < 4; k++) {
        const u32 g = h >> 8;
        if (h >= INFO->blocks || (D.group != g && !group_load(g))) break;
        const u32 *const b = W->block, e = b[h & 255];
        if (e >> 28 == 5) { h = e & 0xfffffff; continue; }
        u32 p = W->index.g[g].pos;
        for (u32 i = 0; i < (h & 255); i++) if (b[i] >> 28 < 5) p += b[i] & 0xfffffff;
        *pos = p;
        *id = h;
        return e;
    }
    return NONE;
}

// next bytes wanted by the game. dma: it doesn't expect them in the cache
static void want(u32 dst, u32 n, u32 dma)
{
    D.dst = dst;
    D.req = n;
    D.part = 0;
    D.via = dma;
    R32(G1_EN) = 1;                 // see step
    __asm__ volatile("" ::: "memory");
    D.want = n;
}

static s32 work(void)           // 1: everything is there, 0: not yet, -1: error
{
    const u32 t = clock();
    u32 sr, e, pos, id;
    // some games only call the driver from the interrupt of each picture: lets the rest of the game run
    __asm__ volatile("stc sr, %0" : "=r"(sr));
    if (sr & 0x100000f0) {
        if (t - D.clk < 14 * MS) return 0;
        D.clk = t;
    }
    if (lost() || CACHE->mark != CHD_MARK) forget();            // cleared by the game
    while (D.want) {
        const u32 h = D.pos >> 14, n = D.pos >> 11;
        const u8 *s = 0;
        // some games read again and again the same sectors, in all the directions (Maximum Speed): the last ones are kept
        for (u32 i = 0; i < CHD_SECTORS; i++) if (D.sector[i] == n) s = CACHE->sector[i];
        if (!s) {
            const u8 *q = W->out + (n & 7) * 2352;
            if (D.have == h || (D.busy == h && D.stop >= q + 2352)) {
                s = q;
                if (D.req <= 4096) {
                    if (++D.next >= CHD_SECTORS) D.next = 0;
                    D.sector[D.next] = n;
                    copy(CACHE->sector[D.next], s, 2048);
                }
            }
        }
        if (s) {
            // copies data of one sector
            const u32 o = D.pos & 2047;
            u32 k = 2048 - o;
            s += o;
            if (k > D.want) k = D.want;
            if (D.via && !((D.dst | o | k) & 3)) {
                u32 *d = (u32 *) (D.dst | 0xa0000000);
                for (u32 i = 0; i < k >> 2; i++) d[i] = ((const u32 *) s)[i];
            } else copy((void *) (D.via ? D.dst | 0xa0000000 : D.dst), s, k);
            D.pos += k;
            D.dst += k;
            D.want -= k;
            continue;
        }
        if (D.busy != h) {
            D.busy = NONE;
            e = block(h, &pos, &id);
            if (e == NONE) return -1;
            if (id == D.outid) { D.have = h; continue; }
            if (D.inid != id && !(D.input = load(pos, e & 0xfffffff))) return -1;
            if (fly_end() < 0) return -1;
            invalidate(W->in, CHD_IN);
            D.inid = D.have = D.outid = NONE;      
            D.kind = e;
            D.newid = id;
            D.stop = W->out;
            // lzma and deflate: 3 bytes before the data, for the error correction codes
            if (!(e >> 28)) lz_begin((lz_t *) W->work, D.input + 3, W->out);
            D.busy = h;
        }
        e = D.kind & 0xfffffff;
        u32 ok = 0;
        u8 *stop = W->out + CHD_OUT;
        switch (D.kind >> 28) {
        case 0: stop = D.stop + 2352; ok = lz_decode((lz_t *) W->work, W->out, stop); break;
        case 1: ok = inflate(W->work, D.input + 3, e - 3, W->out); break;
        case 2: ok = flac(W->work, D.input, e, W->out); break;
        }
        if (!ok) { D.busy = NONE; return -1; }
        D.stop = stop;
        if (stop == W->out + CHD_OUT) {
            D.busy = NONE;
            D.have = h;
            D.outid = D.newid;
            // the drive reads the next one in the meantime
            if (D.want > 16384 - (D.pos & 16383) && (e = block(h + 1, &pos, &id)) != NONE && id != D.outid
                && (D.input = load(pos, e & 0xfffffff))) D.inid = id;
        }
        if (clock() - t > 12 * MS) return 0;
    }
    return 1;
}

// the interrupt of the end of the request: a transfer that the game doesn't see
static void last_dma(void)
{
    u32 run, lba = map(0, 0, &run);
    fly_end();
    unhide();
    R8(ATA_CTL) = 0;
    D.part = 1;
    dma_start((u32) (W->work + CHD_WORK - 512) & 0x1fffffff, lba, 512);     // not used by lzma, the only one which may not be finished
}

static void read_start(u32 c)
{
    const u32 fad = D.p[0], n = D.p[1] << 11;
    const vgd_track_t *t = track_at(fad);
    fly_end();
    if (D.size != 2048 || (c & ~2) == 37 || !(t->fad >> 24 & TRK_DATA)) { finish(5, 0); return; }
    D.pos = (t->lba + fad - fad_of(t)) << 11;
    D.last = fad + D.p[1] - 1;
    D.left = D.want = D.part = 0;
    D.cbdue = 1;
    if (c < 28) {
        D.wait = 1;
        D.run = c == 17 ? RUN_DMA : RUN_PIO;
        want(D.p[2], n, c == 17);
    } else {
        D.left = n;
        D.req = 0;
        D.run = RUN_DSTREAM;
        D.status = ST_STREAM;
    }
}

static void failed(void) { D.want = 0; D.busy = D.have = D.outid = NONE; fly_end(); finish(3, 0); }

static void start(void);

static void step(void)
{
    s32 r;
    switch (D.run) {
    case RUN_WAIT:
        (void) R8(ATA_CMD);
        R8(ATA_CTL) = 2;
        D.wait = D.cmd == 24 ? DISC_TYPE : 0;
        finish(0, 0);
        break;
    case RUN_NONE:
        if (D.status == ST_REQ) start();
        break;
    case RUN_DSTREAM:
        // Some games stop a transfer with the register of the hardware, and never ask for its end (Neo Geo Battle Coliseum): the
        // request must disappear, at the latest when they make the next one (see req_cmd)
        if ((D.want || D.part) && !(R32(G1_EN) & 1)) {
            D.abort = 2;
            D.fly |= D.part;
            D.want = D.part = 0;
        }
        // fall through
    case RUN_DMA:
        if (D.want && !D.abort) {
            if ((r = work()) < 0) failed();
            else if (r) last_dma();
            break;
        }
        {
            u32 sr = irq_off(), end;                // an interrupt of the game may request the next part, also the last one
            r = 1;
            if (D.part && (r = dma_end())) { D.done = D.req; D.part = 0; }
            end = D.abort || !(D.left | D.want);
            irq_on(sr);                             // the game must see the interrupt of the last part before the end
            if (r < 0) failed();
            else if (r && end) { D.want = D.wait = 0; fly_end(); finish(0, 0); }
        }
        break;
    case RUN_PIO:
        if (!D.abort) {
            if ((r = work()) < 0) { failed(); break; }
            D.done = D.req - D.want;
            if (!r) break;
        }
        D.want = D.wait = 0;
        fly_end();
        finish(0, 0);
        break;
    }
}
