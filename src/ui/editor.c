/* editor.c — поле ввода: RichEdit с подсветкой синтаксиса, волнистым подчёркиванием
 * ошибок и полем слева (номер строки + цветная метка графика).
 *
 * Текст RichEdit разделяет строки одним символом '\r', поэтому позиции в элементе
 * и в тексте, переданном парсеру (где '\r' заменён на '\n'), совпадают один к одному.
 * Перекраска не попадает в журнал отмены: ITextDocument::Undo(tomSuspend) — иначе
 * Ctrl+Z отменял бы цвета, а не правку. */
#define COBJMACROS
#include "ui/ui.h"

#include <ole2.h>
#include <richole.h>
#include <tom.h>

static ITextDocument *g_doc; /* интерфейс TOM документа RichEdit (может отсутствовать) */
static WNDPROC g_rich_proc;
static int g_first_line = -1;

static const GUID IID_TextDoc = {0x8CC497C0, 0xA1DF, 0x11CE, {0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D}};

/* встроенные имена для подсветки (совпадают с таблицей функций expr/builtins.c) */
static const wchar_t *const g_fn_names[] = {
    L"sin", L"cos", L"tan", L"tg", L"cot", L"ctg", L"cotan", L"sec", L"csc", L"cosec", L"asin", L"arcsin", L"acos",
    L"arccos", L"atan", L"arctan", L"arctg", L"acot", L"arccot", L"arcctg", L"sinh", L"sh", L"cosh", L"ch", L"tanh",
    L"th", L"coth", L"cth", L"asinh", L"arsinh", L"arcsinh", L"acosh", L"arcosh", L"arccosh", L"atanh", L"artanh",
    L"arctanh", L"exp", L"ln", L"lg", L"log10", L"log2", L"log", L"sqrt", L"cbrt", L"abs", L"sign", L"sgn", L"floor",
    L"ceil", L"round", L"trunc", L"gamma", L"fact", L"factorial", L"min", L"max", L"mod", L"atan2", L"hypot", L"pow",
    L"root", L"erf", L"sinc", L"clamp", NULL};

static int is_fn_name(const wchar_t *s, int n)
{
    int i;
    for (i = 0; g_fn_names[i]; i++)
        if ((int)wcslen(g_fn_names[i]) == n && wcsncmp(g_fn_names[i], s, (size_t)n) == 0) return 1;
    return 0;
}

/* ===================== текст ===================== */

static wchar_t *get_wtext(int *len)
{
    GETTEXTLENGTHEX gl = {GTL_DEFAULT | GTL_NUMCHARS, 1200};
    GETTEXTEX gt;
    int n = (int)SendMessageW(A.edit, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    wchar_t *w = (wchar_t *)malloc(sizeof(wchar_t) * (size_t)(n + 1));
    if (!w) return NULL;
    memset(&gt, 0, sizeof gt);
    gt.cb = (DWORD)(sizeof(wchar_t) * (size_t)(n + 1));
    gt.flags = GT_DEFAULT; /* строки разделены '\r' */
    gt.codepage = 1200;
    n = (int)SendMessageW(A.edit, EM_GETTEXTEX, (WPARAM)&gt, (LPARAM)w);
    w[n > 0 ? n : 0] = 0;
    if (len) *len = n > 0 ? n : 0;
    return w;
}

/* текст для парсера: UTF-8, строки через '\n' (длина в UTF-16 та же) */
char *editor_text_utf8(void)
{
    wchar_t *w = get_wtext(NULL), *p;
    char *u;
    if (!w) return NULL;
    for (p = w; *p; p++)
        if (*p == L'\r') *p = L'\n';
    u = w2u(w);
    free(w);
    return u;
}

void editor_set_text(const wchar_t *w)
{
    A.recoloring = 1;
    SetWindowTextW(A.edit, w);
    SendMessageW(A.edit, EM_EMPTYUNDOBUFFER, 0, 0);
    A.recoloring = 0;
    editor_highlight();
}

/* ===================== оформление ===================== */

static void set_format(int a, int b, COLORREF col, int italic, int wave)
{
    CHARFORMAT2W cf;
    CHARRANGE cr;
    memset(&cf, 0, sizeof cf);
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_COLOR | CFM_ITALIC | CFM_UNDERLINETYPE;
    cf.crTextColor = col;
    cf.dwEffects = italic ? CFE_ITALIC : 0;
    cf.bUnderlineType = wave ? CFU_UNDERLINEWAVE : CFU_UNDERLINENONE;
    if (wave) {
        cf.dwMask |= CFM_UNDERLINE;
        cf.dwEffects |= CFE_UNDERLINE;
        cf.bUnderlineColor = 6; /* красный */
    }
    cr.cpMin = a;
    cr.cpMax = b;
    SendMessageW(A.edit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(A.edit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}

void editor_set_font(void)
{
    CHARFORMAT2W cf;
    PARAFORMAT2 pf;
    LOGFONTW lf;
    if (!A.edit) return;
    memset(&cf, 0, sizeof cf);
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_FACE | CFM_SIZE | CFM_CHARSET;
    GetObjectW(A.f_mono, sizeof lf, &lf);
    wcsncpy(cf.szFaceName, lf.lfFaceName, LF_FACESIZE - 1);
    cf.yHeight = 11 * 20; /* 11 пт в twips */
    cf.bCharSet = DEFAULT_CHARSET;
    A.recoloring = 1;
    SendMessageW(A.edit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    SendMessageW(A.edit, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
    memset(&pf, 0, sizeof pf); /* межстрочный интервал 1,25 — «воздух» между формулами */
    pf.cbSize = sizeof pf;
    pf.dwMask = PFM_LINESPACING;
    pf.bLineSpacingRule = 5;
    pf.dyLineSpacing = 25;
    SendMessageW(A.edit, EM_SETSEL, 0, -1);
    SendMessageW(A.edit, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
    SendMessageW(A.edit, EM_SETSEL, 0, 0);
    A.recoloring = 0;
}

void editor_apply_theme(void)
{
    CHARFORMAT2W cf;
    if (!A.edit) return;
    SendMessageW(A.edit, EM_SETBKGNDCOLOR, 0, (LPARAM)T.surface);
    memset(&cf, 0, sizeof cf);
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = T.text;
    A.recoloring = 1;
    SendMessageW(A.edit, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
    A.recoloring = 0;
    editor_highlight();
    if (A.gutter) InvalidateRect(A.gutter, NULL, FALSE);
}

/* Подсветка: числа, функции, переменные, комментарии; ошибки разбора — волнистой линией. */
void editor_highlight(void)
{
    int n = 0, i, k;
    wchar_t *w;
    CHARRANGE sel;
    POINT sp;
    LONG cnt = 0;
    if (!A.edit) return;
    w = get_wtext(&n);
    if (!w) return;
    A.recoloring = 1;
    SendMessageW(A.edit, EM_EXGETSEL, 0, (LPARAM)&sel);
    SendMessageW(A.edit, EM_GETSCROLLPOS, 0, (LPARAM)&sp);
    if (g_doc) {
        ITextDocument_Undo(g_doc, tomSuspend, NULL);
        ITextDocument_Freeze(g_doc, &cnt);
    } else {
        SendMessageW(A.edit, WM_SETREDRAW, FALSE, 0);
    }
    set_format(0, -1, T.text, 0, 0);
    for (i = 0; i < n;) {
        wchar_t c = w[i];
        if (c == L'#' || (c == L'/' && i + 1 < n && w[i + 1] == L'/')) { /* комментарий до конца строки */
            k = i;
            while (k < n && w[k] != L'\r') k++;
            set_format(i, k, T.syn_comment, 1, 0);
            i = k;
        } else if ((c >= L'0' && c <= L'9') || (c == L'.' && i + 1 < n && w[i + 1] >= L'0' && w[i + 1] <= L'9')) {
            k = i;
            while (k < n && ((w[k] >= L'0' && w[k] <= L'9') || w[k] == L'.')) k++;
            if (k < n && (w[k] == L'e' || w[k] == L'E') && k + 1 < n &&
                ((w[k + 1] >= L'0' && w[k + 1] <= L'9') || ((w[k + 1] == L'-' || w[k + 1] == L'+') && k + 2 < n && w[k + 2] >= L'0' && w[k + 2] <= L'9'))) {
                k += 2;
                while (k < n && w[k] >= L'0' && w[k] <= L'9') k++;
            }
            set_format(i, k, T.syn_num, 0, 0);
            i = k;
        } else if ((c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || c == L'_') {
            k = i;
            while (k < n && ((w[k] >= L'A' && w[k] <= L'Z') || (w[k] >= L'a' && w[k] <= L'z') || (w[k] >= L'0' && w[k] <= L'9') || w[k] == L'_')) k++;
            if (is_fn_name(w + i, k - i))
                set_format(i, k, T.syn_fn, 0, 0);
            else if ((k - i == 1 && (c == L'x' || c == L'y')) || (k - i == 2 && !wcsncmp(w + i, L"pi", 2)) ||
                     (k - i == 3 && !wcsncmp(w + i, L"tau", 3)) || (k - i == 1 && c == L'e'))
                set_format(i, k, T.syn_var, 0, 0);
            i = k;
        } else if (c == 0x03C0 || c == 0x221A || c == 0x00B2 || c == 0x00B3) { /* π √ ² ³ */
            set_format(i, i + 1, c == 0x03C0 ? T.syn_var : T.syn_fn, 0, 0);
            i++;
        } else if (wcschr(L"+-*/^=()|!,·×−", c)) {
            set_format(i, i + 1, T.syn_op, 0, 0);
            i++;
        } else {
            i++;
        }
    }
    /* ошибки последнего построения: фрагмент красным с волнистым подчёркиванием */
    if (A.scene.doc.lines) {
        char *u;
        for (k = 0; k < n; k++)
            if (w[k] == L'\r') w[k] = L'\n';
        u = w2u(w);
        if (u) {
            for (i = 0; i < A.scene.doc.count; i++) {
                const ExprLine *L = &A.scene.doc.lines[i];
                int a, b, ulen = (int)strlen(u);
                if (!L->has_error || L->src_off + L->err.pos > ulen) continue;
                a = u8_to_u16_len(u, L->src_off + L->err.pos);
                b = L->err.len > 0 ? u8_to_u16_len(u, L->src_off + L->err.pos + L->err.len)
                                   : u8_to_u16_len(u, L->src_off + L->src_len);
                if (b <= a) b = a + 1;
                set_format(a, b, T.error, 0, 1);
            }
            free(u);
        }
    }
    SendMessageW(A.edit, EM_EXSETSEL, 0, (LPARAM)&sel);
    SendMessageW(A.edit, EM_SETSCROLLPOS, 0, (LPARAM)&sp);
    if (g_doc) {
        ITextDocument_Unfreeze(g_doc, &cnt);
        ITextDocument_Undo(g_doc, tomResume, NULL);
    } else {
        SendMessageW(A.edit, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(A.edit, NULL, FALSE);
    }
    A.recoloring = 0;
    free(w);
    if (A.gutter) InvalidateRect(A.gutter, NULL, FALSE);
}

/* выделить фрагмент первой ошибки (после построения по кнопке) */
void editor_select_error(void)
{
    int i;
    char *u = editor_text_utf8();
    if (!u) return;
    for (i = 0; i < A.scene.doc.count; i++) {
        const ExprLine *L = &A.scene.doc.lines[i];
        if (L->has_error) {
            int a = u8_to_u16_len(u, L->src_off + L->err.pos);
            int b = L->err.len > 0 ? u8_to_u16_len(u, L->src_off + L->err.pos + L->err.len) : u8_to_u16_len(u, L->src_off + L->src_len);
            SendMessageW(A.edit, EM_SETSEL, (WPARAM)a, (LPARAM)b);
            SendMessageW(A.edit, EM_SCROLLCARET, 0, 0);
            break;
        }
    }
    free(u);
}

/* ===================== поле номеров строк ===================== */

LRESULT CALLBACK gutter_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc, er;
        int first, line, nlines, y0;
        HPEN pen;
        HGDIOBJ op;
        GetClientRect(h, &rc);
        FillRect(dc, &rc, T.br_surface);
        pen = CreatePen(PS_SOLID, 1, T.border);
        op = SelectObject(dc, pen);
        MoveToEx(dc, rc.right - 1, 0, NULL);
        LineTo(dc, rc.right - 1, rc.bottom);
        SelectObject(dc, op);
        DeleteObject(pen);
        GetWindowRect(A.edit, &er);
        MapWindowPoints(NULL, h, (POINT *)&er, 2);
        y0 = er.top;
        first = (int)SendMessageW(A.edit, EM_GETFIRSTVISIBLELINE, 0, 0);
        nlines = (int)SendMessageW(A.edit, EM_GETLINECOUNT, 0, 0);
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, A.f_small);
        for (line = first; line < nlines; line++) {
            POINTL pt;
            int ci = (int)SendMessageW(A.edit, EM_LINEINDEX, (WPARAM)line, 0), y, lh, gi, kind = 0;
            RECT nr;
            wchar_t num[16];
            uint32_t col = 0;
            if (ci < 0) break;
            SendMessageW(A.edit, EM_POSFROMCHAR, (WPARAM)&pt, (LPARAM)ci);
            y = y0 + pt.y;
            if (y > rc.bottom) break;
            lh = S(20);
            /* что даёт эта строка: график (его цвет), ошибка, константа */
            if (line < A.scene.doc.count) {
                const ExprLine *L = &A.scene.doc.lines[line];
                if (L->has_error)
                    kind = 2;
                else if (L->kind == EL_CONST)
                    kind = 3;
                for (gi = 0; gi < A.scene.ng; gi++)
                    if (A.scene.g[gi].src == L) {
                        kind = A.scene.g[gi].style.visible ? 1 : 4;
                        col = A.scene.g[gi].style.color;
                    }
            }
            swprintf(num, 16, L"%d", line + 1);
            nr.left = 0;
            nr.right = rc.right - S(16);
            nr.top = y;
            nr.bottom = y + lh;
            SetTextColor(dc, T.text3);
            DrawTextW(dc, num, -1, &nr, DT_RIGHT | DT_TOP | DT_SINGLELINE);
            if (kind) {
                RECT dr;
                int d = S(8);
                COLORREF cc = kind == 2 ? T.error : (kind == 3 ? T.text3 : RGB((col >> 16) & 255, (col >> 8) & 255, col & 255));
                dr.left = rc.right - S(12);
                dr.top = y + S(5);
                dr.right = dr.left + d;
                dr.bottom = dr.top + d;
                if (kind == 4) /* скрытый график — пустое кольцо */
                    paint_round_rect(dc, &dr, d / 2, T.surface, cc, T.surface);
                else
                    paint_round_rect(dc, &dr, kind == 3 ? S(2) : d / 2, cc, cc, T.surface);
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: { /* щелчок по метке — выбрать график этой строки */
        int y = GET_Y_LPARAM(lp), gi;
        POINTL pt;
        int ci;
        RECT er;
        POINT p;
        GetWindowRect(A.edit, &er);
        p.x = er.left + S(10);
        p.y = er.top;
        ScreenToClient(A.edit, &p);
        pt.x = p.x;
        {
            POINT q = {0, y};
            MapWindowPoints(h, A.edit, &q, 1);
            pt.y = q.y;
        }
        ci = (int)SendMessageW(A.edit, EM_CHARFROMPOS, 0, (LPARAM)&pt);
        {
            int line = (int)SendMessageW(A.edit, EM_EXLINEFROMCHAR, 0, (LPARAM)ci);
            for (gi = 0; gi < A.scene.ng; gi++)
                if (A.scene.g[gi].src->line == line) {
                    A.selected = gi;
                    ListView_SetItemState(A.graphs, gi, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                    ListView_EnsureVisible(A.graphs, gi, FALSE);
                    request_redraw();
                }
        }
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* Ctrl+↑/↓ над числом: изменить его на единицу последнего разряда (Shift — в 10 раз больше).
 * Замена идёт через EM_REPLACESEL — её можно отменить, а построение по мере ввода сразу
 * перерисует графики: «живая» подстройка констант без отдельных ползунков. */
static int nudge_number(HWND h, int dir, int big)
{
    CHARRANGE cr;
    int n = 0, a, b, dot = -1, i, dec = 0;
    wchar_t *w, num[64], out[64];
    double v, step;
    SendMessageW(h, EM_EXGETSEL, 0, (LPARAM)&cr);
    w = get_wtext(&n);
    if (!w) return 0;
    a = b = cr.cpMin;
    while (a > 0 && ((w[a - 1] >= L'0' && w[a - 1] <= L'9') || w[a - 1] == L'.')) a--;
    while (b < n && ((w[b] >= L'0' && w[b] <= L'9') || w[b] == L'.')) b++;
    if (b - a <= 0 || b - a >= 60) {
        free(w);
        return 0;
    }
    if (a > 0 && (w[a - 1] == L'-' || w[a - 1] == 0x2212) && (a < 2 || wcschr(L"=(,", w[a - 2]) || w[a - 2] == L' ')) a--;
    wcsncpy(num, w + a, (size_t)(b - a));
    num[b - a] = 0;
    free(w);
    if (num[0] == 0x2212) num[0] = L'-';
    for (i = 0; num[i]; i++)
        if (num[i] == L'.') dot = i;
    if (dot >= 0) dec = (int)wcslen(num) - dot - 1;
    v = wcstod(num, NULL);
    step = pow(10.0, -dec) * (big ? 10 : 1);
    v += dir * step;
    swprintf(out, 64, L"%.*f", dec, v);
    if (!wcscmp(out, L"-0") || (dec && out[0] == L'-' && wcstod(out, NULL) == 0)) swprintf(out, 64, L"%.*f", dec, 0.0);
    cr.cpMin = a;
    cr.cpMax = b;
    SendMessageW(h, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(h, EM_REPLACESEL, TRUE, (LPARAM)out);
    cr.cpMin = cr.cpMax = a + (LONG)wcslen(out); /* курсор остаётся на числе */
    SendMessageW(h, EM_EXSETSEL, 0, (LPARAM)&cr);
    set_status(0, L"Значение: %ls   (Ctrl+↑/↓ — шаг %g, с Shift — в 10 раз больше)", out, step / (big ? 10 : 1));
    return 1;
}

/* подкласс RichEdit: Ctrl+Enter — построить; при прокрутке — перерисовать поле номеров */
static LRESULT CALLBACK rich_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    LRESULT r;
    int first;
    if (msg == WM_KEYDOWN && wp == VK_RETURN && (GetKeyState(VK_CONTROL) & 0x8000)) {
        do_plot(1);
        return 0;
    }
    if (msg == WM_KEYDOWN && (wp == VK_UP || wp == VK_DOWN) && (GetKeyState(VK_CONTROL) & 0x8000) &&
        nudge_number(h, wp == VK_UP ? 1 : -1, (GetKeyState(VK_SHIFT) & 0x8000) != 0))
        return 0;
    if (msg == WM_CHAR && (GetKeyState(VK_CONTROL) & 0x8000) && (wp == '\n' || wp == '\r')) return 0;
    r = CallWindowProcW(g_rich_proc, h, msg, wp, lp);
    /* прокрутку проверяем только после сообщений, которые могут её изменить: сам запрос
     * EM_GETFIRSTVISIBLELINE тоже проходит через этот подкласс */
    switch (msg) {
    case WM_VSCROLL:
    case WM_MOUSEWHEEL:
    case WM_KEYDOWN:
    case WM_CHAR:
    case WM_SIZE:
    case WM_SETTEXT:
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE:
    case EM_REPLACESEL:
    case EM_SETSEL:
    case EM_EXSETSEL:
    case EM_SCROLLCARET:
    case EM_SETSCROLLPOS:
        first = (int)SendMessageW(h, EM_GETFIRSTVISIBLELINE, 0, 0);
        if (first != g_first_line || msg == WM_SIZE) {
            g_first_line = first;
            if (A.gutter) InvalidateRect(A.gutter, NULL, FALSE);
        }
        break;
    default: break;
    }
    return r;
}

HWND editor_create(void)
{
    HWND e;
    IUnknown *ole = NULL;
    LoadLibraryW(L"Msftedit.dll");
    e = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
                        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL |
                            ES_WANTRETURN | ES_NOHIDESEL | WS_TABSTOP,
                        0, 0, 10, 10, A.wnd, (HMENU)(INT_PTR)IDC_EDIT, A.hi, NULL);
    if (!e) { /* нет Msftedit.dll — обычное поле ввода */
        e = CreateWindowExW(0, L"EDIT", L"",
                            WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN | WS_VSCROLL | WS_TABSTOP,
                            0, 0, 10, 10, A.wnd, (HMENU)(INT_PTR)IDC_EDIT, A.hi, NULL);
        log_msg(LOG_WARN, LC_SYS, "Msftedit.dll недоступна — подсветка синтаксиса отключена");
        return e;
    }
    SendMessageW(e, EM_EXLIMITTEXT, 0, 1 << 20);
    SendMessageW(e, EM_SETTARGETDEVICE, 0, 1); /* без переноса строк: строка документа = строка экрана */
    SendMessageW(e, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SCROLL);
    SendMessageW(e, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTILEVELUNDO, 0);
    if (SendMessageW(e, EM_GETOLEINTERFACE, 0, (LPARAM)&ole) && ole) {
        ole->lpVtbl->QueryInterface(ole, &IID_TextDoc, (void **)&g_doc);
        ole->lpVtbl->Release(ole);
    }
    g_rich_proc = (WNDPROC)SetWindowLongPtrW(e, GWLP_WNDPROC, (LONG_PTR)rich_proc);
    return e;
}
