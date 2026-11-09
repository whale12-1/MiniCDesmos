/* svg.c — SVG 1.1: сетка, оси, подписи, кривые (отсечённые по области),
 * точки пересечения с подсказками <title>, легенда и метаданные графиков. */
#include "output/svg.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define C_MINOR "#eff2f6"
#define C_MAJOR "#d8dee7"
#define C_AXIS "#2f3742"
#define C_LABEL "#4b5563"

static void xml_escape(FILE *f, const char *s)
{
    for (; *s; s++) {
        switch (*s) {
        case '&': fputs("&amp;", f); break;
        case '<': fputs("&lt;", f); break;
        case '>': fputs("&gt;", f); break;
        case '"': fputs("&quot;", f); break;
        default:
            if ((unsigned char)*s >= 0x20 || *s == '\t') fputc(*s, f);
            break;
        }
    }
}

static const char *graph_name(const Graph *g, char *buf, int cap)
{
    const ExprLine *L = g->src;
    snprintf(buf, (size_t)cap, "%s", L->text ? L->text : "");
    return buf;
}

static void color_hex(uint32_t c, char *buf) { snprintf(buf, 8, "#%06x", (unsigned)(c & 0xFFFFFF)); }

/* отсечение отрезка прямоугольником (Лианг — Барски) */
static int clip(double *x0, double *y0, double *x1, double *y1, double xmin, double ymin, double xmax, double ymax,
                int *c0, int *c1)
{
    double t0 = 0, t1 = 1, dx = *x1 - *x0, dy = *y1 - *y0, p[4], q[4];
    int i;
    p[0] = -dx;
    q[0] = *x0 - xmin;
    p[1] = dx;
    q[1] = xmax - *x0;
    p[2] = -dy;
    q[2] = *y0 - ymin;
    p[3] = dy;
    q[3] = ymax - *y0;
    for (i = 0; i < 4; i++) {
        if (p[i] == 0) {
            if (q[i] < 0) return 0;
        } else {
            double r = q[i] / p[i];
            if (p[i] < 0) {
                if (r > t1) return 0;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return 0;
                if (r < t1) t1 = r;
            }
        }
    }
    *c0 = t0 > 0;
    *c1 = t1 < 1;
    {
        double ax = *x0 + t0 * dx, ay = *y0 + t0 * dy, bx = *x0 + t1 * dx, by = *y0 + t1 * dy;
        *x0 = ax;
        *y0 = ay;
        *x1 = bx;
        *y1 = by;
    }
    return 1;
}

static void write_curve(FILE *f, const PolySet *ps, double inv, double W, double H, double margin)
{
    int k, col = 0;
    double lx = 0, ly = 0;
    int have_last = 0;
    fputs(" d=\"", f);
    for (k = 0; k < ps->ns; k++) {
        int st = ps->start[k], len = ps_len(ps, k), i, pen = 0;
        if (len == 1) {
            double x = ps->pts[st].x * inv, y = ps->pts[st].y * inv;
            if (x >= -margin && x <= W + margin && y >= -margin && y <= H + margin)
                col += fprintf(f, "M%.2f %.2fh0", x, y);
            continue;
        }
        for (i = 0; i + 1 < len; i++) {
            double x0 = ps->pts[st + i].x * inv, y0 = ps->pts[st + i].y * inv;
            double x1 = ps->pts[st + i + 1].x * inv, y1 = ps->pts[st + i + 1].y * inv;
            int c0, c1;
            if (!isfinite(x0) || !isfinite(y0) || !isfinite(x1) || !isfinite(y1)) {
                pen = 0;
                continue;
            }
            if (!clip(&x0, &y0, &x1, &y1, -margin, -margin, W + margin, H + margin, &c0, &c1)) {
                pen = 0;
                continue;
            }
            if (!pen || c0) {
                col += fprintf(f, "M%.2f %.2f", x0, y0);
                lx = x0;
                ly = y0;
                have_last = 1;
                pen = 1;
            }
            /* пропуск точек, почти совпадающих с предыдущей (< 0.02 px) */
            if (!have_last || fabs(x1 - lx) >= 0.02 || fabs(y1 - ly) >= 0.02 || c1) {
                col += fprintf(f, "L%.2f %.2f", x1, y1);
                lx = x1;
                ly = y1;
                have_last = 1;
            }
            if (c1) pen = 0;
            if (col > 160) {
                fputc('\n', f);
                col = 0;
            }
        }
    }
    fputs("\"", f);
}

int svg_export(const Scene *s, int only, double scale, const wchar_t *path, char *err, int errcap)
{
    FILE *f;
    const View *v = &s->view;
    double inv = scale > 0 ? 1.0 / scale : 1.0, W = v->w * inv, H = v->h * inv;
    double ax = view_sx(v, 0.0) * inv, ay = view_sy(v, 0.0) * inv, kk;
    int i, k, ngr = 0, ox_vis = ay >= 0 && ay <= H, oy_vis = ax >= 0 && ax <= W;
    char buf[512], cb[8], nb1[64], nb2[64];

    if (err && errcap > 0) err[0] = 0;
    if (!s->computed || v->w <= 0 || v->h <= 0) {
        if (err) snprintf(err, (size_t)errcap, "нет построенных графиков");
        return -1;
    }
    f = _wfopen(path, L"wb");
    if (!f) {
        if (err) snprintf(err, (size_t)errcap, "не удалось открыть файл для записи: %s", strerror(errno));
        return -1;
    }
    for (i = 0; i < s->ng; i++)
        if ((only < 0 && s->g[i].style.visible) || s->g[i].ordinal == only) ngr++;

    fprintf(f, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"no\"?>\n");
    fprintf(f,
            "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:grapher=\"urn:grapher:graph\" version=\"1.1\" "
            "width=\"%.0f\" height=\"%.0f\" viewBox=\"0 0 %.2f %.2f\" "
            "font-family=\"Segoe UI, Arial, sans-serif\">\n",
            ceil(W), ceil(H), W, H);
    if (only >= 0 && ngr == 1) {
        for (i = 0; i < s->ng; i++)
            if (s->g[i].ordinal == only) break;
        fputs("<title>График: ", f);
        xml_escape(f, graph_name(&s->g[i], buf, sizeof buf));
        fputs("</title>\n", f);
    } else {
        fputs("<title>Графики функций</title>\n", f);
    }
    fmt_shortest(v->xmin, nb1, sizeof nb1);
    fmt_shortest(v->xmax, nb2, sizeof nb2);
    fprintf(f, "<desc>Область: x от %s до %s; ", nb1, nb2);
    fmt_shortest(v->ymin, nb1, sizeof nb1);
    fmt_shortest(v->ymax, nb2, sizeof nb2);
    fprintf(f, "y от %s до %s</desc>\n", nb1, nb2);

    /* метаданные: выражение, цвет и толщина каждого графика */
    fputs("<metadata>\n", f);
    for (i = 0; i < s->ng; i++) {
        const Graph *g = &s->g[i];
        if (!((only < 0 && g->style.visible) || g->ordinal == only)) continue;
        color_hex(g->style.color, cb);
        fprintf(f, "  <grapher:graph index=\"%d\" expression=\"", g->ordinal + 1);
        xml_escape(f, graph_name(g, buf, sizeof buf));
        fprintf(f, "\" color=\"%s\" stroke-width=\"%g\"/>\n", cb, g->style.width);
    }
    fputs("</metadata>\n", f);

    fprintf(f, "<defs><clipPath id=\"plot-area\"><rect x=\"0\" y=\"0\" width=\"%.2f\" height=\"%.2f\"/></clipPath></defs>\n", W, H);
    fprintf(f, "<rect x=\"0\" y=\"0\" width=\"%.2f\" height=\"%.2f\" fill=\"#ffffff\"/>\n", W, H);

    /* сетка */
    {
        double kx = view_kx(v) * inv, ky = view_ky(v) * inv;
        int rx = (int)floor(s->tx.step / s->tx.minor + 0.5), ry = (int)floor(s->ty.step / s->ty.minor + 0.5);
        fprintf(f, "<g id=\"grid-minor\" stroke=\"%s\" stroke-width=\"1\" shape-rendering=\"crispEdges\">\n<path d=\"", C_MINOR);
        if (s->tx.minor * kx >= 5 && (v->xmax - v->xmin) / s->tx.minor < 4000)
            for (kk = ceil(v->xmin / s->tx.minor); kk <= floor(v->xmax / s->tx.minor); kk += 1)
                if (fmod(fabs(kk), (double)rx) != 0) fprintf(f, "M%.2f 0V%.2f", (kk * s->tx.minor - v->xmin) * kx, H);
        if (s->ty.minor * ky >= 5 && (v->ymax - v->ymin) / s->ty.minor < 4000)
            for (kk = ceil(v->ymin / s->ty.minor); kk <= floor(v->ymax / s->ty.minor); kk += 1)
                if (fmod(fabs(kk), (double)ry) != 0) fprintf(f, "M0 %.2fH%.2f", (v->ymax - kk * s->ty.minor) * ky, W);
        fputs("\"/>\n</g>\n", f);
        fprintf(f, "<g id=\"grid-major\" stroke=\"%s\" stroke-width=\"1\" shape-rendering=\"crispEdges\">\n<path d=\"", C_MAJOR);
        for (kk = s->tx.k0; kk < s->tx.k0 + s->tx.count; kk += 1)
            fprintf(f, "M%.2f 0V%.2f", (kk * s->tx.step - v->xmin) * kx, H);
        for (kk = s->ty.k0; kk < s->ty.k0 + s->ty.count; kk += 1)
            fprintf(f, "M0 %.2fH%.2f", (v->ymax - kk * s->ty.step) * ky, W);
        fputs("\"/>\n</g>\n", f);

        /* оси со стрелками */
        fprintf(f, "<g id=\"axes\" stroke=\"%s\" stroke-width=\"1.25\" fill=\"none\" stroke-linecap=\"round\">\n", C_AXIS);
        if (ox_vis)
            fprintf(f, "<path d=\"M0 %.2fH%.2fM%.2f %.2fL%.2f %.2fL%.2f %.2f\"/>\n", ay, W - 1, W - 9, ay - 4, W - 1, ay,
                    W - 9, ay + 4);
        if (oy_vis)
            fprintf(f, "<path d=\"M%.2f %.2fV1M%.2f 9L%.2f 1L%.2f 9\"/>\n", ax, H, ax - 4, ax, ax + 4);
        fputs("</g>\n", f);

        /* подписи делений */
        fprintf(f, "<g id=\"tick-labels\" font-size=\"12\" fill=\"%s\">\n", C_LABEL);
        for (kk = s->tx.k0; kk < s->tx.k0 + s->tx.count; kk += 1) {
            double val = kk * s->tx.step, x = (val - v->xmin) * kx, y;
            if (kk == 0) continue;
            fmt_tick(val, &s->tx, v->xmin, v->xmax, nb1, sizeof nb1);
            y = ox_vis && ay + 18 <= H ? ay + 16 : (ay < 0 ? 14 : H - 4);
            {
                /* подписи у краёв прижимаются внутрь области (оценка ширины ~6.6 px на символ) */
                double hw = 3.3 * (double)strlen(nb1);
                const char *anchor = "middle";
                if (x - hw < 2) {
                    x = 2;
                    anchor = "start";
                } else if (x + hw > W - 2) {
                    x = W - 2;
                    anchor = "end";
                }
                fprintf(f, "<text x=\"%.2f\" y=\"%.2f\" text-anchor=\"%s\">%s</text>\n", x, y, anchor, nb1);
            }
        }
        for (kk = s->ty.k0; kk < s->ty.k0 + s->ty.count; kk += 1) {
            double val = kk * s->ty.step, y = (v->ymax - val) * ky + 4, x;
            const char *anchor = "end";
            if (kk == 0) continue;
            fmt_tick(val, &s->ty, v->ymin, v->ymax, nb1, sizeof nb1);
            if (oy_vis && ax >= 40) {
                x = ax - 6;
            } else if (ax < 40) {
                x = 4;
                anchor = "start";
            } else {
                x = W - 4;
            }
            fprintf(f, "<text x=\"%.2f\" y=\"%.2f\" text-anchor=\"%s\">%s</text>\n", x, y, anchor, nb1);
        }
        if (ox_vis && oy_vis) fprintf(f, "<text x=\"%.2f\" y=\"%.2f\" text-anchor=\"end\">0</text>\n", ax - 6, ay + 16);
        fputs("</g>\n", f);
        fprintf(f, "<g id=\"axis-names\" font-size=\"14\" font-weight=\"bold\" font-style=\"italic\" fill=\"%s\">\n", C_AXIS);
        if (ox_vis) fprintf(f, "<text x=\"%.2f\" y=\"%.2f\" text-anchor=\"end\">x</text>\n", W - 6, ay > 20 ? ay - 7 : ay + 18);
        if (oy_vis) fprintf(f, "<text x=\"%.2f\" y=\"14\">y</text>\n", ax + 8);
        fputs("</g>\n", f);
    }

    /* графики */
    fputs("<g id=\"graphs\" clip-path=\"url(#plot-area)\" fill=\"none\" stroke-linecap=\"round\" stroke-linejoin=\"round\">\n", f);
    for (i = 0; i < s->ng; i++) {
        const Graph *g = &s->g[i];
        if (!((only < 0 && g->style.visible) || g->ordinal == only)) continue;
        color_hex(g->style.color, cb);
        fprintf(f, "<path id=\"graph-%d\" stroke=\"%s\" stroke-width=\"%g\"", g->ordinal + 1, cb, g->style.width);
        write_curve(f, &g->curve, inv, W, H, 8 + g->style.width);
        fputs("><title>", f);
        xml_escape(f, graph_name(g, buf, sizeof buf));
        fputs("</title></path>\n", f);
    }
    fputs("</g>\n", f);

    /* пересечения с осями */
    fputs("<g id=\"intersections\">\n", f);
    for (i = 0; i < s->ng; i++) {
        const Graph *g = &s->g[i];
        if (!((only < 0 && g->style.visible) || g->ordinal == only)) continue;
        color_hex(g->style.color, cb);
        for (k = 0; k < g->nis; k++) {
            const Isect *p = &g->is[k];
            double x = view_sx(v, p->x) * inv, y = view_sy(v, p->y) * inv;
            fmt_shortest(p->x, nb1, sizeof nb1);
            fmt_shortest(p->y, nb2, sizeof nb2);
            if (p->kind == RK_SEGMENT) {
                double x2 = view_sx(v, p->x2) * inv, y2 = view_sy(v, p->y2) * inv;
                char e1[64], e2[64];
                int cc0, cc1;
                if (!clip(&x, &y, &x2, &y2, 0, 0, W, H, &cc0, &cc1)) continue;
                fmt_shortest(p->axis == AXIS_OY ? p->y : p->x, e1, sizeof e1);
                fmt_shortest(p->axis == AXIS_OY ? p->y2 : p->x2, e2, sizeof e2);
                fprintf(f, "<path d=\"M%.2f %.2fL%.2f %.2f\" stroke=\"%s\" stroke-opacity=\"0.3\" stroke-width=\"7\" "
                           "stroke-linecap=\"round\"><title>Совпадает с осью %s на отрезке [%s; %s]</title></path>\n",
                        x, y, x2, y2, cb, p->axis == AXIS_OY ? "Oy" : "Ox", e1, e2);
                continue;
            }
            if (x < -5 || x > W + 5 || y < -5 || y > H + 5) continue;
            fprintf(f, "<circle cx=\"%.2f\" cy=\"%.2f\" r=\"4\" fill=\"#ffffff\" stroke=\"%s\" stroke-width=\"2\">"
                       "<title>(%s; %s)</title></circle>\n",
                    x, y, cb, nb1, nb2);
        }
    }
    fputs("</g>\n", f);

    /* легенда */
    if (ngr > 0) {
        double lh = 20, lw = 0, y0 = 10;
        int row = 0;
        for (i = 0; i < s->ng; i++) {
            const Graph *g = &s->g[i];
            double tw;
            if (!((only < 0 && g->style.visible) || g->ordinal == only)) continue;
            tw = 7.0 * (double)strlen(graph_name(g, buf, sizeof buf)) * 0.8 + 40;
            if (tw > lw) lw = tw;
        }
        if (lw > W - 20) lw = W - 20;
        fprintf(f, "<g id=\"legend\" font-size=\"13\">\n");
        fprintf(f, "<rect x=\"10\" y=\"%.2f\" width=\"%.2f\" height=\"%.2f\" rx=\"4\" fill=\"#ffffff\" fill-opacity=\"0.92\" "
                   "stroke=\"#c3ccd8\"/>\n",
                y0, lw, lh * ngr + 8);
        for (i = 0; i < s->ng; i++) {
            const Graph *g = &s->g[i];
            double yy;
            if (!((only < 0 && g->style.visible) || g->ordinal == only)) continue;
            color_hex(g->style.color, cb);
            yy = y0 + 4 + lh * row + lh / 2;
            fprintf(f, "<line x1=\"18\" y1=\"%.2f\" x2=\"40\" y2=\"%.2f\" stroke=\"%s\" stroke-width=\"%g\" "
                       "stroke-linecap=\"round\"/>\n",
                    yy, yy, cb, g->style.width);
            fprintf(f, "<text x=\"48\" y=\"%.2f\" fill=\"#1f2937\">", yy + 4.5);
            xml_escape(f, graph_name(g, buf, sizeof buf));
            fputs("</text>\n", f);
            row++;
        }
        fputs("</g>\n", f);
    }
    fputs("</svg>\n", f);

    if (ferror(f)) {
        if (err) snprintf(err, (size_t)errcap, "ошибка записи файла: %s", strerror(errno));
        fclose(f);
        return -1;
    }
    if (fclose(f) != 0) {
        if (err) snprintf(err, (size_t)errcap, "ошибка при закрытии файла: %s", strerror(errno));
        return -1;
    }
    return 0;
}
