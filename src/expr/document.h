/*
 * document.h — многострочный документ: разбиение на строки, определения
 * констант и функций пользователя, классификация строк (явная функция y(x),
 * x(y), неявное уравнение, константа) и компиляция f, f′ (и ∂F/∂y).
 */
#ifndef EXPR_DOCUMENT_H
#define EXPR_DOCUMENT_H

#include "expr/expr.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EXPR_MAX_LINE 4096 /* максимальная длина строки ввода в байтах */

/* Вид строки документа */
typedef enum {
    EL_EMPTY = 0,   /* пустая строка или комментарий */
    EL_CONST,       /* определение константы:  a = 2.5        (не рисуется) */
    EL_FUNC_X,      /* явная функция:          y = f(x), f(x) = ..., sin(x) */
    EL_FUNC_Y,      /* функция от y:           x = g(y)                     */
    EL_IMPLICIT     /* неявное уравнение:      F(x, y) = G(x, y)            */
} ExprLineKind;

typedef struct ExprLine {
    ExprLineKind kind;
    int line;          /* номер строки в документе (с 0) */
    int src_off;       /* смещение начала строки в документе (байты UTF-8) */
    int src_len;       /* длина строки в байтах */
    char *text;        /* строка без комментария и крайних пробелов (UTF-8) */
    char name[40];     /* имя функции для "f(x) = ..." или имя константы */

    /* EL_FUNC_X / EL_FUNC_Y: f — значение, df — производная по независимой
     *                         переменной (слот 0).
     * EL_IMPLICIT:            f = F(x,y) (x — слот 0, y — слот 1),
     *                         df = dF/dx, dfy = dF/dy. */
    Program *f, *df, *dfy;

    int has_error;
    ExprError err;
} ExprLine;

typedef struct ExprDoc {
    ExprLine *lines;
    int count;
} ExprDoc;

/* Разбирает многострочный документ (UTF-8, строки разделены \n или \r\n).
 * Возвращает число строк с ошибками. doc всегда заполняется и должен быть
 * освобождён expr_doc_free(). */
int expr_doc_parse(const char *text, ExprDoc *doc);
void expr_doc_free(ExprDoc *doc);

#ifdef __cplusplus
}
#endif
#endif /* EXPR_DOCUMENT_H */
