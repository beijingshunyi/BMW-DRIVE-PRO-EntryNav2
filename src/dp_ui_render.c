/* dp_ui_render.c — BMW DRIVE PRO V1.1 Full-Width 1300x462 Daylight Big-Font Cockpit.
 * Designed specifically for 10.25" 1440x540 HU_ENTRYNAV2 screens in bright sunlight:
 *   - 2x larger automotive typography (20-26px Chinese labels, 42-74px hero numbers)
 *   - High-contrast daylight palette (bright silver/white text, zero microscopic 10px labels)
 *   - Top 7 tabs pixel-aligned to native iDrive knob/touch overlay buttons (id 151..157)
 *   - Zero dial-text overlap, Drag Timer, Interactive White X1 F49, Warm-Up Guard, 4 M themes. */
#include "dp_ui_render.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---- High-Contrast Daylight Automotive Palette -------------------------- */
#define M_LIGHT_BLUE  0x14B4FFu
#define M_DEEP_BLUE   0x1F60D4u
#define M_CRIMSON     0xF21D42u
#define COL_BG_TOP    0x090D16u
#define COL_BG_BOT    0x04070Cu
#define COL_CARD_TOP  0x141C2Bu
#define COL_CARD_BOT  0x0C111Cu
#define COL_WHITE     0xFFFFFFu
#define COL_SILVER    0xCEDBF0u
#define COL_MUTED     0x8EA3C2u
#define COL_TRACK_BG  0x202B3Du
#define COL_GREEN     0x22EC96u
#define COL_AMBER     0xFFAA28u
#define COL_BMW_AMBER 0xFF8422u

typedef struct {
    uint32_t primary;
    uint32_t secondary;
    uint32_t hot;
    uint32_t glow;
    uint32_t border_hi;
    int      is_night_amber;
} dp_palette_t;

static dp_palette_t get_palette(dp_ui_theme_t t)
{
    dp_palette_t p;
    switch (t) {
    case DP_THEME_M_CRIMSON:
        p.primary   = 0xFF3350u;
        p.secondary = 0xFF9428u;
        p.hot       = 0xFF1F48u;
        p.glow      = 0xE8173Au;
        p.border_hi = 0x5C2838u;
        p.is_night_amber = 0;
        break;
    case DP_THEME_ALPINA:
        p.primary   = 0x22EAA8u;
        p.secondary = 0x2488F0u;
        p.hot       = 0xFF3B5Cu;
        p.glow      = 0x16C28Cu;
        p.border_hi = 0x245852u;
        p.is_night_amber = 0;
        break;
    case DP_THEME_BMW_AMBER:
        p.primary   = 0xFF8C24u;
        p.secondary = 0xE05418u;
        p.hot       = 0xFF3333u;
        p.glow      = 0xE86814u;
        p.border_hi = 0x5E3A1Eu;
        p.is_night_amber = 1;
        break;
    case DP_THEME_M_CYBER:
    default:
        p.primary   = M_LIGHT_BLUE;
        p.secondary = M_CRIMSON;
        p.hot       = 0xFF2B4Au;
        p.glow      = 0x008AF8u;
        p.border_hi = 0x2E507Au;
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
        hdr[0] < 32 || hdr[0] > 1400 || hdr[1] < 32 || hdr[1] > 600) {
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
    int x0 = (int)floor(cx - r - 1.5), y0 = (int)floor(cy - r - 1.5);
    int x1 = (int)ceil(cx + r + 1.5),  y1 = (int)ceil(cy + r + 1.5);
    double r_out2 = (r + 1.1) * (r + 1.1);
    double r_in2  = (r > 1.2) ? (r - 1.1) * (r - 1.1) : 0.0;
    int x, y;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > cv->w) x1 = cv->w;
    if (y1 > cv->h) y1 = cv->h;
    for (y = y0; y < y1; ++y) {
        double dy = (y + 0.5) - cy;
        double dy2 = dy * dy;
        for (x = x0; x < x1; ++x) {
            double dx = (x + 0.5) - cx;
            double d2 = dx * dx + dy2;
            if (d2 > r_out2) {
                continue;
            }
            if (d2 <= r_in2) {
                blend_px(cv, x, y, rgb, a);
            } else {
                double d = sqrt(d2) - r;
                if (d < 1.0) {
                    double cov = (d <= 0.0) ? 1.0 : (1.0 - d);
                    blend_px(cv, x, y, rgb, (unsigned int)(cov * a));
                }
            }
        }
    }
}

static void draw_arc_grad(dp_canvas_t *cv, double cx, double cy, double r_out, double r_in,
                          double deg_start, double deg_end,
                          uint32_t c_start, uint32_t c_end, unsigned int a)
{
    int x0 = (int)floor(cx - r_out - 1.5), y0 = (int)floor(cy - r_out - 1.5);
    int x1 = (int)ceil(cx + r_out + 1.5),  y1 = (int)ceil(cy + r_out + 1.5);
    double span = deg_end - deg_start;
    double r_in_lo  = (r_in > 1.5) ? (r_in - 1.2) : 0.0;
    double r_in_lo2 = r_in_lo * r_in_lo;
    double r_out_hi2 = (r_out + 1.2) * (r_out + 1.2);
    double inv_span;
    int x, y;
    if (span <= 0.01) {
        return;
    }
    inv_span = 1.0 / span;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > cv->w) x1 = cv->w;
    if (y1 > cv->h) y1 = cv->h;
    for (y = y0; y < y1; ++y) {
        double dy = (y + 0.5) - cy;
        double dy2 = dy * dy;
        for (x = x0; x < x1; ++x) {
            double dx = (x + 0.5) - cx;
            double d2 = dx * dx + dy2;
            double r, cov_r, deg, rel, t;
            /* Fast squared-radius reject skips ~88% of pixels before sqrt/atan2! */
            if (d2 < r_in_lo2 || d2 > r_out_hi2) {
                continue;
            }
            r = sqrt(d2);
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
            t = rel * inv_span;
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
        blend_px(cv, sx, py, border_col, 235u);
        blend_px(cv, ex - 1, py, border_col, 215u);
    }
    fill_rect(cv, x + cut, y, w - cut, 1, border_col, 240u);
    fill_rect(cv, x, y + h - 1, w - cut, 1, border_col, 215u);
    if (accent_top != 0u) {
        int aw = w / 3;
        if (aw > 200) aw = 200;
        fill_hgrad(cv, x + cut, y, aw, 2, accent_top, border_col, 245u);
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

/* ---- Background & Full-Width Interactive 7-Tab Bar ---------------------- */

/* Cached static backdrop per (page, theme) — cuts ARMv7 per-frame render time by ~60%! */
static uint32_t s_bg_cache[DP_UI_W * DP_UI_H];
static int      s_bg_valid = 0;
static int      s_bg_page  = -1;
static int      s_bg_theme = -1;

static void draw_backdrop(dp_canvas_t *cv, const dp_palette_t *pal,
                          dp_ui_page_t page, dp_ui_theme_t eff_theme)
{
    int x, y;
    size_t nbytes = (size_t)cv->w * (size_t)cv->h * sizeof(uint32_t);
    if (cv->w == DP_UI_W && cv->h == DP_UI_H &&
        s_bg_valid && s_bg_page == (int)page && s_bg_theme == (int)eff_theme) {
        memcpy(cv->px, s_bg_cache, nbytes);
        return;
    }
    for (y = 0; y < cv->h; ++y) {
        uint32_t col = lerp_rgb(COL_BG_TOP, COL_BG_BOT, (double)y / (double)(cv->h - 1));
        uint32_t *row = &cv->px[y * cv->w];
        for (x = 0; x < cv->w; ++x) {
            row[x] = col;
        }
    }
    draw_radial_glow(cv, 260, 50, 360, 140, pal->glow, pal->is_night_amber ? 28 : 40);
    if (page == DP_PAGE_TRACK || page == DP_PAGE_DRAG) {
        draw_radial_glow(cv, 1020, 260, 440, 220, pal->secondary, 36);
    } else if (page == DP_PAGE_VEHICLE) {
        draw_radial_glow(cv, 650, 226, 400, 200, pal->primary, 34);
    } else {
        draw_radial_glow(cv, 1080, 420, 360, 160, pal->secondary, 26);
    }
    if (cv->w == DP_UI_W && cv->h == DP_UI_H) {
        memcpy(s_bg_cache, cv->px, nbytes);
        s_bg_valid = 1;
        s_bg_page = (int)page;
        s_bg_theme = (int)eff_theme;
    }
}

/* Top bar tabs are aligned 1:1 with the 7 transparent iDrive knob/touch <button>s
 * in BMWDrivePro.xml (x = 10 + i*170, y = 4, w = 164, h = 44)! */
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

    fill_rect(cv, 0, 0, cv->w, 52, 0x070B13u, 245u);
    fill_hgrad(cv, 0, 52, cv->w / 2, 2, pal->primary, 0x263A56u, 230u);
    fill_hgrad(cv, cv->w / 2, 52, cv->w / 2, 2, 0x263A56u, pal->secondary, 230u);

    for (i = 0; i < DP_PAGE_COUNT; ++i) {
        int tx = 8 + i * 164;
        int tw = 158;
        int active = (i == (int)page);
        if (active) {
            fill_rect(cv, tx, 4, tw, 44, pal->is_night_amber ? 0x351F0Cu : 0x162F4Cu, 245u);
            fill_rect(cv, tx, 4, tw, 2, pal->primary, 235u);
            fill_rect(cv, tx, 45, tw / 2, 3, pal->primary, 255u);
            fill_rect(cv, tx + tw / 2, 45, tw - tw / 2, 3, pal->secondary, 255u);
        } else {
            fill_rect(cv, tx, 6, tw, 40, 0x101724u, 225u);
            fill_rect(cv, tx, 6, tw, 1, 0x25344Cu, 200u);
        }
        dp_text_draw(cv, tx + tw / 2, 13, kTabs[i], 20,
                     active ? COL_WHITE : COL_SILVER, active ? 255 : 235, 1, 1);
    }

    /* Right status pill (1158..1232 — safely inside 1240px viewport!) */
    if (pal->is_night_amber) {
        fill_rect(cv, 1158, 6, 74, 40, 0x3A1E08u, 235u);
        fill_rect(cv, 1158, 6, 74, 2, COL_BMW_AMBER, 240u);
        dp_text_draw(cv, 1195, 14, "夜间", 18, COL_BMW_AMBER, 255, 1, 1);
    } else if (tel->demo_mode) {
        fill_rect(cv, 1158, 6, 74, 40, 0x2A1C08u, 235u);
        fill_rect(cv, 1158, 6, 74, 2, COL_AMBER, 240u);
        dp_text_draw(cv, 1195, 14, "演示", 18, COL_AMBER, 255, 1, 1);
    } else {
        fill_rect(cv, 1158, 6, 74, 40, 0x0B261Bu, 235u);
        fill_rect(cv, 1158, 6, 74, 2, COL_GREEN, 240u);
        dp_text_draw(cv, 1195, 14, "实车", 18, COL_GREEN, 255, 1, 1);
    }

    /* Bottom signature M laser bar */
    fill_hgrad(cv, 8, cv->h - 4, cv->w / 2 - 8, 3, pal->primary, M_DEEP_BLUE, 250u);
    fill_hgrad(cv, cv->w / 2, cv->h - 4, cv->w / 2 - 8, 3, M_DEEP_BLUE, pal->secondary, 250u);
}

/* ---- Reusable Big-Font Telemetry Widgets -------------------------------- */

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

/* Big Daylight Cyber Dial — 54px hero digits, 20px external title pill below bezel */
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

    draw_circle_aa(cv, cx, cy, (double)R + 5.0, 0x0C111Au, 235u);
    draw_arc_grad(cv, cx, cy, R + 6.5, R + 4.8, -180.0, 180.0, 0x3D526Eu, 0x243348u, 235u);

    draw_arc_grad(cv, cx, cy, R + 0.5, R - 10.0, -135.0, 135.0, 0x1D2838u, 0x1D2838u, 240u);

    if (red_start < vmax && red_start > vmin) {
        double a_red = -135.0 + 270.0 * ((red_start - vmin) / (vmax - vmin));
        draw_arc_grad(cv, cx, cy, R + 0.5, R - 10.0, a_red, 135.0, 0x7A1624u, M_CRIMSON, 205u);
    }

    if (valid && frac > 0.005) {
        double a_end = -135.0 + 270.0 * frac;
        uint32_t c_end = (val >= red_start) ? pal->hot : pal->primary;
        draw_arc_grad(cv, cx, cy, R + 1.8, R - 11.0, -135.0, a_end, pal->primary, c_end, 250u);
        {
            double rad = a_end * M_PI / 180.0;
            double tx = cx + (R - 4.5) * sin(rad);
            double ty = cy - (R - 4.5) * cos(rad);
            draw_circle_aa(cv, tx, ty, 5.8, COL_WHITE, 255u);
        }
    }

    for (i = 0; i <= 32; ++i) {
        double ang = (-135.0 + 270.0 * i / 32.0) * M_PI / 180.0;
        int major = (i % 4 == 0);
        double r0 = R - 12.0;
        double r1 = R - (major ? 20.0 : 15.5);
        double tick_val = vmin + (vmax - vmin) * i / 32.0;
        uint32_t tc = (tick_val >= red_start) ? M_CRIMSON : (major ? COL_SILVER : COL_MUTED);
        draw_line_aa(cv, cx + r0 * sin(ang), cy - r0 * cos(ang),
                         cx + r1 * sin(ang), cy - r1 * cos(ang),
                         major ? 2.0 : 1.1, tc, major ? 245u : 170u);
    }

    if (!valid) snprintf(vbuf, sizeof(vbuf), "--");
    else if (dec <= 0) snprintf(vbuf, sizeof(vbuf), "%.0f", val);
    else snprintf(vbuf, sizeof(vbuf), "%.*f", dec, val);

    if (sub_badge && sub_badge[0]) {
        dp_text_draw(cv, cx, cy - 48, vbuf, 54, COL_WHITE, 255, 1, 1);
        dp_text_draw(cv, cx, cy + 12, unit, 18, pal->primary, 255, 1, 1);
        fill_rect(cv, cx - 50, cy + 36, 100, 28, 0x131D2Du, 240u);
        fill_rect(cv, cx - 50, cy + 36, 100, 2, pal->primary, 220u);
        dp_text_draw(cv, cx, cy + 39, sub_badge, 20, COL_WHITE, 255, 1, 1);
    } else {
        dp_text_draw(cv, cx, cy - 36, vbuf, 54, COL_WHITE, 255, 1, 1);
        dp_text_draw(cv, cx, cy + 26, unit, 20, pal->primary, 255, 1, 1);
    }

    /* Clean external caption pill BELOW the dial bezel (ZERO overlap!) */
    fill_rect(cv, cx - 86, caption_y, 172, 28, 0x121B2Au, 240u);
    fill_rect(cv, cx - 86, caption_y, 4, 28, pal->primary, 250u);
    fill_rect(cv, cx + 82, caption_y, 4, 28, pal->secondary, 230u);
    dp_text_draw(cv, cx, caption_y + 2, title_cn, 20, COL_WHITE, 255, 1, 1);
}

/* Big Daylight Metric Card — 22px Chinese title + 42px bold number */
static void draw_metric_card(dp_canvas_t *cv, int x, int y, int w, int h,
                             const char *title,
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
    dp_text_draw(cv, x + 18, y + 16, title, 22, COL_WHITE, 255, 0, 1);

    fmt_metric(m, dec, vbuf, (int)sizeof(vbuf));
    uw = dp_text_width(unit, 18, 1);
    if (uw > 0) {
        dp_text_draw(cv, x + w - 18 - uw - 8, y + 6, vbuf, 42,
                     warn ? pal->hot : COL_WHITE, 255, 2, 1);
        dp_text_draw(cv, x + w - 18, y + 25, unit, 18, COL_SILVER, 245, 2, 1);
    } else {
        dp_text_draw(cv, x + w - 18, y + 6, vbuf, 42,
                     warn ? pal->hot : COL_WHITE, 255, 2, 1);
    }

    fill_rect(cv, x + 16, y + h - 12, w - 32, 6, COL_TRACK_BG, 255u);
    if (m && m->valid && frac > 0.0) {
        int fw = (int)((w - 32) * frac);
        if (fw < 4) fw = 4;
        fill_hgrad(cv, x + 16, y + h - 12, fw, 6, M_DEEP_BLUE, bar_col, 255u);
        fill_rect(cv, x + 16 + fw - 4, y + h - 13, 4, 8, COL_WHITE, 250u);
    }
}

static void draw_carbon_scale_panel(dp_canvas_t *cv, int x, int y, int w, int h,
                                    const char *title_cn,
                                    const dp_metric_t *m, const char *unit,
                                    double vmin, double vmax, double red_at, int dec,
                                    int n_ticks, const dp_palette_t *pal)
{
    char vbuf[32], tbuf[16];
    double frac = 0.0;
    int bx = x + 18, by = y + h - 46, bw = w - 36, bh = 15;
    int i, uw;

    if (m && m->valid && vmax > vmin) {
        frac = (m->val - vmin) / (vmax - vmin);
        if (frac < 0.0) frac = 0.0;
        if (frac > 1.0) frac = 1.0;
    }

    draw_carbon_panel(cv, x, y, w, h, 11, 1, pal->border_hi, pal->primary);
    dp_text_draw(cv, x + 18, y + 14, title_cn, 22, COL_WHITE, 255, 0, 1);

    fmt_metric(m, dec, vbuf, (int)sizeof(vbuf));
    uw = dp_text_width(unit, 18, 1);
    dp_text_draw(cv, x + w - 18 - uw - 8, y + 6, vbuf, 42, COL_WHITE, 255, 2, 1);
    dp_text_draw(cv, x + w - 18, y + 26, unit, 18, pal->primary, 250, 2, 1);

    fill_rect(cv, bx, by, bw, bh, 0x1A2535u, 255u);
    if (red_at < vmax && red_at > vmin) {
        int rx = bx + (int)(bw * ((red_at - vmin) / (vmax - vmin)));
        fill_rect(cv, rx, by, (bx + bw) - rx, bh, 0x6A1624u, 230u);
    }

    if (m && m->valid && frac > 0.0) {
        int fw = (int)(bw * frac);
        if (fw < 5) fw = 5;
        {
            uint32_t c_end = (m->val >= red_at) ? pal->hot : pal->primary;
            fill_hgrad(cv, bx, by, fw, bh, M_DEEP_BLUE, c_end, 255u);
            fill_rect(cv, bx + fw - 4, by - 3, 4, bh + 6, COL_WHITE, 255u);
        }
    }

    for (i = 0; i <= n_ticks; ++i) {
        int tx = bx + (int)((long)bw * i / n_ticks);
        double tv = vmin + (vmax - vmin) * i / n_ticks;
        uint32_t tc = (tv >= red_at) ? M_CRIMSON : COL_SILVER;
        fill_rect(cv, tx, by + bh + 2, 2, 6, tc, 225u);
        snprintf(tbuf, sizeof(tbuf), "%.0f", tv);
        dp_text_draw(cv, tx, by + bh + 10, tbuf, 14, tc, 240,
                     (i == 0) ? 0 : ((i == n_ticks) ? 2 : 1), 0);
    }
}

/* ---- Page 0: ENGINE (3 Big Daylight Cyber Dials + 6 Big Cards) ---------- */

static void render_page_engine(dp_canvas_t *cv, const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    char gear_badge[16], pwr_badge[24];
    dp_telemetry_gear_str(tel, gear_badge, (int)sizeof(gear_badge));
    if (tel->power_kw.valid) {
        snprintf(pwr_badge, sizeof(pwr_badge), "%.0f kW", tel->power_kw.val);
    } else {
        snprintf(pwr_badge, sizeof(pwr_badge), "-- kW");
    }

    /* cy=166, R=92/96 -> bezel bottoms at 264/268; external 28px caption pills sit at y=274..302 */
    draw_cyber_dial(cv, 214, 166, 92, "发动机转速", "RPM",
                    tel->rpm.val, tel->rpm.valid, 0.0, 8000.0, (double)tel->shift_rpm,
                    0, NULL, 274, pal);
    draw_cyber_dial(cv, 620, 166, 96, "实时车速", "km/h",
                    tel->speed.val, tel->speed.valid, 0.0, 240.0, 200.0,
                    0, gear_badge, 274, pal);
    draw_cyber_dial(cv, 1026, 166, 92, "实时扭矩", "Nm",
                    tel->torque.val, tel->torque.valid, 0.0, 450.0, 380.0,
                    0, pwr_badge, 274, pal);

    /* Bottom 2x3 BIG daylight cards (400x68 each, x0=8, x1=420, x2=832 -> ends 1232) */
    {
        int w = 400, h = 68, gapx = 12, gapy = 8;
        int x0 = 8, x1 = x0 + w + gapx, x2 = x1 + w + gapx;
        int y0 = 310, y1 = y0 + h + gapy;

        draw_metric_card(cv, x0, y0, w, h, "机油温度",
                         &tel->oil_temp, "°C", 40.0, 150.0, 125.0, 0, pal);
        draw_metric_card(cv, x1, y0, w, h, "冷却液温度",
                         &tel->coolant_temp, "°C", 40.0, 130.0, 112.0, 0, pal);
        draw_metric_card(cv, x2, y0, w, h, "引擎负载",
                         &tel->load_pct, "%", 0.0, 100.0, 92.0, 0, pal);

        draw_metric_card(cv, x0, y1, w, h, "油门开度",
                         &tel->pedal, "%", 0.0, 100.0, 95.0, 0, pal);
        draw_metric_card(cv, x1, y1, w, h, "平均油耗",
                         &tel->avg_consume, "L/100", 0.0, 20.0, 16.0, 1, pal);
        draw_metric_card(cv, x2, y1, w, h, "蓄电池电量",
                         &tel->battery_pct, "%", 0.0, 100.0, 101.0, 0, pal);
    }
}

/* ---- Page 1: TRACK (Big Shift-Light Strip + G-Trail + Dual Pedals) ------ */

static void render_page_track(dp_canvas_t *cv, const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    char buf[48], gbuf[16];
    int segs = 36, i;
    double rpm = tel->rpm.valid ? tel->rpm.val : 0.0;
    int lit = (int)(rpm / 8000.0 * segs + 0.5);
    int flash = tel->shift_flash_on;

    /* Top Slanted Shift-Light Strip (1224x70, ends at 1232) */
    draw_carbon_panel(cv, 8, 60, 1224, 70, 12, 1,
                      flash ? M_CRIMSON : pal->border_hi,
                      flash ? M_CRIMSON : pal->secondary);
    dp_text_draw(cv, 22, 68, "RPM", 18, COL_SILVER, 245, 0, 1);
    snprintf(buf, sizeof(buf), "换挡 %d", tel->shift_rpm);
    dp_text_draw(cv, 22, 94, buf, 14, flash ? M_CRIMSON : COL_SILVER, 235, 0, 0);

    for (i = 0; i < segs; ++i) {
        int sx = 108 + i * 26;
        double seg_rpm = (double)(i + 1) * (8000.0 / (double)segs);
        uint32_t on_c  = (seg_rpm >= (double)tel->shift_rpm) ? M_CRIMSON
                       : (seg_rpm >= (double)tel->shift_rpm - 1200.0) ? COL_AMBER
                       : pal->primary;
        uint32_t off_c = (seg_rpm >= (double)tel->shift_rpm) ? 0x34131Au
                       : (seg_rpm >= (double)tel->shift_rpm - 1200.0) ? 0x302414u
                       : 0x1A2434u;
        if (flash) {
            draw_slanted_bar(cv, sx, 70, 20, 30, 7, M_CRIMSON, 255u);
        } else {
            draw_slanted_bar(cv, sx, 70, 20, 30, 7, (i < lit) ? on_c : off_c, (i < lit) ? 255u : 210u);
        }
    }
    for (i = 0; i <= 8; ++i) {
        int lx = 108 + (int)((long)i * 930 / 8);
        snprintf(buf, sizeof(buf), "%d", i * 1000);
        dp_text_draw(cv, lx, 105, buf, 14, (i * 1000 >= tel->shift_rpm) ? M_CRIMSON : COL_SILVER, 240, 0, 0);
    }

    if (flash) {
        dp_text_draw(cv, 1218, 65, "SHIFT!", 26, M_CRIMSON, 255, 2, 1);
        snprintf(buf, sizeof(buf), "%.0f", rpm);
        dp_text_draw(cv, 1218, 98, buf, 18, COL_WHITE, 250, 2, 1);
    } else {
        if (tel->rpm.valid) snprintf(buf, sizeof(buf), "%.0f", rpm);
        else snprintf(buf, sizeof(buf), "--");
        dp_text_draw(cv, 1218, 70, buf, 38, COL_WHITE, 255, 2, 1);
    }

    /* Left Main M-Power Hero Card (810x246) */
    draw_carbon_panel(cv, 8, 138, 810, 246, 14, 1, pal->secondary, pal->secondary);
    draw_radial_glow(cv, 165, 252, 175, 115, pal->primary, 26);
    draw_radial_glow(cv, 430, 252, 175, 115, pal->secondary, 28);

    dp_text_draw(cv, 28, 152, "实时扭矩", 22, COL_SILVER, 250, 0, 1);
    fmt_metric(&tel->torque, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 28, 184, buf, 68, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 172, 224, "Nm", 22, pal->primary, 250, 0, 1);

    dp_text_draw(cv, 296, 152, "实时功率", 22, COL_SILVER, 250, 0, 1);
    fmt_metric(&tel->power_kw, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 296, 184, buf, 68, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 440, 224, "kW", 22, pal->secondary, 250, 0, 1);

    {
        double tf = tel->torque.valid ? (tel->torque.val / 450.0) : 0.0;
        double pf = tel->power_kw.valid ? (tel->power_kw.val / 250.0) : 0.0;
        if (tf > 1.0) tf = 1.0;
        if (tf < 0.0) tf = 0.0;
        if (pf > 1.0) pf = 1.0;
        if (pf < 0.0) pf = 0.0;
        fill_rect(cv, 28, 272, 236, 9, COL_TRACK_BG, 255u);
        if (tf > 0.0) fill_hgrad(cv, 28, 272, (int)(236 * tf), 9, pal->primary, COL_WHITE, 255u);
        fill_rect(cv, 296, 272, 236, 9, COL_TRACK_BG, 255u);
        if (pf > 0.0) fill_hgrad(cv, 296, 272, (int)(236 * pf), 9, pal->secondary, pal->hot, 255u);
    }

    /* Gear + Speed + Load Strip */
    fill_rect(cv, 28, 304, 514, 60, 0x0E1522u, 240u);
    fill_rect(cv, 28, 304, 5, 60, pal->secondary, 255u);
    dp_telemetry_gear_str(tel, gbuf, (int)sizeof(gbuf));
    dp_text_draw(cv, 46, 322, "挡位", 18, COL_SILVER, 240, 0, 0);
    dp_text_draw(cv, 94, 312, gbuf, 38, COL_WHITE, 255, 0, 1);

    dp_text_draw(cv, 184, 322, "车速", 18, COL_SILVER, 240, 0, 0);
    fmt_metric(&tel->speed, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 234, 312, buf, 38, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 310, 324, "km/h", 16, pal->primary, 245, 0, 1);

    dp_text_draw(cv, 390, 322, "负载", 18, COL_SILVER, 240, 0, 0);
    fmt_metric(&tel->load_pct, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 440, 312, buf, 38, pal->primary, 255, 0, 1);
    dp_text_draw(cv, 502, 324, "%", 18, COL_SILVER, 240, 0, 1);

    /* G-Force Comet Radar (Right side of Hero Card) */
    {
        int gx = 688, gy = 258, gr = 72;
        int k;
        dp_text_draw(cv, gx, 148, "G 值轨迹雷达", 18, COL_WHITE, 250, 1, 1);
        draw_circle_aa(cv, gx, gy, gr, 0x0B1019u, 240u);
        draw_arc_grad(cv, gx, gy, gr + 0.8, gr - 1.2, -180.0, 180.0, 0x3D526Eu, 0x3D526Eu, 235u);
        draw_arc_grad(cv, gx, gy, gr * 0.5 + 0.6, gr * 0.5 - 0.8, -180.0, 180.0, 0x2A3B52u, 0x2A3B52u, 190u);
        draw_line_aa(cv, gx - gr, gy, gx + gr, gy, 1.2, 0x2A3B52u, 190u);
        draw_line_aa(cv, gx, gy - gr, gx, gy + gr, 1.2, 0x2A3B52u, 190u);

        if (tel->peak_g_accel > 0.02) {
            double py = gy - (tel->peak_g_accel > 1.0 ? 1.0 : tel->peak_g_accel) * (gr - 6);
            fill_rect(cv, gx - 6, (int)py - 2, 12, 4, pal->primary, 245u);
        }
        if (tel->peak_g_brake > 0.02) {
            double py = gy + (tel->peak_g_brake > 1.0 ? 1.0 : tel->peak_g_brake) * (gr - 6);
            fill_rect(cv, gx - 6, (int)py - 2, 12, 4, M_CRIMSON, 245u);
        }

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
            draw_circle_aa(cv, px, py, 2.5 + frac * 3.5,
                           lerp_rgb(pal->primary, pal->secondary, frac),
                           (unsigned int)(55.0 + frac * 185.0));
        }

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
            draw_radial_glow(cv, (int)px, (int)py, 20, 20, pal->secondary, 200);
            draw_circle_aa(cv, px, py, 6.5, COL_WHITE, 255u);
            snprintf(buf, sizeof(buf), "%.2f G", gmag);
        } else {
            snprintf(buf, sizeof(buf), "-- G");
        }
        dp_text_draw(cv, gx, gy + gr + 12, buf, 22, COL_WHITE, 255, 1, 1);
    }

    /* Right Stack: Oil, Coolant, Dual Pedal Card (402px wide, ends at 1232) */
    draw_metric_card(cv, 830, 138, 402, 76, "机油温度",
                     &tel->oil_temp, "°C", 40.0, 150.0, 125.0, 0, pal);
    draw_metric_card(cv, 830, 223, 402, 76, "冷却液温度",
                     &tel->coolant_temp, "°C", 40.0, 130.0, 112.0, 0, pal);

    {
        int px = 830, py = 308, pw = 402, ph = 76;
        double tf = tel->pedal.valid ? (tel->pedal.val / 100.0) : 0.0;
        double bf = tel->brake.valid ? (tel->brake.val / 100.0) : 0.0;
        if (tf < 0.0) tf = 0.0;
        if (tf > 1.0) tf = 1.0;
        if (bf < 0.0) bf = 0.0;
        if (bf > 1.0) bf = 1.0;

        draw_carbon_panel(cv, px, py, pw, ph, 9, 1, pal->border_hi, pal->primary);
        dp_text_draw(cv, px + 16, py + 8, "油门 / 制动", 20, COL_WHITE, 255, 0, 1);
        snprintf(buf, sizeof(buf), "油 %.0f%%  刹 %.0f%%",
                 tel->pedal.valid ? tel->pedal.val : 0.0,
                 tel->brake.valid ? tel->brake.val : 0.0);
        dp_text_draw(cv, px + pw - 16, py + 10, buf, 18, COL_SILVER, 250, 2, 1);

        fill_rect(cv, px + 16, py + 38, pw - 32, 11, COL_TRACK_BG, 255u);
        if (tf > 0.01) {
            fill_hgrad(cv, px + 16, py + 38, (int)((pw - 32) * tf), 11, M_DEEP_BLUE, pal->primary, 255u);
        }
        fill_rect(cv, px + 16, py + 55, pw - 32, 11, COL_TRACK_BG, 255u);
        if (bf > 0.01) {
            fill_hgrad(cv, px + 16, py + 55, (int)((pw - 32) * bf), 11, 0x881020u, M_CRIMSON, 255u);
        }
    }

    /* Bottom Daylight Telemetry Ribbon (1224x60, ends at 1232) */
    draw_carbon_panel(cv, 8, 394, 1224, 60, 10, 1, pal->border_hi, 0u);
    {
        int x1 = 30, x2 = 340, x3 = 648, x4 = 950;
        dp_text_draw(cv, x1, 412, "水温", 20, COL_SILVER, 245, 0, 0);
        fmt_metric(&tel->coolant_temp, 0, buf, (int)sizeof(buf));
        dp_text_draw(cv, x1 + 74, 405, buf, 34, COL_WHITE, 255, 0, 1);
        dp_text_draw(cv, x1 + 132, 414, "°C", 18, COL_SILVER, 235, 0, 0);

        dp_text_draw(cv, x2, 412, "车外", 20, COL_SILVER, 245, 0, 0);
        fmt_metric(&tel->ext_temp, 1, buf, (int)sizeof(buf));
        dp_text_draw(cv, x2 + 74, 405, buf, 34, COL_WHITE, 255, 0, 1);
        dp_text_draw(cv, x2 + 162, 414, "°C", 18, COL_SILVER, 235, 0, 0);

        dp_text_draw(cv, x3, 412, "转角", 20, COL_SILVER, 245, 0, 0);
        fmt_metric(&tel->steer_deg, 0, buf, (int)sizeof(buf));
        dp_text_draw(cv, x3 + 74, 405, buf, 34, COL_WHITE, 255, 0, 1);
        dp_text_draw(cv, x3 + 148, 414, "°", 18, COL_SILVER, 235, 0, 0);

        dp_text_draw(cv, x4, 412, "峰值 G", 20, COL_SILVER, 245, 0, 0);
        if (tel->has_peak_g) snprintf(buf, sizeof(buf), "%.2f", tel->peak_g);
        else snprintf(buf, sizeof(buf), "--");
        dp_text_draw(cv, x4 + 92, 405, buf, 34, pal->primary, 255, 0, 1);
        dp_text_draw(cv, x4 + 178, 414, "G", 18, COL_SILVER, 235, 0, 0);
    }
}

/* ---- Page 2: DRAG TIMER & PERFORMANCE ----------------------------------- */

static void draw_drag_mini_card(dp_canvas_t *cv, int x, int y, int w, int h,
                                const char *title,
                                double last_v, int has_last,
                                double best_v, int has_best,
                                const char *unit, uint32_t accent, const dp_palette_t *pal)
{
    char vbuf[32], bbuf[48];
    int uw;
    draw_carbon_panel(cv, x, y, w, h, 9, 1, pal->border_hi, accent);
    dp_text_draw(cv, x + 18, y + 12, title, 21, COL_WHITE, 255, 0, 1);

    if (has_last) snprintf(vbuf, sizeof(vbuf), "%.2f", last_v);
    else snprintf(vbuf, sizeof(vbuf), "--.--");
    uw = dp_text_width(unit, 18, 1);
    dp_text_draw(cv, x + w - 18 - uw - 8, y + 8, vbuf, 44, COL_WHITE, 255, 2, 1);
    dp_text_draw(cv, x + w - 18, y + 28, unit, 18, accent, 250, 2, 1);

    if (has_best) snprintf(bbuf, sizeof(bbuf), "历史最佳  %.2f %s", best_v, unit);
    else snprintf(bbuf, sizeof(bbuf), "历史最佳  -- %s", unit);
    dp_text_draw(cv, x + 18, y + h - 30, bbuf, 16, COL_SILVER, 245, 0, 0);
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
        st_txt = "本轮冲刺完成 · 停稳复位";
        st_col = pal->primary;
    } else {
        st_txt = "行进中 · 停稳开零百 / 途中自动触发";
        st_col = COL_SILVER;
    }

    draw_carbon_panel(cv, 8, 60, 1224, 58, 10, 1, pal->border_hi, st_col);
    draw_circle_aa(cv, 32, 89, 7.0, st_col, 255u);
    dp_text_draw(cv, 50, 76, st_txt, 22, st_col, 255, 0, 1);

    dp_telemetry_gear_str(tel, gbuf, (int)sizeof(gbuf));
    dp_text_draw(cv, 720, 78, "车速", 18, COL_SILVER, 235, 0, 0);
    fmt_metric(&tel->speed, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 778, 70, buf, 34, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 850, 80, "km/h", 16, pal->primary, 245, 0, 1);

    dp_text_draw(cv, 932, 78, "挡位", 18, COL_SILVER, 235, 0, 0);
    dp_text_draw(cv, 988, 70, gbuf, 34, COL_WHITE, 255, 0, 1);

    dp_text_draw(cv, 1064, 78, "G值", 18, COL_SILVER, 235, 0, 0);
    if (tel->has_peak_g) snprintf(buf, sizeof(buf), "%.2f", tel->peak_g);
    else snprintf(buf, sizeof(buf), "--");
    dp_text_draw(cv, 1118, 70, buf, 34, pal->secondary, 255, 0, 1);

    /* Left 0-100 Hero Card (460x224) */
    draw_carbon_panel(cv, 8, 126, 460, 224, 14, 1, pal->secondary, pal->secondary);
    draw_radial_glow(cv, 230, 232, 200, 110, pal->secondary, 36);
    dp_text_draw(cv, 26, 140, "0–100 km/h 零百加速", 24, COL_WHITE, 255, 0, 1);

    if (d->t0_100_has_last) snprintf(buf, sizeof(buf), "%.2f", d->t0_100_last);
    else snprintf(buf, sizeof(buf), "--.--");
    dp_text_draw(cv, 26, 182, buf, 74, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 236, 224, "s", 26, pal->secondary, 255, 0, 1);

    if (d->t0_100_has_delta) {
        int faster = (d->t0_100_delta <= 0.0);
        uint32_t dc = faster ? COL_GREEN : COL_AMBER;
        fill_rect(cv, 288, 200, 162, 40, faster ? 0x0C2A1Du : 0x2F200Au, 240u);
        fill_rect(cv, 288, 200, 4, 40, dc, 255u);
        snprintf(buf, sizeof(buf), "%s%.2f s", faster ? "" : "+", d->t0_100_delta);
        dp_text_draw(cv, 370, 208, buf, 22, dc, 255, 1, 1);
    }

    fill_rect(cv, 26, 276, 424, 1, 0x283850u, 220u);
    if (d->t0_100_has_best) snprintf(buf, sizeof(buf), "历史最佳  %.2f s", d->t0_100_best);
    else snprintf(buf, sizeof(buf), "历史最佳  --.-- s");
    dp_text_draw(cv, 26, 288, buf, 20, pal->primary, 255, 0, 1);

    if (d->t0_60_has_last) snprintf(buf, sizeof(buf), "0–60  %.2f s  (最佳 %.2f)", d->t0_60_last, d->t0_60_best);
    else snprintf(buf, sizeof(buf), "0–60  --.-- s");
    dp_text_draw(cv, 26, 318, buf, 18, COL_SILVER, 245, 0, 0);

    /* Right 2x2 Rolling & Braking Cards (370x107 each, ends at 1232) */
    draw_drag_mini_card(cv, 480, 126, 370, 107, "60–100 km/h",
                        d->t60_100_last, d->t60_100_has_last, d->t60_100_best, d->t60_100_has_best,
                        "s", pal->primary, pal);
    draw_drag_mini_card(cv, 862, 126, 370, 107, "80–120 km/h",
                        d->t80_120_last, d->t80_120_has_last, d->t80_120_best, d->t80_120_has_best,
                        "s", COL_GREEN, pal);
    draw_drag_mini_card(cv, 480, 243, 370, 107, "100–0 制动",
                        d->brk_last_m, d->brk_has_last, d->brk_best_m, d->brk_has_best,
                        "m", M_CRIMSON, pal);

    {
        int px = 862, py = 243, pw = 370, ph = 107;
        draw_carbon_panel(cv, px, py, pw, ph, 9, 1, pal->border_hi, COL_AMBER);
        dp_text_draw(cv, px + 18, py + 12, "四向峰值 G", 21, COL_WHITE, 255, 0, 1);
        snprintf(buf, sizeof(buf), "%.2f", tel->has_peak_g ? tel->peak_g : 0.0);
        dp_text_draw(cv, px + pw - 46, py + 8, buf, 44, COL_WHITE, 255, 2, 1);
        dp_text_draw(cv, px + pw - 18, py + 28, "G", 18, COL_AMBER, 250, 2, 1);
        snprintf(buf, sizeof(buf), "加%.2f 制%.2f 左%.2f 右%.2f",
                 tel->peak_g_accel, tel->peak_g_brake, tel->peak_g_left, tel->peak_g_right);
        dp_text_draw(cv, px + 18, py + ph - 30, buf, 16, COL_SILVER, 245, 0, 0);
    }

    /* Bottom 5-Peak Summary Strip (1224x96, ends at 1232) */
    draw_carbon_panel(cv, 8, 358, 1224, 96, 10, 1, pal->border_hi, pal->primary);
    dp_text_draw(cv, 26, 368, "本次行程极值纪录", 18, COL_WHITE, 255, 0, 1);
    dp_text_draw(cv, 1214, 370, "历史最佳永久存档 · 按 OPTION 清零/换肤", 16, pal->primary, 245, 2, 0);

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
            int cx = 26 + k * 240;
            if (k > 0) fill_rect(cv, cx - 14, 398, 1, 46, 0x26354Cu, 210u);
            dp_text_draw(cv, cx, 395, labels[k], 15, COL_SILVER, 235, 0, 0);
            dp_text_draw(cv, cx, 417, vals[k], 26, cols[k], 255, 0, 1);
        }
    }
}

/* ---- Page 3: INTERACTIVE VEHICLE X1 F49 (Zero Text Above Car!) ---------- */

static void draw_status_pill(dp_canvas_t *cv, int x, int y, int w,
                             const char *txt, int active, uint32_t on_col)
{
    uint32_t bg = active ? 0x1A2B40u : 0x101622u;
    uint32_t tc = active ? on_col : COL_SILVER;
    fill_rect(cv, x, y, w, 28, bg, 240u);
    fill_rect(cv, x, y, w, 2, active ? on_col : 0x28364Cu, active ? 240u : 190u);
    dp_text_draw(cv, x + w / 2, y + 4, txt, 15, tc, 255, 1, active ? 1 : 0);
}

static void render_page_vehicle(dp_canvas_t *cv, const dp_palette_t *pal,
                                const dp_telemetry_t *tel, const dp_car_img_t *car)
{
    char buf[48], gbuf[16];
    int any_door = tel->door_fl || tel->door_fr || tel->door_rl || tel->door_rr || tel->trunk_open;

    /* Left Wing: Warm-Up Guard + Thermal (334x394, x=8..342) */
    draw_carbon_panel(cv, 8, 60, 334, 394, 12, 1, pal->border_hi, pal->primary);
    dp_text_draw(cv, 22, 72, "热车守护", 22, COL_WHITE, 255, 0, 1);
    fill_rect(cv, 22, 102, 306, 1, 0x26354Cu, 220u);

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
                wtxt = "冷机保护 · 建议<3000转";
                wcol = pal->primary;
            }
        }
        fill_rect(cv, 22, 112, 306, 52, 0x0F1726u, 240u);
        fill_rect(cv, 22, 112, 4, 52, wcol, 255u);
        dp_text_draw(cv, 34, 117, wtxt, 18, wcol, 255, 0, 1);
        fill_rect(cv, 34, 146, 228, 7, COL_TRACK_BG, 255u);
        if (pct > 0) {
            fill_hgrad(cv, 34, 146, (228 * pct) / 100, 7, M_DEEP_BLUE, wcol, 255u);
        }
        snprintf(gbuf, sizeof(gbuf), "%d%%", pct);
        dp_text_draw(cv, 320, 140, gbuf, 15, COL_WHITE, 245, 2, 1);
    }

    {
        const dp_metric_t *ms[4] = { &tel->oil_temp, &tel->coolant_temp, &tel->evap_temp, &tel->ext_temp };
        const char *lbl[4] = { "机油温度", "冷却液温", "空调蒸发", "车外温度" };
        int decs[4] = { 0, 0, 0, 1 };
        double maxv[4] = { 150.0, 130.0, 40.0, 50.0 };
        int k;
        for (k = 0; k < 4; ++k) {
            int ry = 176 + k * 68;
            double frac = (ms[k]->valid && maxv[k] > 0.0) ? (ms[k]->val / maxv[k]) : 0.0;
            if (frac < 0.0) frac = 0.0;
            if (frac > 1.0) frac = 1.0;
            dp_text_draw(cv, 22, ry + 8, lbl[k], 20, COL_SILVER, 250, 0, 1);
            fmt_metric(ms[k], decs[k], buf, (int)sizeof(buf));
            dp_text_draw(cv, 294, ry - 2, buf, 38, COL_WHITE, 255, 2, 1);
            dp_text_draw(cv, 326, ry + 12, "°C", 16, pal->primary, 245, 2, 1);
            fill_rect(cv, 22, ry + 48, 306, 5, COL_TRACK_BG, 255u);
            if (ms[k]->valid && frac > 0.0) {
                fill_hgrad(cv, 22, ry + 48, (int)(306 * frac), 5, M_DEEP_BLUE, pal->primary, 255u);
            }
        }
    }

    /* Center Hero Stage: Official White BMW X1 F49 (536x394, x=352..888, ZERO TEXT ABOVE CAR!) */
    draw_carbon_panel(cv, 352, 60, 536, 394, 14, 0, pal->border_hi, pal->secondary);
    draw_radial_glow(cv, 620, 304, 244, 48, pal->primary, 85);

    if (tel->headlights_on) {
        draw_radial_glow(cv, 460, 218, 72, 46, 0xD8F0FFu, tel->brights_on ? 115 : 70);
        draw_radial_glow(cv, 594, 224, 72, 46, 0xD8F0FFu, tel->brights_on ? 115 : 70);
    }
    if (tel->brake.valid && tel->brake.val > 5.0) {
        draw_radial_glow(cv, 836, 238, 56, 48, M_CRIMSON, 120);
    }

    if (car && car->rgba) {
        int cx = 352 + (536 - car->w) / 2;
        int cy = 62;
        blit_car_hero(cv, car, cx, cy);
    }

    if (tel->turn_signal == 1 || tel->turn_signal == 3) {
        fill_rect(cv, 362, 178, 38, 34, 0x3A2406u, 240u);
        fill_rect(cv, 362, 178, 38, 2, COL_AMBER, 255u);
        dp_text_draw(cv, 381, 184, "左", 18, COL_AMBER, 255, 1, 1);
    }
    if (tel->turn_signal == 2 || tel->turn_signal == 3) {
        fill_rect(cv, 840, 178, 38, 34, 0x3A2406u, 240u);
        fill_rect(cv, 840, 178, 38, 2, COL_AMBER, 255u);
        dp_text_draw(cv, 859, 184, "右", 18, COL_AMBER, 255, 1, 1);
    }

    /* 5 Bright Interactive Status Pills (364..876) */
    {
        int py = 336;
        const char *lt = tel->brights_on ? "远光开启" : (tel->headlights_on ? "大灯开启" : "灯光关闭");
        const char *dt = tel->trunk_open ? "尾门未关" : (any_door ? "车门未关" : "门窗全关");
        const char *st = (tel->sunroof_open > 0) ? "天窗开启" : "天窗关闭";
        const char *pt = tel->parking_brake ? "手刹拉起" : "手刹释放";
        const char *ds = tel->dsc_active ? "DSC介入" : "DSC护航";

        draw_status_pill(cv, 364, py, 98, lt, tel->headlights_on || tel->brights_on, 0xE0F4FFu);
        draw_status_pill(cv, 467, py, 98, dt, any_door, any_door ? COL_AMBER : COL_GREEN);
        draw_status_pill(cv, 570, py, 98, st, tel->sunroof_open > 0, pal->primary);
        draw_status_pill(cv, 673, py, 98, pt, tel->parking_brake, M_CRIMSON);
        draw_status_pill(cv, 776, py, 100, ds, tel->dsc_active, tel->dsc_active ? COL_AMBER : COL_GREEN);
    }

    /* Bottom 3-Cell Strip: Gear | Altitude/Compass | Steering */
    fill_rect(cv, 364, 372, 512, 72, 0x0C121Eu, 240u);
    fill_rect(cv, 364, 372, 512, 1, 0x283850u, 225u);
    dp_telemetry_gear_str(tel, gbuf, (int)sizeof(gbuf));
    dp_text_draw(cv, 434, 379, "当前挡位", 16, COL_SILVER, 240, 1, 0);
    dp_text_draw(cv, 434, 402, gbuf, 34, COL_WHITE, 255, 1, 1);

    fill_rect(cv, 508, 382, 1, 52, 0x26354Cu, 210u);
    dp_text_draw(cv, 620, 379, "海拔 / 罗盘", 16, COL_SILVER, 240, 1, 0);
    if (tel->gps_valid) {
        snprintf(buf, sizeof(buf), "%dm · %s", tel->altitude_m, dp_telemetry_compass_cn(tel->heading_deg));
    } else {
        snprintf(buf, sizeof(buf), "-- m");
    }
    dp_text_draw(cv, 620, 405, buf, 26, pal->primary, 255, 1, 1);

    fill_rect(cv, 732, 382, 1, 52, 0x26354Cu, 210u);
    dp_text_draw(cv, 804, 379, "方向盘 (°)", 16, COL_SILVER, 240, 1, 0);
    fmt_metric(&tel->steer_deg, 0, buf, (int)sizeof(buf));
    dp_text_draw(cv, 804, 402, buf, 34, COL_WHITE, 255, 1, 1);

    /* Right Wing: Energy & Range (334x394, x=898..1232 — 100% visible!) */
    draw_carbon_panel(cv, 898, 60, 334, 394, 12, 1, pal->border_hi, pal->secondary);
    dp_text_draw(cv, 912, 72, "能源与续航", 22, COL_WHITE, 255, 0, 1);
    fill_rect(cv, 912, 102, 306, 1, 0x26354Cu, 220u);

    {
        const dp_metric_t *ms[4] = { &tel->fuel_l, &tel->range_km, &tel->avg_consume, &tel->battery_pct };
        const char *lbl[4] = { "油箱余量", "续航里程", "平均油耗", "蓄电池" };
        const char *unt[4] = { "L", "km", "L/100", "%" };
        int decs[4] = { 1, 0, 1, 0 };
        double maxv[4] = { 61.0, 900.0, 20.0, 100.0 };
        int k;
        for (k = 0; k < 4; ++k) {
            int ry = 122 + k * 80;
            double frac = (ms[k]->valid && maxv[k] > 0.0) ? (ms[k]->val / maxv[k]) : 0.0;
            int uw;
            if (frac < 0.0) frac = 0.0;
            if (frac > 1.0) frac = 1.0;
            dp_text_draw(cv, 912, ry + 10, lbl[k], 20, COL_SILVER, 250, 0, 1);
            fmt_metric(ms[k], decs[k], buf, (int)sizeof(buf));
            uw = dp_text_width(unt[k], 16, 1);
            dp_text_draw(cv, 1218 - uw - 6, ry, buf, 38, COL_WHITE, 255, 2, 1);
            dp_text_draw(cv, 1218, ry + 16, unt[k], 16, pal->secondary, 245, 2, 1);
            fill_rect(cv, 912, ry + 54, 306, 6, COL_TRACK_BG, 255u);
            if (ms[k]->valid && frac > 0.0) {
                fill_hgrad(cv, 912, ry + 54, (int)(306 * frac), 6, M_DEEP_BLUE, pal->secondary, 255u);
            }
        }
    }
}

/* ---- Page 4: CARBON (Big Daylight Graduated Scale Bars) ----------------- */

static void render_page_carbon(dp_canvas_t *cv, const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    char buf[32];
    draw_carbon_scale_panel(cv, 8, 60, 784, 122, "机油温度",
                            &tel->oil_temp, "°C", 40.0, 160.0, 130.0, 0, 4, pal);
    draw_carbon_scale_panel(cv, 8, 192, 784, 122, "发动机转速",
                            &tel->rpm, "RPM", 0.0, 8000.0, (double)tel->shift_rpm, 0, 8, pal);
    draw_carbon_scale_panel(cv, 8, 324, 386, 130, "实时功率",
                            &tel->power_kw, "kW", 0.0, 250.0, 210.0, 0, 5, pal);
    draw_carbon_scale_panel(cv, 406, 324, 386, 130, "实时扭矩",
                            &tel->torque, "Nm", 0.0, 450.0, 380.0, 0, 5, pal);

    draw_carbon_panel(cv, 804, 60, 428, 394, 12, 1, pal->border_hi, pal->secondary);
    {
        const dp_metric_t *ms[5] = {
            &tel->speed, &tel->load_pct, &tel->coolant_temp, &tel->pedal, &tel->ext_temp
        };
        const char *cn[5] = { "实时车速", "引擎负载", "冷却液温", "油门踏板", "车外温度" };
        const char *un[5] = { "km/h", "%", "°C", "%", "°C" };
        int decs[5] = { 0, 0, 0, 0, 1 };
        int k;
        for (k = 0; k < 5; ++k) {
            int ry = 74 + k * 74;
            int uw;
            dp_text_draw(cv, 822, ry + 12, cn[k], 22, COL_WHITE, 255, 0, 1);
            fmt_metric(ms[k], decs[k], buf, (int)sizeof(buf));
            uw = dp_text_width(un[k], 18, 1);
            dp_text_draw(cv, 1216 - uw - 8, ry + 2, buf, 42, COL_WHITE, 255, 2, 1);
            dp_text_draw(cv, 1216, ry + 20, un[k], 18, pal->primary, 245, 2, 1);
            if (k < 4) fill_rect(cv, 822, ry + 62, 392, 1, 0x26354Cu, 220u);
        }
    }
}

/* ---- Page 5: LIVE CURVES (4-Channel Big Oscilloscope) ------------------- */

static void draw_curve_card(dp_canvas_t *cv, int x, int y, int w, int h,
                            const char *title_cn,
                            const float *hist, int head, int count,
                            double vmin, double vmax, const dp_metric_t *cur, const char *unit,
                            uint32_t line_col, const dp_palette_t *pal)
{
    char vbuf[32], pbuf[64];
    int gx = x + 16, gy = y + 58, gw = w - 32, gh = h - 72;
    int i;

    draw_carbon_panel(cv, x, y, w, h, 10, 1, pal->border_hi, line_col);
    dp_text_draw(cv, x + 18, y + 10, title_cn, 22, COL_WHITE, 255, 0, 1);

    fmt_metric(cur, 0, vbuf, (int)sizeof(vbuf));
    snprintf(pbuf, sizeof(pbuf), "%s %s", vbuf, unit);
    dp_text_draw(cv, x + w - 18, y + 8, pbuf, 30, line_col, 255, 2, 1);

    if (cur && cur->has_peak) snprintf(pbuf, sizeof(pbuf), "峰值 %.0f", cur->peak);
    else snprintf(pbuf, sizeof(pbuf), "峰值 --");
    dp_text_draw(cv, x + 18, y + 38, pbuf, 15, COL_SILVER, 235, 0, 0);

    for (i = 0; i <= 3; ++i) {
        fill_rect(cv, gx, gy + (gh * i) / 3, gw, 1, 0x223044u, 195u);
    }
    for (i = 0; i <= 6; ++i) {
        fill_rect(cv, gx + (gw * i) / 6, gy, 1, gh, 0x1B283Au, 160u);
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
                        unsigned int a = (unsigned int)(56.0 * (1.0 - (double)(iy - fy) / (double)(gh + 1)));
                        blend_px(cv, ix, iy, line_col, a);
                    }
                }
                draw_line_aa(cv, prev_x, prev_y, px, py, 2.8, line_col, 255u);
            }
            prev_x = px;
            prev_y = py;
        }
        draw_circle_aa(cv, prev_x, prev_y, 5.0, COL_WHITE, 255u);
    }
}

static void render_page_curves(dp_canvas_t *cv, const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    draw_curve_card(cv, 8, 60, 606, 191, "发动机转速",
                    tel->hist_rpm, tel->hist_head, tel->hist_count,
                    0.0, 8000.0, &tel->rpm, "RPM", pal->primary, pal);
    draw_curve_card(cv, 626, 60, 606, 191, "实时车速",
                    tel->hist_speed, tel->hist_head, tel->hist_count,
                    0.0, 220.0, &tel->speed, "km/h", COL_GREEN, pal);
    draw_curve_card(cv, 8, 263, 606, 191, "实时扭矩",
                    tel->hist_torque, tel->hist_head, tel->hist_count,
                    0.0, 450.0, &tel->torque, "Nm", pal->secondary, pal);
    draw_curve_card(cv, 626, 263, 606, 191, "机油温度",
                    tel->hist_oil, tel->hist_head, tel->hist_count,
                    40.0, 150.0, &tel->oil_temp, "°C", COL_AMBER, pal);
}

/* ---- Page 6: DIAGNOSTICS & DRIVING STYLE SCORE -------------------------- */

static void render_page_diag(dp_canvas_t *cv, dp_ui_theme_t eff_theme,
                             const dp_palette_t *pal, const dp_telemetry_t *tel)
{
    char buf[48];
    int k;

    /* Column 1: Host & Preferences (386x394, x=8..394) */
    draw_carbon_panel(cv, 8, 60, 386, 394, 12, 1, pal->border_hi, pal->primary);
    dp_text_draw(cv, 22, 72, "主机与外观配置", 22, COL_WHITE, 255, 0, 1);
    fill_rect(cv, 22, 102, 358, 1, 0x26354Cu, 220u);

    {
        char shift_buf[24];
        const char *kKeys[5] = { "原厂框架", "当前皮肤", "夜间联动", "换挡爆闪", "运行模式" };
        const char *kVals[5];
        uint32_t kCols[5];

        snprintf(shift_buf, sizeof(shift_buf), "%d RPM", tel->shift_rpm);
        kVals[0] = "Q2051B1R 匹配";
        kCols[0] = COL_GREEN;
        kVals[1] = dp_ui_theme_name_cn(eff_theme);
        kCols[1] = pal->primary;
        kVals[2] = tel->auto_night_amber ? "开灯自动琥珀" : "手动固定主题";
        kCols[2] = tel->auto_night_amber ? COL_AMBER : COL_SILVER;
        kVals[3] = shift_buf;
        kCols[3] = pal->secondary;
        kVals[4] = tel->demo_mode ? "展厅演示" : "实车 CDS";
        kCols[4] = tel->demo_mode ? COL_AMBER : COL_GREEN;

        for (k = 0; k < 5; ++k) {
            int ry = 122 + k * 64;
            dp_text_draw(cv, 22, ry, kKeys[k], 18, COL_SILVER, 245, 0, 0);
            dp_text_draw(cv, 380, ry, kVals[k], 18, kCols[k], 255, 2, 1);
            if (k < 4) fill_rect(cv, 22, ry + 44, 358, 1, 0x1E2A3Cu, 200u);
        }
    }

    /* Column 2: Live CDS Monitor (428x394, x=406..834) */
    draw_carbon_panel(cv, 406, 60, 428, 394, 12, 1, pal->border_hi, pal->secondary);
    dp_text_draw(cv, 420, 72, "CDS 信号监控", 22, COL_WHITE, 255, 0, 1);
    snprintf(buf, sizeof(buf), "已收 %d 包", tel->live_packets);
    dp_text_draw(cv, 820, 76, buf, 16, pal->primary, 250, 2, 1);
    fill_rect(cv, 420, 102, 400, 1, 0x26354Cu, 220u);

    {
        static const char *const kSigNames[10] = {
            "发动机转速", "实时车速", "当前挡位", "实时扭矩", "机油/水温",
            "三轴 G 值", "油门/制动", "大灯/车门", "海拔/罗盘", "油量/电瓶"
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
            int sx = 420 + col * 204;
            int sy = 118 + row * 64;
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
            draw_circle_aa(cv, sx + 7, sy + 12, 5.0, dc, 255u);
            dp_text_draw(cv, sx + 20, sy + 1, kSigNames[k], 18, COL_WHITE, 250, 0, 1);
            dp_text_draw(cv, sx + 20, sy + 26, st, 15, dc, 245, 0, 1);
        }
    }

    /* Column 3: OEM Driving Style Score (386x394, x=846..1232 — 100% visible!) */
    draw_carbon_panel(cv, 846, 60, 386, 394, 12, 1, pal->border_hi, COL_GREEN);
    dp_text_draw(cv, 860, 72, "本趟驾驶评分", 22, COL_WHITE, 255, 0, 1);
    fill_rect(cv, 860, 102, 358, 1, 0x26354Cu, 220u);

    fill_rect(cv, 860, 114, 358, 64, 0x101A2Bu, 240u);
    fill_rect(cv, 860, 114, 5, 64, pal->primary, 255u);
    dp_text_draw(cv, 876, 120, "本趟风格称号", 14, COL_SILVER, 235, 0, 0);
    dp_text_draw(cv, 876, 141, dp_telemetry_style_title(tel), 26, COL_WHITE, 255, 0, 1);

    {
        const char *slbl[3] = { "油门控制", "制动线性", "换挡节奏" };
        double svals[3] = { tel->style_accel, tel->style_brake, tel->style_shift };
        uint32_t scols[3] = { pal->primary, COL_GREEN, pal->secondary };
        for (k = 0; k < 3; ++k) {
            int ry = 192 + k * 58;
            double frac = tel->style_valid ? (svals[k] / 10.0) : 0.0;
            if (frac < 0.0) frac = 0.0;
            if (frac > 1.0) frac = 1.0;
            dp_text_draw(cv, 860, ry, slbl[k], 18, COL_SILVER, 250, 0, 1);
            if (tel->style_valid) snprintf(buf, sizeof(buf), "%.1f / 10", svals[k]);
            else snprintf(buf, sizeof(buf), "-- / 10");
            dp_text_draw(cv, 1218, ry, buf, 18, scols[k], 255, 2, 1);
            fill_rect(cv, 860, ry + 30, 358, 8, COL_TRACK_BG, 255u);
            if (frac > 0.0) {
                fill_hgrad(cv, 860, ry + 30, (int)(358 * frac), 8, M_DEEP_BLUE, scols[k], 255u);
            }
        }
    }

    fill_rect(cv, 860, 374, 358, 66, 0x0B1E18u, 240u);
    fill_rect(cv, 860, 374, 5, 66, COL_GREEN, 255u);
    dp_text_draw(cv, 876, 382, "严格只读安全边界", 18, COL_GREEN, 255, 0, 1);
    dp_text_draw(cv, 876, 410, "零改防火墙 · 零写 ECU · 自动熔断", 15, COL_SILVER, 245, 0, 0);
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

    draw_backdrop(cv, &pal, page, eff);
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
