/*
 * fpu_x64.S — управляющее слово сопроцессора x87 (GNU as, синтаксис Intel).
 *
 *     unsigned short fpu_get_cw(void);
 *     void fpu_set_cw(unsigned short cw);
 *
 * Биты 8–9 (PC) задают точность x87: 11 — 64 бита мантиссы (long double),
 * 10 — 53 бита. Потоки пула Windows стартуют с 53 битами, главный поток MinGW —
 * с 64; par_for переносит слово вызывающего потока в рабочие (см. par_win32.c).
 *
 * Слово сохраняется в память, потому что fnstcw/fldcw работают только с памятью:
 * в Windows x64 — в «домашнюю» область первого аргумента [rsp+8], которую
 * резервирует вызывающий, в System V — в красную зону под rsp.
 */
    .intel_syntax noprefix
    .text

    .globl fpu_get_cw
fpu_get_cw:
#if defined(_WIN32)
    fnstcw  word ptr [rsp + 8]
    movzx   eax, word ptr [rsp + 8]
#else
    fnstcw  word ptr [rsp - 8]
    movzx   eax, word ptr [rsp - 8]
#endif
    ret

    .globl fpu_set_cw
fpu_set_cw:
#if defined(_WIN32)
    mov     word ptr [rsp + 8], cx
    fldcw   word ptr [rsp + 8]
#else
    mov     word ptr [rsp - 8], di
    fldcw   word ptr [rsp - 8]
#endif
    ret
