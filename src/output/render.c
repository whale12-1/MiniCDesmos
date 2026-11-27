/* render.c — сетка, оси, подписи, кривые, маркеры, подсказки. Цвета — из темы (RenderTheme). */
#include "output/render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAX_LABELS 600

typedef struct Label {
    int x, y, w, h;
    wchar_t txt[64];
    COLORREF color;
    int bold;
    int pill;          /* подпись кривой: на цветной подложке */
    uint32_t pill_rgb;
} Label;

void render_theme_light(RenderTheme *t)
{
    t->bg = 0xFCFCFD;
    t->grid_minor = 0xF0F2F5;
    t->grid_major = 0xDDE2E9;
    t->axis = 0x334155;
    t->label = 0x5B6576;
    t->tip_bg = 0xFFFFFF;
    t->tip_border = 0xD5DBE3;
    t->tip_text = 0x1E2633;
    t->accent = 0x2563EB;
    t->shadow = 0x0F172A;
    t->dark = 0;
}

void render_theme_dark(RenderTheme *t)
{
    t->bg = 0x15181D;
    t->grid_minor = 0x1D2128;
    t->grid_major = 0x2A303A;
    t->axis = 0xA7B0BE;
    t->label = 0x8D97A6;
    t->tip_bg = 0x232830;
    t->tip_border = 0x3A414D;
    t->tip_text = 0xE6E9EE;
    t->accent = 0x60A5FA;
    t->shadow = 0x000000;
    t->dark = 1;
}

static COLORREF cref(uint32_t rgb) { return RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255); }

/* смесь двух цветов: k = 0 — a, k = 1 — b */
static uint32_t mix(uint32_t a, uint32_t b, double k)
{
    int r = (int)(((a >> 16) & 255) * (1 - k) + ((b >> 16) & 255) * k + 0.5);
    int g = (int)(((a >> 8) & 255) * (1 - k) + ((b >> 8) & 255) * k + 0.5);
    int bl = (int)((a & 255) * (1 - k) + (b & 255) * k + 0.5);
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

/* цвет кривой на экране: в тёмной теме осветляется на 22% — насыщенные цвета палитры
 * иначе плохо видны на тёмном фоне (в SVG сохраняется исходный цвет) */
static uint32_t curve_color(const RenderOpts *o, uint32_t c) { return o->th.dark ? mix(c, 0xFFFFFF, 0.22) : c; }

static int utf8_to_w(const char *s, wchar_t *w, int cap)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, w, cap);
    if (n <= 0) w[0] = 0;
    return n;
}

static int overlaps(const Label *a, const Label *b, int pad)
{
    return !(a->x + a->w + pad <= b->x || b->x + b->w + pad <= a->x || a->y + a->h <= b->y || b->y + b->h <= a->y);
}

/* точка привязки подписи кривой: самая правая точка ломаной внутри холста с отступом */
static int label_anchor(const Graph *g, int W, int H, double m, double *ax, double *ay)
{
    int k, found = 0;
    double best = -1e300;
    for (k = 0; k < g->curve.n; k++) {
        const Pt *p = &g->curve.pts[k];
        if (p->x < m || p->x > W - m || p->y < m || p->y > H - m) continue;
        if (p->x > best) {
            best = p->x;
            *ax = p->x;
            *ay = p->y;
            found = 1;
        }
    }
    return found;
}

int render_scene(Canvas *cv, HDC dc, const Scene *s, const RenderOpts *o)
{
    static Label labels[MAX_LABELS];
    const RenderTheme *th = &o->th;
    int nl = 0, i, k;
    const View *v = &s->view;
    double sc = o->scale > 0 ? o->scale : 1.0;
    int W = cv->w, H = cv->h;
    double ax, ay; /* экранные положения осей Oy (x=0) и Ox (y=0) */
    int oy_vis, ox_vis;
    SIZE sz;
    HGDIOBJ old_font;

    GdiFlush();
    cv_clear(cv, th->bg);
    if (!s->computed || W <= 0 || H <= 0) return 0;

    /* ---- сетка ---- */
    {
        int ratio_x = (int)floor(s->tx.step / s->tx.minor + 0.5), ratio_y = (int)floor(s->ty.step / s->ty.minor + 0.5);
        {
            double kx = view_kx(v), kk, k0, k1;
            if (s->tx.minor * kx >= 5) {
                k0 = ceil(v->xmin / s->tx.minor);
                k1 = floor(v->xmax / s->tx.minor);
                if (k1 - k0 < 4000)
                    for (kk = k0; kk <= k1; kk += 1)
                        if (fmod(fabs(kk), (double)ratio_x) != 0)
                            cv_vline(cv, (int)floor((kk * s->tx.minor - v->xmin) * kx), 0, H - 1, th->grid_minor, 1.0);
            }
        }
        {
            double ky = view_ky(v), kk, k0, k1;
            if (s->ty.minor * ky >= 5) {
                k0 = ceil(v->ymin / s->ty.minor);
                k1 = floor(v->ymax / s->ty.minor);
                if (k1 - k0 < 4000)
                    for (kk = k0; kk <= k1; kk += 1)
                        if (fmod(fabs(kk), (double)ratio_y) != 0)
                            cv_hline(cv, (int)floor((v->ymax - kk * s->ty.minor) * ky), 0, W - 1, th->grid_minor, 1.0);
            }
        }
        {
            double kx = view_kx(v), ky = view_ky(v), kk;
            for (kk = s->tx.k0; kk < s->tx.k0 + s->tx.count; kk += 1)
                cv_vline(cv, (int)floor((kk * s->tx.step - v->xmin) * kx), 0, H - 1, th->grid_major, 1.0);
            for (kk = s->ty.k0; kk < s->ty.k0 + s->ty.count; kk += 1)
                cv_hline(cv, (int)floor((v->ymax - kk * s->ty.step) * ky), 0, W - 1, th->grid_major, 1.0);
        }
    }

    /* ---- оси ---- */
    ax = view_sx(v, 0.0);
    ay = view_sy(v, 0.0);
    oy_vis = ax >= 0 && ax < W;
    ox_vis = ay >= 0 && ay < H;
    {
        double aw = 1.35 * sc, ah = 9 * sc, aw2 = 4 * sc;
        if (ox_vis) {
            double y = floor(ay) + 0.5;
            cv_line(cv, 0, y, W - 1.5 * sc, y, aw, th->axis, 1.0);
            cv_line(cv, W - ah, y - aw2, W - 1.0 * sc, y, aw, th->axis, 1.0);
            cv_line(cv, W - ah, y + aw2, W - 1.0 * sc, y, aw, th->axis, 1.0);
        }
        if (oy_vis) {
            double x = floor(ax) + 0.5;
            cv_line(cv, x, 1.5 * sc, x, H, aw, th->axis, 1.0);
            cv_line(cv, x - aw2, ah, x, 1.0 * sc, aw, th->axis, 1.0);
            cv_line(cv, x + aw2, ah, x, 1.0 * sc, aw, th->axis, 1.0);
        }
        {
            double kx = view_kx(v), ky = view_ky(v), kk, tl = 3 * sc;
            if (ox_vis)
                for (kk = s->tx.k0; kk < s->tx.k0 + s->tx.count; kk += 1) {
                    double px = floor((kk * s->tx.step - v->xmin) * kx) + 0.5;
                    if (kk == 0) continue;
                    cv_line(cv, px, floor(ay) + 0.5 - tl, px, floor(ay) + 0.5 + tl, 1.0, th->axis, 0.9);
                }
            if (oy_vis)
                for (kk = s->ty.k0; kk < s->ty.k0 + s->ty.count; kk += 1) {
                    double py = floor((v->ymax - kk * s->ty.step) * ky) + 0.5;
                    if (kk == 0) continue;
                    cv_line(cv, floor(ax) + 0.5 - tl, py, floor(ax) + 0.5 + tl, py, 1.0, th->axis, 0.9);
                }
        }
    }

    /* ---- подписи делений (раскладка; текст рисуется после растровых операций) ---- */
    old_font = SelectObject(dc, o->font ? (HGDIOBJ)o->font : GetStockObject(DEFAULT_GUI_FONT));
    {
        double kx = view_kx(v), ky = view_ky(v), kk;
        int pad = (int)(3 * sc), lh;
        char buf[64];
        GetTextExtentPoint32W(dc, L"0", 1, &sz);
        lh = sz.cy;
        for (kk = s->tx.k0; kk < s->tx.k0 + s->tx.count && nl < MAX_LABELS - 4; kk += 1) {
            double val = kk * s->tx.step, px = floor((val - v->xmin) * kx) + 0.5;
            Label *L = &labels[nl];
            int ly;
            if (kk == 0) continue;
            memset(L, 0, sizeof *L);
            fmt_tick(val, &s->tx, v->xmin, v->xmax, buf, sizeof buf);
            utf8_to_w(buf, L->txt, 64);
            GetTextExtentPoint32W(dc, L->txt, (int)wcslen(L->txt), &sz);
            if (ox_vis && ay + pad + lh + 2 <= H)
                ly = (int)(ay + pad + 1);
            else if (ox_vis || ay >= H)
                ly = H - lh - pad;
            else
                ly = pad;
            L->w = sz.cx;
            L->h = sz.cy;
            L->x = (int)(px - sz.cx / 2.0);
            L->y = ly;
            if (L->x < 2) L->x = 2;
            if (L->x + L->w > W - 2) L->x = W - 2 - L->w;
            L->color = cref(th->label);
            if (nl > 0 && overlaps(&labels[nl - 1], L, (int)(6 * sc))) continue;
            nl++;
        }
        {
            int first_y = nl;
            for (kk = s->ty.k0; kk < s->ty.k0 + s->ty.count && nl < MAX_LABELS - 4; kk += 1) {
                double val = kk * s->ty.step, py = floor((v->ymax - val) * ky) + 0.5;
                Label *L = &labels[nl];
                int lx;
                if (kk == 0) continue;
                memset(L, 0, sizeof *L);
                fmt_tick(val, &s->ty, v->ymin, v->ymax, buf, sizeof buf);
                utf8_to_w(buf, L->txt, 64);
                GetTextExtentPoint32W(dc, L->txt, (int)wcslen(L->txt), &sz);
                if (oy_vis && ax - pad - 2 - sz.cx >= 0)
                    lx = (int)(ax - pad - 2 - sz.cx);
                else if (oy_vis || ax < 0)
                    lx = pad;
                else
                    lx = W - pad - sz.cx;
                L->w = sz.cx;
                L->h = sz.cy;
                L->x = lx;
                L->y = (int)(py - sz.cy / 2.0);
                if (L->y < 2) L->y = 2;
                if (L->y + L->h > H - 2) L->y = H - 2 - L->h;
                L->color = cref(th->label);
                if (nl > first_y && overlaps(&labels[nl - 1], L, 0)) continue;
                nl++;
            }
        }
        if (ox_vis && oy_vis && nl < MAX_LABELS - 3) {
            Label *L = &labels[nl++];
            memset(L, 0, sizeof *L);
            wcscpy(L->txt, L"0");
            GetTextExtentPoint32W(dc, L->txt, 1, &sz);
            L->w = sz.cx;
            L->h = sz.cy;
            L->x = (int)(ax - pad - 2 - sz.cx);
            L->y = (int)(ay + pad + 1);
            L->color = cref(th->label);
        }
        if (o->font_bold) SelectObject(dc, o->font_bold);
        if (ox_vis && nl < MAX_LABELS - 2) {
            Label *L = &labels[nl++];
            memset(L, 0, sizeof *L);
            wcscpy(L->txt, L"x");
            GetTextExtentPoint32W(dc, L->txt, 1, &sz);
            L->w = sz.cx;
            L->h = sz.cy;
            L->x = (int)(W - 6 * sc - sz.cx);
            L->y = (int)(ay - 6 * sc - sz.cy);
            if (L->y < 2) L->y = (int)(ay + 6 * sc);
            L->color = cref(th->axis);
            L->bold = 1;
        }
        if (oy_vis && nl < MAX_LABELS - 1) {
            Label *L = &labels[nl++];
            memset(L, 0, sizeof *L);
            wcscpy(L->txt, L"y");
            GetTextExtentPoint32W(dc, L->txt, 1, &sz);
            L->w = sz.cx;
            L->h = sz.cy;
            L->x = (int)(ax + 8 * sc);
            L->y = (int)(2 * sc);
            if (L->x + L->w > W - 2) L->x = (int)(ax - 8 * sc - sz.cx);
            L->color = cref(th->axis);
            L->bold = 1;
        }
        SelectObject(dc, o->font ? (HGDIOBJ)o->font : GetStockObject(DEFAULT_GUI_FONT));
    }

    /* ---- кривые: сначала невыделенные, выделенная — поверх, с мягким ореолом ---- */
    for (k = 0; k < 2; k++) {
        for (i = 0; i < s->ng; i++) {
            const Graph *g = &s->g[i];
            int sel = g->ordinal == o->selected, p;
            uint32_t col = curve_color(o, g->style.color);
            double w;
            if (!g->style.visible || (k == 0) == sel) continue;
            w = g->style.width * sc;
            for (p = 0; p < g->curve.ns; p++) {
                int st = g->curve.start[p], len = ps_len(&g->curve, p);
                if (sel) cv_polyline(cv, g->curve.pts + st, len, w + 7 * sc, col, th->dark ? 0.22 : 0.15);
                cv_polyline(cv, g->curve.pts + st, len, w, col, 1.0);
            }
        }
    }

    /* ---- подписи кривых на холсте: «1  y = sin(x)» на цветной подложке у правого края ---- */
    if (o->curve_labels) {
        for (i = 0; i < s->ng && nl < MAX_LABELS - 1; i++) {
            const Graph *g = &s->g[i];
            double lx, lyy;
            Label *L = &labels[nl];
            wchar_t txt[48];
            int tries, ok = 0;
            if (!g->style.visible || !label_anchor(g, W, H, 24 * sc, &lx, &lyy)) continue;
            memset(L, 0, sizeof *L);
            utf8_to_w(g->src->text, txt, 48);
            if (wcslen(txt) > 26) wcscpy(txt + 24, L"…");
            _snwprintf(L->txt, 63, L"%ls", txt);
            L->txt[63] = 0;
            GetTextExtentPoint32W(dc, L->txt, (int)wcslen(L->txt), &sz);
            L->w = sz.cx + (int)(12 * sc);
            L->h = sz.cy + (int)(4 * sc);
            L->pill = 1;
            L->pill_rgb = curve_color(o, g->style.color);
            L->color = cref(L->pill_rgb);
            /* над точкой, левее; при наложении — ниже, затем ещё ниже */
            for (tries = 0; tries < 6 && !ok; tries++) {
                int j;
                L->x = (int)(lx - L->w - 6 * sc);
                L->y = (int)(lyy - L->h - 6 * sc + tries * (L->h + 4 * sc));
                if (L->x < 4) L->x = 4;
                if (L->y < 4) L->y = 4;
                if (L->y + L->h > H - 4) L->y = H - 4 - L->h;
                ok = 1;
                for (j = 0; j < nl; j++) /* ни на подписи делений и осей, ни на другие подписи кривых */
                    if (overlaps(&labels[j], L, 4)) ok = 0;
            }
            if (ok) nl++;
        }
    }

    /* ---- маркеры: пересечения с осями, экстремумы, пересечения графиков ---- */
    if (o->show_isects) {
        double r = 4.2 * sc;
        for (i = 0; i < s->ng; i++) {
            const Graph *g = &s->g[i];
            uint32_t col = curve_color(o, g->style.color);
            if (!g->style.visible) continue;
            for (k = 0; k < g->nis; k++) {
                const Isect *p = &g->is[k];
                double sx = view_sx(v, p->x), sy = view_sy(v, p->y);
                if (p->kind == RK_SEGMENT) {
                    double sx2 = view_sx(v, p->x2), sy2 = view_sy(v, p->y2);
                    cv_line(cv, sx, sy, sx2, sy2, 7 * sc, col, 0.30);
                    continue;
                }
                if (sx < -r || sx > W + r || sy < -r || sy > H + r) continue;
                /* ореол цвета фона отделяет маркер от кривой, на которой он лежит */
                cv_disc(cv, sx, sy, r + 2.2 * sc, th->bg, 0.9);
                cv_disc(cv, sx, sy, r, th->bg, 1.0);
                cv_ring(cv, sx, sy, r, 2.2 * sc, col, 1.0);
            }
            for (k = 0; k < g->nex; k++) { /* экстремум: залитый кружок с ореолом */
                double sx = view_sx(v, g->ex[k].x), sy = view_sy(v, g->ex[k].y);
                if (sx < -r || sx > W + r || sy < -r || sy > H + r) continue;
                cv_disc(cv, sx, sy, r + 1.8 * sc, th->bg, 1.0);
                cv_disc(cv, sx, sy, r, col, 1.0);
            }
        }
        for (k = 0; k < s->ncr; k++) { /* пересечение графиков: двухцветный маркер */
            const Crossing *c = &s->cr[k];
            double sx = view_sx(v, c->x), sy = view_sy(v, c->y);
            uint32_t ca = th->accent, cb = th->accent;
            if (sx < -r || sx > W + r || sy < -r || sy > H + r) continue;
            for (i = 0; i < s->ng; i++) {
                if (s->g[i].ordinal == c->a) ca = curve_color(o, s->g[i].style.color);
                if (s->g[i].ordinal == c->b) cb = curve_color(o, s->g[i].style.color);
            }
            cv_disc(cv, sx, sy, r + 3.2 * sc, th->bg, 1.0);
            cv_ring(cv, sx, sy, r + 1.0 * sc, 2.0 * sc, ca, 1.0);
            cv_disc(cv, sx, sy, r - 1.2 * sc, cb, 1.0);
        }
    }

    /* ---- подложки подписей ---- */
    for (i = 0; i < nl; i++) {
        const Label *L = &labels[i];
        if (L->pill) {
            cv_round_rect(cv, L->x, L->y, L->x + L->w, L->y + L->h, L->h / 2.0, th->bg, 0.92);
            cv_round_rect(cv, L->x, L->y, L->x + L->w, L->y + L->h, L->h / 2.0, L->pill_rgb, th->dark ? 0.18 : 0.10);
            cv_round_frame(cv, L->x + 0.5, L->y + 0.5, L->x + L->w - 0.5, L->y + L->h - 0.5, L->h / 2.0, 1.0, L->pill_rgb,
                           0.55);
        } else {
            cv_fill_rect(cv, L->x - 2, L->y, L->x + L->w + 2, L->y + L->h, th->bg, 0.82);
        }
    }

    /* ---- прямоугольник масштабирования ---- */
    if (o->zoom_rect) {
        int x0 = (int)floor(o->zr_x0 < o->zr_x1 ? o->zr_x0 : o->zr_x1), x1 = (int)floor(o->zr_x0 < o->zr_x1 ? o->zr_x1 : o->zr_x0);
        int y0 = (int)floor(o->zr_y0 < o->zr_y1 ? o->zr_y0 : o->zr_y1), y1 = (int)floor(o->zr_y0 < o->zr_y1 ? o->zr_y1 : o->zr_y0);
        cv_fill_rect(cv, x0, y0, x1 + 1, y1 + 1, th->accent, 0.10);
        cv_frame(cv, x0, y0, x1, y1, th->accent, 0.9);
    }

    /* ---- рамка фокуса клавиатуры ---- */
    if (o->focus_ring) cv_round_frame(cv, 1.5, 1.5, W - 1.5, H - 1.5, 6 * sc, 2.0 * sc, th->accent, 0.55);

    /* ---- подсказка: карточка со скруглением и тенью, цветная точка, первая строка — полужирная ---- */
    {
        RECT tr1 = {0, 0, 0, 0}, tr2 = {0, 0, 0, 0}, r1, r2;
        const wchar_t *nl1 = NULL;
        int show_tip = o->hover && o->hover_text[0];
        uint32_t col = th->accent;
        if (o->hover) {
            for (i = 0; i < s->ng; i++)
                if (s->g[i].ordinal == o->hover_graph) col = curve_color(o, s->g[i].style.color);
            cv_disc(cv, o->hover_sx, o->hover_sy, 7.0 * sc, col, 0.18);
            cv_disc(cv, o->hover_sx, o->hover_sy, 5.0 * sc, th->bg, 1.0);
            cv_disc(cv, o->hover_sx, o->hover_sy, 3.6 * sc, col, 1.0);
        }
        if (show_tip) {
            int bw, bh, bx, by, padx = (int)(12 * sc), pady = (int)(9 * sc), dot = (int)(14 * sc), gap = (int)(3 * sc);
            nl1 = wcschr(o->hover_text, L'\n');
            SelectObject(dc, o->font_tip ? (HGDIOBJ)o->font_tip : (o->font ? (HGDIOBJ)o->font : GetStockObject(DEFAULT_GUI_FONT)));
            DrawTextW(dc, o->hover_text, nl1 ? (int)(nl1 - o->hover_text) : -1, &tr1, DT_CALCRECT | DT_NOPREFIX | DT_SINGLELINE);
            SelectObject(dc, o->font ? (HGDIOBJ)o->font : GetStockObject(DEFAULT_GUI_FONT));
            if (nl1) DrawTextW(dc, nl1 + 1, -1, &tr2, DT_CALCRECT | DT_NOPREFIX);
            bw = (tr1.right > tr2.right ? tr1.right : tr2.right) + 2 * padx + dot;
            bh = tr1.bottom + (nl1 ? tr2.bottom + gap : 0) + 2 * pady;
            bx = (int)(o->hover_sx + 16 * sc);
            by = (int)(o->hover_sy + 16 * sc);
            if (bx + bw > W - 4) bx = (int)(o->hover_sx - 16 * sc - bw);
            if (by + bh > H - 4) by = (int)(o->hover_sy - 16 * sc - bh);
            if (bx < 4) bx = 4;
            if (by < 4) by = 4;
            cv_shadow(cv, bx, by + 2 * sc, bx + bw, by + bh + 2 * sc, 8 * sc, 10 * sc, th->shadow, th->dark ? 0.45 : 0.16);
            cv_round_rect(cv, bx, by, bx + bw, by + bh, 8 * sc, th->tip_bg, 0.98);
            cv_round_frame(cv, bx + 0.5, by + 0.5, bx + bw - 0.5, by + bh - 0.5, 8 * sc, 1.0, th->tip_border, 1.0);
            cv_disc(cv, bx + padx + 4 * sc, by + pady + tr1.bottom / 2.0, 4.0 * sc, col, 1.0);
            r1.left = bx + padx + dot;
            r1.top = by + pady;
            r1.right = bx + bw - padx;
            r1.bottom = r1.top + tr1.bottom;
            r2.left = r1.left;
            r2.top = r1.bottom + gap;
            r2.right = r1.right;
            r2.bottom = by + bh - pady;
            tr1 = r1;
            tr2 = r2;
        }

        /* ---- текст (GDI) ---- */
        GdiFlush();
        SetBkMode(dc, TRANSPARENT);
        for (i = 0; i < nl; i++) {
            const Label *L = &labels[i];
            if (L->bold && o->font_bold) SelectObject(dc, o->font_bold);
            SetTextColor(dc, L->color);
            TextOutW(dc, L->x + (L->pill ? (int)(6 * sc) : 0), L->y + (L->pill ? (int)(2 * sc) : 0), L->txt, (int)wcslen(L->txt));
            if (L->bold && o->font_bold) SelectObject(dc, o->font ? (HGDIOBJ)o->font : GetStockObject(DEFAULT_GUI_FONT));
        }
        if (show_tip) {
            SetTextColor(dc, cref(th->tip_text));
            SelectObject(dc, o->font_tip ? (HGDIOBJ)o->font_tip : (o->font ? (HGDIOBJ)o->font : GetStockObject(DEFAULT_GUI_FONT)));
            DrawTextW(dc, o->hover_text, nl1 ? (int)(nl1 - o->hover_text) : -1, &tr1, DT_NOPREFIX | DT_SINGLELINE);
            SelectObject(dc, o->font ? (HGDIOBJ)o->font : GetStockObject(DEFAULT_GUI_FONT));
            if (nl1) {
                SetTextColor(dc, cref(mix(th->tip_text, th->tip_bg, 0.25)));
                DrawTextW(dc, nl1 + 1, -1, &tr2, DT_NOPREFIX);
            }
        }
        GdiFlush();
    }
    SelectObject(dc, old_font);
    return 0;
}
