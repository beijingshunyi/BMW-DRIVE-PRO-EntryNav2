/* preview_host.c — Renders real 1200x450 PNG screenshots of all 7 playable pages + 2 theme showcases. */
#include "dp_cds.h"
#include "dp_font.h"
#include "dp_png.h"
#include "dp_ui_render.h"
#include <stdio.h>
#include <stdlib.h>

static int save_frame(dp_canvas_t *cv, dp_png_buf_t *png,
                      dp_ui_page_t page, dp_ui_theme_t theme,
                      const dp_telemetry_t *tel, const dp_car_img_t *car,
                      const char *path)
{
    const unsigned char *out = NULL;
    unsigned int out_len = 0;
    FILE *f;
    dp_ui_render_frame(cv, page, theme, tel, car);
    if (dp_png_encode_rgb(png, cv->px, cv->w, cv->h, &out, &out_len) != 0) {
        fprintf(stderr, "ERROR: PNG encode failed on %s\n", path);
        return -1;
    }
    f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "ERROR: cannot write %s\n", path);
        return -2;
    }
    fwrite(out, 1, out_len, f);
    fclose(f);
    printf("  OK  %s (%u KB)\n", path, out_len / 1024u);
    return 0;
}

int main(void)
{
    static const char *const kNames[DP_PAGE_COUNT] = {
        "preview/01_engine.png",
        "preview/02_track.png",
        "preview/03_drag.png",
        "preview/04_vehicle_x1_f49.png",
        "preview/05_carbon.png",
        "preview/06_curves.png",
        "preview/07_diagnostics_style.png"
    };
    dp_canvas_t cv;
    dp_car_img_t car;
    dp_telemetry_t tel;
    dp_png_buf_t png;
    int i;

    if (dp_font_load("assets/dp_font.bin") != 0) {
        fprintf(stderr, "ERROR: cannot load assets/dp_font.bin\n");
        return 1;
    }
    if (dp_car_load(&car, "assets/x1_f49_hero.rgba") != 0) {
        fprintf(stderr, "WARN: cannot load assets/x1_f49_hero.rgba\n");
    }

    cv.w = DP_UI_W;
    cv.h = DP_UI_H;
    cv.px = (uint32_t *)calloc((size_t)cv.w * (size_t)cv.h, sizeof(uint32_t));
    dp_png_init(&png);

    /* Populate realistic telemetry + full 90-point curve + 16-point G-force comet trail */
    dp_telemetry_init(&tel);
    tel.demo_mode = 1;
    for (i = 0; i < 95; ++i) {
        dp_telemetry_tick(&tel, (uint64_t)i * 500u, (double)i * 0.5);
    }

    for (i = 0; i < DP_PAGE_COUNT; ++i) {
        if (save_frame(&cv, &png, (dp_ui_page_t)i, DP_THEME_M_CYBER, &tel, &car, kNames[i]) != 0) {
            return 2;
        }
    }

    /* Extra 2 theme showcases: Classic BMW Night Amber + M4 CSL Crimson */
    if (save_frame(&cv, &png, DP_PAGE_ENGINE, DP_THEME_BMW_AMBER, &tel, &car,
                   "preview/08_theme_night_amber.png") != 0) {
        return 3;
    }
    if (save_frame(&cv, &png, DP_PAGE_TRACK, DP_THEME_M_CRIMSON, &tel, &car,
                   "preview/09_theme_csl_red.png") != 0) {
        return 4;
    }

    dp_png_free(&png);
    free(cv.px);
    dp_car_free(&car);
    dp_font_free();
    return 0;
}
