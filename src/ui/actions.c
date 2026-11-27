#include "ui/ui.h"

/* ===================== стили ===================== */

GraphStyle default_style(int k)
{
    GraphStyle st;
    st.color = palette_color(k);
    st.width = 2.0f;
    st.visible = 1;
    return st;
}

static void ensure_styles(int n)
{
    if (n > MAX_STYLES) n = MAX_STYLES;
    while (A.nstyles < n) {
        A.styles[A.nstyles] = default_style(A.nstyles);
        A.nstyles++;
    }
}

/* ===================== построение ===================== */

void do_plot(int from_user)
{
    int i, nerr;
    char *text;
    ExprDoc doc;
    double t0 = now_ms();
    text = editor_text_utf8();
    if (!text) {
        log_msg(LOG_ERROR, LC_SYS, "Недостаточно памяти для чтения ввода");
        return;
    }
    nerr = expr_doc_parse(text, &doc);
    free(text);
    log_msg(LOG_INFO, LC_INPUT, "Построение: строк %d, ошибок ввода %d, разбор %.2f мс", doc.count, nerr, now_ms() - t0);
    for (i = 0; i < doc.count; i++) {
        const ExprLine *L = &doc.lines[i];
        if (L->has_error) log_msg(LOG_ERROR, LC_INPUT, "Строка %d «%s»: %s", i + 1, L->text ? L->text : "", L->err.msg);
    }
    if (scene_set_doc(&A.scene, &doc) < 0) log_msg(LOG_ERROR, LC_CALC, "Недостаточно памяти для графиков документа");
    ensure_styles(A.scene.ng);
    for (i = 0; i < A.scene.ng && i < MAX_STYLES; i++) A.scene.g[i].style = A.styles[i];
    if (A.selected >= A.scene.ng) A.selected = A.scene.ng - 1;
    if (A.selected < 0 && A.scene.ng > 0) A.selected = 0;
    A.ro.selected = A.selected;
    A.ro.hover = 0;
    A.text_dirty = 0;
    compute_now();
    update_graph_list();
    sync_width_combo();
    update_points_list();
    update_messages();
    update_status_calc();
    editor_highlight(); /* цвета и волнистое подчёркивание ошибок */
    if (from_user && nerr) editor_select_error();
    request_redraw();
    if (A.scene.ng == 0 && nerr == 0)
        set_status(0, L"Нет функций для построения");
    else if (nerr)
        set_status(0, L"Ошибок ввода: %d — подчёркнуты в поле ввода, подробности в «Сообщениях»", nerr);
    else
        set_status(0, L"Построено графиков: %d", A.scene.ng);
}

/* ===================== диалоги файлов ===================== */

static int ask_path(wchar_t *path, const wchar_t *defname, const wchar_t *filter, const wchar_t *ext, const wchar_t *title,
                    int save)
{
    OPENFILENAMEW of;
    memset(&of, 0, sizeof of);
    wcsncpy(path, defname, MAX_PATH - 1);
    path[MAX_PATH - 1] = 0;
    of.lStructSize = sizeof of;
    of.hwndOwner = A.wnd;
    of.lpstrFilter = filter;
    of.lpstrFile = path;
    of.nMaxFile = MAX_PATH;
    of.lpstrDefExt = ext;
    of.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    of.lpstrTitle = title;
    if (!(save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of))) {
        DWORD e = CommDlgExtendedError();
        if (e) log_msg(LOG_ERROR, LC_FILE, "Ошибка диалога выбора файла (код %lu)", e);
        return 0;
    }
    return 1;
}

static void file_error(const wchar_t *what, const wchar_t *path)
{
    wchar_t msg[MAX_PATH + 200];
    char *u = w2u(path), *uw = w2u(what);
    log_msg(LOG_ERROR, LC_FILE, "%s «%s»", uw ? uw : "?", u ? u : "?");
    free(u);
    free(uw);
    swprintf(msg, MAX_PATH + 200, L"%ls:\n%ls", what, path);
    MessageBoxW(A.wnd, msg, APP_TITLE, MB_ICONERROR);
}

void add_recent(const wchar_t *path)
{
    int i, j;
    static wchar_t tmp[MAX_RECENT][MAX_PATH];
    memcpy(tmp, A.recent, sizeof tmp);
    wcsncpy(A.recent[0], path, MAX_PATH - 1);
    A.recent[0][MAX_PATH - 1] = 0;
    for (i = 0, j = 1; i < MAX_RECENT && j < MAX_RECENT; i++)
        if (tmp[i][0] && _wcsicmp(tmp[i], path) != 0) wcscpy(A.recent[j++], tmp[i]);
    for (; j < MAX_RECENT; j++) A.recent[j][0] = 0;
    rebuild_recent_menu();
}

void open_text_file(const wchar_t *path)
{
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        file_error(L"Файл не найден", path);
        return;
    }
    load_input_file(path);
    wcsncpy(A.cur_file, path, MAX_PATH - 1);
    add_recent(path);
    {
        const wchar_t *name = wcsrchr(path, L'\\');
        wchar_t title[MAX_PATH + 64];
        swprintf(title, MAX_PATH + 64, L"%ls — %ls", name ? name + 1 : path, APP_TITLE);
        SetWindowTextW(A.wnd, title);
    }
    do_plot(0);
}

void cmd_open(void)
{
    wchar_t path[MAX_PATH];
    if (ask_path(path, L"", L"Набор функций (*.txt)\0*.txt\0Все файлы (*.*)\0*.*\0", L"txt", L"Открыть набор функций", 0))
        open_text_file(path);
}

void cmd_save_text(void)
{
    wchar_t path[MAX_PATH];
    char *u;
    FILE *f;
    if (!ask_path(path, A.cur_file[0] ? A.cur_file : L"функции.txt", L"Набор функций (*.txt)\0*.txt\0", L"txt",
                  L"Сохранить набор функций", 1))
        return;
    u = editor_text_utf8();
    f = _wfopen(path, L"wb");
    if (!u || !f || fwrite(u, 1, strlen(u), f) != strlen(u)) {
        if (f) fclose(f);
        free(u);
        file_error(L"Не удалось сохранить файл", path);
        return;
    }
    fclose(f);
    free(u);
    wcsncpy(A.cur_file, path, MAX_PATH - 1);
    add_recent(path);
    set_status(0, L"Сохранено: %ls", path);
}

/* ===================== экспорт ===================== */

void save_svg(int only)
{
    wchar_t path[MAX_PATH], def[64];
    char err[300], *up;
    if (A.dirty) compute_now();
    if (!A.scene.computed || A.scene.ng == 0) {
        MessageBoxW(A.wnd, L"Нет построенных графиков. Введите функции в поле слева.", APP_TITLE, MB_ICONINFORMATION);
        return;
    }
    if (only >= 0)
        swprintf(def, 64, L"график_%d.svg", only + 1);
    else
        wcscpy(def, L"графики.svg");
    if (!ask_path(path, def, L"Векторное изображение SVG (*.svg)\0*.svg\0Все файлы (*.*)\0*.*\0", L"svg", L"Сохранить в SVG", 1))
        return;
    up = w2u(path);
    if (svg_export(&A.scene, only, A.s, path, err, sizeof err) != 0) {
        wchar_t w[400], msg[700];
        log_msg(LOG_ERROR, LC_FILE, "Сохранение SVG «%s»: %s", up ? up : "?", err);
        u2w(err, w, 400);
        swprintf(msg, 700, L"Не удалось сохранить файл:\n%ls\n\n%ls", path, w);
        MessageBoxW(A.wnd, msg, APP_TITLE, MB_ICONERROR);
    } else {
        if (only >= 0)
            log_msg(LOG_INFO, LC_FILE, "Сохранён график %d в «%s» (цвет #%06X, толщина %g)", only + 1, up ? up : "?",
                    A.scene.g[only].style.color, (double)A.scene.g[only].style.width);
        else
            log_msg(LOG_INFO, LC_FILE, "Сохранены графики в «%s»", up ? up : "?");
        set_status(0, L"Сохранено: %ls", path);
    }
    free(up);
}

/* кадр холста без подсказки и рамки фокуса */
static int render_clean_frame(void)
{
    int hov = A.ro.hover, foc = A.ro.focus_ring;
    if (!A.bits || A.bw <= 0) return 0;
    A.ro.hover = 0;
    A.ro.focus_ring = 0;
    render_scene(&A.cv, A.mdc, &A.scene, &A.ro);
    GdiFlush();
    A.ro.hover = hov;
    A.ro.focus_ring = foc;
    return 1;
}

void cmd_export_png(void)
{
    wchar_t path[MAX_PATH];
    if (!ask_path(path, L"графики.png", L"Изображение PNG (*.png)\0*.png\0", L"png", L"Экспорт изображения", 1)) return;
    if (!render_clean_frame() || !png_write_rgb(path, A.bits, A.bw, A.bh)) {
        file_error(L"Не удалось сохранить изображение", path);
    } else {
        char *u = w2u(path);
        log_msg(LOG_INFO, LC_FILE, "Изображение %dx%d сохранено в «%s»", A.bw, A.bh, u ? u : "?");
        free(u);
        set_status(0, L"Сохранено: %ls", path);
    }
    request_redraw();
}

void cmd_copy_image(void)
{
    size_t bytes;
    HGLOBAL hg;
    BITMAPINFOHEADER *bh;
    if (!render_clean_frame()) return;
    bytes = sizeof(BITMAPINFOHEADER) + (size_t)A.bw * A.bh * 4;
    hg = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hg) return;
    bh = (BITMAPINFOHEADER *)GlobalLock(hg);
    memset(bh, 0, sizeof *bh);
    bh->biSize = sizeof *bh;
    bh->biWidth = A.bw;
    bh->biHeight = A.bh; /* CF_DIB — строки снизу вверх */
    bh->biPlanes = 1;
    bh->biBitCount = 32;
    bh->biCompression = BI_RGB;
    {
        uint32_t *dst = (uint32_t *)(bh + 1);
        int y;
        for (y = 0; y < A.bh; y++) memcpy(dst + (size_t)(A.bh - 1 - y) * A.bw, A.bits + (size_t)y * A.bw, (size_t)A.bw * 4);
    }
    GlobalUnlock(hg);
    if (OpenClipboard(A.wnd)) {
        EmptyClipboard();
        if (!SetClipboardData(CF_DIB, hg)) GlobalFree(hg);
        CloseClipboard();
        set_status(0, L"Изображение %d×%d скопировано в буфер обмена", A.bw, A.bh);
    } else {
        GlobalFree(hg);
    }
    request_redraw();
}

/* ===================== стиль выбранного графика ===================== */

void set_color(uint32_t c)
{
    if (A.selected < 0 || A.selected >= A.scene.ng) return;
    A.scene.g[A.selected].style.color = c;
    if (A.selected < MAX_STYLES) A.styles[A.selected].color = c;
    refresh_graph_row(A.selected);
    InvalidateRect(A.b_color, NULL, FALSE);
    InvalidateRect(A.gutter, NULL, FALSE);
    request_redraw();
}

void choose_color(void)
{
    static COLORREF custom[16];
    CHOOSECOLORW cc;
    uint32_t c;
    int i;
    if (A.selected < 0 || A.selected >= A.scene.ng) return;
    for (i = 0; i < 16; i++) {
        uint32_t p = palette_swatch(i % 12);
        if (!custom[i]) custom[i] = RGB((p >> 16) & 255, (p >> 8) & 255, p & 255);
    }
    c = A.scene.g[A.selected].style.color;
    memset(&cc, 0, sizeof cc);
    cc.lStructSize = sizeof cc;
    cc.hwndOwner = A.wnd;
    cc.rgbResult = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
    cc.lpCustColors = custom;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!ChooseColorW(&cc)) return;
    set_color(rgb_of(cc.rgbResult));
}

void step_width(int dir)
{
    static const double widths[] = {0.5, 1, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10};
    int i, best = 3;
    double w, bd = 1e9;
    if (A.selected < 0 || A.selected >= A.scene.ng) return;
    w = A.scene.g[A.selected].style.width;
    for (i = 0; i < 11; i++)
        if (fabs(widths[i] - w) < bd) {
            bd = fabs(widths[i] - w);
            best = i;
        }
    best += dir;
    if (best < 0) best = 0;
    if (best > 10) best = 10;
    A.scene.g[A.selected].style.width = (float)widths[best];
    if (A.selected < MAX_STYLES) A.styles[A.selected].width = (float)widths[best];
    refresh_graph_row(A.selected);
    InvalidateRect(A.wnd, &A.width_rc, FALSE);
    request_redraw();
}

void reset_style(void)
{
    GraphStyle d;
    if (A.selected < 0 || A.selected >= A.scene.ng) return;
    d = default_style(A.selected);
    d.visible = A.scene.g[A.selected].style.visible;
    A.scene.g[A.selected].style = d;
    A.styles[A.selected] = d;
    refresh_graph_row(A.selected);
    sync_width_combo();
    request_redraw();
}
