/* GameMaker QOI ("fioq") on stdin -> raw RGBA on stdout. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    size_t cap = 1 << 24, n = 0, k;
    unsigned char *in = malloc(cap);
    while ((k = fread(in + n, 1, cap - n, stdin)) > 0) {
        n += k;
        if (n == cap) in = realloc(in, cap *= 2);
    }
    if (n < 12 || memcmp(in, "fioq", 4)) return 1;
    int w = in[4] | in[5] << 8, h = in[6] | in[7] << 8, run = 0;
    unsigned char *p = in + 12, *end = in + n, idx[64][4];
    unsigned char *out = malloc((size_t)w * h * 4), *o = out;
    int r = 0, g = 0, b = 0, a = 255;
    memset(idx, 0, sizeof idx);
#define SX(v, sh, bits) (((int)((v) >> (sh) & ((1 << (bits)) - 1)) ^ (1 << ((bits) - 1))) - (1 << ((bits) - 1)))
    for (long i = 0; i < (long)w * h; i++, o += 4) {
        if (run > 0) run--;
        else if (p < end) {
            int c = *p++;
            if ((c & 0xc0) == 0) { r = idx[c][0]; g = idx[c][1]; b = idx[c][2]; a = idx[c][3]; }
            else if ((c & 0xe0) == 0x40) run = c & 31;
            else if ((c & 0xe0) == 0x60) run = ((c & 31) << 8 | *p++) + 32;
            else if ((c & 0xc0) == 0x80) { r += SX(c, 4, 2); g += SX(c, 2, 2); b += SX(c, 0, 2); }
            else if ((c & 0xe0) == 0xc0) { c = c << 8 | *p++; r += SX(c, 8, 5); g += SX(c, 4, 4); b += SX(c, 0, 4); }
            else if ((c & 0xf0) == 0xe0) {
                c = c << 16 | p[0] << 8 | p[1]; p += 2;
                r += SX(c, 15, 5); g += SX(c, 10, 5); b += SX(c, 5, 5); a += SX(c, 0, 5);
            } else {
                if (c & 8) r = *p++;
                if (c & 4) g = *p++;
                if (c & 2) b = *p++;
                if (c & 1) a = *p++;
            }
            r &= 255; g &= 255; b &= 255; a &= 255;
            unsigned char *q = idx[(r ^ g ^ b ^ a) & 63];
            q[0] = r; q[1] = g; q[2] = b; q[3] = a;
        }
        o[0] = r; o[1] = g; o[2] = b; o[3] = a;
    }
    fwrite(out, 1, (size_t)w * h * 4, stdout);
    return 0;
}
