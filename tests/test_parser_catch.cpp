/* test_parser_catch.cpp — тесты языка выражений на Catch2 v2.
 *
 * Проверяется публичный API слоя expr (expr/expr.h, expr/document.h):
 * разбор и приоритеты операций, неявное умножение и юникод-запись, встроенные
 * функции, рациональные степени, тексты и позиции ошибок, классификация строк
 * документа, подстановка определений, производные, свойства программы,
 * пакетный режим, оценка погрешности и устойчивость к мусорному вводу.
 *
 * Сборка: cmake --build build --target test_parser && ctest -R parser
 * (Catch2 v2.13.10, single header: third_party/catch2/catch.hpp)
 */
#define CATCH_CONFIG_MAIN
#include "catch.hpp"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "expr/document.h"
#include "expr/expr.h"
#include "numeric/numeric.h"
#include "scene/scene.h"

namespace {

const double PI = 3.14159265358979323846;
using Catch::Detail::Approx;

/* Результат компиляции: программа (может быть nullptr) и описание ошибки. */
struct Compiled {
    Program *p;
    ExprError err;
    Compiled() : p(nullptr) { std::memset(&err, 0, sizeof err); }
    ~Compiled() { prog_free(p); }
    Compiled(const Compiled &) = delete;
    Compiled &operator=(const Compiled &) = delete;
    Compiled(Compiled &&o) noexcept : p(o.p), err(o.err) { o.p = nullptr; }
};

Compiled compile(const char *src, int deriv_var = -1)
{
    Compiled c;
    c.p = expr_compile(src, deriv_var, &c.err);
    return c;
}

/* Значение выражения от x и y; REQUIRE падает, если выражение не разобралось. */
double eval(const char *src, double x, double y = 0.0)
{
    Compiled c = compile(src);
    REQUIRE(c.p != nullptr);
    Evaluator *ev = ev_new(c.p);
    REQUIRE(ev != nullptr);
    double v = ev_eval(ev, x, y);
    ev_free(ev);
    return v;
}

bool contains(const char *hay, const char *needle) { return std::strstr(hay, needle) != nullptr; }

/* Разбор документа и освобождение — через RAII. */
struct Doc {
    ExprDoc d;
    int errors;
    explicit Doc(const char *text) : errors(expr_doc_parse(text, &d)) {}
    ~Doc() { expr_doc_free(&d); }
    Doc(const Doc &) = delete;
    Doc &operator=(const Doc &) = delete;
};

} // namespace

/* ===================== 1. числа и константы ===================== */

TEST_CASE("числа: десятичные, экспоненциальная запись, знак", "[parser][numbers]")
{
    CHECK(eval("2", 0) == 2.0);
    CHECK(eval("0.5", 0) == 0.5);
    CHECK(eval(".25", 0) == 0.25);
    CHECK(eval("1e3", 0) == 1000.0);
    CHECK(eval("1.5E-2", 0) == 0.015);
    CHECK(eval("-2.5", 0) == -2.5);
    CHECK(eval("+3", 0) == 3.0);
    CHECK(eval("0", 0) == 0.0);
}

TEST_CASE("константы pi, e, tau", "[parser][constants]")
{
    CHECK(eval("pi", 0) == Approx(PI).epsilon(1e-15));
    CHECK(eval("e", 0) == Approx(std::exp(1.0)).epsilon(1e-15));
    CHECK(eval("tau", 0) == Approx(2 * PI).epsilon(1e-15));
    CHECK(eval("2pi", 0) == Approx(2 * PI).epsilon(1e-15));
    CHECK(eval("pi/2", 0) == Approx(PI / 2).epsilon(1e-15));
}

/* ===================== 2. приоритеты и ассоциативность ===================== */

TEST_CASE("арифметика: приоритеты, скобки, унарный минус", "[parser][precedence]")
{
    CHECK(eval("2+3*4", 0) == 14.0);
    CHECK(eval("(2+3)*4", 0) == 20.0);
    CHECK(eval("1-2-3", 0) == -4.0); /* левая ассоциативность */
    CHECK(eval("8/4/2", 0) == 1.0);
    CHECK(eval("2-3*4+5", 0) == -5.0);
    CHECK(eval("-2^2", 0) == -4.0); /* унарный минус слабее степени */
    CHECK(eval("(-2)^2", 0) == 4.0);
    CHECK(eval("2*-3", 0) == -6.0);
    CHECK(eval("--3", 0) == 3.0);
    CHECK(eval("1/2/2", 0) == 0.25);
}

TEST_CASE("степень: правая ассоциативность и отрицательный показатель", "[parser][power]")
{
    CHECK(eval("2^3^2", 0) == 512.0); /* 2^(3^2), а не (2^3)^2 = 64 */
    CHECK(eval("(2^3)^2", 0) == 64.0);
    CHECK(eval("2^-1", 0) == 0.5);
    CHECK(eval("2^(-1)", 0) == 0.5);
    CHECK(eval("9^0.5", 0) == 3.0);
    CHECK(eval("4^0.5", 0) == 2.0);
}

TEST_CASE("факториал и модуль", "[parser][postfix]")
{
    CHECK(eval("0!", 0) == 1.0);
    CHECK(eval("1!", 0) == 1.0);
    CHECK(eval("5!", 0) == 120.0);
    CHECK(eval("3!+2", 0) == 8.0);
    CHECK(eval("|x|", -4.0) == 4.0);
    CHECK(eval("|-3.5|", 0) == 3.5);
    CHECK(eval("|x-2|", 5.0) == 3.0);
    CHECK(eval("||-2|-3|", 0) == 1.0);
}

/* ===================== 3. неявное умножение ===================== */

TEST_CASE("неявное умножение: число, имя, скобки", "[parser][implicit]")
{
    CHECK(eval("2x", 3.0) == 6.0);
    CHECK(eval("2 x", 3.0) == 6.0);
    CHECK(eval("3sin(0)", 0) == 0.0);
    CHECK(eval("(x+1)(x-1)", 2.0) == 3.0);
    CHECK(eval("2(x+1)", 3.0) == 8.0);
    CHECK(eval("2 (x+1)", 3.0) == 8.0);
    CHECK(eval("xy", 2.0, 5.0) == 10.0);
    CHECK(eval("x y", 2.0, 5.0) == 10.0);
    CHECK(eval("2xe^x", 1.0) == Approx(2 * std::exp(1.0)).epsilon(1e-14));
}

TEST_CASE("неявное умножение: степень относится к последнему множителю", "[parser][implicit]")
{
    /* README: xy^2 = x·y², 2x^2 = 2·x², а не (2x)² */
    CHECK(eval("xy^2", 2.0, 3.0) == 18.0);
    CHECK(eval("2x^2", 3.0) == 18.0);
    CHECK(eval("2x^2", -3.0) == 18.0);
    CHECK(eval("x^2y", 2.0, 3.0) == 12.0);
}

/* ===================== 4. юникод-запись ===================== */

TEST_CASE("юникод: x², √x, π, ·, ×, −", "[parser][unicode]")
{
    CHECK(eval("x\xC2\xB2", 3.0) == 9.0);                          /* x² */
    CHECK(eval("\xE2\x88\x9Ax", 9.0) == 3.0);                      /* √x */
    CHECK(eval("\xE2\x88\x9A(x+7)", 2.0) == 3.0);
    CHECK(eval("2\xC2\xB7x", 3.0) == 6.0);                         /* 2·x */
    CHECK(eval("3\xC3\x97x", 3.0) == 9.0);                         /* 3×x */
    CHECK(eval("5\xE2\x88\x92" "3", 0) == 2.0);                    /* 5−3, U+2212 */
    CHECK(eval("\xCF\x80", 0) == Approx(PI).epsilon(1e-15)); /* π */
}

TEST_CASE("sin^2(x): степень функции", "[parser][power]")
{
    CHECK(eval("sin^2(pi/2)", 0) == Approx(1.0).epsilon(1e-9));
    CHECK(eval("sin^2(0)", 0) == Approx(0.0).margin(1e-12));
    CHECK(eval("cos^2(x)+sin^2(x)", 0.7) == Approx(1.0).epsilon(1e-12));
}

/* ===================== 5. встроенные функции ===================== */

TEST_CASE("тригонометрия: sin..csc и обратные", "[parser][functions]")
{
    CHECK(eval("sin(0)", 0) == 0.0);
    CHECK(eval("sin(pi/2)", 0) == Approx(1.0).epsilon(1e-15));
    CHECK(eval("cos(0)", 0) == 1.0);
    CHECK(eval("tan(pi/4)", 0) == Approx(1.0).epsilon(1e-15));
    CHECK(eval("cot(pi/4)", 0) == Approx(1.0).epsilon(1e-15));
    CHECK(eval("sec(0)", 0) == 1.0);
    CHECK(eval("csc(pi/2)", 0) == Approx(1.0).epsilon(1e-15));
    CHECK(eval("tg(x)", PI / 4) == Approx(1.0).epsilon(1e-15)); /* tg = tan */
    CHECK(eval("asin(1)", 0) == Approx(PI / 2).epsilon(1e-15));
    CHECK(eval("acos(0)", 0) == Approx(PI / 2).epsilon(1e-15));
    CHECK(eval("atan(1)", 0) == Approx(PI / 4).epsilon(1e-15));
    CHECK(eval("arcsin(1)", 0) == Approx(PI / 2).epsilon(1e-15));
}

TEST_CASE("тригонометрия: редукция аргумента на больших |x|", "[parser][functions]")
{
    /* Проверяем не эталон libm (она ошибается на 1e22), а тождество. */
    double s = eval("sin(1e22)", 0);
    double c = eval("cos(1e22)", 0);
    CHECK(std::fabs(s) <= 1.0);
    CHECK(std::fabs(c) <= 1.0);
    CHECK(s * s + c * c == Approx(1.0).epsilon(1e-12));
    CHECK(eval("sin(1e300)", 0) == eval("sin(1e300)", 0)); /* детерминированность */
}

TEST_CASE("гиперболические функции и их обратные", "[parser][functions]")
{
    CHECK(eval("sinh(0)", 0) == 0.0);
    CHECK(eval("cosh(0)", 0) == 1.0);
    CHECK(eval("tanh(0)", 0) == 0.0);
    CHECK(eval("sinh(1)", 0) == Approx(std::sinh(1.0)).epsilon(1e-15));
    CHECK(eval("asinh(1)", 0) == Approx(std::asinh(1.0)).epsilon(1e-15));
    CHECK(eval("acosh(2)", 0) == Approx(std::acosh(2.0)).epsilon(1e-15));
    CHECK(eval("atanh(0.5)", 0) == Approx(std::atanh(0.5)).epsilon(1e-15));
    CHECK(eval("sh(x)", 0.3) == Approx(std::sinh(0.3)).epsilon(1e-15)); /* sh = sinh */
}

TEST_CASE("экспонента, логарифмы, корни, atan2/hypot", "[parser][functions]")
{
    CHECK(eval("exp(0)", 0) == 1.0);
    CHECK(eval("exp(1)", 0) == Approx(std::exp(1.0)).epsilon(1e-15));
    CHECK(eval("ln(e)", 0) == Approx(1.0).epsilon(1e-15));
    CHECK(eval("log(e)", 0) == Approx(1.0).epsilon(1e-15)); /* log(x) = ln x */
    CHECK(eval("lg(1000)", 0) == Approx(3.0).epsilon(1e-15));
    CHECK(eval("log2(8)", 0) == Approx(3.0).epsilon(1e-15));
    CHECK(eval("log(10,1000)", 0) == Approx(3.0).epsilon(1e-15));
    CHECK(eval("sqrt(2)", 0) == Approx(std::sqrt(2.0)).epsilon(1e-15));
    CHECK(eval("cbrt(-8)", 0) == -2.0);
    CHECK(eval("root(27,3)", 0) == Approx(3.0).epsilon(1e-14));
    CHECK(eval("pow(2,10)", 0) == 1024.0);
    CHECK(eval("hypot(3,4)", 0) == 5.0);
    CHECK(eval("atan2(1,1)", 0) == Approx(PI / 4).epsilon(1e-15));
}

TEST_CASE("округление, знак, min/max/clamp/mod", "[parser][functions]")
{
    CHECK(eval("abs(-3)", 0) == 3.0);
    CHECK(eval("sign(-2)", 0) == -1.0);
    CHECK(eval("sign(0)", 0) == 0.0);
    CHECK(eval("floor(-1.5)", 0) == -2.0);
    CHECK(eval("ceil(-1.5)", 0) == -1.0);
    CHECK(eval("trunc(-1.9)", 0) == -1.0);
    CHECK(eval("round(2.4)", 0) == 2.0);
    CHECK(eval("round(2.6)", 0) == 3.0);
    CHECK(eval("mod(10,3)", 0) == 1.0);
    CHECK(eval("min(3,5)", 0) == 3.0);
    CHECK(eval("max(3,5)", 0) == 5.0);
    CHECK(eval("clamp(10,0,1)", 0) == 1.0);
    CHECK(eval("clamp(-10,0,1)", 0) == 0.0);
    CHECK(eval("clamp(0.5,0,1)", 0) == 0.5);
}

TEST_CASE("gamma, факториал, erf, sinc", "[parser][functions]")
{
    CHECK(eval("gamma(5)", 0) == Approx(24.0).epsilon(1e-13));
    CHECK(eval("gamma(0.5)", 0) == Approx(std::sqrt(PI)).epsilon(1e-13));
    CHECK(eval("170!", 0) > 0.0);
    CHECK(eval("fact(6)", 0) == 720.0);
    CHECK(eval("erf(0)", 0) == 0.0);
    CHECK(eval("erf(1)", 0) == Approx(std::erf(1.0)).epsilon(1e-12));
    CHECK(eval("sinc(0)", 0) == 1.0);
}

/* ===================== 6. рациональные степени ===================== */

TEST_CASE("рациональные степени: вещественный корень при x < 0", "[parser][power]")
{
    CHECK(eval("(-8)^(2/3)", 0) == 4.0);
    CHECK(eval("(-8)^(1/3)", 0) == -2.0);
    CHECK(eval("64^(1/6)", 0) == 2.0);
    CHECK(eval("x^(2/5)", -32.0) == 4.0);
    CHECK(eval("(-1)^(1/3)", 0) == -1.0);
    CHECK(eval("(-27)^(2/3)", 0) == 9.0);
}

TEST_CASE("иррациональная степень при x < 0 даёт NaN", "[parser][power]")
{
    double v = eval("x^0.3", -2.0);
    CHECK(std::isnan(v));
}

/* ===================== 7. ошибки разбора ===================== */

TEST_CASE("ошибки: программа не создаётся, позиция и текст заполнены", "[parser][errors]")
{
    const char *bad[] = {"(", ")", "2+", "*2", "sin(", "sin()", "x^", "^2", "1..2", "x ="};
    for (const char *src : bad) {
        INFO("выражение: " << src);
        Compiled c = compile(src);
        CHECK(c.p == nullptr);
        CHECK(c.err.pos >= 0);
        CHECK(c.err.len >= 0);
        CHECK(std::strlen(c.err.msg) > 0);
    }
}

TEST_CASE("ошибки: неизвестное имя и незакрытая скобка", "[parser][errors]")
{
    Compiled c = compile("foo(x)");
    REQUIRE(c.p == nullptr);
    CHECK(contains(c.err.msg, "foo"));
    Compiled d = compile("sin(x");
    REQUIRE(d.p == nullptr);
    CHECK(std::strlen(d.err.msg) > 0);
    CHECK(d.err.pos > 0); /* ошибка указывает на конец выражения */
}

/* ===================== 8. документ ===================== */

TEST_CASE("документ: классификация строк", "[document]")
{
    Doc doc("# заголовок\n"
            "a = 2\n"
            "y = sin(x)\n"
            "x = y^2 - 3\n"
            "x^2 + y^2 = 16\n"
            "// ещё комментарий\n"
            "f(x) = 2x + 1\n"
            "y = f(x) + a\n");
    REQUIRE(doc.errors == 0);
    REQUIRE(doc.d.count == 9); /* 8 строк + пустая после завершающего \n */
    CHECK(doc.d.lines[0].kind == EL_EMPTY);
    CHECK(doc.d.lines[1].kind == EL_CONST);
    CHECK(doc.d.lines[2].kind == EL_FUNC_X);
    CHECK(doc.d.lines[3].kind == EL_FUNC_Y);
    CHECK(doc.d.lines[4].kind == EL_IMPLICIT);
    CHECK(doc.d.lines[5].kind == EL_EMPTY);
    CHECK(doc.d.lines[6].kind == EL_FUNC_X);
    CHECK(doc.d.lines[7].kind == EL_FUNC_X);
    CHECK(doc.d.lines[8].kind == EL_EMPTY);
    CHECK(std::string(doc.d.lines[1].name) == "a");
    CHECK(std::string(doc.d.lines[6].name) == "f");
    CHECK(doc.d.lines[2].f != nullptr);
    CHECK(doc.d.lines[2].df != nullptr);
    CHECK(doc.d.lines[4].f != nullptr);
    CHECK(doc.d.lines[4].df != nullptr);
    CHECK(doc.d.lines[4].dfy != nullptr);
}

TEST_CASE("документ: ошибки в строках и подсказка имени", "[document][errors]")
{
    Doc doc("y = sin(x)\n"
            "y = sinx + 2\n"
            "y = (x+1)(x-2\n"
            "z = 1\n");
    CHECK(doc.errors == 2);
    CHECK(doc.d.lines[0].has_error == 0);
    CHECK(doc.d.lines[1].has_error == 1);
    CHECK(contains(doc.d.lines[1].err.msg, "sinx"));
    CHECK(doc.d.lines[2].has_error == 1);
    CHECK(doc.d.lines[3].has_error == 0); /* «z = 1» — корректное определение константы */
}

TEST_CASE("документ: определения функций и констант подставляются", "[document][defs]")
{
    Doc doc("a = 2\n"
            "f(x) = 2x + a\n"
            "y = f(x-1)\n");
    REQUIRE(doc.errors == 0);
    REQUIRE(doc.d.lines[2].f != nullptr);
    Evaluator *ev = ev_new(doc.d.lines[2].f);
    REQUIRE(ev != nullptr);
    CHECK(ev_eval(ev, 3.0, 0.0) == 6.0); /* f(2) = 2·2 + 2 */
    ev_free(ev);
}

namespace {
double eval_d(const char *src, double x)
{
    Compiled c = compile(src, 0); /* deriv_var = 0: d/dx */
    REQUIRE(c.p != nullptr);
    Evaluator *ev = ev_new(c.p);
    REQUIRE(ev != nullptr);
    double v = ev_eval(ev, x, 0.0);
    ev_free(ev);
    return v;
}
} // namespace

/* ===================== 9. производные ===================== */

TEST_CASE("производные: степень, тригонометрия, цепное правило", "[deriv]")
{
    CHECK(eval_d("x^3", 2.0) == Approx(12.0));
    CHECK(eval_d("x^2", -3.0) == Approx(-6.0));
    CHECK(eval_d("x", 5.0) == Approx(1.0));
    CHECK(eval_d("sin(x)", 0.3) == Approx(std::cos(0.3)).epsilon(1e-14));
    CHECK(eval_d("cos(x)", 0.3) == Approx(-std::sin(0.3)).epsilon(1e-14));
    CHECK(eval_d("exp(-x^2/4)", 1.0) == Approx(-0.5 * std::exp(-0.25)).epsilon(1e-13));
    CHECK(eval_d("ln(x)", 2.0) == Approx(0.5).epsilon(1e-14));
    CHECK(eval_d("sqrt(x)", 4.0) == Approx(0.25).epsilon(1e-14));
    CHECK(eval_d("sin(x^2)", 1.0) == Approx(2 * std::cos(1.0)).epsilon(1e-13));
    CHECK(eval_d("x^3+2x", 1.0) == Approx(5.0).epsilon(1e-14));
    CHECK(eval_d("1/x", 2.0) == Approx(-0.25).epsilon(1e-14));
    CHECK(eval_d("abs(x)", -3.0) == Approx(-1.0)); /* производная |x| = sign x */
}

TEST_CASE("производная документа совпадает с символьной", "[deriv][document]")
{
    Doc doc("y = x^3 - 3x\n");
    REQUIRE(doc.errors == 0);
    REQUIRE(doc.d.lines[0].df != nullptr);
    Evaluator *ev = ev_new(doc.d.lines[0].df);
    REQUIRE(ev != nullptr);
    CHECK(ev_eval(ev, 2.0, 0.0) == Approx(9.0)); /* 3·4 − 3 */
    ev_free(ev);
}

/* ===================== 10. свойства программы ===================== */

TEST_CASE("свойства программы: константа, переменные, размер, дамп", "[program]")
{
    Compiled c = compile("2+3");
    REQUIRE(c.p != nullptr);
    double v = 0;
    CHECK(prog_is_const(c.p, &v) == 1);
    CHECK(v == 5.0);
    CHECK(prog_uses_var(c.p, 0) == 0);
    CHECK(prog_uses_var(c.p, 1) == 0);
    CHECK(prog_size(c.p) >= 0); /* константа сворачивается: инструкций может быть 0 */

    Compiled d = compile("x^2 + y");
    REQUIRE(d.p != nullptr);
    CHECK(prog_uses_var(d.p, 0) == 1);
    CHECK(prog_uses_var(d.p, 1) == 1);
    CHECK(prog_is_const(d.p, &v) == 0);
    CHECK(prog_size(d.p) > 0);
    CHECK(prog_regs(d.p) > 0);

    char dump[4096];
    int n = prog_dump(d.p, dump, (int)sizeof dump);
    CHECK(n > 0);
    CHECK(n < (int)sizeof dump);
    CHECK(std::strlen(dump) > 0);
}

TEST_CASE("пакетный режим совпадает со скалярным", "[vm][batch]")
{
    Compiled c = compile("x^3 + 2x - 1");
    REQUIRE(c.p != nullptr);
    Evaluator *ev = ev_new(c.p);
    REQUIRE(ev != nullptr);
    const int n = 5;
    const double t[n] = {-2.0, -1.0, 0.0, 1.0, 2.0};
    double out[n] = {0, 0, 0, 0, 0};
    ev_eval_batch(ev, 0, t, 0.0, out, n);
    for (int i = 0; i < n; i++) {
        INFO("точка " << t[i]);
        CHECK(out[i] == ev_eval(ev, t[i], 0.0)); /* + − × IEEE: бит-в-бит */
    }
    ev_free(ev);
}

/* ===================== 11. погрешность и long double ===================== */

TEST_CASE("оценка погрешности: конечная и неотрицательная", "[vm][error]")
{
    Compiled c = compile("sin(x)*exp(x)");
    REQUIRE(c.p != nullptr);
    Evaluator *ev = ev_new(c.p);
    REQUIRE(ev != nullptr);
    double err = -1.0;
    double v = ev_eval_err(ev, 1.0, 1e-16, 0.0, 0.0, &err);
    CHECK(v == Approx(std::sin(1.0) * std::exp(1.0)).epsilon(1e-14));
    CHECK(err >= 0.0);
    CHECK(err < 1e-10);
    ev_free(ev);
}

TEST_CASE("long double: вычисление в повышенной точности", "[vm][ld]")
{
    Compiled c = compile("1/3+1/3+1/3");
    REQUIRE(c.p != nullptr);
    Evaluator *ev = ev_new(c.p);
    REQUIRE(ev != nullptr);
    long double v = ev_eval_ld(ev, 0.0, 0.0);
    CHECK(std::fabs((double)(v - 1.0L)) < 1e-18);
    ev_free(ev);
}

/* ===================== 12. устойчивость ===================== */

TEST_CASE("устойчивость: глубокая вложенность определений", "[document][robust]")
{
    /* Та же конструкция, что в tests/test_core.c: подстановка f_k(x)=f_(k-1)(f_(k-1)(x))
     * даёт глубину 2^k, все рекурсивные проходы ограничены по глубине. */
    std::string text = "f0(x) = x + 1\n";
    for (int k = 1; k <= 40; k++) {
        const std::string prev = "f" + std::to_string(k - 1);
        text += "f" + std::to_string(k) + "(x) = " + prev + "(" + prev + "(x))\n";
    }
    text += "y = f40(x)\ny = f10(x)";
    Doc doc(text.c_str());
    REQUIRE(doc.d.count >= 42);
    const int last = doc.d.count - 1;
    CHECK(doc.errors > 0);                                /* слишком глубокая строка отвергнута */
    CHECK(doc.d.lines[last - 1].has_error == 1);          /* y = f40(x) */
    CHECK(doc.d.lines[last].has_error == 0);              /* y = f10(x) — ещё допустимо */
    REQUIRE(doc.d.lines[last].f != nullptr);
    Evaluator *ev = ev_new(doc.d.lines[last].f);
    REQUIRE(ev != nullptr);
    CHECK(ev_eval(ev, 1.0, 0.0) == 1025.0);               /* f10(1) = 1 + 2^10 */
    ev_free(ev);
}

TEST_CASE("устойчивость: строка длиннее EXPR_MAX_LINE", "[document][robust]")
{
    std::string s = "y = ";
    s.append(EXPR_MAX_LINE + 100, '1');
    Doc doc(s.c_str());
    REQUIRE(doc.d.count == 1);
    CHECK(doc.d.lines[0].has_error == 1);
}

TEST_CASE("устойчивость: мусорный ввод не роняет парсер", "[parser][robust]")
{
    const char *junk[] = {"",      " ",     "++",   "()",   "((((((((((", "))))))", "sin",   "sin)",
                          "1e",    "1e+",   "....", "x**2", "\\",        "$",      "x^y^",  "|",
                          "||",    "!!",    "0x10", "1,5",  "sqrt()",    "min(1)", "e^",    "pi("};
    for (const char *s : junk) {
        INFO("ввод: \"" << s << "\"");
        Compiled c = compile(s);
        if (c.p) {
            Evaluator *ev = ev_new(c.p);
            REQUIRE(ev != nullptr);
            (void)ev_eval(ev, 1.0, 1.0); /* не должно падать */
            ev_free(ev);
        } else {
            CHECK(std::strlen(c.err.msg) > 0);
        }
    }
}

/* ===================== 13. связка с моделью сцены ===================== */

TEST_CASE("сцена: графики создаются только для строк-функций", "[scene]")
{
    Scene s;
    scene_init(&s);
    ExprDoc d;
    expr_doc_parse("a = 2\ny = sin(x)\nx^2+y^2 = 16\n# комментарий\n", &d);
    REQUIRE(scene_set_doc(&s, &d) == 0);
    CHECK(s.ng == 2);

    View v;
    v.xmin = -6;
    v.xmax = 6;
    v.ymin = -4.5;
    v.ymax = 4.5;
    v.w = 400;
    v.h = 300;
    CHECK(scene_compute(&s, &v, 96.0) == 0);
    CHECK(s.computed == 1);
    for (int i = 0; i < s.ng; i++) {
        INFO("график " << i);
        CHECK(s.g[i].curve.n > 0);
    }
    scene_free(&s);
}
