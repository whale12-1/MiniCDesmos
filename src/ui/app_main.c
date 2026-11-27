#include "ui/ui.h"

/* Глобальное состояние интерфейса (объявлено в ui.h). */
App A;
CliOptions C;

static LONG WINAPI crash_filter(EXCEPTION_POINTERS *ep)
{
    log_msg(LOG_ERROR, LC_SYS, "Критическая ошибка: исключение 0x%08lX по адресу %p",
            ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0,
            ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : NULL);
    log_close();
    return EXCEPTION_CONTINUE_SEARCH;
}

static int register_class(const wchar_t *name, WNDPROC proc, HCURSOR cur, UINT style)
{
    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = style;
    wc.lpfnWndProc = proc;
    wc.hInstance = A.hi;
    wc.hCursor = cur;
    wc.lpszClassName = name;
    if (!RegisterClassExW(&wc)) {
        log_msg(LOG_ERROR, LC_SYS, "RegisterClassEx: код %lu", GetLastError());
        return 0;
    }
    return 1;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE prev, PWSTR cmd, int show)
{
    WNDCLASSEXW wc;
    INITCOMMONCONTROLSEX icc;
    MSG m;
    ACCEL acc[12];
    int na = 0;
    (void)prev;
    (void)cmd;

    SetUnhandledExceptionFilter(crash_filter);
    memset(&A, 0, sizeof A);
    A.hi = hi;
    A.selected = -1;
    A.show_pts = 1;
    A.curve_labels = 1;
    A.extrema = 1;
    A.autoplot = 1;
    A.panel_w = 440;
    ini_init(); /* каталог данных: рядом с exe (переносной режим) или %APPDATA%\Grapher */
    {
        wchar_t lp[MAX_PATH + 16];
        swprintf(lp, MAX_PATH + 16, L"%lsgrapher.log", A.datadir);
        log_open(A.datadir[0] ? lp : NULL);
    }
    log_msg(LOG_INFO, LC_SYS, "Запуск программы (потоков: %d, векторные ядра: %s)", par_threads(), ev_simd_name());
    parse_cli();
    if (!C.no_ini) load_settings(); /* до создания окна: тема, ширина панели, параметры */
    if (C.theme) A.theme_mode = C.theme;
    if (C.pi) A.pi_ticks = 1;

    icc.dwSize = sizeof icc;
    icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = main_proc;
    wc.hInstance = hi;
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    if (!wc.hIcon) wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"GrapherMain";
    if (!RegisterClassExW(&wc)) {
        log_msg(LOG_ERROR, LC_SYS, "RegisterClassEx: код %lu", GetLastError());
        return 1;
    }
    if (!register_class(L"GrapherCanvas", canvas_proc, LoadCursor(NULL, IDC_CROSS), CS_DBLCLKS) ||
        !register_class(L"GrapherGutter", gutter_proc, LoadCursor(NULL, IDC_HAND), 0) ||
        !register_class(L"GrapherStatus", status_proc, LoadCursor(NULL, IDC_ARROW), 0))
        return 1;

    A.wnd = CreateWindowExW(0, L"GrapherMain", APP_TITLE, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                            1360, 860, NULL, NULL, hi, NULL);
    if (!A.wnd) {
        log_msg(LOG_ERROR, LC_SYS, "CreateWindowEx: код %lu", GetLastError());
        return 1;
    }
    {
        /* размер окна с учётом DPI */
        RECT r;
        int w = S(C.w > 0 ? C.w : 1400), hgt = S(C.h > 0 ? C.h : 880);
        HMONITOR mon = MonitorFromWindow(A.wnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        if (GetMonitorInfoW(mon, &mi)) {
            if (w > mi.rcWork.right - mi.rcWork.left) w = mi.rcWork.right - mi.rcWork.left;
            if (hgt > mi.rcWork.bottom - mi.rcWork.top) hgt = mi.rcWork.bottom - mi.rcWork.top;
            r.left = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - w) / 2;
            r.top = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - hgt) / 2;
            SetWindowPos(A.wnd, NULL, r.left, r.top, w, hgt, SWP_NOZORDER);
        }
    }
    editor_set_text(A.loaded_text ? A.loaded_text
                                  : L"# Пример: по одной функции или уравнению в строке\r\n"
                                    L"y = sin(x)\r\n"
                                    L"y = x^2/4 - 2\r\n"
                                    L"f(x) = 3exp(-x^2/4)·cos(3x)\r\n"
                                    L"x^2 + y^2 = 16");
    free(A.loaded_text);
    A.loaded_text = NULL;
    if (C.input) load_input_file(C.input);
    rebuild_recent_menu();
    ShowWindow(A.wnd, show);
    UpdateWindow(A.wnd);
    if (C.has_view) {
        int cw, ch;
        canvas_size(&cw, &ch);
        vs_fit(&A.vs, cw, ch, C.view[0], C.view[2], C.view[1], C.view[3]);
        A.vs_valid = 1;
    }
    do_plot(0);
    if ((C.svg || C.svg_one_path || C.snapshot) && run_cli_actions()) {
        DestroyWindow(A.wnd);
    } else if (C.hover || C.select) {
        run_cli_actions();
    }

#define ACC(f, k, c) (acc[na].fVirt = (BYTE)(FVIRTKEY | (f)), acc[na].key = (WORD)(k), acc[na].cmd = (WORD)(c), na++)
    ACC(0, VK_F5, IDM_PLOT);
    ACC(FCONTROL, 'S', IDM_SAVE_ALL);
    ACC(FCONTROL | FSHIFT, 'S', IDM_SAVE_ONE);
    ACC(FCONTROL, '0', IDM_RESET);
    ACC(FCONTROL, VK_NUMPAD0, IDM_RESET);
    ACC(0, VK_F1, IDM_HELP);
    ACC(FCONTROL, 'O', IDM_OPEN);
    ACC(FCONTROL | FSHIFT, 'O', IDM_SAVE_TXT);
    ACC(FCONTROL, 'E', IDM_EXPORT_PNG);
    ACC(FCONTROL | FSHIFT, 'C', IDM_COPY_IMG);
    ACC(FALT, VK_LEFT, IDM_VIEW_BACK);
    ACC(FALT, VK_RIGHT, IDM_VIEW_FWD);
#undef ACC
    A.accel = CreateAcceleratorTableW(acc, na);

    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (A.accel && TranslateAcceleratorW(A.wnd, A.accel, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (A.accel) DestroyAcceleratorTable(A.accel);
    scene_free(&A.scene);
    cv_free(&A.cv);
    log_close();
    return (int)m.wParam;
}
