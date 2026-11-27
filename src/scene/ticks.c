#include "scene/scene.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- сетка ---- */

void ticks_make(double lo, double hi, double pixels, double tick_px, Ticks *t)
{
    double range = hi - lo, raw, p10, m, step;
    memset(t, 0, sizeof *t);
    if (!(range > 0) || !(pixels > 0)) {
        t->step = 1;
        t->minor = 0.2;
        return;
    }
    raw = range * tick_px / pixels;
    p10 = pow(10.0, floor(log10(raw)));
    m = raw / p10;
    if (m < 1.5) {
        step = p10;
        t->minor = step / 5;
    } else if (m < 3.5) {
        step = 2 * p10;
        t->minor = step / 4;
    } else if (m < 7.5) {
        step = 5 * p10;
        t->minor = step / 5;
    } else {
        step = 10 * p10;
        t->minor = step / 5;
    }
    t->step = step;
    t->k0 = ceil(lo / step);
    t->count = (int)(floor(hi / step) - t->k0 + 1);
    if (t->count < 0) t->count = 0;
    if (t->count > 10000) t->count = 10000;
}

static long long gcd_ll(long long a, long long b)
{
    if (a < 0) a = -a;
    while (b) {
        long long t = a % b;
        a = b;
        b = t;
    }
    return a;
}

void ticks_make_pi(double lo, double hi, double pixels, double tick_px, Ticks *t)
{
    /* шаги в долях π: дроби для мелкого масштаба, 1·2·5·10^k π — для крупного */
    static const int fr[][2] = {{1, 12}, {1, 6}, {1, 4}, {1, 3}, {1, 2}, {1, 1}, {2, 1}, {5, 1}};
    const double PI = 3.141592653589793;
    double range = hi - lo, raw;
    int i, num = 1, den = 1;
    memset(t, 0, sizeof *t);
    if (!(range > 0) || !(pixels > 0)) {
        ticks_make(lo, hi, pixels, tick_px, t);
        return;
    }
    raw = range * tick_px / pixels / PI; /* желаемый шаг в единицах π */
    if (raw < 1.0 / 24 || raw > 1e6) {  /* слишком мелко или крупно — обычные деления */
        ticks_make(lo, hi, pixels, tick_px, t);
        return;
    }
    if (raw <= 5) {
        for (i = 0; i < 8; i++) {
            num = fr[i][0];
            den = fr[i][1];
            if ((double)num / den >= raw * 0.75) break;
        }
    } else {
        double p10 = pow(10.0, floor(log10(raw)));
        double m = raw / p10;
        num = (int)((m < 1.5 ? 1 : m < 3.5 ? 2 : m < 7.5 ? 5 : 10) * p10);
        den = 1;
    }
    t->pnum = num;
    t->pden = den;
    t->step = PI * num / den;
    t->minor = t->step / (den == 1 && num % 2 == 0 ? 4 : 2);
    t->k0 = ceil(lo / t->step);
    t->count = (int)(floor(hi / t->step) - t->k0 + 1);
    if (t->count < 0) t->count = 0;
    if (t->count > 10000) t->count = 10000;
}

/* подпись k-го деления, кратного π: «π/2», «−3π/4», «2π» */
void fmt_tick_pi(long long k, const Ticks *t, char *buf, int cap)
{
    long long n = k * t->pnum, d = t->pden, g;
    const char *sign = n < 0 ? "−" : "";
    if (n == 0) {
        snprintf(buf, (size_t)cap, "0");
        return;
    }
    if (n < 0) n = -n;
    g = gcd_ll(n, d);
    n /= g;
    d /= g;
    if (d == 1 && n == 1)
        snprintf(buf, (size_t)cap, "%sπ", sign);
    else if (d == 1)
        snprintf(buf, (size_t)cap, "%s%lldπ", sign, n);
    else if (n == 1)
        snprintf(buf, (size_t)cap, "%sπ/%lld", sign, d);
    else
        snprintf(buf, (size_t)cap, "%s%lldπ/%lld", sign, n, d);
}
