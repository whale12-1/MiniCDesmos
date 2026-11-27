/* raster.c — сглаживание по площади покрытия: coverage = clamp(R + ½ − d, 0, 1),
 * где d — расстояние от центра пикселя до отрезка. */
#include "output/raster.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

int cv_attach(Canvas *c, uint32_t *px, int w, int h, int stride)
{
    c->px = px;
    c->w = w;
    c->h = h;
    c->stride = stride;
    if (w > c->mw || h > c->mh || !c->mask) {
        int i;
        free(c->mask);
        free(c->rmin);
        free(c->rmax);
        c->mw = w;
        c->mh = h;
        c->mask = (uint8_t *)calloc((size_t)(w > 0 ? w : 1) * (size_t)(h > 0 ? h : 1), 1);
        c->rmin = (int *)malloc(sizeof(int) * (size_t)(h > 0 ? h : 1));
        c->rmax = (int *)malloc(sizeof(int) * (size_t)(h > 0 ? h : 1));
        if (!c->mask || !c->rmin || !c->rmax) {
            free(c->mask);
            free(c->rmin);
            free(c->rmax);
            c->mask = NULL;
            c->rmin = c->rmax = NULL;
            c->mw = c->mh = 0;
            return -1;
        }
        for (i = 0; i < h; i++) {
            c->rmin[i] = INT_MAX;
            c->rmax[i] = -1;
        }
    }
    c->ymin = INT_MAX;
    c->ymax = -1;
    return 0;
}

void cv_free(Canvas *c)
{
    free(c->mask);
    free(c->rmin);
    free(c->rmax);
    memset(c, 0, sizeof *c);
}

static inline uint32_t blend(uint32_t d, uint32_t s, int a /* 0..256 */)
{
    int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
    int sr = (s >> 16) & 255, sg = (s >> 8) & 255, sb = s & 255;
    dr += ((sr - dr) * a + 128) >> 8;
    dg += ((sg - dg) * a + 128) >> 8;
    db += ((sb - db) * a + 128) >> 8;
    return ((uint32_t)dr << 16) | ((uint32_t)dg << 8) | (uint32_t)db;
}

static inline int alpha256(double a)
{
    int v = (int)(a * 256.0 + 0.5);
    return v < 0 ? 0 : (v > 256 ? 256 : v);
}

void cv_clear(Canvas *c, uint32_t rgb)
{
    int y, x;
    for (y = 0; y < c->h; y++) {
        uint32_t *row = c->px + (size_t)y * c->stride;
        for (x = 0; x < c->w; x++) row[x] = rgb;
    }
}

void cv_fill_rect(Canvas *c, int x0, int y0, int x1, int y1, uint32_t rgb, double alpha)
{
    int a = alpha256(alpha), x, y;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->w) x1 = c->w;
    if (y1 > c->h) y1 = c->h;
    for (y = y0; y < y1; y++) {
        uint32_t *row = c->px + (size_t)y * c->stride;
        for (x = x0; x < x1; x++) row[x] = a >= 256 ? rgb : blend(row[x], rgb, a);
    }
}

void cv_vline(Canvas *c, int x, int y0, int y1, uint32_t rgb, double alpha)
{
    int a = alpha256(alpha), y;
    if (x < 0 || x >= c->w) return;
    if (y0 > y1) {
        int t = y0;
        y0 = y1;
        y1 = t;
    }
    if (y0 < 0) y0 = 0;
    if (y1 > c->h - 1) y1 = c->h - 1;
    for (y = y0; y <= y1; y++) {
        uint32_t *p = c->px + (size_t)y * c->stride + x;
        *p = a >= 256 ? rgb : blend(*p, rgb, a);
    }
}

void cv_hline(Canvas *c, int y, int x0, int x1, uint32_t rgb, double alpha)
{
    int a = alpha256(alpha), x;
    uint32_t *row;
    if (y < 0 || y >= c->h) return;
    if (x0 > x1) {
        int t = x0;
        x0 = x1;
        x1 = t;
    }
    if (x0 < 0) x0 = 0;
    if (x1 > c->w - 1) x1 = c->w - 1;
    row = c->px + (size_t)y * c->stride;
    for (x = x0; x <= x1; x++) row[x] = a >= 256 ? rgb : blend(row[x], rgb, a);
}

void cv_frame(Canvas *c, int x0, int y0, int x1, int y1, uint32_t rgb, double alpha)
{
    cv_hline(c, y0, x0, x1, rgb, alpha);
    cv_hline(c, y1, x0, x1, rgb, alpha);
    if (y1 - y0 > 1) {
        cv_vline(c, x0, y0 + 1, y1 - 1, rgb, alpha);
        cv_vline(c, x1, y0 + 1, y1 - 1, rgb, alpha);
    }
}

/* ---- маска покрытия ---- */

/* отсечение отрезка прямоугольником (Лианг — Барски) */
static int clip_seg(double *x0, double *y0, double *x1, double *y1, double xmin, double ymin, double xmax, double ymax)
{
    double t0 = 0, t1 = 1, dx = *x1 - *x0, dy = *y1 - *y0;
    double p[4], q[4];
    int i;
    p[0] = -dx;
    q[0] = *x0 - xmin;
    p[1] = dx;
    q[1] = xmax - *x0;
    p[2] = -dy;
    q[2] = *y0 - ymin;
    p[3] = dy;
    q[3] = ymax - *y0;
    for (i = 0; i < 4; i++) {
        if (p[i] == 0) {
            if (q[i] < 0) return 0;
        } else {
            double r = q[i] / p[i];
            if (p[i] < 0) {
                if (r > t1) return 0;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return 0;
                if (r < t1) t1 = r;
            }
        }
    }
    {
        double ax = *x0 + t0 * dx, ay = *y0 + t0 * dy, bx = *x0 + t1 * dx, by = *y0 + t1 * dy;
        *x0 = ax;
        *y0 = ay;
        *x1 = bx;
        *y1 = by;
    }
    return 1;
}

static void mask_seg(Canvas *c, double x0, double y0, double x1, double y1, double R, double scale)
{
    double Ro = R + 0.5, Ro2 = Ro * Ro, m = Ro + 2, dx, dy, L2, inv;
    int bx0, bx1, by0, by1, y;
    if (!clip_seg(&x0, &y0, &x1, &y1, -m, -m, c->w + m, c->h + m)) return;
    dx = x1 - x0;
    dy = y1 - y0;
    L2 = dx * dx + dy * dy;
    inv = L2 > 1e-18 ? 1.0 / L2 : 0.0;
    bx0 = (int)floor((x0 < x1 ? x0 : x1) - Ro);
    bx1 = (int)ceil((x0 > x1 ? x0 : x1) + Ro);
    by0 = (int)floor((y0 < y1 ? y0 : y1) - Ro);
    by1 = (int)ceil((y0 > y1 ? y0 : y1) + Ro);
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 > c->w - 1) bx1 = c->w - 1;
    if (by1 > c->h - 1) by1 = c->h - 1;
    if (bx0 > bx1 || by0 > by1) return;
    for (y = by0; y <= by1; y++) {
        double py = y + 0.5;
        int xa = bx0, xb = bx1, x;
        uint8_t *mrow = c->mask + (size_t)y * c->w;
        /* сужение по строке: точки отрезка с |y(t) − py| ≤ Ro */
        if (fabs(dy) > 1e-12) {
            double ta = (py - Ro - y0) / dy, tb = (py + Ro - y0) / dy, xr0, xr1;
            if (ta > tb) {
                double t = ta;
                ta = tb;
                tb = t;
            }
            if (ta < 0) ta = 0;
            if (tb > 1) tb = 1;
            if (ta <= tb) {
                double xa_ = x0 + ta * dx, xb_ = x0 + tb * dx;
                xr0 = (xa_ < xb_ ? xa_ : xb_) - Ro;
                xr1 = (xa_ > xb_ ? xa_ : xb_) + Ro;
                if (xr0 > xa) xa = (int)floor(xr0);
                if (xr1 < xb) xb = (int)ceil(xr1);
            }
        }
        if (xa > xb) continue;
        for (x = xa; x <= xb; x++) {
            double px = x + 0.5, ux = px - x0, uy = py - y0, t = (ux * dx + uy * dy) * inv, ex, ey, d2, cov;
            int mv;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            ex = ux - t * dx;
            ey = uy - t * dy;
            d2 = ex * ex + ey * ey;
            if (d2 >= Ro2) continue;
            cov = Ro - sqrt(d2);
            if (cov > 1) cov = 1;
            mv = (int)(cov * scale * 255.0 + 0.5);
            if (mv > mrow[x]) mrow[x] = (uint8_t)mv;
        }
        if (xa < c->rmin[y]) c->rmin[y] = xa;
        if (xb > c->rmax[y]) c->rmax[y] = xb;
        if (y < c->ymin) c->ymin = y;
        if (y > c->ymax) c->ymax = y;
    }
}

static void mask_flush(Canvas *c, uint32_t rgb, double alpha)
{
    int a = alpha256(alpha), y;
    if (c->ymax < 0) return;
    for (y = c->ymin; y <= c->ymax; y++) {
        int x, x0 = c->rmin[y], x1 = c->rmax[y];
        uint8_t *mrow;
        uint32_t *row;
        if (x0 > x1) continue;
        mrow = c->mask + (size_t)y * c->w;
        row = c->px + (size_t)y * c->stride;
        for (x = x0; x <= x1; x++) {
            int mv = mrow[x];
            if (mv) {
                int aa = ((mv + (mv >> 7)) * a) >> 8;
                row[x] = blend(row[x], rgb, aa);
                mrow[x] = 0;
            }
        }
        c->rmin[y] = INT_MAX;
        c->rmax[y] = -1;
    }
    c->ymin = INT_MAX;
    c->ymax = -1;
}

void cv_polyline(Canvas *c, const Pt *p, int n, double width, uint32_t rgb, double alpha)
{
    double R = width * 0.5, scale = 1.0;
    int i;
    if (!c->mask || n <= 0) return;
    if (width < 1.0) { /* тонкие линии — снижением непрозрачности */
        R = 0.5;
        scale = width > 0 ? width : 0;
    }
    if (n == 1) {
        mask_seg(c, p[0].x, p[0].y, p[0].x, p[0].y, R, scale);
    } else {
        for (i = 0; i + 1 < n; i++) {
            if (!isfinite(p[i].x) || !isfinite(p[i].y) || !isfinite(p[i + 1].x) || !isfinite(p[i + 1].y)) continue;
            mask_seg(c, p[i].x, p[i].y, p[i + 1].x, p[i + 1].y, R, scale);
        }
    }
    mask_flush(c, rgb, alpha);
}

void cv_line(Canvas *c, double x0, double y0, double x1, double y1, double width, uint32_t rgb, double alpha)
{
    Pt p[2];
    p[0].x = x0;
    p[0].y = y0;
    p[1].x = x1;
    p[1].y = y1;
    cv_polyline(c, p, 2, width, rgb, alpha);
}

void cv_disc(Canvas *c, double cx, double cy, double r, uint32_t rgb, double alpha)
{
    int x0 = (int)floor(cx - r - 1), x1 = (int)ceil(cx + r + 1), y0 = (int)floor(cy - r - 1),
        y1 = (int)ceil(cy + r + 1), x, y, a = alpha256(alpha);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->w - 1) x1 = c->w - 1;
    if (y1 > c->h - 1) y1 = c->h - 1;
    for (y = y0; y <= y1; y++) {
        uint32_t *row = c->px + (size_t)y * c->stride;
        for (x = x0; x <= x1; x++) {
            double d = hypot(x + 0.5 - cx, y + 0.5 - cy), cov = r + 0.5 - d;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            row[x] = blend(row[x], rgb, (int)(cov * a + 0.5));
        }
    }
}

void cv_ring(Canvas *c, double cx, double cy, double r, double width, uint32_t rgb, double alpha)
{
    double hw = width * 0.5;
    int x0 = (int)floor(cx - r - hw - 1), x1 = (int)ceil(cx + r + hw + 1), y0 = (int)floor(cy - r - hw - 1),
        y1 = (int)ceil(cy + r + hw + 1), x, y, a = alpha256(alpha);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->w - 1) x1 = c->w - 1;
    if (y1 > c->h - 1) y1 = c->h - 1;
    for (y = y0; y <= y1; y++) {
        uint32_t *row = c->px + (size_t)y * c->stride;
        for (x = x0; x <= x1; x++) {
            double d = fabs(hypot(x + 0.5 - cx, y + 0.5 - cy) - r), cov = hw + 0.5 - d;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            row[x] = blend(row[x], rgb, (int)(cov * a + 0.5));
        }
    }
}

/* ---- скруглённые прямоугольники: знаковое расстояние (SDF) до контура ----
 * d < 0 внутри, d > 0 снаружи; покрытие пикселя = clamp(½ − d, 0, 1). */
static double sdf_round_rect(double px, double py, double cx, double cy, double hw, double hh, double r)
{
    double qx = fabs(px - cx) - (hw - r), qy = fabs(py - cy) - (hh - r);
    double ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
    return sqrt(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

void cv_round_rect(Canvas *c, double x0, double y0, double x1, double y1, double r, uint32_t rgb, double alpha)
{
    double cx = 0.5 * (x0 + x1), cy = 0.5 * (y0 + y1), hw = 0.5 * (x1 - x0), hh = 0.5 * (y1 - y0);
    int X0 = (int)floor(x0) - 1, X1 = (int)ceil(x1) + 1, Y0 = (int)floor(y0) - 1, Y1 = (int)ceil(y1) + 1, x, y;
    if (r > hw) r = hw;
    if (r > hh) r = hh;
    if (X0 < 0) X0 = 0;
    if (Y0 < 0) Y0 = 0;
    if (X1 > c->w) X1 = c->w;
    if (Y1 > c->h) Y1 = c->h;
    for (y = Y0; y < Y1; y++) {
        uint32_t *row = c->px + (size_t)y * c->stride;
        for (x = X0; x < X1; x++) {
            double d = sdf_round_rect(x + 0.5, y + 0.5, cx, cy, hw, hh, r), cov = 0.5 - d;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            row[x] = blend(row[x], rgb, alpha256(cov * alpha));
        }
    }
}

void cv_round_frame(Canvas *c, double x0, double y0, double x1, double y1, double r, double width, uint32_t rgb,
                    double alpha)
{
    double cx = 0.5 * (x0 + x1), cy = 0.5 * (y0 + y1), hw = 0.5 * (x1 - x0), hh = 0.5 * (y1 - y0), hwid = 0.5 * width;
    int X0 = (int)floor(x0) - 2, X1 = (int)ceil(x1) + 2, Y0 = (int)floor(y0) - 2, Y1 = (int)ceil(y1) + 2, x, y;
    if (r > hw) r = hw;
    if (r > hh) r = hh;
    if (X0 < 0) X0 = 0;
    if (Y0 < 0) Y0 = 0;
    if (X1 > c->w) X1 = c->w;
    if (Y1 > c->h) Y1 = c->h;
    for (y = Y0; y < Y1; y++) {
        uint32_t *row = c->px + (size_t)y * c->stride;
        for (x = X0; x < X1; x++) {
            double d = fabs(sdf_round_rect(x + 0.5, y + 0.5, cx, cy, hw, hh, r)), cov = hwid + 0.5 - d;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            row[x] = blend(row[x], rgb, alpha256(cov * alpha));
        }
    }
}

/* мягкая тень: непрозрачность спадает линейно на blur пикселей от контура */
void cv_shadow(Canvas *c, double x0, double y0, double x1, double y1, double r, double blur, uint32_t rgb, double alpha)
{
    double cx = 0.5 * (x0 + x1), cy = 0.5 * (y0 + y1), hw = 0.5 * (x1 - x0), hh = 0.5 * (y1 - y0);
    int X0 = (int)floor(x0 - blur), X1 = (int)ceil(x1 + blur), Y0 = (int)floor(y0 - blur), Y1 = (int)ceil(y1 + blur), x, y;
    if (X0 < 0) X0 = 0;
    if (Y0 < 0) Y0 = 0;
    if (X1 > c->w) X1 = c->w;
    if (Y1 > c->h) Y1 = c->h;
    for (y = Y0; y < Y1; y++) {
        uint32_t *row = c->px + (size_t)y * c->stride;
        for (x = X0; x < X1; x++) {
            double d = sdf_round_rect(x + 0.5, y + 0.5, cx, cy, hw, hh, r), k;
            if (d >= blur) continue;
            k = d <= 0 ? 1 : 1 - d / blur;
            row[x] = blend(row[x], rgb, alpha256(k * k * alpha));
        }
    }
}
