/* help.c — окно «Справка»: справочник синтаксиса (RichEdit, RTF в цветах темы)
 * и список примеров; двойной щелчок по примеру дописывает его в поле ввода и строит. */
#include "ui/ui.h"

static HWND g_help, g_text, g_list;

typedef struct HelpExample {
    const wchar_t *expr, *what;
} HelpExample;

static const HelpExample g_examples[] = {
    {L"y = sin(x)", L"синусоида; включите «Деления кратны π»"},
    {L"y = sinc(3x)", L"sin(3x)/(3x), в нуле — 1"},
    {L"y = x^(2/3)", L"вещественный корень и при x < 0"},
    {L"y = (x - 1)^2 (x + 2)", L"касание оси в x = 1"},
    {L"y = tan(x)", L"полюса без ложных вертикалей"},
    {L"y = floor(x) + 0.5", L"скачки"},
    {L"x^2 + y^2 = 16", L"окружность — неявное уравнение"},
    {L"(x^2 + y^2 - 1)^3 = x^2 y^3", L"сердце"},
    {L"sin(x y) = 0.5", L"семейство гипербол"},
    {L"x = y^2/3 - 4", L"функция x(y)"},
    {L"a = 1.5", L"константа (используйте a в других строках)"},
    {L"f(x) = a·exp(-x^2/4)·cos(3x)", L"именованная функция"},
    {L"y = erf(x)", L"функция ошибок"},
    {L"y = clamp(x, -1, 1)", L"ограничение значений"},
    {L"y = root(x, 5)", L"корень любой степени"},
};

/* RTF: не-ASCII символы — экранами \uN? (RichEdit читает их как UTF-16) */
static void rtf_put(wchar_t **p, size_t *left, const wchar_t *s)
{
    char tmp[16];
    for (; *s && *left > 16; s++) {
        wchar_t c = *s;
        if (c == L'\n') {
            wcscpy(*p, L"\\par ");
            *p += 5;
            *left -= 5;
        } else if (c == L'\\' || c == L'{' || c == L'}') {
            (*p)[0] = L'\\';
            (*p)[1] = c;
            *p += 2;
            *left -= 2;
        } else if (c < 128) {
            *(*p)++ = c;
            (*left)--;
        } else {
            int n = snprintf(tmp, sizeof tmp, "\\u%d?", (int)(short)c), i;
            for (i = 0; i < n; i++) (*p)[i] = (wchar_t)tmp[i];
            *p += n;
            *left -= (size_t)n;
        }
    }
    **p = 0;
}

static void build_help_rtf(void)
{
    size_t cap = 16000, left = cap - 1;
    wchar_t *buf = (wchar_t *)malloc(sizeof(wchar_t) * cap), *p;
    wchar_t hdr[400];
    SETTEXTEX st;
    char *u;
    if (!buf) return;
    p = buf;
    swprintf(hdr, 400,
             L"{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0 Segoe UI;}{\\f1 Consolas;}}"
             L"{\\colortbl;\\red%d\\green%d\\blue%d;\\red%d\\green%d\\blue%d;\\red%d\\green%d\\blue%d;}"
             L"\\f0\\fs20\\cf1\\sl300\\slmult1 ",
             GetRValue(T.text), GetGValue(T.text), GetBValue(T.text), GetRValue(T.accent), GetGValue(T.accent),
             GetBValue(T.accent), GetRValue(T.text2), GetGValue(T.text2), GetBValue(T.text2));
    wcscpy(p, hdr);
    p += wcslen(hdr);
    left -= wcslen(hdr);
    /* rtf_put экранирует «\», поэтому управляющие слова RTF (pre/post) копируются напрямую */
    {
        struct {
            int kind; /* 0 — заголовок, 1 — текст, 2 — код, 3 — пояснение */
            const wchar_t *s;
        } parts[] = {
            {0, L"Ввод"},
            {1, L"Одна функция или уравнение в строке. Комментарий — после # или //. Графики строятся по мере ввода "
                L"(или F5, Ctrl+Enter).\n"},
            {0, L"Формы записи"},
            {2, L"sin(x)"}, {3, L"  то же, что y = sin(x)\n"},
            {2, L"f(x) = 2x + 1"}, {3, L"  именованная функция, её можно вызывать: y = f(x - 1)\n"},
            {2, L"x = y^2"}, {3, L"  функция от y\n"},
            {2, L"x^2 + y^2 = 9"}, {3, L"  неявное уравнение (кривая)\n"},
            {2, L"a = 2"}, {3, L"  константа; затем y = a·sin(x)\n"},
            {0, L"Операции"},
            {2, L"+ − * / ^ ! |x|"}, {3, L"  степень правоассоциативна: 2^3^2 = 2^9\n"},
            {2, L"2x  3sin(x)  (x+1)(x−1)  xy"}, {3, L"  неявное умножение\n"},
            {2, L"xy^2"}, {3, L"  = x·y² (степень — к последнему множителю)\n"},
            {2, L"x²  sin^2(x)  √x  π"}, {3, L"  школьная запись\n"},
            {2, L"x^(1/3)  x^(2/5)"}, {3, L"  вещественный корень и для x < 0\n"},
            {0, L"Функции"},
            {1, L"sin cos tan (tg) cot (ctg) sec csc, asin acos atan acot (arcsin…), sinh cosh tanh coth (sh ch th), "
                L"asinh acosh atanh, exp ln lg log2, log(x) = ln x, log(a, x), sqrt cbrt root(x, n), abs sign floor "
                L"ceil round trunc, gamma fact (n!), erf sinc, min max clamp(x, a, b), mod atan2 hypot pow.\n"
                L"Константы: pi (π), e, tau.\n"},
            {0, L"Холст"},
            {1, L"Колесо — масштаб (Ctrl — только X, Shift — только Y). ЛКМ — перемещение. Двойной щелчок — приблизить "
                L"(Shift — отдалить). ПКМ с протяжкой — область. Стрелки — сдвиг, + / − — масштаб, Home — сброс, "
                L"E — равный масштаб, Alt+← / Alt+→ — предыдущий / следующий вид, T — трассировка выбранной кривой.\n"},
            {0, L"Клавиши"},
            {1, L"F5 / Ctrl+Enter — построить, Ctrl+O — открыть, Ctrl+Shift+O — сохранить текст, Ctrl+S — SVG всех "
                L"графиков, Ctrl+Shift+S — SVG выбранного, Ctrl+E — PNG, Ctrl+Shift+C — копировать изображение.\n"},
        };
        size_t i;
        for (i = 0; i < sizeof parts / sizeof parts[0]; i++) {
            const wchar_t *pre = parts[i].kind == 0 ? L"\\par\\b\\fs24\\cf2 " : (parts[i].kind == 2 ? L"\\f1\\cf2 " : (parts[i].kind == 3 ? L"\\cf3 " : L""));
            const wchar_t *post = parts[i].kind == 0 ? L"\\b0\\fs20\\cf1\\par " : (parts[i].kind == 2 ? L"\\f0\\cf1 " : (parts[i].kind == 3 ? L"\\cf1 " : L""));
            wcscpy(p, pre);
            p += wcslen(pre);
            left -= wcslen(pre);
            rtf_put(&p, &left, parts[i].s);
            wcscpy(p, post);
            p += wcslen(post);
            left -= wcslen(post);
        }
    }
    wcscpy(p, L"}");
    u = w2u(buf); /* RTF целиком в ASCII (остальное — \uN?), кодировка байтов не важна */
    if (u) {
        st.flags = ST_DEFAULT;
        st.codepage = CP_UTF8;
        SendMessageW(g_text, EM_SETBKGNDCOLOR, 0, (LPARAM)T.surface);
        SendMessageW(g_text, EM_SETTEXTEX, (WPARAM)&st, (LPARAM)u);
        free(u);
    }
    free(buf);
}

static void insert_example(int i)
{
    int len;
    wchar_t buf[300];
    if (i < 0 || i >= (int)(sizeof g_examples / sizeof g_examples[0])) return;
    len = GetWindowTextLengthW(A.edit);
    SendMessageW(A.edit, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    swprintf(buf, 300, L"%ls%ls", len > 0 ? L"\r" : L"", g_examples[i].expr);
    SendMessageW(A.edit, EM_REPLACESEL, TRUE, (LPARAM)buf);
    do_plot(0);
}

static LRESULT CALLBACK help_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), m = S(14), lw = S(330);
        MoveWindow(g_text, m, m + S(24), W - lw - 3 * m, H - 2 * m - S(24), TRUE);
        MoveWindow(g_list, W - lw - m, m + S(24), lw, H - 2 * m - S(24), TRUE);
        InvalidateRect(h, NULL, TRUE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc, a, b;
        int m = S(14), lw = S(330);
        GetClientRect(h, &rc);
        FillRect(dc, &rc, T.br_window);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, T.text3);
        SelectObject(dc, A.f_small);
        a.left = m;
        a.top = m;
        a.right = rc.right - lw - 2 * m;
        a.bottom = m + S(20);
        b = a;
        b.left = rc.right - lw - m;
        b.right = rc.right - m;
        DrawTextW(dc, L"СИНТАКСИС", -1, &a, DT_SINGLELINE | DT_LEFT);
        DrawTextW(dc, L"ПРИМЕРЫ — ДВОЙНОЙ ЩЕЛЧОК ДОБАВЛЯЕТ", -1, &b, DT_SINGLELINE | DT_LEFT | DT_END_ELLIPSIS);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLORLISTBOX:
        SetBkColor((HDC)wp, T.surface);
        SetTextColor((HDC)wp, T.text);
        return (LRESULT)T.br_surface;
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *mi = (MEASUREITEMSTRUCT *)lp;
        mi->itemHeight = (UINT)S(46);
        return TRUE;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *di = (DRAWITEMSTRUCT *)lp;
        RECT r = di->rcItem, t1, t2;
        int sel = (di->itemState & ODS_SELECTED) != 0;
        if (di->itemID == (UINT)-1) return TRUE;
        FillRect(di->hDC, &r, T.br_surface);
        if (sel) {
            RECT rr = r;
            InflateRect(&rr, -S(4), -S(2));
            paint_round_rect(di->hDC, &rr, S(6), T.surface_hover, T.surface_hover, T.surface);
        }
        SetBkMode(di->hDC, TRANSPARENT);
        t1 = r;
        t1.left += S(14);
        t1.top += S(5);
        t1.bottom = t1.top + S(20);
        t2 = t1;
        t2.top = t1.bottom;
        t2.bottom = r.bottom - S(3);
        SelectObject(di->hDC, A.f_mono);
        SetTextColor(di->hDC, T.accent);
        DrawTextW(di->hDC, g_examples[di->itemID].expr, -1, &t1, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(di->hDC, A.f_small);
        SetTextColor(di->hDC, T.text2);
        DrawTextW(di->hDC, g_examples[di->itemID].what, -1, &t2, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        return TRUE;
    }
    case WM_COMMAND:
        if ((HWND)lp == g_list && HIWORD(wp) == LBN_DBLCLK) insert_example((int)SendMessageW(g_list, LB_GETCURSEL, 0, 0));
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_help = NULL; return 0;
    default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void show_help(void)
{
    static int registered = 0;
    size_t i;
    BOOL d = T.dark ? TRUE : FALSE;
    if (g_help) {
        SetForegroundWindow(g_help);
        return;
    }
    if (!registered) {
        WNDCLASSEXW wc;
        memset(&wc, 0, sizeof wc);
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = help_proc;
        wc.hInstance = A.hi;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hIcon = LoadIconW(A.hi, MAKEINTRESOURCEW(1));
        wc.lpszClassName = L"GrapherHelp";
        RegisterClassExW(&wc);
        registered = 1;
    }
    g_help = CreateWindowExW(0, L"GrapherHelp", L"Справка — синтаксис и примеры", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, S(1000), S(640), A.wnd, NULL, A.hi, NULL);
    if (!g_help) return;
    DwmSetWindowAttribute(g_help, 20, &d, sizeof d);
    g_text = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
                             0, 0, 10, 10, g_help, NULL, A.hi, NULL);
    g_list = CreateWindowExW(0, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_OWNERDRAWFIXED | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                             0, 0, 10, 10, g_help, NULL, A.hi, NULL);
    if (T.dark) {
        SetWindowTheme(g_text, L"DarkMode_Explorer", NULL);
        SetWindowTheme(g_list, L"DarkMode_Explorer", NULL);
    }
    for (i = 0; i < sizeof g_examples / sizeof g_examples[0]; i++) SendMessageW(g_list, LB_ADDSTRING, 0, (LPARAM)L"");
    if (g_text) build_help_rtf();
    ShowWindow(g_help, SW_SHOW);
    {
        RECT rc;
        GetClientRect(g_help, &rc);
        SendMessageW(g_help, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
    }
}
