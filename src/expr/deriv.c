#include "expr/expr_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ======================================================================
 *  Символьное дифференцирование (с упрощениями для производных)
 * ====================================================================== */

typedef struct DCtx {
    Ast *t;
    int var;
    int *memo;
    int memo_n;
    int unsupported;
    int depth; /**< текущая глубина рекурсии (≤ MAX_RECURSION) */
} DCtx;

static int is_num(const Ast *t, int i, double v) { return i >= 0 && t->n[i].kind == NK_NUM && t->n[i].num == v; }
static int is_const_node(const Ast *t, int i) { return i >= 0 && t->n[i].kind == NK_NUM; }

static int d_num(DCtx *d, double v) { return mk_num(d->t, v, NULL); }
static int d_neg(DCtx *d, int a)
{
    if (a < 0) return -1;
    if (is_const_node(d->t, a)) return d_num(d, -d->t->n[a].num);
    if (d->t->n[a].kind == NK_UN && d->t->n[a].op == OP_NEG) return d->t->n[a].a;
    return mk_un(d->t, OP_NEG, a, NULL);
}
static int d_add(DCtx *d, int a, int b)
{
    if (a < 0 || b < 0) return -1;
    if (is_num(d->t, a, 0)) return b;
    if (is_num(d->t, b, 0)) return a;
    if (is_const_node(d->t, a) && is_const_node(d->t, b)) return d_num(d, d->t->n[a].num + d->t->n[b].num);
    return mk_bin(d->t, OP_ADD, a, b, NULL);
}
static int d_sub(DCtx *d, int a, int b)
{
    if (a < 0 || b < 0) return -1;
    if (is_num(d->t, b, 0)) return a;
    if (is_num(d->t, a, 0)) return d_neg(d, b);
    if (is_const_node(d->t, a) && is_const_node(d->t, b)) return d_num(d, d->t->n[a].num - d->t->n[b].num);
    return mk_bin(d->t, OP_SUB, a, b, NULL);
}
static int d_mul(DCtx *d, int a, int b)
{
    if (a < 0 || b < 0) return -1;
    if (is_num(d->t, a, 0) || is_num(d->t, b, 0)) return d_num(d, 0);
    if (is_num(d->t, a, 1)) return b;
    if (is_num(d->t, b, 1)) return a;
    if (is_num(d->t, a, -1)) return d_neg(d, b);
    if (is_num(d->t, b, -1)) return d_neg(d, a);
    if (is_const_node(d->t, a) && is_const_node(d->t, b)) return d_num(d, d->t->n[a].num * d->t->n[b].num);
    return mk_bin(d->t, OP_MUL, a, b, NULL);
}
static int d_div(DCtx *d, int a, int b)
{
    if (a < 0 || b < 0) return -1;
    if (is_num(d->t, a, 0)) return d_num(d, 0);
    if (is_num(d->t, b, 1)) return a;
    return mk_bin(d->t, OP_DIV, a, b, NULL);
}
static int d_un(DCtx *d, int op, int a) { return mk_un(d->t, op, a, NULL); }
static int d_pow(DCtx *d, int a, double e)
{
    if (a < 0) return -1;
    if (e == 1) return a;
    if (e == 0) return d_num(d, 1);
    return mk_bin(d->t, OP_POW, a, d_num(d, e), NULL);
}
/* (1 − u)(1 + u) — то же, что 1 − u², но без сокращения разрядов при u ≈ ±1 */
static int d_one_minus_sq(DCtx *d, int u) { return d_mul(d, d_sub(d, d_num(d, 1), u), d_add(d, d_num(d, 1), u)); }

static int deriv(DCtx *d, int idx);

static int deriv_impl(DCtx *d, int idx)
{
    Node nd = d->t->n[idx];
    int u = nd.a, w = nd.b, du, dw;
    unsigned vb = d->var == 0 ? VM_X : VM_Y;
    if (!(nd.vmask & vb)) return d_num(d, 0);
    switch (nd.kind) {
    case NK_NUM: return d_num(d, 0);
    case NK_VAR: return d_num(d, nd.var == d->var ? 1.0 : 0.0);
    case NK_UN:
        du = deriv(d, u);
        if (du < 0) return -1;
        if (is_num(d->t, du, 0)) return du;
        switch (nd.op) {
        case OP_NEG: return d_neg(d, du);
        case OP_ABS: return d_mul(d, d_un(d, OP_SIGN, u), du);
        case OP_SQRT: return d_div(d, du, d_mul(d, d_num(d, 2), idx));
        case OP_CBRT: return d_div(d, du, d_mul(d, d_num(d, 3), d_pow(d, idx, 2)));
        case OP_EXP: return d_mul(d, idx, du);
        case OP_LN: return d_div(d, du, u);
        case OP_LG: return d_div(d, du, d_mul(d, u, d_num(d, log(10.0))));
        case OP_LOG2: return d_div(d, du, d_mul(d, u, d_num(d, log(2.0))));
        case OP_SIN: return d_mul(d, d_un(d, OP_COS, u), du);
        case OP_COS: return d_neg(d, d_mul(d, d_un(d, OP_SIN, u), du));
        case OP_TAN: return d_mul(d, d_add(d, d_num(d, 1), d_pow(d, idx, 2)), du);
        case OP_COT: return d_neg(d, d_mul(d, d_add(d, d_num(d, 1), d_pow(d, idx, 2)), du));
        case OP_SEC: return d_mul(d, d_mul(d, idx, d_un(d, OP_TAN, u)), du);
        case OP_CSC: return d_neg(d, d_mul(d, d_mul(d, idx, d_un(d, OP_COT, u)), du));
        /* 1 − u² записывается как (1 − u)(1 + u): вблизи ±1 разность вычисляется точно,
         * а не теряет половину разрядов из-за сокращения */
        case OP_ASIN: return d_div(d, du, d_un(d, OP_SQRT, d_one_minus_sq(d, u)));
        case OP_ACOS: return d_neg(d, d_div(d, du, d_un(d, OP_SQRT, d_one_minus_sq(d, u))));
        case OP_ATAN: return d_div(d, du, d_add(d, d_num(d, 1), d_pow(d, u, 2)));
        case OP_ACOT: return d_neg(d, d_div(d, du, d_add(d, d_num(d, 1), d_pow(d, u, 2))));
        case OP_SINH: return d_mul(d, d_un(d, OP_COSH, u), du);
        case OP_COSH: return d_mul(d, d_un(d, OP_SINH, u), du);
        /* 1/ch²u и −1/sh²u вместо 1 − th²u: при больших |u| th u = 1 и разность обнуляется */
        case OP_TANH: return d_div(d, du, d_pow(d, d_un(d, OP_COSH, u), 2));
        case OP_COTH: return d_neg(d, d_div(d, du, d_pow(d, d_un(d, OP_SINH, u), 2)));
        case OP_ASINH: return d_div(d, du, d_un(d, OP_SQRT, d_add(d, d_pow(d, u, 2), d_num(d, 1))));
        case OP_ACOSH:
            return d_div(d, du, d_un(d, OP_SQRT, d_mul(d, d_sub(d, u, d_num(d, 1)), d_add(d, u, d_num(d, 1)))));
        case OP_ATANH: return d_div(d, du, d_one_minus_sq(d, u));
        case OP_FLOOR:
        case OP_CEIL:
        case OP_ROUND:
        case OP_TRUNC:
        case OP_SIGN: return d_num(d, 0); /* почти всюду */
        case OP_ERF: /* 2/√π · e^(−u²) */
            return d_mul(d, d_mul(d, d_num(d, 1.1283791670955126), d_un(d, OP_EXP, d_neg(d, d_pow(d, u, 2)))), du);
        case OP_SINC: /* (cos u − sinc u) / u */
            return d_mul(d, d_div(d, d_sub(d, d_un(d, OP_COS, u), idx), u), du);
        default: d->unsupported = 1; return d_num(d, NAN);
        }
    case NK_BIN:
        du = deriv(d, u);
        dw = deriv(d, w);
        if (du < 0 || dw < 0) return -1;
        switch (nd.op) {
        case OP_ADD: return d_add(d, du, dw);
        case OP_SUB: return d_sub(d, du, dw);
        case OP_MUL: return d_add(d, d_mul(d, du, w), d_mul(d, u, dw));
        case OP_DIV:
            if (is_num(d->t, dw, 0)) return d_div(d, du, w);
            return d_div(d, d_sub(d, d_mul(d, du, w), d_mul(d, u, dw)), d_pow(d, w, 2));
        case OP_POW:
            if (!(d->t->n[w].vmask & vb)) { /* u^c */
                long long p, q;
                int cm1;
                if (ast_rational(d->t, w, &p, &q)) {
                    if (q == 1)
                        cm1 = d_num(d, (double)(p - 1));
                    else
                        cm1 = mk_bin(d->t, OP_DIV, d_num(d, (double)(p - q)), d_num(d, (double)q), NULL);
                } else {
                    cm1 = d_sub(d, w, d_num(d, 1));
                }
                if (is_num(d->t, cm1, 0)) return d_mul(d, w, du);
                return d_mul(d, d_mul(d, w, mk_bin(d->t, OP_POW, u, cm1, NULL)), du);
            }
            if (!(d->t->n[u].vmask & vb)) /* c^w */
                return d_mul(d, d_mul(d, idx, d_un(d, OP_LN, u)), dw);
            return d_mul(d, idx, d_add(d, d_mul(d, dw, d_un(d, OP_LN, u)), d_div(d, d_mul(d, w, du), u)));
        case OP_ATAN2:
            return d_div(d, d_sub(d, d_mul(d, w, du), d_mul(d, u, dw)), d_add(d, d_pow(d, u, 2), d_pow(d, w, 2)));
        case OP_MIN:
        case OP_MAX: {
            int half = d_num(d, 0.5), s = d_un(d, OP_SIGN, d_sub(d, u, w));
            int avg = d_mul(d, half, d_add(d, du, dw));
            int dif = d_mul(d, d_mul(d, half, s), d_sub(d, du, dw));
            return nd.op == OP_MIN ? d_sub(d, avg, dif) : d_add(d, avg, dif);
        }
        case OP_MOD: return d_sub(d, du, d_mul(d, dw, d_un(d, OP_FLOOR, d_div(d, u, w))));
        case OP_HYPOT: return d_div(d, d_add(d, d_mul(d, u, du), d_mul(d, w, dw)), idx);
        case OP_LOGB: { /* log_u(w) = ln w / ln u */
            int lu = d_un(d, OP_LN, u), lw = d_un(d, OP_LN, w);
            if (is_num(d->t, du, 0)) return d_div(d, d_div(d, dw, w), lu);
            return d_div(d, d_sub(d, d_mul(d, d_div(d, dw, w), lu), d_mul(d, lw, d_div(d, du, u))), d_pow(d, lu, 2));
        }
        case OP_ROOT: /* r = u^(1/w): r′ = r·(u′/(w·u) − ln|u|·w′/w²) */
            return d_mul(d, idx, d_sub(d, d_div(d, du, d_mul(d, w, u)),
                                       d_div(d, d_mul(d, d_un(d, OP_LN, d_un(d, OP_ABS, u)), dw), d_pow(d, w, 2))));
        default: d->unsupported = 1; return d_num(d, NAN);
        }
    default: d->unsupported = 1; return d_num(d, NAN);
    }
}

static int deriv(DCtx *d, int idx)
{
    int r;
    if (idx < 0) return -1;
    if (idx < d->memo_n && d->memo[idx] != -2) return d->memo[idx];
    if (d->depth >= MAX_RECURSION) { /* стек не переполнится ни на каком вводе */
        if (!d->t->overflow) d->t->overflow = AST_OVF_DEPTH;
        return -1;
    }
    d->depth++;
    r = deriv_impl(d, idx);
    d->depth--;
    if (idx < d->memo_n) d->memo[idx] = r;
    return r;
}

int ast_derivative(Ast *t, int root, int var, int *unsupported)
{
    DCtx d;
    int i, r;
    memset(&d, 0, sizeof d);
    d.t = t;
    d.var = var;
    d.memo_n = t->count;
    d.memo = (int *)malloc(sizeof(int) * (size_t)(d.memo_n > 0 ? d.memo_n : 1));
    if (!d.memo) return -1;
    for (i = 0; i < d.memo_n; i++) d.memo[i] = -2;
    r = deriv(&d, root);
    free(d.memo);
    *unsupported = d.unsupported;
    return r;
}
