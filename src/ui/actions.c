#include "ui/ui.h"

/* ===================== стили и шрифты ===================== */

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
    int len = GetWindowTextLengthW(A.edit), i, nerr, first_err = -1;
    wchar_t *wt = (wchar_t *)malloc(sizeof(wchar_t) * (size_t)(len + 1));
    char *text;
    ExprDoc doc;
    double t0 = now_ms();
    if (!wt) {
        log_msg(LOG_ERROR, LC_SYS, "Недостаточно памяти для чтения ввода");
        return;
    }
    GetWindowTextW(A.edit, wt, len + 1);
    text = w2u(wt);
    free(wt);
    if (!text) {
        log_msg(LOG_ERROR, LC_SYS, "Недостаточно памяти для чтения ввода");
        return;
    }
    nerr = expr_doc_parse(text, &doc);
    log_msg(LOG_INFO, LC_INPUT, "Построение: строк %d, ошибок ввода %d, разбор %.2f мс", doc.count, nerr, now_ms() - t0);
    for (i = 0; i < doc.count; i++) {
        const ExprLine *L = &doc.lines[i];
        if (L->has_error) {
            log_msg(LOG_ERROR, LC_INPUT, "Строка %d «%s»: %s", i + 1, L->text ? L->text : "", L->err.msg);
            if (first_err < 0) first_err = i;
        }
    }
    /* выделить ошибочный фрагмент в поле ввода */
    if (first_err >= 0 && from_user) {
        const ExprLine *L = &doc.lines[first_err];
        int a = u8_to_u16_len(text, L->src_off + L->err.pos);
        int b = L->err.len > 0 ? u8_to_u16_len(text, L->src_off + L->err.pos + L->err.len) : u8_to_u16_len(text, L->src_off + L->src_len);
        SendMessageW(A.edit, EM_SETSEL, (WPARAM)a, (LPARAM)b);
        SendMessageW(A.edit, EM_SCROLLCARET, 0, 0);
    }
    free(text);
    scene_set_doc(&A.scene, &doc);
    ensure_styles(A.scene.ng);
    for (i = 0; i < A.scene.ng && i < MAX_STYLES; i++) A.scene.g[i].style = A.styles[i];
    if (A.selected >= A.scene.ng) A.selected = A.scene.ng - 1;
    if (A.selected < 0 && A.scene.ng > 0) A.selected = 0;
    A.ro.selected = A.selected;
    A.ro.hover = 0;
    compute_now();
    update_graph_list();
    sync_width_combo();
    update_points_list();
    update_messages();
    update_status_calc();
    request_redraw();
    if (A.scene.ng == 0 && nerr == 0)
        set_status(0, L"Нет функций для построения");
    else if (nerr)
        set_status(0, L"Ошибок ввода: %d (подробности в «Сообщениях»)", nerr);
    else
        set_status(0, L"Построено графиков: %d", A.scene.ng);
}

/* ===================== сохранение ===================== */

static int ask_save_path(wchar_t *path, const wchar_t *defname)
{
    OPENFILENAMEW of;
    memset(&of, 0, sizeof of);
    wcsncpy(path, defname, MAX_PATH - 1);
    of.lStructSize = sizeof of;
    of.hwndOwner = A.wnd;
    of.lpstrFilter = L"Векторное изображение SVG (*.svg)\0*.svg\0Все файлы (*.*)\0*.*\0";
    of.lpstrFile = path;
    of.nMaxFile = MAX_PATH;
    of.lpstrDefExt = L"svg";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    of.lpstrTitle = L"Сохранить в SVG";
    if (!GetSaveFileNameW(&of)) {
        DWORD e = CommDlgExtendedError();
        if (e) log_msg(LOG_ERROR, LC_FILE, "Ошибка диалога сохранения (код %lu)", e);
        return 0;
    }
    return 1;
}

void save_svg(int only)
{
    wchar_t path[MAX_PATH], def[64];
    char err[300], *up;
    if (A.dirty) compute_now();
    if (!A.scene.computed || A.scene.ng == 0) {
        MessageBoxW(A.wnd, L"Нет построенных графиков. Введите функции и нажмите «Построить».", APP_TITLE, MB_ICONINFORMATION);
        return;
    }
    if (only >= 0)
        swprintf(def, 64, L"график_%d.svg", only + 1);
    else
        wcscpy(def, L"графики.svg");
    if (!ask_save_path(path, def)) return;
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

/* ===================== стиль выбранного графика ===================== */

void choose_color(void)
{
    static COLORREF custom[16];
    CHOOSECOLORW cc;
    uint32_t c;
    int i;
    if (A.selected < 0 || A.selected >= A.scene.ng) return;
    for (i = 0; i < 16; i++) {
        uint32_t p = palette_color(i);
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
    c = ((uint32_t)GetRValue(cc.rgbResult) << 16) | ((uint32_t)GetGValue(cc.rgbResult) << 8) | GetBValue(cc.rgbResult);
    A.scene.g[A.selected].style.color = c;
    A.styles[A.selected].color = c;
    refresh_graph_row(A.selected);
    request_redraw();
}

void set_width_from_combo(void)
{
    wchar_t buf[32];
    int sel = (int)SendMessageW(A.cb_width, CB_GETCURSEL, 0, 0);
    double w;
    if (sel < 0 || A.selected < 0 || A.selected >= A.scene.ng) return;
    SendMessageW(A.cb_width, CB_GETLBTEXT, (WPARAM)sel, (LPARAM)buf);
    w = wcstod(buf, NULL);
    if (!(w > 0)) return;
    A.scene.g[A.selected].style.width = (float)w;
    A.styles[A.selected].width = (float)w;
    refresh_graph_row(A.selected);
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
