#include "ui/ui.h"

/* ===================== INI ===================== */

void ini_init(void)
{
    DWORD n = GetModuleFileNameW(NULL, A.ini, MAX_PATH);
    wchar_t *sl;
    HANDLE h;
    if (n == 0 || n >= MAX_PATH) {
        A.ini[0] = 0;
        return;
    }
    sl = wcsrchr(A.ini, L'\\');
    if (sl) sl[1] = 0;
    wcscat(A.ini, L"grapher.ini");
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
            SetWindowTextW(A.edit, text);
            free(text);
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
}

void save_settings(void)
{
    int len, i, n = 0;
    wchar_t *wt, *p, key[32], buf[EXPR_MAX_LINE + 4];
    if (!A.ini[0]) return;
    WritePrivateProfileStringW(L"input", NULL, NULL, A.ini); /* очистить секцию */
    len = GetWindowTextLengthW(A.edit);
    wt = (wchar_t *)malloc(sizeof(wchar_t) * (size_t)(len + 1));
    if (wt) {
        GetWindowTextW(A.edit, wt, len + 1);
        p = wt;
        for (;;) {
            wchar_t *e = wcsstr(p, L"\r\n");
            size_t L = e ? (size_t)(e - p) : wcslen(p);
            if (L > EXPR_MAX_LINE) L = EXPR_MAX_LINE;
            buf[0] = L'"';
            wmemcpy(buf + 1, p, L);
            buf[L + 1] = L'"';
            buf[L + 2] = 0;
            swprintf(key, 32, L"line%d", n++);
            WritePrivateProfileStringW(L"input", key, buf, A.ini);
            if (!e) break;
            p = e + 2;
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
}
