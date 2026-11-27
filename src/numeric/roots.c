#include "numeric/numeric_internal.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ===================== порядковое пространство double ===================== */

static int64_t d2o(double x)
{
    int64_t i;
    memcpy(&i, &x, 8);
    return i < 0 ? -(i & INT64_MAX) : i;
}

static double o2d(int64_t o)
{
    uint64_t u;
    double d;
    if (o < 0)
        u = (uint64_t)(-o) | 0x8000000000000000ULL;
    else
        u = (uint64_t)o;
    memcpy(&d, &u, 8);
    return d;
}

double ord_mid(double a, double b)
{
    int64_t oa, ob;
    uint64_t d;
    if (a > b) {
        double t = a;
        a = b;
        b = t;
    }
    oa = d2o(a);
    ob = d2o(b);
    d = (uint64_t)ob - (uint64_t)oa;
    return o2d(oa + (int64_t)(d / 2));
}

static uint64_t ord_dist(double a, double b)
{
    int64_t oa = d2o(a), ob = d2o(b);
    return oa <= ob ? (uint64_t)ob - (uint64_t)oa : (uint64_t)oa - (uint64_t)ob;
}

static double ulp_of(double x)
{
    double ax = fabs(x);
    if (!isfinite(ax)) return 0;
    return nextafter(ax, INFINITY) - ax;
}

static inline double ev1(Evaluator *ev, int var, double other, double t)
{
    return var == 0 ? ev_eval(ev, t, other) : ev_eval(ev, other, t);
}

/* ===================== уточнение корня ===================== */

/* В double у функции бывает несколько подряд идущих «точных нулей»
 * (exp(x)-2 = 0 и в 0.6931471805599453, и в ...454). Спуск по соседним
 * double с оценкой |f| в повышенной точности выбирает ближайший к истинному корню. */
/* f(c) = 0, но c ≠ 0 лишь из-за антипереполнения у кратного корня: x³ = 0 уже при
 * |x| < 1.7·10⁻¹⁰⁸. Если f = 0 и в нуле, и на промежуточных точках между c и 0
 * (по порядку double), это один отрезок нулей — корень ровно 0. */
static double snap_zero(Evaluator *ev, int var, double other, double c)
{
    int k;
    if (c == 0 || ev1(ev, var, other, 0.0) != 0) return c;
    for (k = 1; k <= 3; k++) {
        double m = ord_mid(0.0, c);
        if (k == 1) m = ord_mid(0.0, m);
        if (k == 3) m = ord_mid(m, c);
        if (ev1(ev, var, other, m) != 0) return c;
    }
    return 0.0;
}

static double polish_zero(Evaluator *ev, int var, double other, double c)
{
#if LDBL_MANT_DIG > 53
    long double fc;
    int k;
    c = snap_zero(ev, var, other, c);
    fc = fabsl(var == 0 ? ev_eval_ld(ev, c, other) : ev_eval_ld(ev, other, c));
    if (!isfinite(fc)) return c;
    for (k = 0; k < 64 && fc != 0; k++) {
        double l = nextafter(c, -INFINITY), r = nextafter(c, INFINITY);
        long double fl = fabsl(var == 0 ? ev_eval_ld(ev, l, other) : ev_eval_ld(ev, other, l));
        long double fr = fabsl(var == 0 ? ev_eval_ld(ev, r, other) : ev_eval_ld(ev, other, r));
        if (isfinite(fl) && fl < fc && !(fr < fl)) {
            c = l;
            fc = fl;
        } else if (isfinite(fr) && fr < fc) {
            c = r;
            fc = fr;
        } else {
            break;
        }
    }
#else
    c = snap_zero(ev, var, other, c);
#endif
    return c;
}

int refine_root(Evaluator *ev, int var, double other, double a, double fa, double b, double fb, double *root,
                double *froot)
{
    double wa, wb, fa0, fb0;
    int side = 0, k, force = 0, moved = 0;
    uint64_t h0 = UINT64_MAX, h1 = UINT64_MAX;
    if (a > b) {
        double t = a;
        a = b;
        b = t;
        t = fa;
        fa = fb;
        fb = t;
    }
    fa0 = fa;
    fb0 = fb;
    wa = fa;
    wb = fb;
    for (k = 0; k < 400; k++) {
        double c, fc;
        uint64_t ow;
        if (ord_dist(a, b) <= 1) break;
        c = NAN;
        if (!force) {
            double t = wa / (wa - wb);
            c = a + t * (b - a);
        }
        if (!(c > a && c < b)) c = ord_mid(a, b);
        if (!(c > a && c < b)) break;
        fc = ev1(ev, var, other, c);
        moved = 1;
        if (fc == 0) {
            *root = polish_zero(ev, var, other, c);
            *froot = 0;
            return 1;
        }
        if (!isfinite(fc)) { /* «дыра» внутри отрезка — не корень непрерывной функции */
            *root = c;
            *froot = fc;
            return 0;
        }
        if ((fc > 0) == (fb > 0)) {
            b = c;
            fb = fc;
            wb = fc;
            if (side == -1) wa *= 0.5; /* Иллинойс: против застревания одного конца */
            side = -1;
        } else {
            a = c;
            fa = fc;
            wa = fc;
            if (side == 1) wb *= 0.5;
            side = 1;
        }
        ow = ord_dist(a, b);
        force = (h1 != UINT64_MAX && ow > h1 / 2); /* ширина обязана вдвое сокращаться за 2 шага */
        h1 = h0;
        h0 = ow;
    }
    {
        /* выбор из двух соседних double: |f| сравнивается в повышенной точности,
         * т.к. в double оба значения часто совпадают по модулю после округления */
        int pick_a = fabs(fa) <= fabs(fb);
#if LDBL_MANT_DIG > 53
        if (ord_dist(a, b) <= 1) {
            long double la = var == 0 ? ev_eval_ld(ev, a, other) : ev_eval_ld(ev, other, a);
            long double lb = var == 0 ? ev_eval_ld(ev, b, other) : ev_eval_ld(ev, other, b);
            if (isfinite(la) && isfinite(lb) && (la > 0) != (lb > 0)) pick_a = fabsl(la) <= fabsl(lb);
        }
#endif
        if (pick_a) {
            *root = a;
            *froot = fa;
        } else {
            *root = b;
            *froot = fb;
        }
    }
    if (!moved) return 1;
    /* непрерывность: перепад на соседних double обязан стать много меньше исходного */
    return fabs(fa - fb) <= 0.5 * fabs(fa0 - fb0);
}

/* граница области определения: tf — конечное значение, tn — нет */
double find_edge(Evaluator *ev, int var, double other, double tf, double vf, double tn, double *vout,
                        long *evals)
{
    int k;
    for (k = 0; k < 100; k++) {
        double m = ord_mid(tf, tn), vm;
        if (m == tf || m == tn) break;
        vm = ev1(ev, var, other, m);
        if (evals) (*evals)++;
        if (isfinite(vm)) {
            tf = m;
            vf = vm;
        } else {
            tn = m;
        }
    }
    *vout = vf;
    return tf;
}

/* ===================== корни ===================== */

void rs_init(RootSet *rs) { memset(rs, 0, sizeof *rs); }
void rs_free(RootSet *rs)
{
    free(rs->r);
    memset(rs, 0, sizeof *rs);
}

static int rs_push(RootSet *rs, double t, double t2, int kind)
{
    if (rs->n == rs->cap) {
        int nc = rs->cap ? rs->cap * 2 : 32;
        Root *nr = (Root *)realloc(rs->r, sizeof(Root) * (size_t)nc);
        if (!nr) return -1;
        rs->r = nr;
        rs->cap = nc;
    }
    rs->r[rs->n].t = t;
    rs->r[rs->n].t2 = t2;
    rs->r[rs->n].kind = kind;
    rs->n++;
    return 0;
}

static int root_cmp(const void *a, const void *b)
{
    double x = ((const Root *)a)->t, y = ((const Root *)b)->t;
    return x < y ? -1 : (x > y ? 1 : 0);
}

/* |f(c)| не превосходит оценки погрешности: ноль неотличим от f(c) */
static int touch_ok(Evaluator *ef, int var, double other, double c)
{
    double d = 4 * ulp_of(c) + 4.9406564584124654e-324 * 4, err = 0, v;
    if (var == 0)
        v = ev_eval_err(ef, c, d, other, 0, &err);
    else
        v = ev_eval_err(ef, other, 0, c, d, &err);
    return isfinite(v) && fabs(v) <= err;
}

typedef struct PP {
    double t, f;
    int kind; /* 0 — узел сетки, 1 — критическая точка, 2 — граница области */
} PP;

/* минимизация |f| золотым сечением (для функций без производной) */
static double golden_min_abs(Evaluator *ef, int var, double other, double lo, double hi)
{
    const double g = 0.6180339887498949;
    double a = lo, b = hi, c = b - g * (b - a), d = a + g * (b - a);
    double fc = fabs(ev1(ef, var, other, c)), fd = fabs(ev1(ef, var, other, d));
    int k;
    for (k = 0; k < 120 && c < d; k++) {
        if (!(fc <= fd)) {
            a = c;
            c = d;
            fc = fd;
            d = a + g * (b - a);
            fd = fabs(ev1(ef, var, other, d));
        } else {
            b = d;
            d = c;
            fd = fc;
            c = b - g * (b - a);
            fc = fabs(ev1(ef, var, other, c));
        }
    }
    return fc <= fd ? c : d;
}

int find_roots(const Program *f, const Program *df, int var, double other, double a, double b, int nsamp,
               int maxroots, RootSet *out)
{
    Evaluator *ef = NULL, *ed = NULL;
    double *t = NULL, *fv = NULL, *gv = NULL, cv;
    char *inseg = NULL;
    int N = nsamp < 16 ? 16 : nsamp, i, has_df, ret = 0;
    out->n = 0;
    out->truncated = 0;
    if (!(a < b) || !isfinite(a) || !isfinite(b)) return 0;
    has_df = df != NULL && !(prog_is_const(df, &cv) && isnan(cv));
    ef = ev_new(f);
    ed = has_df ? ev_new(df) : NULL;
    t = (double *)malloc(sizeof(double) * (size_t)(N + 1));
    fv = (double *)malloc(sizeof(double) * (size_t)(N + 1));
    gv = (double *)malloc(sizeof(double) * (size_t)(N + 1));
    inseg = (char *)calloc((size_t)N + 1, 1);
    if (!ef || (has_df && !ed) || !t || !fv || !gv || !inseg) {
        ret = -1;
        goto done;
    }
    {
        double h = (b - a) / N;
        for (i = 0; i < N; i++) t[i] = a + (double)i * h;
        t[N] = b;
    }
    ev_eval_batch(ef, var, t, other, fv, N + 1);
    if (has_df) ev_eval_batch(ed, var, t, other, gv, N + 1);

    /* точные нули и отрезки тождественного нуля */
    for (i = 0; i <= N;) {
        if (fv[i] == 0) {
            int j = i, k;
            while (j + 1 <= N && fv[j + 1] == 0) j++;
            if (j - i >= 2) {
                /* уточнить концы отрезка нулей бисекцией по признаку f == 0 */
                double lo = t[i], hi = t[j];
                if (i > 0) {
                    double nz = t[i - 1];
                    int it;
                    for (it = 0; it < 100; it++) {
                        double m = ord_mid(nz, lo);
                        if (m == nz || m == lo) break;
                        if (ev1(ef, var, other, m) == 0) lo = m; else nz = m;
                    }
                }
                if (j < N) {
                    double nz = t[j + 1];
                    int it;
                    for (it = 0; it < 100; it++) {
                        double m = ord_mid(hi, nz);
                        if (m == nz || m == hi) break;
                        if (ev1(ef, var, other, m) == 0) hi = m; else nz = m;
                    }
                }
                if (rs_push(out, lo, hi, RK_SEGMENT) < 0) goto oom;
                for (k = i; k <= j; k++) inseg[k] = 1;
            } else {
                for (k = i; k <= j; k++)
                    if (rs_push(out, polish_zero(ef, var, other, t[k]), 0, RK_EXACT) < 0) goto oom;
            }
            i = j + 1;
        } else {
            i++;
        }
    }

    for (i = 0; i < N && out->n <= maxroots * 2; i++) {
        PP pp[4];
        int np = 0, k;
        double p = t[i], q = t[i + 1], fp = fv[i], fq = fv[i + 1];
        if (inseg[i] && inseg[i + 1]) continue;
        pp[np].t = p;
        pp[np].f = fp;
        pp[np].kind = 0;
        np++;
        /* граница области определения */
        if (isfinite(fp) != isfinite(fq)) {
            double ve, te = isfinite(fp) ? find_edge(ef, var, other, p, fp, q, &ve, NULL)
                                         : find_edge(ef, var, other, q, fq, p, &ve, NULL);
            if (te > p && te < q) {
                pp[np].t = te;
                pp[np].f = ve;
                pp[np].kind = 2;
                np++;
            }
        }
        /* критическая точка: смена знака производной */
        if (has_df && isfinite(gv[i]) && isfinite(gv[i + 1]) && gv[i] != 0 && gv[i + 1] != 0 &&
            (gv[i] > 0) != (gv[i + 1] > 0)) {
            double cc, gc;
            refine_root(ed, var, other, p, gv[i], q, gv[i + 1], &cc, &gc);
            if (cc > p && cc < q) {
                pp[np].t = cc;
                pp[np].f = ev1(ef, var, other, cc);
                pp[np].kind = 1;
                np++;
            }
        }
        pp[np].t = q;
        pp[np].f = fq;
        pp[np].kind = 0;
        np++;
        if (np == 4 && pp[1].t > pp[2].t) {
            PP tmp = pp[1];
            pp[1] = pp[2];
            pp[2] = tmp;
        }
        if (np == 4 && pp[1].t == pp[2].t) { /* совпали — оставить одну */
            pp[2] = pp[3];
            np = 3;
        }
        /* смены знака между соседними точками разбиения */
        for (k = 0; k + 1 < np; k++) {
            double fu = pp[k].f, fw = pp[k + 1].f, r, fr;
            if (!isfinite(fu) || !isfinite(fw) || fu == 0 || fw == 0) continue;
            if ((fu > 0) != (fw > 0)) {
                if (refine_root(ef, var, other, pp[k].t, fu, pp[k + 1].t, fw, &r, &fr))
                    if (rs_push(out, r, r, RK_CROSS) < 0) goto oom;
            }
        }
        /* внутренние точки разбиения: точный ноль или касание */
        for (k = 1; k + 1 < np; k++) {
            double fc = pp[k].f, fl = pp[k - 1].f, fr = pp[k + 1].f;
            if (!isfinite(fc)) continue;
            if (fc == 0) {
                double z = pp[k].kind == 2 ? pp[k].t : polish_zero(ef, var, other, pp[k].t);
                if (rs_push(out, z, z, pp[k].kind == 2 ? RK_EDGE : RK_EXACT) < 0) goto oom;
                continue;
            }
            /* край области определения — корень, только если f к нему убывает по модулю:
             * у ln x на краю 4.9·10⁻³²⁴ значение −744 (оценка погрешности бесконечна,
             * т.к. шаг выходит из области), а у √(x² − 2) у √2 — 2·10⁻⁸ */
            if (pp[k].kind == 2) {
                double fn = isfinite(fl) ? fl : fr;
                if (!isfinite(fn) || !(fabs(fc) < 0.5 * fabs(fn))) continue;
            }
            /* касание: соседи того же знака (или вне области) и |f| в пределах погрешности */
            if ((!isfinite(fl) || fl == 0 || (fl > 0) == (fc > 0)) && (!isfinite(fr) || fr == 0 || (fr > 0) == (fc > 0)) &&
                touch_ok(ef, var, other, pp[k].t)) {
                if (rs_push(out, pp[k].t, pp[k].t, pp[k].kind == 2 ? RK_EDGE : RK_TOUCH) < 0) goto oom;
            }
        }
    }

    /* без производной: касания ищем как минимумы |f| */
    if (!has_df) {
        for (i = 1; i < N; i++) {
            double l = fv[i - 1], c0 = fv[i], r = fv[i + 1];
            if (!isfinite(l) || !isfinite(c0) || !isfinite(r) || c0 == 0) continue;
            if ((l > 0) != (c0 > 0) || (r > 0) != (c0 > 0)) continue;
            if (fabs(c0) <= fabs(l) && fabs(c0) <= fabs(r)) {
                double m = golden_min_abs(ef, var, other, t[i - 1], t[i + 1]);
                if (touch_ok(ef, var, other, m))
                    if (rs_push(out, m, m, RK_TOUCH) < 0) goto oom;
            }
        }
    }

    /* сортировка и удаление дублей */
    if (out->n > 1) {
        int w = 0;
        qsort(out->r, (size_t)out->n, sizeof(Root), root_cmp);
        for (i = 0; i < out->n; i++) {
            Root *r = &out->r[i];
            if (w > 0) {
                Root *pr = &out->r[w - 1];
                double tol = 4 * (ulp_of(pr->t) > ulp_of(r->t) ? ulp_of(pr->t) : ulp_of(r->t));
                if (pr->kind == RK_SEGMENT && r->t >= pr->t && r->t <= pr->t2) continue;
                if (r->kind != RK_SEGMENT && pr->kind != RK_SEGMENT && fabs(r->t - pr->t) <= tol) {
                    if (r->kind == RK_EXACT || r->kind == RK_EDGE) *pr = *r; /* точный приоритетнее */
                    continue;
                }
            }
            out->r[w++] = *r;
        }
        out->n = w;
    }
    if (out->n > maxroots) {
        out->n = maxroots;
        out->truncated = 1;
    }
    goto done;
oom:
    ret = -1;
done:
    ev_free(ef);
    ev_free(ed);
    free(t);
    free(fv);
    free(gv);
    free(inseg);
    return ret;
}

/* ===================== пересечения двух функций ===================== */

/* h(t) = f(t) − g(t) в double и в long double (для выбора из двух соседей) */
static double hdiff(Evaluator *ef, Evaluator *eg, double t) { return ev_eval(ef, t, 0.0) - ev_eval(eg, t, 0.0); }
static long double hdiff_ld(Evaluator *ef, Evaluator *eg, double t)
{
    return ev_eval_ld(ef, t, 0.0) - ev_eval_ld(eg, t, 0.0);
}

int find_crossings(const Program *f, const Program *g, double a, double b, int nsamp, int maxroots, RootSet *out)
{
    Evaluator *ef = NULL, *eg = NULL;
    double *t = NULL, *fv = NULL, *gv = NULL;
    int N = nsamp < 16 ? 16 : nsamp, i, ret = 0;
    out->n = 0;
    out->truncated = 0;
    if (!(a < b) || !isfinite(a) || !isfinite(b)) return 0;
    ef = ev_new(f);
    eg = ev_new(g);
    t = (double *)malloc(sizeof(double) * (size_t)(N + 1));
    fv = (double *)malloc(sizeof(double) * (size_t)(N + 1));
    gv = (double *)malloc(sizeof(double) * (size_t)(N + 1));
    if (!ef || !eg || !t || !fv || !gv) {
        ret = -1;
        goto done;
    }
    for (i = 0; i < N; i++) t[i] = a + (double)i * ((b - a) / N);
    t[N] = b;
    ev_eval_batch(ef, 0, t, 0.0, fv, N + 1);
    ev_eval_batch(eg, 0, t, 0.0, gv, N + 1);
    for (i = 0; i <= N; i++) {
        double sc = fabs(fv[i]) + fabs(gv[i]);
        fv[i] -= gv[i]; /* fv = h = f − g */
        /* gv — порог значимости: разность меньше 64·ε·(|f| + |g|) неотличима от шума
         * округления (совпадающие функции, например (x−1)²(x+2) и x³ − 3x + 2) */
        gv[i] = 64 * DBL_EPSILON * sc;
    }
    for (i = 0; i < N && out->n < maxroots; i++) {
        double p = t[i], q = t[i + 1], hp = fv[i], hq = fv[i + 1];
        if (!isfinite(hp) || !isfinite(hq)) continue;
        if (fabs(hp) <= gv[i] || fabs(hq) <= gv[i + 1]) continue;
        if (hp == 0) {
            if (rs_push(out, p, p, RK_EXACT) < 0) goto oom;
            continue;
        }
        if ((hp > 0) != (hq > 0) && hq != 0) {
            /* бисекция в порядковом пространстве double до соседей */
            double lo = p, hi = q, hlo = hp, hhi = hq, h0 = fabs(hp - hq);
            int k;
            for (k = 0; k < 80 && ord_dist(lo, hi) > 1; k++) {
                double m = ord_mid(lo, hi), hm = hdiff(ef, eg, m);
                if (!isfinite(hm)) break;
                if (hm == 0) {
                    lo = hi = m;
                    hlo = hhi = 0;
                    break;
                }
                if ((hm > 0) == (hlo > 0)) {
                    lo = m;
                    hlo = hm;
                } else {
                    hi = m;
                    hhi = hm;
                }
            }
            /* разрыв (1/x против 0): перепад на соседях не сжимается */
            if (lo != hi && !(fabs(hlo - hhi) <= 0.5 * h0)) continue;
            {
                double r = lo;
                if (lo != hi) {
                    long double la = fabsl(hdiff_ld(ef, eg, lo)), lb = fabsl(hdiff_ld(ef, eg, hi));
                    r = (isfinite(la) && isfinite(lb)) ? (la <= lb ? lo : hi) : (fabs(hlo) <= fabs(hhi) ? lo : hi);
                }
                if (rs_push(out, r, r, RK_CROSS) < 0) goto oom;
            }
        }
    }
    if (out->n >= maxroots) out->truncated = 1;
    goto done;
oom:
    ret = -1;
done:
    ev_free(ef);
    ev_free(eg);
    free(t);
    free(fv);
    free(gv);
    return ret;
}
