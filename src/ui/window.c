#include "ui/ui.h"

static HFONT make_font(const wchar_t *face, double pt, int weight, int italic)
{
    LOGFONTW lf;
    memset(&lf, 0, sizeof lf);
    lf.lfHeight = -MulDiv((int)(pt * 10 + 0.5), (int)A.dpi, 720);
    lf.lfWeight = weight;
    lf.lfItalic = (BYTE)italic;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    return CreateFontIndirectW(&lf);
}

static void create_fonts(void)
{
    if (A.f_ui) DeleteObject(A.f_ui);
    if (A.f_mono) DeleteObject(A.f_mono);
    if (A.f_cv) DeleteObject(A.f_cv);
    if (A.f_cv_bold) DeleteObject(A.f_cv_bold);
    A.f_ui = make_font(L"Segoe UI", 9, FW_NORMAL, 0);
    A.f_mono = make_font(L"Consolas", 11, FW_NORMAL, 0);
    A.f_cv = make_font(L"Segoe UI", 9, FW_NORMAL, 0);
    A.f_cv_bold = make_font(L"Cambria", 12, FW_BOLD, 1);
    if (!A.f_ui || !A.f_mono || !A.f_cv) log_msg(LOG_ERROR, LC_RENDER, "Не удалось создать шрифты интерфейса");
    A.ro.font = A.f_cv;
    A.ro.font_bold = A.f_cv_bold;
}

static void apply_fonts(void)
{
    HWND ctl[] = {A.b_plot, A.b_reset, A.b_svg, A.b_svg1, A.graphs, A.b_color, A.cb_width, A.chk_pts, A.points,
                  A.msg, A.status, A.l_input, A.l_graphs, A.l_width, A.l_points, A.l_msg};
    size_t i;
    for (i = 0; i < sizeof ctl / sizeof ctl[0]; i++) SendMessageW(ctl[i], WM_SETFONT, (WPARAM)A.f_ui, TRUE);
    SendMessageW(A.edit, WM_SETFONT, (WPARAM)A.f_mono, TRUE);
}

/* ===================== раскладка ===================== */

static void layout(void)
{
    RECT rc, sr;
    int W, H, sh, pw, m, x, y, cw, lh, bh, gap, bw2, eh, gh, rest, msgh, ph;
    if (!A.wnd) return;
    GetClientRect(A.wnd, &rc);
    SendMessageW(A.status, WM_SIZE, 0, 0);
    GetWindowRect(A.status, &sr);
    sh = sr.bottom - sr.top;
    W = rc.right;
    H = rc.bottom - sh;
    pw = S(440);
    if (pw > W / 2) pw = W / 2;
    m = S(10);
    x = m;
    y = S(8);
    cw = pw - 2 * m;
    lh = S(20);
    bh = S(30);
    gap = S(6);
    bw2 = (cw - gap) / 2;
    MoveWindow(A.l_input, x, y, cw, lh, TRUE);
    y += lh;
    eh = S(170);
    MoveWindow(A.edit, x, y, cw, eh, TRUE);
    y += eh + gap;
    MoveWindow(A.b_plot, x, y, bw2, bh, TRUE);
    MoveWindow(A.b_reset, x + bw2 + gap, y, cw - bw2 - gap, bh, TRUE);
    y += bh + gap;
    MoveWindow(A.b_svg, x, y, bw2, bh, TRUE);
    MoveWindow(A.b_svg1, x + bw2 + gap, y, cw - bw2 - gap, bh, TRUE);
    y += bh + gap + S(4);
    MoveWindow(A.l_graphs, x, y, cw, lh, TRUE);
    y += lh;
    gh = S(112);
    MoveWindow(A.graphs, x, y, cw, gh, TRUE);
    y += gh + gap;
    MoveWindow(A.b_color, x, y, S(96), S(28), TRUE);
    MoveWindow(A.l_width, x + S(106), y + S(5), S(66), lh, TRUE);
    MoveWindow(A.cb_width, x + S(172), y + S(1), S(72), S(320), TRUE);
    MoveWindow(A.chk_pts, x + S(256), y + S(4), cw - S(256), S(22), TRUE);
    y += S(28) + gap + S(4);
    rest = H - y - m;
    msgh = rest * 36 / 100;
    if (msgh < S(64)) msgh = S(64);
    ph = rest - msgh - 2 * lh - gap;
    if (ph < S(60)) ph = S(60);
    MoveWindow(A.l_points, x, y, cw, lh, TRUE);
    y += lh;
    MoveWindow(A.points, x, y, cw, ph, TRUE);
    y += ph + gap;
    MoveWindow(A.l_msg, x, y, cw, lh, TRUE);
    y += lh;
    MoveWindow(A.msg, x, y, cw, msgh, TRUE);
    MoveWindow(A.canvas, pw, 0, W - pw > 1 ? W - pw : 1, H > 1 ? H : 1, TRUE);
    {
        int parts[4];
        parts[0] = S(300);
        parts[1] = parts[0] + S(250);
        parts[2] = parts[1] + S(330);
        parts[3] = -1;
        SendMessageW(A.status, SB_SETPARTS, 4, (LPARAM)parts);
    }
}

static void setup_columns(void)
{
    LVCOLUMNW c;
    int i;
    RECT rc;
    int cw;
    while (SendMessageW(A.graphs, LVM_DELETECOLUMN, 0, 0)) {
    }
    while (SendMessageW(A.points, LVM_DELETECOLUMN, 0, 0)) {
    }
    GetClientRect(A.graphs, &rc);
    cw = rc.right > 0 ? rc.right : S(380);
    memset(&c, 0, sizeof c);
    c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    {
        const wchar_t *names[] = {L"№", L"График", L"Толщина"};
        int widths[3];
        widths[0] = S(62);
        widths[2] = S(66);
        widths[1] = cw - widths[0] - widths[2] - GetSystemMetrics(SM_CXVSCROLL);
        for (i = 0; i < 3; i++) {
            c.pszText = (LPWSTR)names[i];
            c.cx = widths[i];
            c.iSubItem = i;
            SendMessageW(A.graphs, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&c);
        }
    }
    GetClientRect(A.points, &rc);
    cw = rc.right > 0 ? rc.right : S(380);
    {
        const wchar_t *names[] = {L"№", L"Ось", L"x", L"y", L"Тип"};
        int widths[5];
        widths[0] = S(30);
        widths[1] = S(50);
        widths[4] = S(84);
        widths[2] = (cw - widths[0] - widths[1] - widths[4] - GetSystemMetrics(SM_CXVSCROLL)) / 2;
        widths[3] = widths[2];
        for (i = 0; i < 5; i++) {
            c.pszText = (LPWSTR)names[i];
            c.cx = widths[i];
            c.iSubItem = i;
            SendMessageW(A.points, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&c);
        }
    }
}

/* ===================== поле ввода ===================== */

LRESULT CALLBACK edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_KEYDOWN) {
        int ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (ctrl && wp == VK_RETURN) {
            do_plot(1);
            return 0;
        }
        if (ctrl && wp == 'A') {
            SendMessageW(h, EM_SETSEL, 0, -1);
            return 0;
        }
    }
    if (msg == WM_CHAR && (GetKeyState(VK_CONTROL) & 0x8000) && (wp == '\n' || wp == 1)) return 0; /* без писка */
    return CallWindowProcW(A.edit_proc, h, msg, wp, lp);
}

/* ===================== справка ===================== */

static void show_help(void)
{
    MessageBoxW(A.wnd,
                L"Ввод: одна функция или уравнение в строке. Комментарий — после # или //.\n\n"
                L"Формы записи:\n"
                L"  sin(x)            — то же, что y = sin(x)\n"
                L"  y = x^2 − 1       f(x) = 2x + 1      x = y^2 (функция от y)\n"
                L"  x^2 + y^2 = 9     — неявное уравнение (кривая)\n"
                L"  a = 2             — константа; затем y = a·sin(x)\n"
                L"  g(t) = t^3        — функция, её можно вызывать: y = g(x − 1)\n\n"
                L"Операции: + − * / ^ (степень, правоассоциативна), ! (факториал), |x| (модуль),\n"
                L"неявное умножение: 2x, 3sin(x), (x+1)(x−1), xy; степени: x², sin^2(x).\n"
                L"x^(1/3), x^(2/5) — вещественный корень и для x < 0.\n\n"
                L"Функции: sin cos tan(tg) cot(ctg) sec csc, asin acos atan acot (arcsin…),\n"
                L"sinh cosh tanh coth (sh ch th), asinh acosh atanh, exp ln lg log2,\n"
                L"log(x) = ln x, log(a, x) — по основанию a, sqrt cbrt root(x, n) abs sign\n"
                L"floor ceil round trunc gamma fact, min max mod atan2 hypot pow.\n"
                L"Константы: pi (π), e, tau.\n\n"
                L"Холст: колесо — масштаб (Ctrl — только X, Shift — только Y), ЛКМ — перемещение,\n"
                L"двойной щелчок — приблизить (Shift — отдалить), ПКМ с протяжкой — область,\n"
                L"стрелки — сдвиг, +/− — масштаб, Home — сброс, E — равный масштаб.\n\n"
                L"Клавиши: F5 или Ctrl+Enter — построить, Ctrl+S — сохранить SVG,\n"
                L"Ctrl+Shift+S — сохранить выбранный график.",
                L"Синтаксис выражений", MB_ICONINFORMATION);
}

static void show_about(void)
{
    wchar_t buf[1024];
    swprintf(buf, 1024,
             L"Построение графиков функций\n"
             L"Проектная деятельность, группа М3О-211БВ-25\n\n"
             L"Язык C (C11), Win32 API, собственный парсер выражений,\n"
             L"компиляция в байткод, растеризация со сглаживанием.\n"
             L"Корни уточняются до соседних чисел double.\n\n"
             L"Потоков вычисления: %d\nЖурнал: %ls",
             par_threads(), log_path());
    MessageBoxW(A.wnd, buf, L"О программе", MB_ICONINFORMATION);
}

/* ===================== главное окно ===================== */

HWND mk(const wchar_t *cls, const wchar_t *text, DWORD style, DWORD ex, int id)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, A.wnd, (HMENU)(INT_PTR)id, A.hi,
                           NULL);
}

static void create_menu(void)
{
    HMENU bar = CreateMenu(), file = CreatePopupMenu(), view = CreatePopupMenu(), help = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, IDM_PLOT, L"&Построить\tF5");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_SAVE_ALL, L"Сохранить &все графики в SVG…\tCtrl+S");
    AppendMenuW(file, MF_STRING, IDM_SAVE_ONE, L"Сохранить в&ыбранный график в SVG…\tCtrl+Shift+S");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_LOG, L"Открыть &журнал ошибок");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_EXIT, L"В&ыход\tAlt+F4");
    AppendMenuW(view, MF_STRING, IDM_ZOOMIN, L"При&близить");
    AppendMenuW(view, MF_STRING, IDM_ZOOMOUT, L"&Отдалить");
    AppendMenuW(view, MF_STRING, IDM_RESET, L"&Сбросить вид\tCtrl+0");
    AppendMenuW(view, MF_STRING, IDM_EQUAL, L"&Равный масштаб осей");
    AppendMenuW(help, MF_STRING, IDM_HELP, L"&Синтаксис выражений\tF1");
    AppendMenuW(help, MF_STRING, IDM_ABOUT, L"&О программе");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, L"&Файл");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)view, L"&Вид");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)help, L"&Справка");
    SetMenu(A.wnd, bar);
}

static void create_controls(void)
{
    static const wchar_t *widths[] = {L"0.5", L"1", L"1.5", L"2", L"2.5", L"3", L"4", L"5", L"6", L"8", L"10"};
    int i;
    A.l_input = mk(L"STATIC", L"Функции и уравнения (по одному в строке):", SS_LEFT | SS_NOPREFIX, 0, 0);
    A.edit = mk(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP,
                WS_EX_CLIENTEDGE, IDC_EDIT);
    SendMessageW(A.edit, EM_SETLIMITTEXT, 1 << 20, 0);
    A.edit_proc = (WNDPROC)SetWindowLongPtrW(A.edit, GWLP_WNDPROC, (LONG_PTR)edit_proc);
    A.b_plot = mk(L"BUTTON", L"Построить  (F5)", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, IDC_PLOT);
    A.b_reset = mk(L"BUTTON", L"Сбросить вид", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_RESET);
    A.b_svg = mk(L"BUTTON", L"Сохранить все в SVG…", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_SVG_ALL);
    A.b_svg1 = mk(L"BUTTON", L"Сохранить выбранный…", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_SVG_ONE);
    A.l_graphs = mk(L"STATIC", L"Графики (флажок — показать/скрыть):", SS_LEFT | SS_NOPREFIX, 0, 0);
    A.graphs = mk(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP,
                  WS_EX_CLIENTEDGE, IDC_GRAPHS);
    ListView_SetExtendedListViewStyle(A.graphs, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    A.b_color = mk(L"BUTTON", L"Цвет…", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_COLOR);
    A.l_width = mk(L"STATIC", L"Толщина:", SS_LEFT | SS_NOPREFIX, 0, 0);
    A.cb_width = mk(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, IDC_WIDTH);
    for (i = 0; i < 11; i++) SendMessageW(A.cb_width, CB_ADDSTRING, 0, (LPARAM)widths[i]);
    A.chk_pts = mk(L"BUTTON", L"Точки пересечения", BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDC_SHOWPTS);
    A.l_points = mk(L"STATIC", L"Пересечения с осями:", SS_LEFT | SS_NOPREFIX, 0, 0);
    A.points = mk(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP, WS_EX_CLIENTEDGE, IDC_POINTS);
    ListView_SetExtendedListViewStyle(A.points, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES | LVS_EX_LABELTIP);
    A.l_msg = mk(L"STATIC", L"Сообщения:", SS_LEFT | SS_NOPREFIX, 0, 0);
    A.msg = mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, WS_EX_CLIENTEDGE, IDC_MSG);
    A.status = mk(STATUSCLASSNAMEW, L"", SBARS_SIZEGRIP, 0, IDC_STATUS);
    A.canvas = mk(L"GrapherCanvas", L"", WS_TABSTOP, 0, IDC_CANVAS);
}

static void on_command(int id, int code)
{
    switch (id) {
    case IDC_PLOT:
    case IDM_PLOT: do_plot(1); break;
    case IDC_RESET:
    case IDM_RESET: reset_view(); break;
    case IDC_SVG_ALL:
    case IDM_SAVE_ALL: save_svg(-1); break;
    case IDC_SVG_ONE:
    case IDM_SAVE_ONE:
        if (A.selected >= 0 && A.selected < A.scene.ng)
            save_svg(A.selected);
        else
            MessageBoxW(A.wnd, L"Выберите график в списке «Графики».", APP_TITLE, MB_ICONINFORMATION);
        break;
    case IDC_COLOR:
    case IDM_COLOR: choose_color(); break;
    case IDM_DEFSTYLE: reset_style(); break;
    case IDC_WIDTH:
        if (code == CBN_SELCHANGE) set_width_from_combo();
        break;
    case IDC_SHOWPTS:
        A.show_pts = SendMessageW(A.chk_pts, BM_GETCHECK, 0, 0) == BST_CHECKED;
        A.ro.hover = 0;
        request_redraw();
        break;
    case IDM_EQUAL:
        A.vs.uy = A.vs.ux;
        vs_clamp(&A.vs);
        request_compute();
        break;
    case IDM_ZOOMIN:
    case IDM_ZOOMOUT: {
        int w, h;
        double f = id == IDM_ZOOMIN ? 1.5 : 1 / 1.5;
        canvas_size(&w, &h);
        zoom_at(w / 2.0, h / 2.0, f, f);
        break;
    }
    case IDM_COPYPT: copy_selected_points(); break;
    case IDM_LOG:
        if (log_path()[0]) {
            if ((INT_PTR)ShellExecuteW(A.wnd, L"open", log_path(), NULL, NULL, SW_SHOWNORMAL) <= 32)
                log_msg(LOG_ERROR, LC_FILE, "Не удалось открыть журнал");
        }
        break;
    case IDM_HELP: show_help(); break;
    case IDM_ABOUT: show_about(); break;
    case IDM_EXIT: PostMessageW(A.wnd, WM_CLOSE, 0, 0); break;
    default: break;
    }
}

static LRESULT on_notify(NMHDR *nh)
{
    if (nh->idFrom == IDC_GRAPHS) {
        if (nh->code == LVN_ITEMCHANGED && !A.updating) {
            NMLISTVIEW *lv = (NMLISTVIEW *)nh;
            int i = lv->iItem;
            if (i >= 0 && i < A.scene.ng) {
                if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_STATEIMAGEMASK)) {
                    int vis = ListView_GetCheckState(A.graphs, i) ? 1 : 0;
                    if (vis != A.scene.g[i].style.visible) {
                        A.scene.g[i].style.visible = vis;
                        if (i < MAX_STYLES) A.styles[i].visible = vis;
                        A.ro.hover = 0;
                        request_compute();
                    }
                }
                if ((lv->uChanged & LVIF_STATE) && (lv->uNewState & LVIS_SELECTED) && !(lv->uOldState & LVIS_SELECTED)) {
                    A.selected = i;
                    sync_width_combo();
                    request_redraw();
                }
            }
        } else if (nh->code == NM_DBLCLK) {
            NMITEMACTIVATE *ia = (NMITEMACTIVATE *)nh;
            if (ia->iItem >= 0) {
                A.selected = ia->iItem;
                choose_color();
            }
        } else if (nh->code == NM_RCLICK) {
            NMITEMACTIVATE *ia = (NMITEMACTIVATE *)nh;
            if (ia->iItem >= 0) {
                HMENU m = CreatePopupMenu();
                POINT pt;
                A.selected = ia->iItem;
                sync_width_combo();
                AppendMenuW(m, MF_STRING, IDM_COLOR, L"Изменить цвет…");
                AppendMenuW(m, MF_STRING, IDM_DEFSTYLE, L"Цвет и толщина по умолчанию");
                AppendMenuW(m, MF_SEPARATOR, 0, NULL);
                AppendMenuW(m, MF_STRING, IDM_SAVE_ONE, L"Сохранить этот график в SVG…");
                GetCursorPos(&pt);
                TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, A.wnd, NULL);
                DestroyMenu(m);
            }
        }
    } else if (nh->idFrom == IDC_POINTS) {
        if (nh->code == LVN_KEYDOWN) {
            NMLVKEYDOWN *kd = (NMLVKEYDOWN *)nh;
            if (kd->wVKey == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) copy_selected_points();
            if (kd->wVKey == 'A' && (GetKeyState(VK_CONTROL) & 0x8000))
                ListView_SetItemState(A.points, -1, LVIS_SELECTED, LVIS_SELECTED);
        } else if (nh->code == NM_RCLICK) {
            HMENU m = CreatePopupMenu();
            POINT pt;
            AppendMenuW(m, MF_STRING, IDM_COPYPT, L"Копировать\tCtrl+C");
            GetCursorPos(&pt);
            TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, A.wnd, NULL);
            DestroyMenu(m);
        } else if (nh->code == NM_DBLCLK) {
            /* показать точку в центре холста */
            NMITEMACTIVATE *ia = (NMITEMACTIVATE *)nh;
            LVITEMW it;
            memset(&it, 0, sizeof it);
            it.mask = LVIF_PARAM;
            it.iItem = ia->iItem;
            if (ia->iItem >= 0 && SendMessageW(A.points, LVM_GETITEMW, 0, (LPARAM)&it)) {
                int gi = (int)(it.lParam / 100000), k = (int)(it.lParam % 100000);
                if (gi < A.scene.ng && k < A.scene.g[gi].nis) {
                    A.vs.cx = A.scene.g[gi].is[k].x;
                    A.vs.cy = A.scene.g[gi].is[k].y;
                    vs_clamp(&A.vs);
                    request_compute();
                }
            }
        }
    }
    return 0;
}

LRESULT CALLBACK main_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        A.wnd = h;
        A.dpi = get_dpi(h);
        A.s = A.dpi / 96.0;
        create_menu();
        create_controls();
        create_fonts();
        apply_fonts();
        layout();
        setup_columns();
        return 0;
    case WM_SIZE:
        layout();
        setup_columns();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = S(900);
        mm->ptMinTrackSize.y = S(620);
        return 0;
    }
    case WM_DPICHANGED: {
        RECT *r = (RECT *)lp;
        A.dpi = HIWORD(wp);
        A.s = A.dpi / 96.0;
        create_fonts();
        apply_fonts();
        SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout();
        setup_columns();
        update_graph_list();
        A.dirty = 1;
        InvalidateRect(A.canvas, NULL, FALSE);
        return 0;
    }
    case WM_COMMAND: on_command(LOWORD(wp), HIWORD(wp)); return 0;
    case WM_NOTIFY: return on_notify((NMHDR *)lp);
    case WM_TIMER:
        if (wp == TIMER_LISTS) {
            KillTimer(h, TIMER_LISTS);
            update_points_list();
            update_messages();
            update_status_calc();
        }
        return 0;
    case WM_MOUSEWHEEL: {
        /* колесо над холстом, даже если фокус в другом элементе */
        POINT pt;
        RECT rc;
        pt.x = GET_X_LPARAM(lp);
        pt.y = GET_Y_LPARAM(lp);
        GetWindowRect(A.canvas, &rc);
        if (PtInRect(&rc, pt)) return SendMessageW(A.canvas, msg, wp, lp);
        break;
    }
    case WM_CTLCOLORSTATIC:
        if ((HWND)lp == A.msg) {
            SetBkColor((HDC)wp, GetSysColor(COLOR_WINDOW));
            return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
        }
        break;
    case WM_CLOSE:
        if (!C.no_ini) save_settings();
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        log_msg(LOG_INFO, LC_SYS, "Завершение работы");
        PostQuitMessage(0);
        return 0;
    default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
