/* widgets.c — элементы оформления: скруглённые кнопки, переключатель, палитра цветов,
 * строка состояния, тёмная полоса меню.
 *
 * GDI не умеет сглаживание, поэтому скруглённые фигуры рисуются собственным
 * растеризатором (output/raster.c, SDF-покрытие) во временный 32-битный DIB и
 * копируются BitBlt — тот же код, что рисует кривые на холсте. */
#include "ui/ui.h"

/* ===================== скруглённый прямоугольник через растеризатор ===================== */

void paint_round_rect(HDC dc, const RECT *r, int radius, COLORREF fill, COLORREF border, COLORREF bg)
{
    int w = r->right - r->left, h = r->bottom - r->top;
    BITMAPINFO bi;
    void *bits = NULL;
    HDC mdc;
    HBITMAP bmp;
    Canvas c;
    if (w <= 0 || h <= 0) return;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    mdc = CreateCompatibleDC(dc);
    bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!mdc || !bmp || !bits) {
        HBRUSH b = CreateSolidBrush(fill);
        FillRect(dc, r, b);
        DeleteObject(b);
        if (bmp) DeleteObject(bmp);
        if (mdc) DeleteDC(mdc);
        return;
    }
    memset(&c, 0, sizeof c); /* маска не нужна: только заливки по SDF */
    c.px = (uint32_t *)bits;
    c.w = w;
    c.h = h;
    c.stride = w;
    cv_clear(&c, rgb_of(bg));
    cv_round_rect(&c, 0, 0, w, h, radius, rgb_of(fill), 1.0);
    if (border != fill) cv_round_frame(&c, 0.5, 0.5, w - 0.5, h - 0.5, radius, 1.0, rgb_of(border), 1.0);
    {
        HGDIOBJ old = SelectObject(mdc, bmp);
        BitBlt(dc, r->left, r->top, w, h, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
    }
    DeleteObject(bmp);
    DeleteDC(mdc);
}

static COLORREF lerp_c(COLORREF a, COLORREF b, double k)
{
    return RGB((int)(GetRValue(a) * (1 - k) + GetRValue(b) * k + 0.5), (int)(GetGValue(a) * (1 - k) + GetGValue(b) * k + 0.5),
               (int)(GetBValue(a) * (1 - k) + GetBValue(b) * k + 0.5));
}

/* ===================== кнопки (BS_OWNERDRAW) ===================== */

static void draw_switch(HDC dc, const RECT *rc, int on, int hot, const wchar_t *label)
{
    RECT tr = *rc, track;
    int th = S(18), tw = S(34);
    COLORREF tcol = on ? (hot ? T.accent_hover : T.accent) : (hot ? T.text3 : T.border);
    track.left = rc->left;
    track.top = rc->top + (rc->bottom - rc->top - th) / 2;
    track.right = track.left + tw;
    track.bottom = track.top + th;
    paint_round_rect(dc, &track, th / 2, tcol, tcol, T.window);
    {
        RECT k;
        int d = th - S(6);
        k.left = on ? track.right - S(3) - d : track.left + S(3);
        k.top = track.top + S(3);
        k.right = k.left + d;
        k.bottom = k.top + d;
        paint_round_rect(dc, &k, d / 2, RGB(255, 255, 255), RGB(255, 255, 255), tcol);
    }
    tr.left = track.right + S(8);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, T.text);
    SelectObject(dc, A.f_ui);
    DrawTextW(dc, label, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
}

void draw_button(const DRAWITEMSTRUCT *di)
{
    HDC dc = di->hDC;
    RECT rc = di->rcItem;
    int id = (int)di->CtlID, hot = di->hwndItem == A.hot, pressed = (di->itemState & ODS_SELECTED) != 0;
    int disabled = (di->itemState & ODS_DISABLED) != 0;
    wchar_t text[128];
    COLORREF fill, fg;
    GetWindowTextW(di->hwndItem, text, 128);
    FillRect(dc, &rc, T.br_window);
    if (id == IDC_SHOWPTS) {
        draw_switch(dc, &rc, A.show_pts, hot, text);
        return;
    }
    if (id == IDC_PLOT) {
        fill = pressed ? lerp_c(T.accent_hover, RGB(0, 0, 0), 0.15) : (hot ? T.accent_hover : T.accent);
        fg = T.accent_text;
    } else {
        fill = pressed ? lerp_c(T.surface_hover, T.text3, 0.25) : (hot ? T.surface_hover : T.surface2);
        fg = disabled ? T.text3 : T.text;
    }
    paint_round_rect(dc, &rc, S(7), fill, fill, T.window);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, fg);
    SelectObject(dc, id == IDC_PLOT ? A.f_ui_bold : A.f_ui);
    if (id == IDC_COLOR) { /* кружок текущего цвета + «Цвет ▾» */
        uint32_t c = (A.selected >= 0 && A.selected < A.scene.ng) ? A.scene.g[A.selected].style.color : 0x888888;
        RECT sw, tr = rc;
        int d = S(14);
        COLORREF cc = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
        sw.left = rc.left + S(10);
        sw.top = rc.top + (rc.bottom - rc.top - d) / 2;
        sw.right = sw.left + d;
        sw.bottom = sw.top + d;
        paint_round_rect(dc, &sw, d / 2, disabled ? T.border : cc, disabled ? T.border : cc, fill);
        tr.left = sw.right + S(8);
        DrawTextW(dc, L"Цвет  ▾", -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        return;
    }
    DrawTextW(dc, text, -1, &rc, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_END_ELLIPSIS);
    if ((di->itemState & ODS_FOCUS) && !(di->itemState & ODS_NOFOCUSRECT)) {
        RECT fr = rc;
        InflateRect(&fr, -S(3), -S(3));
        DrawFocusRect(dc, &fr);
    }
}

/* подсветка кнопки под курсором: подкласс отслеживает вход и выход мыши */
static LRESULT CALLBACK btn_subclass(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id;
    (void)ref;
    if (msg == WM_MOUSEMOVE && A.hot != h) {
        TRACKMOUSEEVENT t;
        HWND old = A.hot;
        t.cbSize = sizeof t;
        t.dwFlags = TME_LEAVE;
        t.hwndTrack = h;
        t.dwHoverTime = 0;
        TrackMouseEvent(&t);
        A.hot = h;
        if (old) InvalidateRect(old, NULL, FALSE);
        InvalidateRect(h, NULL, FALSE);
    } else if (msg == WM_MOUSELEAVE) {
        if (A.hot == h) A.hot = NULL;
        InvalidateRect(h, NULL, FALSE);
    } else if (msg == WM_LBUTTONDBLCLK) {
        msg = WM_LBUTTONDOWN; /* двойной щелчок по кнопке — два нажатия, а не одно */
    }
    return DefSubclassProc(h, msg, wp, lp);
}

void hover_track(HWND h) { SetWindowSubclass(h, btn_subclass, 1, 0); }

/* ===================== палитра цветов (меню с MF_OWNERDRAW) ===================== */

static const uint32_t g_swatches[12] = {0x2563EB, 0xDC2626, 0x16A34A, 0x9333EA, 0xEA580C, 0x0891B2,
                                         0xDB2777, 0x65A30D, 0xCA8A04, 0x475569, 0x0F766E, 0x111827};

void show_palette_menu(HWND anchor)
{
    HMENU m = CreatePopupMenu();
    RECT r;
    int k;
    for (k = 0; k < 12; k++)
        AppendMenuW(m, MF_OWNERDRAW | ((k % 2 == 0 && k) ? MF_MENUBREAK : 0), IDM_PALETTE0 + k, (LPCWSTR)(INT_PTR)k);
    AppendMenuW(m, MF_OWNERDRAW | MF_MENUBREAK, IDM_COLOR_OTHER, (LPCWSTR)(INT_PTR)100);
    GetWindowRect(anchor, &r);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom + S(2), 0, A.wnd, NULL);
    DestroyMenu(m);
}

uint32_t palette_swatch(int k) { return g_swatches[k % 12]; }

void measure_menu_item(MEASUREITEMSTRUCT *mi)
{
    mi->itemWidth = (UINT)S(mi->itemID == IDM_COLOR_OTHER ? 40 : 30);
    mi->itemHeight = (UINT)S(30);
}

void draw_menu_item(const DRAWITEMSTRUCT *di)
{
    HDC dc = di->hDC;
    RECT rc = di->rcItem, sw;
    int sel = (di->itemState & ODS_SELECTED) != 0, d = S(18);
    COLORREF bg = T.dark ? T.surface : GetSysColor(COLOR_MENU);
    HBRUSH b = CreateSolidBrush(sel ? (T.dark ? T.surface_hover : RGB(0xE5, 0xE9, 0xF0)) : bg);
    FillRect(dc, &rc, b);
    DeleteObject(b);
    if (di->itemID == IDM_COLOR_OTHER) {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, T.dark ? T.text : RGB(0x1E, 0x26, 0x33));
        SelectObject(dc, A.f_ui_bold);
        DrawTextW(dc, L"…", -1, &rc, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        return;
    }
    {
        uint32_t c = g_swatches[(di->itemID - IDM_PALETTE0) % 12];
        COLORREF cc = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
        sw.left = rc.left + (rc.right - rc.left - d) / 2;
        sw.top = rc.top + (rc.bottom - rc.top - d) / 2;
        sw.right = sw.left + d;
        sw.bottom = sw.top + d;
        paint_round_rect(dc, &sw, d / 2, cc, sel ? (T.dark ? RGB(255, 255, 255) : RGB(0x1E, 0x26, 0x33)) : cc,
                         sel ? (T.dark ? T.surface_hover : RGB(0xE5, 0xE9, 0xF0)) : bg);
    }
}

/* ===================== строка состояния ===================== */

LRESULT CALLBACK status_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc, seg;
        int W, x, i, nseg, widths[4];
        HPEN pen = CreatePen(PS_SOLID, 1, T.border), op;
        GetClientRect(h, &rc);
        W = rc.right;
        FillRect(dc, &rc, T.br_window);
        op = (HPEN)SelectObject(dc, pen);
        MoveToEx(dc, 0, 0, NULL);
        LineTo(dc, W, 0);
        SelectObject(dc, op);
        DeleteObject(pen);
        /* узкое окно: менее важные поля (потоки, расчёт) скрываются, а не обрезаются */
        nseg = W > S(1100) ? 4 : (W > S(820) ? 3 : 2);
        widths[1] = S(230);
        widths[2] = nseg >= 3 ? S(330) : 0;
        widths[3] = nseg >= 4 ? S(250) : 0;
        widths[0] = W - widths[1] - widths[2] - widths[3];
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, A.f_small);
        x = 0;
        for (i = 0; i < nseg; i++) {
            seg.left = x + S(12);
            seg.right = x + widths[i] - S(8);
            seg.top = 1;
            seg.bottom = rc.bottom;
            SetTextColor(dc, i == 0 ? T.text2 : T.text3);
            DrawTextW(dc, A.status_txt[i], -1, &seg, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS | DT_NOPREFIX);
            x += widths[i];
        }
        EndPaint(h, &ps);
        return 0;
    }
    if (msg == WM_ERASEBKGND) return 1;
    return DefWindowProcW(h, msg, wp, lp);
}

/* ===================== тёмная полоса меню ===================== *
 * Windows рисует полосу меню всегда светлой. Недокументированные сообщения
 * WM_UAHDRAWMENU / WM_UAHDRAWMENUITEM (их же использует Проводник) позволяют
 * перерисовать её в цветах темы; в светлой теме они не перехватываются. */

#define WM_UAHDRAWMENU 0x0091
#define WM_UAHDRAWMENUITEM 0x0092

typedef struct UAHMENU {
    HMENU hmenu;
    HDC hdc;
    DWORD dwFlags;
} UAHMENU;
typedef union UAHMENUITEMMETRICS {
    struct {
        DWORD cx, cy;
    } rgsizeBar[2];
    struct {
        DWORD cx, cy;
    } rgsizePopup[4];
} UAHMENUITEMMETRICS;
typedef struct UAHMENUPOPUPMETRICS {
    DWORD rgcx[4];
    DWORD fUpdateMaxWidths : 2;
} UAHMENUPOPUPMETRICS;
typedef struct UAHMENUITEM {
    int iPosition;
    UAHMENUITEMMETRICS umim;
    UAHMENUPOPUPMETRICS umpm;
} UAHMENUITEM;
typedef struct UAHDRAWMENUITEM {
    DRAWITEMSTRUCT dis;
    UAHMENU um;
    UAHMENUITEM umi;
} UAHDRAWMENUITEM;

static void menubar_rect(HWND h, RECT *r)
{
    MENUBARINFO mbi;
    RECT wr;
    mbi.cbSize = sizeof mbi;
    GetMenuBarInfo(h, OBJID_MENU, 0, &mbi);
    GetWindowRect(h, &wr);
    *r = mbi.rcBar;
    OffsetRect(r, -wr.left, -wr.top);
}

int menubar_custom_draw(HWND h, UINT msg, WPARAM wp, LPARAM lp, LRESULT *res)
{
    if (!T.dark) return 0;
    if (msg == WM_UAHDRAWMENU) {
        UAHMENU *um = (UAHMENU *)lp;
        RECT r;
        menubar_rect(h, &r);
        FillRect(um->hdc, &r, T.br_window);
        *res = TRUE;
        return 1;
    }
    if (msg == WM_UAHDRAWMENUITEM) {
        UAHDRAWMENUITEM *p = (UAHDRAWMENUITEM *)lp;
        wchar_t txt[64];
        MENUITEMINFOW mii;
        UINT st = p->dis.itemState;
        HBRUSH b = NULL;
        memset(&mii, 0, sizeof mii);
        mii.cbSize = sizeof mii;
        mii.fMask = MIIM_STRING;
        mii.dwTypeData = txt;
        mii.cch = 63;
        GetMenuItemInfoW(p->um.hmenu, (UINT)p->umi.iPosition, TRUE, &mii);
        if (st & (ODS_HOTLIGHT | ODS_SELECTED)) b = CreateSolidBrush(T.surface_hover);
        FillRect(p->um.hdc, &p->dis.rcItem, b ? b : T.br_window);
        if (b) DeleteObject(b);
        SetBkMode(p->um.hdc, TRANSPARENT);
        SetTextColor(p->um.hdc, (st & (ODS_INACTIVE | ODS_GRAYED)) ? T.text3 : T.text);
        DrawTextW(p->um.hdc, txt, -1, &p->dis.rcItem,
                  DT_CENTER | DT_SINGLELINE | DT_VCENTER | ((st & ODS_NOACCEL) ? DT_HIDEPREFIX : 0));
        *res = TRUE;
        return 1;
    }
    if (msg == WM_NCPAINT || msg == WM_NCACTIVATE) {
        /* светлая линия-разделитель под полосой меню — закрасить */
        RECT r;
        HDC dc;
        *res = DefWindowProcW(h, msg, wp, lp);
        menubar_rect(h, &r);
        r.top = r.bottom;
        r.bottom = r.top + 1;
        dc = GetWindowDC(h);
        FillRect(dc, &r, T.br_window);
        ReleaseDC(h, dc);
        return 1;
    }
    return 0;
}
