/* dp_font.c — NDF2 bitmap font loader & anti-aliased alpha-blended UTF-8 renderer. */
#include "dp_font.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t cp;
    uint8_t  face;
    int16_t  bx, by;
    uint16_t w, h;
    uint32_t adv;
    uint32_t off;
} dp_glyph_t;

typedef struct {
    int px, ascent, descent, line_h;
    int g0, gn;
} dp_face_t;

static unsigned char *g_blob = NULL;
static dp_glyph_t    *g_glyphs = NULL;
static dp_face_t      g_faces[32];
static int            g_nface = 0;
static int            g_nglyph = 0;
static int            g_loaded = 0;

static inline unsigned div255(unsigned t) { return ((t + 128u) * 257u) >> 16; }

static uint32_t rd_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t next_utf8(const char **ps)
{
    const unsigned char *s = (const unsigned char *)*ps;
    uint32_t cp;
    if (!*s) return 0;
    if (*s < 0x80u) { cp = *s++; }
    else if ((*s & 0xE0u) == 0xC0u && s[1]) {
        cp = ((uint32_t)(s[0] & 0x1Fu) << 6) | (uint32_t)(s[1] & 0x3Fu);
        s += 2;
    } else if ((*s & 0xF0u) == 0xE0u && s[1] && s[2]) {
        cp = ((uint32_t)(s[0] & 0x0Fu) << 12) | ((uint32_t)(s[1] & 0x3Fu) << 6) | (uint32_t)(s[2] & 0x3Fu);
        s += 3;
    } else if ((*s & 0xF8u) == 0xF0u && s[1] && s[2] && s[3]) {
        cp = ((uint32_t)(s[0] & 0x07u) << 18) | ((uint32_t)(s[1] & 0x3Fu) << 12) |
             ((uint32_t)(s[2] & 0x3Fu) << 6) | (uint32_t)(s[3] & 0x3Fu);
        s += 4;
    } else {
        cp = '?';
        s++;
    }
    *ps = (const char *)s;
    return cp;
}

int dp_font_load(const char *path)
{
    FILE *f;
    unsigned char hdr[12];
    int i, acc = 0;
    long pos, sz;

    if (g_loaded) return 0;
    if (!path) return -1;
    f = fopen(path, "rb");
    if (!f) return -2;
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "NDF2", 4) != 0) {
        fclose(f);
        return -3;
    }
    g_nface  = (int)rd_le32(hdr + 4);
    g_nglyph = (int)rd_le32(hdr + 8);
    if (g_nface <= 0 || g_nface > 32 || g_nglyph <= 0) {
        fclose(f);
        return -4;
    }
    for (i = 0; i < g_nface; ++i) {
        unsigned char a[16];
        if (fread(a, 1, 16, f) != 16) { fclose(f); return -5; }
        g_faces[i].px      = (int)rd_le32(a + 0);
        g_faces[i].ascent  = (int)rd_le32(a + 4);
        g_faces[i].descent = (int)rd_le32(a + 8);
        g_faces[i].line_h  = (int)rd_le32(a + 12);
        g_faces[i].g0      = 0;
        g_faces[i].gn      = 0;
    }
    g_glyphs = (dp_glyph_t *)calloc((size_t)g_nglyph, sizeof(dp_glyph_t));
    if (!g_glyphs) { fclose(f); return -6; }
    for (i = 0; i < g_nglyph; ++i) {
        unsigned char r[21];
        if (fread(r, 1, 21, f) != 21) { free(g_glyphs); g_glyphs = NULL; fclose(f); return -7; }
        g_glyphs[i].cp   = rd_le32(r + 0);
        g_glyphs[i].face = r[4];
        g_glyphs[i].bx   = (int16_t)(r[5] | (r[6] << 8));
        g_glyphs[i].by   = (int16_t)(r[7] | (r[8] << 8));
        g_glyphs[i].w    = (uint16_t)(r[9] | (r[10] << 8));
        g_glyphs[i].h    = (uint16_t)(r[11] | (r[12] << 8));
        g_glyphs[i].adv  = rd_le32(r + 13);
        g_glyphs[i].off  = rd_le32(r + 17);
        if (g_glyphs[i].face < (uint8_t)g_nface) g_faces[g_glyphs[i].face].gn++;
    }
    for (i = 0; i < g_nface; ++i) {
        g_faces[i].g0 = acc;
        acc += g_faces[i].gn;
    }
    pos = ftell(f);
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, pos, SEEK_SET);
    if (pos < 0 || sz <= pos) { free(g_glyphs); g_glyphs = NULL; fclose(f); return -8; }
    g_blob = (unsigned char *)malloc((size_t)(sz - pos));
    if (!g_blob) { free(g_glyphs); g_glyphs = NULL; fclose(f); return -9; }
    if (fread(g_blob, 1, (size_t)(sz - pos), f) != (size_t)(sz - pos)) {
        free(g_blob); g_blob = NULL;
        free(g_glyphs); g_glyphs = NULL;
        fclose(f);
        return -10;
    }
    fclose(f);
    g_loaded = 1;
    return 0;
}

void dp_font_free(void)
{
    free(g_blob);   g_blob = NULL;
    free(g_glyphs); g_glyphs = NULL;
    g_nface = g_nglyph = g_loaded = 0;
}

int dp_font_is_loaded(void) { return g_loaded; }

static const dp_face_t *pick_face(int px)
{
    int i, best = 0, dmin = 1 << 20;
    if (!g_nface) return NULL;
    for (i = 0; i < g_nface; ++i) {
        int d = g_faces[i].px - px;
        if (d < 0) d = -d;
        if (d < dmin) { dmin = d; best = i; }
    }
    return &g_faces[best];
}

static const dp_glyph_t *find_glyph(const dp_face_t *fc, uint32_t cp)
{
    int lo = fc->g0, hi = fc->g0 + fc->gn - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        if (g_glyphs[mid].cp == cp) return &g_glyphs[mid];
        if (g_glyphs[mid].cp < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return NULL;
}

int dp_text_width(const char *utf8, int px_size, int bold)
{
    const dp_face_t *fc;
    const char *p = utf8;
    int w = 0;
    uint32_t cp;
    if (!utf8 || !*utf8) return 0;
    if (!g_loaded) return (int)strlen(utf8) * (px_size * 6 / 10);
    fc = pick_face(px_size);
    if (!fc) return 0;
    while ((cp = next_utf8(&p)) != 0) {
        const dp_glyph_t *g = find_glyph(fc, cp);
        if (!g && cp > 0x7Fu) g = find_glyph(fc, '?');
        if (g) w += (int)g->adv + (bold ? 1 : 0);
        else w += fc->px / 2;
    }
    return w;
}

static void blit_glyph(dp_canvas_t *cv, const dp_glyph_t *g, int gx, int gy,
                       uint32_t rgb, unsigned alpha)
{
    const unsigned char *src = g_blob + g->off;
    unsigned sr = (rgb >> 16) & 0xFFu;
    unsigned sg = (rgb >> 8) & 0xFFu;
    unsigned sb = rgb & 0xFFu;
    int j, i;

    for (j = 0; j < (int)g->h; ++j) {
        int dy = gy + j;
        if (dy < 0 || dy >= cv->h) continue;
        uint32_t *row = cv->px + (size_t)dy * (size_t)cv->w;
        const unsigned char *srow = src + (size_t)j * (size_t)g->w;
        for (i = 0; i < (int)g->w; ++i) {
            int dx = gx + i;
            unsigned cov, sa, ia, dst, r, gg, b;
            if (dx < 0 || dx >= cv->w) continue;
            cov = srow[i];
            if (!cov) continue;
            sa = (alpha >= 255u) ? cov : div255(cov * alpha);
            if (!sa) continue;
            if (sa >= 255u) {
                row[dx] = 0xFF000000u | (rgb & 0xFFFFFFu);
            } else {
                dst = row[dx];
                ia = 255u - sa;
                r  = div255(sr * sa + ((dst >> 16) & 0xFFu) * ia);
                gg = div255(sg * sa + ((dst >> 8)  & 0xFFu) * ia);
                b  = div255(sb * sa + (dst & 0xFFu) * ia);
                row[dx] = 0xFF000000u | (r << 16) | (gg << 8) | b;
            }
        }
    }
}

void dp_text_draw(dp_canvas_t *cv, int x, int y, const char *utf8, int px_size,
                  uint32_t rgb, int alpha, int align, int bold)
{
    const dp_face_t *fc;
    const char *p = utf8;
    int tw, cx;
    uint32_t cp;

    if (!cv || !cv->px || !utf8 || !*utf8 || !g_loaded) return;
    if (alpha <= 0) return;
    if (alpha > 255) alpha = 255;

    fc = pick_face(px_size);
    if (!fc) return;

    tw = dp_text_width(utf8, px_size, bold);
    cx = (align == 1) ? (x - tw / 2) : ((align == 2) ? (x - tw) : x);

    while ((cp = next_utf8(&p)) != 0) {
        const dp_glyph_t *g = find_glyph(fc, cp);
        if (!g && cp > 0x7Fu) g = find_glyph(fc, '?');
        if (g) {
            /* NDF2 stores bx, by as top-down pixel offsets relative to (cx, y) */
            int gx = cx + g->bx;
            int gy = y + g->by;
            blit_glyph(cv, g, gx, gy, rgb, (unsigned)alpha);
            if (bold) {
                blit_glyph(cv, g, gx + 1, gy, rgb, (unsigned)(alpha * 200 / 255));
            }
            cx += (int)g->adv + (bold ? 1 : 0);
        } else {
            cx += fc->px / 2;
        }
    }
}
