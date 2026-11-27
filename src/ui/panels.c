#include "ui/ui.h"

/* ===================== списки ===================== */

/* метка цвета графика: сглаженный кружок на фоне списка */
static HBITMAP swatch_bitmap(uint32_t color, int sz, int visible)
{
    HDC sdc = GetDC(NULL), dc = CreateCompatibleDC(sdc);
    HBITMAP bmp = CreateCompatibleBitmap(sdc, sz, sz);
    HGDIOBJ old = SelectObject(dc, bmp);
    RECT r = {0, 0, sz, sz}, c;
    COLORREF cc = RGB((color >> 16) & 255, (color >> 8) & 255, color & 255);
    int d = sz * 9 / 16;
    FillRect(dc, &r, T.br_surface);
    c.left = (sz - d) / 2;
    c.top = (sz - d) / 2;
    c.right = c.left + d;
    c.bottom = c.top + d;
    paint_round_rect(dc, &c, d / 2, visible ? cc : T.surface, cc, T.surface);
    SelectObject(dc, old);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    return bmp;
}

void update_graph_list(void)
{
    int i, sz = S(22);
    A.updating = 1;
    SendMessageW(A.graphs, WM_SETREDRAW, FALSE, 0);
    SendMessageW(A.graphs, LVM_DELETEALLITEMS, 0, 0);
    if (A.il) ImageList_Destroy(A.il);
    A.il = ImageList_Create(sz, sz, ILC_COLOR32, A.scene.ng > 0 ? A.scene.ng : 1, 4);
    for (i = 0; i < A.scene.ng; i++) {
        HBITMAP b = swatch_bitmap(A.scene.g[i].style.color, sz, A.scene.g[i].style.visible);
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
    b = swatch_bitmap(A.scene.g[i].style.color, S(22), A.scene.g[i].style.visible);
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
    int on = A.selected >= 0 && A.selected < A.scene.ng;
    EnableWindow(A.b_wdec, on);
    EnableWindow(A.b_winc, on);
    EnableWindow(A.b_color, on);
    EnableWindow(A.b_svg1, on);
    InvalidateRect(A.b_color, NULL, FALSE);
    InvalidateRect(A.wnd, &A.width_rc, FALSE);
}

/* строка таблицы точек; lParam = вид·10⁸ + график·10⁵ + номер (вид: 0 — ось, 1 — экстремум, 2 — пересечение графиков) */
static void put_point_row(int row, LPARAM lp, const wchar_t *num, const wchar_t *where, double x, double y, const wchar_t *kind)
{
    LVITEMW it;
    wchar_t buf[64];
    char nb[64];
    memset(&it, 0, sizeof it);
    it.mask = LVIF_TEXT | LVIF_PARAM;
    it.iItem = row;
    it.pszText = (LPWSTR)num;
    it.lParam = lp;
    SendMessageW(A.points, LVM_INSERTITEMW, 0, (LPARAM)&it);
    it.mask = LVIF_TEXT;
    it.iSubItem = 1;
    it.pszText = (LPWSTR)where;
    SendMessageW(A.points, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&it);
    fmt_shortest(x, nb, 64);
    u2w(nb, buf, 64);
    it.iSubItem = 2;
    it.pszText = buf;
    SendMessageW(A.points, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&it);
    fmt_shortest(y, nb, 64);
    u2w(nb, buf, 64);
    it.iSubItem = 3;
    it.pszText = buf;
    SendMessageW(A.points, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&it);
    it.iSubItem = 4;
    it.pszText = (LPWSTR)kind;
    SendMessageW(A.points, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&it);
}

void update_points_list(void)
{
    int i, k, row = 0;
    wchar_t num[16], where[32];
    SendMessageW(A.points, WM_SETREDRAW, FALSE, 0);
    SendMessageW(A.points, LVM_DELETEALLITEMS, 0, 0);
    for (i = 0; i < A.scene.ng && row < 5000; i++) {
        const Graph *g = &A.scene.g[i];
        if (!g->style.visible) continue;
        swprintf(num, 16, L"%d", i + 1);
        for (k = 0; k < g->nis && row < 5000; k++) {
            const Isect *p = &g->is[k];
            LPARAM lp = (LPARAM)(i * 100000 + k);
            if (p->kind == RK_SEGMENT) { /* отрезок совпадения с осью: [начало; конец] в столбце x или y */
                wchar_t a[64], b[64], seg[140];
                char na[64], nb2[64];
                put_point_row(row, lp, num, axis_name(p->axis), p->x, p->y, kind_name(p->kind));
                fmt_shortest(p->axis == AXIS_OX ? p->x : p->y, na, 64);
                fmt_shortest(p->axis == AXIS_OX ? p->x2 : p->y2, nb2, 64);
                u2w(na, a, 64);
                u2w(nb2, b, 64);
                swprintf(seg, 140, L"[%ls; %ls]", a, b);
                ListView_SetItemText(A.points, row, p->axis == AXIS_OX ? 2 : 3, seg);
            } else {
                put_point_row(row, lp, num, axis_name(p->axis), p->x, p->y, kind_name(p->kind));
            }
            row++;
        }
        for (k = 0; k < g->nex && row < 5000; k++, row++)
            put_point_row(row, (LPARAM)(100000000 + i * 100000 + k), num, L"—", g->ex[k].x, g->ex[k].y,
                          g->ex[k].kind == EX_MAX ? L"максимум" : L"минимум");
    }
    for (k = 0; k < A.scene.ncr && row < 5000; k++, row++) {
        const Crossing *c = &A.scene.cr[k];
        swprintf(num, 16, L"%d∩%d", c->a + 1, c->b + 1);
        swprintf(where, 32, L"графики");
        put_point_row(row, (LPARAM)(200000000 + k), num, where, c->x, c->y, L"пересечение");
    }
    SendMessageW(A.points, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(A.points, NULL, TRUE);
    set_points_header(row);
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
