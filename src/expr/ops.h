#ifndef EXPR_OPS_H
#define EXPR_OPS_H

#include <float.h>
#include <math.h>

#define PI_D 3.141592653589793238462643383279502884
#define E_D 2.718281828459045235360287471352662498
#define TAU_D 6.283185307179586476925286766559005768

/* ---- libm.c: функции с одним округлением (тригонометрия — с редукцией Пейна—Ханека) ---- */
double fn_sin(double x);
double fn_cos(double x);
double fn_tan(double x);
double fn_cot(double x);
double fn_sec(double x);
double fn_csc(double x);
double fn_exp(double x);
double fn_pow(double x, double y);
double fn_logb(double b, double x);
double fn_acosh(double x);
double fn_round(double x);
double fn_gamma(double x);
double fn_fact(double x);
double fn_sinc(double x);
double fn_root(double x, double n);
long double ld_root(long double x, long double n);
long double ld_trig(long double x, int which); /* 0 sin, 1 cos, 2 tan, 3 cot */

/* ---- mathtab.c (tools/gen_tables.py) ---- */
extern const unsigned long long g_two_over_pi[20];
extern const double g_fact[171];

/* ======================================================================
 *  Реализация операций (единая для свёртки констант, скалярной и
 *  пакетной VM — гарантирует бит-идентичные результаты)
 * ====================================================================== */

static inline double fn_acot(double x)
{
    /* arcctg x ∈ (0, π); формула без катастрофического сокращения */
    if (x > 0) return atan(1.0 / x);
    if (x < 0) return PI_D + atan(1.0 / x);
    if (x == 0) return PI_D / 2;
    return x; /* NaN */
}
static inline double fn_sign(double x) { return x > 0 ? 1.0 : (x < 0 ? -1.0 : x); }
static inline double fn_min(double a, double b)
{
    if (a != a || b != b) return a + b; /* NaN распространяется */
    return a < b ? a : b;
}
static inline double fn_max(double a, double b)
{
    if (a != a || b != b) return a + b;
    return a > b ? a : b;
}
static inline double fn_mod(double a, double b)
{
    /* математический остаток со знаком делителя; fmod точен */
    double r = fmod(a, b);
    if (r != 0.0 && ((r < 0) != (b < 0))) r += b;
    return r;
}
/* |a|^(p/q), где p/q = ehi + elo — показатель в виде пары double
 * (ehi = fl(p/q), elo — остаток). Поправка r·elo·ln|a| устраняет ошибку
 * округления самого показателя: (-8)^(2/3) = 4 ровно, а не 3.9999999999999996.
 * odd != 0 — знак результата следует знаку a (вещественный корень нечётной степени). */
static inline double fn_rpow(double a, double ehi, double elo, int odd)
{
    double aa = fabs(a), r;
#if LDBL_MANT_DIG >= 64
    /* 64-битная мантисса: показатель ehi+elo представлен точнее double,
     * результат округляется до double один раз */
    r = (double)powl((long double)aa, (long double)ehi + (long double)elo);
#else
    r = pow(aa, ehi);
    if (elo != 0 && r != 0 && isfinite(r) && aa != 1) r += r * (elo * log(aa));
#endif
    return (odd && a < 0) ? -r : r;
}

/* Те же операции в long double (64 бита мантиссы на GCC/x86) — для ev_eval_ld. */
static inline long double ld_acot(long double x)
{
    const long double pi = 3.14159265358979323846264338327950288L;
    if (x > 0) return atanl(1.0L / x);
    if (x < 0) return pi + atanl(1.0L / x);
    if (x == 0) return pi / 2;
    return x;
}
static inline long double ld_sign(long double x) { return x > 0 ? 1.0L : (x < 0 ? -1.0L : x); }
static inline long double ld_min(long double a, long double b) { return (a != a || b != b) ? a + b : (a < b ? a : b); }
static inline long double ld_max(long double a, long double b) { return (a != a || b != b) ? a + b : (a > b ? a : b); }
static inline long double ld_mod(long double a, long double b)
{
    long double r = fmodl(a, b);
    if (r != 0 && ((r < 0) != (b < 0))) r += b;
    return r;
}
static inline long double ld_rpow(long double a, long double ehi, long double elo, int odd)
{
    long double r = powl(fabsl(a), ehi + elo);
    return (odd && a < 0) ? -r : r;
}
/* x^(p/q) с чётным q: при x < 0 вне области определения */
static inline double fn_rpow_pos(double a, double ehi, double elo) { return a < 0 ? NAN : fn_rpow(a, ehi, elo, 0); }
static inline long double ld_rpow_pos(long double a, long double ehi, long double elo)
{
    return a < 0 ? NAN : ld_rpow(a, ehi, elo, 0);
}
static inline long double ld_acosh(long double x)
{
    long double t = x - 1.0L;
    return x < 2 ? log1pl(t + sqrtl(2 * t + t * t)) : acoshl(x);
}
static inline long double ld_fact(long double x)
{
    return (x == floorl(x) && x >= 0 && x <= 170) ? (long double)g_fact[(int)x] : tgammal(x + 1.0L);
}
static inline long double ld_sinc(long double x) { return x == 0 ? 1.0L : ld_trig(x, 0) / x; }

/* Таблица операций: X(опкод, имя для дампа, выражение в double, выражение в long double).
 * Операнды — x, y, z. Новая встроенная функция добавляется одной строкой здесь
 * (плюс запись в builtins.c и правило в deriv.c). */
#define UNARY_OPS(X)                                        \
    X(NEG, "neg", -(x), -(x))                               \
    X(ABS, "abs", fabs(x), fabsl(x))                        \
    X(SQR, "sqr", (x) * (x), (x) * (x))                     \
    X(RECIP, "recip", 1.0 / (x), 1.0L / (x))                \
    X(SQRT, "sqrt", sqrt(x), sqrtl(x))                      \
    X(CBRT, "cbrt", cbrt(x), cbrtl(x))                      \
    X(EXP, "exp", fn_exp(x), expl(x)) \
    X(LN, "ln", log(x), logl(x))                            \
    X(LG, "lg", log10(x), log10l(x))                        \
    X(LOG2, "log2", log2(x), log2l(x))                      \
    X(SIN, "sin", fn_sin(x), ld_trig(x, 0)) \
    X(COS, "cos", fn_cos(x), ld_trig(x, 1)) \
    X(TAN, "tan", fn_tan(x), ld_trig(x, 2)) \
    X(COT, "cot", fn_cot(x), ld_trig(x, 3)) \
    X(SEC, "sec", fn_sec(x), 1.0L / ld_trig(x, 1)) \
    X(CSC, "csc", fn_csc(x), 1.0L / ld_trig(x, 0)) \
    X(ASIN, "asin", asin(x), asinl(x))                      \
    X(ACOS, "acos", acos(x), acosl(x))                      \
    X(ATAN, "atan", atan(x), atanl(x))                      \
    X(ACOT, "acot", fn_acot(x), ld_acot(x))                 \
    X(SINH, "sinh", sinh(x), sinhl(x))                      \
    X(COSH, "cosh", cosh(x), coshl(x))                      \
    X(TANH, "tanh", tanh(x), tanhl(x))                      \
    X(COTH, "coth", 1.0 / tanh(x), 1.0L / tanhl(x))         \
    X(ASINH, "asinh", asinh(x), asinhl(x))                  \
    X(ACOSH, "acosh", fn_acosh(x), ld_acosh(x)) \
    X(ATANH, "atanh", atanh(x), atanhl(x))                  \
    X(FLOOR, "floor", floor(x), floorl(x))                  \
    X(CEIL, "ceil", ceil(x), ceill(x))                      \
    X(ROUND, "round", fn_round(x), roundl(x)) \
    X(TRUNC, "trunc", trunc(x), truncl(x))                  \
    X(SIGN, "sign", fn_sign(x), ld_sign(x))                 \
    X(GAMMA, "gamma", fn_gamma(x), tgammal(x)) \
    X(FACT, "fact", fn_fact(x), ld_fact(x)) \
    X(ERF, "erf", erf(x), erfl(x)) \
    X(SINC, "sinc", fn_sinc(x), ld_sinc(x))

#define BINARY_OPS(X)                                       \
    X(ADD, "add", (x) + (y), (x) + (y))                     \
    X(SUB, "sub", (x) - (y), (x) - (y))                     \
    X(MUL, "mul", (x) * (y), (x) * (y))                     \
    X(DIV, "div", (x) / (y), (x) / (y))                     \
    X(POW, "pow", fn_pow(x, y), powl(x, y)) \
    X(ATAN2, "atan2", atan2(x, y), atan2l(x, y))            \
    X(MIN, "min", fn_min(x, y), ld_min(x, y))               \
    X(MAX, "max", fn_max(x, y), ld_max(x, y))               \
    X(MOD, "mod", fn_mod(x, y), ld_mod(x, y))               \
    X(HYPOT, "hypot", hypot(x, y), hypotl(x, y))            \
    X(LOGB, "logb", fn_logb(x, y), logl(y) / logl(x)) \
    X(ROOT, "root", fn_root(x, y), ld_root(x, y))

/* трёхоперандные: x — основание, y и z — старшая и младшая части показателя */
#define TERNARY_OPS(X)                                                  \
    X(RPOWO, "rpow_odd", fn_rpow(x, y, z, 1), ld_rpow(x, y, z, 1))      \
    X(RPOWE, "rpow_even", fn_rpow(x, y, z, 0), ld_rpow(x, y, z, 0)) \
    X(RPOWP, "rpow_pos", fn_rpow_pos(x, y, z), ld_rpow_pos(x, y, z))

enum {
#define X(n, s, e, l) OP_##n,
    UNARY_OPS(X)
    OP_UNARY_END,
    BINARY_OPS(X)
    OP_BINARY_END,
    TERNARY_OPS(X)
#undef X
    OP_COUNT
};


static inline double op_tern(int op, double x, double y, double z)
{
    switch (op) {
#define X(n, s, e, l) \
    case OP_##n: return (e);
        TERNARY_OPS(X)
#undef X
    default: return NAN;
    }
}
static inline int op_is_ternary(int op) { return op > OP_BINARY_END && op < OP_COUNT; }

static inline double op_un(int op, double x)
{
    switch (op) {
#define X(n, s, e, l) \
    case OP_##n: return (e);
        UNARY_OPS(X)
#undef X
    default: return NAN;
    }
}

static inline double op_bin(int op, double x, double y)
{
    switch (op) {
#define X(n, s, e, l) \
    case OP_##n: return (e);
        BINARY_OPS(X)
#undef X
    default: return NAN;
    }
}

static inline int op_is_unary(int op) { return op < OP_UNARY_END; }

#endif /* EXPR_OPS_H */
