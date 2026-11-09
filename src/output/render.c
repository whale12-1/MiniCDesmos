/* render.c — сетка, оси, подписи, кривые, маркеры пересечений, подсказки. */
#include "output/render.h"

#include <math.h>

#define C_BG 0xFFFFFF
#define C_MINOR 0xEFF2F6
#define C_MAJOR 0xD8DEE7
#define C_AXIS 0x2F3742
#define C_LABEL 0x4B5563

#define MAX_LABELS 600

typedef struct Label {
    int x, y, w, h;
    wchar_t txt[64];
    COLORREF color;
    int bold;
} Label;

static COLORREF cref(uint32_t rgb) { return RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255); }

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

int render_scene(Canvas *cv, HDC dc, const Scene *s, const RenderOpts *o)
{
    static Label labels[MAX_LABELS];
    int nl = 0, i, k;
    const View *v = &s->view;
    double sc = o->scale > 0 ? o->scale : 1.0;
    int W = cv->w, H = cv->h;
    double ax, ay; /* экранные положения осей Oy (x=0) и Ox (y=0) */
    int oy_vis, ox_vis;
    SIZE sz;
    HGDIOBJ old_font;

    GdiFlush();
    cv_clear(cv, C_BG);
    if (!s->computed || W <= 0 || H <= 0) return 0;

    /* ---- сетка ---- */
    {
        int ratio_x = (int)floor(s->tx.step / s->tx.minor + 0.5), ratio_y = (int)floor(s->ty.step / s->ty.minor + 0.5);
        /* вспомогательные линии (шаги по осям могут различаться) */
        {
            double kx = view_kx(v), kk, k0, k1;
            if (s->tx.minor * kx >= 5) {
                k0 = ceil(v->xmin / s->tx.minor);
                k1 = floor(v->xmax / s->tx.minor);
                if (k1 - k0 < 4000)
                    for (kk = k0; kk <= k1; kk += 1)
                        if (fmod(fabs(kk), (double)ratio_x) != 0)
                            cv_vline(cv, (int)floor((kk * s->tx.minor - v->xmin) * kx), 0, H - 1, C_MINOR, 1.0);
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
                            cv_hline(cv, (int)floor((v->ymax - kk * s->ty.minor) * ky), 0, W - 1, C_MINOR, 1.0);
            }
        }
        /* основные */
        {
            double kx = view_kx(v), ky = view_ky(v), kk;
            for (kk = s->tx.k0; kk < s->tx.k0 + s->tx.count; kk += 1)
                cv_vline(cv, (int)floor((kk * s->tx.step - v->xmin) * kx), 0, H - 1, C_MAJOR, 1.0);
            for (kk = s->ty.k0; kk < s->ty.k0 + s->ty.count; kk += 1)
                cv_hline(cv, (int)floor((v->ymax - kk * s->ty.step) * ky), 0, W - 1, C_MAJOR, 1.0);
        }
    }

    /* ---- оси ---- */
    ax = view_sx(v, 0.0);
    ay = view_sy(v, 0.0);
    oy_vis = ax >= 0 && ax < W;
    ox_vis = ay >= 0 && ay < H;
    {
        double aw = 1.25 * sc, ah = 9 * sc, aw2 = 4 * sc;
        if (ox_vis) {
            double y = floor(ay) + 0.5;
            cv_line(cv, 0, y, W - 1.5 * sc, y, aw, C_AXIS, 1.0);
            cv_line(cv, W - ah, y - aw2, W - 1.0 * sc, y, aw, C_AXIS, 1.0);
            cv_line(cv, W - ah, y + aw2, W - 1.0 * sc, y, aw, C_AXIS, 1.0);
        }
        if (oy_vis) {
            double x = floor(ax) + 0.5;
            cv_line(cv, x, 1.5 * sc, x, H, aw, C_AXIS, 1.0);
            cv_line(cv, x - aw2, ah, x, 1.0 * sc, aw, C_AXIS, 1.0);
            cv_line(cv, x + aw2, ah, x, 1.0 * sc, aw, C_AXIS, 1.0);
        }
        /* засечки */
        {
            double kx = view_kx(v), ky = view_ky(v), kk, tl = 3 * sc;
            if (ox_vis)
                for (kk = s->tx.k0; kk < s->tx.k0 + s->tx.count; kk += 1) {
                    double px = floor((kk * s->tx.step - v->xmin) * kx) + 0.5;
                    if (kk == 0) continue;
                    cv_line(cv, px, floor(ay) + 0.5 - tl, px, floor(ay) + 0.5 + tl, 1.0, C_AXIS, 0.9);
                }
            if (oy_vis)
                for (kk = s->ty.k0; kk < s->ty.k0 + s->ty.count; kk += 1) {
                    double py = floor((v->ymax - kk * s->ty.step) * ky) + 0.5;
                    if (kk == 0) continue;
                    cv_line(cv, floor(ax) + 0.5 - tl, py, floor(ax) + 0.5 + tl, py, 1.0, C_AXIS, 0.9);
                }
        }
    }

    /* ---- подписи делений (раскладка; рисуются после растровых операций) ---- */
    old_font = SelectObject(dc, o->font ? (HGDIOBJ)o->font : GetStockObject(DEFAULT_GUI_FONT));
    {
        double kx = view_kx(v), ky = view_ky(v), kk;
        int pad = (int)(3 * sc), lh;
        char buf[64];
        GetTextExtentPoint32W(dc, L"0", 1, &sz);
        lh = sz.cy;
        /* по x */
        for (kk = s->tx.k0; kk < s->tx.k0 + s->tx.count && nl < MAX_LABELS - 4; kk += 1) {
            double val = kk * s->tx.step, px = floor((val - v->xmin) * kx) + 0.5;
            Label *L = &labels[nl];
            int ly;
            if (kk == 0) continue;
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
            L->color = cref(C_LABEL);
            L->bold = 0;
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
                L->color = cref(C_LABEL);
                L->bold = 0;
                if (nl > first_y && overlaps(&labels[nl - 1], L, 0)) continue;
                nl++;
            }
        }
        /* начало координат и имена осей */
        if (ox_vis && oy_vis && nl < MAX_LABELS - 3) {
            Label *L = &labels[nl++];
            wcscpy(L->txt, L"0");
            GetTextExtentPoint32W(dc, L->txt, 1, &sz);
            L->w = sz.cx;
            L->h = sz.cy;
            L->x = (int)(ax - pad - 2 - sz.cx);
            L->y = (int)(ay + pad + 1);
            L->color = cref(C_LABEL);
            L->bold = 0;
        }
        if (o->font_bold) SelectObject(dc, o->font_bold);
        if (ox_vis && nl < MAX_LABELS - 2) {
            Label *L = &labels[nl++];
            wcscpy(L->txt, L"x");
            GetTextExtentPoint32W(dc, L->txt, 1, &sz);
            L->w = sz.cx;
            L->h = sz.cy;
            L->x = (int)(W - 6 * sc - sz.cx);
            L->y = (int)(ay - 6 * sc - sz.cy);
            if (L->y < 2) L->y = (int)(ay + 6 * sc);
            L->color = cref(C_AXIS);
            L->bold = 1;
        }
        if (oy_vis && nl < MAX_LABELS - 1) {
            Label *L = &labels[nl++];
            wcscpy(L->txt, L"y");
            GetTextExtentPoint32W(dc, L->txt, 1, &sz);
            L->w = sz.cx;
            L->h = sz.cy;
            L->x = (int)(ax + 8 * sc);
            L->y = (int)(2 * sc);
            if (L->x + L->w > W - 2) L->x = (int)(ax - 8 * sc - sz.cx);
            L->color = cref(C_AXIS);
            L->bold = 1;
        }
        SelectObject(dc, o->font ? (HGDIOBJ)o->font : GetStockObject(DEFAULT_GUI_FONT));
    }

    /* ---- кривые: сначала невыделенные, выделенная — поверх ---- */
    for (k = 0; k < 2; k++) {
        for (i = 0; i < s->ng; i++) {
            const Graph *g = &s->g[i];
            int sel = g->ordinal == o->selected, p;
            double w;
            if (!g->style.visible || (k == 0) == sel) continue;
            w = g->style.width * sc;
            for (p = 0; p < g->curve.ns; p++) {
                int st = g->curve.start[p], len = ps_len(&g->curve, p);
                if (sel) cv_polyline(cv, g->curve.pts + st, len, w + 6 * sc, g->style.color, 0.16);
                cv_polyline(cv, g->curve.pts + st, len, w, g->style.color, 1.0);
            }
        }
    }

    /* ---- точки пересечения с осями ---- */
    if (o->show_isects) {
        double r = 4.0 * sc;
        for (i = 0; i < s->ng; i++) {
            const Graph *g = &s->g[i];
            if (!g->style.visible) continue;
            for (k = 0; k < g->nis; k++) {
                const Isect *p = &g->is[k];
                double sx = view_sx(v, p->x), sy = view_sy(v, p->y);
                if (p->kind == RK_SEGMENT) {
                    double sx2 = view_sx(v, p->x2), sy2 = view_sy(v, p->y2);
                    cv_line(cv, sx, sy, sx2, sy2, 7 * sc, g->style.color, 0.30);
                    continue;
                }
                if (sx < -r || sx > W + r || sy < -r || sy > H + r) continue;
                cv_disc(cv, sx, sy, r + 1.0 * sc, 0xFFFFFF, 1.0);
                cv_ring(cv, sx, sy, r, 2.0 * sc, g->style.color, 1.0);
            }
        }
    }

    /* ---- подложки подписей ---- */
    for (i = 0; i < nl; i++) {
        const Label *L = &labels[i];
        cv_fill_rect(cv, L->x - 2, L->y, L->x + L->w + 2, L->y + L->h, C_BG, 0.82);
    }

    /* ---- прямоугольник масштабирования ---- */
    if (o->zoom_rect) {
        int x0 = (int)floor(o->zr_x0 < o->zr_x1 ? o->zr_x0 : o->zr_x1), x1 = (int)floor(o->zr_x0 < o->zr_x1 ? o->zr_x1 : o->zr_x0);
        int y0 = (int)floor(o->zr_y0 < o->zr_y1 ? o->zr_y0 : o->zr_y1), y1 = (int)floor(o->zr_y0 < o->zr_y1 ? o->zr_y1 : o->zr_y0);
        cv_fill_rect(cv, x0, y0, x1 + 1, y1 + 1, 0x2563EB, 0.08);
        cv_frame(cv, x0, y0, x1, y1, 0x2563EB, 0.9);
    }

    /* ---- подсказка ---- */
    {
        RECT tr = {0, 0, 0, 0};
        int show_tip = o->hover && o->hover_text[0];
        if (o->hover) {
            uint32_t col = 0x2563EB;
            for (i = 0; i < s->ng; i++)
                if (s->g[i].ordinal == o->hover_graph) col = s->g[i].style.color;
            cv_disc(cv, o->hover_sx, o->hover_sy, 5.5 * sc, 0xFFFFFF, 1.0);
            cv_disc(cv, o->hover_sx, o->hover_sy, 4.0 * sc, col, 1.0);
        }
        if (show_tip) {
            int bw, bh, bx, by, padt = (int)(6 * sc);
            DrawTextW(dc, o->hover_text, -1, &tr, DT_CALCRECT | DT_NOPREFIX);
            bw = tr.right - tr.left + 2 * padt;
            bh = tr.bottom - tr.top + 2 * padt;
            bx = (int)(o->hover_sx + 14 * sc);
            by = (int)(o->hover_sy + 14 * sc);
            if (bx + bw > W - 2) bx = (int)(o->hover_sx - 14 * sc - bw);
            if (by + bh > H - 2) by = (int)(o->hover_sy - 14 * sc - bh);
            if (bx < 2) bx = 2;
            if (by < 2) by = 2;
            cv_fill_rect(cv, bx, by, bx + bw, by + bh, 0xFFFFFF, 0.96);
            cv_frame(cv, bx, by, bx + bw - 1, by + bh - 1, 0xC3CCD8, 1.0);
            tr.left = bx + padt;
            tr.top = by + padt;
            tr.right = bx + bw - padt;
            tr.bottom = by + bh - padt;
        }

        /* ---- текст (GDI) ---- */
        GdiFlush();
        SetBkMode(dc, TRANSPARENT);
        for (i = 0; i < nl; i++) {
            const Label *L = &labels[i];
            if (L->bold && o->font_bold) SelectObject(dc, o->font_bold);
            SetTextColor(dc, L->color);
            TextOutW(dc, L->x, L->y, L->txt, (int)wcslen(L->txt));
            if (L->bold && o->font_bold) SelectObject(dc, o->font ? (HGDIOBJ)o->font : GetStockObject(DEFAULT_GUI_FONT));
        }
        if (show_tip) {
            SetTextColor(dc, RGB(0x1F, 0x29, 0x37));
            DrawTextW(dc, o->hover_text, -1, &tr, DT_NOPREFIX);
        }
        GdiFlush();
    }
    SelectObject(dc, old_font);
    return 0;
}
