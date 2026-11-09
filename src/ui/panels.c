#include "ui/ui.h"

/* ===================== списки ===================== */

static HBITMAP swatch_bitmap(uint32_t color, int sz)
{
    HDC sdc = GetDC(NULL), dc = CreateCompatibleDC(sdc);
    HBITMAP bmp = CreateCompatibleBitmap(sdc, sz, sz);
    HGDIOBJ old = SelectObject(dc, bmp);
    RECT r = {0, 0, sz, sz};
    HBRUSH bg = CreateSolidBrush(GetSysColor(COLOR_WINDOW));
    HBRUSH br = CreateSolidBrush(RGB((color >> 16) & 255, (color >> 8) & 255, color & 255));
    FillRect(dc, &r, bg);
    InflateRect(&r, -1, -sz / 4);
    FillRect(dc, &r, br);
    SelectObject(dc, old);
    DeleteObject(bg);
    DeleteObject(br);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    return bmp;
}

void update_graph_list(void)
{
    int i, sz = S(16);
    A.updating = 1;
    SendMessageW(A.graphs, WM_SETREDRAW, FALSE, 0);
    SendMessageW(A.graphs, LVM_DELETEALLITEMS, 0, 0);
    if (A.il) ImageList_Destroy(A.il);
    A.il = ImageList_Create(sz, sz, ILC_COLOR32, A.scene.ng > 0 ? A.scene.ng : 1, 4);
    for (i = 0; i < A.scene.ng; i++) {
        HBITMAP b = swatch_bitmap(A.scene.g[i].style.color, sz);
        ImageList_Add(A.il, b, NULL);
        DeleteObject(b);
    }
    SendMessageW(A.graphs, LVM_SETIMAGELIST, LVSIL_SMALL, (LPARAM)A.il);
    for (i = 0; i < A.scene.ng; i++) {
        const Graph *g = &A.scene.g[i];
        LVITEMW it;
        wchar_t num[16], expr[600], wid[32];
        memset(&it, 0, sizeof it);
        swprintf(num, 16, L"%d", i + 1);
        u2w(g->src->text, expr, 600);
        swprintf(wid, 32, L"%g px", (double)g->style.width);
        it.mask = LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM;
        it.iItem = i;
        it.pszText = num;
        it.iImage = i;
        it.lParam = i;
        SendMessageW(A.graphs, LVM_INSERTITEMW, 0, (LPARAM)&it);
        it.mask = LVIF_TEXT;
        it.iSubItem = 1;
        it.pszText = expr;
        SendMessageW(A.graphs, LVM_SETITEMTEXTW, (WPARAM)i, (LPARAM)&it);
        it.iSubItem = 2;
        it.pszText = wid;
        SendMessageW(A.graphs, LVM_SETITEMTEXTW, (WPARAM)i, (LPARAM)&it);
        ListView_SetCheckState(A.graphs, i, g->style.visible ? TRUE : FALSE);
    }
    if (A.selected >= A.scene.ng) A.selected = A.scene.ng - 1;
    if (A.selected >= 0) ListView_SetItemState(A.graphs, A.selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    SendMessageW(A.graphs, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(A.graphs, NULL, TRUE);
    A.updating = 0;
}

void refresh_graph_row(int i)
{
    LVITEMW it;
    wchar_t wid[32];
    HBITMAP b;
    if (i < 0 || i >= A.scene.ng) return;
    b = swatch_bitmap(A.scene.g[i].style.color, S(16));
    ImageList_Replace(A.il, i, b, NULL);
    DeleteObject(b);
    memset(&it, 0, sizeof it);
    swprintf(wid, 32, L"%g px", (double)A.scene.g[i].style.width);
    it.iSubItem = 2;
    it.pszText = wid;
    SendMessageW(A.graphs, LVM_SETITEMTEXTW, (WPARAM)i, (LPARAM)&it);
    InvalidateRect(A.graphs, NULL, FALSE);
}

void sync_width_combo(void)
{
    static const double widths[] = {0.5, 1, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10};
    int i, best = 3;
    double w = (A.selected >= 0 && A.selected < A.scene.ng) ? A.scene.g[A.selected].style.width : 2.0, bd = 1e9;
    for (i = 0; i < 11; i++)
        if (fabs(widths[i] - w) < bd) {
            bd = fabs(widths[i] - w);
            best = i;
        }
    SendMessageW(A.cb_width, CB_SETCURSEL, (WPARAM)best, 0);
    EnableWindow(A.cb_width, A.selected >= 0);
    EnableWindow(A.b_color, A.selected >= 0);
    EnableWindow(A.b_svg1, A.selected >= 0);
}

void update_points_list(void)
{
    int i, k, row = 0;
    wchar_t buf[128];
    char nb[64], nb2[64];
    SendMessageW(A.points, WM_SETREDRAW, FALSE, 0);
    SendMessageW(A.points, LVM_DELETEALLITEMS, 0, 0);
    for (i = 0; i < A.scene.ng && row < 5000; i++) {
        const Graph *g = &A.scene.g[i];
        if (!g->style.visible) continue;
        for (k = 0; k < g->nis && row < 5000; k++) {
            const Isect *p = &g->is[k];
            LVITEMW it;
            memset(&it, 0, sizeof it);
            swprintf(buf, 128, L"%d", i + 1);
            it.mask = LVIF_TEXT | LVIF_PARAM;
            it.iItem = row;
            it.pszText = buf;
            it.lParam = (LPARAM)(i * 100000 + k);
            SendMessageW(A.points, LVM_INSERTITEMW, 0, (LPARAM)&it);
            it.mask = LVIF_TEXT;
            it.iSubItem = 1;
            it.pszText = (LPWSTR)axis_name(p->axis);
            SendMessageW(A.points, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&it);
            if (p->kind == RK_SEGMENT) {
                if (p->axis == AXIS_OX) {
                    fmt_shortest(p->x, nb, 64);
                    fmt_shortest(p->x2, nb2, 64);
                    {
                        wchar_t a[64], b[64];
                        u2w(nb, a, 64);
                        u2w(nb2, b, 64);
                        swprintf(buf, 128, L"[%ls; %ls]", a, b);
                    }
                } else {
                    wcscpy(buf, L"0");
                }
            } else {
                fmt_shortest(p->x, nb, 64);
                u2w(nb, buf, 128);
            }
            it.iSubItem = 2;
            it.pszText = buf;
            SendMessageW(A.points, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&it);
            if (p->kind == RK_SEGMENT && p->axis == AXIS_OY) {
                fmt_shortest(p->y, nb, 64);
                fmt_shortest(p->y2, nb2, 64);
                {
                    wchar_t a[64], b[64];
                    u2w(nb, a, 64);
                    u2w(nb2, b, 64);
                    swprintf(buf, 128, L"[%ls; %ls]", a, b);
                }
            } else {
                fmt_shortest(p->y, nb, 64);
                u2w(nb, buf, 128);
            }
            it.iSubItem = 3;
            it.pszText = buf;
            SendMessageW(A.points, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&it);
            it.iSubItem = 4;
            it.pszText = (LPWSTR)kind_name(p->kind);
            SendMessageW(A.points, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&it);
            row++;
        }
    }
    SendMessageW(A.points, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(A.points, NULL, TRUE);
    swprintf(buf, 128, L"Пересечения с осями (в видимой области): %d", row);
    SetWindowTextW(A.l_points, buf);
}

/* сообщения: ошибки ввода, значения констант, предупреждения вычисления */
void update_messages(void)
{
    size_t cap = 65536, n = 0;
    wchar_t *out = (wchar_t *)malloc(cap * sizeof(wchar_t));
    int i, any = 0;
    if (!out) return;
    out[0] = 0;
#define PUT(...)                                                                     \
    do {                                                                             \
        if (n < cap - 1) {                                                           \
            int w_ = _snwprintf(out + n, cap - 1 - n, __VA_ARGS__);                  \
            if (w_ > 0) n += (size_t)w_;                                             \
            else n = cap - 1;                                                        \
            out[n] = 0;                                                              \
        }                                                                            \
    } while (0)
    for (i = 0; i < A.scene.doc.count; i++) {
        const ExprLine *L = &A.scene.doc.lines[i];
        wchar_t m[300], t[200];
        if (L->has_error) {
            int col = u8_to_u16_len(L->text, L->err.pos) + 1;
            u2w(L->err.msg, m, 300);
            if (L->err.len > 0)
                PUT(L"✖ Строка %d, символ %d: %ls\r\n", i + 1, col, m);
            else
                PUT(L"✖ Строка %d: %ls\r\n", i + 1, m);
            any = 1;
        } else if (L->kind == EL_CONST && L->f) {
            double v = 0;
            char nb[64];
            prog_is_const(L->f, &v);
            fmt_shortest(v, nb, 64);
            u2w(L->name, t, 200);
            u2w(nb, m, 300);
            PUT(L"• Константа %ls = %ls\r\n", t, m);
        }
    }
    for (i = 0; i < A.scene.ng; i++) {
        const Graph *g = &A.scene.g[i];
        wchar_t m[400], t[300];
        if (!g->warn[0] || !g->style.visible) continue;
        u2w(g->warn, m, 400);
        u2w(g->src->text, t, 300);
        PUT(L"⚠ График %d (%ls): %ls\r\n", i + 1, t, m);
        any = 1;
    }
    if (!any && n == 0) PUT(L"Ошибок нет. Журнал: %ls", log_path());
#undef PUT
    SetWindowTextW(A.msg, out);
    free(out);
}

void update_status_calc(void)
{
    int i;
    long pts = 0, ev = 0;
    for (i = 0; i < A.scene.ng; i++) {
        pts += A.scene.g[i].curve.n;
        ev += A.scene.g[i].st.evals;
    }
    set_status(2, L"Расчёт: %.1f мс · вычислений: %ld · точек: %ld", A.scene.ms_total, ev, pts);
    set_status(3, L"Потоков: %d · ошибок в журнале: %d", par_threads(), log_count(LOG_ERROR));
    {
        char a[64];
        wchar_t w[64];
        fmt_sig(A.vs.ux, 4, a, 64);
        u2w(a, w, 64);
        set_status(1, L"Масштаб: 1 пиксель = %ls", w);
    }
}

/* предупреждения вычисления пишем в журнал при изменении */
void log_calc_warnings(void)
{
    int i;
    for (i = 0; i < A.scene.ng && i < MAX_STYLES; i++) {
        const Graph *g = &A.scene.g[i];
        if (strcmp(A.lastwarn[i], g->warn) != 0) {
            if (g->warn[0])
                log_msg(g->calc_error ? LOG_ERROR : LOG_WARN, LC_CALC, "График %d («%s»): %s", i + 1, g->src->text, g->warn);
            snprintf(A.lastwarn[i], sizeof A.lastwarn[i], "%s", g->warn);
        }
    }
}

void copy_selected_points(void)
{
    int n = ListView_GetItemCount(A.points), i, col;
    size_t cap = 1 << 16, len = 0;
    wchar_t *buf = (wchar_t *)malloc(cap * sizeof(wchar_t)), cell[256];
    if (!buf) return;
    buf[0] = 0;
    for (i = 0; i < n; i++) {
        if (!(ListView_GetItemState(A.points, i, LVIS_SELECTED) & LVIS_SELECTED)) continue;
        for (col = 0; col < 5; col++) {
            size_t cl;
            ListView_GetItemText(A.points, i, col, cell, 256);
            cl = wcslen(cell);
            if (len + cl + 3 >= cap) break;
            wcscpy(buf + len, cell);
            len += cl;
            buf[len++] = col < 4 ? L'\t' : L'\r';
            if (col == 4) buf[len++] = L'\n';
            buf[len] = 0;
        }
    }
    if (len && OpenClipboard(A.wnd)) {
        HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (len + 1) * sizeof(wchar_t));
        EmptyClipboard();
        if (hg) {
            memcpy(GlobalLock(hg), buf, (len + 1) * sizeof(wchar_t));
            GlobalUnlock(hg);
            if (!SetClipboardData(CF_UNICODETEXT, hg)) GlobalFree(hg);
        }
        CloseClipboard();
        set_status(0, L"Координаты скопированы в буфер обмена");
    }
    free(buf);
}
