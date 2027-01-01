// The three compressions of the blocks of a .chd of a disc, used by the driver (chd.h) and by the launcher (vgdload.c).
// A block contains 8 sectors of 2352 bytes, its sub channels are never read. The decoders only need the block itself, and
// CHD_WORK bytes of memory. They never write outside of the block, also if the data is damaged
#pragma once
#define CHD_OUT     (8 * 2352)
#define CHD_BLOCK   (8 * 2448)          // with the sub channels
#define CHD_WORK    (2 * 2352 * 4)      // work memory: lz_t, or the samples of flac

// ---------------------------------------------------------------------------------------------------- lzma

// lc 3, lp 0, pb 2, no end marker: the settings of chdman
#define LZ_PROBS    7990
enum {
    IsMatch = 0, IsRep = 192, IsRepG0 = 204, IsRepG1 = 216, IsRepG2 = 228, IsRep0Long = 240, PosSlot = 432, SpecPos = 688,
    Align = 802, LenCoder = 818, RepLenCoder = 1332, Literal = 1846
};

typedef struct {
    u16 probs[LZ_PROBS];
    const u8 *in;
    u8 *out;
    u32 range, code, state, rep[4];
} lz_t;

static void lz_begin(lz_t *z, const u8 *in, u8 *out)
{
    u32 i, code = 0;
    for (i = 0; i < LZ_PROBS; i++) z->probs[i] = 1024;
    for (i = 1; i < 5; i++) code = code << 8 | in[i];
    z->in = in + 5;
    z->out = out;
    z->range = 0xffffffff;
    z->code = code;
    z->state = 0;
    for (i = 0; i < 4; i++) z->rep[i] = 1;
}

#define NORM if (range < (1u << 24)) { range <<= 8; code = code << 8 | *in++; }
#define BIT0(p) (prob = *(p), bound = (range >> 11) * prob, code < bound)
#define UP0(p) range = bound; *(p) = prob + ((2048 - prob) >> 5); NORM
#define UP1(p) range -= bound; code -= bound; *(p) = prob - (prob >> 5); NORM
#define TREE(p, m) if (BIT0((p) + m)) { UP0((p) + m) m <<= 1; } else { UP1((p) + m) m = m << 1 | 1; }

// continues up to "stop" (or a bit more): 0 if the data is wrong
__attribute__((optimize("O2"))) static u32 lz_decode(lz_t *z, u8 *const start, u8 *const stop)
{
    u32 range = z->range, code = z->code, state = z->state, rep0 = z->rep[0], rep1 = z->rep[1], rep2 = z->rep[2], rep3 = z->rep[3];
    u32 bound, prob, i;
    u16 *const probs = z->probs;
    const u8 *in = z->in;
    u8 *out = z->out, *const end = start + CHD_OUT;

    while (out < stop) {
        const u32 pos = (out - start) & 3;
        u32 len, m;
        u16 *p = probs + IsMatch + (state << 4) + pos, *q;
        if (BIT0(p)) {
            UP0(p)
            p = probs + Literal + 0x300 * (out > start ? out[-1] >> 5 : 0);
            m = 1;
            if (state >= 7) {
                u32 match = out[-(s32) rep0], offs = 0x100;
                do {
                    match <<= 1;
                    const u32 b = match & offs;
                    q = p + offs + b + m;
                    if (BIT0(q)) { UP0(q) m <<= 1; offs &= ~b; } else { UP1(q) m = m << 1 | 1; offs &= b; }
                } while (m < 0x100 && offs);
            }
            while (m < 0x100) { TREE(p, m) }
            *out++ = m;
            state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
            continue;
        }
        UP1(p)
        p = probs + IsRep + state;
        if (BIT0(p)) {
            UP0(p)
            rep3 = rep2; rep2 = rep1; rep1 = rep0;
            state += 12;
            q = probs + LenCoder;
        } else {
            UP1(p)
            if (out == start) return 0;
            p = probs + IsRepG0 + state;
            if (BIT0(p)) {
                UP0(p)
                p = probs + IsRep0Long + (state << 4) + pos;
                if (BIT0(p)) {
                    UP0(p)
                    if (rep0 > (u32) (out - start)) return 0;
                    *out = out[-(s32) rep0];
                    out++;
                    state = state < 7 ? 9 : 11;
                    continue;
                }
                UP1(p)
            } else {
                u32 d;
                UP1(p)
                p = probs + IsRepG1 + state;
                if (BIT0(p)) { UP0(p) d = rep1; }
                else {
                    UP1(p)
                    p = probs + IsRepG2 + state;
                    if (BIT0(p)) { UP0(p) d = rep2; } else { UP1(p) d = rep3; rep3 = rep2; }
                    rep2 = rep1;
                }
                rep1 = rep0;
                rep0 = d;
            }
            state = state < 7 ? 8 : 11;
            q = probs + RepLenCoder;
        }
        // length
        {
            u32 limit, base;
            if (BIT0(q)) { UP0(q) p = q + 2 + (pos << 3); base = 0; limit = 8; }
            else {
                UP1(q)
                if (BIT0(q + 1)) { UP0(q + 1) p = q + 130 + (pos << 3); base = 8; limit = 8; }
                else { UP1(q + 1) p = q + 258; base = 16; limit = 256; }
            }
            m = 1;
            do { TREE(p, m) } while (m < limit);
            len = m - limit + base + 2;
        }
        // distance
        if (state >= 12) {
            u32 slot;
            p = probs + PosSlot + ((len - 2 < 3 ? len - 2 : 3) << 6);
            m = 1;
            do { TREE(p, m) } while (m < 64);
            slot = m - 64;
            state = state < 12 + 7 ? 7 : 10;
            if (slot >= 4) {
                u32 n = (slot >> 1) - 1;
                rep0 = 2 | (slot & 1);
                i = 1;
                m = 1;
                if (slot < 14) { rep0 <<= n; p = probs + SpecPos + rep0 - slot - 1; }
                else {
                    n -= 4;
                    do {
                        range >>= 1;
                        code -= range;
                        const u32 t = 0 - (code >> 31);
                        rep0 = (rep0 << 1) + t + 1;
                        code += range & t;
                        NORM
                    } while (--n);
                    p = probs + Align;
                    rep0 <<= 4;
                    n = 4;
                }
                do { if (BIT0(p + m)) { UP0(p + m) m <<= 1; } else { UP1(p + m) m = m << 1 | 1; rep0 |= i; } i <<= 1; } while (--n);
            } else rep0 = slot;
            rep0++;
        }
        if (!rep0 || rep0 > (u32) (out - start) || len > (u32) (end - out)) return 0;
        const u8 *s = out - rep0;
        do *out++ = *s++; while (--len);
    }
    z->range = range; z->code = code; z->state = state;
    z->rep[0] = rep0; z->rep[1] = rep1; z->rep[2] = rep2; z->rep[3] = rep3;
    z->in = in; z->out = out;
    return 1;
}

// ---------------------------------------------------------------------------------------------------- deflate

typedef struct { const u8 *in, *end; u32 v, n; } bits_t;

// next bits, deflate: the first one is the lowest
static u32 low_bits(bits_t *b, u32 n)
{
    while (b->n < n) { b->v |= (b->in < b->end ? *b->in : 0) << b->n; b->in++; b->n += 8; }
    u32 r = b->v & ((1u << n) - 1);
    b->v >>= n;
    b->n -= n;
    return r;
}

// a code: number of symbols of each length, and the symbols in order
typedef struct { u16 count[16], symbol[288]; } code_t;

static void code_make(code_t *c, const u8 *len, u32 n)
{
    u16 at[16];
    u32 i;
    for (i = 0; i < 16; i++) c->count[i] = 0;
    for (i = 0; i < n; i++) c->count[len[i]]++;
    c->count[0] = at[0] = at[1] = 0;
    for (i = 1; i < 15; i++) at[i + 1] = at[i] + c->count[i];
    for (i = 0; i < n; i++) if (len[i]) c->symbol[at[len[i]]++] = i;
}

static u32 code_read(bits_t *b, const code_t *c)
{
    s32 code = 0, first = 0, index = 0;
    for (u32 l = 1; l < 16; l++) {
        code |= low_bits(b, 1);
        s32 n = c->count[l];
        if (code - n < first) return c->symbol[index + code - first];
        index += n;
        first = (first + n) << 1;
        code <<= 1;
    }
    return 999;
}

static u32 inflate(void *work, const u8 *in, u32 size, u8 *const start)
{
    static const u8 order[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    struct { code_t a, b; u8 len[320]; } *w = work;
    bits_t b = { in, in + size, 0, 0 };
    u8 *out = start, *const end = start + CHD_OUT;
    u32 last, i, n, s, v;
    do {
        if (b.in > b.end) return 0;
        last = low_bits(&b, 1);
        n = low_bits(&b, 2);
        if (!n) {                                   // stored
            b.v = b.n = 0;
            n = low_bits(&b, 16);
            low_bits(&b, 16);
            if (n > (u32) (end - out)) return 0;
            while (n--) *out++ = low_bits(&b, 8);
            continue;
        }
        if (n == 3) return 0;
        if (n == 1) {
            for (i = 0; i < 320; i++) w->len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : i < 288 ? 8 : 5;
            code_make(&w->a, w->len, 288);
            code_make(&w->b, w->len + 288, 30);
        } else {
            const u32 nl = low_bits(&b, 5) + 257, nd = low_bits(&b, 5) + 1, nc = low_bits(&b, 4) + 4;
            if (nl > 286) return 0;
            for (i = 0; i < 19; i++) w->len[order[i]] = i < nc ? low_bits(&b, 3) : 0;
            code_make(&w->a, w->len, 19);
            for (i = 0; i < nl + nd;) {
                s = code_read(&b, &w->a);
                if (s < 16) { w->len[i++] = s; continue; }
                if (s > 18 || (s == 16 && !i)) return 0;
                v = s == 16 ? w->len[i - 1] : 0;
                n = s == 16 ? 3 + low_bits(&b, 2) : s == 17 ? 3 + low_bits(&b, 3) : 11 + low_bits(&b, 7);
                if (i + n > nl + nd) return 0;
                while (n--) w->len[i++] = v;
            }
            code_make(&w->a, w->len, nl);
            code_make(&w->b, w->len + nl, nd);
        }
        while ((s = code_read(&b, &w->a)) != 256) {
            if (s < 256) {
                if (out == end) return 0;
                *out++ = s;
                continue;
            }
            // length, then distance: the extra bits grow regularly
            s -= 257;
            if (s > 28) return 0;
            if (s < 8) n = 3 + s;
            else if (s == 28) n = 258;
            else { v = (s >> 2) - 1; n = 3 + ((4 + (s & 3)) << v) + low_bits(&b, v); }
            s = code_read(&b, &w->b);
            if (s > 29) return 0;
            if (s >= 4) { v = (s >> 1) - 1; s = ((2 + (s & 1)) << v) + low_bits(&b, v); }
            s++;
            if (s > (u32) (out - start) || n > (u32) (end - out)) return 0;
            for (; n; n--, out++) *out = out[-(s32) s];
        }
    } while (!last);
    return out == end;
}

// ---------------------------------------------------------------------------------------------------- flac

#define FLAC_MAX 2352                                   // samples of a frame: a block contains two of them

static u32 high_bits(bits_t *b, u32 n)                  // the first one is the highest
{
    u32 r = 0;
    for (; n; n--) {
        if (!b->n) { b->v = b->in < b->end ? *b->in : 0; b->in++; b->n = 8; }
        r = r << 1 | (b->v >> --b->n & 1);
    }
    return r;
}

static s32 signed_bits(bits_t *b, u32 n) { return n ? (s32) (high_bits(b, n) << (32 - n)) >> (32 - n) : 0; }

// two channels of 16 bits, big endian in the block
static u32 flac(void *work, const u8 *in, u32 size, u8 *const start)
{
    bits_t b = { in, in + size, 0, 0 };
    s32 *w = work;
    u8 *out = start, *const end = start + CHD_OUT;
    while (out < end) {
        u32 i, c, n, mode;
        if (high_bits(&b, 15) != 0x7ffc) return 0;
        high_bits(&b, 1);
        const u32 bs = high_bits(&b, 4), rate = high_bits(&b, 4);
        mode = high_bits(&b, 4);
        high_bits(&b, 4);
        for (i = high_bits(&b, 8); i >= 0xc0; i = i << 1 & 0xff) high_bits(&b, 8);      // number of the frame
        n = bs == 1 ? 192 : bs == 6 ? high_bits(&b, 8) + 1 : bs == 7 ? high_bits(&b, 16) + 1 : bs < 6 ? 576u << (bs - 2) : 256u << (bs - 8);
        if (rate >= 12) high_bits(&b, rate == 12 ? 8 : 16);
        high_bits(&b, 8);
        if (!bs || n > FLAC_MAX || (mode != 1 && (mode < 8 || mode > 10))) return 0;
        for (c = 0; c < 2; c++) {
            s32 *s = w + c * FLAC_MAX, coef[32];
            u32 type = high_bits(&b, 8), waste = 0, bps = 16 + (mode > 1 && c == (mode != 9)), order = 0;   // the difference has 17
            if (type & 1) { do waste++; while (!high_bits(&b, 1) && waste < 16); bps -= waste; }
            s32 shift = 0;
            if (type & 0x80) return 0;
            type >>= 1;
            if (type == 0) { s32 v = signed_bits(&b, bps); for (i = 0; i < n; i++) s[i] = v; }
            else if (type == 1) for (i = 0; i < n; i++) s[i] = signed_bits(&b, bps);
            else {
                if (type >= 32) order = type - 31;
                else if (type >= 8 && type <= 12) order = type - 8;
                else return 0;
                if (order > n) return 0;
                for (i = 0; i < order; i++) s[i] = signed_bits(&b, bps);
                if (type >= 32) {
                    const u32 bits = high_bits(&b, 4) + 1;
                    shift = signed_bits(&b, 5);
                    if (shift < 0) return 0;
                    for (i = 0; i < order; i++) coef[i] = signed_bits(&b, bits);
                } else {
                    // 1; 2 -1; 3 -3 1; 4 -6 4 -1
                    static const signed char fixed[] = { 1, 2, -1, 3, -3, 1, 4, -6, 4, -1 };
                    for (i = 0; i < order; i++) coef[i] = fixed[(order * (order - 1) >> 1) + i];
                }
                // residual
                const u32 wide = high_bits(&b, 2) ? 5 : 4, po = high_bits(&b, 4);
                i = order;
                for (u32 part = 1; part <= 1u << po; part++) {
                    const u32 stop = (n >> po) * part;
                    u32 k = high_bits(&b, wide), raw = k == (1u << wide) - 1;
                    if (raw) k = high_bits(&b, 5);
                    for (; i < stop; i++) {
                        s32 r;
                        if (raw) r = signed_bits(&b, k);
                        else {
                            u32 q = 0;
                            while (!high_bits(&b, 1)) { q++; if (b.in > b.end + 4) return 0; }
                            q = q << k | high_bits(&b, k);
                            r = (s32) (q >> 1) ^ -(s32) (q & 1);
                        }
                        long long sum = 0;
                        for (u32 j = 0; j < order; j++) sum += (long long) coef[j] * s[i - 1 - j];
                        s[i] = r + (s32) (shift ? (u32) sum >> shift | (u32) (sum >> 32) << (32 - shift) : (u32) sum);
                    }
                }
                if (i != n) return 0;
            }
            if (waste) for (i = 0; i < n; i++) s[i] <<= waste;
        }
        b.n = 0;
        high_bits(&b, 16);
        for (i = 0; i < n && out < end; i++) {
            s32 l = w[i], r = w[FLAC_MAX + i];
            if (mode == 8) r = l - r;                   // left, side
            else if (mode == 9) l += r;                 // side, right
            else if (mode == 10) { const s32 m = l << 1 | (r & 1), d = r; l = (m + d) >> 1; r = (m - d) >> 1; }
            *out++ = l >> 8; *out++ = l;
            *out++ = r >> 8; *out++ = r;
        }
    }
    return 1;
}
