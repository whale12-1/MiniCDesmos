#include "expr/expr_internal.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

Def *find_def(const Defs *ds, const char *s, int len)
{
    int i;
    if (!ds) return NULL;
    for (i = 0; i < ds->count; i++)
        if (ds->d[i].nlen == len && memcmp(ds->d[i].name, s, (size_t)len) == 0) return &ds->d[i];
    return NULL;
}

static int c_fail(Ctx *c, const Node *at, const char *fmt, ...)
{
    if (!c->failed) {
        va_list ap;
        char msg[200];
        c->failed = 1;
        va_start(ap, fmt);
        vsnprintf(msg, sizeof msg, fmt, ap);
        va_end(ap);
        if (at && at->line == c->cur_line) {
            c->err->pos = at->pos;
            c->err->len = at->len > 0 ? at->len : 1;
            snprintf(c->err->msg, sizeof c->err->msg, "%s", msg);
        } else {
            c->err->pos = 0;
            c->err->len = 0;
            if (at)
                snprintf(c->err->msg, sizeof c->err->msg, "%s (в строке %d)", msg, at->line + 1);
            else
                snprintf(c->err->msg, sizeof c->err->msg, "%s", msg);
        }
    }
    return -1;
}

int expand_def(Ctx *c, Def *d, const Node *at)
{
    int v;
    if (d->bad) return c_fail(c, at, "«%.*s» определена с ошибкой (строка %d)", d->nlen, d->name, d->line + 1);
    if (d->state == 2) return d->value;
    if (d->state == 1) return c_fail(c, at, "Циклическое определение «%.*s»", d->nlen, d->name);
    if (d->body < 0) return c_fail(c, at, "«%.*s» определена с ошибкой (строка %d)", d->nlen, d->name, d->line + 1);
    if (++c->depth > MAX_DEF_DEPTH) return c_fail(c, at, "Слишком глубокая вложенность определений");
    d->state = 1;
    v = expand(c, d->body, NULL);
    c->depth--;
    if (v >= 0 && (c->t->n[v].vmask & (VM_X | VM_Y))) {
        v = c_fail(c, &c->t->n[d->body], "Константа «%.*s» не может зависеть от x или y", d->nlen, d->name);
    }
    d->state = 2;
    d->value = v;
    if (v < 0) d->bad = 1;
    return v;
}

int expand(Ctx *c, int idx, const Bind *b)
{
    Node nd;
    int need;
    if (idx < 0 || c->failed) return -1;
    nd = c->t->n[idx];
    need = (nd.vmask & VM_UNRES) || (b && b->pvar >= 0 && (nd.vmask & (b->pvar == 0 ? VM_X : VM_Y)));
    if (!need) return idx;
    switch (nd.kind) {
    case NK_VAR:
        if (b && b->pvar == nd.var) return b->arg;
        return idx;
    case NK_IDENT: {
        Def *d;
        if (b && b->pvar < 0 && b->plen == nd.nlen && memcmp(b->pname, nd.name, (size_t)nd.nlen) == 0) return b->arg;
        d = find_def(c->defs, nd.name, nd.nlen);
        if (!d) {
            /* подсказка: sinx -> sin(x) */
            int k;
            for (k = 0; k < NFUNCS; k++) {
                int fl = (int)strlen(g_funcs[k].name);
                if (fl < nd.nlen && memcmp(nd.name, g_funcs[k].name, (size_t)fl) == 0)
                    return c_fail(c, &nd, "Неизвестное имя «%.*s». Возможно, имелось в виду %s(%.*s)?", nd.nlen,
                                  nd.name, g_funcs[k].name, nd.nlen - fl, nd.name + fl);
            }
            return c_fail(c, &nd, "Неизвестное имя «%.*s»", nd.nlen, nd.name);
        }
        if (d->is_func) return c_fail(c, &nd, "Функция «%.*s» используется без аргумента", nd.nlen, nd.name);
        return expand_def(c, d, &nd);
    }
    case NK_CALL: {
        Def *d = find_def(c->defs, nd.name, nd.nlen);
        int arg, r;
        Bind nb;
        if (!d) return c_fail(c, &nd, "Неизвестная функция «%.*s»", nd.nlen, nd.name);
        if (!d->is_func) return c_fail(c, &nd, "«%.*s» — константа, а не функция", nd.nlen, nd.name);
        if (d->bad || d->body < 0)
            return c_fail(c, &nd, "Функция «%.*s» определена с ошибкой (строка %d)", d->nlen, d->name, d->line + 1);
        if (d->state == 1) return c_fail(c, &nd, "Рекурсивное определение функции «%.*s»", nd.nlen, nd.name);
        arg = expand(c, nd.a, b);
        if (arg < 0) return -1;
        if (++c->depth > MAX_DEF_DEPTH) return c_fail(c, &nd, "Слишком глубокая вложенность определений");
        nb.pvar = d->pvar;
        nb.pname = d->pname;
        nb.plen = d->plen;
        nb.arg = arg;
        d->state = 1;
        r = expand(c, d->body, &nb);
        d->state = 0;
        c->depth--;
        if (c->t->overflow) return c_fail(c, &nd, "Выражение слишком большое после подстановки определений");
        return r;
    }
    case NK_UN: {
        int a = expand(c, nd.a, b);
        if (a < 0) return -1;
        if (a == nd.a) return idx;
        return mk_un(c->t, nd.op, a, &nd);
    }
    case NK_BIN: {
        int a = expand(c, nd.a, b), bb;
        if (a < 0) return -1;
        bb = expand(c, nd.b, b);
        if (bb < 0) return -1;
        if (a == nd.a && bb == nd.b) return idx;
        return mk_bin(c->t, nd.op, a, bb, &nd);
    }
    default: return idx;
    }
}
