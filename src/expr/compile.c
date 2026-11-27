#include "expr/expr_internal.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const op_names[OP_COUNT] = {
#define X(n, s, e, l) s,
    UNARY_OPS(X) "?",
    BINARY_OPS(X) "?",
    TERNARY_OPS(X)
#undef X
};
/* ======================================================================
 *  Компилятор: SSA + свёртка + CSE + точные пипхол-оптимизации
 * ====================================================================== */

enum { VK_VAR, VK_CONST, VK_INS };

typedef struct Val {
    uint8_t kind, op;
    int a, b, c3; /* VK_VAR: a = слот; VK_INS: операнды */
    double c;
} Val;

typedef struct Emit {
    const Ast *t;
    Val *v;
    int nv, cap;
    int *memo;
    int memo_n;
    int *ht;
    int hcap;
    int varmap[2];
    int failed;
    int depth; /* текущая глубина рекурсии emit_node */
} Emit;

static uint64_t dbits(double x)
{
    uint64_t u;
    memcpy(&u, &x, 8);
    return u;
}

static uint64_t val_hash(const Val *v)
{
    uint64_t h = 1469598103934665603ULL;
    uint64_t k[3];
    int i;
    k[0] = ((uint64_t)v->kind << 8) | v->op | ((uint64_t)(uint32_t)v->c3 << 32);
    k[1] = ((uint64_t)(uint32_t)v->a << 32) | (uint32_t)v->b;
    k[2] = v->kind == VK_CONST ? dbits(v->c) : 0;
    for (i = 0; i < 3; i++) {
        h ^= k[i];
        h *= 1099511628211ULL;
        h ^= h >> 29;
    }
    return h;
}

static int val_eq(const Val *x, const Val *y)
{
    if (x->kind != y->kind) return 0;
    if (x->kind == VK_CONST) return dbits(x->c) == dbits(y->c);
    return x->op == y->op && x->a == y->a && x->b == y->b && x->c3 == y->c3;
}

static int ht_grow(Emit *e)
{
    int nc = e->hcap ? e->hcap * 2 : 256, i;
    int *nh = (int *)malloc(sizeof(int) * (size_t)nc);
    if (!nh) return -1;
    for (i = 0; i < nc; i++) nh[i] = -1;
    for (i = 0; i < e->nv; i++) {
        uint64_t h = val_hash(&e->v[i]);
        int s = (int)(h & (uint64_t)(nc - 1));
        while (nh[s] >= 0) s = (s + 1) & (nc - 1);
        nh[s] = i;
    }
    free(e->ht);
    e->ht = nh;
    e->hcap = nc;
    return 0;
}

static int emit_val(Emit *e, const Val *v)
{
    uint64_t h;
    int s;
    if (e->failed) return -1;
    if ((e->nv + 1) * 2 > e->hcap && ht_grow(e) < 0) {
        e->failed = 1;
        return -1;
    }
    h = val_hash(v);
    s = (int)(h & (uint64_t)(e->hcap - 1));
    while (e->ht[s] >= 0) {
        if (val_eq(&e->v[e->ht[s]], v)) return e->ht[s];
        s = (s + 1) & (e->hcap - 1);
    }
    if (e->nv == e->cap) {
        int nc = e->cap ? e->cap * 2 : 128;
        Val *nv = (Val *)realloc(e->v, sizeof(Val) * (size_t)nc);
        if (!nv) {
            e->failed = 1;
            return -1;
        }
        e->v = nv;
        e->cap = nc;
    }
    e->v[e->nv] = *v;
    e->ht[s] = e->nv;
    return e->nv++;
}

static int ev_const(Emit *e, double c)
{
    Val v;
    memset(&v, 0, sizeof v);
    v.kind = VK_CONST;
    v.c = c;
    return emit_val(e, &v);
}
static int ev_var(Emit *e, int slot)
{
    Val v;
    memset(&v, 0, sizeof v);
    v.kind = VK_VAR;
    v.a = slot;
    return emit_val(e, &v);
}
static int is_cv(const Emit *e, int id) { return id >= 0 && e->v[id].kind == VK_CONST; }
static int is_cval(const Emit *e, int id, double c) { return is_cv(e, id) && dbits(e->v[id].c) == dbits(c); }

static int ev_un(Emit *e, int op, int a)
{
    Val v;
    if (a < 0) return -1;
    if (is_cv(e, a)) return ev_const(e, op_un(op, e->v[a].c));
    if (op == OP_NEG && e->v[a].kind == VK_INS && e->v[a].op == OP_NEG) return e->v[a].a; /* --u = u */
    memset(&v, 0, sizeof v);
    v.kind = VK_INS;
    v.op = (uint8_t)op;
    v.a = a;
    v.b = a;
    v.c3 = a;
    return emit_val(e, &v);
}

static int ev_tern(Emit *e, int op, int a, int b, int c)
{
    Val v;
    if (a < 0 || b < 0 || c < 0) return -1;
    if (is_cv(e, a) && is_cv(e, b) && is_cv(e, c)) return ev_const(e, op_tern(op, e->v[a].c, e->v[b].c, e->v[c].c));
    memset(&v, 0, sizeof v);
    v.kind = VK_INS;
    v.op = (uint8_t)op;
    v.a = a;
    v.b = b;
    v.c3 = c;
    return emit_val(e, &v);
}

static int is_pow2(double c)
{
    int ex;
    double m;
    if (!(c != 0) || !isfinite(c)) return 0;
    m = frexp(c, &ex);
    /* |c| = 2^(ex-1); 1/c тоже должно быть нормальным и точным */
    return (m == 0.5 || m == -0.5) && ex - 1 > -1000 && ex - 1 < 1000;
}

static int ev_bin(Emit *e, int op, int a, int b)
{
    Val v;
    if (a < 0 || b < 0) return -1;
    /* Сначала точные замены, потом свёртка: e^2 сворачивается через exp, как e^x
     * во время работы, а (−0)^0.5 — через sqrt (−0), а не pow (+0). Иначе свёрнутая
     * константа отличалась бы от того же выражения с переменной. */
    switch (op) { /* только точные преобразования */
    case OP_ADD:
        if (is_cval(e, b, -0.0)) return a;
        if (is_cval(e, a, -0.0)) return b;
        if (e->v[b].kind == VK_INS && e->v[b].op == OP_NEG) return ev_bin(e, OP_SUB, a, e->v[b].a);
        if (e->v[a].kind == VK_INS && e->v[a].op == OP_NEG) return ev_bin(e, OP_SUB, b, e->v[a].a);
        break;
    case OP_SUB:
        if (is_cval(e, b, 0.0)) return a;
        if (e->v[b].kind == VK_INS && e->v[b].op == OP_NEG) return ev_bin(e, OP_ADD, a, e->v[b].a);
        break;
    case OP_MUL:
        if (is_cval(e, b, 1.0)) return a;
        if (is_cval(e, a, 1.0)) return b;
        if (is_cval(e, b, -1.0)) return ev_un(e, OP_NEG, a);
        if (is_cval(e, a, -1.0)) return ev_un(e, OP_NEG, b);
        if (a == b) return ev_un(e, OP_SQR, a);
        break;
    case OP_DIV:
        if (is_cval(e, b, 1.0)) return a;
        if (is_cval(e, b, -1.0)) return ev_un(e, OP_NEG, a);
        if (is_cval(e, a, 1.0)) return ev_un(e, OP_RECIP, b);
        if (is_cv(e, b) && is_pow2(e->v[b].c)) return ev_bin(e, OP_MUL, a, ev_const(e, 1.0 / e->v[b].c));
        break;
    case OP_POW:
        if (is_cval(e, a, E_D)) return ev_un(e, OP_EXP, b); /* до x² → x·x: e^2 = exp(2), как e^x */
        if (is_cv(e, b)) {
            double c = e->v[b].c;
            if (c == 1.0) return a;
            if (c == 2.0) return ev_un(e, OP_SQR, a);
            if (c == -1.0) return ev_un(e, OP_RECIP, a);
            if (c == 0.5) return ev_un(e, OP_SQRT, a);
            if (c == 0.0) return ev_const(e, 1.0);
        }
        break;
    case OP_ROOT:
        if (is_cval(e, b, 2.0)) return ev_un(e, OP_SQRT, a);
        if (is_cval(e, b, 3.0)) return ev_un(e, OP_CBRT, a);
        if (is_cval(e, b, 1.0)) return a;
        break;
    case OP_LOGB:
        if (is_cval(e, a, 2.0)) return ev_un(e, OP_LOG2, b);
        if (is_cval(e, a, 10.0)) return ev_un(e, OP_LG, b);
        if (is_cval(e, a, E_D)) return ev_un(e, OP_LN, b);
        break;
    default: break;
    }
    if (is_cv(e, a) && is_cv(e, b)) return ev_const(e, op_bin(op, e->v[a].c, e->v[b].c));
    memset(&v, 0, sizeof v);
    v.kind = VK_INS;
    v.op = (uint8_t)op;
    v.a = a;
    v.b = b;
    v.c3 = a;
    return emit_val(e, &v);
}

static int emit_node(Emit *e, int idx);

static int emit_impl(Emit *e, int idx)
{
    const Node *n = &e->t->n[idx];
    switch (n->kind) {
    case NK_NUM: return ev_const(e, n->num);
    case NK_VAR: return ev_var(e, e->varmap[n->var]);
    case NK_UN: return ev_un(e, n->op, emit_node(e, n->a));
    case NK_BIN:
        if (n->op == OP_POW) {
            long long p, q;
            int base = emit_node(e, n->a);
            if (base < 0) return -1;
            if (ast_rational(e->t, n->b, &p, &q) && q > 1) {
                double dp = (double)p, dq = (double)q, hi, lo;
                if (p == 1 && q == 3) return ev_un(e, OP_CBRT, base);
                hi = dp / dq;
                lo = fma(-hi, dq, dp) / dq; /* точный остаток p - hi·q (безошибочное преобразование) */
                if (q % 2 == 1)
                    return ev_tern(e, (p % 2 != 0) ? OP_RPOWO : OP_RPOWE, base, ev_const(e, hi), ev_const(e, lo));
                /* чётный знаменатель: x < 0 вне области; показатель вида k/2^m (1/2, 3/4)
                 * точен в double — обычная степень, иначе (1/6, 5/6) — пара hi + lo */
                if (lo != 0) return ev_tern(e, OP_RPOWP, base, ev_const(e, hi), ev_const(e, lo));
            }
            return ev_bin(e, OP_POW, base, emit_node(e, n->b));
        }
        return ev_bin(e, n->op, emit_node(e, n->a), emit_node(e, n->b));
    default: e->failed = 1; return -1;
    }
}

static int emit_node(Emit *e, int idx)
{
    int r;
    if (idx < 0 || e->failed) return -1;
    if (idx < e->memo_n && e->memo[idx] >= 0) return e->memo[idx];
    if (e->depth >= MAX_RECURSION) { /* защита стека на любом вводе */
        e->failed = 1;
        return -1;
    }
    e->depth++;
    r = emit_impl(e, idx);
    e->depth--;
    if (idx < e->memo_n && r >= 0) e->memo[idx] = r;
    return r;
}

static int ulp_is_exact_const(double c) { return c == floor(c) && fabs(c) < 9007199254740992.0; }

/* Финальная сборка программы: DCE, распределение регистров. */
static Program *finish_program(Emit *e, int root)
{
    Program *p;
    int i, nv = e->nv, nconst = 0, maxreg;
    char *live = NULL;
    int *last = NULL, *reg = NULL, *freel = NULL, nfree = 0, ncode = 0;
    if (root < 0 || e->failed) return NULL;
    p = (Program *)calloc(1, sizeof *p);
    live = (char *)calloc((size_t)nv, 1);
    last = (int *)malloc(sizeof(int) * (size_t)nv);
    reg = (int *)malloc(sizeof(int) * (size_t)nv);
    freel = (int *)malloc(sizeof(int) * (size_t)nv);
    if (!p || !live || !last || !reg || !freel) goto fail;

    /* живость: значения создаются в топологическом порядке */
    live[root] = 1;
    for (i = nv - 1; i >= 0; i--) {
        if (!live[i]) continue;
        if (e->v[i].kind == VK_INS) {
            live[e->v[i].a] = 1;
            live[e->v[i].b] = 1;
            live[e->v[i].c3] = 1;
        }
    }
    for (i = 0; i < nv; i++) {
        last[i] = -1;
        reg[i] = -1;
    }
    /* регистры: 0,1 — переменные; далее константы; далее временные */
    for (i = 0; i < nv; i++) {
        if (!live[i]) continue;
        if (e->v[i].kind == VK_VAR) {
            reg[i] = e->v[i].a;
            p->vmask |= 1u << e->v[i].a;
        } else if (e->v[i].kind == VK_CONST) {
            reg[i] = 2 + nconst++;
        } else {
            ncode++;
        }
    }
    for (i = 0; i < nv; i++) {
        if (!live[i] || e->v[i].kind != VK_INS) continue;
        last[e->v[i].a] = i;
        last[e->v[i].b] = i;
        last[e->v[i].c3] = i;
    }
    last[root] = nv; /* результат живёт до конца */

    p->code = (Ins *)malloc(sizeof(Ins) * (size_t)(ncode > 0 ? ncode : 1));
    if (!p->code) goto fail;
    maxreg = 2 + nconst;
    {
        int ci = 0;
        for (i = 0; i < nv; i++) {
            Ins in;
            int r;
            if (!live[i] || e->v[i].kind != VK_INS) continue;
            /* сначала выделяем регистр (без совмещения с операндами — для restrict) */
            if (nfree > 0) {
                r = freel[--nfree];
            } else {
                r = maxreg++;
            }
            if (maxreg > 65535) goto fail;
            reg[i] = r;
            in.op = e->v[i].op;
            in.flags = 0;
            in.d = (uint16_t)r;
            in.a = (uint16_t)reg[e->v[i].a];
            in.b = (uint16_t)reg[e->v[i].b];
            in.c = (uint16_t)reg[e->v[i].c3];
            p->code[ci++] = in;
            /* освобождаем временные регистры умерших операндов */
            {
                int ops[3], k;
                ops[0] = e->v[i].a;
                ops[1] = e->v[i].b;
                ops[2] = e->v[i].c3;
                for (k = 0; k < 3; k++) {
                    int o = ops[k];
                    if ((k >= 1 && o == ops[0]) || (k == 2 && o == ops[1])) continue;
                    if (e->v[o].kind == VK_INS && last[o] == i) freel[nfree++] = reg[o];
                }
            }
        }
        p->ncode = ci;
    }
    p->nregs = maxreg;
    p->init = (double *)calloc((size_t)maxreg, sizeof(double));
    p->cerr = (double *)calloc((size_t)maxreg, sizeof(double));
    if (!p->init || !p->cerr) goto fail;
    for (i = 0; i < nv; i++) {
        if (live[i] && e->v[i].kind == VK_CONST) {
            double c = e->v[i].c;
            p->init[reg[i]] = c;
            /* нецелые константы — округлённые представления (0.1, π) */
            p->cerr[reg[i]] = (isfinite(c) && !ulp_is_exact_const(c)) ? 0.5 * (nextafter(fabs(c), INFINITY) - fabs(c)) : 0.0;
        }
    }
    p->result = reg[root];
    if (e->v[root].kind == VK_CONST) {
        p->is_const = 1;
        p->cval = e->v[root].c;
    }
    free(live);
    free(last);
    free(reg);
    free(freel);
    return p;
fail:
    free(live);
    free(last);
    free(reg);
    free(freel);
    prog_free(p);
    return NULL;
}

Program *compile_ast(const Ast *t, int root, int slot_x, int slot_y)
{
    Emit e;
    Program *p;
    int i, r;
    memset(&e, 0, sizeof e);
    e.t = t;
    e.varmap[0] = slot_x;
    e.varmap[1] = slot_y;
    e.memo_n = t->count;
    e.memo = (int *)malloc(sizeof(int) * (size_t)(e.memo_n > 0 ? e.memo_n : 1));
    if (!e.memo) return NULL;
    for (i = 0; i < e.memo_n; i++) e.memo[i] = -1;
    r = emit_node(&e, root);
    p = finish_program(&e, r);
    free(e.memo);
    free(e.v);
    free(e.ht);
    return p;
}

Program *const_program(double c)
{
    Ast t;
    Program *p;
    memset(&t, 0, sizeof t);
    p = compile_ast(&t, mk_num(&t, c, NULL), 0, 1);
    ast_free(&t);
    return p;
}

void prog_free(Program *p)
{
    if (!p) return;
    free(p->code);
    free(p->init);
    free(p->cerr);
    free(p);
}

int prog_uses_var(const Program *p, int slot) { return p && (p->vmask >> slot) & 1u; }
int prog_is_const(const Program *p, double *value)
{
    if (!p || !p->is_const) return 0;
    if (value) *value = p->cval;
    return 1;
}
int prog_size(const Program *p) { return p ? p->ncode : 0; }
int prog_regs(const Program *p) { return p ? p->nregs : 0; }

int prog_dump(const Program *p, char *buf, int cap)
{
    int n = 0, i;
    if (!p || cap <= 0) return 0;
    buf[0] = 0;
#define APP(...)                                                              \
    do {                                                                      \
        if (n < cap) {                                                        \
            int w_ = snprintf(buf + n, (size_t)(cap - n), __VA_ARGS__);       \
            if (w_ > 0) n += w_;                                              \
            if (n >= cap) n = cap - 1;                                        \
        }                                                                     \
    } while (0)
    for (i = 2; i < p->nregs; i++)
        if (p->init[i] != 0 || p->cerr[i] != 0) APP("r%d = %.17g\n", i, p->init[i]);
    for (i = 0; i < p->ncode; i++) {
        const Ins *c = &p->code[i];
        if (op_is_unary(c->op))
            APP("r%d = %s r%d\n", c->d, op_names[c->op], c->a);
        else if (op_is_ternary(c->op))
            APP("r%d = %s r%d, r%d, r%d\n", c->d, op_names[c->op], c->a, c->b, c->c);
        else
            APP("r%d = %s r%d, r%d\n", c->d, op_names[c->op], c->a, c->b);
    }
    APP("result r%d\n", p->result);
#undef APP
    return n;
}
