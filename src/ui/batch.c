#include "ui/ui.h"

/* ===================== пакетный режим (командная строка) =====================
 * grapher.exe [--input файл.txt] [--view x0 x1 y0 y1] [--size W H] [--select N]
 *             [--hover X Y] [--svg файл.svg] [--svg-one N файл.svg] [--snapshot файл.png] [--no-ini]
 *             [--theme light|dark] [--pi]
 * При --svg/--svg-one/--snapshot программа выполняет действия и завершается. */

/* снимок окна (с рамкой DWM, без невидимых полей) */
static int snapshot_window(const wchar_t *path)
{
    RECT wr, fr;
    int w, h, ox = 0, oy = 0, ok = 0, x, y;
    HDC sdc, dc;
    HBITMAP bmp;
    BITMAPINFO bi;
    void *bits = NULL;
    GetWindowRect(A.wnd, &wr);
    fr = wr;
    if (SUCCEEDED(DwmGetWindowAttribute(A.wnd, DWMWA_EXTENDED_FRAME_BOUNDS, &fr, sizeof fr))) {
        ox = fr.left - wr.left;
        oy = fr.top - wr.top;
    }
    w = wr.right - wr.left;
    h = wr.bottom - wr.top;
    sdc = GetDC(NULL);
    dc = CreateCompatibleDC(sdc);
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    bmp = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(dc, bmp);
        if (PrintWindow(A.wnd, dc, 2 /* PW_RENDERFULLCONTENT */)) {
            int cw = fr.right - fr.left, ch = fr.bottom - fr.top;
            uint32_t *crop = (uint32_t *)malloc(sizeof(uint32_t) * (size_t)cw * (size_t)ch);
            GdiFlush();
            if (crop) {
                for (y = 0; y < ch; y++)
                    for (x = 0; x < cw; x++) crop[(size_t)y * cw + x] = ((uint32_t *)bits)[(size_t)(y + oy) * w + x + ox] & 0xFFFFFF;
                ok = png_write_rgb(path, crop, cw, ch);
                free(crop);
            }
        }
        SelectObject(dc, old);
        DeleteObject(bmp);
    }
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    return ok;
}

void parse_cli(void)
{
    int argc = 0, i;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return;
    for (i = 1; i < argc; i++) {
        const wchar_t *a = argv[i];
        if (!wcscmp(a, L"--input") && i + 1 < argc) C.input = argv[++i];
        else if (!wcscmp(a, L"--svg") && i + 1 < argc) C.svg = argv[++i];
        else if (!wcscmp(a, L"--svg-one") && i + 2 < argc) {
            C.svg_one = _wtoi(argv[++i]);
            C.svg_one_path = argv[++i];
        } else if (!wcscmp(a, L"--snapshot") && i + 1 < argc) C.snapshot = argv[++i];
        else if (!wcscmp(a, L"--select") && i + 1 < argc) C.select = _wtoi(argv[++i]);
        else if (!wcscmp(a, L"--no-ini")) C.no_ini = 1;
        else if (!wcscmp(a, L"--pi")) C.pi = 1;
        else if (!wcscmp(a, L"--theme") && i + 1 < argc) {
            const wchar_t *t = argv[++i];
            C.theme = !wcscmp(t, L"dark") ? THEME_DARK : (!wcscmp(t, L"light") ? THEME_LIGHT : 0);
        }
        else if (!wcscmp(a, L"--size") && i + 2 < argc) {
            C.w = _wtoi(argv[++i]);
            C.h = _wtoi(argv[++i]);
        } else if (!wcscmp(a, L"--hover") && i + 2 < argc) {
            C.hover = 1;
            C.hx = wcstod(argv[++i], NULL);
            C.hy = wcstod(argv[++i], NULL);
        } else if (!wcscmp(a, L"--view") && i + 4 < argc) {
            int k;
            for (k = 0; k < 4; k++) C.view[k] = wcstod(argv[++i], NULL);
            C.has_view = C.view[1] > C.view[0] && C.view[3] > C.view[2];
        } else {
            char *u = w2u(a);
            log_msg(LOG_WARN, LC_SYS, "Неизвестный параметр командной строки: %s", u ? u : "?");
            free(u);
        }
    }
    /* строки argv указывают в один блок — не освобождаем до выхода */
}

void load_input_file(const wchar_t *path)
{
    FILE *f = _wfopen(path, L"rb");
    long n;
    char *buf;
    if (!f) {
        char *u = w2u(path);
        log_msg(LOG_ERROR, LC_FILE, "Не удалось открыть файл ввода «%s»", u ? u : "?");
        free(u);
        return;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = (char *)malloc((size_t)(n > 0 ? n : 0) + 1);
    if (buf) {
        size_t r = fread(buf, 1, (size_t)(n > 0 ? n : 0), f), i, o = 0;
        char *s = buf;
        wchar_t *w;
        buf[r] = 0;
        if (r >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) s += 3;
        /* \n -> \r\n для поля ввода */
        w = (wchar_t *)malloc(sizeof(wchar_t) * (r + 1) * 2);
        if (w) {
            int len = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
            wchar_t *t = (wchar_t *)malloc(sizeof(wchar_t) * (size_t)(len > 0 ? len : 1));
            if (t) {
                MultiByteToWideChar(CP_UTF8, 0, s, -1, t, len);
                for (i = 0; t[i]; i++) {
                    if (t[i] == L'\n' && (i == 0 || t[i - 1] != L'\r')) w[o++] = L'\r';
                    w[o++] = t[i];
                }
                w[o] = 0;
                editor_set_text(w);
                free(t);
            }
            free(w);
        }
        free(buf);
    }
    fclose(f);
}

/* выполнить действия пакетного режима; возвращает 1, если нужно завершиться */
int run_cli_actions(void)
{
    int quit = 0;
    if (C.select > 0 && C.select <= A.scene.ng) {
        A.selected = C.select - 1;
        update_graph_list();
        sync_width_combo();
    }
    UpdateWindow(A.wnd);
    RedrawWindow(A.canvas, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    update_points_list();
    update_messages();
    update_status_calc();
    if (C.hover) {
        hover_update((int)C.hx, (int)C.hy);
        RedrawWindow(A.canvas, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    }
    RedrawWindow(A.wnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    if (C.svg) {
        char err[300], *u = w2u(C.svg);
        if (svg_export(&A.scene, -1, A.s, C.svg, err, sizeof err) != 0)
            log_msg(LOG_ERROR, LC_FILE, "SVG «%s»: %s", u ? u : "?", err);
        else
            log_msg(LOG_INFO, LC_FILE, "Сохранены графики в «%s»", u ? u : "?");
        free(u);
        quit = 1;
    }
    if (C.svg_one_path) {
        char err[300], *u = w2u(C.svg_one_path);
        if (C.svg_one < 1 || C.svg_one > A.scene.ng)
            log_msg(LOG_ERROR, LC_FILE, "--svg-one: нет графика с номером %d", C.svg_one);
        else if (svg_export(&A.scene, C.svg_one - 1, A.s, C.svg_one_path, err, sizeof err) != 0)
            log_msg(LOG_ERROR, LC_FILE, "SVG «%s»: %s", u ? u : "?", err);
        else
            log_msg(LOG_INFO, LC_FILE, "Сохранён график %d в «%s»", C.svg_one, u ? u : "?");
        free(u);
        quit = 1;
    }
    if (C.snapshot) {
        char *u = w2u(C.snapshot);
        if (!snapshot_window(C.snapshot))
            log_msg(LOG_ERROR, LC_FILE, "Не удалось сохранить снимок окна «%s»", u ? u : "?");
        free(u);
        quit = 1;
    }
    return quit;
}
