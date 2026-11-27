/*
 * numeric.h — численные алгоритмы: адаптивная выборка явных функций,
 * трассировка неявных кривых (marching squares с уточнением корней),
 * поиск пересечений с осями с точностью до соседних чисел double.
 */
#ifndef NUMERIC_H
#define NUMERIC_H

#include "expr/expr.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Pt {
    double x, y;
} Pt;

/* Набор ломаных в экранных координатах (пиксели, y вниз). */
typedef struct PolySet {
    Pt *pts;
    int n, cap;
    int *start; /* start[k] — индекс первой точки k-й ломаной */
    int ns, scap;
    int open;   /* текущая ломаная открыта */
    int oom;    /* была нехватка памяти */
} PolySet;

void ps_init(PolySet *ps);
void ps_free(PolySet *ps);
void ps_clear(PolySet *ps);
void ps_add(PolySet *ps, double x, double y);
void ps_break(PolySet *ps);
static inline int ps_len(const PolySet *ps, int k) { return (k + 1 < ps->ns ? ps->start[k + 1] : ps->n) - ps->start[k]; }

/* Видимая область: мировые координаты и размер в пикселях. */
typedef struct View {
    double xmin, xmax, ymin, ymax;
    int w, h;
} View;

static inline double view_kx(const View *v) { return v->w / (v->xmax - v->xmin); }
static inline double view_ky(const View *v) { return v->h / (v->ymax - v->ymin); }
static inline double view_sx(const View *v, double x) { return (x - v->xmin) * view_kx(v); }
static inline double view_sy(const View *v, double y) { return (v->ymax - y) * view_ky(v); }
static inline double view_wx(const View *v, double sx) { return v->xmin + sx / view_kx(v); }
static inline double view_wy(const View *v, double sy) { return v->ymax - sy / view_ky(v); }

typedef struct SampleStats {
    long evals;    /* число вычислений функции */
    long nonfinite; /* точек вне области определения на базовой сетке */
    long base;     /* точек базовой сетки */
    int breaks;    /* обнаруженных разрывов */
    int edges;     /* найденных границ области определения */
    int budget_hit; /* исчерпан бюджет вычислений (сильные осцилляции) */
} SampleStats;

/* Явная функция: swapped = 0 — y = f(x); swapped = 1 — x = f(y).
 * Возвращает 0 или -1 (нехватка памяти). */
int sample_explicit(const Program *f, int swapped, const View *v, PolySet *out, SampleStats *st);

/* Неявная кривая F(x, y) = 0. cell — размер ячейки сетки в пикселях. */
int trace_implicit(const Program *F, const View *v, double cell, PolySet *out, SampleStats *st);

/* ---- корни ---- */
typedef enum {
    RK_CROSS = 0, /* смена знака (простой корень) */
    RK_TOUCH,     /* касание (корень чётной кратности), подтверждён оценкой погрешности */
    RK_EXACT,     /* точный ноль в узле сетки */
    RK_EDGE,      /* ноль на границе области определения */
    RK_SEGMENT    /* функция тождественно равна 0 на отрезке [t, t2] */
} RootKind;

typedef struct Root {
    double t, t2;
    int kind;
} Root;

typedef struct RootSet {
    Root *r;
    int n, cap;
    int truncated; /* корней больше лимита */
} RootSet;

void rs_init(RootSet *rs);
void rs_free(RootSet *rs);

/* Все корни функции f на [a, b]. Переменная — слот var, второй слот = other.
 * df — производная по той же переменной (может быть NULL или константой NaN).
 * nsamp — плотность первичной сетки, maxroots — лимит. */
int find_roots(const Program *f, const Program *df, int var, double other, double a, double b, int nsamp,
               int maxroots, RootSet *out);

/* Пересечения двух функций одной переменной (слот 0): корни f − g на [a, b],
 * уточнённые до соседних double; разрывы разности отбрасываются. */
int find_crossings(const Program *f, const Program *g, double a, double b, int nsamp, int maxroots, RootSet *out);

/* Уточнение корня на отрезке со сменой знака (f(a)·f(b) < 0) до соседних
 * double: регула фальси (Иллинойс) + бисекция в порядковом пространстве.
 * Возвращает 1 — корень, 0 — разрыв (полюс/скачок). */
int refine_root(Evaluator *ev, int var, double other, double a, double fa, double b, double fb, double *root,
                double *froot);

/* Середина отрезка в порядковом пространстве double (≤ 64 шагов до соседей). */
double ord_mid(double a, double b);

#ifdef __cplusplus
}
#endif
#endif
