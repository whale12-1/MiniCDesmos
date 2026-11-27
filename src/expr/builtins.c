#include "expr/expr_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

const FuncDef g_funcs[] = {
    {"sin", OP_SIN, FK_UN, 1, 1},       {"cos", OP_COS, FK_UN, 1, 1},
    {"tan", OP_TAN, FK_UN, 1, 1},       {"tg", OP_TAN, FK_UN, 1, 1},
    {"cot", OP_COT, FK_UN, 1, 1},       {"ctg", OP_COT, FK_UN, 1, 1},
    {"cotan", OP_COT, FK_UN, 1, 1},     {"sec", OP_SEC, FK_UN, 1, 1},
    {"csc", OP_CSC, FK_UN, 1, 1},       {"cosec", OP_CSC, FK_UN, 1, 1},
    {"asin", OP_ASIN, FK_UN, 1, 1},     {"arcsin", OP_ASIN, FK_UN, 1, 1},
    {"acos", OP_ACOS, FK_UN, 1, 1},     {"arccos", OP_ACOS, FK_UN, 1, 1},
    {"atan", OP_ATAN, FK_UN, 1, 1},     {"arctan", OP_ATAN, FK_UN, 1, 1},
    {"arctg", OP_ATAN, FK_UN, 1, 1},    {"acot", OP_ACOT, FK_UN, 1, 1},
    {"arccot", OP_ACOT, FK_UN, 1, 1},   {"arcctg", OP_ACOT, FK_UN, 1, 1},
    {"sinh", OP_SINH, FK_UN, 1, 1},     {"sh", OP_SINH, FK_UN, 1, 1},
    {"cosh", OP_COSH, FK_UN, 1, 1},     {"ch", OP_COSH, FK_UN, 1, 1},
    {"tanh", OP_TANH, FK_UN, 1, 1},     {"th", OP_TANH, FK_UN, 1, 1},
    {"coth", OP_COTH, FK_UN, 1, 1},     {"cth", OP_COTH, FK_UN, 1, 1},
    {"asinh", OP_ASINH, FK_UN, 1, 1},   {"arsinh", OP_ASINH, FK_UN, 1, 1},
    {"arcsinh", OP_ASINH, FK_UN, 1, 1}, {"acosh", OP_ACOSH, FK_UN, 1, 1},
    {"arcosh", OP_ACOSH, FK_UN, 1, 1},  {"arccosh", OP_ACOSH, FK_UN, 1, 1},
    {"atanh", OP_ATANH, FK_UN, 1, 1},   {"artanh", OP_ATANH, FK_UN, 1, 1},
    {"arctanh", OP_ATANH, FK_UN, 1, 1}, {"exp", OP_EXP, FK_UN, 1, 1},
    {"ln", OP_LN, FK_UN, 1, 1},         {"lg", OP_LG, FK_UN, 1, 1},
    {"log10", OP_LG, FK_UN, 1, 1},      {"log2", OP_LOG2, FK_UN, 1, 1},
    {"log", OP_LOGB, FK_LOG, 1, 2},     {"sqrt", OP_SQRT, FK_UN, 1, 1},
    {"cbrt", OP_CBRT, FK_UN, 1, 1},     {"abs", OP_ABS, FK_UN, 1, 1},
    {"sign", OP_SIGN, FK_UN, 1, 1},     {"sgn", OP_SIGN, FK_UN, 1, 1},
    {"floor", OP_FLOOR, FK_UN, 1, 1},   {"ceil", OP_CEIL, FK_UN, 1, 1},
    {"round", OP_ROUND, FK_UN, 1, 1},   {"trunc", OP_TRUNC, FK_UN, 1, 1},
    {"gamma", OP_GAMMA, FK_UN, 1, 1},   {"fact", OP_FACT, FK_UN, 1, 1},
    {"factorial", OP_FACT, FK_UN, 1, 1},{"min", OP_MIN, FK_MINMAX, 2, MAX_ARGS},
    {"max", OP_MAX, FK_MINMAX, 2, MAX_ARGS}, {"mod", OP_MOD, FK_BIN, 2, 2},
    {"atan2", OP_ATAN2, FK_BIN, 2, 2},  {"hypot", OP_HYPOT, FK_BIN, 2, 2},
    {"pow", OP_POW, FK_POW, 2, 2},      {"root", OP_POW, FK_ROOT, 2, 2},
    {"erf", OP_ERF, FK_UN, 1, 1},       {"sinc", OP_SINC, FK_UN, 1, 1},
    {"clamp", OP_MIN, FK_CLAMP, 3, 3},
};
const int g_nfuncs = (int)(sizeof g_funcs / sizeof g_funcs[0]);

const ConstDef g_consts[] = {{"pi", PI_D}, {"e", E_D}, {"tau", TAU_D}};
const int g_nconsts = (int)(sizeof g_consts / sizeof g_consts[0]);

static int name_eq(const char *s, int len, const char *z)
{
    int zl = (int)strlen(z);
    return zl == len && memcmp(s, z, (size_t)len) == 0;
}
int find_func(const char *s, int len)
{
    int i;
    for (i = 0; i < NFUNCS; i++)
        if (name_eq(s, len, g_funcs[i].name)) return i;
    return -1;
}
int find_const(const char *s, int len)
{
    int i;
    for (i = 0; i < NCONSTS; i++)
        if (name_eq(s, len, g_consts[i].name)) return i;
    return -1;
}
