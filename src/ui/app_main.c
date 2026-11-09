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

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE prev, PWSTR cmd, int show)
{
    WNDCLASSEXW wc;
    INITCOMMONCONTROLSEX icc;
    MSG m;
    ACCEL acc[6];
    (void)prev;
    (void)cmd;

    SetUnhandledExceptionFilter(crash_filter);
    memset(&A, 0, sizeof A);
    A.hi = hi;
    A.selected = -1;
    A.show_pts = 1;
    log_open(NULL);
    log_msg(LOG_INFO, LC_SYS, "Запуск программы (потоков: %d)", par_threads());
    parse_cli();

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
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"GrapherMain";
    if (!RegisterClassExW(&wc)) {
        log_msg(LOG_ERROR, LC_SYS, "RegisterClassEx: код %lu", GetLastError());
        return 1;
    }
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = canvas_proc;
    wc.hIcon = NULL;
    wc.hIconSm = NULL;
    wc.hCursor = LoadCursor(NULL, IDC_CROSS);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"GrapherCanvas";
    if (!RegisterClassExW(&wc)) {
        log_msg(LOG_ERROR, LC_SYS, "RegisterClassEx (холст): код %lu", GetLastError());
        return 1;
    }
    ini_init();

    A.wnd = CreateWindowExW(0, L"GrapherMain", APP_TITLE, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                            1360, 860, NULL, NULL, hi, NULL);
    if (!A.wnd) {
        log_msg(LOG_ERROR, LC_SYS, "CreateWindowEx: код %lu", GetLastError());
        return 1;
    }
    {
        /* размер окна с учётом DPI */
        RECT r;
        int w = S(C.w > 0 ? C.w : 1360), hgt = S(C.h > 0 ? C.h : 860);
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
    SetWindowTextW(A.edit, L"# Пример: по одной функции или уравнению в строке\r\n"
                           L"y = sin(x)\r\n"
                           L"y = x^2/4 - 2\r\n"
                           L"f(x) = 3exp(-x^2/4)·cos(3x)\r\n"
                           L"x^2 + y^2 = 16");
    if (!C.no_ini) load_settings();
    if (C.input) load_input_file(C.input);
    SendMessageW(A.chk_pts, BM_SETCHECK, A.show_pts ? BST_CHECKED : BST_UNCHECKED, 0);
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

    acc[0].fVirt = FVIRTKEY;
    acc[0].key = VK_F5;
    acc[0].cmd = IDM_PLOT;
    acc[1].fVirt = FVIRTKEY | FCONTROL;
    acc[1].key = 'S';
    acc[1].cmd = IDM_SAVE_ALL;
    acc[2].fVirt = FVIRTKEY | FCONTROL | FSHIFT;
    acc[2].key = 'S';
    acc[2].cmd = IDM_SAVE_ONE;
    acc[3].fVirt = FVIRTKEY | FCONTROL;
    acc[3].key = '0';
    acc[3].cmd = IDM_RESET;
    acc[4].fVirt = FVIRTKEY;
    acc[4].key = VK_F1;
    acc[4].cmd = IDM_HELP;
    acc[5].fVirt = FVIRTKEY | FCONTROL;
    acc[5].key = VK_NUMPAD0;
    acc[5].cmd = IDM_RESET;
    A.accel = CreateAcceleratorTableW(acc, 6);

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
