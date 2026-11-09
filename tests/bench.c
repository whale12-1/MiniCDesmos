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

int main(void)
{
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
