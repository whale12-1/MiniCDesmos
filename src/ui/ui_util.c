#include "ui/ui.h"

/* ===================== утилиты ===================== */

int S(double v) { return (int)floor(v * A.s + 0.5); }

char *w2u(const wchar_t *w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = (char *)malloc(n > 0 ? (size_t)n : 1);
    if (!s) return NULL;
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    else
        s[0] = 0;
    return s;
}

void u2w(const char *s, wchar_t *w, int cap)
{
    if (MultiByteToWideChar(CP_UTF8, 0, s ? s : "", -1, w, cap) <= 0 && cap > 0) w[0] = 0;
}

/* число символов UTF-16 в первых nbytes байтах UTF-8 */
int u8_to_u16_len(const char *s, int nbytes)
{
    if (nbytes <= 0) return 0;
    return MultiByteToWideChar(CP_UTF8, 0, s, nbytes, NULL, 0);
}

UINT get_dpi(HWND h)
{
    typedef UINT(WINAPI * PFN)(HWND);
    static PFN fn = NULL;
    static int tried = 0;
    if (!tried) {
        HMODULE u = GetModuleHandleW(L"user32.dll");
        tried = 1;
        if (u) fn = (PFN)(void *)GetProcAddress(u, "GetDpiForWindow");
    }
    if (fn && h) {
        UINT d = fn(h);
        if (d) return d;
    }
    {
        HDC dc = GetDC(NULL);
        UINT d = (UINT)GetDeviceCaps(dc, LOGPIXELSX);
        ReleaseDC(NULL, dc);
        return d ? d : 96;
    }
}

void set_status(int part, const wchar_t *fmt, ...)
{
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(buf, 511, fmt, ap);
    va_end(ap);
    buf[511] = 0;
    if (part < 0 || part > 3) return;
    wcsncpy(A.status_txt[part], buf, 255);
    A.status_txt[part][255] = 0;
    if (A.status) InvalidateRect(A.status, NULL, FALSE);
}

const wchar_t *axis_name(int axis) { return axis == AXIS_OX ? L"Ox" : (axis == AXIS_OY ? L"Oy" : L"Ox, Oy"); }

const wchar_t *kind_name(int k)
{
    switch (k) {
    case RK_CROSS: return L"пересечение";
    case RK_TOUCH: return L"касание";
    case RK_EXACT: return L"точно";
    case RK_EDGE: return L"край ООФ";
    case RK_SEGMENT: return L"совпадение";
    default: return L"";
    }
}
