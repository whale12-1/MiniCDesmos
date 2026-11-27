#include "scene/scene.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const uint32_t g_palette[] = {0x2563EB, 0xDC2626, 0x16A34A, 0x9333EA, 0xEA580C,
                                     0x0891B2, 0xDB2777, 0x65A30D, 0xB45309, 0x475569};

uint32_t palette_color(int i)
{
    int n = (int)(sizeof g_palette / sizeof g_palette[0]);
    if (i < 0) i = 0;
    return g_palette[i % n];
}
/* ===================== числа ===================== */

static void prettify_exp(char *s)
{
    char *e = strchr(s, 'e'), *p, tail[16];
    int neg = 0;
    if (!e) return;
    p = e + 1;
    if (*p == '+' || *p == '-') {
        neg = *p == '-';
        p++;
    }
    while (*p == '0' && p[1]) p++;
    snprintf(tail, sizeof tail, "%s%s", neg ? "-" : "", p);
    strcpy(e + 1, tail);
}

static int special(double v, char *buf, int cap)
{
    if (v != v) {
        snprintf(buf, (size_t)cap, "NaN");
        return 1;
    }
    if (isinf(v)) {
        snprintf(buf, (size_t)cap, v > 0 ? "inf" : "-inf");
        return 1;
    }
    if (v == 0) {
        snprintf(buf, (size_t)cap, "0");
        return 1;
    }
    return 0;
}

void fmt_shortest(double v, char *buf, int cap)
{
    char tmp[64];
    int p, e10;
    if (special(v, buf, cap)) return;
    /* минимальное число значащих цифр, при котором запись читается обратно в то же число */
    for (p = 1; p <= 17; p++) {
        snprintf(tmp, sizeof tmp, "%.*e", p - 1, v);
        if (strtod(tmp, NULL) == v) break;
    }
    if (p > 17) p = 17;
    e10 = atoi(strchr(tmp, 'e') + 1);
    if (e10 >= -5 && e10 < 16) {
        /* обычная запись с теми же значащими цифрами */
        int dec = p - 1 - e10;
        snprintf(tmp, sizeof tmp, "%.*f", dec > 0 ? dec : 0, v);
    } else {
        prettify_exp(tmp);
    }
    snprintf(buf, (size_t)cap, "%s", tmp);
}

void fmt_sig(double v, int sig, char *buf, int cap)
{
    char tmp[64];
    if (special(v, buf, cap)) return;
    snprintf(tmp, sizeof tmp, "%.*g", sig, v);
    prettify_exp(tmp);
    if (strcmp(tmp, "-0") == 0) strcpy(tmp, "0");
    snprintf(buf, (size_t)cap, "%s", tmp);
}

void fmt_tick(double v, const Ticks *t, double lo, double hi, char *buf, int cap)
{
    double amax = fabs(lo) > fabs(hi) ? fabs(lo) : fabs(hi);
    int ls = (int)floor(log10(t->step) + 1e-9);
    char tmp[64];
    if (t->pnum > 0) { /* деления кратны π */
        fmt_tick_pi(llround(v / t->step), t, buf, cap);
        return;
    }
    if (fabs(v) < t->step * 1e-6) {
        snprintf(buf, (size_t)cap, "0");
        return;
    }
    if (amax < 1e7 && amax >= 1e-4 && ls >= -12) {
        int d = ls < 0 ? -ls : 0;
        snprintf(tmp, sizeof tmp, "%.*f", d, v);
    } else {
        int p = (int)floor(log10(fabs(v))) - ls;
        if (p < 0) p = 0;
        if (p > 16) p = 16;
        snprintf(tmp, sizeof tmp, "%.*e", p, v);
        prettify_exp(tmp);
    }
    snprintf(buf, (size_t)cap, "%s", tmp);
}
