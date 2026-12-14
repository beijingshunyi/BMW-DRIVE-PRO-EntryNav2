/* dp_font.h — Compact NDF2 anti-aliased UTF-8 font renderer for BMW DRIVE PRO V1.0 */
#ifndef DP_FONT_H
#define DP_FONT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int w;
    int h;
    uint32_t *px; /* 0xAARRGGBB */
} dp_canvas_t;

int  dp_font_load(const char *path);
void dp_font_free(void);
int  dp_font_is_loaded(void);

int  dp_text_width(const char *utf8, int px_size, int bold);
/* align: 0 = left, 1 = center, 2 = right */
void dp_text_draw(dp_canvas_t *cv, int x, int y, const char *utf8, int px_size,
                  uint32_t rgb, int alpha, int align, int bold);

#ifdef __cplusplus
}
#endif

#endif /* DP_FONT_H */
