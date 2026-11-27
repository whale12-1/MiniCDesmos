#include "ui/ui.h"

static void trace_update(void);

/* ===================== вычисление и отрисовка ===================== */

void compute_now(void)
{
    RECT rc;
    View v;
    GetClientRect(A.canvas, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;
    if (!A.vs_valid) {
        vs_default(&A.vs, rc.right, rc.bottom);
        A.vs_valid = 1;
    }
    v = vs_view(&A.vs, rc.right, rc.bottom);
    A.scene.pi_ticks = A.pi_ticks;
    A.scene.show_extrema = A.extrema;
    scene_compute(&A.scene, &v, 96.0 * A.s);
    A.dirty = 0;
    if (A.trace) trace_update(); /* после сдвига или масштаба точка трассировки — на новом месте */
    log_calc_warnings();
    SetTimer(A.wnd, TIMER_LISTS, 120, NULL);
}

static int ensure_dib(int w, int h)
{
    BITMAPINFO bi;
    void *bits = NULL;
    if (w == A.bw && h == A.bh && A.dib) return 0;
    if (!A.mdc) A.mdc = CreateCompatibleDC(NULL);
    if (A.dib) {
        SelectObject(A.mdc, A.old_bmp);
        DeleteObject(A.dib);
        A.dib = NULL;
    }
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    A.dib = CreateDIBSection(A.mdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!A.dib || !bits) {
        log_msg(LOG_ERROR, LC_RENDER, "Не удалось создать буфер отрисовки %dx%d (код %lu)", w, h, GetLastError());
        A.bw = A.bh = 0;
        return -1;
    }
    A.old_bmp = (HBITMAP)SelectObject(A.mdc, A.dib);
    A.bits = (uint32_t *)bits;
    A.bw = w;
    A.bh = h;
    if (cv_attach(&A.cv, A.bits, w, h, w) < 0) {
        log_msg(LOG_ERROR, LC_RENDER, "Недостаточно памяти для маски сглаживания %dx%d", w, h);
        return -1;
    }
    return 0;
}

void request_compute(void)
{
    A.dirty = 1;
    InvalidateRect(A.canvas, NULL, FALSE);
}

void request_redraw(void) { InvalidateRect(A.canvas, NULL, FALSE); }

/* ===================== история вида ===================== *
 * Перед каждым изменением вида текущий вид кладётся в стек «назад»; непрерывный
 * жест (прокрутка колесом, перетаскивание) — одна запись: записи чаще 0,7 с сливаются. */

void view_push(void)
{
    static DWORD last = 0;
    DWORD now = GetTickCount();
    int gesture = now - last < 700;
    last = now;
    if (!A.vs_valid || gesture) return;
    if (A.hist_n == VIEW_HISTORY) {
        memmove(A.hist, A.hist + 1, sizeof(ViewState) * (VIEW_HISTORY - 1));
        A.hist_n--;
    }
    A.hist[A.hist_n++] = A.vs;
    A.fwd_n = 0;
}

void view_back(void)
{
    if (A.hist_n == 0) return;
    if (A.fwd_n < VIEW_HISTORY) A.fwd[A.fwd_n++] = A.vs;
    A.vs = A.hist[--A.hist_n];
    A.ro.hover = 0;
    request_compute();
}

void view_forward(void)
{
    if (A.fwd_n == 0) return;
    if (A.hist_n < VIEW_HISTORY) A.hist[A.hist_n++] = A.vs;
    A.vs = A.fwd[--A.fwd_n];
    A.ro.hover = 0;
    request_compute();
}

/* ===================== трассировка выбранной кривой ===================== */

static int trace_graph_ok(void)
{
    return A.selected >= 0 && A.selected < A.scene.ng &&
           (A.scene.g[A.selected].src->kind == EL_FUNC_X || A.scene.g[A.selected].src->kind == EL_FUNC_Y);
}

/* точка трассировки: значение и производная в точке trace_t, подсказка у точки */
static void trace_update(void)
{
    const Graph *g;
    const ExprLine *L;
    const View *v = &A.scene.view;
    Evaluator *e, *ed;
    double val, dv, px, py;
    char a[64], b[64], c[64];
    wchar_t wa[64], wb[64], wc[64], wt[300];
    if (!A.trace || !trace_graph_ok() || !A.scene.computed) return;
    g = &A.scene.g[A.selected];
    L = g->src;
    e = ev_new(L->f);
    ed = ev_new(L->df);
    if (!e) return;
    val = ev_eval(e, A.trace_t, 0);
    dv = ed ? ev_eval(ed, A.trace_t, 0) : NAN;
    ev_free(e);
    ev_free(ed);
    px = L->kind == EL_FUNC_X ? A.trace_t : val;
    py = L->kind == EL_FUNC_X ? val : A.trace_t;
    fmt_sig(px, 12, a, 64);
    fmt_sig(py, 12, b, 64);
    fmt_sig(dv, 8, c, 64);
    u2w(a, wa, 64);
    u2w(b, wb, 64);
    u2w(c, wc, 64);
    u2w(L->text, wt, 300);
    A.ro.hover = 1;
    A.ro.trace = 1;
    A.ro.hover_graph = g->ordinal;
    A.ro.hover_sx = view_sx(v, px);
    A.ro.hover_sy = isfinite(py) ? view_sy(v, py) : v->h / 2.0;
    _snwprintf(A.ro.hover_text, 511, L"%ls\nx = %ls\ny = %ls\n%ls′ = %ls   ←/→ — шаг, T — выход", wt, wa, wb,
               L->kind == EL_FUNC_X ? L"y" : L"x", wc);
    A.ro.hover_text[511] = 0;
    set_status(0, L"Трассировка: x = %ls, y = %ls", wa, wb);
}

void trace_toggle(void)
{
    if (!A.trace && !trace_graph_ok()) {
        set_status(0, L"Трассировка: выберите в списке график вида y(x) или x(y)");
        return;
    }
    A.trace = !A.trace;
    A.ro.trace = A.trace;
    A.ro.hover = 0;
    if (A.trace) {
        A.trace_t = A.scene.g[A.selected].src->kind == EL_FUNC_X ? A.vs.cx : A.vs.cy;
        trace_update();
        SetFocus(A.canvas);
    }
    request_redraw();
}

/* шаг трассировки на dpx пикселей; если точка ушла за край — сдвинуть вид */
static void trace_step(double dpx)
{
    const View *v = &A.scene.view;
    int fx = A.scene.g[A.selected].src->kind == EL_FUNC_X;
    double u = fx ? A.vs.ux : A.vs.uy, lo = fx ? v->xmin : v->ymin, hi = fx ? v->xmax : v->ymax;
    A.trace_t += dpx * u;
    if (A.trace_t < lo + 20 * u || A.trace_t > hi - 20 * u) {
        if (fx)
            A.vs.cx += (A.trace_t < lo + 20 * u ? -1 : 1) * 0.25 * (hi - lo);
        else
            A.vs.cy += (A.trace_t < lo + 20 * u ? -1 : 1) * 0.25 * (hi - lo);
        vs_clamp(&A.vs);
        compute_now();
    }
    trace_update();
    request_redraw();
}

/* ===================== холст: наведение ===================== */

static double round_to_pixel(double x, double u)
{
    double d = ceil(-log10(u)) + 1, p, r;
    if (d < 0) d = 0;
    if (d > 17) return x;
    p = pow(10.0, d);
    if (fabs(x * p) > 1e15) return x;
    r = floor(x * p + 0.5) / p;
    return isfinite(r) ? r : x;
}

void hover_update(int mx, int my)
{
    const View *v = &A.scene.view;
    double best = (8.0 * A.s) * (8.0 * A.s), bx = 0, by = 0, wx, wy;
    int bg = -1, i, k, p;
    char a[64], b[64];
    wchar_t wa[64], wb[64], wt[300];

    A.ro.hover = 0;
    A.ro.hover_text[0] = 0;
    if (!A.scene.computed || v->w <= 0) return;
    wx = view_wx(v, mx);
    wy = view_wy(v, my);
    fmt_sig(wx, 8, a, 64);
    fmt_sig(wy, 8, b, 64);
    u2w(a, wa, 64);
    u2w(b, wb, 64);
    set_status(0, L"x = %ls   y = %ls", wa, wb);

    /* точки пересечения */
    if (A.show_pts) {
        double bm = (7.0 * A.s) * (7.0 * A.s);
        int gi = -1, ki = -1;
        for (i = 0; i < A.scene.ng; i++) {
            const Graph *g = &A.scene.g[i];
            if (!g->style.visible) continue;
            for (k = 0; k < g->nis; k++) {
                double sx, sy, d2;
                if (g->is[k].kind == RK_SEGMENT) continue;
                sx = view_sx(v, g->is[k].x);
                sy = view_sy(v, g->is[k].y);
                d2 = (sx - mx) * (sx - mx) + (sy - my) * (sy - my);
                if (d2 < bm) {
                    bm = d2;
                    gi = i;
                    ki = k;
                }
            }
        }
        /* экстремумы и пересечения графиков */
        for (i = 0; i < A.scene.ng && gi < 0; i++) {
            const Graph *g = &A.scene.g[i];
            if (!g->style.visible) continue;
            for (k = 0; k < g->nex; k++) {
                double sx = view_sx(v, g->ex[k].x), sy = view_sy(v, g->ex[k].y), d2 = (sx - mx) * (sx - mx) + (sy - my) * (sy - my);
                if (d2 < bm) {
                    fmt_shortest(g->ex[k].x, a, 64);
                    fmt_shortest(g->ex[k].y, b, 64);
                    u2w(a, wa, 64);
                    u2w(b, wb, 64);
                    u2w(g->src->text, wt, 300);
                    A.ro.hover = 2;
                    A.ro.hover_graph = g->ordinal;
                    A.ro.hover_sx = sx;
                    A.ro.hover_sy = sy;
                    _snwprintf(A.ro.hover_text, 511, L"%ls\n%ls\nx = %ls\ny = %ls", wt,
                               g->ex[k].kind == EX_MAX ? L"Максимум" : L"Минимум", wa, wb);
                    A.ro.hover_text[511] = 0;
                    return;
                }
            }
        }
        for (k = 0; k < A.scene.ncr && gi < 0; k++) {
            const Crossing *c = &A.scene.cr[k];
            double sx = view_sx(v, c->x), sy = view_sy(v, c->y), d2 = (sx - mx) * (sx - mx) + (sy - my) * (sy - my);
            if (d2 < bm) {
                fmt_shortest(c->x, a, 64);
                fmt_shortest(c->y, b, 64);
                u2w(a, wa, 64);
                u2w(b, wb, 64);
                A.ro.hover = 2;
                A.ro.hover_graph = c->a;
                A.ro.hover_sx = sx;
                A.ro.hover_sy = sy;
                _snwprintf(A.ro.hover_text, 511, L"Пересечение графиков %d и %d\nx = %ls\ny = %ls", c->a + 1, c->b + 1, wa, wb);
                A.ro.hover_text[511] = 0;
                return;
            }
        }
        if (gi >= 0) {
            const Isect *q = &A.scene.g[gi].is[ki];
            fmt_shortest(q->x, a, 64);
            fmt_shortest(q->y, b, 64);
            u2w(a, wa, 64);
            u2w(b, wb, 64);
            u2w(A.scene.g[gi].src->text, wt, 300);
            A.ro.hover = 2;
            A.ro.hover_graph = gi;
            A.ro.hover_sx = view_sx(v, q->x);
            A.ro.hover_sy = view_sy(v, q->y);
            _snwprintf(A.ro.hover_text, 511, L"%ls\nПересечение с осью %ls (%ls)\nx = %ls\ny = %ls", wt, axis_name(q->axis),
                       kind_name(q->kind), wa, wb);
            A.ro.hover_text[511] = 0;
            return;
        }
    }

    /* ближайшая точка кривой */
    for (i = 0; i < A.scene.ng; i++) {
        const Graph *g = &A.scene.g[i];
        if (!g->style.visible) continue;
        for (p = 0; p < g->curve.ns; p++) {
            int st = g->curve.start[p], len = ps_len(&g->curve, p);
            const Pt *pt = g->curve.pts + st;
            for (k = 0; k + 1 < len || (len == 1 && k == 0); k++) {
                double x0 = pt[k].x, y0 = pt[k].y, x1 = len > 1 ? pt[k + 1].x : x0, y1 = len > 1 ? pt[k + 1].y : y0;
                double dx = x1 - x0, dy = y1 - y0, L2 = dx * dx + dy * dy, t = 0, qx, qy, d2;
                if (L2 > 0) t = ((mx - x0) * dx + (my - y0) * dy) / L2;
                if (t < 0) t = 0;
                if (t > 1) t = 1;
                qx = x0 + t * dx;
                qy = y0 + t * dy;
                d2 = (qx - mx) * (qx - mx) + (qy - my) * (qy - my);
                if (d2 < best) {
                    best = d2;
                    bg = i;
                    bx = qx;
                    by = qy;
                }
                if (len == 1) break;
            }
        }
    }
    if (bg < 0) return;
    {
        const Graph *g = &A.scene.g[bg];
        const ExprLine *L = g->src;
        double px = view_wx(v, bx), py = view_wy(v, by);
        Evaluator *e = ev_new(L->f);
        if (!e) return;
        if (L->kind == EL_FUNC_X) {
            px = round_to_pixel(px, A.vs.ux);
            py = ev_eval(e, px, 0);
        } else if (L->kind == EL_FUNC_Y) {
            py = round_to_pixel(py, A.vs.uy);
            px = ev_eval(e, py, 0);
        } else {
            /* проекция на кривую методом Ньютона по градиенту */
            Evaluator *ex = ev_new(L->df), *ey = ev_new(L->dfy);
            int it;
            if (ex && ey)
                for (it = 0; it < 6; it++) {
                    double F = ev_eval(e, px, py), gx = ev_eval(ex, px, py), gy = ev_eval(ey, px, py), g2 = gx * gx + gy * gy;
                    double nx, ny;
                    if (!(g2 > 0) || !isfinite(F)) break;
                    nx = px - F * gx / g2;
                    ny = py - F * gy / g2;
                    if (!isfinite(nx) || !isfinite(ny)) break;
                    if (fabs(nx - view_wx(v, bx)) > 4 * A.vs.ux * 8 || fabs(ny - view_wy(v, by)) > 4 * A.vs.uy * 8) break;
                    px = nx;
                    py = ny;
                }
            ev_free(ex);
            ev_free(ey);
        }
        ev_free(e);
        if (!isfinite(px) || !isfinite(py)) return;
        /* 15 значащих цифр: гарантированно точны после вычисления, без шума последнего бита */
        fmt_sig(px, 15, a, 64);
        fmt_sig(py, 15, b, 64);
        u2w(a, wa, 64);
        u2w(b, wb, 64);
        u2w(L->text, wt, 300);
        A.ro.hover = 1;
        A.ro.hover_graph = bg;
        A.ro.hover_sx = view_sx(v, px);
        A.ro.hover_sy = view_sy(v, py);
        if (fabs(A.ro.hover_sx - bx) > 30 || fabs(A.ro.hover_sy - by) > 30) {
            A.ro.hover_sx = bx;
            A.ro.hover_sy = by;
        }
        _snwprintf(A.ro.hover_text, 511, L"%ls\nx = %ls\ny = %ls", wt, wa, wb);
        A.ro.hover_text[511] = 0;
    }
}

/* ===================== холст: оконная процедура ===================== */

static void canvas_paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    if (rc.right > 0 && rc.bottom > 0) {
        if (ensure_dib(rc.right, rc.bottom) == 0) {
            if (A.dirty || A.scene.view.w != rc.right || A.scene.view.h != rc.bottom) compute_now();
            A.ro.scale = A.s;
            A.ro.selected = A.selected;
            A.ro.show_isects = A.show_pts;
            A.ro.curve_labels = A.curve_labels;
            A.ro.th = T.canvas;
            if (render_scene(&A.cv, A.mdc, &A.scene, &A.ro) != 0) {
                if (!A.render_failed) log_msg(LOG_ERROR, LC_RENDER, "Ошибка отрисовки сцены");
                A.render_failed = 1;
            }
            BitBlt(dc, 0, 0, rc.right, rc.bottom, A.mdc, 0, 0, SRCCOPY);
        } else {
            FillRect(dc, &rc, T.br_window);
            if (!A.render_failed) {
                A.render_failed = 1;
                SetBkMode(dc, TRANSPARENT);
                TextOutW(dc, 10, 10, L"Ошибка отрисовки: недостаточно памяти", 37);
            }
        }
    }
    EndPaint(h, &ps);
}

void canvas_size(int *w, int *h)
{
    RECT rc;
    GetClientRect(A.canvas, &rc);
    *w = rc.right;
    *h = rc.bottom;
}

void zoom_at(double px, double py, double fx, double fy)
{
    int w, h;
    canvas_size(&w, &h);
    vs_zoom_at(&A.vs, w, h, px, py, fx, fy);
    A.ro.hover = 0;
    request_compute();
}

void reset_view(void)
{
    int w, h;
    canvas_size(&w, &h);
    vs_default(&A.vs, w, h);
    A.vs_valid = 1;
    A.ro.hover = 0;
    request_compute();
}

static void canvas_menu(int x, int y)
{
    HMENU m = CreatePopupMenu();
    POINT pt;
    AppendMenuW(m, MF_STRING, IDM_ZOOMIN, L"Приблизить\t+");
    AppendMenuW(m, MF_STRING, IDM_ZOOMOUT, L"Отдалить\t−");
    AppendMenuW(m, MF_STRING, IDM_RESET, L"Сбросить вид\tHome");
    AppendMenuW(m, MF_STRING, IDM_EQUAL, L"Равный масштаб осей\tE");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_SAVE_ALL, L"Сохранить все графики в SVG…\tCtrl+S");
    AppendMenuW(m, MF_STRING | (A.selected >= 0 ? 0 : MF_GRAYED), IDM_SAVE_ONE, L"Сохранить выбранный график в SVG…\tCtrl+Shift+S");
    pt.x = x;
    pt.y = y;
    ClientToScreen(A.canvas, &pt);
    TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, A.wnd, NULL);
    DestroyMenu(m);
}

LRESULT CALLBACK canvas_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: canvas_paint(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
        if (A.vs_valid) A.dirty = 1;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursor(NULL, A.panning ? IDC_SIZEALL : IDC_CROSS));
            return TRUE;
        }
        break;
    case WM_MOUSEWHEEL: {
        POINT pt;
        double steps = (double)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA, f = pow(1.2, steps);
        int mk = GET_KEYSTATE_WPARAM(wp);
        pt.x = GET_X_LPARAM(lp);
        pt.y = GET_Y_LPARAM(lp);
        ScreenToClient(h, &pt);
        view_push();
        zoom_at(pt.x, pt.y, (mk & MK_SHIFT) ? 1.0 : f, (mk & MK_CONTROL) ? 1.0 : f);
        return 0;
    }
    case WM_LBUTTONDOWN:
        SetFocus(h);
        SetCapture(h);
        view_push();
        A.panning = 1;
        A.last.x = GET_X_LPARAM(lp);
        A.last.y = GET_Y_LPARAM(lp);
        A.ro.hover = 0;
        SetCursor(LoadCursor(NULL, IDC_SIZEALL));
        return 0;
    case WM_LBUTTONUP:
        if (A.panning) {
            A.panning = 0;
            ReleaseCapture();
        }
        return 0;
    case WM_LBUTTONDBLCLK: {
        double f = (wp & MK_SHIFT) ? 0.5 : 2.0;
        view_push();
        zoom_at(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), f, f);
        return 0;
    }
    case WM_RBUTTONDOWN:
        SetFocus(h);
        SetCapture(h);
        A.rdrag = 1;
        A.rmoved = 0;
        A.rstart.x = GET_X_LPARAM(lp);
        A.rstart.y = GET_Y_LPARAM(lp);
        return 0;
    case WM_RBUTTONUP:
        if (A.rdrag) {
            int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
            A.rdrag = 0;
            ReleaseCapture();
            A.ro.zoom_rect = 0;
            if (A.rmoved && abs(x - A.rstart.x) > 4 && abs(y - A.rstart.y) > 4) {
                const View *v = &A.scene.view;
                int w, hh;
                canvas_size(&w, &hh);
                view_push();
                vs_fit(&A.vs, w, hh, view_wx(v, A.rstart.x), view_wy(v, A.rstart.y), view_wx(v, x), view_wy(v, y));
                request_compute();
            } else {
                request_redraw();
                canvas_menu(x, y);
            }
        }
        return 0;
    case WM_CAPTURECHANGED:
        A.panning = 0;
        if (A.rdrag) {
            A.rdrag = 0;
            A.ro.zoom_rect = 0;
            request_redraw();
        }
        return 0;
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        if (!A.tracking) {
            TRACKMOUSEEVENT t;
            t.cbSize = sizeof t;
            t.dwFlags = TME_LEAVE;
            t.hwndTrack = h;
            t.dwHoverTime = 0;
            TrackMouseEvent(&t);
            A.tracking = 1;
        }
        if (A.panning) {
            vs_pan(&A.vs, x - A.last.x, y - A.last.y);
            A.last.x = x;
            A.last.y = y;
            request_compute();
        } else if (A.rdrag) {
            A.rmoved = 1;
            A.ro.zoom_rect = 1;
            A.ro.zr_x0 = A.rstart.x;
            A.ro.zr_y0 = A.rstart.y;
            A.ro.zr_x1 = x;
            A.ro.zr_y1 = y;
            request_redraw();
        } else if (!A.trace) {
            hover_update(x, y);
            request_redraw();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        A.tracking = 0;
        if (A.ro.hover && !A.trace) {
            A.ro.hover = 0;
            request_redraw();
        }
        return 0;
    case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
    case WM_SETFOCUS:
        A.ro.focus_ring = (GetAsyncKeyState(VK_TAB) & 0x8000) != 0; /* рамка — только при переходе клавишей Tab */
        request_redraw();
        return 0;
    case WM_KILLFOCUS:
        A.ro.focus_ring = 0;
        request_redraw();
        return 0;
    case WM_KEYDOWN: {
        int w, hh;
        double step = (GetKeyState(VK_SHIFT) & 0x8000) ? 5 : 60;
        canvas_size(&w, &hh);
        if (A.trace && (wp == VK_LEFT || wp == VK_RIGHT)) {
            trace_step((wp == VK_RIGHT ? 1 : -1) * ((GetKeyState(VK_SHIFT) & 0x8000) ? 10.0 : 1.0));
            return 0;
        }
        if (wp == 'T' || (wp == VK_ESCAPE && A.trace)) {
            trace_toggle();
            return 0;
        }
        if (wp != VK_SHIFT && wp != VK_CONTROL && wp != VK_MENU) view_push();
        switch (wp) {
        case VK_LEFT: vs_pan(&A.vs, step, 0); request_compute(); return 0;
        case VK_RIGHT: vs_pan(&A.vs, -step, 0); request_compute(); return 0;
        case VK_UP: vs_pan(&A.vs, 0, step); request_compute(); return 0;
        case VK_DOWN: vs_pan(&A.vs, 0, -step); request_compute(); return 0;
        case VK_ADD:
        case VK_OEM_PLUS: zoom_at(w / 2.0, hh / 2.0, 1.25, 1.25); return 0;
        case VK_SUBTRACT:
        case VK_OEM_MINUS: zoom_at(w / 2.0, hh / 2.0, 0.8, 0.8); return 0;
        case VK_HOME:
        case '0': reset_view(); return 0;
        case 'E':
            A.vs.uy = A.vs.ux;
            vs_clamp(&A.vs);
            request_compute();
            return 0;
        default: break;
        }
        break;
    }
    default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
