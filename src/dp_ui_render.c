/* dp_ui_render.c — BMW DRIVE PRO V1.0 Playable M-Tech Carbon 1200x450 renderer.
 * Zero dial-text overflow, Drag/Performance timer, Interactive X1 F49 lighting/body/GPS,
 * Warm-up guard, G-force comet trail, Shift-light flash, 4 M themes & Auto Night Amber. */
#include "dp_ui_render.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---- Brand Palette ------------------------------------------------------ */
#define M_LIGHT_BLUE  0x00A8FFu
#define M_DEEP_BLUE   0x1C56C4u
#define M_CRIMSON     0xE8173Au
#define COL_BG_TOP    0x070A10u
#define COL_BG_BOT    0x030508u
#define COL_CARD_TOP  0x101622u
#define COL_CARD_BOT  0x090D15u
#define COL_BORDER    0x222D3Fu
#define COL_WHITE     0xF4F7FCu
#define COL_SILVER    0xA2B1C8u
#define COL_MUTED     0x5E6F88u
#define COL_TRACK_BG  0x1A2230u
#define COL_GREEN     0x1CE38Cu
#define COL_AMBER     0xFF9F1Cu
#define COL_BMW_AMBER 0xFF7B1Au

typedef struct {
    uint32_t primary;
    uint32_t secondary;
    uint32_t hot;
    uint32_t glow;
    uint32_t border_hi;
    uint32_t card_tint;
    int      is_night_amber;
} dp_palette_t;

static dp_palette_t get_palette(dp_ui_theme_t t)
{
    dp_palette_t p;
    switch (t) {
    case DP_THEME_M_CRIMSON:
        p.primary   = 0xFF2D48u;
        p.secondary = 0xFF8C24u;
        p.hot       = 0xFF1744u;
        p.glow      = 0xE8173Au;
        p.border_hi = 0x4E202Eu;
        p.card_tint = 0x160E14u;
        p.is_night_amber = 0;
        break;
    case DP_THEME_ALPINA:
        p.primary   = 0x18E0A0u;
        p.secondary = 0x1C7CE0u;
        p.hot       = 0xFF3355u;
        p.glow      = 0x12B886u;
        p.border_hi = 0x1D4842u;
        p.card_tint = 0x0C1618u;
        p.is_night_amber = 0;
        break;
    case DP_THEME_BMW_AMBER:
        p.primary   = 0xFF821Eu;
        p.secondary = 0xD94C14u;
        p.hot       = 0xFF2B2Bu;
        p.glow      = 0xE06010u;
        p.border_hi = 0x4E3018u;
        p.card_tint = 0x16100Au;
        p.is_night_amber = 1;
        break;
    case DP_THEME_M_CYBER:
    default:
        p.primary   = M_LIGHT_BLUE;
        p.secondary = M_CRIMSON;
        p.hot       = 0xFF2342u;
        p.glow      = 0x0080EEu;
        p.border_hi = 0x264468u;
        p.card_tint = 0x101622u;
        p.is_night_amber = 0;
        break;
    }
    return p;
}

const char *dp_ui_theme_name_cn(dp_ui_theme_t theme)
{
    switch (theme) {
    case DP_THEME_M_CRIMSON: return "CSL 烈焰红";
    case DP_THEME_ALPINA:    return "Alpina 翡翠绿";
    case DP_THEME_BMW_AMBER: return "经典琥珀橙";
    case DP_THEME_M_CYBER:
    default:                 return "M 冰蓝竞速";
    }
}

dp_ui_theme_t dp_ui_effective_theme(dp_ui_theme_t user_theme, const dp_telemetry_t *tel)
{
    if (tel && tel->auto_night_amber && tel->headlights_on && !tel->demo_mode) {
        return DP_THEME_BMW_AMBER;
    }
    return user_theme;
}

/* ---- Car Hero Asset Loader ---------------------------------------------- */

int dp_car_load(dp_car_img_t *img, const char *path)
{
    FILE *f;
    uint32_t hdr[2];
    size_t sz;
    if (!img || !path) {
        return -1;
    }
    memset(img, 0, sizeof(*img));
    f = fopen(path, "rb");
    if (!f) {
        return -1;
    }
    if (fread(hdr, sizeof(uint32_t), 2, f) != 2 ||
        hdr[0] < 32 || hdr[0] > 1200 || hdr[1] < 32 || hdr[1] > 450) {
        fclose(f);
        return -2;
    }
    sz = (size_t)hdr[0] * (size_t)hdr[1] * 4u;
    img->rgba = (unsigned char *)malloc(sz);
    if (!img->rgba) {
        fclose(f);
        return -3;
    }
    if (fread(img->rgba, 1, sz, f) != sz) {
        free(img->rgba);
        img->rgba = NULL;
        fclose(f);
        return -4;
    }
    fclose(f);
    img->w = (int)hdr[0];
    img->h = (int)hdr[1];
    return 0;
}

void dp_car_free(dp_car_img_t *img)
{
    if (!img) {
        return;
    }
    free(img->rgba);
    img->rgba = NULL;
    img->w = 0;
    img->h = 0;
}

/* ---- Fast Anti-Aliased Vector & Gradient Primitives --------------------- */

static inline uint32_t lerp_rgb(uint32_t c0, uint32_t c1, double t)
{
    int r0, g0, b0, r1, g1, b1;
    if (t <= 0.0) return c0;
    if (t >= 1.0) return c1;
    r0 = (int)((c0 >> 16) & 0xFFu); g0 = (int)((c0 >> 8) & 0xFFu); b0 = (int)(c0 & 0xFFu);
    r1 = (int)((c1 >> 16) & 0xFFu); g1 = (int)((c1 >> 8) & 0xFFu); b1 = (int)(c1 & 0xFFu);
    return ((uint32_t)(r0 + (int)((r1 - r0) * t)) << 16) |
           ((uint32_t)(g0 + (int)((g1 - g0) * t)) << 8)  |
           ((uint32_t)(b0 + (int)((b1 - b0) * t)));
}

static inline void blend_px(dp_canvas_t *cv, int x, int y, uint32_t rgb, unsigned int a)
{
    uint32_t *dst, bg;
    unsigned int inv, r, g, b;
    if (a == 0u || (unsigned)x >= (unsigned)cv->w || (unsigned)y >= (unsigned)cv->h) {
        return;
    }
    dst = &cv->px[y * cv->w + x];
    if (a >= 255u) {
        *dst = rgb;
        return;
    }
    bg = *dst;
    inv = 255u - a;
    r = ((((rgb >> 16) & 0xFFu) * a) + (((bg >> 16) & 0xFFu) * inv)) / 255u;
    g = ((((rgb >>  8) & 0xFFu) * a) + (((bg >>  8) & 0xFFu) * inv)) / 255u;
    b = (((rgb & 0xFFu) * a) + ((bg & 0xFFu) * inv)) / 255u;
    *dst = (r << 16) | (g << 8) | b;
}

static inline void add_glow_px(dp_canvas_t *cv, int x, int y, uint32_t rgb, unsigned int a)
{
    uint32_t *dst, bg;
    unsigned int r, g, b;
    if (a == 0u || (unsigned)x >= (unsigned)cv->w || (unsigned)y >= (unsigned)cv->h) {
        return;
    }
    dst = &cv->px[y * cv->w + x];
    bg = *dst;
    r = ((bg >> 16) & 0xFFu) + ((((rgb >> 16) & 0xFFu) * a) >> 8);
    g = ((bg >>  8) & 0xFFu) + ((((rgb >>  8) & 0xFFu) * a) >> 8);
    b = (bg & 0xFFu)         + (((rgb & 0xFFu) * a) >> 8);
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    *dst = (r << 16) | (g << 8) | b;
}

static void fill_rect(dp_canvas_t *cv, int x, int y, int w, int h, uint32_t rgb, unsigned int a)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w > cv->w) ? cv->w : x + w;
    int y1 = (y + h > cv->h) ? cv->h : y + h;
    int ix, iy;
    for (iy = y0; iy < y1; ++iy) {
        for (ix = x0; ix < x1; ++ix) {
            blend_px(cv, ix, iy, rgb, a);
        }
    }
}

static void fill_hgrad(dp_canvas_t *cv, int x, int y, int w, int h,
                       uint32_t c0, uint32_t c1, unsigned int a)
{
    int ix, iy;
    if (w <= 0 || h <= 0) {
        return;
    }
    for (ix = 0; ix < w; ++ix) {
        uint32_t col = lerp_rgb(c0, c1, (w > 1) ? (double)ix / (double)(w - 1) : 0.0);
        int px = x + ix;
        if ((unsigned)px >= (unsigned)cv->w) {
            continue;
        }
        for (iy = 0; iy < h; ++iy) {
            blend_px(cv, px, y + iy, col, a);
        }
    }
}

static void draw_line_aa(dp_canvas_t *cv, double x0, double y0, double x1, double y1,
                         double thick, uint32_t rgb, unsigned int a)
{
    double dx = x1 - x0, dy = y1 - y0;
    double len2 = dx * dx + dy * dy;
    double half = thick * 0.5;
    int bx0 = (int)floor((x0 < x1 ? x0 : x1) - half - 2.0);
    int by0 = (int)floor((y0 < y1 ? y0 : y1) - half - 2.0);
    int bx1 = (int)ceil((x0 > x1 ? x0 : x1) + half + 2.0);
    int by1 = (int)ceil((y0 > y1 ? y0 : y1) + half + 2.0);
    int x, y;
    if (len2 < 1e-6) {
        return;
    }
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 > cv->w) bx1 = cv->w;
    if (by1 > cv->h) by1 = cv->h;
    for (y = by0; y < by1; ++y) {
        for (x = bx0; x < bx1; ++x) {
            double px = x + 0.5 - x0, py = y + 0.5 - y0;
            double t = (px * dx + py * dy) / len2;
            double cx, cy, d;
            if (t < 0.0) t = 0.0;
            if (t > 1.0) t = 1.0;
            cx = px - t * dx;
            cy = py - t * dy;
            d = sqrt(cx * cx + cy * cy) - half;
            if (d < 1.0) {
                double cov = (d <= 0.0) ? 1.0 : (1.0 - d);
                blend_px(cv, x, y, rgb, (unsigned int)(cov * a));
            }
        }
    }
}

static void draw_circle_aa(dp_canvas_t *cv, double cx, double cy, double r,
                           uint32_t rgb, unsigned int a)
{
    int x0 = (int)floor(cx - r - 2.0), y0 = (int)floor(cy - r - 2.0);
    int x1 = (int)ceil(cx + r + 2.0),  y1 = (int)ceil(cy + r + 2.0);
    int x, y;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > cv->w) x1 = cv->w;
    if (y1 > cv->h) y1 = cv->h;
    for (y = y0; y < y1; ++y) {
        for (x = x0; x < x1; ++x) {
            double d = hypot(x + 0.5 - cx, y + 0.5 - cy) - r;
            if (d < 1.0) {
                double cov = (d <= 0.0) ? 1.0 : (1.0 - d);
                blend_px(cv, x, y, rgb, (unsigned int)(cov * a));
            }
        }
    }
}

static void draw_arc_grad(dp_canvas_t *cv, double cx, double cy, double r_out, double r_in,
                          double deg_start, double deg_end,
                          uint32_t c_start, uint32_t c_end, unsigned int a)
{
    int x0 = (int)floor(cx - r_out - 2.0), y0 = (int)floor(cy - r_out - 2.0);
    int x1 = (int)ceil(cx + r_out + 2.0),  y1 = (int)ceil(cy + r_out + 2.0);
    double span = deg_end - deg_start;
    int x, y;
    if (span <= 0.01) {
        return;
    }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > cv->w) x1 = cv->w;
    if (y1 > cv->h) y1 = cv->h;
    for (y = y0; y < y1; ++y) {
        for (x = x0; x < x1; ++x) {
            double dx = (x + 0.5) - cx;
            double dy = (y + 0.5) - cy;
            double r = hypot(dx, dy);
            double cov_r, deg, rel, t;
            if (r < r_in - 1.2 || r > r_out + 1.2) {
                continue;
            }
            deg = atan2(dx, -dy) * (180.0 / M_PI);
            rel = deg - deg_start;
            while (rel < -180.0) rel += 360.0;
            while (rel >  360.0) rel -= 360.0;
            if (rel < -1.2 || rel > span + 1.2) {
                continue;
            }
            cov_r = 1.0;
            if (r < r_in) cov_r = 1.0 - (r_in - r);
            else if (r > r_out) cov_r = 1.0 - (r - r_out);
            if (rel < 0.0) cov_r *= (1.0 + rel / 1.2);
            else if (rel > span) cov_r *= (1.0 - (rel - span) / 1.2);
            if (cov_r <= 0.0) {
                continue;
            }
            t = rel / span;
            if (t < 0.0) t = 0.0;
            if (t > 1.0) t = 1.0;
            blend_px(cv, x, y, lerp_rgb(c_start, c_end, t), (unsigned int)(cov_r * a));
        }
    }
}

static void draw_radial_glow(dp_canvas_t *cv, int cx, int cy, int rx, int ry,
                             uint32_t rgb, int max_a)
{
    int x0 = cx - rx < 0 ? 0 : cx - rx;
    int y0 = cy - ry < 0 ? 0 : cy - ry;
    int x1 = cx + rx > cv->w ? cv->w : cx + rx;
    int y1 = cy + ry > cv->h ? cv->h : cy + ry;
    double inv_rx = 1.0 / (double)(rx > 0 ? rx : 1);
    double inv_ry = 1.0 / (double)(ry > 0 ? ry : 1);
    int x, y;
    for (y = y0; y < y1; ++y) {
        double dy = (y - cy) * inv_ry;
        double dy2 = dy * dy;
        for (x = x0; x < x1; ++x) {
            double dx = (x - cx) * inv_rx;
            double d2 = dx * dx + dy2;
            if (d2 < 1.0) {
                double f = 1.0 - d2;
                unsigned int a = (unsigned int)(f * f * (double)max_a);
                if (a > 0u) {
                    add_glow_px(cv, x, y, rgb, a);
                }
            }
        }
    }
}

static void draw_slanted_bar(dp_canvas_t *cv, int x, int y, int w, int h,
                             int slant, uint32_t rgb, unsigned int a)
{
    int iy, ix;
    for (iy = 0; iy < h; ++iy) {
        int off = (int)((long)(h - 1 - iy) * slant / (h > 1 ? h - 1 : 1));
        for (ix = 0; ix < w; ++ix) {
            blend_px(cv, x + off + ix, y + iy, rgb, a);
        }
    }
}

static void draw_carbon_panel(dp_canvas_t *cv, int x, int y, int w, int h,
                              int cut, int carbon, uint32_t border_col, uint32_t accent_top)
{
    int ix, iy;
    for (iy = 0; iy < h; ++iy) {
        double vt = (h > 1) ? (double)iy / (double)(h - 1) : 0.0;
        uint32_t base = lerp_rgb(COL_CARD_TOP, COL_CARD_BOT, vt);
        int left_clip = (iy < cut) ? (cut - iy) : 0;
        int right_clip = (iy >= h - cut) ? (iy - (h - cut) + 1) : 0;
        int sx = x + left_clip;
        int ex = x + w - right_clip;
        int py = y + iy;
        if ((unsigned)py >= (unsigned)cv->h) {
            continue;
        }
        for (ix = sx; ix < ex; ++ix) {
            uint32_t col = base;
            if (carbon) {
                int diag = (ix + py) & 7;
                if (diag == 0 || diag == 1) {
                    unsigned int r = ((col >> 16) & 0xFFu) + 5u;
                    unsigned int g = ((col >> 8) & 0xFFu) + 6u;
                    unsigned int b = (col & 0xFFu) + 8u;
                    col = ((r > 255u ? 255u : r) << 16) |
                          ((g > 255u ? 255u : g) << 8)  |
                          (b > 255u ? 255u : b);
                }
            }
            if ((unsigned)ix < (unsigned)cv->w) {
                cv->px[py * cv->w + ix] = col;
            }
        }
        blend_px(cv, sx, py, border_col, 220u);
        blend_px(cv, ex - 1, py, border_col, 200u);
    }
    fill_rect(cv, x + cut, y, w - cut, 1, border_col, 230u);
    fill_rect(cv, x, y + h - 1, w - cut, 1, border_col, 200u);
    if (accent_top != 0u) {
        int aw = w / 3;
        if (aw > 180) aw = 180;
        fill_hgrad(cv, x + cut, y, aw, 2, accent_top, border_col, 235u);
    }
}

static void blit_car_hero(dp_canvas_t *cv, const dp_car_img_t *car, int dst_x, int dst_y)
{
    int x, y;
    if (!car || !car->rgba || car->w <= 0 || car->h <= 0) {
        return;
    }
    for (y = 0; y < car->h; ++y) {
        int py = dst_y + y;
        if ((unsigned)py >= (unsigned)cv->h) {
            continue;
        }
        for (x = 0; x < car->w; ++x) {
            int px = dst_x + x;
            const unsigned char *s;
            if ((unsigned)px >= (unsigned)cv->w) {
                continue;
            }
            s = &car->rgba[(y * car->w + x) * 4];
            if (s[3] > 2u) {
                uint32_t rgb = ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | (uint32_t)s[2];
                blend_px(cv, px, py, rgb, s[3]);
            }
        }
    }
}

/* ---- Background & Chrome ------------------------------------------------ */

static void draw_backdrop(dp_canvas_t *cv, const dp_palette_t *pal, dp_ui_page_t page)
{
    int x, y;
    for (y = 0; y < cv->h; ++y) {
        uint32_t col = lerp_rgb(COL_BG_TOP, COL_BG_BOT, (double)y / (double)(cv->h - 1));
        uint32_t *row = &cv->px[y * cv->w];
        for (x = 0; x < cv->w; ++x) {
            row[x] = col;
        }
    }
    draw_radial_glow(cv, 220, 42, 340, 140, pal->glow, pal->is_night_amber ? 28 : 40);
    if (page == DP_PAGE_TRACK || page == DP_PAGE_DRAG) {
        draw_radial_glow(cv, 960, 260, 420, 220, pal->secondary, 36);
    } else if (page == DP_PAGE_VEHICLE) {
        draw_radial_glow(cv, 600, 220, 380, 200, pal->primary, 32);
    } else {
        draw_radial_glow(cv, 1020, 410, 340, 160, pal->secondary, 26);
    }
}

static void draw_chrome(dp_canvas_t *cv, dp_ui_page_t page,
                        const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    static const char *const kTabs[DP_PAGE_COUNT] = {
        "动力总成",
        "赛道竞技",
        "弹射测速",
        "爱车互动",
        "碳纤数据",
        "实时曲线",
        "诊断评分"
    };
    int i;
    int tx = 202;

    fill_rect(cv, 0, 0, cv->w, 48, 0x06090Fu, 240u);
    fill_hgrad(cv, 0, 48, cv->w / 2, 1, pal->primary, 0x203048u, 220u);
    fill_hgrad(cv, cv->w / 2, 48, cv->w / 2, 1, 0x203048u, pal->secondary, 220u);

    /* Iconic M Tri-Color Slanted Stripes + Wordmark */
    if (pal->is_night_amber) {
        draw_slanted_bar(cv, 22, 12, 8, 22, 7, 0xFFB040u, 255u);
        draw_slanted_bar(cv, 33, 12, 8, 22, 7, 0xFF7B1Au, 255u);
        draw_slanted_bar(cv, 44, 12, 8, 22, 7, 0xC83810u, 255u);
    } else {
        draw_slanted_bar(cv, 22, 12, 8, 22, 7, M_LIGHT_BLUE, 255u);
        draw_slanted_bar(cv, 33, 12, 8, 22, 7, M_DEEP_BLUE,  255u);
        draw_slanted_bar(cv, 44, 12, 8, 22, 7, M_CRIMSON,    255u);
    }
    dp_text_draw(cv, 62, 13, "DRIVE PRO", 21, COL_WHITE, 255, 0, 1);

    /* 7 Chamfered Tabs */
    for (i = 0; i < DP_PAGE_COUNT; ++i) {
        int tw = 117;
        int active = (i == (int)page);
        if (active) {
            draw_slanted_bar(cv, tx, 8, tw, 34, 8, pal->is_night_amber ? 0x2B1A0Cu : 0x13283Eu, 235u);
            fill_rect(cv, tx + 2, 41, tw / 2, 3, pal->primary, 255u);
            fill_rect(cv, tx + 2 + tw / 2, 41, tw - tw / 2, 3, pal->secondary, 255u);
        } else {
            draw_slanted_bar(cv, tx, 10, tw, 30, 8, 0x0C111Au, 190u);
        }
        dp_text_draw(cv, tx + tw / 2 + 3, 16, kTabs[i], 14,
                     active ? COL_WHITE : COL_MUTED, active ? 255 : 220, 1, active ? 1 : 0);
        tx += tw + 5;
    }

    /* Right Mode Indicator (+ Night Amber tag if active) */
    if (tel->demo_mode) {
        draw_circle_aa(cv, 1084, 24, 4.0, COL_AMBER, 255u);
        dp_text_draw(cv, 1094, 16, "演示", 14, COL_AMBER, 245, 0, 1);
    } else {
        draw_circle_aa(cv, 1084, 24, 4.0, COL_GREEN, 255u);
        dp_text_draw(cv, 1094, 16, "实车", 14, COL_GREEN, 245, 0, 1);
    }
    if (pal->is_night_amber) {
        fill_rect(cv, 1134, 13, 44, 22, 0x3A1E08u, 220u);
        fill_rect(cv, 1134, 13, 44, 1, COL_BMW_AMBER, 200u);
        dp_text_draw(cv, 1156, 16, "夜间", 12, COL_BMW_AMBER, 255, 1, 1);
    }

    /* Bottom signature laser trim */
    fill_hgrad(cv, 20, cv->h - 4, cv->w / 2 - 20, 3, pal->primary, M_DEEP_BLUE, 245u);
    fill_hgrad(cv, cv->w / 2, cv->h - 4, cv->w / 2 - 20, 3, M_DEEP_BLUE, pal->secondary, 245u);
}

/* ---- Reusable Telemetry Widgets ----------------------------------------- */

static void fmt_metric(const dp_metric_t *m, int dec, char *buf, int n)
{
    if (!m || !m->valid) {
        snprintf(buf, (size_t)n, "--");
        return;
    }
    if (dec <= 0) {
        snprintf(buf, (size_t)n, "%.0f", m->val);
    } else {
        snprintf(buf, (size_t)n, "%.*f", dec, m->val);
    }
}

/* Fixed Futuristic Cyber Dial — ZERO text overlap with dial bezel!
 * Caption sits cleanly OUTSIDE & BELOW bezel on a uniform horizontal baseline. */
static void draw_cyber_dial(dp_canvas_t *cv, int cx, int cy, int R,
                            const char *title_cn, const char *unit,
                            double val, int valid, double vmin, double vmax, double red_start,
                            int dec, const char *sub_badge, int caption_y,
                            const dp_palette_t *pal)
{
    char vbuf[32];
    int i;
    double frac = 0.0;

    if (valid && vmax > vmin) {
        frac = (val - vmin) / (vmax - vmin);
        if (frac < 0.0) frac = 0.0;
        if (frac > 1.0) frac = 1.0;
    }

    /* Ambient halo & dark glass dial face */
    draw_radial_glow(cv, cx, cy, R + 22, R + 22, (val >= red_start && valid) ? pal->hot : pal->primary, 42);
    draw_circle_aa(cv, cx, cy, (double)R + 5.0, 0x0A0E15u, 225u);
    draw_arc_grad(cv, cx, cy, R + 6.2, R + 4.8, -180.0, 180.0, 0x31435Au, 0x1D2836u, 220u);

    /* Base dark track (-135 to +135 deg) */
    draw_arc_grad(cv, cx, cy, R + 0.5, R - 8.5, -135.0, 135.0, 0x1A2330u, 0x1A2330u, 235u);

    /* Redline warning arc segment */
    if (red_start < vmax && red_start > vmin) {
        double a_red = -135.0 + 270.0 * ((red_start - vmin) / (vmax - vmin));
        draw_arc_grad(cv, cx, cy, R + 0.5, R - 8.5, a_red, 135.0, 0x6E121Fu, M_CRIMSON, 185u);
    }

    /* Active glowing value sweep arc */
    if (valid && frac > 0.005) {
        double a_end = -135.0 + 270.0 * frac;
        uint32_t c_end = (val >= red_start) ? pal->hot : pal->primary;
        draw_arc_grad(cv, cx, cy, R + 1.5, R - 9.5, -135.0, a_end, pal->primary, c_end, 245u);
        {
            double rad = a_end * M_PI / 180.0;
            double tx = cx + (R - 4.0) * sin(rad);
            double ty = cy - (R - 4.0) * cos(rad);
            draw_circle_aa(cv, tx, ty, 5.0, COL_WHITE, 245u);
        }
    }

    /* Precision ticks */
    for (i = 0; i <= 32; ++i) {
        double ang = (-135.0 + 270.0 * i / 32.0) * M_PI / 180.0;
        int major = (i % 4 == 0);
        double r0 = R - 10.5;
        double r1 = R - (major ? 18.5 : 14.0);
        double tick_val = vmin + (vmax - vmin) * i / 32.0;
        uint32_t tc = (tick_val >= red_start) ? M_CRIMSON : (major ? COL_SILVER : COL_MUTED);
        draw_line_aa(cv, cx + r0 * sin(ang), cy - r0 * cos(ang),
                         cx + r1 * sin(ang), cy - r1 * cos(ang),
                         major ? 1.8 : 1.0, tc, major ? 235u : 155u);
    }

    /* Inner fine hairline ring */
    draw_arc_grad(cv, cx, cy, R - 21.0, R - 22.2, -135.0, 135.0, 0x263448u, 0x263448u, 150u);

    /* Center hero value & unit (centered comfortably with room for badge) */
    if (!valid) snprintf(vbuf, sizeof(vbuf), "--");
    else if (dec <= 0) snprintf(vbuf, sizeof(vbuf), "%.0f", val);
    else snprintf(vbuf, sizeof(vbuf), "%.*f", dec, val);

    if (sub_badge && sub_badge[0]) {
        dp_text_draw(cv, cx, cy - 38, vbuf, 38, COL_WHITE, 255, 1, 1);
        dp_text_draw(cv, cx, cy + 8, unit, 13, pal->primary, 245, 1, 1);
        fill_rect(cv, cx - 38, cy + 30, 76, 22, 0x111926u, 230u);
        fill_rect(cv, cx - 38, cy + 30, 76, 1, pal->primary, 195u);
        dp_text_draw(cv, cx, cy + 32, sub_badge, 14, COL_WHITE, 255, 1, 1);
    } else {
        dp_text_draw(cv, cx, cy - 28, vbuf, 40, COL_WHITE, 255, 1, 1);
        dp_text_draw(cv, cx, cy + 20, unit, 14, pal->primary, 245, 1, 1);
    }

    /* Clean external caption pill BELOW the dial bezel (aligned across all 3 dials!) */
    fill_rect(cv, cx - 64, caption_y, 128, 22, 0x0E1522u, 225u);
    fill_rect(cv, cx - 64, caption_y, 3, 22, pal->primary, 235u);
    fill_rect(cv, cx + 61, caption_y, 3, 22, pal->secondary, 210u);
    dp_text_draw(cv, cx, caption_y + 2, title_cn, 14, COL_SILVER, 250, 1, 0);
}

static void draw_metric_card(dp_canvas_t *cv, int x, int y, int w, int h,
                             const char *title, const char *sub_en,
                             const dp_metric_t *m, const char *unit,
                             double vmin, double vmax, double warn_at, int dec,
                             const dp_palette_t *pal)
{
    char vbuf[32];
    double frac = 0.0;
    int warn = 0;
    uint32_t bar_col = pal->primary;
    int uw;

    if (m && m->valid && vmax > vmin) {
        frac = (m->val - vmin) / (vmax - vmin);
        if (frac < 0.0) frac = 0.0;
        if (frac > 1.0) frac = 1.0;
        if (warn_at > vmin && m->val >= warn_at) {
            warn = 1;
            bar_col = pal->hot;
        }
    }

    draw_carbon_panel(cv, x, y, w, h, 9, 1, warn ? pal->hot : pal->border_hi,
                      warn ? pal->hot : pal->primary);
    dp_text_draw(cv, x + 15, y + 10, title, 15, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, x + 15, y + 30, sub_en, 10, COL_MUTED, 220, 0, 0);

    fmt_metric(m, dec, vbuf, (int)sizeof(vbuf));
    uw = dp_text_width(unit, 13, 0);
    if (uw > 0) {
        dp_text_draw(cv, x + w - 16 - uw - 6, y + 11, vbuf, 30,
                     warn ? pal->hot : COL_WHITE, 255, 2, 1);
        dp_text_draw(cv, x + w - 16, y + 25, unit, 13, COL_SILVER, 220, 2, 0);
    } else {
        dp_text_draw(cv, x + w - 16, y + 11, vbuf, 30,
                     warn ? pal->hot : COL_WHITE, 255, 2, 1);
    }

    fill_rect(cv, x + 14, y + h - 11, w - 28, 4, COL_TRACK_BG, 255u);
    if (m && m->valid && frac > 0.0) {
        int fw = (int)((w - 28) * frac);
        if (fw < 3) fw = 3;
        fill_hgrad(cv, x + 14, y + h - 11, fw, 4, M_DEEP_BLUE, bar_col, 255u);
        fill_rect(cv, x + 14 + fw - 3, y + h - 12, 3, 6, COL_WHITE, 240u);
    }
}

static void draw_carbon_scale_panel(dp_canvas_t *cv, int x, int y, int w, int h,
                                    const char *title_cn, const char *title_en,
                                    const dp_metric_t *m, const char *unit,
                                    double vmin, double vmax, double red_at, int dec,
                                    int n_ticks, const dp_palette_t *pal)
{
    char vbuf[32], tbuf[16];
    double frac = 0.0;
    int bx = x + 18, by = y + h - 44, bw = w - 36, bh = 12;
    int i, uw;

    if (m && m->valid && vmax > vmin) {
        frac = (m->val - vmin) / (vmax - vmin);
        if (frac < 0.0) frac = 0.0;
        if (frac > 1.0) frac = 1.0;
    }

    draw_carbon_panel(cv, x, y, w, h, 11, 1, pal->border_hi, pal->primary);
    dp_text_draw(cv, x + 18, y + 10, title_cn, 16, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, x + 18, y + 30, title_en, 11, COL_MUTED, 220, 0, 0);

    fmt_metric(m, dec, vbuf, (int)sizeof(vbuf));
    uw = dp_text_width(unit, 14, 0);
    dp_text_draw(cv, x + w - 18 - uw - 6, y + 10, vbuf, 34, COL_WHITE, 255, 2, 1);
    dp_text_draw(cv, x + w - 18, y + 28, unit, 14, pal->primary, 240, 2, 0);

    fill_rect(cv, bx, by, bw, bh, 0x161F2Cu, 255u);
    if (red_at < vmax && red_at > vmin) {
        int rx = bx + (int)(bw * ((red_at - vmin) / (vmax - vmin)));
        fill_rect(cv, rx, by, (bx + bw) - rx, bh, 0x5C121Eu, 220u);
    }

    if (m && m->valid && frac > 0.0) {
        int fw = (int)(bw * frac);
        if (fw < 4) fw = 4;
        {
            uint32_t c_end = (m->val >= red_at) ? pal->hot : pal->primary;
            fill_hgrad(cv, bx, by, fw, bh, M_DEEP_BLUE, c_end, 255u);
            fill_rect(cv, bx + fw - 3, by - 3, 4, bh + 6, COL_WHITE, 255u);
        }
    }

    for (i = 0; i <= n_ticks; ++i) {
        int tx = bx + (int)((long)bw * i / n_ticks);
        double tv = vmin + (vmax - vmin) * i / n_ticks;
        uint32_t tc = (tv >= red_at) ? M_CRIMSON : COL_MUTED;
        fill_rect(cv, tx, by + bh + 2, 1, 6, tc, 210u);
        snprintf(tbuf, sizeof(tbuf), "%.0f", tv);
        dp_text_draw(cv, tx, by + bh + 10, tbuf, 11, tc, 225,
                     (i == 0) ? 0 : ((i == n_ticks) ? 2 : 1), 0);
    }
}

/* ---- Page 0: ENGINE (Zero-Overflow Cyber Dials + Engine Load %) --------- */

static void render_page_engine(dp_canvas_t *cv, const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    char gear_badge[16], pwr_badge[24];
    dp_telemetry_gear_str(tel, gear_badge, (int)sizeof(gear_badge));
    if (tel->power_kw.valid) {
        snprintf(pwr_badge, sizeof(pwr_badge), "%.0f kW", tel->power_kw.val);
    } else {
        snprintf(pwr_badge, sizeof(pwr_badge), "-- kW");
    }

    /* Top 3 cyber dials: cy=156, R=86/90 -> bezel bottoms at 249/253;
     * unified external caption pill sits cleanly at y=262..284 (zero overlap!) */
    draw_cyber_dial(cv, 215, 156, 86, "发动机转速", "RPM",
                    tel->rpm.val, tel->rpm.valid, 0.0, 8000.0, (double)tel->shift_rpm,
                    0, NULL, 262, pal);
    draw_cyber_dial(cv, 600, 156, 90, "实时车速", "km/h",
                    tel->speed.val, tel->speed.valid, 0.0, 240.0, 200.0,
                    0, gear_badge, 262, pal);
    draw_cyber_dial(cv, 985, 156, 86, "实时扭矩", "Nm",
                    tel->torque.val, tel->torque.valid, 0.0, 450.0, 380.0,
                    0, pwr_badge, 262, pal);

    /* Bottom 2x3 carbon cards (y0=294, y1=370 -> ends at 436) */
    {
        int w = 376, h = 66, gapx = 14, gapy = 10;
        int x0 = 22, x1 = x0 + w + gapx, x2 = x1 + w + gapx;
        int y0 = 294, y1 = y0 + h + gapy;

        draw_metric_card(cv, x0, y0, w, h, "机油温度", "OIL TEMP",
                         &tel->oil_temp, "°C", 40.0, 150.0, 125.0, 0, pal);
        draw_metric_card(cv, x1, y0, w, h, "冷却液温度", "COOLANT",
                         &tel->coolant_temp, "°C", 40.0, 130.0, 112.0, 0, pal);
        draw_metric_card(cv, x2, y0, w, h, "引擎实时负载", "LEARNED LOAD",
                         &tel->load_pct, "%", 0.0, 100.0, 92.0, 0, pal);

        draw_metric_card(cv, x0, y1, w, h, "油门开度", "THROTTLE",
                         &tel->pedal, "%", 0.0, 100.0, 95.0, 0, pal);
        draw_metric_card(cv, x1, y1, w, h, "平均油耗", "AVG CONSUMPTION",
                         &tel->avg_consume, "L/100km", 0.0, 20.0, 16.0, 1, pal);
        draw_metric_card(cv, x2, y1, w, h, "蓄电池电量", "12V BATTERY",
                         &tel->battery_pct, "%", 0.0, 100.0, 101.0, 0, pal);
    }
}

/* ---- Page 1: TRACK (Shift-Light Flash + G-Comet Trail + Dual Pedals) ---- */

static void render_page_track(dp_canvas_t *cv, const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    char buf[48], gbuf[16];
    int segs = 36, i;
    double rpm = tel->rpm.valid ? tel->rpm.val : 0.0;
    int lit = (int)(rpm / 8000.0 * segs + 0.5);
    int flash = tel->shift_flash_on;

    /* Top Slanted Shift-Light Strip with Custom RPM Flash */
    draw_carbon_panel(cv, 22, 56, 1156, 68, 12, 1,
                      flash ? M_CRIMSON : pal->border_hi,
                      flash ? M_CRIMSON : pal->secondary);
    dp_text_draw(cv, 38, 66, "RPM", 13, COL_MUTED, 230, 0, 1);
    snprintf(buf, sizeof(buf), "换挡 %d", tel->shift_rpm);
    dp_text_draw(cv, 38, 86, buf, 11, flash ? M_CRIMSON : COL_SILVER, 220, 0, 0);

    for (i = 0; i < segs; ++i) {
        int sx = 108 + i * 26;
        double seg_rpm = (double)(i + 1) * (8000.0 / (double)segs);
        uint32_t on_c  = (seg_rpm >= (double)tel->shift_rpm) ? M_CRIMSON
                       : (seg_rpm >= (double)tel->shift_rpm - 1200.0) ? COL_AMBER
                       : pal->primary;
        uint32_t off_c = (seg_rpm >= (double)tel->shift_rpm) ? 0x2F1117u
                       : (seg_rpm >= (double)tel->shift_rpm - 1200.0) ? 0x2A2012u
                       : 0x151E2Bu;
        if (flash) {
            draw_slanted_bar(cv, sx, 67, 19, 28, 7, M_CRIMSON, 255u);
        } else {
            draw_slanted_bar(cv, sx, 67, 19, 28, 7, (i < lit) ? on_c : off_c, (i < lit) ? 250u : 200u);
        }
    }
    for (i = 0; i <= 8; ++i) {
        int lx = 108 + (int)((long)i * 928 / 8);
        snprintf(buf, sizeof(buf), "%d", i * 1000);
        dp_text_draw(cv, lx, 102, buf, 11, (i * 1000 >= tel->shift_rpm) ? M_CRIMSON : COL_MUTED, 230, 0, 0);
    }

    if (flash) {
        dp_text_draw(cv, 1158, 62, "SHIFT!", 24, M_CRIMSON, 255, 2, 1);
        snprintf(buf, sizeof(buf), "%.0f", rpm);
        dp_text_draw(cv, 1158, 92, buf, 15, COL_WHITE, 240, 2, 1);
    } else {
        if (tel->rpm.valid) snprintf(buf, sizeof(buf), "%.0f", rpm);
        else snprintf(buf, sizeof(buf), "--");
        dp_text_draw(cv, 1158, 68, buf, 28, COL_WHITE, 255, 2, 1);
    }

    /* Left Main M-Power Hero Card (Torque + Power + G-Force Comet Radar) */
    draw_carbon_panel(cv, 22, 134, 774, 238, 14, 1, pal->secondary, pal->secondary);
    draw_radial_glow(cv, 160, 248, 175, 115, pal->primary, 24);
    draw_radial_glow(cv, 420, 248, 175, 115, pal->secondary, 28);

    dp_text_draw(cv, 44, 150, "扭矩", 16, COL_SILVER, 240, 0, 1);
    dp_text_draw(cv, 84, 153, "TORQUE", 12, COL_MUTED, 210, 0, 0);
    fmt_metric(&tel->torque, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 44, 184, buf, 54, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 156, 200, "Nm", 18, pal->primary, 245, 0, 1);

    dp_text_draw(cv, 314, 150, "功率", 16, COL_SILVER, 240, 0, 1);
    dp_text_draw(cv, 354, 153, "POWER", 12, COL_MUTED, 210, 0, 0);
    fmt_metric(&tel->power_kw, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 314, 184, buf, 54, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 426, 200, "kW", 18, pal->secondary, 245, 0, 1);

    /* Dual live horizontal scale strips */
    {
        double tf = tel->torque.valid ? (tel->torque.val / 450.0) : 0.0;
        double pf = tel->power_kw.valid ? (tel->power_kw.val / 250.0) : 0.0;
        if (tf > 1.0) tf = 1.0;
        if (tf < 0.0) tf = 0.0;
        if (pf > 1.0) pf = 1.0;
        if (pf < 0.0) pf = 0.0;
        fill_rect(cv, 44, 260, 232, 7, COL_TRACK_BG, 255u);
        if (tf > 0.0) fill_hgrad(cv, 44, 260, (int)(232 * tf), 7, pal->primary, COL_WHITE, 255u);
        fill_rect(cv, 314, 260, 224, 7, COL_TRACK_BG, 255u);
        if (pf > 0.0) fill_hgrad(cv, 314, 260, (int)(224 * pf), 7, pal->secondary, pal->hot, 255u);
        dp_text_draw(cv, 44,  273, "0", 11, COL_MUTED, 200, 0, 0);
        dp_text_draw(cv, 114, 273, "150", 11, COL_MUTED, 200, 0, 0);
        dp_text_draw(cv, 188, 273, "300", 11, COL_MUTED, 200, 0, 0);
        dp_text_draw(cv, 254, 273, "450", 11, COL_MUTED, 200, 0, 0);
        dp_text_draw(cv, 314, 273, "0", 11, COL_MUTED, 200, 0, 0);
        dp_text_draw(cv, 382, 273, "80", 11, COL_MUTED, 200, 0, 0);
        dp_text_draw(cv, 450, 273, "160", 11, COL_MUTED, 200, 0, 0);
        dp_text_draw(cv, 514, 273, "250", 11, COL_MUTED, 200, 0, 0);
    }

    /* Gear + Speed + Load Strip */
    fill_rect(cv, 44, 304, 496, 48, 0x0C121Cu, 230u);
    fill_rect(cv, 44, 304, 4, 48, pal->secondary, 255u);
    dp_telemetry_gear_str(tel, gbuf, (int)sizeof(gbuf));
    dp_text_draw(cv, 62, 320, "挡位", 13, COL_MUTED, 220, 0, 0);
    dp_text_draw(cv, 106, 312, gbuf, 30, COL_WHITE, 255, 0, 1);

    dp_text_draw(cv, 188, 320, "车速", 13, COL_MUTED, 220, 0, 0);
    fmt_metric(&tel->speed, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 230, 312, buf, 30, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 294, 322, "km/h", 13, pal->primary, 230, 0, 0);

    dp_text_draw(cv, 378, 320, "负载", 13, COL_MUTED, 220, 0, 0);
    fmt_metric(&tel->load_pct, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 420, 312, buf, 30, pal->primary, 255, 0, 1);
    dp_text_draw(cv, 472, 322, "%", 14, COL_SILVER, 220, 0, 0);

    /* Upgraded G-Force Radar with Comet Trail + 4-Way Peaks */
    {
        int gx = 672, gy = 250, gr = 68;
        int k;
        dp_text_draw(cv, gx, 146, "G-FORCE 轨迹雷达", 12, COL_SILVER, 235, 1, 1);
        draw_circle_aa(cv, gx, gy, gr, 0x0B1019u, 235u);
        draw_arc_grad(cv, gx, gy, gr + 0.5, gr - 1.0, -180.0, 180.0, 0x2F4158u, 0x2F4158u, 220u);
        draw_arc_grad(cv, gx, gy, gr * 0.5 + 0.5, gr * 0.5 - 0.8, -180.0, 180.0, 0x223044u, 0x223044u, 175u);
        draw_line_aa(cv, gx - gr, gy, gx + gr, gy, 1.0, 0x223044u, 175u);
        draw_line_aa(cv, gx, gy - gr, gx, gy + gr, 1.0, 0x223044u, 175u);

        /* 4-direction peak ticks on crosshairs */
        if (tel->peak_g_accel > 0.02) {
            double py = gy - (tel->peak_g_accel > 1.0 ? 1.0 : tel->peak_g_accel) * (gr - 6);
            fill_rect(cv, gx - 5, (int)py - 1, 10, 3, pal->primary, 230u);
        }
        if (tel->peak_g_brake > 0.02) {
            double py = gy + (tel->peak_g_brake > 1.0 ? 1.0 : tel->peak_g_brake) * (gr - 6);
            fill_rect(cv, gx - 5, (int)py - 1, 10, 3, M_CRIMSON, 230u);
        }
        if (tel->peak_g_left > 0.02) {
            double px = gx - (tel->peak_g_left > 1.0 ? 1.0 : tel->peak_g_left) * (gr - 6);
            fill_rect(cv, (int)px - 1, gy - 5, 3, 10, COL_AMBER, 230u);
        }
        if (tel->peak_g_right > 0.02) {
            double px = gx + (tel->peak_g_right > 1.0 ? 1.0 : tel->peak_g_right) * (gr - 6);
            fill_rect(cv, (int)px - 1, gy - 5, 3, 10, COL_AMBER, 230u);
        }

        /* Dynamic fading comet trail */
        for (k = 0; k < tel->gtrail_count; ++k) {
            int idx = (tel->gtrail_head - tel->gtrail_count + k + DP_GTRAIL_LEN) % DP_GTRAIL_LEN;
            double lg = tel->gtrail_lat[idx];
            double ag = tel->gtrail_lon[idx];
            double frac = (double)(k + 1) / (double)(tel->gtrail_count > 0 ? tel->gtrail_count : 1);
            double px, py;
            if (lg > 1.0) lg = 1.0;
            if (lg < -1.0) lg = -1.0;
            if (ag > 1.0) ag = 1.0;
            if (ag < -1.0) ag = -1.0;
            px = gx + lg * (gr - 8);
            py = gy - ag * (gr - 8);
            draw_circle_aa(cv, px, py, 2.0 + frac * 3.0,
                           lerp_rgb(pal->primary, pal->secondary, frac),
                           (unsigned int)(45.0 + frac * 170.0));
        }

        /* Live G head dot */
        if (tel->lat_g.valid || tel->lon_g.valid) {
            double lg = tel->lat_g.valid ? tel->lat_g.val : 0.0;
            double ag = tel->lon_g.valid ? tel->lon_g.val : 0.0;
            double gmag = hypot(lg, ag);
            double px, py;
            if (lg > 1.0) lg = 1.0;
            if (lg < -1.0) lg = -1.0;
            if (ag > 1.0) ag = 1.0;
            if (ag < -1.0) ag = -1.0;
            px = gx + lg * (gr - 8);
            py = gy - ag * (gr - 8);
            draw_radial_glow(cv, (int)px, (int)py, 18, 18, pal->secondary, 185);
            draw_circle_aa(cv, px, py, 6.0, COL_WHITE, 255u);
            snprintf(buf, sizeof(buf), "%.2f G", gmag);
        } else {
            snprintf(buf, sizeof(buf), "-- G");
        }
        /* Compact 4-way peak + current G caption */
        snprintf(gbuf, sizeof(gbuf), "加%.2f", tel->peak_g_accel);
        dp_text_draw(cv, gx, gy - gr - 14, gbuf, 10, pal->primary, 215, 1, 0);
        dp_text_draw(cv, gx, gy + gr + 8, buf, 14, COL_WHITE, 250, 1, 1);
        snprintf(gbuf, sizeof(gbuf), "制%.2f", tel->peak_g_brake);
        dp_text_draw(cv, gx + gr + 4, gy + gr - 6, gbuf, 10, M_CRIMSON, 215, 0, 0);
    }

    /* Right Stack: Oil, Coolant, and NEW Dual Throttle+Brake Card */
    draw_metric_card(cv, 810, 134, 368, 72, "机油温度", "OIL TEMPERATURE",
                     &tel->oil_temp, "°C", 40.0, 150.0, 125.0, 0, pal);
    draw_metric_card(cv, 810, 216, 368, 72, "冷却液温度", "COOLANT TEMP",
                     &tel->coolant_temp, "°C", 40.0, 130.0, 112.0, 0, pal);

    /* Dual Pedal Card (Throttle + Brake live bars) */
    {
        int px = 810, py = 298, pw = 368, ph = 74;
        double tf = tel->pedal.valid ? (tel->pedal.val / 100.0) : 0.0;
        double bf = tel->brake.valid ? (tel->brake.val / 100.0) : 0.0;
        if (tf < 0.0) tf = 0.0;
        if (tf > 1.0) tf = 1.0;
        if (bf < 0.0) bf = 0.0;
        if (bf > 1.0) bf = 1.0;

        draw_carbon_panel(cv, px, py, pw, ph, 9, 1, pal->border_hi, pal->primary);
        dp_text_draw(cv, px + 14, py + 9, "油门 / 制动踏板", 14, COL_WHITE, 255, 0, 1);
        snprintf(buf, sizeof(buf), "油 %.0f%%  刹 %.0f%%",
                 tel->pedal.valid ? tel->pedal.val : 0.0,
                 tel->brake.valid ? tel->brake.val : 0.0);
        dp_text_draw(cv, px + pw - 14, py + 11, buf, 13, COL_SILVER, 235, 2, 1);

        /* Throttle bar */
        fill_rect(cv, px + 14, py + 36, pw - 28, 9, COL_TRACK_BG, 255u);
        if (tf > 0.01) {
            fill_hgrad(cv, px + 14, py + 36, (int)((pw - 28) * tf), 9, M_DEEP_BLUE, pal->primary, 255u);
        }
        /* Brake bar */
        fill_rect(cv, px + 14, py + 52, pw - 28, 9, COL_TRACK_BG, 255u);
        if (bf > 0.01) {
            fill_hgrad(cv, px + 14, py + 52, (int)((pw - 28) * bf), 9, 0x881020u, M_CRIMSON, 255u);
        }
    }

    /* Bottom Telemetry Ribbon */
    draw_carbon_panel(cv, 22, 382, 1156, 56, 10, 1, pal->border_hi, 0u);
    {
        int x1 = 44, x2 = 330, x3 = 616, x4 = 900;
        dp_text_draw(cv, x1, 402, "冷却液温度", 13, COL_MUTED, 230, 0, 0);
        fmt_metric(&tel->coolant_temp, 0, buf, (int)sizeof(buf));
        dp_text_draw(cv, x1 + 112, 396, buf, 24, COL_WHITE, 255, 0, 1);
        dp_text_draw(cv, x1 + 160, 403, "°C", 13, COL_SILVER, 210, 0, 0);

        dp_text_draw(cv, x2, 402, "车外温度", 13, COL_MUTED, 230, 0, 0);
        fmt_metric(&tel->ext_temp, 1, buf, (int)sizeof(buf));
        dp_text_draw(cv, x2 + 94, 396, buf, 24, COL_WHITE, 255, 0, 1);
        dp_text_draw(cv, x2 + 162, 403, "°C", 13, COL_SILVER, 210, 0, 0);

        dp_text_draw(cv, x3, 402, "方向盘转角", 13, COL_MUTED, 230, 0, 0);
        fmt_metric(&tel->steer_deg, 0, buf, (int)sizeof(buf));
        dp_text_draw(cv, x3 + 112, 396, buf, 24, COL_WHITE, 255, 0, 1);
        dp_text_draw(cv, x3 + 170, 403, "°", 13, COL_SILVER, 210, 0, 0);

        dp_text_draw(cv, x4, 402, "最大合成 G", 13, COL_MUTED, 230, 0, 0);
        if (tel->has_peak_g) snprintf(buf, sizeof(buf), "%.2f", tel->peak_g);
        else snprintf(buf, sizeof(buf), "--");
        dp_text_draw(cv, x4 + 112, 396, buf, 24, pal->primary, 255, 0, 1);
        dp_text_draw(cv, x4 + 178, 403, "G", 13, COL_SILVER, 210, 0, 0);
    }
}

/* ---- Page 2: DRAG TIMER & PERFORMANCE (0-100 / 60-100 / 80-120 / 100-0) - */

static void draw_drag_mini_card(dp_canvas_t *cv, int x, int y, int w, int h,
                                const char *title, const char *sub_en,
                                double last_v, int has_last,
                                double best_v, int has_best,
                                const char *unit, uint32_t accent, const dp_palette_t *pal)
{
    char vbuf[32], bbuf[40];
    int uw;
    draw_carbon_panel(cv, x, y, w, h, 9, 1, pal->border_hi, accent);
    dp_text_draw(cv, x + 16, y + 10, title, 15, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, x + 16, y + 30, sub_en, 10, COL_MUTED, 215, 0, 0);

    if (has_last) snprintf(vbuf, sizeof(vbuf), "%.2f", last_v);
    else snprintf(vbuf, sizeof(vbuf), "--.--");
    uw = dp_text_width(unit, 14, 0);
    dp_text_draw(cv, x + w - 16 - uw - 6, y + 12, vbuf, 34, COL_WHITE, 255, 2, 1);
    dp_text_draw(cv, x + w - 16, y + 30, unit, 14, accent, 240, 2, 1);

    if (has_best) snprintf(bbuf, sizeof(bbuf), "历史最佳 BEST  %.2f %s", best_v, unit);
    else snprintf(bbuf, sizeof(bbuf), "历史最佳 BEST  -- %s", unit);
    dp_text_draw(cv, x + 16, y + h - 24, bbuf, 12, COL_SILVER, 230, 0, 0);
}

static void render_page_drag(dp_canvas_t *cv, const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    char buf[64], gbuf[16];
    const dp_drag_t *d = &tel->drag;
    const char *st_txt;
    uint32_t st_col;

    if (d->state == DP_DRAG_READY) {
        st_txt = "弹射就绪 · 踩油门自动开表";
        st_col = COL_GREEN;
    } else if (d->state == DP_DRAG_RUNNING) {
        st_txt = "计时中 · 全力加速冲刺!";
        st_col = M_CRIMSON;
    } else if (d->state == DP_DRAG_DONE) {
        st_txt = "本轮冲刺完成 · 停稳自动复位";
        st_col = pal->primary;
    } else {
        st_txt = "行进中 · 停稳开零百 / 60-120 自动触发";
        st_col = COL_SILVER;
    }

    /* Top Launch Status Banner */
    draw_carbon_panel(cv, 22, 56, 1156, 58, 10, 1, pal->border_hi, st_col);
    draw_circle_aa(cv, 46, 85, 6.0, st_col, 255u);
    dp_text_draw(cv, 62, 76, st_txt, 16, st_col, 255, 0, 1);

    dp_telemetry_gear_str(tel, gbuf, (int)sizeof(gbuf));
    dp_text_draw(cv, 720, 77, "实时车速", 13, COL_MUTED, 220, 0, 0);
    fmt_metric(&tel->speed, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 796, 70, buf, 26, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 858, 78, "km/h", 12, pal->primary, 230, 0, 0);

    dp_text_draw(cv, 932, 77, "挡位", 13, COL_MUTED, 220, 0, 0);
    dp_text_draw(cv, 974, 70, gbuf, 26, COL_WHITE, 255, 0, 1);

    dp_text_draw(cv, 1044, 77, "峰值 G", 13, COL_MUTED, 220, 0, 0);
    if (tel->has_peak_g) snprintf(buf, sizeof(buf), "%.2f", tel->peak_g);
    else snprintf(buf, sizeof(buf), "--");
    dp_text_draw(cv, 1102, 70, buf, 26, pal->secondary, 255, 0, 1);

    /* Left Hero Card: 0-100 km/h */
    draw_carbon_panel(cv, 22, 124, 444, 214, 14, 1, pal->secondary, pal->secondary);
    draw_radial_glow(cv, 220, 226, 200, 110, pal->secondary, 34);
    dp_text_draw(cv, 42, 140, "0–100 km/h 零百加速", 17, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 42, 162, "LAUNCH PERFORMANCE", 10, COL_MUTED, 215, 0, 0);

    if (d->t0_100_has_last) snprintf(buf, sizeof(buf), "%.2f", d->t0_100_last);
    else snprintf(buf, sizeof(buf), "--.--");
    dp_text_draw(cv, 42, 188, buf, 62, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 230, 224, "s", 22, pal->secondary, 250, 0, 1);

    /* Delta vs best badge */
    if (d->t0_100_has_delta) {
        int faster = (d->t0_100_delta <= 0.0);
        uint32_t dc = faster ? COL_GREEN : COL_AMBER;
        fill_rect(cv, 286, 204, 156, 32, faster ? 0x0C261Bu : 0x2A1C0Au, 235u);
        fill_rect(cv, 286, 204, 3, 32, dc, 255u);
        snprintf(buf, sizeof(buf), "%s%.2f s", faster ? "" : "+", d->t0_100_delta);
        dp_text_draw(cv, 366, 211, buf, 16, dc, 255, 1, 1);
    }

    fill_rect(cv, 42, 272, 400, 1, 0x1F2B3Du, 210u);
    if (d->t0_100_has_best) snprintf(buf, sizeof(buf), "历史最佳  %.2f s", d->t0_100_best);
    else snprintf(buf, sizeof(buf), "历史最佳  --.-- s");
    dp_text_draw(cv, 42, 284, buf, 15, pal->primary, 250, 0, 1);

    if (d->t0_60_has_last) snprintf(buf, sizeof(buf), "0–60  %.2f s (最佳 %.2f)", d->t0_60_last, d->t0_60_best);
    else snprintf(buf, sizeof(buf), "0–60  --.-- s");
    dp_text_draw(cv, 42, 308, buf, 13, COL_SILVER, 235, 0, 0);

    /* Right 2x2 Rolling & Braking Cards */
    draw_drag_mini_card(cv, 480, 124, 342, 102, "60–100 km/h", "ROLLING ACCEL",
                        d->t60_100_last, d->t60_100_has_last, d->t60_100_best, d->t60_100_has_best,
                        "s", pal->primary, pal);
    draw_drag_mini_card(cv, 836, 124, 342, 102, "80–120 km/h", "HIGHWAY PULL",
                        d->t80_120_last, d->t80_120_has_last, d->t80_120_best, d->t80_120_has_best,
                        "s", COL_GREEN, pal);
    draw_drag_mini_card(cv, 480, 236, 342, 102, "100–0 km/h 制动", "BRAKE DISTANCE",
                        d->brk_last_m, d->brk_has_last, d->brk_best_m, d->brk_has_best,
                        "m", M_CRIMSON, pal);

    /* Bottom-Right Card: Peak G & Braking G */
    {
        int px = 836, py = 236, pw = 342, ph = 102;
        draw_carbon_panel(cv, px, py, pw, ph, 9, 1, pal->border_hi, COL_AMBER);
        dp_text_draw(cv, px + 16, py + 10, "四向峰值 G 值", 15, COL_WHITE, 255, 0, 1);
        dp_text_draw(cv, px + 16, py + 30, "MAX G ENVELOPE", 10, COL_MUTED, 215, 0, 0);
        snprintf(buf, sizeof(buf), "%.2f", tel->has_peak_g ? tel->peak_g : 0.0);
        dp_text_draw(cv, px + pw - 42, py + 12, buf, 34, COL_WHITE, 255, 2, 1);
        dp_text_draw(cv, px + pw - 16, py + 30, "G", 14, COL_AMBER, 240, 2, 1);
        snprintf(buf, sizeof(buf), "加 %.2f  制 %.2f  左 %.2f  右 %.2f",
                 tel->peak_g_accel, tel->peak_g_brake, tel->peak_g_left, tel->peak_g_right);
        dp_text_draw(cv, px + 16, py + ph - 24, buf, 12, COL_SILVER, 230, 0, 0);
    }

    /* Bottom 6-Peak Summary Strip */
    draw_carbon_panel(cv, 22, 348, 1156, 90, 10, 1, pal->border_hi, pal->primary);
    dp_text_draw(cv, 40, 358, "本次行程极值纪录", 14, COL_WHITE, 250, 0, 1);
    dp_text_draw(cv, 1158, 359, "历史最佳永久存档 · 按 OPTION 键可清零本次峰值或重置榜单", 12, pal->primary, 230, 2, 0);

    {
        const char *labels[5] = { "最高转速", "最高车速", "最大扭矩", "最大功率", "最高机油" };
        char vals[5][24];
        uint32_t cols[5] = { pal->primary, COL_GREEN, pal->secondary, M_CRIMSON, COL_AMBER };
        int k;

        if (tel->rpm.has_peak) snprintf(vals[0], sizeof(vals[0]), "%.0f RPM", tel->rpm.peak);
        else snprintf(vals[0], sizeof(vals[0]), "-- RPM");
        if (tel->speed.has_peak) snprintf(vals[1], sizeof(vals[1]), "%.0f km/h", tel->speed.peak);
        else snprintf(vals[1], sizeof(vals[1]), "-- km/h");
        if (tel->torque.has_peak) snprintf(vals[2], sizeof(vals[2]), "%.0f Nm", tel->torque.peak);
        else snprintf(vals[2], sizeof(vals[2]), "-- Nm");
        if (tel->power_kw.has_peak) snprintf(vals[3], sizeof(vals[3]), "%.0f kW", tel->power_kw.peak);
        else snprintf(vals[3], sizeof(vals[3]), "-- kW");
        if (tel->oil_temp.has_peak) snprintf(vals[4], sizeof(vals[4]), "%.0f °C", tel->oil_temp.peak);
        else snprintf(vals[4], sizeof(vals[4]), "-- °C");

        for (k = 0; k < 5; ++k) {
            int cx = 40 + k * 226;
            if (k > 0) fill_rect(cv, cx - 14, 386, 1, 40, 0x1E2A3Cu, 190u);
            dp_text_draw(cv, cx, 385, labels[k], 12, COL_MUTED, 220, 0, 0);
            dp_text_draw(cv, cx, 404, vals[k], 20, cols[k], 255, 0, 1);
        }
    }
}

/* ---- Page 3: INTERACTIVE VEHICLE X1 F49 (Zero Text Above Car!) ---------- */

static void draw_status_pill(dp_canvas_t *cv, int x, int y, int w,
                             const char *txt, int active, uint32_t on_col)
{
    uint32_t bg = active ? 0x162232u : 0x0D121Bu;
    uint32_t tc = active ? on_col : COL_MUTED;
    fill_rect(cv, x, y, w, 24, bg, 230u);
    fill_rect(cv, x, y, w, 1, active ? on_col : 0x202B3Cu, active ? 220u : 170u);
    dp_text_draw(cv, x + w / 2, y + 4, txt, 12, tc, 250, 1, active ? 1 : 0);
}

static void render_page_vehicle(dp_canvas_t *cv, const dp_palette_t *pal,
                                const dp_telemetry_t *tel, const dp_car_img_t *car)
{
    char buf[48], gbuf[16];
    int any_door = tel->door_fl || tel->door_fr || tel->door_rl || tel->door_rr || tel->trunk_open;

    /* Left Wing: Warm-Up Guard + Thermal Management */
    draw_carbon_panel(cv, 22, 56, 300, 382, 12, 1, pal->border_hi, pal->primary);
    dp_text_draw(cv, 38, 68, "热车守护", 16, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 306, 71, "WARM-UP", 11, pal->primary, 230, 2, 1);
    fill_rect(cv, 38, 94, 268, 1, 0x1E2A3Cu, 200u);

    /* Warm-Up Status Banner + Progress Bar */
    {
        const char *wtxt = "等待机油温度";
        uint32_t wcol = COL_SILVER;
        int pct = tel->warmup.valid ? tel->warmup.pct : 0;
        if (tel->warmup.valid) {
            if (tel->warmup.status == 2) {
                wtxt = "最佳工况 · 允许全油门";
                wcol = COL_GREEN;
            } else if (tel->warmup.status == 1) {
                if (tel->warmup.eta_min > 0) {
                    snprintf(buf, sizeof(buf), "热车中 · 约 %d 分钟", tel->warmup.eta_min);
                    wtxt = buf;
                } else {
                    wtxt = "热车中 · 即将达标";
                }
                wcol = COL_AMBER;
            } else {
                wtxt = "冷机保护 · 建议 <3000 转";
                wcol = pal->primary;
            }
        }
        fill_rect(cv, 38, 104, 268, 42, 0x0C131Eu, 235u);
        fill_rect(cv, 38, 104, 3, 42, wcol, 255u);
        dp_text_draw(cv, 48, 109, wtxt, 13, wcol, 255, 0, 1);
        fill_rect(cv, 48, 133, 210, 5, COL_TRACK_BG, 255u);
        if (pct > 0) {
            fill_hgrad(cv, 48, 133, (210 * pct) / 100, 5, M_DEEP_BLUE, wcol, 255u);
        }
        snprintf(gbuf, sizeof(gbuf), "%d%%", pct);
        dp_text_draw(cv, 298, 128, gbuf, 11, COL_SILVER, 230, 2, 1);
    }

    {
        const dp_metric_t *ms[4] = { &tel->oil_temp, &tel->coolant_temp, &tel->evap_temp, &tel->ext_temp };
        const char *lbl[4] = { "机油温度", "冷却液温度", "空调蒸发箱", "车外温度" };
        int decs[4] = { 0, 0, 0, 1 };
        double maxv[4] = { 150.0, 130.0, 40.0, 50.0 };
        int k;
        for (k = 0; k < 4; ++k) {
            int ry = 160 + k * 66;
            double frac = (ms[k]->valid && maxv[k] > 0.0) ? (ms[k]->val / maxv[k]) : 0.0;
            if (frac < 0.0) frac = 0.0;
            if (frac > 1.0) frac = 1.0;
            dp_text_draw(cv, 38, ry + 6, lbl[k], 14, COL_SILVER, 240, 0, 0);
            fmt_metric(ms[k], decs[k], buf, (int)sizeof(buf));
            dp_text_draw(cv, 276, ry, buf, 28, COL_WHITE, 255, 2, 1);
            dp_text_draw(cv, 304, ry + 11, "°C", 13, pal->primary, 220, 2, 0);
            fill_rect(cv, 38, ry + 42, 268, 4, COL_TRACK_BG, 255u);
            if (ms[k]->valid && frac > 0.0) {
                fill_hgrad(cv, 38, ry + 42, (int)(268 * frac), 4, M_DEEP_BLUE, pal->primary, 255u);
            }
            if (k < 3) fill_rect(cv, 38, ry + 56, 268, 1, 0x17202Eu, 180u);
        }
    }

    /* Center Hero Stage: Official White BMW X1 F49 (ZERO TEXT ABOVE CAR!) */
    draw_carbon_panel(cv, 334, 56, 532, 382, 14, 0, pal->border_hi, pal->secondary);
    draw_radial_glow(cv, 600, 294, 240, 48, pal->primary, 80);

    /* Subtle interactive headlight beam & brake aura behind car */
    if (tel->headlights_on) {
        draw_radial_glow(cv, 442, 212, 72, 46, 0xD8F0FFu, tel->brights_on ? 110 : 68);
        draw_radial_glow(cv, 574, 218, 72, 46, 0xD8F0FFu, tel->brights_on ? 110 : 68);
    }
    if (tel->brake.valid && tel->brake.val > 5.0) {
        draw_radial_glow(cv, 806, 232, 56, 48, M_CRIMSON, 115);
    }

    /* Official white BMW X1 F49 cutout centered cleanly with NO text above it */
    if (car && car->rgba) {
        int cx = 334 + (532 - car->w) / 2;
        int cy = 62;
        blit_car_hero(cv, car, cx, cy);
    }

    /* Interactive Turn-Signal Arrows flanking the car when active */
    if (tel->turn_signal == 1 || tel->turn_signal == 3) {
        fill_rect(cv, 348, 174, 34, 28, 0x3A2406u, 235u);
        fill_rect(cv, 348, 174, 34, 1, COL_AMBER, 255u);
        dp_text_draw(cv, 365, 179, "左", 14, COL_AMBER, 255, 1, 1);
    }
    if (tel->turn_signal == 2 || tel->turn_signal == 3) {
        fill_rect(cv, 818, 174, 34, 28, 0x3A2406u, 235u);
        fill_rect(cv, 818, 174, 34, 1, COL_AMBER, 255u);
        dp_text_draw(cv, 835, 179, "右", 14, COL_AMBER, 255, 1, 1);
    }

    /* Interactive Live Body & Lighting Status Pills below car */
    {
        int py = 326;
        const char *lt = tel->brights_on ? "远光开启" : (tel->headlights_on ? "大灯开启" : "灯光关闭");
        const char *dt = tel->trunk_open ? "尾门未关" : (any_door ? "车门未关" : "门窗全关");
        const char *st = (tel->sunroof_open > 0) ? "天窗开启" : "天窗关闭";
        const char *pt = tel->parking_brake ? "手刹拉起" : "手刹释放";
        const char *ds = tel->dsc_active ? "DSC 介入" : "DSC 护航";

        draw_status_pill(cv, 352, py, 94, lt, tel->headlights_on || tel->brights_on, 0xD8F2FFu);
        draw_status_pill(cv, 452, py, 94, dt, any_door, any_door ? COL_AMBER : COL_GREEN);
        draw_status_pill(cv, 552, py, 94, st, tel->sunroof_open > 0, pal->primary);
        draw_status_pill(cv, 652, py, 94, pt, tel->parking_brake, M_CRIMSON);
        draw_status_pill(cv, 752, py, 96, ds, tel->dsc_active, tel->dsc_active ? COL_AMBER : COL_GREEN);
    }

    /* Bottom 3-Cell Strip: Gear | SUV GPS Altitude + Compass | Steering Angle */
    fill_rect(cv, 352, 360, 496, 66, 0x0B101Au, 235u);
    fill_rect(cv, 352, 360, 496, 1, 0x223044u, 220u);
    dp_telemetry_gear_str(tel, gbuf, (int)sizeof(gbuf));
    dp_text_draw(cv, 422, 369, "当前挡位", 12, COL_MUTED, 220, 1, 0);
    dp_text_draw(cv, 422, 390, gbuf, 26, COL_WHITE, 255, 1, 1);

    fill_rect(cv, 494, 370, 1, 46, 0x1E2A3Cu, 200u);
    dp_text_draw(cv, 600, 369, "海拔 / 罗盘", 12, COL_MUTED, 220, 1, 0);
    if (tel->gps_valid) {
        snprintf(buf, sizeof(buf), "%dm · %s", tel->altitude_m, dp_telemetry_compass_cn(tel->heading_deg));
    } else {
        snprintf(buf, sizeof(buf), "-- m");
    }
    dp_text_draw(cv, 600, 392, buf, 22, pal->primary, 255, 1, 1);

    fill_rect(cv, 706, 370, 1, 46, 0x1E2A3Cu, 200u);
    dp_text_draw(cv, 777, 369, "方向盘转角 (°)", 12, COL_MUTED, 220, 1, 0);
    fmt_metric(&tel->steer_deg, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 777, 390, buf, 26, COL_WHITE, 255, 1, 1);

    /* Right Wing: Energy & Range */
    draw_carbon_panel(cv, 878, 56, 300, 382, 12, 1, pal->border_hi, pal->secondary);
    dp_text_draw(cv, 894, 68, "能源与续航", 16, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 1162, 71, "ENERGY", 11, pal->secondary, 230, 2, 1);
    fill_rect(cv, 894, 94, 268, 1, 0x1E2A3Cu, 200u);

    {
        const dp_metric_t *ms[4] = { &tel->fuel_l, &tel->range_km, &tel->avg_consume, &tel->battery_pct };
        const char *lbl[4] = { "油箱余量", "续航里程", "平均油耗", "12V 蓄电池" };
        const char *unt[4] = { "L", "km", "L/100", "%" };
        int decs[4] = { 1, 0, 1, 0 };
        double maxv[4] = { 61.0, 900.0, 20.0, 100.0 };
        int k;
        for (k = 0; k < 4; ++k) {
            int ry = 112 + k * 78;
            double frac = (ms[k]->valid && maxv[k] > 0.0) ? (ms[k]->val / maxv[k]) : 0.0;
            int uw;
            if (frac < 0.0) frac = 0.0;
            if (frac > 1.0) frac = 1.0;
            dp_text_draw(cv, 894, ry + 8, lbl[k], 14, COL_SILVER, 240, 0, 0);
            fmt_metric(ms[k], decs[k], buf, (int)sizeof(buf));
            uw = dp_text_width(unt[k], 12, 0);
            dp_text_draw(cv, 1162 - uw - 6, ry + 2, buf, 30, COL_WHITE, 255, 2, 1);
            dp_text_draw(cv, 1162, ry + 14, unt[k], 12, pal->secondary, 230, 2, 0);
            fill_rect(cv, 894, ry + 48, 268, 5, COL_TRACK_BG, 255u);
            if (ms[k]->valid && frac > 0.0) {
                fill_hgrad(cv, 894, ry + 48, (int)(268 * frac), 5, M_DEEP_BLUE, pal->secondary, 255u);
            }
            if (k < 3) fill_rect(cv, 894, ry + 64, 268, 1, 0x17202Eu, 180u);
        }
    }
}

/* ---- Page 4: CARBON (Graduated M Scale Bars) ---------------------------- */

static void render_page_carbon(dp_canvas_t *cv, const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    char buf[32];
    draw_carbon_scale_panel(cv, 22, 56, 750, 118, "机油温度", "OIL TEMPERATURE",
                            &tel->oil_temp, "°C", 40.0, 160.0, 130.0, 0, 4, pal);
    draw_carbon_scale_panel(cv, 22, 184, 750, 118, "发动机转速", "ENGINE SPEED",
                            &tel->rpm, "RPM", 0.0, 8000.0, (double)tel->shift_rpm, 0, 8, pal);
    draw_carbon_scale_panel(cv, 22, 312, 368, 126, "实时功率", "POWER",
                            &tel->power_kw, "kW", 0.0, 250.0, 210.0, 0, 5, pal);
    draw_carbon_scale_panel(cv, 404, 312, 368, 126, "实时扭矩", "TORQUE",
                            &tel->torque, "Nm", 0.0, 450.0, 380.0, 0, 5, pal);

    draw_carbon_panel(cv, 788, 56, 390, 382, 12, 1, pal->border_hi, pal->secondary);
    {
        const dp_metric_t *ms[5] = {
            &tel->speed, &tel->load_pct, &tel->coolant_temp, &tel->pedal, &tel->ext_temp
        };
        const char *cn[5] = { "实时车速", "引擎负载", "冷却液温度", "油门踏板", "车外温度" };
        const char *en[5] = { "VEHICLE SPEED", "ENGINE LOAD", "COOLANT TEMP", "THROTTLE", "EXTERIOR TEMP" };
        const char *un[5] = { "km/h", "%", "°C", "%", "°C" };
        int decs[5] = { 0, 0, 0, 0, 1 };
        int k;
        for (k = 0; k < 5; ++k) {
            int ry = 70 + k * 72;
            int uw;
            dp_text_draw(cv, 808, ry + 4, cn[k], 15, COL_WHITE, 250, 0, 1);
            dp_text_draw(cv, 808, ry + 24, en[k], 10, COL_MUTED, 210, 0, 0);
            fmt_metric(ms[k], decs[k], buf, (int)sizeof(buf));
            uw = dp_text_width(un[k], 13, 0);
            dp_text_draw(cv, 1158 - uw - 6, ry + 8, buf, 30, COL_WHITE, 255, 2, 1);
            dp_text_draw(cv, 1158, ry + 21, un[k], 13, pal->primary, 230, 2, 0);
            if (k < 4) fill_rect(cv, 808, ry + 60, 350, 1, 0x1D283Au, 200u);
        }
    }
}

/* ---- Page 5: LIVE CURVES (4-Channel Telemetry Oscilloscope) ------------- */

static void draw_curve_card(dp_canvas_t *cv, int x, int y, int w, int h,
                            const char *title_cn, const char *title_en,
                            const float *hist, int head, int count,
                            double vmin, double vmax, const dp_metric_t *cur, const char *unit,
                            uint32_t line_col, const dp_palette_t *pal)
{
    char vbuf[32], pbuf[64];
    int gx = x + 16, gy = y + 52, gw = w - 32, gh = h - 66;
    int i;

    draw_carbon_panel(cv, x, y, w, h, 10, 1, pal->border_hi, line_col);
    dp_text_draw(cv, x + 16, y + 10, title_cn, 15, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, x + 98, y + 12, title_en, 11, COL_MUTED, 210, 0, 0);

    fmt_metric(cur, 0, vbuf, (int)sizeof(vbuf));
    snprintf(pbuf, sizeof(pbuf), "%s %s", vbuf, unit);
    dp_text_draw(cv, x + w - 16, y + 8, pbuf, 22, line_col, 255, 2, 1);

    if (cur && cur->has_peak) snprintf(pbuf, sizeof(pbuf), "PEAK %.0f", cur->peak);
    else snprintf(pbuf, sizeof(pbuf), "PEAK --");
    dp_text_draw(cv, x + 16, y + 32, pbuf, 11, COL_SILVER, 200, 0, 0);

    for (i = 0; i <= 3; ++i) {
        fill_rect(cv, gx, gy + (gh * i) / 3, gw, 1, 0x1A2434u, 175u);
    }
    for (i = 0; i <= 6; ++i) {
        fill_rect(cv, gx + (gw * i) / 6, gy, 1, gh, 0x16202Eu, 140u);
    }

    if (count >= 2 && vmax > vmin) {
        double prev_x = 0.0, prev_y = 0.0;
        for (i = 0; i < count; ++i) {
            int idx = (head - count + i + DP_HIST_LEN) % DP_HIST_LEN;
            double f = ((double)hist[idx] - vmin) / (vmax - vmin);
            double px, py;
            if (f < 0.0) f = 0.0;
            if (f > 1.0) f = 1.0;
            px = gx + (double)gw * (double)i / (double)(DP_HIST_LEN - 1);
            py = gy + gh - f * (double)gh;
            if (i > 0) {
                int sx = (int)prev_x, ex = (int)px, ix;
                for (ix = sx; ix <= ex; ++ix) {
                    double t = (ex > sx) ? (double)(ix - sx) / (double)(ex - sx) : 0.0;
                    int fy = (int)(prev_y + (py - prev_y) * t);
                    int iy;
                    for (iy = fy; iy < gy + gh; ++iy) {
                        unsigned int a = (unsigned int)(48.0 * (1.0 - (double)(iy - fy) / (double)(gh + 1)));
                        blend_px(cv, ix, iy, line_col, a);
                    }
                }
                draw_line_aa(cv, prev_x, prev_y, px, py, 2.2, line_col, 250u);
            }
            prev_x = px;
            prev_y = py;
        }
        draw_circle_aa(cv, prev_x, prev_y, 4.0, COL_WHITE, 255u);
    }
}

static void render_page_curves(dp_canvas_t *cv, const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    draw_curve_card(cv, 22, 56, 570, 184, "发动机转速", "ENGINE RPM",
                    tel->hist_rpm, tel->hist_head, tel->hist_count,
                    0.0, 8000.0, &tel->rpm, "RPM", pal->primary, pal);
    draw_curve_card(cv, 608, 56, 570, 184, "实时车速", "VEHICLE SPEED",
                    tel->hist_speed, tel->hist_head, tel->hist_count,
                    0.0, 220.0, &tel->speed, "km/h", COL_GREEN, pal);
    draw_curve_card(cv, 22, 252, 570, 184, "实时扭矩", "ENGINE TORQUE",
                    tel->hist_torque, tel->hist_head, tel->hist_count,
                    0.0, 450.0, &tel->torque, "Nm", pal->secondary, pal);
    draw_curve_card(cv, 608, 252, 570, 184, "机油温度", "OIL TEMPERATURE",
                    tel->hist_oil, tel->hist_head, tel->hist_count,
                    40.0, 150.0, &tel->oil_temp, "°C", COL_AMBER, pal);
}

/* ---- Page 6: DIAGNOSTICS & DRIVING STYLE SCORE -------------------------- */

static void render_page_diag(dp_canvas_t *cv, dp_ui_theme_t eff_theme,
                             const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    char buf[48];
    int k;

    /* Column 1: Host & Preferences Status */
    draw_carbon_panel(cv, 22, 56, 364, 382, 12, 1, pal->border_hi, pal->primary);
    dp_text_draw(cv, 38, 68, "主机与外观配置", 16, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 370, 71, "HOST", 11, pal->primary, 230, 2, 1);
    fill_rect(cv, 38, 94, 332, 1, 0x1E2A3Cu, 200u);

    {
        char shift_buf[24];
        const char *kKeys[5] = { "原厂主机框架", "当前主题皮肤", "夜间大灯联动", "换挡爆闪阈值", "数据运行模式" };
        const char *kVals[5];
        uint32_t kCols[5];

        snprintf(shift_buf, sizeof(shift_buf), "%d RPM", tel->shift_rpm);
        kVals[0] = "Q2051B1R 匹配";
        kCols[0] = COL_GREEN;
        kVals[1] = dp_ui_theme_name_cn(eff_theme);
        kCols[1] = pal->primary;
        kVals[2] = tel->auto_night_amber ? "开灯自动琥珀橙" : "手动固定主题";
        kCols[2] = tel->auto_night_amber ? COL_AMBER : COL_SILVER;
        kVals[3] = shift_buf;
        kCols[3] = pal->secondary;
        kVals[4] = tel->demo_mode ? "展厅演示模式" : "实车 CDS 直连";
        kCols[4] = tel->demo_mode ? COL_AMBER : COL_GREEN;

        for (k = 0; k < 5; ++k) {
            int ry = 112 + k * 62;
            dp_text_draw(cv, 38, ry, kKeys[k], 14, COL_SILVER, 235, 0, 0);
            dp_text_draw(cv, 370, ry, kVals[k], 14, kCols[k], 255, 2, 1);
            if (k < 4) fill_rect(cv, 38, ry + 42, 332, 1, 0x17202Eu, 180u);
        }
    }

    /* Column 2: Live CDS Signal Monitor (Honest Demo vs Real Status!) */
    draw_carbon_panel(cv, 398, 56, 404, 382, 12, 1, pal->border_hi, pal->secondary);
    dp_text_draw(cv, 414, 68, "实车 CDS 信号监控", 16, COL_WHITE, 255, 0, 1);
    snprintf(buf, sizeof(buf), "已收 %d 包", tel->live_packets);
    dp_text_draw(cv, 786, 71, buf, 12, pal->primary, 235, 2, 1);
    fill_rect(cv, 414, 94, 372, 1, 0x1E2A3Cu, 200u);

    {
        static const char *const kSigNames[10] = {
            "发动机转速 (RPM)",
            "实时车速 (km/h)",
            "当前挡位 (GEAR)",
            "实时扭矩 (Nm)",
            "机油/冷却液温度",
            "横向/纵向 G 值",
            "油门/制动踏板",
            "大灯/转向/车门",
            "GPS 海拔/罗盘",
            "油耗/续航/电瓶"
        };
        int live_ok[10];
        live_ok[0] = tel->prop_seen[DP_CDS_RPM] > 0;
        live_ok[1] = tel->prop_seen[DP_CDS_SPEED] > 0;
        live_ok[2] = tel->prop_seen[DP_CDS_GEAR] > 0;
        live_ok[3] = tel->prop_seen[DP_CDS_TORQUE] > 0;
        live_ok[4] = tel->prop_seen[DP_CDS_ENGINE_TEMP] > 0;
        live_ok[5] = tel->prop_seen[DP_CDS_ACCEL] > 0;
        live_ok[6] = (tel->prop_seen[DP_CDS_PEDAL] + tel->prop_seen[DP_CDS_BRAKE]) > 0;
        live_ok[7] = (tel->prop_seen[DP_CDS_HEADLIGHTS] + tel->prop_seen[DP_CDS_DOORS]) > 0;
        live_ok[8] = tel->prop_seen[DP_CDS_GPS_EXT] > 0;
        live_ok[9] = (tel->prop_seen[DP_CDS_FUEL] + tel->prop_seen[DP_CDS_BATTERY]) > 0;

        for (k = 0; k < 10; ++k) {
            int col = k / 5;
            int row = k % 5;
            int sx = 414 + col * 190;
            int sy = 112 + row * 62;
            uint32_t dc;
            const char *st;
            if (tel->demo_mode) {
                dc = COL_AMBER;
                st = "演示模拟";
            } else if (live_ok[k]) {
                dc = COL_GREEN;
                st = "实车在线";
            } else {
                dc = COL_MUTED;
                st = "等待信号";
            }
            draw_circle_aa(cv, sx + 6, sy + 9, 4.0, dc, 255u);
            dp_text_draw(cv, sx + 16, sy + 1, kSigNames[k], 12, COL_SILVER, 240, 0, 0);
            dp_text_draw(cv, sx + 16, sy + 20, st, 11, dc, 235, 0, 1);
        }
    }

    /* Column 3: OEM Driving Style Score + Read-Only Safety Boundary */
    draw_carbon_panel(cv, 814, 56, 364, 382, 12, 1, pal->border_hi, COL_GREEN);
    dp_text_draw(cv, 830, 68, "本趟驾驶评分", 16, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 1162, 71, "STYLE", 11, COL_GREEN, 235, 2, 1);
    fill_rect(cv, 830, 94, 332, 1, 0x1E2A3Cu, 200u);

    /* Driver Title Hero Badge */
    fill_rect(cv, 830, 106, 332, 54, 0x0E1624u, 235u);
    fill_rect(cv, 830, 106, 4, 54, pal->primary, 255u);
    dp_text_draw(cv, 846, 112, "本趟风格称号", 11, COL_MUTED, 220, 0, 0);
    dp_text_draw(cv, 846, 130, dp_telemetry_style_title(tel), 20, COL_WHITE, 255, 0, 1);

    /* 3 OEM Driving Style Score Bars (accelerate / brake / shift) */
    {
        const char *slbl[3] = { "油门平顺控制", "制动线性精准", "换挡节奏契合" };
        double svals[3] = { tel->style_accel, tel->style_brake, tel->style_shift };
        uint32_t scols[3] = { pal->primary, COL_GREEN, pal->secondary };
        for (k = 0; k < 3; ++k) {
            int ry = 176 + k * 58;
            double frac = tel->style_valid ? (svals[k] / 10.0) : 0.0;
            if (frac < 0.0) frac = 0.0;
            if (frac > 1.0) frac = 1.0;
            dp_text_draw(cv, 830, ry, slbl[k], 13, COL_SILVER, 240, 0, 0);
            if (tel->style_valid) snprintf(buf, sizeof(buf), "%.1f / 10", svals[k]);
            else snprintf(buf, sizeof(buf), "-- / 10");
            dp_text_draw(cv, 1162, ry, buf, 14, scols[k], 255, 2, 1);
            fill_rect(cv, 830, ry + 26, 332, 6, COL_TRACK_BG, 255u);
            if (frac > 0.0) {
                fill_hgrad(cv, 830, ry + 26, (int)(332 * frac), 6, M_DEEP_BLUE, scols[k], 255u);
            }
        }
    }

    /* Bottom Strict Read-Only Safety Box */
    fill_rect(cv, 830, 360, 332, 62, 0x0B1A16u, 235u);
    fill_rect(cv, 830, 360, 4, 62, COL_GREEN, 255u);
    dp_text_draw(cv, 846, 368, "严格只读安全边界", 14, COL_GREEN, 255, 0, 1);
    dp_text_draw(cv, 846, 392, "不改防火墙 · 不写 ECU · 3次异常自动熔断", 11, COL_SILVER, 230, 0, 0);
}

/* ---- Master Frame Render Entry ------------------------------------------ */

void dp_ui_render_frame(dp_canvas_t *cv, dp_ui_page_t page, dp_ui_theme_t theme,
                        const dp_telemetry_t *tel, const dp_car_img_t *car)
{
    dp_ui_theme_t eff = dp_ui_effective_theme(theme, tel);
    dp_palette_t pal = get_palette(eff);
    if (!cv || !cv->px || !tel) {
        return;
    }

    draw_backdrop(cv, &pal, page);
    draw_chrome(cv, page, &pal, tel);

    switch (page) {
    case DP_PAGE_TRACK:
        render_page_track(cv, &pal, tel);
        break;
    case DP_PAGE_DRAG:
        render_page_drag(cv, &pal, tel);
        break;
    case DP_PAGE_VEHICLE:
        render_page_vehicle(cv, &pal, tel, car);
        break;
    case DP_PAGE_CARBON:
        render_page_carbon(cv, &pal, tel);
        break;
    case DP_PAGE_CURVES:
        render_page_curves(cv, &pal, tel);
        break;
    case DP_PAGE_DIAG:
        render_page_diag(cv, eff, &pal, tel);
        break;
    case DP_PAGE_ENGINE:
    default:
        render_page_engine(cv, &pal, tel);
        break;
    }
}
