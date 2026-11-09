# gen_reference.py - writes tests/reference_data.h with mpmath (300-bit) references.
# Run: python -I tests/gen_reference.py
import os, random
from fractions import Fraction
from mpmath import mp, mpf
mp.prec = 320
random.seed(12345)

def to_frac(v):
    sg, man, e, _bc = v._mpf_
    m = -man if sg else man
    return Fraction(m) * (Fraction(2) ** e) if e >= 0 else Fraction(m, 2 ** (-e))

def rnd(fr):
    try:
        return float(fr)
    except OverflowError:
        return float('inf') if fr > 0 else float('-inf')

def ulp_true(fr):
    a = abs(fr)
    if a == 0:
        return 2.0 ** -1074
    e = a.numerator.bit_length() - a.denominator.bit_length()
    while Fraction(2) ** e > a: e -= 1
    while Fraction(2) ** (e + 1) <= a: e += 1
    return 2.0 ** max(e - 52, -1074)

def ref_entry(v):
    """returns (hi, lo, ulp, flag) flag 0 finite, 1 NaN, 2 inf"""
    if v is None:
        return (0.0, 0.0, 1.0, 1)
    if isinstance(v, Fraction):
        fr = v
    else:
        v = mpf(v)
        if mp.isnan(v): return (0.0, 0.0, 1.0, 1)
        if mp.isinf(v): return (float(v), 0.0, 1.0, 2)
        if v != 0 and abs(v) > mpf(2) ** 1100: return (float('inf') if v > 0 else float('-inf'), 0.0, 1.0, 2)
        if v != 0 and abs(v) < mpf(2) ** -1200: return ((0.0 if v > 0 else -0.0), 0.0, 2.0 ** -1074, 0)
        fr = to_frac(v)
    hi = rnd(fr)
    if hi in (float('inf'), float('-inf')):
        return (hi, 0.0, 1.0, 2)
    lo = rnd(fr - Fraction(hi))
    return (hi, lo, ulp_true(fr), 0)

def X(v): return mpf(v)  # exact binary value

def acot(x):
    if x > 0: return mp.atan(1 / x)
    if x < 0: return mp.pi + mp.atan(1 / x)
    return mp.pi / 2
def guard(cond, fn):
    return (lambda *a: fn(*a) if cond(*a) else None)
def real_root(x, p, q):
    if x == 0: return mpf(0) if p > 0 else mpf('inf')
    r = mp.power(abs(x), mpf(p) / q)
    return -r if (x < 0 and p % 2 == 1) else r
def c_round(fr):
    f = Fraction(fr); fl = f.numerator // f.denominator
    d = f - fl
    if f >= 0: return Fraction(fl + (1 if d >= Fraction(1, 2) else 0))
    return Fraction(fl + (1 if d > Fraction(1, 2) else 0))
def fmod_math(a, b):
    A, B = Fraction(a), Fraction(b)
    q = A / B; fl = q.numerator // q.denominator
    return A - B * fl
def gamma_c(x):
    if x <= 0 and x == int(x): return None
    return mp.gamma(x)

def logu(n, a, b): return [10 ** random.uniform(a, b) * (1 if random.random() < 0.5 or n == '+' else -1) for _ in range(12)]
GEN = [0.1, 0.5, 1.0, 1.5, 2.0, 3.0, 7.25, 1e-300, 1e-20, 1e-8, 5e-324, 1e10, 1e300, -0.1, -0.7, -2.5, -1e-20, -1e10]

def pos(l): return [v for v in l if v > 0]

pi_d = float(mp.pi)
UN = [
 ('sin', 'sin(x)', mp.sin, GEN + [1e22, 1e300, pi_d, 2*pi_d, 1e5, -1e17] + logu('', -5, 3)),
 ('cos', 'cos(x)', mp.cos, GEN + [1e22, pi_d/2, 1e300, 1e5] + logu('', -5, 3)),
 ('tan', 'tan(x)', mp.tan, GEN + [pi_d/2, -pi_d/2, 1e22, 1.5707963267948] + logu('', -5, 3)),
 ('cot', 'cot(x)', mp.cot, [v for v in GEN if v != 0] + [pi_d, pi_d/2, 1e-300, 3.0] + logu('', -5, 2)),
 ('sec', 'sec(x)', mp.sec, GEN + [pi_d/2, 1.5707963267948] + logu('', -5, 2)),
 ('csc', 'csc(x)', mp.csc, GEN + [pi_d, 3.14159265] + logu('', -5, 2)),
 ('asin', 'asin(x)', guard(lambda x: abs(x) <= 1, mp.asin), [0.1, 0.5, 1.0, -1.0, 0.9999999999, -0.99999999, 1e-300, 1e-8, 1.0000001, 0.75, -0.3] + [random.uniform(-1, 1) for _ in range(12)]),
 ('acos', 'acos(x)', guard(lambda x: abs(x) <= 1, mp.acos), [0.1, 0.5, 1.0, -1.0, 0.9999999999, -0.99999999, 1e-300, 1e-8, 0.75, -0.3] + [random.uniform(-1, 1) for _ in range(12)]),
 ('atan', 'atan(x)', mp.atan, GEN + logu('', -5, 5)),
 ('acot', 'acot(x)', acot, [v for v in GEN] + [0.0, -1e-300, 1.0, -1.0] + logu('', -5, 5)),
 ('sinh', 'sinh(x)', mp.sinh, GEN[:-5] + [-0.1, -2.5, 1e-5, 700.0, -700.0, 0.3] + logu('', -6, 2.5)),
 ('cosh', 'cosh(x)', mp.cosh, [0.1, 0.5, 1.0, 1e-8, 1e-300, 700.0, -3.0, 20.0] + logu('', -6, 2.5)),
 ('tanh', 'tanh(x)', mp.tanh, GEN + [0.3, 19.0, -5.0, 1e-5] + logu('', -6, 1.5)),
 ('coth', 'coth(x)', mp.coth, [v for v in GEN] + [0.3, 19.0, -5.0, 1e-5] + logu('', -6, 1.5)),
 ('asinh', 'asinh(x)', mp.asinh, GEN + [1e-5, -1e-5, 0.3] + logu('', -8, 8)),
 ('acosh', 'acosh(x)', guard(lambda x: x >= 1, mp.acosh), [1.0, 1.0000000001, 1.5, 2.0, 1e10, 1e300, 0.5, 1 + 2**-52] + [1 + 10 ** random.uniform(-10, 3) for _ in range(12)]),
 ('atanh', 'atanh(x)', guard(lambda x: abs(x) < 1, mp.atanh), [0.1, 0.5, -0.5, 1e-300, 1e-8, 0.9999999999, -0.99999, 1e-5, 0.3, 2.0] + [random.uniform(-1, 1) for _ in range(12)]),
 ('exp', 'exp(x)', mp.exp, [0.1, 0.5, 1.0, -1.0, 1e-300, 1e-8, 700.0, 709.7, -700.0, -740.0, -745.0, 20.5, -20.5] + [random.uniform(-700, 700) for _ in range(12)]),
 ('ln', 'ln(x)', guard(lambda x: x > 0, mp.log), pos(GEN) + [1.0000000001, 0.9999999999, 2.0, 1e-310] + [10 ** random.uniform(-300, 300) for _ in range(12)]),
 ('lg', 'lg(x)', guard(lambda x: x > 0, mp.log10), pos(GEN) + [1000.0, 1e22, 1e-5, 1.0000000001] + [10 ** random.uniform(-300, 300) for _ in range(12)]),
 ('log2', 'log2(x)', guard(lambda x: x > 0, lambda x: mp.log(x, 2)), pos(GEN) + [8.0, 1024.0, 1.0000000001, 3.0] + [10 ** random.uniform(-300, 300) for _ in range(12)]),
 ('log1', 'log(x)', guard(lambda x: x > 0, mp.log), pos(GEN) + [3.0]),
 ('sqrt', 'sqrt(x)', guard(lambda x: x >= 0, mp.sqrt), pos(GEN) + [2.0, 1e-310, 0.0] + [10 ** random.uniform(-300, 300) for _ in range(12)]),
 ('cbrt', 'cbrt(x)', lambda x: real_root(x, 1, 3), GEN + [2.0, -2.0, 1e-310, 27.0, -1e300] + logu('', -300, 300)),
 ('gamma', 'gamma(x)', gamma_c, [0.5, 1.5, 2.5, 3.0, 5.0, 10.1, 30.5, 100.5, 170.5, 171.7, -0.5, -1.5, -2.5, -10.5, -170.5, 1e-8, 1e-300, -1e-8, -0.9999999, -1.0000001, 0.1, 7.0, 20.0] + [random.uniform(-20, 50) for _ in range(12)]),
 ('fact', 'fact(x)', lambda x: gamma_c(x + 1), [0.5, 1.5, 3.0, 5.0, 10.1, 0.1, -0.5, 1e-8, -0.9999999, 20.0, 22.0, 2.3] + [random.uniform(-0.9, 30) for _ in range(8)]),
 ('floor', 'floor(x)', None, GEN + [-0.5, 2.5, 4503599627370495.5]),
 ('ceil', 'ceil(x)', None, GEN + [-0.5, 2.5]),
 ('round', 'round(x)', None, GEN + [-0.5, 2.5, 0.49999999999999994, -2.5]),
 ('trunc', 'trunc(x)', None, GEN + [-0.5, 2.5]),
 ('abs', 'abs(x)', None, GEN),
 ('sign', 'sign(x)', None, GEN),
 ('neg', '-x', None, GEN),
 ('recip', '1/x', None, GEN),
 ('sqr', 'x^2', None, GEN),
 ('cube', 'x^3', lambda x: x ** 3, [v for v in GEN if abs(v) < 1e100] + logu('', -90, 90)),
 ('x^(1/5)', 'x^(1/5)', lambda x: real_root(x, 1, 5), GEN + logu('', -300, 300)),
 ('x^(2/3)', 'x^(2/3)', lambda x: real_root(x, 2, 3), GEN + logu('', -300, 300)),
 ('x^(4/5)', 'x^(4/5)', lambda x: real_root(x, 4, 5), GEN + logu('', -300, 300)),
 ('x^(-1/3)', 'x^(-1/3)', lambda x: real_root(x, -1, 3), [v for v in GEN if v != 0] + logu('', -300, 300)),
 ('x^(1/6)', 'x^(1/6)', guard(lambda x: x >= 0, lambda x: mp.power(x, mpf(1) / 6)), pos(GEN) + [10 ** random.uniform(-300, 300) for _ in range(12)]),
 ('x^(5/6)', 'x^(5/6)', guard(lambda x: x >= 0, lambda x: mp.power(x, mpf(5) / 6)), pos(GEN) + [10 ** random.uniform(-300, 300) for _ in range(12)]),
 ('e^x', 'e^x', mp.exp, [1.0, 2.0, 0.5, 700.0, -700.0, 20.5]),
]
EXACT_UN = {'floor': lambda f: Fraction(f.numerator // f.denominator), 'ceil': lambda f: -Fraction((-f.numerator) // f.denominator),
            'round': c_round, 'trunc': lambda f: Fraction(int(f)), 'abs': abs, 'sign': lambda f: Fraction((f > 0) - (f < 0)),
            'neg': lambda f: -f, 'recip': lambda f: (1 / f) if f != 0 else None, 'sqr': lambda f: f * f}

def r2(lo, hi, n=10): return [random.uniform(lo, hi) for _ in range(n)]
BIN = [
 ('add', 'x+y', lambda a, b: Fraction(a) + Fraction(b), [(0.1, 0.2), (1e300, 1e300), (1.0, -1.0 + 2**-52), (5e-324, 5e-324)] + list(zip(r2(-1e3, 1e3), r2(-1e3, 1e3)))),
 ('sub', 'x-y', lambda a, b: Fraction(a) - Fraction(b), [(0.3, 0.1), (1.0, 1.0 - 2**-53)] + list(zip(r2(-1e3, 1e3), r2(-1e3, 1e3)))),
 ('mul', 'x*y', lambda a, b: Fraction(a) * Fraction(b), [(0.1, 3.0), (1e-200, 1e-200), (1e200, 1e200)] + list(zip(r2(-1e3, 1e3), r2(-1e3, 1e3)))),
 ('div', 'x/y', lambda a, b: Fraction(a) / Fraction(b), [(1.0, 3.0), (1e-300, 1e10), (2.0, 0.1)] + list(zip(r2(-1e3, 1e3), r2(1, 1e3)))),
 ('pow', 'x^y', lambda a, b: mp.power(a, b) if (a > 0 or b == int(b)) else None, [(2.0, 0.5), (10.0, 22.0), (1.0000001, 1e9), (0.5, 1074.0), (2.0, -1074.0), (-2.0, 3.0), (-2.0, 0.5), (3.0, 3.0), (7.0, 1/3), (1e300, 0.999)] + list(zip(r2(0.01, 100), r2(-50, 50)))),
 ('atan2', 'atan2(x,y)', mp.atan2, [(1.0, 2.0), (-1.0, -1.0), (1e-300, 1e300), (1.0, -1e-300), (0.0, -1.0), (1e300, 1e-300)] + list(zip(r2(-10, 10), r2(-10, 10)))),
 ('min', 'min(x,y)', lambda a, b: Fraction(min(a, b)), [(1.0, 2.0), (-1.0, -2.0)] + list(zip(r2(-10, 10), r2(-10, 10), ))),
 ('max', 'max(x,y)', lambda a, b: Fraction(max(a, b)), [(1.0, 2.0), (-1.0, -2.0)] + list(zip(r2(-10, 10), r2(-10, 10)))),
 ('mod', 'mod(x,y)', lambda a, b: fmod_math(a, b) if b != 0 else None, [(-1.0, 3.0), (1.0, -3.0), (5.5, 2.0), (-1e-20, 1.0), (1e300, 3.0), (-7.0, -3.0), (0.3, 0.1)] + list(zip(r2(-100, 100), r2(-10, 10)))),
 ('hypot', 'hypot(x,y)', lambda a, b: mp.sqrt(mpf(a) ** 2 + mpf(b) ** 2), [(3.0, 4.0), (1e300, 1e300), (1e-300, 1e-300), (1.0, 1e-10)] + list(zip(r2(-100, 100), r2(-100, 100)))),
 ('logb', 'log(x,y)', lambda a, b: (mp.log(b) / mp.log(a)) if a > 0 and b > 0 and a != 1 else None, [(10.0, 1000.0), (3.0, 243.0), (2.0, 8.0), (10.0, 1e22), (7.0, 49.0), (1.5, 2.25)] + list(zip(r2(1.1, 100), r2(0.01, 1e6)))),
 ('root', 'root(x,y)', lambda a, b: real_root(mpf(a), 1, int(b)) if b == int(b) and (int(b) % 2 == 1 or a >= 0) else (mp.power(a, 1 / mpf(b)) if a > 0 else None), [(1e300, 6.0), (1e300, 3.0), (-8.0, 3.0), (2.0, 7.0), (1e-300, 10.0), (5.0, 2.5)]),
 ('log(10,1000)', 'log(10,1000)', lambda a, b: mpf(3), [(0.0, 0.0)]),
 ('e^700', 'e^700', lambda a, b: mp.exp(700), [(0.0, 0.0)]),
 ('e^2', 'e^2', lambda a, b: mp.exp(2), [(0.0, 0.0)]),
]

acc = []
for name, ex, fn, xs in UN:
    for x in xs:
        x = float(x)
        if name in EXACT_UN:
            f = Fraction(x)
            v = EXACT_UN[name](f)
            if name == 'sign' and x == 0: v = Fraction(0)
        else:
            try:
                v = fn(X(x))
            except (ValueError, ZeroDivisionError):
                v = None
            if v is not None and not isinstance(v, Fraction) and mp.im(v) != 0: v = None
            if v is not None and not isinstance(v, Fraction): v = mp.re(v)
        acc.append((name, ex, x, 0.0) + ref_entry(v))
for name, ex, fn, xs in BIN:
    for a, b in xs:
        a, b = float(a), float(b)
        try:
            v = fn(X(a), X(b)) if not name in ('add', 'sub', 'mul', 'div', 'min', 'max', 'mod') else fn(a, b)
        except (ValueError, ZeroDivisionError):
            v = None
        if v is not None and not isinstance(v, Fraction) and mp.im(v) != 0: v = None
        if v is not None and not isinstance(v, Fraction): v = mp.re(v)
        acc.append((name, ex, a, b) + ref_entry(v))

# ---- derivatives: (expr, var, fn, points) ----
def D(f, x, y, var):
    if var == 0: return mp.diff(lambda t: f(t, y), x)
    return mp.diff(lambda t: f(x, t), y)
P = [-2.3, -0.7, 0.3, 0.9, 1.7, 3.1]
DER = [
 ('sin(x)', 0, lambda x, y: mp.sin(x), P), ('cos(x)', 0, lambda x, y: mp.cos(x), P), ('tan(x)', 0, lambda x, y: mp.tan(x), P),
 ('cot(x)', 0, lambda x, y: mp.cot(x), P), ('sec(x)', 0, lambda x, y: mp.sec(x), P), ('csc(x)', 0, lambda x, y: mp.csc(x), P),
 ('asin(x)', 0, lambda x, y: mp.asin(x), [-0.7, 0.3, 0.9, 0.999999999]), ('acos(x)', 0, lambda x, y: mp.acos(x), [-0.7, 0.3, 0.9, 0.999999999]),
 ('atan(x)', 0, lambda x, y: mp.atan(x), P), ('acot(x)', 0, lambda x, y: acot(x), P),
 ('sinh(x)', 0, lambda x, y: mp.sinh(x), P), ('cosh(x)', 0, lambda x, y: mp.cosh(x), P),
 ('tanh(x)', 0, lambda x, y: mp.tanh(x), P + [8.0, 20.0]), ('coth(x)', 0, lambda x, y: mp.coth(x), P + [8.0]),
 ('asinh(x)', 0, lambda x, y: mp.asinh(x), P), ('acosh(x)', 0, lambda x, y: mp.acosh(x), [1.7, 3.1, 1.000000001]),
 ('atanh(x)', 0, lambda x, y: mp.atanh(x), [-0.7, 0.3, 0.9, 0.999999999]),
 ('exp(x)', 0, lambda x, y: mp.exp(x), P), ('ln(x)', 0, lambda x, y: mp.log(x), [0.3, 0.9, 1.7, 3.1]),
 ('lg(x)', 0, lambda x, y: mp.log10(x), [0.3, 1.7, 3.1]), ('log2(x)', 0, lambda x, y: mp.log(x, 2), [0.3, 1.7, 3.1]),
 ('sqrt(x)', 0, lambda x, y: mp.sqrt(x), [0.3, 0.9, 1.7, 3.1]), ('cbrt(x)', 0, lambda x, y: real_root(x, 1, 3), P),
 ('abs(x)', 0, lambda x, y: abs(x), P), ('gamma(x)', 0, lambda x, y: mp.gamma(x), [0.3, 1.7, 3.1, -0.7]),
 ('x!', 0, lambda x, y: mp.gamma(x + 1), [0.3, 1.7, 3.1]),
 ('sin(x)^2*cos(x)', 0, lambda x, y: mp.sin(x) ** 2 * mp.cos(x), P), ('x^x', 0, lambda x, y: x ** x, [0.3, 0.9, 1.7, 3.1]),
 ('x^y', 0, lambda x, y: x ** y, [0.3, 1.7, 3.1]), ('x^y', 1, lambda x, y: x ** y, [0.3, 1.7, 3.1]),
 ('(x^2+1)^sin(x)', 0, lambda x, y: (x * x + 1) ** mp.sin(x), P), ('exp(-x^2)', 0, lambda x, y: mp.exp(-x * x), P),
 ('x/(1+x^2)', 0, lambda x, y: x / (1 + x * x), P), ('x^(1/3)', 0, lambda x, y: real_root(x, 1, 3), P),
 ('x^(2/3)', 0, lambda x, y: real_root(x, 2, 3), P), ('x^(-1/3)', 0, lambda x, y: real_root(x, -1, 3), P),
 ('x^pi', 0, lambda x, y: x ** mp.pi, [0.3, 1.7, 3.1]), ('2^x', 0, lambda x, y: 2 ** x, P),
 ('log(2,x)', 0, lambda x, y: mp.log(x, 2), [0.3, 1.7, 3.1]), ('log(x,8)', 0, lambda x, y: mp.log(8) / mp.log(x), [0.3, 1.7, 3.1]),
 ('log(x,x^2+1)', 0, lambda x, y: mp.log(x * x + 1) / mp.log(x), [0.3, 1.7, 3.1]),
 ('atan2(x,2)', 0, lambda x, y: mp.atan2(x, 2), P), ('atan2(1,x)', 0, lambda x, y: mp.atan2(1, x), P),
 ('atan2(x^2,x+3)', 0, lambda x, y: mp.atan2(x * x, x + 3), P), ('hypot(x,3)', 0, lambda x, y: mp.sqrt(x * x + 9), P),
 ('hypot(x,x^2)', 0, lambda x, y: mp.sqrt(x * x + x ** 4), P), ('min(x^2,2x)', 0, lambda x, y: min(x * x, 2 * x), P),
 ('max(sin(x),cos(x))', 0, lambda x, y: max(mp.sin(x), mp.cos(x)), P), ('mod(x^2,3)', 0, lambda x, y: x * x - 3 * mp.floor(x * x / 3), P),
 ('mod(5,x)', 0, lambda x, y: 5 - x * mp.floor(5 / x), P), ('abs(x^3-2)', 0, lambda x, y: abs(x ** 3 - 2), P),
 ('x|x|', 0, lambda x, y: x * abs(x), P), ('sin(x)cos(y)', 1, lambda x, y: mp.sin(x) * mp.cos(y), P),
 ('x^2y^3', 1, lambda x, y: x ** 2 * y ** 3, P), ('e^(xy)', 0, lambda x, y: mp.exp(x * y), P), ('root(x,3)', 0, lambda x, y: real_root(x, 1, 3), P),
]
der = []
YV = 0.8
for ex, var, fn, pts in DER:
    for x in pts:
        x = float(x)
        xx, yy = (X(x), mpf(YV)) if var == 0 else (mpf(1.3), X(x))
        v = D(fn, xx, yy, var)
        der.append((ex, var, (x if var == 0 else 1.3), (YV if var == 0 else x)) + ref_entry(v))

# ---- roots: (expr, a, b, [roots], note) ----
def fr(f, x0): return mp.findroot(f, x0)
s = lambda v: mpf(v)
ROOTS = [
 ('sin(x)', -10, 10, [k * mp.pi for k in range(-3, 4)]),
 ('sin(x)', 3, 4, [mp.pi]),
 ('x^2-2', -3, 3.1, [-mp.sqrt(2), mp.sqrt(2)]),
 ('(x-1)^2', -3, 3.3, [mpf(1)]), ('(x-1)^3', -3, 3.3, [mpf(1)]),
 ('sin(x)^2', -7, 7.2, [k * mp.pi for k in range(-2, 3)]),
 ('(x^2-2)^2', -3, 3.1, [-mp.sqrt(2), mp.sqrt(2)]),
 ('cos(x)+1', -10, 10.3, [-3 * mp.pi, -mp.pi, mp.pi, 3 * mp.pi]),
 ('x^2-1e-20', -1, 1.1, [-s('1e-10'), s('1e-10')]),
 ('x-1e-300', -1, 1.1, [s('1e-300')]),
 ('exp(x)-2', -2, 3, [mp.log(2)]),
 ('x-cos(x)', -2, 3, [fr(lambda t: t - mp.cos(t), 0.74)]),
 ('gamma(x)-2', -4.5, 5, sorted([mp.findroot(lambda t: mp.gamma(t) - 2, br, solver='anderson') for br in ((-3.99, -3.9), (-3.1, -3.05), (0.4, 0.5), (2.9, 3.1))])),
 ('sin(1/x)', 0.05, 1, sorted([1 / (k * mp.pi) for k in range(1, 7)])),
 ('(x-1)(x-1-1e-12)', 0, 2.1, [mpf(1), 1 + s('1e-12')]),
 ('x^3-x', -2, 2.1, [mpf(-1), mpf(0), mpf(1)]),
 ('x^3', -1, 1.1, [mpf(0)]), ('x^4', -1, 1.1, [mpf(0)]),
 ('tan(x)', -5, 5.1, [-mp.pi, mpf(0), mp.pi]),
 ('sqrt(x)', -1, 1.1, [mpf(0)]), ('acos(x)', 0.5, 2, [mpf(1)]), ('ln(x)', -1, 3, [mpf(1)]),
 ('1/x', -1, 1.1, []), ('floor(x)-0.5', -3, 3.1, []), ('x^2+1e-20', -1, 1.1, []), ('exp(x)', -10, 10, []),
 ('1/(x-1)', -3, 3.1, []),
 ('sign(x)', -1, 1.3, []),
]
roots = []
for ex, a, b, rr in ROOTS:
    roots.append((ex, float(a), float(b), [ref_entry(r) for r in rr]))

def h(v):
    if v != v: return 'NAN'
    if v == float('inf'): return 'INFINITY'
    if v == float('-inf'): return '(-INFINITY)'
    return float(v).hex()
def cs(s): return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'

out = ['/* generated by tests/gen_reference.py (mpmath %s, %d bits) - do not edit */' % (mp.__version__ if hasattr(mp, '__version__') else '1.3', mp.prec),
       '#include <math.h>', 'typedef struct { const char *name, *expr; double x, y, hi, lo, ulp; int flag; } RefAcc;',
       'typedef struct { const char *expr; int var; double x, y, hi, lo, ulp; int flag; } RefDer;',
       'typedef struct { double hi, lo, ulp; } RefRoot;',
       'typedef struct { const char *expr; double a, b; int n; RefRoot r[8]; } RefRootCase;',
       'static const RefAcc REF_ACC[] = {']
for e in acc:
    out.append('  {%s, %s, %s, %s, %s, %s, %s, %d},' % (cs(e[0]), cs(e[1]), h(e[2]), h(e[3]), h(e[4]), h(e[5]), h(e[6]), e[7]))
out.append('};')
out.append('static const RefDer REF_DER[] = {')
for e in der:
    out.append('  {%s, %d, %s, %s, %s, %s, %s, %d},' % (cs(e[0]), e[1], h(e[2]), h(e[3]), h(e[4]), h(e[5]), h(e[6]), e[7]))
out.append('};')
out.append('static const RefRootCase REF_ROOTS[] = {')
for ex, a, b, rr in roots:
    body = ', '.join('{%s, %s, %s}' % (h(r[0]), h(r[1]), h(r[2])) for r in rr) or '{0, 0, 0}'
    out.append('  {%s, %s, %s, %d, {%s}},' % (cs(ex), h(a), h(b), len(rr), body))
out.append('};')
path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'reference_data.h')
open(path, 'w', newline='\n').write('\n'.join(out) + '\n')
print('wrote', path, len(acc), 'acc', len(der), 'der', len(roots), 'roots')
