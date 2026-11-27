#include "expr/expr_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ======================================================================
 *  Виртуальная машина
 * ====================================================================== */

#define EV_BLK 64

struct Evaluator {
    const Program *p;
    double *r;       /* скалярные регистры */
    double *rb;      /* пакетные регистры [nregs][EV_BLK] */
    double *er;      /* погрешности для режима оценки */
    long double *rl; /* регистры режима повышенной точности (создаются по требованию) */
};

static int g_simd_level;
static void simd_init(void);

Evaluator *ev_new(const Program *p)
{
    Evaluator *e;
    int i, k;
    if (!p) return NULL;
    if (__atomic_load_n(&g_simd_level, __ATOMIC_ACQUIRE) < 0) simd_init();
    e = (Evaluator *)calloc(1, sizeof *e);
    if (!e) return NULL;
    e->p = p;
    e->r = (double *)malloc(sizeof(double) * (size_t)p->nregs);
    e->rb = (double *)malloc(sizeof(double) * (size_t)p->nregs * EV_BLK);
    e->er = (double *)malloc(sizeof(double) * (size_t)p->nregs);
    if (!e->r || !e->rb || !e->er) {
        ev_free(e);
        return NULL;
    }
    memcpy(e->r, p->init, sizeof(double) * (size_t)p->nregs);
    for (i = 0; i < p->nregs; i++)
        for (k = 0; k < EV_BLK; k++) e->rb[(size_t)i * EV_BLK + k] = p->init[i];
    return e;
}

void ev_free(Evaluator *e)
{
    if (!e) return;
    free(e->r);
    free(e->rb);
    free(e->er);
    free(e->rl);
    free(e);
}

double ev_eval(Evaluator *e, double s0, double s1)
{
    double *r = e->r;
    const Ins *c = e->p->code, *end = c + e->p->ncode;
    r[0] = s0;
    r[1] = s1;
    for (; c < end; ++c) {
        double x = r[c->a], y = r[c->b], z = r[c->c], v;
        (void)y;
        (void)z;
        switch (c->op) {
#define X(n, s, ex, l) \
    case OP_##n: v = (ex); break;
            UNARY_OPS(X)
            BINARY_OPS(X)
            TERNARY_OPS(X)
#undef X
        default: v = NAN; break;
        }
        r[c->d] = v;
    }
    return r[e->p->result];
}

/* ---- векторные ядра на ассемблере (vm_x64.S) ----
 * Для операций, которые IEEE 754 округляет правильно (+ − × ÷ √) и для точных
 * побитовых (смена знака, модуль), пакет обрабатывается инструкциями AVX или SSE2;
 * результат бит-в-бит равен скалярному. Остальные операции — циклом на C. */
typedef void (*SimdBin)(double *d, const double *a, const double *b, int n);
typedef void (*SimdUn)(double *d, const double *a, int n);

#if defined(__x86_64__) && defined(__GNUC__)
#define HAVE_SIMD_ASM 1
int simd_cpu_has_avx(void);
void simd_add_avx(double *, const double *, const double *, int);
void simd_sub_avx(double *, const double *, const double *, int);
void simd_mul_avx(double *, const double *, const double *, int);
void simd_div_avx(double *, const double *, const double *, int);
void simd_add_sse(double *, const double *, const double *, int);
void simd_sub_sse(double *, const double *, const double *, int);
void simd_mul_sse(double *, const double *, const double *, int);
void simd_div_sse(double *, const double *, const double *, int);
void simd_sqr_avx(double *, const double *, int);
void simd_sqrt_avx(double *, const double *, int);
void simd_neg_avx(double *, const double *, int);
void simd_abs_avx(double *, const double *, int);
void simd_recip_avx(double *, const double *, int);
void simd_sqr_sse(double *, const double *, int);
void simd_sqrt_sse(double *, const double *, int);
#endif

static SimdBin g_simd_bin[OP_COUNT];
static SimdUn g_simd_un[OP_COUNT];
static int g_simd_level = -1; /* -1 — не определён, 0 — нет, 1 — SSE2, 2 — AVX */

static void simd_init(void)
{
    int lv = 0;
#ifdef HAVE_SIMD_ASM
    const char *off = getenv("GRAPHER_NO_SIMD"); /* для сравнения скорости и проверки бит-в-бит */
    if (!(off && off[0] && off[0] != '0')) {
        lv = simd_cpu_has_avx() ? 2 : 1;
        if (lv == 2) {
            g_simd_bin[OP_ADD] = simd_add_avx;
            g_simd_bin[OP_SUB] = simd_sub_avx;
            g_simd_bin[OP_MUL] = simd_mul_avx;
            g_simd_bin[OP_DIV] = simd_div_avx;
            g_simd_un[OP_SQR] = simd_sqr_avx;
            g_simd_un[OP_SQRT] = simd_sqrt_avx;
            g_simd_un[OP_NEG] = simd_neg_avx;
            g_simd_un[OP_ABS] = simd_abs_avx;
            g_simd_un[OP_RECIP] = simd_recip_avx;
        } else {
            g_simd_bin[OP_ADD] = simd_add_sse;
            g_simd_bin[OP_SUB] = simd_sub_sse;
            g_simd_bin[OP_MUL] = simd_mul_sse;
            g_simd_bin[OP_DIV] = simd_div_sse;
            g_simd_un[OP_SQR] = simd_sqr_sse;
            g_simd_un[OP_SQRT] = simd_sqrt_sse;
        }
    }
#endif
    /* таблицы заполнены до публикации уровня: другие потоки читают их только после */
    __atomic_store_n(&g_simd_level, lv, __ATOMIC_RELEASE);
}

const char *ev_simd_name(void)
{
    int lv = __atomic_load_n(&g_simd_level, __ATOMIC_ACQUIRE);
    if (lv < 0) {
        simd_init();
        lv = g_simd_level;
    }
    return lv == 2 ? "AVX" : (lv == 1 ? "SSE2" : "нет");
}

static void run_block(const Program *p, double *rb, int m)
{
    const Ins *c = p->code, *end = c + p->ncode;
    for (; c < end; ++c) {
        double *d = rb + (size_t)c->d * EV_BLK;
        const double *pa = rb + (size_t)c->a * EV_BLK;
        const double *pb = rb + (size_t)c->b * EV_BLK;
        int i;
        if (g_simd_un[c->op]) {
            g_simd_un[c->op](d, pa, m);
            continue;
        }
        if (g_simd_bin[c->op]) {
            g_simd_bin[c->op](d, pa, pb, m);
            continue;
        }
        switch (c->op) {
#define X(n, s, ex, l)                  \
    case OP_##n:                        \
        for (i = 0; i < m; i++) {       \
            double x = pa[i];           \
            d[i] = (ex);                \
        }                               \
        break;
            UNARY_OPS(X)
#undef X
#define X(n, s, ex, l)                  \
    case OP_##n:                        \
        for (i = 0; i < m; i++) {       \
            double x = pa[i], y = pb[i];\
            d[i] = (ex);                \
        }                               \
        break;
            BINARY_OPS(X)
#undef X
#define X(n, s, ex, l)                  \
    case OP_##n:                        \
        for (i = 0; i < m; i++) {       \
            double x = pa[i], y = pb[i];\
            double z = rb[(size_t)c->c * EV_BLK + i]; \
            d[i] = (ex);                \
        }                               \
        break;
            TERNARY_OPS(X)
#undef X
        default:
            for (i = 0; i < m; i++) d[i] = NAN;
            break;
        }
    }
}

void ev_eval_batch(Evaluator *e, int var, const double *t, double other, double *out, int n)
{
    const Program *p = e->p;
    double *rv = e->rb + (size_t)(var ? 1 : 0) * EV_BLK;
    double *ro = e->rb + (size_t)(var ? 0 : 1) * EV_BLK;
    const double *res = e->rb + (size_t)p->result * EV_BLK;
    int off, i;
    for (i = 0; i < EV_BLK; i++) ro[i] = other;
    for (off = 0; off < n; off += EV_BLK) {
        int m = n - off < EV_BLK ? n - off : EV_BLK;
        memcpy(rv, t + off, sizeof(double) * (size_t)m);
        run_block(p, e->rb, m);
        memcpy(out + off, res, sizeof(double) * (size_t)m);
    }
}

/* ---- режим повышенной точности (80-битный long double, 64 бита мантиссы) ----
 * Используется для финального выбора из двух соседних double при уточнении
 * корня: в double значения f на соседях часто равны по модулю после округления. */

long double ev_eval_ld(Evaluator *e, double s0, double s1)
{
    const Program *p = e->p;
    long double *r;
    int i;
    if (!e->rl) {
        e->rl = (long double *)malloc(sizeof(long double) * (size_t)p->nregs);
        if (!e->rl) return (long double)ev_eval(e, s0, s1);
        for (i = 0; i < p->nregs; i++) e->rl[i] = (long double)p->init[i];
    }
    r = e->rl;
    r[0] = s0;
    r[1] = s1;
    for (i = 0; i < p->ncode; i++) {
        const Ins *c = &p->code[i];
        long double x = r[c->a], y = r[c->b], z = r[c->c], v;
        (void)y;
        (void)z;
        switch (c->op) {
#define X(n, s, ex, l) case OP_##n: v = (l); break;
            UNARY_OPS(X)
            BINARY_OPS(X)
            TERNARY_OPS(X)
#undef X
        default: v = NAN; break;
        }
        r[c->d] = v;
    }
    return r[p->result];
}

/* ---- режим с оценкой погрешности (running error analysis) ---- */

#define U_ROUND 1.1102230246251565e-16 /* 2^-53 — единица округления */

static double ulp_of(double x)
{
    double ax = fabs(x);
    if (!isfinite(ax)) return 0;
    return nextafter(ax, INFINITY) - ax;
}

static double max_dev_un(int op, double a, double h, double r)
{
    double r1 = op_un(op, a + h), r2 = op_un(op, a - h), m;
    if (isfinite(r) && (!isfinite(r1) || !isfinite(r2))) return INFINITY;
    m = fabs(r1 - r);
    if (fabs(r2 - r) > m) m = fabs(r2 - r);
    return m;
}

static double max_dev_bin(int op, double a, double ha, double b, double hb, double r)
{
    double m = 0;
    int i;
    for (i = 0; i < 4; i++) {
        double x = a + ((i & 1) ? ha : -ha), y = b + ((i & 2) ? hb : -hb);
        double v = op_bin(op, x, y);
        if (isfinite(r) && !isfinite(v)) return INFINITY;
        if (fabs(v - r) > m) m = fabs(v - r);
    }
    return m;
}

double ev_eval_err(Evaluator *e, double s0, double e0, double s1, double e1, double *err)
{
    const Program *p = e->p;
    double *v = e->r, *er = e->er;
    int i;
    memcpy(v, p->init, sizeof(double) * (size_t)p->nregs);
    memcpy(er, p->cerr, sizeof(double) * (size_t)p->nregs);
    v[0] = s0;
    v[1] = s1;
    er[0] = fabs(e0);
    er[1] = fabs(e1);
    for (i = 0; i < p->ncode; i++) {
        const Ins *c = &p->code[i];
        double a = v[c->a], b = v[c->b], ea = er[c->a], eb = er[c->b], r, ee;
        if (op_is_unary(c->op))
            r = op_un(c->op, a);
        else if (op_is_ternary(c->op))
            r = op_tern(c->op, a, b, v[c->c]);
        else
            r = op_bin(c->op, a, b);
        if (op_is_ternary(c->op)) {
            /* показатель точен (рациональная константа) — варьируем основание */
            double z = v[c->c], h = ea > 0 ? (ea > ulp_of(a) ? ea : ulp_of(a)) : 0, m = 0;
            if (h > 0) {
                double r1 = op_tern(c->op, a + h, b, z), r2 = op_tern(c->op, a - h, b, z);
                if (isfinite(r) && (!isfinite(r1) || !isfinite(r2)))
                    m = INFINITY;
                else
                    m = fabs(r1 - r) > fabs(r2 - r) ? fabs(r1 - r) : fabs(r2 - r);
            }
            v[c->d] = r;
            er[c->d] = m + 2 * U_ROUND * fabs(r);
            continue;
        }
        switch (c->op) {
        case OP_ADD:
        case OP_SUB: ee = ea + eb + U_ROUND * fabs(r); break;
        case OP_MUL: ee = fabs(b) * ea + fabs(a) * eb + ea * eb + U_ROUND * fabs(r); break;
        case OP_DIV:
            ee = fabs(b) > eb ? (ea + fabs(r) * eb) / (fabs(b) - eb) + U_ROUND * fabs(r) : INFINITY;
            break;
        case OP_NEG:
        case OP_ABS: ee = ea; break;
        case OP_SQR: ee = 2 * fabs(a) * ea + ea * ea + U_ROUND * fabs(r); break;
        case OP_RECIP: ee = fabs(a) > ea ? fabs(r) * ea / (fabs(a) - ea) + U_ROUND * fabs(r) : INFINITY; break;
        default:
            if (op_is_unary(c->op)) {
                double h = ea > 0 ? (ea > ulp_of(a) ? ea : ulp_of(a)) : 0;
                ee = (h > 0 ? max_dev_un(c->op, a, h, r) : 0) + 2 * U_ROUND * fabs(r);
            } else {
                double ha = ea > 0 ? (ea > ulp_of(a) ? ea : ulp_of(a)) : 0;
                double hb = eb > 0 ? (eb > ulp_of(b) ? eb : ulp_of(b)) : 0;
                ee = ((ha > 0 || hb > 0) ? max_dev_bin(c->op, a, ha, b, hb, r) : 0) + 2 * U_ROUND * fabs(r);
            }
            break;
        }
        v[c->d] = r;
        er[c->d] = ee;
    }
    if (err) *err = er[p->result];
    {
        double res = v[p->result];
        /* восстановить скалярные регистры-константы для ev_eval */
        memcpy(v, p->init, sizeof(double) * (size_t)p->nregs);
        return res;
    }
}
