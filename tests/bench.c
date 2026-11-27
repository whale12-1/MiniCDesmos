/* bench.c — замер времени построения сцены (кривые + пересечения) на тяжёлых примерах.
 * Сборка и запуск: mingw32-make bench */
#include <stdio.h>

#include "platform/par.h"
#include "scene/scene.h"

static void run(const char *text, double x0, double x1, double y0, double y1)
{
    Scene s;
    ExprDoc d;
    View v;
    int i, k, reps = 5;
    double best = 1e9;
    long pts = 0, ev = 0, nis = 0;
    scene_init(&s);
    expr_doc_parse(text, &d);
    scene_set_doc(&s, &d);
    v.w = 1200;
    v.h = 900;
    v.xmin = x0;
    v.xmax = x1;
    v.ymin = y0;
    v.ymax = y1;
    for (k = 0; k < reps; k++) {
        double t = now_ms();
        scene_compute(&s, &v, 96);
        t = now_ms() - t;
        if (t < best) best = t;
    }
    for (i = 0; i < s.ng; i++) {
        pts += s.g[i].curve.n;
        ev += s.g[i].st.evals;
        nis += s.g[i].nis;
    }
    printf("%-34s %8.2f ms   evals %9ld   points %7ld   isects %4ld\n", text, best, ev, pts, nis);
    scene_free(&s);
}

/* пропускная способность пакетного режима VM (один поток): нс на точку */
static void run_vm(const char *text)
{
    ExprError err;
    Program *p = expr_compile(text, -1, &err);
    Evaluator *e = ev_new(p);
    static double t[4096], out[4096];
    int i, k, reps = 2000;
    double best = 1e9, sink = 0;
    for (i = 0; i < 4096; i++) t[i] = -10 + 20.0 * i / 4096;
    for (k = 0; k < 5; k++) {
        double t0 = now_ms();
        for (i = 0; i < reps; i++) ev_eval_batch(e, 0, t, 0.37, out, 4096);
        t0 = now_ms() - t0;
        if (t0 < best) best = t0;
        sink += out[17];
    }
    printf("VM %-30s %6.2f ns/point (%d instr.)%s\n", text, best * 1e6 / (reps * 4096.0), prog_size(p), sink == 12345 ? " " : "");
    ev_free(e);
    prog_free(p);
}

int main(void)
{
    printf("SIMD: %s\n", ev_simd_name());
    run_vm("x^2 + y^2 - 16");
    run_vm("(x^3 - 2x)/(x^2 + 1) + |x| - sqrt(x^2 + y^2)");
    run_vm("sin(x y) - 0.5");
    printf("threads: %d, canvas 1200x900, best of 5\n", par_threads());
    run("y = sin(x)", -10, 10, -7.5, 7.5);
    run("y = tan(x)", -10, 10, -7.5, 7.5);
    run("y = sin(1/x)", -1, 1, -1.5, 1.5);
    run("y = sin(1000x)", -10, 10, -7.5, 7.5);
    run("y = floor(x) + sqrt(x)", -2, 20, -2, 15);
    run("x^2 + y^2 = 16", -10, 10, -7.5, 7.5);
    run("sin(x y) = 0.5", -10, 10, -7.5, 7.5);
    run("sin(x)^2 + cos(y)^2 = 1.2 + 0.1sin(3x y)", -10, 10, -7.5, 7.5);
    run("y = sin(x)\ny = x^2/4 - 2\nf(x) = 3exp(-x^2/4)cos(3x)\nx^2 + y^2 = 16", -10, 10, -7.5, 7.5);
    run("y = exp(x) - 2", 0.6931471805599, 0.6931471805600, -1e-12, 1e-12);
    return 0;
}
