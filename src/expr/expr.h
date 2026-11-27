/*
 * expr.h — парсер математических выражений, компилятор в байткод и вычислитель.
 *
 * Конвейер:  текст  ->  лексер  ->  парсер (AST)  ->  подстановка пользовательских
 *            определений  ->  символьное дифференцирование  ->  компиляция в
 *            линейный регистровый байткод (свёртка констант, CSE, распределение
 *            регистров)  ->  виртуальная машина (скалярный и пакетный режимы,
 *            режим с оценкой погрешности округления).
 *
 * Никаких сторонних библиотек: только стандартная библиотека C (math.h).
 * Разбор многострочного документа (виды строк, определения) — expr/document.h.
 */
#ifndef EXPR_H
#define EXPR_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Слоты переменных программы. У явной функции y=f(x) и x=g(y)
 * независимая переменная всегда лежит в слоте 0. */
enum { EXPR_SLOT0 = 0, EXPR_SLOT1 = 1 };

typedef struct Program Program;     /* скомпилированное выражение (только чтение, потокобезопасно) */
typedef struct Evaluator Evaluator; /* рабочие регистры для вычисления (по одному на поток) */

/* Описание ошибки разбора/компиляции. pos/len — смещение в байтах внутри строки. */
typedef struct ExprError {
    int pos;
    int len;
    char msg[256]; /* UTF-8, по-русски */
} ExprError;

/* Компиляция одиночного выражения от x (слот 0) и y (слот 1) — для тестов и утилит.
 * deriv_var: -1 — само выражение, 0 — d/dx, 1 — d/dy. Возвращает NULL при ошибке. */
Program *expr_compile(const char *src, int deriv_var, ExprError *err);

void prog_free(Program *p);
int prog_uses_var(const Program *p, int slot);     /* зависит ли от переменной слота */
int prog_is_const(const Program *p, double *value); /* 1, если выражение — константа */
int prog_size(const Program *p);                     /* число инструкций */
int prog_regs(const Program *p);                     /* число регистров */
/* Текстовый дамп байткода (для отладки/отчёта). Возвращает длину. */
int prog_dump(const Program *p, char *buf, int cap);

Evaluator *ev_new(const Program *p);
void ev_free(Evaluator *e);

/* Скалярное вычисление. */
double ev_eval(Evaluator *e, double s0, double s1);

/* Пакетное вычисление: переменная слота var пробегает массив t[0..n),
 * другой слот фиксирован значением other. Результат в out[0..n). */
void ev_eval_batch(Evaluator *e, int var, const double *t, double other, double *out, int n);

/* Вычисление с оценкой погрешности (running error analysis):
 * e0/e1 — абсолютные погрешности входов; в *err возвращается строгая
 * (в первом порядке) оценка абсолютной погрешности результата, включающая
 * ошибки округления всех операций. */
double ev_eval_err(Evaluator *e, double s0, double e0, double s1, double e1, double *err);

/* Вычисление в повышенной точности (long double; на GCC/x86 — 64 бита мантиссы).
 * Константы программы — те же double. Используется при финальном выборе корня. */
long double ev_eval_ld(Evaluator *e, double s0, double s1);

/* Набор векторных инструкций пакетного режима: "AVX", "SSE2" или "нет"
 * (ядра на ассемблере, expr/vm_x64.S; GRAPHER_NO_SIMD=1 — отключить). */
const char *ev_simd_name(void);

#ifdef __cplusplus
}
#endif
#endif /* EXPR_H */
