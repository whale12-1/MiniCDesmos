/*
 * scene.h — подготовка данных для отрисовки: принимает разобранный документ
 * (результат парсера), строит кривые, вычисляет пересечения с осями и
 * параметры координатной сетки. Не зависит от графической библиотеки.
 */
#ifndef SCENE_H
#define SCENE_H

#include <stdint.h>

#include "expr/document.h"
#include "numeric/numeric.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PLOT_MAX_ROOTS 500 /* лимит корней на одну ось для одного графика */

typedef struct GraphStyle {
    uint32_t color; /* 0xRRGGBB */
    float width;    /* толщина линии в логических пикселях */
    int visible;
} GraphStyle;

enum { AXIS_OX = 0, AXIS_OY = 1, AXIS_BOTH = 2 };

typedef struct Isect {
    double x, y;   /* точка (мировые координаты) */
    double x2, y2; /* конец отрезка совпадения (kind == RK_SEGMENT) */
    int axis;      /* AXIS_OX / AXIS_OY / AXIS_BOTH (начало координат) */
    int kind;      /* RootKind */
} Isect;

enum { EX_MIN = 0, EX_MAX = 1 };

/* экстремум явной функции (корень f′ со сменой знака) */
typedef struct Extremum {
    double x, y;
    int kind; /* EX_MIN / EX_MAX */
} Extremum;

/* пересечение двух графиков */
typedef struct Crossing {
    double x, y;
    int a, b; /* номера графиков (ordinal) */
} Crossing;

typedef struct Graph {
    const ExprLine *src; /* строка документа (принадлежит Scene.doc) */
    int ordinal;         /* номер графика по порядку (с 0) */
    GraphStyle style;
    PolySet curve; /* экранные координаты текущего вида */
    Isect *is;
    int nis, iscap;
    int truncated;
    SampleStats st;
    double ms;      /* время расчёта, мс */
    int calc_error; /* 1 — ошибка вычисления (память) */
    Extremum *ex;   /* экстремумы в видимой области (если Scene.show_extrema) */
    int nex;
    char warn[320]; /* предупреждения вычисления (UTF-8) */
} Graph;

typedef struct Ticks {
    double step;  /* шаг основных делений */
    double minor; /* шаг вспомогательных */
    double k0;    /* первое деление = k0 * step */
    int count;    /* число основных делений в области */
    int pnum, pden; /* деления кратны π: step = π·pnum/pden; 0 — обычные */
} Ticks;

typedef struct Scene {
    ExprDoc doc;
    Graph *g;
    int ng;
    View view;
    Ticks tx, ty;
    double ms_total;
    int computed;
    /* параметры расчёта (задаёт интерфейс) */
    int pi_ticks;     /* деления по x кратны π */
    int show_extrema; /* искать экстремумы и пересечения графиков */
    Crossing *cr;     /* пересечения графиков друг с другом */
    int ncr, crcap;
} Scene;

void scene_init(Scene *s);
void scene_free(Scene *s);
/* Забирает документ во владение, создаёт графики для строк-функций/уравнений.
 * Возвращает 0 или -1 (нехватка памяти: документ принят, графиков нет). */
int scene_set_doc(Scene *s, ExprDoc *doc);
/* Строит кривые, пересечения и сетку для области v (параллельно по графикам). */
int scene_compute(Scene *s, const View *v, double tick_px);
/* Деления сетки для области: tick_px — желаемое расстояние между основными. */
void ticks_make(double lo, double hi, double pixels, double tick_px, Ticks *t);
/* То же, но шаг кратен π (π/12, π/6, π/4, π/3, π/2, π, 2π, 5π, …) — для тригонометрии. */
void ticks_make_pi(double lo, double hi, double pixels, double tick_px, Ticks *t);

/* ---- состояние вида (центр и масштаб) ---- */
typedef struct ViewState {
    double cx, cy; /* центр области */
    double ux, uy; /* единиц на пиксель */
} ViewState;

void vs_default(ViewState *vs, int w, int h);
View vs_view(const ViewState *vs, int w, int h);
void vs_clamp(ViewState *vs);
/* масштаб относительно экранной точки (px, py); f > 1 — приближение */
void vs_zoom_at(ViewState *vs, int w, int h, double px, double py, double fx, double fy);
void vs_pan(ViewState *vs, double dpx, double dpy);
/* показать мировой прямоугольник */
void vs_fit(ViewState *vs, int w, int h, double x0, double y0, double x1, double y1);

/* ---- форматирование чисел (локаль-независимо, точка как разделитель) ---- */
void fmt_shortest(double v, char *buf, int cap);                /* кратчайшая запись, читаемая обратно без потерь */
void fmt_sig(double v, int sig, char *buf, int cap);            /* sig значащих цифр */
void fmt_tick(double v, const Ticks *t, double lo, double hi, char *buf, int cap); /* подпись деления */
void fmt_tick_pi(long long k, const Ticks *t, char *buf, int cap); /* k-е деление, кратное π (Ticks.pnum > 0) */

uint32_t palette_color(int i);

#ifdef __cplusplus
}
#endif
#endif
