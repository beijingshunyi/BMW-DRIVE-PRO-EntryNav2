/* dp_ui_render.h — BMW DRIVE PRO V1.1 Daylight Big-Font 1300x462 native renderer. */
#ifndef DP_UI_RENDER_H
#define DP_UI_RENDER_H

#include "dp_cds.h"
#include "dp_font.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_UI_W 1240
#define DP_UI_H 462

typedef enum {
    DP_PAGE_ENGINE  = 0, /* 动力总成 */
    DP_PAGE_TRACK   = 1, /* 赛道竞技 */
    DP_PAGE_DRAG    = 2, /* 弹射测速 */
    DP_PAGE_VEHICLE = 3, /* 爱车互动 */
    DP_PAGE_CARBON  = 4, /* 碳纤数据 */
    DP_PAGE_CURVES  = 5, /* 实时曲线 */
    DP_PAGE_DIAG    = 6, /* 诊断评分 */
    DP_PAGE_COUNT   = 7
} dp_ui_page_t;

typedef enum {
    DP_THEME_M_CYBER   = 0, /* M 冰蓝竞速 (默认) */
    DP_THEME_M_CRIMSON = 1, /* M4 CSL 烈焰红 */
    DP_THEME_ALPINA    = 2, /* Alpina 暗夜翡翠绿 */
    DP_THEME_BMW_AMBER = 3, /* BMW 经典琥珀橙 (夜间护眼) */
    DP_THEME_COUNT     = 4
} dp_ui_theme_t;

typedef struct {
    int w;
    int h;
    unsigned char *rgba; /* w * h * 4 RGBA */
} dp_car_img_t;

int  dp_car_load(dp_car_img_t *img, const char *path);
void dp_car_free(dp_car_img_t *img);

const char   *dp_ui_theme_name_cn(dp_ui_theme_t theme);
dp_ui_theme_t dp_ui_effective_theme(dp_ui_theme_t user_theme, const dp_telemetry_t *tel);

/* Render one complete 1300x462 frame for the specified page and theme. */
void dp_ui_render_frame(dp_canvas_t *cv, dp_ui_page_t page, dp_ui_theme_t theme,
                        const dp_telemetry_t *tel, const dp_car_img_t *car);

#ifdef __cplusplus
}
#endif

#endif /* DP_UI_RENDER_H */
