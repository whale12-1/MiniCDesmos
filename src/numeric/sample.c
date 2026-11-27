#include "numeric/numeric_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ===================== выборка явной функции ===================== */

#define SAMPLE_TOL 0.1   /* пикс.: допустимое отклонение середины от хорды */
#define SMOOTH_MAXD 8    /* глубина уточнения гладкости (1/256 пикселя) */
#define SAMPLE_MAXD 44   /* глубина локализации разрывов */
#define TALL_PX 1.0
#define OFF_MARGIN 16.0
#define SCLAMP 1e7

typedef struct SCtx {
    Evaluator *ev;
    const View *v;
    int sw;
    double kx, ky, lim;
    PolySet *out;
    SampleStats *st;
    long budget;
} SCtx;

static inline double clampc(double s) { return s > SCLAMP ? SCLAMP : (s < -SCLAMP ? -SCLAMP : s); }

static inline void s_map(const SCtx *c, double t, double val, double *px, double *py)
{
    if (!c->sw) {
        *px = (t - c->v->xmin) * c->kx;
        *py = clampc((c->v->ymax - val) * c->ky);
    } else {
        *px = clampc((val - c->v->xmin) * c->kx);
        *py = (c->v->ymax - t) * c->ky;
    }
}

static inline double s_eval(SCtx *c, double t)
{
    c->st->evals++;
    return ev_eval(c->ev, t, 0.0);
}

static void s_emit(SCtx *c, double t, double val)
{
    double x, y;
    s_map(c, t, val, &x, &y);
    ps_add(c->out, x, y);
}

static void seg(SCtx *c, double ta, double va, double tb, double vb, int depth, double tall0)
{
    int fa = isfinite(va), fb = isfinite(vb);
    if (!fa && !fb) {
        ps_break(c->out);
        return;
    }
    if (fa && !fb) {
        double ve, te = find_edge(c->ev, 0, 0.0, ta, va, tb, &ve, &c->st->evals);
        c->st->edges++;
        if (te != ta) seg(c, ta, va, te, ve, depth + 1, 0);
        ps_break(c->out);
        return;
    }
    if (!fa && fb) {
        double ve, te = find_edge(c->ev, 0, 0.0, tb, vb, ta, &ve, &c->st->evals);
        c->st->edges++;
        ps_break(c->out);
        s_emit(c, te, ve);
        if (te != tb) seg(c, te, ve, tb, vb, depth + 1, 0);
        return;
    }
    {
        double ax, ay, bx, by, mx, my, sa, sb, sm, tm, vm, vy, dx, dy, L2, dev, h0, h1, hm;
        int tall, smooth_ok, jump_ok;
        s_map(c, ta, va, &ax, &ay);
        s_map(c, tb, vb, &bx, &by);
        sa = c->sw ? ax : ay;
        sb = c->sw ? bx : by;
        /* весь отрезок за краем экрана с одной стороны — уточнять незачем; крутой
         * участок там не соединяется (скачок floor за краем не даёт вертикали) */
        if ((sa < -OFF_MARGIN && sb < -OFF_MARGIN) || (sa > c->lim + OFF_MARGIN && sb > c->lim + OFF_MARGIN)) {
            if (fabs(sb - sa) > TALL_PX) {
                PolySet *ps = c->out;
                /* невидимый участок сворачивается в одну точку, а не в цепочку одноточечных ломаных */
                if (ps->open && ps->ns > 0 && ps_len(ps, ps->ns - 1) == 1) {
                    ps->pts[ps->n - 1].x = bx;
                    ps->pts[ps->n - 1].y = by;
                    return;
                }
                ps_break(ps);
            }
            ps_add(c->out, bx, by);
            return;
        }
        vy = fabs(sb - sa);
        tall = vy > TALL_PX;
        tm = 0.5 * ta + 0.5 * tb;
        if (!(tm > ta && tm < tb) || depth >= SAMPLE_MAXD || c->st->evals > c->budget) {
            /* разрешение исчерпано: большой неубывающий перепад — разрыв */
            if (tall && (tall0 <= 0 || vy > 0.5 * tall0) && c->st->evals <= c->budget) {
                c->st->breaks++;
                ps_break(c->out);
            }
            ps_add(c->out, bx, by);
            return;
        }
        vm = s_eval(c, tm);
        if (!isfinite(vm)) {
            seg(c, ta, va, tm, vm, depth + 1, tall0);
            seg(c, tm, vm, tb, vb, depth + 1, tall0);
            return;
        }
        s_map(c, tm, vm, &mx, &my);
        sm = c->sw ? mx : my;
        dx = bx - ax;
        dy = by - ay;
        L2 = dx * dx + dy * dy;
        dev = L2 > 1e-300 ? fabs((mx - ax) * dy - (my - ay) * dx) / sqrt(L2) : hypot(mx - ax, my - ay);
        h0 = fabs(sm - sa);
        h1 = fabs(sb - sm);
        hm = h0 > h1 ? h0 : h1;
        smooth_ok = dev <= SAMPLE_TOL || depth >= SMOOTH_MAXD;
        jump_ok = !tall || hm <= 0.8 * vy; /* у непрерывной функции перепад делится пополам */
        if ((smooth_ok && jump_ok) || c->st->evals > c->budget) {
            ps_add(c->out, mx, my);
            ps_add(c->out, bx, by);
            return;
        }
        if (tall && tall0 <= 0) tall0 = vy;
        seg(c, ta, va, tm, vm, depth + 1, tall0);
        seg(c, tm, vm, tb, vb, depth + 1, tall0);
    }
}

int sample_explicit(const Program *f, int swapped, const View *v, PolySet *out, SampleStats *st)
{
    SCtx c;
    SampleStats dummy;
    int npx = swapped ? v->h : v->w, N, i;
    double t0, dt, *ts, *vs;
    if (!st) st = &dummy;
    memset(st, 0, sizeof *st);
    ps_clear(out);
    if (npx <= 0) return 0;
    memset(&c, 0, sizeof c);
    c.ev = ev_new(f);
    if (!c.ev) return -1;
    c.v = v;
    c.sw = swapped;
    c.kx = view_kx(v);
    c.ky = view_ky(v);
    c.lim = swapped ? v->w : v->h;
    c.out = out;
    c.st = st;
    N = npx + 2; /* шаг 1 пиксель, по пикселю запаса с каждой стороны */
    c.budget = 300000L + 200L * npx;
    ts = (double *)malloc(sizeof(double) * (size_t)(N + 1));
    vs = (double *)malloc(sizeof(double) * (size_t)(N + 1));
    if (!ts || !vs) {
        free(ts);
        free(vs);
        ev_free(c.ev);
        return -1;
    }
    if (!swapped) {
        dt = (v->xmax - v->xmin) / v->w;
        t0 = v->xmin - dt;
        for (i = 0; i <= N; i++) ts[i] = t0 + (double)i * dt;
    } else {
        /* по y сверху вниз: t убывает, экранная координата растёт — порядок не важен,
         * но храним возрастающим для единообразия */
        dt = (v->ymax - v->ymin) / v->h;
        t0 = v->ymin - dt;
        for (i = 0; i <= N; i++) ts[i] = t0 + (double)i * dt;
    }
    ev_eval_batch(c.ev, 0, ts, 0.0, vs, N + 1);
    st->evals += N + 1;
    st->base = N + 1;
    for (i = 0; i <= N; i++)
        if (!isfinite(vs[i])) st->nonfinite++;
    if (isfinite(vs[0])) s_emit(&c, ts[0], vs[0]);
    for (i = 0; i < N; i++) seg(&c, ts[i], vs[i], ts[i + 1], vs[i + 1], 0, 0);
    ps_break(out);
    if (st->evals > c.budget) st->budget_hit = 1;
    free(ts);
    free(vs);
    ev_free(c.ev);
    return out->oom ? -1 : 0;
}
