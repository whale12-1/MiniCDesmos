#include "numeric/numeric_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ===================== PolySet ===================== */

void ps_init(PolySet *ps) { memset(ps, 0, sizeof *ps); }

void ps_free(PolySet *ps)
{
    free(ps->pts);
    free(ps->start);
    memset(ps, 0, sizeof *ps);
}

void ps_clear(PolySet *ps)
{
    ps->n = 0;
    ps->ns = 0;
    ps->open = 0;
    ps->oom = 0;
}

void ps_add(PolySet *ps, double x, double y)
{
    if (ps->oom) return;
    if (!ps->open) {
        if (ps->ns == ps->scap) {
            int nc = ps->scap ? ps->scap * 2 : 64;
            int *ns = (int *)realloc(ps->start, sizeof(int) * (size_t)nc);
            if (!ns) {
                ps->oom = 1;
                return;
            }
            ps->start = ns;
            ps->scap = nc;
        }
        ps->start[ps->ns++] = ps->n;
        ps->open = 1;
    } else if (ps->n > ps->start[ps->ns - 1]) {
        const Pt *l = &ps->pts[ps->n - 1];
        if (l->x == x && l->y == y) return;
    }
    if (ps->n == ps->cap) {
        int nc = ps->cap ? ps->cap * 2 : 1024;
        Pt *np = (Pt *)realloc(ps->pts, sizeof(Pt) * (size_t)nc);
        if (!np) {
            ps->oom = 1;
            return;
        }
        ps->pts = np;
        ps->cap = nc;
    }
    ps->pts[ps->n].x = x;
    ps->pts[ps->n].y = y;
    ps->n++;
}

void ps_break(PolySet *ps) { ps->open = 0; }
