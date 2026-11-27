#include "scene/scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/par.h"

/* ===================== сцена ===================== */

void scene_init(Scene *s) { memset(s, 0, sizeof *s); }

static void free_graphs(Scene *s)
{
    int i;
    for (i = 0; i < s->ng; i++) {
        ps_free(&s->g[i].curve);
        free(s->g[i].is);
        free(s->g[i].ex);
    }
    free(s->g);
    s->g = NULL;
    s->ng = 0;
    free(s->cr);
    s->cr = NULL;
    s->ncr = s->crcap = 0;
}

void scene_free(Scene *s)
{
    free_graphs(s);
    expr_doc_free(&s->doc);
    memset(s, 0, sizeof *s);
}

#define MAX_EXTREMA 200

/* Экстремумы явной функции: корни f′ со сменой знака. Касание f′ нуля без смены
 * знака (x³ в нуле) — точка перегиба, не экстремум. */
static void find_extrema(Graph *g, const ExprLine *L, const View *v)
{
    int fx = L->kind == EL_FUNC_X, npx = fx ? v->w : v->h;
    double a = fx ? v->xmin : v->ymin, b = fx ? v->xmax : v->ymax;
    double vpx = fx ? (v->ymax - v->ymin) / v->h : (v->xmax - v->xmin) / v->w; /* единиц значения на пиксель */
    RootSet rs;
    Evaluator *ef, *ed;
    int i, cap = 0;
    g->nex = 0;
    if (!L->df || prog_is_const(L->df, NULL)) return; /* f′ — константа (или NaN): экстремумов нет */
    rs_init(&rs);
    ef = ev_new(L->f);
    ed = ev_new(L->df);
    if (ef && ed && find_roots(L->df, NULL, 0, 0.0, a, b, 2 * npx, MAX_EXTREMA, &rs) == 0) {
        double h = (b - a) / (8.0 * npx);
        for (i = 0; i < rs.n; i++) {
            double x = rs.r[i].t, dl, dr, y;
            if (rs.r[i].kind == RK_SEGMENT || rs.r[i].kind == RK_TOUCH) continue;
            dl = ev_eval(ed, x - h, 0);
            dr = ev_eval(ed, x + h, 0);
            if (!isfinite(dl) || !isfinite(dr) || (dl > 0) == (dr > 0) || dl == 0 || dr == 0) continue;
            y = ev_eval(ef, x, 0);
            if (!isfinite(y)) continue;
            {
                /* выраженность: на ±40 пикселей функция должна отойти от экстремума хотя бы на
                 * 1,5 пикселя — иначе это рябь почти постоянной функции, а не точка для глаза */
                double yl = ev_eval(ef, x - 320 * h, 0), yr = ev_eval(ef, x + 320 * h, 0); /* h = 1/8 пикселя: ±40 px */
                if (!(fabs(yl - y) > 1.5 * vpx || fabs(yr - y) > 1.5 * vpx)) continue;
            }
            if (g->nex == cap) {
                int nc = cap ? cap * 2 : 16;
                Extremum *ne = (Extremum *)realloc(g->ex, sizeof(Extremum) * (size_t)nc);
                if (!ne) break;
                g->ex = ne;
                cap = nc;
            }
            g->ex[g->nex].x = L->kind == EL_FUNC_X ? x : y;
            g->ex[g->nex].y = L->kind == EL_FUNC_X ? y : x;
            g->ex[g->nex].kind = dl > 0 ? EX_MAX : EX_MIN; /* у x(y) — экстремум по x */
            g->nex++;
        }
    }
    ev_free(ef);
    ev_free(ed);
    rs_free(&rs);
}

static void add_crossing(Scene *s, double x, double y, int a, int b)
{
    if (s->ncr == s->crcap) {
        int nc = s->crcap ? s->crcap * 2 : 16;
        Crossing *n = (Crossing *)realloc(s->cr, sizeof(Crossing) * (size_t)nc);
        if (!n) return;
        s->cr = n;
        s->crcap = nc;
    }
    s->cr[s->ncr].x = x;
    s->cr[s->ncr].y = y;
    s->cr[s->ncr].a = a;
    s->cr[s->ncr].b = b;
    s->ncr++;
}

/* Пересечения графиков одного вида (оба y(x) или оба x(y)) в видимой области */
static void find_all_crossings(Scene *s)
{
    int i, j, k;
    const View *v = &s->view;
    s->ncr = 0;
    for (i = 0; i < s->ng; i++)
        for (j = i + 1; j < s->ng; j++) {
            const Graph *gi = &s->g[i], *gj = &s->g[j];
            int kind = (int)gi->src->kind;
            RootSet rs;
            Evaluator *e;
            if (!gi->style.visible || !gj->style.visible || kind != (int)gj->src->kind) continue;
            if (kind != EL_FUNC_X && kind != EL_FUNC_Y) continue;
            rs_init(&rs);
            e = ev_new(gi->src->f);
            if (e && find_crossings(gi->src->f, gj->src->f, kind == EL_FUNC_X ? v->xmin : v->ymin,
                                    kind == EL_FUNC_X ? v->xmax : v->ymax, 2 * (kind == EL_FUNC_X ? v->w : v->h), 200,
                                    &rs) == 0)
                for (k = 0; k < rs.n; k++) {
                    double t = rs.r[k].t, val = ev_eval(e, t, 0);
                    if (!isfinite(val)) continue;
                    if (kind == EL_FUNC_X ? (val < v->ymin || val > v->ymax) : (val < v->xmin || val > v->xmax)) continue;
                    if (kind == EL_FUNC_X)
                        add_crossing(s, t, val, gi->ordinal, gj->ordinal);
                    else
                        add_crossing(s, val, t, gi->ordinal, gj->ordinal);
                }
            ev_free(e);
            rs_free(&rs);
        }
}

int scene_set_doc(Scene *s, ExprDoc *doc)
{
    int i, n = 0;
    free_graphs(s);
    expr_doc_free(&s->doc);
    s->doc = *doc;
    memset(doc, 0, sizeof *doc);
    s->computed = 0;
    for (i = 0; i < s->doc.count; i++) {
        int k = s->doc.lines[i].kind;
        if (k == EL_FUNC_X || k == EL_FUNC_Y || k == EL_IMPLICIT) n++;
    }
    if (n == 0) return 0;
    s->g = (Graph *)calloc((size_t)n, sizeof(Graph));
    if (!s->g) return -1; /* документ сохранён, графиков нет — ui сообщит об ошибке */
    for (i = 0; i < s->doc.count; i++) {
        const ExprLine *L = &s->doc.lines[i];
        if (L->kind == EL_FUNC_X || L->kind == EL_FUNC_Y || L->kind == EL_IMPLICIT) {
            Graph *g = &s->g[s->ng];
            g->src = L;
            g->ordinal = s->ng;
            g->style.color = palette_color(s->ng);
            g->style.width = 2.0f;
            g->style.visible = 1;
            ps_init(&g->curve);
            s->ng++;
        }
    }
    return 0;
}

static void add_isect(Graph *g, double x, double y, double x2, double y2, int axis, int kind)
{
    if (g->nis == g->iscap) {
        int nc = g->iscap ? g->iscap * 2 : 16;
        Isect *ni = (Isect *)realloc(g->is, sizeof(Isect) * (size_t)nc);
        if (!ni) {
            g->calc_error = 1;
            return;
        }
        g->is = ni;
        g->iscap = nc;
    }
    g->is[g->nis].x = x;
    g->is[g->nis].y = y;
    g->is[g->nis].x2 = x2;
    g->is[g->nis].y2 = y2;
    g->is[g->nis].axis = axis;
    g->is[g->nis].kind = kind;
    g->nis++;
}

static void warn_add(Graph *g, const char *msg)
{
    size_t n = strlen(g->warn);
    if (n + 3 + strlen(msg) >= sizeof g->warn) return;
    if (n) strcat(g->warn, "; ");
    strcat(g->warn, msg);
}

/* корни на оси: axis_var — какая координата меняется вдоль оси */
static void roots_on_axis(Graph *g, const Program *f, const Program *df, int var, double a, double b, int nsamp,
                          int axis)
{
    RootSet rs;
    int i;
    rs_init(&rs);
    if (find_roots(f, df, var, 0.0, a, b, nsamp, PLOT_MAX_ROOTS, &rs) < 0) {
        g->calc_error = 1;
        warn_add(g, "недостаточно памяти для поиска корней");
    }
    for (i = 0; i < rs.n; i++) {
        const Root *r = &rs.r[i];
        double t2 = r->kind == RK_SEGMENT ? r->t2 : r->t;
        if (axis == AXIS_OX)
            add_isect(g, r->t, 0.0, t2, 0.0, AXIS_OX, r->kind);
        else
            add_isect(g, 0.0, r->t, 0.0, t2, AXIS_OY, r->kind);
    }
    if (rs.truncated) {
        char msg[96];
        g->truncated = 1;
        snprintf(msg, sizeof msg, "слишком много пересечений с %s — показаны первые %d", axis == AXIS_OX ? "Ox" : "Oy",
                 PLOT_MAX_ROOTS);
        warn_add(g, msg);
    }
    rs_free(&rs);
}

/* значение в точке пересечения с другой осью (x=0 для y=f(x)) */
static void value_at_zero(Graph *g, const Program *f, int axis)
{
    Evaluator *e = ev_new(f);
    double v;
    if (!e) {
        g->calc_error = 1;
        return;
    }
    v = ev_eval(e, 0.0, 0.0);
    ev_free(e);
    if (!isfinite(v)) return;
    if (axis == AXIS_OY)
        add_isect(g, 0.0, v, 0.0, v, AXIS_OY, RK_EXACT);
    else
        add_isect(g, v, 0.0, v, 0.0, AXIS_OX, RK_EXACT);
}

/* начало координат, найденное на обеих осях, — одна точка */
static void merge_origin(Graph *g)
{
    int i, ox = -1, oy = -1;
    for (i = 0; i < g->nis; i++) {
        const Isect *p = &g->is[i];
        if (p->kind == RK_SEGMENT) continue;
        if (p->axis == AXIS_OX && p->x == 0) ox = i;
        if (p->axis == AXIS_OY && p->y == 0) oy = i;
    }
    if (ox >= 0 && oy >= 0) {
        g->is[ox].axis = AXIS_BOTH;
        g->is[ox].x = 0;
        g->is[ox].y = 0;
        memmove(&g->is[oy], &g->is[oy + 1], sizeof(Isect) * (size_t)(g->nis - oy - 1));
        g->nis--;
    }
}

typedef struct CJob {
    Scene *s;
    const View *v;
} CJob;

static void graph_job(void *ctx, int i)
{
    CJob *j = (CJob *)ctx;
    Graph *g = &j->s->g[i];
    const ExprLine *L = g->src;
    const View *v = j->v;
    double t0 = now_ms();
    int rc = 0;
    char buf[96];
    g->nis = 0;
    g->nex = 0;
    g->truncated = 0;
    g->calc_error = 0;
    g->warn[0] = 0;
    memset(&g->st, 0, sizeof g->st);
    ps_clear(&g->curve);
    if (!g->style.visible) {
        g->ms = 0;
        return;
    }
    switch (L->kind) {
    case EL_FUNC_X:
        rc = sample_explicit(L->f, 0, v, &g->curve, &g->st);
        value_at_zero(g, L->f, AXIS_OY);
        roots_on_axis(g, L->f, L->df, 0, v->xmin, v->xmax, 4 * v->w, AXIS_OX);
        if (j->s->show_extrema) find_extrema(g, L, v);
        break;
    case EL_FUNC_Y:
        rc = sample_explicit(L->f, 1, v, &g->curve, &g->st);
        value_at_zero(g, L->f, AXIS_OX);
        roots_on_axis(g, L->f, L->df, 0, v->ymin, v->ymax, 4 * v->h, AXIS_OY);
        if (j->s->show_extrema) find_extrema(g, L, v);
        break;
    case EL_IMPLICIT:
        rc = trace_implicit(L->f, v, 2.0, &g->curve, &g->st);
        roots_on_axis(g, L->f, L->df, 0, v->xmin, v->xmax, 4 * v->w, AXIS_OX);
        roots_on_axis(g, L->f, L->dfy, 1, v->ymin, v->ymax, 4 * v->h, AXIS_OY);
        break;
    default: break;
    }
    merge_origin(g);
    if (rc < 0) {
        g->calc_error = 1;
        warn_add(g, "недостаточно памяти для построения кривой");
    }
    if (L->kind != EL_IMPLICIT) {
        if (g->st.base > 0 && g->st.nonfinite == g->st.base)
            warn_add(g, "функция не определена в видимой области");
        if (g->st.budget_hit) warn_add(g, "сильные осцилляции — детализация ограничена");
        if (g->st.breaks > 0) {
            snprintf(buf, sizeof buf, "разрывов в видимой области: %d", g->st.breaks);
            warn_add(g, buf);
        }
    } else if (g->curve.n == 0) {
        warn_add(g, "кривая не проходит через видимую область");
    }
    g->ms = now_ms() - t0;
}

int scene_compute(Scene *s, const View *v, double tick_px)
{
    CJob j;
    double t0 = now_ms();
    s->view = *v;
    j.s = s;
    j.v = &s->view;
    if (s->ng > 0) par_for(s->ng, graph_job, &j);
    s->ncr = 0;
    if (s->show_extrema && s->ng > 1) find_all_crossings(s);
    if (s->pi_ticks)
        ticks_make_pi(v->xmin, v->xmax, v->w, tick_px, &s->tx);
    else
        ticks_make(v->xmin, v->xmax, v->w, tick_px, &s->tx);
    ticks_make(v->ymin, v->ymax, v->h, tick_px, &s->ty);
    s->ms_total = now_ms() - t0;
    s->computed = 1;
    return 0;
}
