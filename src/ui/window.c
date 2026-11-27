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

/* моноширинный шрифт: Cascadia Mono (Windows 11), иначе Consolas */
static int CALLBACK font_exists_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD type, LPARAM lp)
{
    (void)lf;
    (void)tm;
    (void)type;
    *(int *)lp = 1;
    return 0;
}
static const wchar_t *mono_face(void)
{
    LOGFONTW lf;
    HDC dc = GetDC(NULL);
    int found = 0;
    memset(&lf, 0, sizeof lf);
    lf.lfCharSet = DEFAULT_CHARSET;
    wcscpy(lf.lfFaceName, L"Cascadia Mono");
    EnumFontFamiliesExW(dc, &lf, font_exists_cb, (LPARAM)&found, 0);
    ReleaseDC(NULL, dc);
    return found ? L"Cascadia Mono" : L"Consolas";
}

static void create_fonts(void)
{
    HFONT *fs[] = {&A.f_ui, &A.f_ui_bold, &A.f_small, &A.f_mono, &A.f_cv, &A.f_cv_bold, &A.f_tip};
    size_t i;
    for (i = 0; i < sizeof fs / sizeof fs[0]; i++)
        if (*fs[i]) DeleteObject(*fs[i]);
    A.f_ui = make_font(L"Segoe UI", 9.5, FW_NORMAL, 0);
    A.f_ui_bold = make_font(L"Segoe UI Semibold", 9.5, FW_SEMIBOLD, 0);
    A.f_small = make_font(L"Segoe UI", 8.5, FW_NORMAL, 0);
    A.f_mono = make_font(mono_face(), 11, FW_NORMAL, 0);
    A.f_cv = make_font(L"Segoe UI", 9, FW_NORMAL, 0);
    A.f_cv_bold = make_font(L"Cambria", 12, FW_BOLD, 1);
    A.f_tip = make_font(L"Segoe UI Semibold", 9.5, FW_SEMIBOLD, 0);
    if (!A.f_ui || !A.f_mono || !A.f_cv) log_msg(LOG_ERROR, LC_RENDER, "Не удалось создать шрифты интерфейса");
    A.ro.font = A.f_cv;
    A.ro.font_bold = A.f_cv_bold;
    A.ro.font_tip = A.f_tip;
}

static void apply_fonts(void)
{
    HWND ctl[] = {A.b_plot, A.b_reset, A.b_svg, A.b_svg1, A.graphs, A.b_color, A.b_wdec, A.b_winc, A.chk_pts, A.points, A.msg};
    size_t i;
    for (i = 0; i < sizeof ctl / sizeof ctl[0]; i++) SendMessageW(ctl[i], WM_SETFONT, (WPARAM)A.f_ui, TRUE);
    editor_set_font();
}

/* ===================== раскладка ===================== */

static int panel_px(int W)
{
    int pw = S(A.panel_w > 0 ? A.panel_w : 440);
    if (pw > W * 6 / 10) pw = W * 6 / 10;
    if (pw < S(300)) pw = S(300);
    return pw;
}

static void set_hdr(int k, int x, int y, int w, const wchar_t *txt)
{
    A.hdr_rc[k].left = x;
    A.hdr_rc[k].top = y;
    A.hdr_rc[k].right = x + w;
    A.hdr_rc[k].bottom = y + S(22);
    A.hdr_txt[k] = txt;
}

void layout(void)
{
    static wchar_t pts_hdr[96];
    RECT rc;
    int W, H, sh, pw, m, x, y, cw, bh, gap, bw2, eh, gh, rest, msgh, ph, hh, gw;
    if (!A.wnd) return;
    GetClientRect(A.wnd, &rc);
    sh = S(26);
    W = rc.right;
    H = rc.bottom - sh;
    pw = panel_px(W);
    m = S(14);
    x = m;
    y = S(6);
    cw = pw - 2 * m;
    bh = S(32);
    gap = S(8);
    hh = S(22);
    bw2 = (cw - gap) / 2;
    gw = S(42);
    set_hdr(0, x, y, cw, L"ФУНКЦИИ И УРАВНЕНИЯ");
    y += hh;
    eh = H * 27 / 100;
    if (eh < S(130)) eh = S(130);
    MoveWindow(A.gutter, x, y, gw, eh, TRUE);
    MoveWindow(A.edit, x + gw, y, cw - gw, eh, TRUE);
    {
        RECT er = {S(4), S(5), cw - gw - S(4), eh - S(4)}; /* поля внутри RichEdit */
        SendMessageW(A.edit, EM_SETRECT, 1, (LPARAM)&er);
    }
    y += eh + gap + S(2);
    MoveWindow(A.b_plot, x, y, bw2, bh, TRUE);
    MoveWindow(A.b_reset, x + bw2 + gap, y, cw - bw2 - gap, bh, TRUE);
    y += bh + S(6);
    MoveWindow(A.b_svg, x, y, bw2, bh, TRUE);
    MoveWindow(A.b_svg1, x + bw2 + gap, y, cw - bw2 - gap, bh, TRUE);
    y += bh + S(10);
    set_hdr(1, x, y, cw, L"ГРАФИКИ");
    y += hh;
    gh = H * 17 / 100;
    if (gh < S(110)) gh = S(110);
    MoveWindow(A.graphs, x, y, cw, gh, TRUE);
    y += gh + gap;
    MoveWindow(A.b_color, x, y, S(100), S(30), TRUE);
    MoveWindow(A.b_wdec, x + S(108), y, S(30), S(30), TRUE);
    A.width_rc.left = x + S(140);
    A.width_rc.top = y;
    A.width_rc.right = x + S(194);
    A.width_rc.bottom = y + S(30);
    MoveWindow(A.b_winc, x + S(196), y, S(30), S(30), TRUE);
    MoveWindow(A.chk_pts, x + S(240), y, cw - S(240), S(30), TRUE);
    y += S(30) + S(12);
    rest = H - y - m;
    msgh = (rest - 2 * hh) * 34 / 100;
    if (msgh < S(56)) msgh = S(56);
    ph = rest - msgh - 2 * hh - gap;
    if (ph < S(60)) ph = S(60);
    {
        const wchar_t *old = A.hdr_txt[2];
        if (!old || old != pts_hdr) wcscpy(pts_hdr, L"ПЕРЕСЕЧЕНИЯ");
        set_hdr(2, x, y, cw, pts_hdr);
    }
    y += hh;
    MoveWindow(A.points, x, y, cw, ph, TRUE);
    y += ph + gap;
    set_hdr(3, x, y, cw, L"СООБЩЕНИЯ");
    y += hh;
    MoveWindow(A.msg, x, y, cw, msgh, TRUE);
    MoveWindow(A.canvas, pw, 0, W - pw > 1 ? W - pw : 1, H > 1 ? H : 1, TRUE);
    MoveWindow(A.status, 0, H, W, sh, TRUE);
    InvalidateRect(A.wnd, NULL, FALSE);
}

/* заголовок раздела пересечений с числом точек (вызывается из panels.c) */
void set_points_header(int n)
{
    static wchar_t buf[96];
    swprintf(buf, 96, n ? L"ПЕРЕСЕЧЕНИЯ · %d" : L"ПЕРЕСЕЧЕНИЯ", n);
    A.hdr_txt[2] = buf;
    InvalidateRect(A.wnd, &A.hdr_rc[2], FALSE);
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
        const wchar_t *names[] = {L"№", L"График", L"Линия"};
        int widths[3];
        widths[0] = S(70);
        widths[2] = S(58);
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
        /* x и y — самые длинные (до 17 значащих цифр): им остаток ширины поровну */
        const wchar_t *names[] = {L"№", L"Где", L"x", L"y", L"Тип"};
        int widths[5];
        widths[0] = S(34);
        widths[1] = S(62);
        widths[4] = S(104);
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

/* ===================== справка «О программе» ===================== */

static void show_about(void)
{
    wchar_t buf[1024];
    swprintf(buf, 1024,
             L"Построение графиков функций\n"
             L"Проектная деятельность, группа М3О-211БВ-25\n\n"
             L"C11 и ассемблер x86-64, Win32 API: собственный парсер выражений,\n"
             L"компиляция в байткод, векторные ядра (%hs), растеризация со сглаживанием.\n"
             L"Корни уточняются до соседних чисел double.\n\n"
             L"Потоков вычисления: %d\nНастройки и журнал: %ls",
             ev_simd_name(), par_threads(), A.datadir);
    MessageBoxW(A.wnd, buf, L"О программе", MB_ICONINFORMATION);
}

/* ===================== главное окно ===================== */

HWND mk(const wchar_t *cls, const wchar_t *text, DWORD style, DWORD ex, int id)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, A.wnd, (HMENU)(INT_PTR)id, A.hi,
                           NULL);
}

static HMENU g_recent_menu, g_view_menu;

static void create_menu(void)
{
    HMENU bar = CreateMenu(), file = CreatePopupMenu(), view = CreatePopupMenu(), help = CreatePopupMenu(),
          theme = CreatePopupMenu();
    g_recent_menu = CreatePopupMenu();
    g_view_menu = view;
    AppendMenuW(file, MF_STRING, IDM_OPEN, L"&Открыть…\tCtrl+O");
    AppendMenuW(file, MF_STRING, IDM_SAVE_TXT, L"Сохранить &текст…\tCtrl+Shift+O");
    AppendMenuW(file, MF_POPUP, (UINT_PTR)g_recent_menu, L"&Недавние");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_PLOT, L"&Построить\tF5");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_SAVE_ALL, L"Сохранить &все графики в SVG…\tCtrl+S");
    AppendMenuW(file, MF_STRING, IDM_SAVE_ONE, L"Сохранить в&ыбранный график в SVG…\tCtrl+Shift+S");
    AppendMenuW(file, MF_STRING, IDM_EXPORT_PNG, L"Экспорт изображения в &PNG…\tCtrl+E");
    AppendMenuW(file, MF_STRING, IDM_COPY_IMG, L"&Копировать изображение\tCtrl+Shift+C");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_LOG, L"Открыть &журнал ошибок");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_EXIT, L"В&ыход\tAlt+F4");
    AppendMenuW(view, MF_STRING, IDM_ZOOMIN, L"При&близить\t+");
    AppendMenuW(view, MF_STRING, IDM_ZOOMOUT, L"&Отдалить\t−");
    AppendMenuW(view, MF_STRING, IDM_RESET, L"&Сбросить вид\tHome");
    AppendMenuW(view, MF_STRING, IDM_EQUAL, L"&Равный масштаб осей\tE");
    AppendMenuW(view, MF_STRING, IDM_VIEW_BACK, L"Предыдущий &вид\tAlt+←");
    AppendMenuW(view, MF_STRING, IDM_VIEW_FWD, L"Следующий ви&д\tAlt+→");
    AppendMenuW(view, MF_SEPARATOR, 0, NULL);
    AppendMenuW(view, MF_STRING, IDM_TRACE, L"&Трассировка выбранной кривой\tT");
    AppendMenuW(view, MF_STRING, IDM_LABELS, L"&Подписи кривых на холсте");
    AppendMenuW(view, MF_STRING, IDM_EXTREMA, L"&Экстремумы и пересечения графиков");
    AppendMenuW(view, MF_STRING, IDM_PI_TICKS, L"Деления по x кратны &π");
    AppendMenuW(view, MF_STRING, IDM_AUTOPLOT, L"Строить &при вводе");
    AppendMenuW(view, MF_SEPARATOR, 0, NULL);
    AppendMenuW(theme, MF_STRING, IDM_THEME_SYSTEM, L"Как в &Windows");
    AppendMenuW(theme, MF_STRING, IDM_THEME_LIGHT, L"&Светлая");
    AppendMenuW(theme, MF_STRING, IDM_THEME_DARK, L"&Тёмная");
    AppendMenuW(view, MF_POPUP, (UINT_PTR)theme, L"&Тема");
    AppendMenuW(help, MF_STRING, IDM_HELP, L"&Синтаксис и примеры\tF1");
    AppendMenuW(help, MF_STRING, IDM_ABOUT, L"&О программе");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, L"&Файл");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)view, L"&Вид");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)help, L"&Справка");
    SetMenu(A.wnd, bar);
}

/* отметки в меню «Вид» по текущему состоянию */
static void sync_menu_checks(void)
{
    HMENU m = GetMenu(A.wnd);
    if (!m) return;
    CheckMenuItem(m, IDM_LABELS, A.curve_labels ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(m, IDM_EXTREMA, A.extrema ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(m, IDM_PI_TICKS, A.pi_ticks ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(m, IDM_AUTOPLOT, A.autoplot ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(m, IDM_TRACE, A.trace ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuRadioItem(m, IDM_THEME_SYSTEM, IDM_THEME_DARK, IDM_THEME_SYSTEM + A.theme_mode, MF_BYCOMMAND);
    EnableMenuItem(m, IDM_VIEW_BACK, A.hist_n > 0 ? MF_ENABLED : MF_GRAYED);
    EnableMenuItem(m, IDM_VIEW_FWD, A.fwd_n > 0 ? MF_ENABLED : MF_GRAYED);
}

static void create_controls(void)
{
    A.edit = editor_create();
    A.gutter = mk(L"GrapherGutter", L"", 0, 0, IDC_GUTTER);
    A.b_plot = mk(L"BUTTON", L"Построить   F5", BS_OWNERDRAW | WS_TABSTOP, 0, IDC_PLOT);
    A.b_reset = mk(L"BUTTON", L"Сбросить вид", BS_OWNERDRAW | WS_TABSTOP, 0, IDC_RESET);
    A.b_svg = mk(L"BUTTON", L"Сохранить SVG…", BS_OWNERDRAW | WS_TABSTOP, 0, IDC_SVG_ALL);
    A.b_svg1 = mk(L"BUTTON", L"Выбранный в SVG…", BS_OWNERDRAW | WS_TABSTOP, 0, IDC_SVG_ONE);
    A.graphs = mk(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP, 0, IDC_GRAPHS);
    ListView_SetExtendedListViewStyle(A.graphs, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    A.b_color = mk(L"BUTTON", L"Цвет", BS_OWNERDRAW | WS_TABSTOP, 0, IDC_COLOR);
    A.b_wdec = mk(L"BUTTON", L"−", BS_OWNERDRAW | WS_TABSTOP, 0, IDC_WIDTH_DEC);
    A.b_winc = mk(L"BUTTON", L"+", BS_OWNERDRAW | WS_TABSTOP, 0, IDC_WIDTH_INC);
    A.chk_pts = mk(L"BUTTON", L"Особые точки", BS_OWNERDRAW | WS_TABSTOP, 0, IDC_SHOWPTS);
    A.points = mk(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP, 0, IDC_POINTS);
    ListView_SetExtendedListViewStyle(A.points, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP | LVS_EX_INFOTIP);
    A.msg = mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, 0, IDC_MSG);
    A.status = mk(L"GrapherStatus", L"", 0, 0, IDC_STATUS);
    A.canvas = mk(L"GrapherCanvas", L"", WS_TABSTOP, 0, IDC_CANVAS);
    {
        HWND btns[] = {A.b_plot, A.b_reset, A.b_svg, A.b_svg1, A.b_color, A.b_wdec, A.b_winc, A.chk_pts};
        size_t i;
        for (i = 0; i < sizeof btns / sizeof btns[0]; i++) hover_track(btns[i]);
    }
    DragAcceptFiles(A.wnd, TRUE);
}

static void toggle(int *flag, int recompute)
{
    *flag = !*flag;
    sync_menu_checks();
    if (recompute)
        request_compute();
    else
        request_redraw();
}

static void on_command(int id, int code, HWND ctl)
{
    if (id >= IDM_PALETTE0 && id < IDM_PALETTE0 + 12) {
        set_color(palette_swatch(id - IDM_PALETTE0));
        return;
    }
    if (id >= IDM_RECENT0 && id < IDM_RECENT0 + MAX_RECENT) {
        wchar_t path[MAX_PATH];
        wcscpy(path, A.recent[id - IDM_RECENT0]); /* открытие перестраивает список */
        open_text_file(path);
        return;
    }
    switch (id) {
    case IDC_EDIT:
        if (code == EN_CHANGE && !A.recoloring) {
            A.text_dirty = 1;
            SetTimer(A.wnd, TIMER_HILITE, 90, NULL);
            if (A.autoplot) SetTimer(A.wnd, TIMER_AUTOPLOT, 380, NULL);
        }
        break;
    case IDC_PLOT:
    case IDM_PLOT: do_plot(1); break;
    case IDC_RESET:
    case IDM_RESET:
        view_push();
        reset_view();
        break;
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
        if (A.selected >= 0) show_palette_menu(ctl ? ctl : A.b_color);
        break;
    case IDM_COLOR:
    case IDM_COLOR_OTHER: choose_color(); break;
    case IDM_DEFSTYLE: reset_style(); break;
    case IDC_WIDTH_DEC: step_width(-1); break;
    case IDC_WIDTH_INC: step_width(1); break;
    case IDC_SHOWPTS:
        A.show_pts = !A.show_pts;
        InvalidateRect(A.chk_pts, NULL, FALSE);
        A.ro.hover = 0;
        request_redraw();
        break;
    case IDM_EQUAL:
        view_push();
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
    case IDM_VIEW_BACK: view_back(); break;
    case IDM_VIEW_FWD: view_forward(); break;
    case IDM_TRACE: trace_toggle(); sync_menu_checks(); break;
    case IDM_LABELS: toggle(&A.curve_labels, 0); break;
    case IDM_EXTREMA: toggle(&A.extrema, 1); break;
    case IDM_PI_TICKS: toggle(&A.pi_ticks, 1); break;
    case IDM_AUTOPLOT: toggle(&A.autoplot, 0); break;
    case IDM_THEME_SYSTEM:
    case IDM_THEME_LIGHT:
    case IDM_THEME_DARK:
        A.theme_mode = id - IDM_THEME_SYSTEM;
        theme_apply();
        sync_menu_checks();
        break;
    case IDM_OPEN: cmd_open(); break;
    case IDM_SAVE_TXT: cmd_save_text(); break;
    case IDM_EXPORT_PNG: cmd_export_png(); break;
    case IDM_COPY_IMG: cmd_copy_image(); break;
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
    /* строки списков: выделение цветом темы, а не системным (в тёмной теме оно светлое) */
    if (nh->code == NM_CUSTOMDRAW && (nh->idFrom == IDC_GRAPHS || nh->idFrom == IDC_POINTS)) {
        NMLVCUSTOMDRAW *cd = (NMLVCUSTOMDRAW *)nh;
        if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
            int sel = (ListView_GetItemState(nh->hwndFrom, (int)cd->nmcd.dwItemSpec, LVIS_SELECTED) & LVIS_SELECTED) != 0;
            cd->nmcd.uItemState &= ~(UINT)(CDIS_SELECTED | CDIS_FOCUS);
            cd->clrTextBk = sel ? (T.dark ? T.surface_hover : RGB(0xE3, 0xEB, 0xFD)) : T.surface;
            cd->clrText = T.text;
            return CDRF_DODEFAULT;
        }
        return CDRF_DODEFAULT;
    }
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
                        InvalidateRect(A.gutter, NULL, FALSE);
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
                show_palette_menu(A.b_color);
            }
        } else if (nh->code == NM_RCLICK) {
            NMITEMACTIVATE *ia = (NMITEMACTIVATE *)nh;
            if (ia->iItem >= 0) {
                HMENU m = CreatePopupMenu();
                POINT pt;
                A.selected = ia->iItem;
                sync_width_combo();
                AppendMenuW(m, MF_STRING, IDM_COLOR, L"Другой цвет…");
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
                /* lParam = вид·10⁸ + график·10⁵ + номер (см. panels.c) */
                int kind = (int)(it.lParam / 100000000), gi = (int)(it.lParam % 100000000 / 100000), k = (int)(it.lParam % 100000);
                double px = 0, py = 0;
                int ok = 0;
                if (kind == 0 && gi < A.scene.ng && k < A.scene.g[gi].nis) {
                    px = A.scene.g[gi].is[k].x;
                    py = A.scene.g[gi].is[k].y;
                    ok = 1;
                } else if (kind == 1 && gi < A.scene.ng && k < A.scene.g[gi].nex) {
                    px = A.scene.g[gi].ex[k].x;
                    py = A.scene.g[gi].ex[k].y;
                    ok = 1;
                } else if (kind == 2 && k < A.scene.ncr) {
                    px = A.scene.cr[k].x;
                    py = A.scene.cr[k].y;
                    ok = 1;
                }
                if (ok) {
                    view_push();
                    A.vs.cx = px;
                    A.vs.cy = py;
                    vs_clamp(&A.vs);
                    request_compute();
                }
            }
        }
    }
    return 0;
}

static void paint_main(HWND h)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc, fr;
    int i, pw;
    HBRUSH bb = CreateSolidBrush(T.border);
    GetClientRect(h, &rc);
    pw = panel_px(rc.right);
    fr = rc;
    fr.right = pw;
    FillRect(dc, &fr, T.br_window);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, A.f_small);
    SetTextColor(dc, T.text3);
    for (i = 0; i < 4; i++)
        if (A.hdr_txt[i]) {
            RECT t = A.hdr_rc[i];
            DrawTextW(dc, A.hdr_txt[i], -1, &t, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX);
        }
    /* тонкие рамки вокруг полей ввода и списков */
    {
        HWND boxes[] = {A.graphs, A.points, A.msg};
        size_t k;
        RECT er, gr;
        GetWindowRect(A.gutter, &gr);
        GetWindowRect(A.edit, &er);
        MapWindowPoints(NULL, h, (POINT *)&gr, 2);
        MapWindowPoints(NULL, h, (POINT *)&er, 2);
        UnionRect(&fr, &gr, &er);
        InflateRect(&fr, 1, 1);
        FrameRect(dc, &fr, bb);
        for (k = 0; k < sizeof boxes / sizeof boxes[0]; k++) {
            GetWindowRect(boxes[k], &fr);
            MapWindowPoints(NULL, h, (POINT *)&fr, 2);
            InflateRect(&fr, 1, 1);
            FrameRect(dc, &fr, bb);
        }
    }
    /* толщина линии выбранного графика между кнопками − и + */
    {
        wchar_t wb[32];
        double w = (A.selected >= 0 && A.selected < A.scene.ng) ? A.scene.g[A.selected].style.width : 2.0;
        swprintf(wb, 32, L"%g px", w);
        SelectObject(dc, A.f_ui);
        SetTextColor(dc, A.selected >= 0 ? T.text : T.text3);
        DrawTextW(dc, wb, -1, &A.width_rc, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
    }
    /* разделитель панели и холста */
    fr.left = pw - 1;
    fr.right = pw;
    fr.top = 0;
    fr.bottom = rc.bottom;
    FillRect(dc, &fr, bb);
    DeleteObject(bb);
    EndPaint(h, &ps);
}

static int over_splitter(int x)
{
    RECT rc;
    int pw;
    GetClientRect(A.wnd, &rc);
    pw = panel_px(rc.right);
    return x >= pw - S(5) && x <= pw + S(3);
}

LRESULT CALLBACK main_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    LRESULT res;
    if (menubar_custom_draw(h, msg, wp, lp, &res)) return res;
    switch (msg) {
    case WM_CREATE:
        A.wnd = h;
        A.dpi = get_dpi(h);
        A.s = A.dpi / 96.0;
        create_menu();
        create_fonts();
        create_controls();
        theme_apply();
        apply_fonts();
        layout();
        setup_columns();
        sync_menu_checks();
        return 0;
    case WM_SIZE:
        layout();
        setup_columns();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = S(900);
        mm->ptMinTrackSize.y = S(640);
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
    case WM_PAINT: paint_main(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR:
        if ((HWND)wp == h && LOWORD(lp) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            if (over_splitter(pt.x)) {
                SetCursor(LoadCursor(NULL, IDC_SIZEWE));
                return TRUE;
            }
        }
        break;
    case WM_LBUTTONDOWN:
        if (over_splitter(GET_X_LPARAM(lp))) {
            A.splitting = 1;
            SetCapture(h);
        }
        return 0;
    case WM_MOUSEMOVE:
        if (A.splitting) {
            int x = GET_X_LPARAM(lp);
            A.panel_w = (int)(x / A.s + 0.5);
            if (A.panel_w < 300) A.panel_w = 300;
            if (A.panel_w > 760) A.panel_w = 760;
            layout();
            setup_columns();
            UpdateWindow(h);
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (A.splitting) {
            A.splitting = 0;
            if (msg == WM_LBUTTONUP) ReleaseCapture();
        }
        return 0;
    case WM_COMMAND: on_command(LOWORD(wp), HIWORD(wp), (HWND)lp); return 0;
    case WM_NOTIFY: return on_notify((NMHDR *)lp);
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *di = (DRAWITEMSTRUCT *)lp;
        if (di->CtlType == ODT_MENU)
            draw_menu_item(di);
        else
            draw_button(di);
        return TRUE;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *mi = (MEASUREITEMSTRUCT *)lp;
        if (mi->CtlType == ODT_MENU) measure_menu_item(mi);
        return TRUE;
    }
    case WM_TIMER:
        if (wp == TIMER_LISTS) {
            KillTimer(h, TIMER_LISTS);
            update_points_list();
            update_messages();
            update_status_calc();
        } else if (wp == TIMER_AUTOPLOT) {
            KillTimer(h, TIMER_AUTOPLOT);
            KillTimer(h, TIMER_HILITE);
            do_plot(0);
        } else if (wp == TIMER_HILITE) {
            KillTimer(h, TIMER_HILITE);
            editor_highlight();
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
    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wp, T.surface);
        SetTextColor((HDC)wp, T.text2);
        return (LRESULT)T.br_surface;
    case WM_DROPFILES: {
        HDROP d = (HDROP)wp;
        wchar_t path[MAX_PATH];
        if (DragQueryFileW(d, 0, path, MAX_PATH)) open_text_file(path);
        DragFinish(d);
        return 0;
    }
    case WM_SETTINGCHANGE:
        if (lp && !wcscmp((const wchar_t *)lp, L"ImmersiveColorSet") && A.theme_mode == THEME_SYSTEM) theme_apply();
        break;
    case WM_INITMENUPOPUP: sync_menu_checks(); break;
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

void rebuild_recent_menu(void)
{
    int i, n = 0;
    while (GetMenuItemCount(g_recent_menu) > 0) DeleteMenu(g_recent_menu, 0, MF_BYPOSITION);
    for (i = 0; i < MAX_RECENT; i++)
        if (A.recent[i][0]) {
            wchar_t item[MAX_PATH + 8];
            swprintf(item, MAX_PATH + 8, L"&%d  %ls", i + 1, A.recent[i]);
            AppendMenuW(g_recent_menu, MF_STRING, IDM_RECENT0 + i, item);
            n++;
        }
    if (!n) AppendMenuW(g_recent_menu, MF_STRING | MF_GRAYED, 0, L"(пусто)");
}
