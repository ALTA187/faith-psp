/* stdin: {u32 channels, u32 samples, s16 pcm[]}...  stdout: IMA ADPCM blocks (see conv_snd.py) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
static const short st[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,
253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,
5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static const signed char it[8] = {-1,-1,-1,-1,2,4,6,8};
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
int main(void)
{
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    unsigned hd[2];
    while (fread(hd, 4, 2, stdin) == 2) {
        unsigned ch = hd[0], n = hd[1];
        short *pcm = calloc((size_t)(n + 504) * ch, 2);
        if (fread(pcm, 2 * ch, n, stdin) != n) return 1;
        int idx[2] = {0, 0};
        for (unsigned b = 0; b < n; b += 504)
            for (unsigned c = 0; c < ch; c++) {
                unsigned char o[256];
                int pred = pcm[b * ch + c], ix = idx[c];
                o[0] = pred; o[1] = pred >> 8; o[2] = ix; o[3] = 0;
                for (int k = 0; k < 504; k++) {
                    int s = st[ix], d = pcm[(b + k) * ch + c] - pred, q = 0, v = s >> 3;
                    if (d < 0) { q = 8; d = -d; }
                    if (d >= s) { q |= 4; d -= s; v += s; }
                    if (d >= s >> 1) { q |= 2; d -= s >> 1; v += s >> 1; }
                    if (d >= s >> 2) { q |= 1; v += s >> 2; }
                    pred = clampi(q & 8 ? pred - v : pred + v, -32768, 32767);
                    ix = clampi(ix + it[q & 7], 0, 88);
                    if (k & 1) o[4 + k / 2] |= q << 4; else o[4 + k / 2] = q;
                }
                idx[c] = ix;
                fwrite(o, 1, 256, stdout);
            }
        free(pcm);
    }
    return 0;
}
