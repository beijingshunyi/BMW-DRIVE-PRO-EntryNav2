/* dp_png.h — Fast in-memory zlib RGB PNG encoder (uses target libz.so.1). */
#ifndef DP_PNG_H
#define DP_PNG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    unsigned char *raw;
    size_t         raw_cap;
    unsigned char *png;
    size_t         png_cap;
} dp_png_buf_t;

void dp_png_init(dp_png_buf_t *b);
void dp_png_free(dp_png_buf_t *b);

/* Encodes 0xAARRGGBB canvas (w x h) to RGB PNG in memory (level 1 for 5 FPS speed).
 * Returns 0 on success and sets *out_ptr / *out_len. */
int dp_png_encode_rgb(dp_png_buf_t *b, const uint32_t *px, int w, int h,
                      const unsigned char **out_ptr, unsigned int *out_len);

#ifdef __cplusplus
}
#endif

#endif /* DP_PNG_H */
