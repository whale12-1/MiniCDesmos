/**
 * @file document.c
 * @brief Разбор многострочного документа: строки → определения → AST →
 *        классификация → компиляция значения и производных.
 *
 * Документ обрабатывается в четыре прохода:
 *  1. разбиение на строки, удаление комментариев (# и //) и крайних пробелов;
 *  2. сбор имён определений «a = …» и «f(t) = …» — до разбора, чтобы слитные
 *     записи (например «ax») можно было разложить на известные имена;
 *  3. синтаксический разбор каждой строки в AST;
 *  4. подстановка определений, классификация строки и компиляция.
 *
 * Ошибка в строке не мешает обработке остальных. Каждая строка в проходе 4
 * получает собственный бюджет узлов AST: созданные для неё узлы удаляются
 * откатом счётчика, поэтому тяжёлая строка не «съедает» лимит соседних.
 */
#include "expr/expr_internal.h"
#include "expr/document.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** Промежуточные результаты по строке документа. */
typedef struct LineWork {
    int lhs, rhs; /**< корни левой и правой частей AST (rhs = -1, если нет «=») */
    int lhs_var;  /**< см. parse_line */
    int def;      /**< индекс определения в Defs или -1 */
    int parsed;   /**< строка успешно разобрана */
} LineWork;

/* Копия фрагмента строки с завершающим нулём (malloc). */
static char *dup_range(const char *s, int n)
{
    char *r = (char *)malloc((size_t)n + 1);
    if (!r) return NULL;
    memcpy(r, s, (size_t)n);
    r[n] = 0;
    return r;
}

/* Записывает первую ошибку строки (последующие игнорируются). */
static void set_err(ExprLine *L, int pos, int len, const char *fmt, ...)
{
    va_list ap;
    if (L->has_error) return;
    L->has_error = 1;
    L->err.pos = pos;
    L->err.len = len;
    va_start(ap, fmt);
    vsnprintf(L->err.msg, sizeof L->err.msg, fmt, ap);
    va_end(ap);
}

/* Отмечает строку ошибочной; если подробности не записаны (отказ из-за
 * лимитов AST внутри mk_*), формирует сообщение по причине переполнения. */
static void fail_line(ExprLine *L, const Ast *t)
{
    L->has_error = 1;
    if (!L->err.msg[0]) {
        L->err.pos = 0;
        L->err.len = 0;
        snprintf(L->err.msg, sizeof L->err.msg, "%s",
                 t->overflow ? ast_overflow_msg(t) : "Не удалось разобрать выражение");
    }
}

/* Имя целиком составлено из x, y и встроенных констант (xy, pix, ex) —
 * это произведение, а не новое имя. */
static int splittable_builtin(const char *s, int len)
{
    int k = 0;
    while (k < len) {
        int L, ok = 0;
        for (L = len - k; L >= 1; L--) { /* жадно: самое длинное известное имя */
            if ((L == 1 && (s[k] == 'x' || s[k] == 'y')) || find_const(s + k, L) >= 0) {
                ok = L;
                break;
            }
        }
        if (!ok) return 0;
        k += ok;
    }
    return 1;
}

/* Проход 2: распознаёт «имя = …» и «имя(параметр) = …» по первым лексемам.
 * Встроенные функции, x, y и слитные имена из x/y/констант определениями не
 * считаются: «sin(x) = 0.5» и «xy = 1» — уравнения. */
static int detect_def(const char *s, int n, Def *d)
{
    Token a = lex_at(s, n, 0), b, c, e, f;
    memset(d, 0, sizeof *d);
    if (a.kind != T_IDENT) return 0;
    if (find_func(s + a.pos, a.len) >= 0 || splittable_builtin(s + a.pos, a.len)) return 0;
    b = lex_at(s, n, a.pos + a.len);
    d->name = s + a.pos;
    d->nlen = a.len;
    d->body = -1;
    d->value = -1;
    d->pvar = -1;
    if (b.kind == T_EQ) {
        d->is_func = 0;
        return 1;
    }
    if (b.kind != T_LPAR) return 0;
    c = lex_at(s, n, b.pos + b.len);
    e = lex_at(s, n, c.pos + c.len);
    f = lex_at(s, n, e.pos + e.len);
    if (c.kind != T_IDENT || e.kind != T_RPAR || f.kind != T_EQ) return 0;
    if (find_func(s + c.pos, c.len) >= 0 || find_const(s + c.pos, c.len) >= 0) return 0;
    d->is_func = 1;
    d->pname = s + c.pos;
    d->plen = c.len;
    if (c.len == 1 && s[c.pos] == 'x') d->pvar = 0;
    if (c.len == 1 && s[c.pos] == 'y') d->pvar = 1;
    return 1;
}

/* Строит производные и компилирует строку.
 * Явная функция: независимая переменная помещается в слот 0, f и df = f′.
 * Неявное уравнение: x — слот 0, y — слот 1; df = ∂F/∂x, dfy = ∂F/∂y.
 * Если производная содержит функцию без правила (gamma), вместо неё — NaN:
 * поиск касаний для такой строки отключается, но график строится. */
static void compile_line(ExprLine *L, Ast *t, int expr, int kind, int implicit)
{
    int unsup = 0;
    L->kind = (ExprLineKind)kind;
    if (implicit) {
        int dx = ast_derivative(t, expr, 0, &unsup), dy;
        int unsup2 = 0;
        dy = ast_derivative(t, expr, 1, &unsup2);
        L->f = compile_ast(t, expr, 0, 1);
        L->df = unsup ? const_program(NAN) : compile_ast(t, dx, 0, 1);
        L->dfy = unsup2 ? const_program(NAN) : compile_ast(t, dy, 0, 1);
    } else {
        int var = kind == EL_FUNC_X ? 0 : 1;
        int dv = ast_derivative(t, expr, var, &unsup);
        int sx = var == 0 ? 0 : 1, sy = var == 0 ? 1 : 0;
        L->f = compile_ast(t, expr, sx, sy);
        L->df = unsup ? const_program(NAN) : compile_ast(t, dv, sx, sy);
    }
    if (!L->f || !L->df || (implicit && !L->dfy)) {
        if (t->overflow)
            set_err(L, 0, 0, "%s", ast_overflow_msg(t));
        else
            set_err(L, 0, 0, "Не удалось скомпилировать выражение (нехватка памяти)");
    }
}

/* Проход 1: разбиение текста на строки. Возвращает число строк или -1. */
static int split_lines(const char *s, ExprDoc *doc)
{
    int nlines = 0, cap = 16, pos = 0, total = (int)strlen(s);
    doc->lines = (ExprLine *)calloc((size_t)cap, sizeof(ExprLine));
    if (!doc->lines) return -1;
    while (pos <= total) {
        int end = pos, a, b, cut;
        ExprLine *L;
        while (end < total && s[end] != '\n') end++;
        if (nlines == cap) {
            ExprLine *nl = (ExprLine *)realloc(doc->lines, sizeof(ExprLine) * (size_t)cap * 2);
            if (!nl) break;
            memset(nl + cap, 0, sizeof(ExprLine) * (size_t)cap);
            doc->lines = nl;
            cap *= 2;
        }
        L = &doc->lines[nlines];
        L->line = nlines;
        L->src_len = end - pos;
        cut = end; /* комментарий: # или // до конца строки */
        for (a = pos; a < end; a++) {
            if (s[a] == '#' || (s[a] == '/' && a + 1 < end && s[a + 1] == '/')) {
                cut = a;
                break;
            }
        }
        a = pos;
        b = cut;
        while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
        while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
        L->src_off = a; /* позиции ошибок отсчитываются от начала обрезанного текста */
        L->text = dup_range(s + a, b - a);
        L->kind = EL_EMPTY;
        if (b - a > EXPR_MAX_LINE) set_err(L, 0, 0, "Строка слишком длинная (более %d байт)", EXPR_MAX_LINE);
        nlines++;
        if (end >= total) break;
        pos = end + 1;
    }
    doc->count = nlines;
    return nlines;
}

/* Проход 4 для строки-определения функции «f(t) = …»: график y = f(x). */
static void process_func_def(ExprLine *L, Ctx *c, Def *d)
{
    Bind b;
    int body;
    b.pvar = d->pvar;
    b.pname = d->pname;
    b.plen = d->plen;
    b.arg = mk_var(c->t, 0, &c->t->n[d->body]);
    d->state = 1; /* вызов f внутри собственного тела — рекурсия */
    body = expand(c, d->body, &b);
    d->state = 0;
    if (body < 0) {
        fail_line(L, c->t);
        d->bad = 1;
        return;
    }
    compile_line(L, c->t, body, EL_FUNC_X, 0);
}

/* Проход 4 для обычной строки: классификация и компиляция.
 *   «выражение»            → y = выражение (не должно зависеть от y);
 *   «y = g(x)», «g(x) = y» → явная функция от x;
 *   «x = g(y)», «g(y) = x» → явная функция от y;
 *   иначе                   → неявное уравнение F = левая − правая = 0. */
static void process_line(ExprLine *L, Ctx *c, const LineWork *w)
{
    Ast *t = c->t;
    int lhs = expand(c, w->lhs, NULL), rhs = -1;
    unsigned ml, mr;
    if (lhs < 0) {
        fail_line(L, t);
        return;
    }
    if (w->rhs >= 0) {
        rhs = expand(c, w->rhs, NULL);
        if (rhs < 0) {
            fail_line(L, t);
            return;
        }
    }
    ml = t->n[lhs].vmask;
    if (rhs < 0) {
        if (ml & VM_Y) {
            set_err(L, 0, 0, "Выражение зависит от y — для уравнения используйте знак «=», например x^2 + y^2 = 1");
            return;
        }
        compile_line(L, t, lhs, EL_FUNC_X, 0);
        return;
    }
    mr = t->n[rhs].vmask;
    if (t->n[lhs].kind == NK_VAR && t->n[lhs].var == 1 && !(mr & VM_Y)) {
        compile_line(L, t, rhs, EL_FUNC_X, 0);
    } else if (t->n[rhs].kind == NK_VAR && t->n[rhs].var == 1 && !(ml & VM_Y)) {
        compile_line(L, t, lhs, EL_FUNC_X, 0);
    } else if (t->n[lhs].kind == NK_VAR && t->n[lhs].var == 0 && !(mr & VM_X)) {
        compile_line(L, t, rhs, EL_FUNC_Y, 0);
    } else if (t->n[rhs].kind == NK_VAR && t->n[rhs].var == 0 && !(ml & VM_X)) {
        compile_line(L, t, lhs, EL_FUNC_Y, 0);
    } else {
        int F = mk_bin(t, OP_SUB, lhs, rhs, &t->n[lhs]);
        if (F < 0) {
            fail_line(L, t);
            return;
        }
        if (!(t->n[F].vmask & (VM_X | VM_Y))) {
            set_err(L, 0, 0, "Уравнение не содержит переменных x и y");
            return;
        }
        compile_line(L, t, F, EL_IMPLICIT, 1);
    }
}

int expr_doc_parse(const char *text, ExprDoc *doc)
{
    int nlines, i, nerr = 0;
    Ast t;
    Defs defs;
    LineWork *lw = NULL;

    memset(doc, 0, sizeof *doc);
    memset(&t, 0, sizeof t);
    memset(&defs, 0, sizeof defs);

    /* 1. строки */
    nlines = split_lines(text ? text : "", doc);
    if (nlines < 0) return 1;
    lw = (LineWork *)calloc((size_t)(nlines > 0 ? nlines : 1), sizeof(LineWork));
    defs.d = (Def *)calloc((size_t)(nlines > 0 ? nlines : 1), sizeof(Def));
    if (!lw || !defs.d) {
        free(lw);
        free(defs.d);
        return nlines;
    }

    /* 2. имена пользовательских определений */
    for (i = 0; i < nlines; i++) {
        ExprLine *L = &doc->lines[i];
        Def d;
        lw[i].def = -1;
        if (!L->text || !L->text[0] || L->has_error) continue;
        if (detect_def(L->text, (int)strlen(L->text), &d)) {
            Def *prev = find_def(&defs, d.name, d.nlen);
            d.line = i;
            if (prev) {
                set_err(L, 0, d.nlen, "Повторное определение «%.*s» (уже определено в строке %d)", d.nlen, d.name,
                        prev->line + 1);
                continue;
            }
            defs.d[defs.count] = d;
            lw[i].def = defs.count++;
        }
    }

    /* 3. синтаксический разбор */
    for (i = 0; i < nlines; i++) {
        ExprLine *L = &doc->lines[i];
        Parser p;
        if (!L->text || !L->text[0] || L->has_error) continue;
        parser_init(&p, &t, L->text, (int)strlen(L->text), i, &defs, &L->err);
        if (lw[i].def >= 0 && defs.d[lw[i].def].is_func) { /* имя параметра — для слитных записей */
            p.param = defs.d[lw[i].def].pname;
            p.plen = defs.d[lw[i].def].plen;
        }
        if (parse_line(&p, &lw[i].lhs, &lw[i].rhs, &lw[i].lhs_var) < 0) {
            fail_line(L, &t);
            if (lw[i].def >= 0) defs.d[lw[i].def].bad = 1;
            continue;
        }
        lw[i].parsed = 1;
        if (lw[i].def >= 0) {
            Def *d = &defs.d[lw[i].def];
            d->body = lw[i].rhs;
            snprintf(L->name, sizeof L->name, "%.*s", d->nlen < 39 ? d->nlen : 39, d->name);
            if (d->is_func && d->body >= 0) {
                /* тело функции может зависеть только от своего параметра */
                unsigned vm = t.n[d->body].vmask;
                if ((d->pvar != 0 && (vm & VM_X)) || (d->pvar != 1 && (vm & VM_Y))) {
                    set_err(L, 0, 0, "В определении «%.*s(%.*s)» используется посторонняя переменная %s", d->nlen,
                            d->name, d->plen, d->pname, (d->pvar != 0 && (vm & VM_X)) ? "x" : "y");
                    d->bad = 1;
                }
            }
        }
    }

    /* 4а. константы раскрываются заранее: их значения запоминаются в Def.value
     *     и используются другими строками, поэтому эти узлы не откатываются */
    for (i = 0; i < nlines; i++) {
        ExprLine *L = &doc->lines[i];
        Ctx c;
        Def *d;
        if (!lw[i].parsed || L->has_error || lw[i].def < 0) continue;
        d = &defs.d[lw[i].def];
        if (d->is_func) continue;
        memset(&c, 0, sizeof c);
        c.t = &t;
        c.defs = &defs;
        c.cur_line = i;
        c.err = &L->err;
        if (expand_def(&c, d, &t.n[d->body]) < 0) fail_line(L, &t);
    }
    if (t.overflow) t.overflow = AST_OK; /* лимит — на каждую строку отдельно */

    /* 4б. подстановка, классификация, компиляция — с откатом узлов строки */
    for (i = 0; i < nlines; i++) {
        ExprLine *L = &doc->lines[i];
        Ctx c;
        int mark = t.count;
        if (!lw[i].parsed || L->has_error) continue;
        memset(&c, 0, sizeof c);
        c.t = &t;
        c.defs = &defs;
        c.cur_line = i;
        c.err = &L->err;
        if (lw[i].def >= 0 && !defs.d[lw[i].def].is_func) {
            Def *d = &defs.d[lw[i].def];
            L->kind = EL_CONST;
            L->f = d->value >= 0 ? compile_ast(&t, d->value, 0, 1) : NULL;
            if (!L->f) set_err(L, 0, 0, "Не удалось вычислить константу");
            continue;
        }
        if (lw[i].def >= 0)
            process_func_def(L, &c, &defs.d[lw[i].def]);
        else
            process_line(L, &c, &lw[i]);
        t.count = mark; /* программы уже скомпилированы — временные узлы не нужны */
        t.overflow = AST_OK;
    }

    for (i = 0; i < nlines; i++)
        if (doc->lines[i].has_error) {
            nerr++;
            doc->lines[i].kind = EL_EMPTY;
        }
    free(lw);
    free(defs.d);
    ast_free(&t);
    return nerr;
}

void expr_doc_free(ExprDoc *doc)
{
    int i;
    if (!doc || !doc->lines) return;
    for (i = 0; i < doc->count; i++) {
        free(doc->lines[i].text);
        prog_free(doc->lines[i].f);
        prog_free(doc->lines[i].df);
        prog_free(doc->lines[i].dfy);
    }
    free(doc->lines);
    memset(doc, 0, sizeof *doc);
}

Program *expr_compile(const char *src, int deriv_var, ExprError *err)
{
    Ast t;
    Parser p;
    ExprError dummy;
    int lhs, rhs, lv, root;
    Program *prog = NULL;
    Ctx c;
    if (!err) err = &dummy;
    memset(err, 0, sizeof *err);
    memset(&t, 0, sizeof t);
    parser_init(&p, &t, src, (int)strlen(src), 0, NULL, err);
    if (parse_line(&p, &lhs, &rhs, &lv) < 0) goto done;
    if (rhs >= 0) lhs = mk_bin(&t, OP_SUB, lhs, rhs, &t.n[lhs]); /* уравнение → левая − правая */
    memset(&c, 0, sizeof c);
    c.t = &t;
    c.err = err;
    root = expand(&c, lhs, NULL);
    if (root < 0) goto done;
    if (deriv_var >= 0) {
        int unsup = 0;
        root = ast_derivative(&t, root, deriv_var, &unsup);
        if (unsup) {
            prog = const_program(NAN);
            goto done;
        }
    }
    prog = compile_ast(&t, root, 0, 1);
done:
    if (!prog && !err->msg[0])
        snprintf(err->msg, sizeof err->msg, "%s", t.overflow ? ast_overflow_msg(&t) : "Ошибка компиляции");
    ast_free(&t);
    return prog;
}
