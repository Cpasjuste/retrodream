/*
 * Dreamroq by Mike Melanson
 * Audio support by Josh Pearson
 * 
 * This is the main playback engine.
 */

#include <string.h>
#include "roqlib.h"

/* 32-bit access to rgb565 pixels pairs */
typedef unsigned int __attribute__((may_alias)) pixel2;

/* yuv > rgb tables, integers only: the sh4 is slow with doubles */
#define CLAMP_OFFSET 288
static short y_table[256];
static short v_to_r[256];
static short u_to_b[256];
static int v_to_g[256];
static int u_to_g[256];
static unsigned char clamp_table[CLAMP_OFFSET + 256 + 288];
static int tables_ready = 0;

static int floor_int(double v) {
    int i = (int) v;
    return i > v ? i - 1 : i;
}

static void init_tables(void) {
    int i;

    for (i = 0; i < 256; i++) {
        y_table[i] = (short) ((i - 16) * 1.164);
        v_to_r[i] = (short) floor_int(1.596 * (i - 128));
        u_to_b[i] = (short) floor_int(2.018 * (i - 128));
        /* 16.16 fixed point */
        v_to_g[i] = floor_int(-0.813 * (i - 128) * 65536 + 0.5);
        u_to_g[i] = floor_int(-0.391 * (i - 128) * 65536 + 0.5);
    }
    for (i = 0; i < (int) sizeof(clamp_table); i++) {
        int v = i - CLAMP_OFFSET;
        clamp_table[i] = (unsigned char) (v < 0 ? 0 : v > 255 ? 255 : v);
    }
    tables_ready = 1;
}

int roq_unpack_quad_codebook_rgb565(const unsigned char *buf, int size,
                                    int arg, roq_state *state) {
    int count2x2;
    int count4x4;
    int i, j;
    int alpha = state->alpha ? 1 : 0;

    if (!tables_ready)
        init_tables();

    count2x2 = (arg >> 8) & 0xFF;
    count4x4 = arg & 0xFF;

    if (!count2x2)
        count2x2 = ROQ_CODEBOOK_SIZE;
    /* 0x00 means 256 4x4 vectors iff there is enough space in the chunk
     * after accounting for the 2x2 vectors */
    if (!count4x4 && count2x2 * (alpha ? 10 : 6) < size)
        count4x4 = ROQ_CODEBOOK_SIZE;

    /* size sanity check, taking alpha into account */
    if (count2x2 * (alpha ? 10 : 6) + count4x4 * 4 != size)
        return ROQ_STOPPED;

    /* unpack the 2x2 vectors */
    for (i = 0; i < count2x2; i++) {
        const unsigned char *y = buf;
        unsigned short *out = state->cb2x2_rgb565[i];
        const unsigned char *clamp_r, *clamp_g, *clamp_b;
        int u, v;

        buf += alpha ? 8 : 4;
        u = *buf++;
        v = *buf++;
        clamp_r = clamp_table + CLAMP_OFFSET + v_to_r[v];
        clamp_g = clamp_table + CLAMP_OFFSET + ((v_to_g[v] + u_to_g[u]) >> 16);
        clamp_b = clamp_table + CLAMP_OFFSET + u_to_b[u];

        for (j = 0; j < 4; j++) {
            int yp = y_table[*y];
            y += 1 + alpha;
            out[j] = (unsigned short) (((clamp_r[yp] >> 3) << 11) |
                                       ((clamp_g[yp] >> 2) << 5) |
                                       (clamp_b[yp] >> 3));
        }
    }

    /* unpack the 4x4 vectors */
    for (i = 0; i < count4x4; i++) {
        pixel2 *out = (pixel2 *) state->cb4x4_rgb565[i];
        const pixel2 *v0 = (const pixel2 *) state->cb2x2_rgb565[buf[0]];
        const pixel2 *v1 = (const pixel2 *) state->cb2x2_rgb565[buf[1]];
        const pixel2 *v2 = (const pixel2 *) state->cb2x2_rgb565[buf[2]];
        const pixel2 *v3 = (const pixel2 *) state->cb2x2_rgb565[buf[3]];
        buf += 4;
        out[0] = v0[0];
        out[1] = v1[0];
        out[2] = v0[1];
        out[3] = v1[1];
        out[4] = v2[0];
        out[5] = v3[0];
        out[6] = v2[1];
        out[7] = v3[1];
    }

    return ROQ_PLAYING;
}

/* copy a block (width: 4 or 8 pixels) from the last frame. dst is always 32-bit aligned, src may not be:
 * the sh4 can't do unaligned reads, so pixels pairs are then rebuilt from two aligned reads */
static inline __attribute__((always_inline))
void copy_block(unsigned short *dst, const unsigned short *src, int stride, int size) {
    int x, y;

    if (!((size_t) src & 2)) {
        for (y = 0; y < size; y++) {
            for (x = 0; x < size / 2; x++)
                ((pixel2 *) dst)[x] = ((const pixel2 *) src)[x];
            dst += stride;
            src += stride;
        }
    } else {
        for (y = 0; y < size; y++) {
            const pixel2 *s = (const pixel2 *) (src - 1);
            unsigned int a = *s++;
            for (x = 0; x < size / 2; x++) {
                unsigned int b = *s++;
                ((pixel2 *) dst)[x] = (a >> 16) | (b << 16);
                a = b;
            }
            dst += stride;
            src += stride;
        }
    }
}

#define GET_MODE() \
    if (!mode_count) { \
        mode_set = buf[0] | (buf[1] << 8); \
        buf += 2; \
        mode_count = 16; \
    } \
    mode_count -= 2; \
    mode = (mode_set >> mode_count) & 0x03;

/* note: "buf" must be readable up to ROQ_READ_MARGIN bytes after "size" (corrupted files),
 * as the end of the buffer is only checked once per macroblock */
int roq_unpack_vq_rgb565(const unsigned char *buf, int size, unsigned int arg,
                         roq_state *state) {
    const unsigned char *end = buf + size;
    const int stride = state->stride;
    const int mx = 8 - (signed char) (arg >> 8);
    const int my = 8 - (signed char) arg;
    unsigned short *this_frame = (unsigned short *) state->frame[state->current_frame & 1];
    const unsigned short *last_frame = (unsigned short *) state->frame[(state->current_frame & 1) ^ 1];
    /* last valid motion compensation source, for 8x8 and 4x4 blocks */
    const unsigned int max8 = (state->height - 8) * stride + state->width - 8;
    const unsigned int max4 = (state->height - 4) * stride + state->width - 4;
    int mb_x, mb_y, block, subblock, i;
    int mode, mode_set = 0, mode_count = 0;

    /* the second frame (of each loop) needs to begin with the first frame's data */
    if (state->loop_frame == 1)
        memcpy(this_frame, last_frame, state->height * stride * sizeof(unsigned short));

    for (mb_y = 0; mb_y < state->mb_height; mb_y++) {
        for (mb_x = 0; mb_x < state->mb_width; mb_x++) {
            if (buf > end)
                return ROQ_STOPPED;

            for (block = 0; block < 4; block++) {
                int offset = (mb_y * 16 + (block >> 1) * 8) * stride + mb_x * 16 + (block & 1) * 8;
                unsigned short *dst = this_frame + offset;

                /* each 8x8 block gets a mode */
                GET_MODE();
                if (mode == 1) { /* FCC: motion compensation */
                    int data = *buf++;
                    unsigned int src = offset + (my - (data & 0xF)) * stride + mx - (data >> 4);
                    if (src <= max8)
                        copy_block(dst, last_frame + src, stride, 8);
                } else if (mode == 2) { /* SLD: upsample 4x4 vector */
                    const unsigned short *vector = state->cb4x4_rgb565[*buf++];
                    for (i = 0; i < 4; i++) {
                        pixel2 *row0 = (pixel2 *) dst;
                        pixel2 *row1 = (pixel2 *) (dst + stride);
                        unsigned int p;
                        p = vector[0];
                        row0[0] = row1[0] = p | (p << 16);
                        p = vector[1];
                        row0[1] = row1[1] = p | (p << 16);
                        p = vector[2];
                        row0[2] = row1[2] = p | (p << 16);
                        p = vector[3];
                        row0[3] = row1[3] = p | (p << 16);
                        vector += 4;
                        dst += stride * 2;
                    }
                } else if (mode == 3) { /* CCC: subdivide into 4 subblocks */
                    for (subblock = 0; subblock < 4; subblock++) {
                        int sub_offset = offset + (subblock >> 1) * 4 * stride + (subblock & 1) * 4;
                        dst = this_frame + sub_offset;

                        GET_MODE();
                        if (mode == 1) { /* FCC: motion compensation */
                            int data = *buf++;
                            unsigned int src = sub_offset + (my - (data & 0xF)) * stride + mx - (data >> 4);
                            if (src <= max4)
                                copy_block(dst, last_frame + src, stride, 4);
                        } else if (mode == 2) { /* SLD: use 4x4 vector from codebook */
                            const pixel2 *vector = (const pixel2 *) state->cb4x4_rgb565[*buf++];
                            for (i = 0; i < 4; i++) {
                                ((pixel2 *) dst)[0] = *vector++;
                                ((pixel2 *) dst)[1] = *vector++;
                                dst += stride;
                            }
                        } else if (mode == 3) { /* CCC: 4 vectors from the 2x2 codebook */
                            for (i = 0; i < 2; i++) {
                                const pixel2 *v0 = (const pixel2 *) state->cb2x2_rgb565[*buf++];
                                const pixel2 *v1 = (const pixel2 *) state->cb2x2_rgb565[*buf++];
                                ((pixel2 *) dst)[0] = v0[0];
                                ((pixel2 *) dst)[1] = v1[0];
                                dst += stride;
                                ((pixel2 *) dst)[0] = v0[1];
                                ((pixel2 *) dst)[1] = v1[1];
                                dst += stride;
                            }
                        }
                    }
                }
                /* mode 0, MOT: skip */
            }
        }
    }

    /* sanity check to see if the stream was fully consumed */
    return buf > end || buf < end - 2 ? ROQ_STOPPED : ROQ_PLAYING;
}
