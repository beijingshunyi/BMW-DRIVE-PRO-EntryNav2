/* dp_png.c — Minimal, zero-header-dependency zlib RGB PNG encoder for ARMv7 + x86_64. */
#include "dp_png.h"
#include <stdlib.h>
#include <string.h>

/* Standard zlib 1.2.x ABI (present in target /lib/libz.so.1.2.8 and host libz) */
extern int compress2(unsigned char *dest, unsigned long *destLen,
                     const unsigned char *source, unsigned long sourceLen, int level);
extern unsigned long compressBound(unsigned long sourceLen);
extern unsigned long crc32(unsigned long crc, const unsigned char *buf, unsigned int len);

void dp_png_init(dp_png_buf_t *b)
{
    if (!b) return;
    memset(b, 0, sizeof(*b));
}

void dp_png_free(dp_png_buf_t *b)
{
    if (!b) return;
    free(b->raw); b->raw = NULL; b->raw_cap = 0;
    free(b->png); b->png = NULL; b->png_cap = 0;
}

static void wr_be32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)((v >> 24) & 0xFFu);
    p[1] = (unsigned char)((v >> 16) & 0xFFu);
    p[2] = (unsigned char)((v >> 8)  & 0xFFu);
    p[3] = (unsigned char)(v & 0xFFu);
}

int dp_png_encode_rgb(dp_png_buf_t *b, const uint32_t *px, int w, int h,
                      const unsigned char **out_ptr, unsigned int *out_len)
{
    size_t row = 1u + (size_t)w * 3u;
    size_t raw_len = row * (size_t)h;
    unsigned long bound, dlen;
    unsigned char ihdr[13];
    size_t off, dpos;
    unsigned long c;
    int y, x;

    if (!b || !px || w <= 0 || h <= 0) return -1;

    if (b->raw_cap < raw_len) {
        unsigned char *nr = (unsigned char *)realloc(b->raw, raw_len);
        if (!nr) return -2;
        b->raw = nr;
        b->raw_cap = raw_len;
    }

    /* Filter type 1 (Sub) compresses dark solid/gradient automotive UIs ~2x smaller & faster */
    for (y = 0; y < h; ++y) {
        unsigned char *dst = b->raw + (size_t)y * row;
        const uint32_t *src = px + (size_t)y * (size_t)w;
        unsigned char pr = 0, pg = 0, pb = 0;
        dst[0] = 1; /* Sub filter */
        for (x = 0; x < w; ++x) {
            uint32_t p = src[x];
            unsigned char r = (unsigned char)((p >> 16) & 0xFFu);
            unsigned char g = (unsigned char)((p >> 8)  & 0xFFu);
            unsigned char bl = (unsigned char)(p & 0xFFu);
            dst[1 + x * 3 + 0] = (unsigned char)(r - pr);
            dst[1 + x * 3 + 1] = (unsigned char)(g - pg);
            dst[1 + x * 3 + 2] = (unsigned char)(bl - pb);
            pr = r; pg = g; pb = bl;
        }
    }

    bound = compressBound((unsigned long)raw_len);
    if (b->png_cap < (size_t)bound + 128u) {
        unsigned char *np = (unsigned char *)realloc(b->png, (size_t)bound + 128u);
        if (!np) return -3;
        b->png = np;
        b->png_cap = (size_t)bound + 128u;
    }

    memcpy(b->png, "\x89PNG\r\n\x1a\n", 8);
    off = 8;

    wr_be32(ihdr + 0, (uint32_t)w);
    wr_be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 2;  /* RGB */
    ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;

    wr_be32(b->png + off, 13u);
    memcpy(b->png + off + 4, "IHDR", 4);
    memcpy(b->png + off + 8, ihdr, 13);
    c = crc32(crc32(0UL, (const unsigned char *)"IHDR", 4), ihdr, 13);
    wr_be32(b->png + off + 21, (uint32_t)c);
    off += 25;

    dpos = off + 8;
    dlen = bound;
    if (compress2(b->png + dpos, &dlen, b->raw, (unsigned long)raw_len, 1) != 0) return -4;

    wr_be32(b->png + off, (uint32_t)dlen);
    memcpy(b->png + off + 4, "IDAT", 4);
    c = crc32(crc32(0UL, (const unsigned char *)"IDAT", 4), b->png + dpos, (unsigned int)dlen);
    off = dpos + (size_t)dlen;
    wr_be32(b->png + off, (uint32_t)c);
    off += 4;

    wr_be32(b->png + off, 0u);
    memcpy(b->png + off + 4, "IEND", 4);
    c = crc32(0UL, (const unsigned char *)"IEND", 4);
    wr_be32(b->png + off + 8, (uint32_t)c);
    off += 12;

    if (out_ptr) *out_ptr = b->png;
    if (out_len) *out_len = (unsigned int)off;
    return 0;
}
