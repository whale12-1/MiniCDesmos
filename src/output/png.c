#include "output/png.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static uint32_t g_crc[256];

static uint32_t crc_upd(uint32_t c, const unsigned char *b, size_t n)
{
    size_t i;
    if (!g_crc[1]) {
        uint32_t k, j, v;
        for (k = 0; k < 256; k++) {
            v = k;
            for (j = 0; j < 8; j++) v = (v & 1) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            g_crc[k] = v;
        }
    }
    for (i = 0; i < n; i++) c = g_crc[(c ^ b[i]) & 255] ^ (c >> 8);
    return c;
}

static void be32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static int png_chunk(FILE *f, const char *type, const unsigned char *data, size_t n)
{
    unsigned char hdr[8], crc[4];
    uint32_t c;
    be32(hdr, (uint32_t)n);
    memcpy(hdr + 4, type, 4);
    c = crc_upd(0xFFFFFFFFu, hdr + 4, 4);
    c = crc_upd(c, data, n) ^ 0xFFFFFFFFu;
    be32(crc, c);
    return fwrite(hdr, 1, 8, f) == 8 && (n == 0 || fwrite(data, 1, n, f) == n) && fwrite(crc, 1, 4, f) == 4;
}

/* PNG без сжатия (deflate «stored»): достаточно для скриншотов, без зависимостей */
int png_write_rgb(const wchar_t *path, const uint32_t *px, int w, int h)
{
    size_t row = (size_t)w * 3 + 1, raw_n = row * (size_t)h, nblk = (raw_n + 65534) / 65535, z_n = 2 + raw_n + nblk * 5 + 4;
    unsigned char *z = (unsigned char *)malloc(z_n), ihdr[13], *p;
    uint32_t a1 = 1, a2 = 0;
    size_t i, done = 0;
    int x, y, ok;
    FILE *f;
    if (!z) return 0;
    p = z;
    *p++ = 0x78;
    *p++ = 0x01;
    {
        unsigned char *raw = (unsigned char *)malloc(raw_n);
        if (!raw) {
            free(z);
            return 0;
        }
        for (y = 0; y < h; y++) {
            unsigned char *r = raw + row * (size_t)y;
            r[0] = 0;
            for (x = 0; x < w; x++) {
                uint32_t c = px[(size_t)y * w + x];
                r[1 + 3 * x] = (unsigned char)(c >> 16);
                r[2 + 3 * x] = (unsigned char)(c >> 8);
                r[3 + 3 * x] = (unsigned char)c;
            }
        }
        for (i = 0; i < raw_n; i++) {
            a1 = (a1 + raw[i]) % 65521;
            a2 = (a2 + a1) % 65521;
        }
        while (done < raw_n) {
            size_t n = raw_n - done > 65535 ? 65535 : raw_n - done;
            *p++ = (unsigned char)(done + n == raw_n ? 1 : 0);
            *p++ = (unsigned char)(n & 255);
            *p++ = (unsigned char)(n >> 8);
            *p++ = (unsigned char)(~n & 255);
            *p++ = (unsigned char)((~n >> 8) & 255);
            memcpy(p, raw + done, n);
            p += n;
            done += n;
        }
        free(raw);
    }
    be32(p, (a2 << 16) | a1);
    p += 4;
    f = _wfopen(path, L"wb");
    if (!f) {
        free(z);
        return 0;
    }
    be32(ihdr, (uint32_t)w);
    be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8;
    ihdr[9] = 2;
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    ok = fwrite("\x89PNG\r\n\x1a\n", 1, 8, f) == 8 && png_chunk(f, "IHDR", ihdr, 13) &&
         png_chunk(f, "IDAT", z, (size_t)(p - z)) && png_chunk(f, "IEND", NULL, 0);
    ok = (fclose(f) == 0) && ok;
    free(z);
    return ok;
}
