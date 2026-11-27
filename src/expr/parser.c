#include "expr/expr_internal.h"

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void p_next(Parser *p)
{
    p->last_end = p->tok.pos + p->tok.len;
    p->tok = lex_at(p->s, p->n, p->last_end);
}

static int p_fail(Parser *p, int pos, int len, const char *fmt, ...)
{
    if (!p->failed) {
        va_list ap;
        p->failed = 1;
        p->err->pos = pos;
        p->err->len = len > 0 ? len : 1;
        va_start(ap, fmt);
        vsnprintf(p->err->msg, sizeof p->err->msg, fmt, ap);
        va_end(ap);
    }
    return -1;
}

static void tok_text(const Parser *p, const Token *t, char *buf, int cap)
{
    int L = t->len < cap - 1 ? t->len : cap - 1;
    if (t->kind == T_END) {
        snprintf(buf, (size_t)cap, "конец строки");
        return;
    }
    memcpy(buf, p->s + t->pos, (size_t)(L > 0 ? L : 0));
    buf[L > 0 ? L : 0] = 0;
}

static int p_unexpected(Parser *p, const char *what)
{
    char tb[64];
    Token t = p->tok;
    tok_text(p, &t, tb, sizeof tb);
    if (t.kind == T_BAD) {
        if (t.bad_reason == 1) return p_fail(p, t.pos, t.len, "Число «%s» вне диапазона double", tb);
        if (t.bad_reason == 2) return p_fail(p, t.pos, t.len, "Слишком длинная запись числа");
        return p_fail(p, t.pos, t.len, "Недопустимый символ «%s»", tb);
    }
    if (t.kind == T_END) return p_fail(p, t.pos, 1, "Неожиданный конец строки: %s", what);
    return p_fail(p, t.pos, t.len, "Неожиданное «%s»: %s", tb, what);
}

/* классификация имени */
enum { NM_UNKNOWN, NM_VARX, NM_VARY, NM_CONST, NM_FUNC, NM_UCONST, NM_UFUNC, NM_PARAM };

static int classify(const Parser *p, const char *s, int len, int *idx)
{
    int i;
    Def *d;
    if (len == 1 && s[0] == 'x') return NM_VARX;
    if (len == 1 && s[0] == 'y') return NM_VARY;
    if (p->param && p->plen == len && memcmp(p->param, s, (size_t)len) == 0) return NM_PARAM;
    if ((i = find_const(s, len)) >= 0) {
        *idx = i;
        return NM_CONST;
    }
    if ((i = find_func(s, len)) >= 0) {
        *idx = i;
        return NM_FUNC;
    }
    d = find_def(p->defs, s, len);
    if (d) return d->is_func ? NM_UFUNC : NM_UCONST;
    return NM_UNKNOWN;
}

static int parse_expr(Parser *p);
static int parse_unary(Parser *p);
static int parse_power(Parser *p);
static int parse_suffix(Parser *p, int e, int start);

static int p_enter(Parser *p)
{
    if (++p->depth > MAX_PARSE_DEPTH) return p_fail(p, p->tok.pos, p->tok.len, "Слишком глубокая вложенность выражения");
    return 0;
}

/* узел для имени-операнда (переменная, константа, пользовательское имя) */
static int name_operand(Parser *p, int cls, int idx, int pos, int len)
{
    Node ref;
    memset(&ref, 0, sizeof ref);
    ref.pos = pos;
    ref.len = len;
    ref.line = p->line;
    switch (cls) {
    case NM_VARX: return mk_var(p->t, 0, &ref);
    case NM_VARY: return mk_var(p->t, 1, &ref);
    case NM_CONST: return mk_num(p->t, g_consts[idx].value, &ref);
    case NM_PARAM:
    case NM_UCONST:
    default: {
        Node nd;
        node_at(&nd, &ref);
        nd.kind = NK_IDENT;
        nd.vmask = VM_UNRES;
        nd.name = p->s + pos;
        nd.nlen = len;
        return ast_push(p->t, &nd);
    }
    }
}

/* аргументы вызова: '(' expr {',' expr} ')' */
static int parse_args(Parser *p, int *args, int maxargs, const char *fname, int fpos, int flen)
{
    int n = 0;
    if (p->tok.kind != T_LPAR)
        return p_fail(p, fpos, flen, "После имени функции «%s» ожидается «(»: например, %s(x)", fname, fname);
    p_next(p);
    {
        int saved_abs = p->abs_depth;
        p->abs_depth = 0;
        for (;;) {
            int a = parse_expr(p);
            if (a < 0) return -1;
            if (n >= maxargs) return p_fail(p, fpos, p->last_end - fpos, "Слишком много аргументов у «%s»", fname);
            args[n++] = a;
            if (p->tok.kind == T_COMMA) {
                p_next(p);
                continue;
            }
            if (p->tok.kind == T_RPAR) {
                p_next(p);
                break;
            }
            return p_unexpected(p, "ожидается «,» или «)»");
        }
        p->abs_depth = saved_abs;
    }
    return n;
}

static int build_builtin(Parser *p, const FuncDef *f, int *args, int nargs, int pos)
{
    Node ref;
    int len = p->last_end - pos, i, r;
    memset(&ref, 0, sizeof ref);
    ref.pos = pos;
    ref.len = len;
    ref.line = p->line;
    if (nargs < f->nmin || nargs > f->nmax) {
        if (f->nmin == f->nmax)
            return p_fail(p, pos, len, "Функция «%s» принимает %d аргумент(а), передано %d", f->name, f->nmin, nargs);
        return p_fail(p, pos, len, "Функция «%s» принимает от %d до %d аргументов, передано %d", f->name, f->nmin,
                      f->nmax, nargs);
    }
    switch (f->kind) {
    case FK_UN: return mk_un(p->t, f->op, args[0], &ref);
    case FK_BIN: return mk_bin(p->t, f->op, args[0], args[1], &ref);
    case FK_POW: return mk_bin(p->t, OP_POW, args[0], args[1], &ref);
    case FK_LOG:
        if (nargs == 1) return mk_un(p->t, OP_LN, args[0], &ref);
        return mk_bin(p->t, OP_LOGB, args[0], args[1], &ref); /* log(основание, x) */
    case FK_ROOT: { /* root(x, n): постоянное n — x^(1/n) (точная дробь p/q), иначе операция ROOT */
        long long pp, qq;
        int one, inv;
        if (args[1] < 0 || !ast_rational(p->t, args[1], &pp, &qq)) return mk_bin(p->t, OP_ROOT, args[0], args[1], &ref);
        one = mk_num(p->t, 1.0, &ref);
        inv = mk_bin(p->t, OP_DIV, one, args[1], &ref);
        return mk_bin(p->t, OP_POW, args[0], inv, &ref);
    }
    case FK_MINMAX:
        r = args[0];
        for (i = 1; i < nargs; i++) r = mk_bin(p->t, f->op, r, args[i], &ref);
        return r;
    case FK_CLAMP: /* clamp(x, a, b) = min(max(x, a), b) */
        return mk_bin(p->t, OP_MIN, mk_bin(p->t, OP_MAX, args[0], args[1], &ref), args[2], &ref);
    default: return -1;
    }
}

/* попытка разбить слитное имя на известные части: "xy" -> x*y, "2pix" -> ... */
static int split_ident(Parser *p, int pos, int len)
{
    int pieces[64], plens[64], pcls[64], pidx[64], np = 0, k = 0, i;
    const char *s = p->s + pos;
    while (k < len) {
        int best = 0, bcls = NM_UNKNOWN, bidx = 0, L;
        for (L = len - k; L >= 1; L--) {
            int idx = 0, c = classify(p, s + k, L, &idx);
            if (c != NM_UNKNOWN) {
                best = L;
                bcls = c;
                bidx = idx;
                break;
            }
        }
        if (!best || np >= 64) return -2; /* не разбивается */
        if ((bcls == NM_FUNC || bcls == NM_UFUNC) && k + best != len) return -2;
        pieces[np] = k;
        plens[np] = best;
        pcls[np] = bcls;
        pidx[np] = bidx;
        np++;
        k += best;
    }
    if (np < 2) return -2;
    {
        int r = -1;
        for (i = 0; i < np; i++) {
            int node;
            int ppos = pos + pieces[i];
            if (pcls[i] == NM_FUNC || pcls[i] == NM_UFUNC) {
                int args[MAX_ARGS], na;
                char fname[64];
                int fl = plens[i] < 63 ? plens[i] : 63;
                memcpy(fname, p->s + ppos, (size_t)fl);
                fname[fl] = 0;
                na = parse_args(p, args, MAX_ARGS, fname, ppos, plens[i]);
                if (na < 0) return -1;
                if (pcls[i] == NM_FUNC) {
                    node = build_builtin(p, &g_funcs[pidx[i]], args, na, ppos);
                } else {
                    Node nd;
                    if (na != 1)
                        return p_fail(p, ppos, p->last_end - ppos, "Функция «%s» принимает один аргумент", fname);
                    memset(&nd, 0, sizeof nd);
                    nd.a = args[0];
                    nd.b = -1;
                    nd.kind = NK_CALL;
                    nd.vmask = (uint8_t)(VM_UNRES | p->t->n[args[0]].vmask);
                    nd.pos = ppos;
                    nd.len = p->last_end - ppos;
                    nd.line = p->line;
                    nd.name = p->s + ppos;
                    nd.nlen = plens[i];
                    node = ast_push(p->t, &nd);
                }
            } else {
                node = name_operand(p, pcls[i], pidx[i], ppos, plens[i]);
            }
            /* степень и постфиксы относятся к последнему множителю: xy^2 = x·y², 2xe^x = 2x·e^x */
            if (i == np - 1) node = parse_suffix(p, node, ppos);
            if (node < 0) return -1;
            if (r < 0) {
                r = node;
            } else {
                Node ref;
                memset(&ref, 0, sizeof ref);
                ref.pos = pos;
                ref.len = p->last_end - pos;
                ref.line = p->line;
                r = mk_bin(p->t, OP_MUL, r, node, &ref);
                if (r < 0) return -1;
            }
        }
        return r;
    }
}

static int parse_primary(Parser *p)
{
    Token t = p->tok;
    Node ref;
    memset(&ref, 0, sizeof ref);
    ref.pos = t.pos;
    ref.len = t.len;
    ref.line = p->line;
    switch (t.kind) {
    case T_NUM:
        p_next(p);
        return mk_num(p->t, t.num, &ref);
    case T_PI:
        p_next(p);
        return mk_num(p->t, PI_D, &ref);
    case T_LPAR: {
        int e, saved_abs = p->abs_depth;
        p_next(p);
        p->abs_depth = 0;
        e = parse_expr(p);
        p->abs_depth = saved_abs;
        if (e < 0) return -1;
        if (p->tok.kind != T_RPAR) {
            if (p->tok.kind == T_END) return p_fail(p, t.pos, 1, "Не закрыта скобка «(»");
            return p_unexpected(p, "ожидается «)»");
        }
        p_next(p);
        return e;
    }
    case T_BAR: {
        int e;
        p_next(p);
        p->abs_depth++;
        e = parse_expr(p);
        p->abs_depth--;
        if (e < 0) return -1;
        if (p->tok.kind != T_BAR) {
            if (p->tok.kind == T_END) return p_fail(p, t.pos, 1, "Не закрыт модуль «|»");
            return p_unexpected(p, "ожидается закрывающая «|»");
        }
        p_next(p);
        ref.len = p->last_end - t.pos;
        return mk_un(p->t, OP_ABS, e, &ref);
    }
    case T_SQRT: {
        int e;
        p_next(p);
        e = parse_power(p);
        if (e < 0) return -1;
        ref.len = p->last_end - t.pos;
        return mk_un(p->t, OP_SQRT, e, &ref);
    }
    case T_IDENT: {
        int idx = 0, cls = classify(p, p->s + t.pos, t.len, &idx);
        char nm[64];
        int nl = t.len < 63 ? t.len : 63;
        memcpy(nm, p->s + t.pos, (size_t)nl);
        nm[nl] = 0;
        p_next(p);
        if (cls == NM_FUNC) {
            const FuncDef *f = &g_funcs[idx];
            int args[MAX_ARGS], na, r, pw = -1;
            /* школьная запись степени функции: sin^2(x), sin²(x) */
            if (p->tok.kind == T_CARET || p->tok.kind == T_SUP2 || p->tok.kind == T_SUP3) {
                const Node *pn;
                if (f->kind != FK_UN)
                    return p_fail(p, p->tok.pos, p->tok.len, "Степень после имени функции «%s» недопустима", nm);
                if (p->tok.kind == T_CARET) {
                    p_next(p);
                    pw = parse_unary(p);
                    if (pw < 0) return -1;
                } else {
                    pw = mk_num(p->t, p->tok.kind == T_SUP2 ? 2.0 : 3.0, &ref);
                    p_next(p);
                }
                pn = &p->t->n[pw];
                if ((pn->kind == NK_NUM && pn->num == -1.0) ||
                    (pn->kind == NK_UN && pn->op == OP_NEG && p->t->n[pn->a].kind == NK_NUM && p->t->n[pn->a].num == 1.0))
                    return p_fail(p, t.pos, p->last_end - t.pos,
                                  "Запись %s^-1 неоднозначна: используйте обратную функцию (arc…) или 1/%s(x)", nm, nm);
            }
            na = parse_args(p, args, MAX_ARGS, nm, t.pos, t.len);
            if (na < 0) return -1;
            r = build_builtin(p, f, args, na, t.pos);
            if (r >= 0 && pw >= 0) {
                ref.len = p->last_end - t.pos;
                r = mk_bin(p->t, OP_POW, r, pw, &ref);
            }
            return r;
        }
        if (cls == NM_UNKNOWN) {
            /* слитная запись нескольких имён: xy, 2pix, ax, xsin(x) */
            int r = split_ident(p, t.pos, t.len);
            if (r == -1) return -1;
            if (r >= 0) return r;
            /* иначе — неразрешённое имя (ошибка будет при подстановке) */
        }
        if (cls == NM_UFUNC || (cls == NM_UNKNOWN && p->tok.kind == T_LPAR)) {
            int args[MAX_ARGS], na;
            Node nd;
            na = parse_args(p, args, MAX_ARGS, nm, t.pos, t.len);
            if (na < 0) return -1;
            if (na != 1) return p_fail(p, t.pos, p->last_end - t.pos, "Пользовательская функция «%s» принимает один аргумент", nm);
            memset(&nd, 0, sizeof nd);
            nd.kind = NK_CALL;
            nd.a = args[0];
            nd.b = -1;
            nd.vmask = (uint8_t)(VM_UNRES | p->t->n[args[0]].vmask);
            nd.pos = t.pos;
            nd.len = p->last_end - t.pos;
            nd.line = p->line;
            nd.name = p->s + t.pos;
            nd.nlen = t.len;
            return ast_push(p->t, &nd);
        }
        return name_operand(p, cls, idx, t.pos, t.len);
    }
    default:
        return p_unexpected(p, "ожидается число, переменная, функция или «(»");
    }
}

/* Постфиксы (!, ², ³) и степень «^» после операнда e, начавшегося в start. */
static int parse_suffix(Parser *p, int e, int start)
{
    while (e >= 0) {
        Node ref;
        memset(&ref, 0, sizeof ref);
        ref.pos = start;
        ref.line = p->line;
        if (p->tok.kind == T_BANG) {
            p_next(p);
            ref.len = p->last_end - start;
            e = mk_un(p->t, OP_FACT, e, &ref);
        } else if (p->tok.kind == T_SUP2 || p->tok.kind == T_SUP3) {
            double ex = p->tok.kind == T_SUP2 ? 2.0 : 3.0;
            int c;
            p_next(p);
            ref.len = p->last_end - start;
            c = mk_num(p->t, ex, &ref);
            e = mk_bin(p->t, OP_POW, e, c, &ref);
        } else {
            break;
        }
    }
    if (e >= 0 && p->tok.kind == T_CARET) {
        Node ref;
        int ex;
        p_next(p);
        ex = parse_unary(p); /* правая ассоциативность, допускает 2^-x */
        memset(&ref, 0, sizeof ref);
        ref.pos = start;
        ref.len = p->last_end - start;
        ref.line = p->line;
        e = mk_bin(p->t, OP_POW, e, ex, &ref);
    }
    return e;
}

static int parse_power(Parser *p)
{
    int start = p->tok.pos, base;
    if (p_enter(p) < 0) return -1;
    base = parse_suffix(p, parse_primary(p), start);
    p->depth--;
    return base;
}

static int parse_unary(Parser *p)
{
    if (p->tok.kind == T_MINUS) {
        Token t = p->tok;
        int e;
        Node ref;
        if (p_enter(p) < 0) return -1;
        p_next(p);
        e = parse_unary(p);
        p->depth--;
        memset(&ref, 0, sizeof ref);
        ref.pos = t.pos;
        ref.len = p->last_end - t.pos;
        ref.line = p->line;
        return mk_un(p->t, OP_NEG, e, &ref);
    }
    if (p->tok.kind == T_PLUS) {
        int e;
        if (p_enter(p) < 0) return -1;
        p_next(p);
        e = parse_unary(p);
        p->depth--;
        return e;
    }
    return parse_power(p);
}

static int starts_implicit_operand(const Parser *p)
{
    switch (p->tok.kind) {
    case T_IDENT:
    case T_PI:
    case T_LPAR:
    case T_SQRT: return 1;
    case T_BAR: return p->abs_depth == 0;
    default: return 0;
    }
}

static int parse_mul(Parser *p)
{
    int start = p->tok.pos;
    int e = parse_unary(p);
    while (e >= 0) {
        Node ref;
        int op, r;
        memset(&ref, 0, sizeof ref);
        ref.pos = start;
        ref.line = p->line;
        if (p->tok.kind == T_STAR || p->tok.kind == T_SLASH) {
            op = p->tok.kind == T_STAR ? OP_MUL : OP_DIV;
            p_next(p);
            r = parse_unary(p);
        } else if (starts_implicit_operand(p)) {
            op = OP_MUL; /* неявное умножение: 2x, 3sin(x), (x+1)(x-1) */
            r = parse_power(p);
        } else {
            break;
        }
        ref.len = p->last_end - start;
        e = mk_bin(p->t, op, e, r, &ref);
    }
    return e;
}

static int parse_expr(Parser *p)
{
    int start = p->tok.pos, e;
    if (p_enter(p) < 0) return -1;
    e = parse_mul(p);
    while (e >= 0 && (p->tok.kind == T_PLUS || p->tok.kind == T_MINUS)) {
        int op = p->tok.kind == T_PLUS ? OP_ADD : OP_SUB, r;
        Node ref;
        p_next(p);
        r = parse_mul(p);
        memset(&ref, 0, sizeof ref);
        ref.pos = start;
        ref.len = p->last_end - start;
        ref.line = p->line;
        e = mk_bin(p->t, op, e, r, &ref);
    }
    p->depth--;
    return e;
}

void parser_init(Parser *p, Ast *t, const char *s, int n, int line, const Defs *defs, ExprError *err)
{
    memset(p, 0, sizeof *p);
    p->t = t;
    p->s = s;
    p->n = n;
    p->line = line;
    p->defs = defs;
    p->err = err;
    p->tok = lex_at(s, n, 0);
}

/* Разбор строки: lhs [= rhs]. Возвращает 0 или -1. */
int parse_line(Parser *p, int *lhs, int *rhs, int *lhs_is_var)
{
    *lhs = *rhs = -1;
    *lhs_is_var = -1;
    /* "y(x) = ..." и "x(y) = ..." — явная запись функции */
    {
        Token a = p->tok, b, c, d, e;
        if (a.kind == T_IDENT && a.len == 1 && (p->s[a.pos] == 'y' || p->s[a.pos] == 'x')) {
            b = lex_at(p->s, p->n, a.pos + a.len);
            c = lex_at(p->s, p->n, b.pos + b.len);
            d = lex_at(p->s, p->n, c.pos + c.len);
            e = lex_at(p->s, p->n, d.pos + d.len);
            if (b.kind == T_LPAR && c.kind == T_IDENT && c.len == 1 && d.kind == T_RPAR && e.kind == T_EQ) {
                char v = p->s[a.pos], arg = p->s[c.pos];
                if ((v == 'y' && arg == 'x') || (v == 'x' && arg == 'y')) {
                    Node ref;
                    memset(&ref, 0, sizeof ref);
                    ref.pos = a.pos;
                    ref.len = d.pos + 1 - a.pos;
                    ref.line = p->line;
                    *lhs = mk_var(p->t, v == 'x' ? 0 : 1, &ref);
                    *lhs_is_var = v == 'x' ? 0 : 1;
                    p->last_end = e.pos;
                    p->tok = e;
                    p_next(p);
                    *rhs = parse_expr(p);
                    if (*rhs < 0) return -1;
                    goto tail;
                }
            }
        }
    }
    *lhs = parse_expr(p);
    if (*lhs < 0) return -1;
    if (p->tok.kind == T_EQ) {
        p_next(p);
        if (p->tok.kind == T_END) return p_fail(p, p->tok.pos, 1, "После «=» ожидается выражение");
        *rhs = parse_expr(p);
        if (*rhs < 0) return -1;
    }
tail:
    if (p->tok.kind == T_EQ) return p_fail(p, p->tok.pos, 1, "В строке может быть только один знак «=»");
    if (p->tok.kind == T_NUM) return p_unexpected(p, "пропущен знак операции");
    if (p->tok.kind == T_RPAR) return p_fail(p, p->tok.pos, p->tok.len, "Лишняя закрывающая скобка");
    if (p->tok.kind != T_END) return p_unexpected(p, "ожидается оператор или конец строки");
    if (p->t->overflow) return p_fail(p, 0, p->n, "Выражение слишком большое");
    return 0;
}
