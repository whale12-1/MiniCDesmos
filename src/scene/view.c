#include "scene/scene.h"

#include <math.h>

/* ===================== вид ===================== */

void vs_default(ViewState *vs, int w, int h)
{
    double u = 20.0 / (w > 0 ? w : 800);
    (void)h;
    vs->cx = 0;
    vs->cy = 0;
    vs->ux = u;
    vs->uy = u;
}

View vs_view(const ViewState *vs, int w, int h)
{
    View v;
    v.w = w;
    v.h = h;
    v.xmin = vs->cx - 0.5 * w * vs->ux;
    v.xmax = vs->cx + 0.5 * w * vs->ux;
    v.ymin = vs->cy - 0.5 * h * vs->uy;
    v.ymax = vs->cy + 0.5 * h * vs->uy;
    return v;
}

static double clamp_unit(double u, double c)
{
    /* не меньше ~18 ulp на пиксель (иначе соседние пиксели неразличимы в double) */
    double lo = fabs(c) * 4e-15;
    if (lo < 1e-290) lo = 1e-290;
    if (!(u >= lo)) u = lo;
    if (u > 1e250) u = 1e250;
    return u;
}

void vs_clamp(ViewState *vs)
{
    if (!isfinite(vs->cx)) vs->cx = 0;
    if (!isfinite(vs->cy)) vs->cy = 0;
    if (vs->cx > 1e250) vs->cx = 1e250;
    if (vs->cx < -1e250) vs->cx = -1e250;
    if (vs->cy > 1e250) vs->cy = 1e250;
    if (vs->cy < -1e250) vs->cy = -1e250;
    vs->ux = clamp_unit(vs->ux, vs->cx);
    vs->uy = clamp_unit(vs->uy, vs->cy);
}

void vs_zoom_at(ViewState *vs, int w, int h, double px, double py, double fx, double fy)
{
    double wx = vs->cx + (px - 0.5 * w) * vs->ux;
    double wy = vs->cy - (py - 0.5 * h) * vs->uy;
    vs->ux /= fx;
    vs->uy /= fy;
    vs_clamp(vs);
    vs->cx = wx - (px - 0.5 * w) * vs->ux;
    vs->cy = wy + (py - 0.5 * h) * vs->uy;
    vs_clamp(vs);
}

void vs_pan(ViewState *vs, double dpx, double dpy)
{
    vs->cx -= dpx * vs->ux;
    vs->cy += dpy * vs->uy;
    vs_clamp(vs);
}

void vs_fit(ViewState *vs, int w, int h, double x0, double y0, double x1, double y1)
{
    if (w <= 0 || h <= 0) return;
    vs->cx = 0.5 * x0 + 0.5 * x1;
    vs->cy = 0.5 * y0 + 0.5 * y1;
    vs->ux = fabs(x1 - x0) / w;
    vs->uy = fabs(y1 - y0) / h;
    vs_clamp(vs);
}
