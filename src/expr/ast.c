/**
 * @file ast.c
 * @brief Узлы дерева выражения: создание, хранение, распознавание рациональных
 *        показателей степени.
 *
 * Все узлы строки документа живут в одном массиве Ast.n и ссылаются друг
 * на друга индексами. Конструкторы mk_* принимают индексы детей и возвращают
 * индекс нового узла или -1; если ребёнок равен -1, результат тоже -1, поэтому
 * ошибка (нехватка памяти, превышение лимитов) поднимается по цепочке вызовов
 * без отдельных проверок на каждом шаге.
 *
 * Для каждого узла при создании вычисляются маска зависимостей (vmask) и
 * высота поддерева (depth). Высота ограничена MAX_TREE_DEPTH: подстановка
 * определений может построить сколь угодно глубокое дерево, а производная и
 * компилятор обходят его рекурсивно.
 */
#include "expr/expr_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void ast_free(Ast *t)
{
    free(t->n);
    memset(t, 0, sizeof *t);
}

int ast_push(Ast *t, const Node *nd)
{
    if (t->overflow) return -1; /* после первого отказа новые узлы не принимаются */
    if (t->count >= MAX_AST_NODES) {
        t->overflow = AST_OVF_NODES;
        return -1;
    }
    if (nd->depth > MAX_TREE_DEPTH) {
        t->overflow = AST_OVF_DEPTH;
        return -1;
    }
    if (t->count == t->cap) { /* рост в 2 раза: амортизированно O(1) на узел */
        int nc = t->cap ? t->cap * 2 : 256;
        Node *nn = (Node *)realloc(t->n, (size_t)nc * sizeof(Node));
        if (!nn) {
            t->overflow = AST_OVF_MEMORY;
            return -1;
        }
        t->n = nn;
        t->cap = nc;
    }
    t->n[t->count] = *nd;
    return t->count++;
}

const char *ast_overflow_msg(const Ast *t)
{
    switch (t->overflow) {
    case AST_OVF_DEPTH: return "Выражение слишком глубоко вложено после подстановки определений";
    case AST_OVF_MEMORY: return "Недостаточно памяти для разбора выражения";
    default: return "Выражение слишком большое (после подстановки определений)";
    }
}

void node_at(Node *nd, const Node *ref)
{
    memset(nd, 0, sizeof *nd);
    nd->a = nd->b = -1;
    nd->depth = 1;
    if (ref) {
        nd->pos = ref->pos;
        nd->len = ref->len;
        nd->line = ref->line;
    }
}

int mk_num(Ast *t, double v, const Node *ref)
{
    Node nd;
    node_at(&nd, ref);
    nd.kind = NK_NUM;
    nd.num = v;
    return ast_push(t, &nd);
}

int mk_var(Ast *t, int var, const Node *ref)
{
    Node nd;
    node_at(&nd, ref);
    nd.kind = NK_VAR;
    nd.var = (uint8_t)var;
    nd.vmask = (uint8_t)(var == 0 ? VM_X : VM_Y);
    return ast_push(t, &nd);
}

int mk_un(Ast *t, int op, int a, const Node *ref)
{
    Node nd;
    if (a < 0) return -1;
    node_at(&nd, ref); /* ref копируется до ast_push: realloc может переместить массив */
    nd.kind = NK_UN;
    nd.op = (uint8_t)op;
    nd.a = a;
    nd.vmask = t->n[a].vmask;
    nd.depth = t->n[a].depth + 1;
    return ast_push(t, &nd);
}

int mk_bin(Ast *t, int op, int a, int b, const Node *ref)
{
    Node nd;
    int da, db;
    if (a < 0 || b < 0) return -1;
    node_at(&nd, ref);
    nd.kind = NK_BIN;
    nd.op = (uint8_t)op;
    nd.a = a;
    nd.b = b;
    nd.vmask = (uint8_t)(t->n[a].vmask | t->n[b].vmask);
    da = t->n[a].depth;
    db = t->n[b].depth;
    nd.depth = (da > db ? da : db) + 1;
    return ast_push(t, &nd);
}

/* Наибольший общий делитель (алгоритм Евклида), для сокращения дробей. */
static long long ll_gcd(long long a, long long b)
{
    if (a < 0) a = -a;
    if (b < 0) b = -b;
    while (b) {
        long long t = a % b;
        a = b;
        b = t;
    }
    return a;
}

/* Рекурсивный разбор p/q; *budget — сколько узлов ещё можно посетить.
 * Ограничение важно: поддеревья в DAG общие, и без него разбор выражения
 * вида x^f(f(f(...))) с f(t) = t/t занимал бы экспоненциальное время. */
static int rational_rec(const Ast *t, int idx, long long *p, long long *q, int *budget)
{
    const Node *n;
    if (idx < 0 || --*budget < 0) return 0;
    n = &t->n[idx];
    if (n->kind == NK_NUM) {
        if (n->num == floor(n->num) && fabs(n->num) <= 1e9) {
            *p = (long long)n->num;
            *q = 1;
            return 1;
        }
        return 0;
    }
    if (n->kind == NK_UN && n->op == OP_NEG) {
        if (!rational_rec(t, n->a, p, q, budget)) return 0;
        *p = -*p;
        return 1;
    }
    if (n->kind == NK_BIN && n->op == OP_DIV) {
        long long pa, qa, pb, qb, P, Q, g;
        if (!rational_rec(t, n->a, &pa, &qa, budget) || !rational_rec(t, n->b, &pb, &qb, budget) || pb == 0)
            return 0;
        P = pa * qb; /* |pa|,|pb| ≤ 1e9, |qa|,|qb| ≤ 1e9 — произведение помещается в long long */
        Q = qa * pb;
        if (Q < 0) {
            P = -P;
            Q = -Q;
        }
        g = ll_gcd(P, Q);
        if (g > 1) {
            P /= g;
            Q /= g;
        }
        if (P > 1000000000LL || P < -1000000000LL || Q > 1000000000LL) return 0;
        *p = P;
        *q = Q;
        return 1;
    }
    return 0;
}

int ast_rational(const Ast *t, int idx, long long *p, long long *q)
{
    int budget = MAX_RATIONAL_VISIT;
    return rational_rec(t, idx, p, q, &budget);
}
