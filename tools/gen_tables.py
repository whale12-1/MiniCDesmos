"""Генерирует src/expr/mathtab.c — таблицы для собственной математики слоя expr:

* g_two_over_pi[] — 1280 двоичных разрядов числа 2/π (64-битными словами, старшие
  первыми) для редукции аргумента тригонометрии по Пейну—Ханеку;
* g_fact[] — n! для n = 0…170, правильно округлённые до double.

Только стандартная библиотека Python: π считается по формуле Мэчина в целых числах
с запасом разрядов, factorial — точные целые, float(int) округляет правильно.
Запуск: python -I tools/gen_tables.py
"""
import math
from pathlib import Path

WORDS = 20                 # 20 × 64 = 1280 бит: хватает для |x| до 2^1024
BITS = WORDS * 64
GUARD = 128


def arctan_inv(n, scale):
    """arctan(1/n) · 2^scale в целых (ряд Тейлора)."""
    total = term = (1 << scale) // n
    k, n2, sign = 1, n * n, -1
    while term:
        term //= n2
        total += sign * (term // (2 * k + 1))
        sign, k = -sign, k + 1
    return total


def main():
    scale = BITS + GUARD
    pi = 16 * arctan_inv(5, scale) - 4 * arctan_inv(239, scale)   # π · 2^scale
    two_over_pi = (2 << (scale + BITS)) // pi                      # floor(2/π · 2^BITS)
    assert two_over_pi.bit_length() == BITS                        # 2/π ∈ [1/2, 1): старший бит — первый
    words = [(two_over_pi >> (64 * (WORDS - 1 - i))) & (2**64 - 1) for i in range(WORDS)]
    facts = [float(math.factorial(n)) for n in range(171)]

    out = ["/* mathtab.c — сгенерировано tools/gen_tables.py, не править вручную. */",
           '#include "expr/expr_internal.h"', "",
           "/* 2/π = Σ bit_j · 2^-j, j = 1…1280; слово 0 содержит биты 1…64 */",
           "const unsigned long long g_two_over_pi[%d] = {" % WORDS]
    for i in range(0, WORDS, 3):
        out.append("    " + ", ".join("0x%016XULL" % w for w in words[i:i + 3]) + ",")
    out.append("};")
    out.append("")
    out.append("/* n! для n = 0…170, правильно округлённые (до 22! — точно) */")
    out.append("const double g_fact[171] = {")
    for i in range(0, 171, 4):
        out.append("    " + ", ".join(repr(f) for f in facts[i:i + 4]) + ",")
    out.append("};")
    path = Path(__file__).resolve().parent.parent / "src" / "expr" / "mathtab.c"
    path.write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    print("written", path)


if __name__ == "__main__":
    main()
