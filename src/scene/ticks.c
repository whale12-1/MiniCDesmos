#include "scene/scene.h"

#include <math.h>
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
