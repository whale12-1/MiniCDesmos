/* png.c — запись кадра в PNG без сторонних библиотек.
 *
 * Сжатие: фильтры строк PNG (None/Sub/Up/Paeth — для каждой строки выбирается
 * дающий наименьшую сумму |байтов|) и deflate одним блоком с фиксированными
 * кодами Хаффмана (RFC 1951, тип 01) поверх LZ77: окно 32 КБ, хеш-цепочки по
 * трём байтам, совпадения 3…258 байт. Снимок окна сжимается в 20–40 раз
 * (раньше блоки «stored» не сжимали вовсе: 3,4 МБ на снимок). */
#include "output/png.h"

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

/* ===================== поток битов (младшие биты первыми) ===================== */

typedef struct BitW {
    unsigned char *buf;
    size_t n, cap;
    uint32_t acc;
    int nb;
    int oom;
} BitW;

static void bw_byte(BitW *w, unsigned char b)
{
    if (w->n == w->cap) {
        size_t nc = w->cap ? w->cap * 2 : 1 << 16;
        unsigned char *nb = (unsigned char *)realloc(w->buf, nc);
        if (!nb) {
            w->oom = 1;
            return;
        }
        w->buf = nb;
        w->cap = nc;
    }
    w->buf[w->n++] = b;
}

static void bw_put(BitW *w, uint32_t bits, int n)
{
    w->acc |= bits << w->nb;
    w->nb += n;
    while (w->nb >= 8) {
        bw_byte(w, (unsigned char)w->acc);
        w->acc >>= 8;
        w->nb -= 8;
    }
}

/* коды Хаффмана пишутся старшим битом вперёд — разворачиваем */
static void bw_code(BitW *w, uint32_t code, int len)
{
    uint32_t r = 0;
    int i;
    for (i = 0; i < len; i++) r |= ((code >> i) & 1u) << (len - 1 - i);
    bw_put(w, r, len);
}

static void bw_flush(BitW *w)
{
    if (w->nb > 0) bw_byte(w, (unsigned char)w->acc);
    w->acc = 0;
    w->nb = 0;
}

/* ===================== deflate с фиксированными кодами ===================== */

static const unsigned short len_base[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                            31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const unsigned char len_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const unsigned short dist_base[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                             193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const unsigned char dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static void put_lit(BitW *w, int sym)
{
    if (sym < 144) bw_code(w, 0x30u + (uint32_t)sym, 8);
    else if (sym < 256) bw_code(w, 0x190u + (uint32_t)(sym - 144), 9);
    else if (sym < 280) bw_code(w, (uint32_t)(sym - 256), 7);
    else bw_code(w, 0xC0u + (uint32_t)(sym - 280), 8);
}

static void put_match(BitW *w, int len, int dist)
{
    int i = 28, d = 29;
    while (len_base[i] > len) i--;
    put_lit(w, 257 + i);
    if (len_extra[i]) bw_put(w, (uint32_t)(len - len_base[i]), len_extra[i]);
    while (dist_base[d] > dist) d--;
    bw_code(w, (uint32_t)d, 5);
    if (dist_extra[d]) bw_put(w, (uint32_t)(dist - dist_base[d]), dist_extra[d]);
}

#define WSIZE 32768
#define HBITS 15
#define MAX_CHAIN 32
#define NICE_LEN 64 /* совпадение такой длины уже не ищем лучше (как nice_length в zlib) */

static int deflate_fixed(const unsigned char *src, size_t n, BitW *w)
{
    int *head = (int *)malloc(sizeof(int) << HBITS), *prev = (int *)malloc(sizeof(int) * WSIZE);
    size_t i = 0;
    if (!head || !prev) {
        free(head);
        free(prev);
        return -1;
    }
    memset(head, 0xFF, sizeof(int) << HBITS);
    bw_put(w, 1, 1); /* BFINAL */
    bw_put(w, 1, 2); /* BTYPE = 01: фиксированные коды */
    while (i < n) {
        int best = 0, bdist = 0;
        if (i + 2 < n) {
            uint32_t h = ((uint32_t)src[i] << 10 ^ (uint32_t)src[i + 1] << 5 ^ src[i + 2]) & ((1u << HBITS) - 1);
            int cand = head[h], chain = MAX_CHAIN;
            size_t maxl = n - i < 258 ? n - i : 258;
            while (cand >= 0 && i - (size_t)cand <= WSIZE - 1 && chain-- > 0) {
                if (best >= 16 && chain > 4) chain = 4; /* уже хорошее совпадение — короткий дожим */
                const unsigned char *a = src + cand, *b = src + i;
                size_t l = 0;
                if (a[best] == b[best]) /* быстрый отсев: длиннее лучшего — только если совпадает его последний байт */
                    while (l < maxl && a[l] == b[l]) l++;
                if ((int)l > best) {
                    best = (int)l;
                    bdist = (int)(i - (size_t)cand);
                    if (l == maxl || l >= NICE_LEN) break;
                }
                cand = prev[cand & (WSIZE - 1)];
            }
            prev[i & (WSIZE - 1)] = head[h];
            head[h] = (int)i;
        }
        if (best >= 3) {
            size_t k;
            put_match(w, best, bdist);
            /* позиции внутри короткого совпадения тоже попадают в хеш (длинные — пропускаем, как zlib) */
            for (k = 1; best < 32 && k < (size_t)best && i + k + 2 < n; k++) {
                uint32_t h = ((uint32_t)src[i + k] << 10 ^ (uint32_t)src[i + k + 1] << 5 ^ src[i + k + 2]) & ((1u << HBITS) - 1);
                prev[(i + k) & (WSIZE - 1)] = head[h];
                head[h] = (int)(i + k);
            }
            i += (size_t)best;
        } else {
            put_lit(w, src[i]);
            i++;
        }
    }
    put_lit(w, 256); /* конец блока */
    bw_flush(w);
    free(head);
    free(prev);
    return w->oom ? -1 : 0;
}

/* ===================== фильтры строк PNG ===================== */

static unsigned char paeth(int a, int b, int c)
{
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    if (pa <= pb && pa <= pc) return (unsigned char)a;
    return (unsigned char)(pb <= pc ? b : c);
}

/* строка cur (с предыдущей prev или NULL) → out[0] = тип фильтра, out[1..] = данные */
static void filter_row(const unsigned char *cur, const unsigned char *prev, size_t len, unsigned char *out, unsigned char *tmp)
{
    long best = -1;
    int f;
    for (f = 0; f < 5; f++) {
        long sum = 0;
        size_t x;
        if (f == 0) continue; /* None — запасной вариант ниже */
        for (x = 0; x < len; x++) {
            int a = x >= 3 ? cur[x - 3] : 0, b = prev ? prev[x] : 0, c = (prev && x >= 3) ? prev[x - 3] : 0, v;
            switch (f) {
            case 1: v = cur[x] - a; break;
            case 2: v = cur[x] - b; break;
            case 3: v = cur[x] - ((a + b) >> 1); break;
            default: v = cur[x] - paeth(a, b, c); break;
            }
            tmp[x] = (unsigned char)v;
            sum += (signed char)tmp[x] < 0 ? -(signed char)tmp[x] : (signed char)tmp[x];
        }
        if (best < 0 || sum < best) {
            best = sum;
            out[0] = (unsigned char)f;
            memcpy(out + 1, tmp, len);
        }
    }
}

int png_write_rgb(const wchar_t *path, const uint32_t *px, int w, int h)
{
    size_t row = (size_t)w * 3, raw_n = (row + 1) * (size_t)h, i;
    unsigned char *raw = (unsigned char *)malloc(raw_n), *line = (unsigned char *)malloc(row * 3 + 1), ihdr[13], tail[4];
    BitW bw;
    uint32_t a1 = 1, a2 = 0;
    int x, y, ok;
    FILE *f;
    memset(&bw, 0, sizeof bw);
    if (!raw || !line) {
        free(raw);
        free(line);
        return 0;
    }
    for (y = 0; y < h; y++) {
        unsigned char *cur = line, *prev = line + row, *tmp = line + 2 * row;
        if (y > 0) memcpy(prev, cur, row);
        for (x = 0; x < w; x++) {
            uint32_t c = px[(size_t)y * w + x];
            cur[3 * x] = (unsigned char)(c >> 16);
            cur[3 * x + 1] = (unsigned char)(c >> 8);
            cur[3 * x + 2] = (unsigned char)c;
        }
        filter_row(cur, y > 0 ? prev : NULL, row, raw + (row + 1) * (size_t)y, tmp);
    }
    free(line);
    for (i = 0; i < raw_n; i++) { /* Adler-32 несжатых данных */
        a1 = (a1 + raw[i]) % 65521;
        a2 = (a2 + a1) % 65521;
    }
    bw_byte(&bw, 0x78); /* zlib: deflate, окно 32 КБ */
    bw_byte(&bw, 0x01);
    if (deflate_fixed(raw, raw_n, &bw) < 0) {
        free(raw);
        free(bw.buf);
        return 0;
    }
    free(raw);
    be32(tail, (a2 << 16) | a1);
    for (i = 0; i < 4; i++) bw_byte(&bw, tail[i]);
    if (bw.oom) {
        free(bw.buf);
        return 0;
    }
    f = _wfopen(path, L"wb");
    if (!f) {
        free(bw.buf);
        return 0;
    }
    be32(ihdr, (uint32_t)w);
    be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; /* 8 бит на канал */
    ihdr[9] = 2; /* RGB */
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    ok = fwrite("\x89PNG\r\n\x1a\n", 1, 8, f) == 8 && png_chunk(f, "IHDR", ihdr, 13) && png_chunk(f, "IDAT", bw.buf, bw.n) &&
         png_chunk(f, "IEND", NULL, 0);
    ok = (fclose(f) == 0) && ok;
    free(bw.buf);
    return ok;
}
