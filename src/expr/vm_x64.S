/*
 * vm_x64.S — векторные ядра пакетного режима VM на ассемблере x86-64 (GNU as,
 * синтаксис Intel, соглашение о вызовах Windows x64: аргументы в RCX, RDX, R8, R9).
 *
 * Соглашение о вызовах выбирается препроцессором: Windows x64 (RCX, RDX, R8, R9)
 * или System V (RDI, RSI, RDX, RCX) — имена A0…A3 ниже.
 *
 * Каждое ядро обрабатывает массив из n ≤ 64 чисел double:
 *     бинарные:  void k(double *d, const double *a, const double *b, int n)
 *     унарные:   void k(double *d, const double *a, int n)
 * Варианты AVX — по 4 числа за инструкцию (регистры ymm), SSE2 — по 2 (xmm);
 * хвост массива (n mod 4 / n mod 2) досчитывается скалярно.
 *
 * Сложение, вычитание, умножение, деление и квадратный корень в IEEE 754
 * округляются правильно и в векторной, и в скалярной форме, поэтому результат
 * бит-в-бит совпадает с ev_eval и со свёрткой констант. Знак меняется и снимается
 * побитовой маской — так же точно, как -(x) и fabs(x) в C.
 *
 * Используются только регистры xmm0–xmm5 / ymm0–ymm5: в Windows x64 они
 * «изменяемые», сохранять их не нужно. Перед возвратом из AVX-кода — vzeroupper,
 * чтобы не платить за переход между AVX и SSE в вызывающем коде.
 */
#if defined(_WIN32)
#define A0 rcx
#define A1 rdx
#define A2 r8
#define A3 r9
#define A2D r8d
#define A3D r9d
#define FUNC(n) n
#else
#define A0 rdi
#define A1 rsi
#define A2 rdx
#define A3 rcx
#define A2D edx
#define A3D ecx
#define FUNC(n) n
#endif

    .intel_syntax noprefix
    .text

/* ---------------- определение возможностей процессора ----------------
 * int simd_cpu_has_avx(void): 1, если процессор и ОС поддерживают AVX
 * (CPUID.1:ECX.OSXSAVE[27] и AVX[28], XGETBV(0) & 6 == 6 — ОС сохраняет ymm). */
    .globl simd_cpu_has_avx
simd_cpu_has_avx:
    push    rbx                     /* cpuid портит rbx — он сохраняемый */
    mov     eax, 1
    cpuid
    xor     eax, eax
    mov     r8d, ecx
    and     r8d, 0x18000000         /* биты 27 и 28 */
    cmp     r8d, 0x18000000
    jne     1f
    xor     ecx, ecx
    xgetbv                          /* edx:eax = XCR0 */
    and     eax, 6
    cmp     eax, 6
    sete    al
    movzx   eax, al
1:  pop     rbx
    ret

/* ---------------- бинарные ядра ----------------
 * BIN_AVX имя, инструкция_ymm, инструкция_скаляр */
.macro BIN_AVX name, vop, sop
    .globl \name
\name:
    mov     eax, A3D                /* n */
    shr     eax, 2                  /* число четвёрок */
    jz      2f
1:  vmovupd ymm0, [A1]
    \vop    ymm0, ymm0, [A2]
    vmovupd [A0], ymm0
    add     A0, 32
    add     A1, 32
    add     A2, 32
    dec     eax
    jnz     1b
2:  and     A3D, 3                  /* хвост */
    jz      4f
3:  vmovsd  xmm0, qword ptr [A1]
    \sop    xmm0, xmm0, qword ptr [A2]
    vmovsd  qword ptr [A0], xmm0
    add     A0, 8
    add     A1, 8
    add     A2, 8
    dec     A3D
    jnz     3b
4:  vzeroupper
    ret
.endm

.macro BIN_SSE name, pop, sop
    .globl \name
\name:
    mov     eax, A3D
    shr     eax, 1                  /* число пар */
    jz      2f
1:  movupd  xmm0, [A1]
    movupd  xmm1, [A2]
    \pop    xmm0, xmm1
    movupd  [A0], xmm0
    add     A0, 16
    add     A1, 16
    add     A2, 16
    dec     eax
    jnz     1b
2:  test    A3D, 1
    jz      3f
    movsd   xmm0, qword ptr [A1]
    \sop    xmm0, qword ptr [A2]
    movsd   qword ptr [A0], xmm0
3:  ret
.endm

    BIN_AVX simd_add_avx, vaddpd, vaddsd
    BIN_AVX simd_sub_avx, vsubpd, vsubsd
    BIN_AVX simd_mul_avx, vmulpd, vmulsd
    BIN_AVX simd_div_avx, vdivpd, vdivsd
    BIN_SSE simd_add_sse, addpd, addsd
    BIN_SSE simd_sub_sse, subpd, subsd
    BIN_SSE simd_mul_sse, mulpd, mulsd
    BIN_SSE simd_div_sse, divpd, divsd

/* ---------------- унарные ядра: d = f(a), n в A2D ----------------
 * Тело векторной части и скалярного хвоста передаётся макросу как имя
 * вспомогательного макроса (V_* / S_*), получающего регистр. */

.macro V_SQR r
    vmulpd  \r, \r, \r
.endm
.macro S_SQR r
    vmulsd  \r, \r, \r
.endm
.macro V_SQRT r
    vsqrtpd \r, \r
.endm
.macro S_SQRT r
    vsqrtsd \r, \r, \r
.endm
.macro V_NEG r
    vxorpd  \r, \r, ymm5            /* ymm5 = маска знакового бита */
.endm
.macro S_NEG r
    vxorpd  \r, \r, xmm5
.endm
.macro V_ABS r
    vandpd  \r, \r, ymm4            /* ymm4 = маска «всё, кроме знака» */
.endm
.macro S_ABS r
    vandpd  \r, \r, xmm4
.endm
.macro V_RECIP r
    vdivpd  \r, ymm3, \r            /* ymm3 = 1.0 в каждой полосе */
.endm
.macro S_RECIP r
    vdivsd  \r, xmm3, \r
.endm

.macro UN_AVX name, vbody, sbody
    .globl \name
\name:
    vbroadcastsd ymm5, qword ptr [rip + sign_mask]
    vbroadcastsd ymm4, qword ptr [rip + abs_mask]
    vbroadcastsd ymm3, qword ptr [rip + one_d]
    mov     eax, A2D
    shr     eax, 2
    jz      2f
1:  vmovupd ymm0, [A1]
    \vbody  ymm0
    vmovupd [A0], ymm0
    add     A0, 32
    add     A1, 32
    dec     eax
    jnz     1b
2:  and     A2D, 3
    jz      4f
3:  vmovsd  xmm0, qword ptr [A1]
    \sbody  xmm0
    vmovsd  qword ptr [A0], xmm0
    add     A0, 8
    add     A1, 8
    dec     A2D
    jnz     3b
4:  vzeroupper
    ret
.endm

    UN_AVX simd_sqr_avx, V_SQR, S_SQR
    UN_AVX simd_sqrt_avx, V_SQRT, S_SQRT
    UN_AVX simd_neg_avx, V_NEG, S_NEG
    UN_AVX simd_abs_avx, V_ABS, S_ABS
    UN_AVX simd_recip_avx, V_RECIP, S_RECIP

/* SSE2-варианты унарных ядер (без AVX): квадрат и корень — самые частые */
    .globl simd_sqr_sse
simd_sqr_sse:
    mov     eax, A2D
    shr     eax, 1
    jz      2f
1:  movupd  xmm0, [A1]
    mulpd   xmm0, xmm0
    movupd  [A0], xmm0
    add     A0, 16
    add     A1, 16
    dec     eax
    jnz     1b
2:  test    A2D, 1
    jz      3f
    movsd   xmm0, qword ptr [A1]
    mulsd   xmm0, xmm0
    movsd   qword ptr [A0], xmm0
3:  ret

    .globl simd_sqrt_sse
simd_sqrt_sse:
    mov     eax, A2D
    shr     eax, 1
    jz      2f
1:  movupd  xmm0, [A1]
    sqrtpd  xmm0, xmm0
    movupd  [A0], xmm0
    add     A0, 16
    add     A1, 16
    dec     eax
    jnz     1b
2:  test    A2D, 1
    jz      3f
    movsd   xmm0, qword ptr [A1]
    sqrtsd  xmm0, xmm0
    movsd   qword ptr [A0], xmm0
3:  ret

#if defined(_WIN32)
    .section .rdata, "dr"
#else
    .section .rodata
#endif
    .p2align 3
sign_mask:  .quad 0x8000000000000000
abs_mask:   .quad 0x7FFFFFFFFFFFFFFF
one_d:      .quad 0x3FF0000000000000
