#include "numeric/numeric_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "platform/par.h"

/* ===================== неявные кривые ===================== */

typedef struct ICtx {
    const Program *F;
    const View *v;
    double cell;
    int nx, ny;
    double *grid; /* [ny][nx] */
    double *xs;   /* мировые x узлов */
    double *ys;   /* мировые y узлов */
    double *hr;   /* экранный x пересечения на горизонтальном ребре (i,j)-(i+1,j) или NaN */
    double *vr;   /* экранный y пересечения на вертикальном ребре (i,j)-(i,j+1) или NaN */
    int chunks;
    long evals;
} ICtx;

/* уточнение пересечений на рёбрах сетки (параллельно по полосам строк) */
static void edge_job(void *ctx, int chunk)
{
    ICtx *c = (ICtx *)ctx;
    const View *v = c->v;
    int nx = c->nx, ny = c->ny, i, j;
    int r0 = (int)((long long)ny * chunk / c->chunks), r1 = (int)((long long)ny * (chunk + 1) / c->chunks);
    double kx = view_kx(v), ky = view_ky(v);
    Evaluator *ev = ev_new(c->F);
    for (j = r0; j < r1; j++) {
        for (i = 0; i < nx; i++) {
            size_t id = (size_t)j * nx + i;
            int k;
            c->hr[id] = NAN;
            c->vr[id] = NAN;
            if (!ev) continue;
            for (k = 0; k < 2; k++) {
                int i2 = k == 0 ? i + 1 : i, j2 = k == 0 ? j : j + 1, ok;
                double fa, fb, r, fr;
                if (i2 >= nx || j2 >= ny) continue;
                fa = c->grid[(size_t)j * nx + i];
                fb = c->grid[(size_t)j2 * nx + i2];
                if (!isfinite(fa) || !isfinite(fb) || (fa > 0) == (fb > 0)) continue;
                if (k == 0) { /* горизонтальное ребро: y фиксирован */
                    if (fa == 0) {
                        r = c->xs[i];
                        ok = 1;
                    } else if (fb == 0) {
                        r = c->xs[i2];
                        ok = 1;
                    } else {
                        ok = refine_root(ev, 0, c->ys[j], c->xs[i], fa, c->xs[i2], fb, &r, &fr);
                    }
                    if (ok) c->hr[id] = (r - v->xmin) * kx; /* иначе полюс, а не корень */
                } else { /* вертикальное ребро: x фиксирован */
                    if (fa == 0) {
                        r = c->ys[j];
                        ok = 1;
                    } else if (fb == 0) {
                        r = c->ys[j2];
                        ok = 1;
                    } else {
                        ok = refine_root(ev, 1, c->xs[i], c->ys[j], fa, c->ys[j2], fb, &r, &fr);
                    }
                    if (ok) c->vr[id] = (v->ymax - r) * ky;
                }
            }
        }
    }
    ev_free(ev);
}

static void grid_job(void *ctx, int chunk)
{
    ICtx *c = (ICtx *)ctx;
    int r0 = (int)((long long)c->ny * chunk / c->chunks), r1 = (int)((long long)c->ny * (chunk + 1) / c->chunks), j;
    Evaluator *ev = ev_new(c->F);
    if (!ev) {
        for (j = r0; j < r1; j++) {
            int i;
            for (i = 0; i < c->nx; i++) c->grid[(size_t)j * c->nx + i] = NAN;
        }
        return;
    }
    for (j = r0; j < r1; j++) ev_eval_batch(ev, 0, c->xs, c->ys[j], c->grid + (size_t)j * c->nx, c->nx);
    ev_free(ev);
}

/* точка пересечения на ребре; -1 — нет */
typedef struct IPt {
    double x, y; /* экранные */
    int adj[2];
    int visited;
} IPt;

int trace_implicit(const Program *F, const View *v, double cell, PolySet *out, SampleStats *st)
{
    ICtx c;
    SampleStats dummy;
    int nx, ny, i, j, npts = 0, pcap = 0, ret = 0;
    int *hx = NULL, *vy = NULL;
    IPt *pts = NULL;
    Evaluator *ev = NULL;
    double kx = view_kx(v), ky = view_ky(v);
    if (!st) st = &dummy;
    memset(st, 0, sizeof *st);
    ps_clear(out);
    if (v->w <= 0 || v->h <= 0) return 0;
    if (cell < 1) cell = 1;
    nx = (int)ceil(v->w / cell) + 3;
    ny = (int)ceil(v->h / cell) + 3;
    memset(&c, 0, sizeof c);
    c.F = F;
    c.v = v;
    c.cell = cell;
    c.nx = nx;
    c.ny = ny;
    c.grid = (double *)malloc(sizeof(double) * (size_t)nx * (size_t)ny);
    c.xs = (double *)malloc(sizeof(double) * (size_t)nx);
    c.ys = (double *)malloc(sizeof(double) * (size_t)ny);
    hx = (int *)malloc(sizeof(int) * (size_t)nx * (size_t)ny);
    vy = (int *)malloc(sizeof(int) * (size_t)nx * (size_t)ny);
    c.hr = (double *)malloc(sizeof(double) * (size_t)nx * (size_t)ny);
    c.vr = (double *)malloc(sizeof(double) * (size_t)nx * (size_t)ny);
    ev = ev_new(F);
    if (!c.grid || !c.xs || !c.ys || !hx || !vy || !c.hr || !c.vr || !ev) {
        ret = -1;
        goto done;
    }
    for (i = 0; i < nx; i++) c.xs[i] = v->xmin + ((i - 1) * cell) / kx;
    for (j = 0; j < ny; j++) c.ys[j] = v->ymax - ((j - 1) * cell) / ky;
    c.chunks = par_threads() * 4;
    if (c.chunks > ny) c.chunks = ny;
    par_for(c.chunks, grid_job, &c);
    st->evals += (long)nx * ny;
    st->base = (long)nx * ny;

#define G(ii, jj) c.grid[(size_t)(jj) * nx + (ii)]
#define POS(val) ((val) > 0)

    /* пересечения на рёбрах с уточнением до соседних double — параллельно */
    par_for(c.chunks, edge_job, &c);
    for (j = 0; j < ny; j++) {
        for (i = 0; i < nx; i++) {
            int k;
            hx[(size_t)j * nx + i] = -1;
            vy[(size_t)j * nx + i] = -1;
            for (k = 0; k < 2; k++) {
                double sx, sy, rv = k == 0 ? c.hr[(size_t)j * nx + i] : c.vr[(size_t)j * nx + i];
                if (rv != rv) continue; /* NaN — пересечения нет */
                if (k == 0) {
                    sx = rv;
                    sy = (j - 1) * cell;
                } else {
                    sx = (i - 1) * cell;
                    sy = rv;
                }
                if (npts == pcap) {
                    int ncap = pcap ? pcap * 2 : 1024;
                    IPt *np = (IPt *)realloc(pts, sizeof(IPt) * (size_t)ncap);
                    if (!np) {
                        ret = -1;
                        goto done;
                    }
                    pts = np;
                    pcap = ncap;
                }
                pts[npts].x = sx;
                pts[npts].y = sy;
                pts[npts].adj[0] = pts[npts].adj[1] = -1;
                pts[npts].visited = 0;
                if (k == 0)
                    hx[(size_t)j * nx + i] = npts;
                else
                    vy[(size_t)j * nx + i] = npts;
                npts++;
            }
        }
    }

    /* marching squares: углы 0=TL 1=TR 2=BR 3=BL; рёбра 0=верх 1=право 2=низ 3=лево */
    for (j = 0; j + 1 < ny; j++) {
        for (i = 0; i + 1 < nx; i++) {
            double f0 = G(i, j), f1 = G(i + 1, j), f2 = G(i + 1, j + 1), f3 = G(i, j + 1);
            int cs, e[4], segs[4], ns = 0, s;
            if (!isfinite(f0) || !isfinite(f1) || !isfinite(f2) || !isfinite(f3)) continue;
            cs = POS(f0) | (POS(f1) << 1) | (POS(f2) << 2) | (POS(f3) << 3);
            if (cs == 0 || cs == 15) continue;
            e[0] = hx[(size_t)j * nx + i];
            e[1] = vy[(size_t)j * nx + i + 1];
            e[2] = hx[(size_t)(j + 1) * nx + i];
            e[3] = vy[(size_t)j * nx + i];
            switch (cs) {
            case 1: case 14: segs[0] = 3; segs[1] = 0; ns = 1; break;
            case 2: case 13: segs[0] = 0; segs[1] = 1; ns = 1; break;
            case 3: case 12: segs[0] = 3; segs[1] = 1; ns = 1; break;
            case 4: case 11: segs[0] = 1; segs[1] = 2; ns = 1; break;
            case 6: case 9: segs[0] = 0; segs[1] = 2; ns = 1; break;
            case 7: case 8: segs[0] = 3; segs[1] = 2; ns = 1; break;
            case 5:
            case 10: { /* седло: решает значение в центре ячейки */
                double cx = 0.5 * (c.xs[i] + c.xs[i + 1]), cy = 0.5 * (c.ys[j] + c.ys[j + 1]);
                double fc = ev_eval(ev, cx, cy);
                int cpos = POS(fc);
                st->evals++;
                /* отсекаем «углы» вокруг TR и BL (рёбра 0-1, 2-3) или вокруг TL и BR (3-0, 1-2):
                 * cs=5 (TL,BR > 0): центр > 0 — положительные углы связаны, отсекаются TR/BL;
                 * cs=10 (TR,BL > 0): центр > 0 — отсекаются отрицательные TL/BR. */
                if ((cs == 5 && cpos) || (cs == 10 && !cpos)) {
                    segs[0] = 0; segs[1] = 1; segs[2] = 2; segs[3] = 3;
                } else {
                    segs[0] = 3; segs[1] = 0; segs[2] = 1; segs[3] = 2;
                }
                ns = 2;
                break;
            }
            default: break;
            }
            for (s = 0; s < ns; s++) {
                int p = e[segs[2 * s]], q = e[segs[2 * s + 1]];
                if (p < 0 || q < 0 || p == q) continue;
                if (pts[p].adj[0] < 0)
                    pts[p].adj[0] = q;
                else if (pts[p].adj[1] < 0)
                    pts[p].adj[1] = q;
                if (pts[q].adj[0] < 0)
                    pts[q].adj[0] = p;
                else if (pts[q].adj[1] < 0)
                    pts[q].adj[1] = p;
            }
        }
    }
#undef G
#undef POS

    /* сборка ломаных: сначала открытые (концы степени 1), затем циклы */
    {
        int pass;
        for (pass = 0; pass < 2; pass++) {
            for (i = 0; i < npts; i++) {
                int deg = (pts[i].adj[0] >= 0) + (pts[i].adj[1] >= 0), prev, cur;
                if (pts[i].visited || deg == 0) continue;
                if (pass == 0 && deg != 1) continue;
                prev = -1;
                cur = i;
                ps_break(out);
                while (cur >= 0 && !pts[cur].visited) {
                    int nxt;
                    pts[cur].visited = 1;
                    ps_add(out, pts[cur].x, pts[cur].y);
                    nxt = pts[cur].adj[0] != prev ? pts[cur].adj[0] : pts[cur].adj[1];
                    if (nxt == prev && pts[cur].adj[0] == pts[cur].adj[1]) nxt = -1;
                    prev = cur;
                    cur = nxt;
                }
                if (pass == 1 && cur == i) ps_add(out, pts[i].x, pts[i].y); /* замкнуть цикл */
                ps_break(out);
            }
        }
    }
    if (out->oom) ret = -1;
done:
    free(c.grid);
    free(c.xs);
    free(c.ys);
    free(c.hr);
    free(c.vr);
    free(hx);
    free(vy);
    free(pts);
    ev_free(ev);
    return ret;
}
