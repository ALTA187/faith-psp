/* Full-screen colour effects (the game's shaders), done in place on the finished frame. */
#include "gm.h"

static u8 sat(int v) { return v > 255 ? 255 : v < 0 ? 0 : v; }

void post_run(u32 *fb, int stride, int kind, const u32 *lut, int sh)
{
    static u8 half[256], up[256], inv[256], red[1024]; static int ready;
    if (!ready) {
        for (int i = 0; i < 256; i++) { half[i] = i * 5 / 8; up[i] = sat(i * 5 / 4); inv[i] = sat(191 - i); }
        ready = 1;
    }
    (void)red;
    for (int y = 0; y < SCR_H; y++, fb += stride) {
        u32 *p = fb;
        switch (kind) {
        case POST_LUM:
            for (int x = 0; x < SCR_W; x++) { u32 c = p[x]; p[x] = c & 0xffffff ? lut[(c & 255) + (c >> 8 & 255) + (c >> 16 & 255)] : 0xff000000; }
            break;
        case POST_INVERT:
            for (int x = 0; x < SCR_W; x++) { u32 c = p[x]; p[x] = 0xff000000 | inv[c >> 16 & 255] << 16 | inv[c >> 8 & 255] << 8 | inv[c & 255]; }
            break;
        case POST_CHROMA:              /* red channel added again, sh pixels to the right */
            for (int x = SCR_W - 1; x >= 0; x--) {
                u32 c = p[x], r = half[c & 255] + (x >= sh ? half[p[x - sh] & 255] : 0);
                p[x] = 0xff000000 | up[c >> 16 & 255] << 16 | up[c >> 8 & 255] << 8 | (r > 255 ? 255 : r);
            }
            break;
        case POST_SPLIT:               /* red channel moved by sh pixels */
            if (sh > 0) for (int x = SCR_W - 1; x >= 0; x--) p[x] = (p[x] & 0xffffff00) | (x >= sh ? p[x - sh] & 255 : 0);
            else for (int x = 0; x < SCR_W; x++) p[x] = (p[x] & 0xffffff00) | (x - sh < SCR_W ? p[x - sh] & 255 : 0);
            break;
        case POST_BLACK:
            for (int x = 0; x < SCR_W; x++) p[x] = 0xff000000;
            break;
        }
    }
}
