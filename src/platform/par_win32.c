/* par_win32.c — параллельный цикл: задачи раздаются атомарным счётчиком,
 * рабочие — системный пул потоков (TP_WORK), вызывающий поток тоже работает. */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "platform/par.h"

#ifdef _WIN32
#include <windows.h>

/* Режим x87 FPU вызывающего потока переносится в рабочие. Потоки пула Windows
 * стартуют с точностью x87 в 53 бита, а главный поток MinGW — в 64 бита: без этого
 * long double (ev_eval_ld, финальный выбор корня) на рабочих потоках считался бы
 * как double и результат зависел бы от того, какой поток взял задачу. */
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
static unsigned short fpu_get(void)
{
    unsigned short cw;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    return cw;
}
static void fpu_set(unsigned short cw) { __asm__ volatile("fldcw %0" : : "m"(cw)); }
#else
static unsigned short fpu_get(void) { return 0; }
static void fpu_set(unsigned short cw) { (void)cw; }
#endif

typedef struct ParJob {
    ParFn fn;
    void *ctx;
    int n;
    volatile LONG next;
    unsigned short fpu_cw; /* управляющее слово x87 вызывающего потока */
} ParJob;

static void run_items(ParJob *j)
{
    for (;;) {
        LONG i = InterlockedIncrement(&j->next) - 1;
        if (i >= j->n) break;
        j->fn(j->ctx, (int)i);
    }
}

static VOID CALLBACK work_cb(PTP_CALLBACK_INSTANCE inst, PVOID param, PTP_WORK work)
{
    ParJob *j = (ParJob *)param;
    unsigned short saved = fpu_get(); /* поток пула общий — вернуть его режим */
    (void)inst;
    (void)work;
    fpu_set(j->fpu_cw);
    run_items(j);
    fpu_set(saved);
}

int par_threads(void)
{
    static int n = 0;
    if (!n) {
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        n = (int)si.dwNumberOfProcessors;
        if (n < 1) n = 1;
        if (n > 64) n = 64;
    }
    return n;
}

void par_for(int n, ParFn fn, void *ctx)
{
    ParJob job;
    PTP_WORK work;
    int k, helpers;
    if (n <= 0) return;
    job.fn = fn;
    job.ctx = ctx;
    job.n = n;
    job.next = 0;
    job.fpu_cw = fpu_get();
    helpers = par_threads() - 1;
    if (helpers > n - 1) helpers = n - 1;
    if (helpers <= 0) {
        run_items(&job);
        return;
    }
    work = CreateThreadpoolWork(work_cb, &job, NULL);
    if (!work) {
        run_items(&job);
        return;
    }
    for (k = 0; k < helpers; k++) SubmitThreadpoolWork(work);
    run_items(&job);
    /* все элементы уже разобраны: незапущенные обратные вызовы можно отменить */
    WaitForThreadpoolWorkCallbacks(work, TRUE);
    CloseThreadpoolWork(work);
}

double now_ms(void)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}

#else
#include <time.h>
double now_ms(void) { return (double)clock() * 1000.0 / CLOCKS_PER_SEC; }
int par_threads(void) { return 1; }
void par_for(int n, ParFn fn, void *ctx)
{
    int i;
    for (i = 0; i < n; i++) fn(ctx, i);
}
#endif
