/**
 * @file libm.c
 * @brief Собственные реализации функций, где стандартная библиотека MinGW неточна.
 *
 * Принцип: значение считается в long double (64 бита мантиссы) по формуле без
 * сокращения разрядов и округляется до double один раз — ошибка ≤ 0,5 ULP плюс
 * 2⁻¹¹ ULP двойного округления.
 *
 * Тригонометрия: аргумент приводится к |r| ≤ π/4 редукцией Пейна—Ханека.
 * x = M·2^E (M — 53-битное целое) умножается на 192 нужных разряда числа 2/π
 * (таблица g_two_over_pi); разряды 2/π с весом 2^-j при j ≤ E − 2 дают в
 * произведении кратное 4 и не нужны. Из 256-битного произведения берутся 2 бита
 * номера четверти и 126 бит дробной части — этого хватает, даже когда x почти
 * кратен π/2 (для double |r| ≥ 2⁻⁶²). Так sin(1e22) и sin(1e300) правильны,
 * а libm даёт там ошибку в 10¹⁶ ULP.
 */
#include "expr/expr_internal.h"

#include <float.h>
#include <math.h>
#include <string.h>

#define PIO4_D 0.78539816339744830961566084581987572

#if defined(__SIZEOF_INT128__) && LDBL_MANT_DIG >= 64
#define HAVE_PH 1
typedef unsigned __int128 u128;

/* 64 разряда 2/π, начиная с разряда номер bit + 1 (bit — смещение от начала, с 0) */
static uint64_t tpi_bits(int bit)
{
    int w = bit >> 6, sh = bit & 63;
    uint64_t hi = g_two_over_pi[w];
    if (!sh) return hi;
    return (hi << sh) | (g_two_over_pi[w + 1] >> (64 - sh));
}

/* Редукция |x| ≥ π/4: возвращает r ∈ [−π/4, π/4] и четверть q (mod 4), x = (q + r/(π/2))·π/2 + 2πk. */
static long double reduce_ph(double x, int *q)
{
    int E, j0, s, sh, lz;
    uint64_t M, w0, w1, w2, p[4], mant, bits;
    u128 a, b, c, t, R, g;
    long double f;
    int neg;
    memcpy(&bits, &x, 8);               /* x ≥ π/4 — нормальное число */
    M = (bits & 0x000FFFFFFFFFFFFFULL) | 0x0010000000000000ULL;
    E = (int)(bits >> 52) - 1075;       /* x = M·2^E */
    j0 = E - 1 > 1 ? E - 1 : 1;         /* разряды 2/π с номером < j0 не нужны */
    w0 = tpi_bits(j0 - 1);
    w1 = tpi_bits(j0 - 1 + 64);
    w2 = tpi_bits(j0 - 1 + 128);
    /* P = M·(w0·2¹²⁸ + w1·2⁶⁴ + w2), 4 слова по 64 бита */
    a = (u128)M * w2;
    b = (u128)M * w1;
    c = (u128)M * w0;
    p[0] = (uint64_t)a;
    t = (a >> 64) + (uint64_t)b;
    p[1] = (uint64_t)t;
    t = (t >> 64) + (b >> 64) + (uint64_t)c;
    p[2] = (uint64_t)t;
    p[3] = (uint64_t)((t >> 64) + (c >> 64));
    /* значение = P·2^-s, s = j0 + 191 − E ∈ [190, 245]; окно — разряды [s+1 … s−126] */
    s = j0 + 191 - E;
    sh = s - 126;                       /* 64…119 */
    {
        int wsh = sh >> 6, bsh = sh & 63;
        uint64_t lo = p[wsh], mid = p[wsh + 1], hi = wsh + 2 < 4 ? p[wsh + 2] : 0;
        if (bsh) {
            lo = (lo >> bsh) | (mid << (64 - bsh));
            mid = (mid >> bsh) | (hi << (64 - bsh));
        }
        R = ((u128)mid << 64) | lo;
    }
    *q = (int)(R >> 126) & 3;
    g = R & (((u128)1 << 126) - 1);     /* дробная часть ·2^126 */
    neg = 0;
    if (g >> 125) {                     /* дробь ≥ 1/2 → следующая четверть, r < 0 */
        g = ((u128)1 << 126) - g;
        *q = (*q + 1) & 3;
        neg = 1;
    }
    if (g == 0) return 0.0L;
    /* нормализация: 64 значащих разряда независимо от числа ведущих нулей */
    {
        uint64_t gh = (uint64_t)(g >> 64), gl = (uint64_t)g;
        lz = gh ? __builtin_clzll(gh) : 64 + __builtin_clzll(gl);
        g <<= lz;
        mant = (uint64_t)(g >> 64);
    }
    /* f = g·2^-126 = mant·2^(-62-lz): 80-битное число собирается из полей напрямую
     * (мантисса с явной единицей, порядок со смещением 16383) — без ldexpl */
    {
        union {
            long double v;
            struct {
                uint64_t m;
                uint16_t se;
            } p;
        } u;
        memset(&u, 0, sizeof u);
        u.p.m = mant;
        u.p.se = (uint16_t)(16383 + 1 - lz);
        f = u.v;
    }
    f *= 1.57079632679489661923132169163975144L;
    return neg ? -f : f;
}
#endif

/* Ядра на |r| ≤ π/4: ряды Тейлора в long double. Остаток ряда синуса после r¹⁹/19! —
 * не больше r²¹/21! < 2·10⁻²², у косинуса после r²⁰/20! — < 5·10⁻²⁴; это меньше
 * точности long double (5·10⁻²⁰). В 5 раз быстрее инструкций x87 fsin/fcos. */
static long double k_sin(long double r)
{
    long double z = r * r;
    return r + r * z * (-1.0L / 6 + z * (1.0L / 120 + z * (-1.0L / 5040 + z * (1.0L / 362880 + z * (-1.0L / 39916800 +
           z * (1.0L / 6227020800 + z * (-1.0L / 1307674368000 + z * (1.0L / 355687428096000 +
           z * (-1.0L / 121645100408832000)))))))));
}
static long double k_cos(long double r)
{
    long double z = r * r;
    return 1.0L + z * (-0.5L + z * (1.0L / 24 + z * (-1.0L / 720 + z * (1.0L / 40320 + z * (-1.0L / 3628800 +
           z * (1.0L / 479001600 + z * (-1.0L / 87178291200 + z * (1.0L / 20922789888000 +
           z * (-1.0L / 6402373705728000 + z * (1.0L / 2432902008176640000L))))))))));
}

/* Тригонометрия в long double: which = 0 — sin, 1 — cos, 2 — tan. */
static long double trig_ld(double x, int which)
{
    double ax = fabs(x);
    long double r, v;
    int q = 0, sgn = x < 0 ? -1 : 1;
    if (!isfinite(x)) return (long double)(x - x); /* NaN */
#ifdef HAVE_PH
    if (ax > PIO4_D)
        r = reduce_ph(ax, &q);
    else
#endif
        r = ax;
    switch (which) {
    case 0: v = (q & 1) ? k_cos(r) : k_sin(r); if (q & 2) v = -v; return sgn * v;
    case 1: v = (q & 1) ? k_sin(r) : k_cos(r); if ((q + 1) & 2) v = -v; return v;
    default: v = k_sin(r) / k_cos(r); if (q & 1) v = -1.0L / v; return sgn * v;
    }
}

double fn_sin(double x) { return (double)trig_ld(x, 0); }
double fn_cos(double x) { return (double)trig_ld(x, 1); }
double fn_tan(double x) { return (double)trig_ld(x, 2); }
double fn_cot(double x) { return (double)(1.0L / trig_ld(x, 2)); }
double fn_sec(double x) { return (double)(1.0L / trig_ld(x, 1)); }
double fn_csc(double x) { return (double)(1.0L / trig_ld(x, 0)); }

/* long double-аргумент: если он точно представим в double — та же редукция */
long double ld_trig(long double x, int which)
{
    double d = (double)x;
    if ((long double)d == x) return which == 3 ? 1.0L / trig_ld(d, 2) : trig_ld(d, which);
    switch (which) {
    case 0: return sinl(x);
    case 1: return cosl(x);
    case 2: return tanl(x);
    default: return 1.0L / tanl(x);
    }
}

/* sinc x = sin x / x, sinc 0 = 1 */
double fn_sinc(double x) { return x == 0 ? 1.0 : (double)(trig_ld(x, 0) / x); }

double fn_exp(double x) { return (double)expl(x); }

/* ln|x| в long double; при x ∈ [1/2, 2] — через log1p(x − 1): разность точна,
 * и pow(1.0000001, 1e9) не теряет 17 разрядов, как powl из MinGW */
static long double ln_ld(double ax)
{
    if (ax >= 0.5 && ax <= 2) return log1pl((long double)ax - 1.0L);
    return logl((long double)ax);
}

/* x^y = e^(y·ln x) в long double, одно округление; особые случаи — как у pow */
double fn_pow(double x, double y)
{
    int neg = 0;
    double r;
    if (y == 0) return 1.0;
    if (!isfinite(x) || !isfinite(y) || x == 0 || x == 1) return pow(x, y);
    if (y == floor(y) && fabs(y) <= 64) {
        /* целая степень: возведение в квадрат в long double (≤ 12 умножений,
         * ошибка ≤ 12·2⁻⁶⁴) и одно округление — в 10 раз быстрее e^(y·ln x) */
        long double b = x, acc = 1.0L;
        unsigned n = (unsigned)fabs(y);
        while (n) {
            if (n & 1) acc *= b;
            b *= b;
            n >>= 1;
        }
        return (double)(y < 0 ? 1.0L / acc : acc);
    }
    if (x < 0) {
        if (y != floor(y)) return NAN;
        neg = fmod(y, 2.0) != 0; /* нечётная целая степень */
        x = -x;
    }
    r = (double)expl((long double)y * ln_ld(x));
    return neg ? -r : r;
}

/* root(x, n) = x^(1/n) без округления 1/n; при нечётном целом n — вещественный корень и для x < 0 */
double fn_root(double x, double n)
{
    int odd;
    double r;
    if (x != x || n != n) return x + n;
    if (n == 0) return NAN;
    odd = n == floor(n) && fmod(n, 2.0) != 0;
    if (x < 0 && !odd) return NAN;
    if (x == 0 || !isfinite(x) || !isfinite(n)) return pow(fabs(x), 1.0 / n) * (x < 0 ? -1 : 1);
    r = (double)expl(ln_ld(fabs(x)) / (long double)n);
    return x < 0 ? -r : r;
}
long double ld_root(long double x, long double n)
{
    int odd = n == floorl(n) && fmodl(n, 2.0L) != 0;
    long double r;
    if (x < 0 && !odd) return NAN;
    r = powl(fabsl(x), 1.0L / n);
    return x < 0 ? -r : r;
}
double fn_logb(double b, double x) { return (double)(logl(x) / logl(b)); }

/* acosh x = log1p(t + √(2t + t²)), t = x − 1: при x ≈ 1 разность x − 1 точна */
double fn_acosh(double x)
{
    long double t;
    if (!(x >= 1)) return x != x ? x : NAN;
    t = (long double)x - 1.0L;
    if (x < 2) return (double)log1pl(t + sqrtl(2 * t + t * t));
    return (double)logl((long double)x + sqrtl((long double)x * x - 1.0L));
}

/* Округление «половина — от нуля» без ошибки x + 0.5 (0.49999999999999994 → 0) */
double fn_round(double x)
{
    double r;
    if (!isfinite(x)) return x;
    r = trunc(x);
    if (fabs(x - r) >= 0.5) r += copysign(1.0, x); /* x − trunc(x) вычисляется точно */
    return r;
}

double fn_gamma(double x) { return (double)tgammal((long double)x); }

/* n! для целых 0…170 — по таблице (до 22! точно), иначе Γ(x + 1) */
double fn_fact(double x)
{
    if (x == floor(x) && x >= 0 && x <= 170) return g_fact[(int)x];
    return (double)tgammal((long double)x + 1.0L);
}
