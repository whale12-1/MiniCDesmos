#include "ui/ui.h"

/* ===================== INI ===================== */

/* Каталог данных: если рядом с exe уже лежит grapher.ini — переносной режим (всё рядом
 * с программой), иначе %APPDATA%\Grapher: из Program Files записать нельзя. */
void ini_init(void)
{
    wchar_t exe_ini[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe_ini, MAX_PATH), r;
    wchar_t *sl;
    HANDLE h;
    A.datadir[0] = 0;
    A.ini[0] = 0;
    if (n > 0 && n < MAX_PATH) {
        sl = wcsrchr(exe_ini, L'\\');
        if (sl) sl[1] = 0;
        if (wcslen(exe_ini) + 12 < MAX_PATH) {
            wcscpy(A.datadir, exe_ini);
            wcscat(exe_ini, L"grapher.ini");
            if (GetFileAttributesW(exe_ini) != INVALID_FILE_ATTRIBUTES) wcscpy(A.ini, exe_ini);
        }
    }
    if (!A.ini[0]) {
        r = GetEnvironmentVariableW(L"APPDATA", A.datadir, MAX_PATH - 32);
        if (r > 0 && r < MAX_PATH - 32) {
            wcscat(A.datadir, L"\\Grapher\\");
            CreateDirectoryW(A.datadir, NULL);
        }
        if (wcslen(A.datadir) + 12 < MAX_PATH) {
            wcscpy(A.ini, A.datadir);
            wcscat(A.ini, L"grapher.ini");
        }
    }
    if (!A.ini[0]) return;
    /* UTF-16 файл, чтобы WritePrivateProfileStringW сохранял любые символы */
    h = CreateFileW(A.ini, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD wr;
        WriteFile(h, "\xFF\xFE", 2, &wr, NULL);
        CloseHandle(h);
    }
}

static double ini_double(const wchar_t *sec, const wchar_t *key, double def)
{
    wchar_t buf[64];
    double v;
    wchar_t *end;
    GetPrivateProfileStringW(sec, key, L"", buf, 64, A.ini);
    if (!buf[0]) return def;
    v = wcstod(buf, &end);
    return (end != buf && isfinite(v)) ? v : def;
}

static void ini_put_double(const wchar_t *sec, const wchar_t *key, double v)
{
    wchar_t buf[64];
    swprintf(buf, 64, L"%.17g", v);
    WritePrivateProfileStringW(sec, key, buf, A.ini);
}

void load_settings(void)
{
    int n, i, total = 0;
    wchar_t key[32], *text, line[EXPR_MAX_LINE];
    if (!A.ini[0]) return;
    n = GetPrivateProfileIntW(L"input", L"lines", -1, A.ini);
    if (n >= 0) {
        text = (wchar_t *)malloc(sizeof(wchar_t) * (size_t)(n + 1) * EXPR_MAX_LINE);
        if (text) {
            text[0] = 0;
            for (i = 0; i < n; i++) {
                swprintf(key, 32, L"line%d", i);
                GetPrivateProfileStringW(L"input", key, L"", line, EXPR_MAX_LINE, A.ini);
                wcscat(text + total, line);
                total += (int)wcslen(line);
                if (i + 1 < n) {
                    wcscat(text + total, L"\r\n");
                    total += 2;
                }
            }
            A.loaded_text = text; /* окна ещё нет — текст попадёт в редактор при запуске */
        }
    }
    n = GetPrivateProfileIntW(L"styles", L"count", 0, A.ini);
    if (n > MAX_STYLES) n = MAX_STYLES;
    for (i = 0; i < n; i++) {
        wchar_t buf[32];
        GraphStyle st = default_style(i);
        swprintf(key, 32, L"color%d", i);
        GetPrivateProfileStringW(L"styles", key, L"", buf, 32, A.ini);
        if (buf[0] == L'#') st.color = (uint32_t)wcstoul(buf + 1, NULL, 16) & 0xFFFFFF;
        swprintf(key, 32, L"width%d", i);
        st.width = (float)ini_double(L"styles", key, 2.0);
        if (!(st.width >= 0.25f && st.width <= 20.0f)) st.width = 2.0f;
        swprintf(key, 32, L"visible%d", i);
        st.visible = GetPrivateProfileIntW(L"styles", key, 1, A.ini) != 0;
        A.styles[i] = st;
    }
    if (n > A.nstyles) A.nstyles = n;
    if (GetPrivateProfileIntW(L"view", L"valid", 0, A.ini)) {
        A.vs.cx = ini_double(L"view", L"cx", 0);
        A.vs.cy = ini_double(L"view", L"cy", 0);
        A.vs.ux = ini_double(L"view", L"ux", 0.025);
        A.vs.uy = ini_double(L"view", L"uy", 0.025);
        if (A.vs.ux > 0 && A.vs.uy > 0) {
            vs_clamp(&A.vs);
            A.vs_valid = 1;
        }
    }
    A.show_pts = GetPrivateProfileIntW(L"options", L"show_points", 1, A.ini) != 0;
    A.curve_labels = GetPrivateProfileIntW(L"options", L"curve_labels", 1, A.ini) != 0;
    A.extrema = GetPrivateProfileIntW(L"options", L"extrema", 1, A.ini) != 0;
    A.pi_ticks = GetPrivateProfileIntW(L"options", L"pi_ticks", 0, A.ini) != 0;
    A.autoplot = GetPrivateProfileIntW(L"options", L"autoplot", 1, A.ini) != 0;
    A.theme_mode = GetPrivateProfileIntW(L"options", L"theme", THEME_SYSTEM, A.ini);
    if (A.theme_mode < THEME_SYSTEM || A.theme_mode > THEME_DARK) A.theme_mode = THEME_SYSTEM;
    A.panel_w = GetPrivateProfileIntW(L"options", L"panel_width", 440, A.ini);
    for (i = 0; i < MAX_RECENT; i++) {
        swprintf(key, 32, L"file%d", i);
        GetPrivateProfileStringW(L"recent", key, L"", A.recent[i], MAX_PATH, A.ini);
    }
}

void save_settings(void)
{
    int i, n = 0;
    wchar_t *wt = NULL, *p, key[32], buf[EXPR_MAX_LINE + 4];
    char *u;
    if (!A.ini[0]) return;
    WritePrivateProfileStringW(L"input", NULL, NULL, A.ini); /* очистить секцию */
    u = editor_text_utf8(); /* строки через '\n' */
    if (u) {
        int wl = MultiByteToWideChar(CP_UTF8, 0, u, -1, NULL, 0);
        wt = (wchar_t *)malloc(sizeof(wchar_t) * (size_t)(wl > 0 ? wl : 1));
        if (wt) MultiByteToWideChar(CP_UTF8, 0, u, -1, wt, wl);
        free(u);
    }
    if (wt) {
        p = wt;
        for (;;) {
            wchar_t *e = wcschr(p, L'\n');
            size_t L = e ? (size_t)(e - p) : wcslen(p);
            if (L > EXPR_MAX_LINE) L = EXPR_MAX_LINE;
            buf[0] = L'"';
            wmemcpy(buf + 1, p, L);
            buf[L + 1] = L'"';
            buf[L + 2] = 0;
            swprintf(key, 32, L"line%d", n++);
            WritePrivateProfileStringW(L"input", key, buf, A.ini);
            if (!e) break;
            p = e + 1;
        }
        free(wt);
    }
    swprintf(buf, 32, L"%d", n);
    WritePrivateProfileStringW(L"input", L"lines", buf, A.ini);
    swprintf(buf, 32, L"%d", A.nstyles);
    WritePrivateProfileStringW(L"styles", L"count", buf, A.ini);
    for (i = 0; i < A.nstyles; i++) {
        swprintf(key, 32, L"color%d", i);
        swprintf(buf, 32, L"#%06X", A.styles[i].color);
        WritePrivateProfileStringW(L"styles", key, buf, A.ini);
        swprintf(key, 32, L"width%d", i);
        ini_put_double(L"styles", key, A.styles[i].width);
        swprintf(key, 32, L"visible%d", i);
        WritePrivateProfileStringW(L"styles", key, A.styles[i].visible ? L"1" : L"0", A.ini);
    }
    if (A.vs_valid) {
        WritePrivateProfileStringW(L"view", L"valid", L"1", A.ini);
        ini_put_double(L"view", L"cx", A.vs.cx);
        ini_put_double(L"view", L"cy", A.vs.cy);
        ini_put_double(L"view", L"ux", A.vs.ux);
        ini_put_double(L"view", L"uy", A.vs.uy);
    }
    WritePrivateProfileStringW(L"options", L"show_points", A.show_pts ? L"1" : L"0", A.ini);
    WritePrivateProfileStringW(L"options", L"curve_labels", A.curve_labels ? L"1" : L"0", A.ini);
    WritePrivateProfileStringW(L"options", L"extrema", A.extrema ? L"1" : L"0", A.ini);
    WritePrivateProfileStringW(L"options", L"pi_ticks", A.pi_ticks ? L"1" : L"0", A.ini);
    WritePrivateProfileStringW(L"options", L"autoplot", A.autoplot ? L"1" : L"0", A.ini);
    swprintf(buf, 32, L"%d", A.theme_mode);
    WritePrivateProfileStringW(L"options", L"theme", buf, A.ini);
    swprintf(buf, 32, L"%d", A.panel_w);
    WritePrivateProfileStringW(L"options", L"panel_width", buf, A.ini);
    for (i = 0; i < MAX_RECENT; i++) {
        swprintf(key, 32, L"file%d", i);
        WritePrivateProfileStringW(L"recent", key, A.recent[i][0] ? A.recent[i] : NULL, A.ini);
    }
}
