/* log.c — журнал: одна строка на событие, время с миллисекундами,
 * уровень и категория (ввод / вычисление / отрисовка / файл / система). */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "platform/log.h"

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>

static FILE *g_f = NULL;
static CRITICAL_SECTION g_cs;
static int g_cs_init = 0;
static wchar_t g_path[MAX_PATH * 2];
static int g_counts[3];

static const char *const lv_names[] = {"ИНФО", "ПРЕДУПР", "ОШИБКА"};
static const char *const cat_names[] = {"система", "ввод", "вычисление", "отрисовка", "файл"};

#define LOG_MAX_BYTES (1L << 20) /* больше 1 МБ — журнал переименовывается в grapher.log.1 */

static int try_open(const wchar_t *p)
{
    FILE *f;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(p, GetFileExInfoStandard, &fa) && (fa.nFileSizeHigh || fa.nFileSizeLow > LOG_MAX_BYTES)) {
        wchar_t old[MAX_PATH * 2 + 4];
        _snwprintf(old, sizeof old / sizeof old[0] - 1, L"%ls.1", p);
        old[sizeof old / sizeof old[0] - 1] = 0;
        MoveFileExW(p, old, MOVEFILE_REPLACE_EXISTING); /* ротация: хранится один предыдущий журнал */
    }
    f = _wfopen(p, L"ab");
    if (!f) return 0;
    if (ftell(f) == 0) {
        fseek(f, 0, SEEK_END);
        if (ftell(f) == 0) fwrite("\xEF\xBB\xBF", 1, 3, f); /* BOM UTF-8 для Блокнота */
    }
    g_f = f;
    wcsncpy(g_path, p, sizeof g_path / sizeof g_path[0] - 1);
    return 1;
}

int log_open(const wchar_t *path)
{
    wchar_t buf[MAX_PATH * 2];
    if (!g_cs_init) {
        InitializeCriticalSection(&g_cs);
        g_cs_init = 1;
    }
    if (g_f) return 1;
    if (path && try_open(path)) return 1;
    {
        DWORD n = GetModuleFileNameW(NULL, buf, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            wchar_t *slash = wcsrchr(buf, L'\\');
            if (slash) {
                slash[1] = 0;
                wcscat(buf, L"grapher.log");
                if (try_open(buf)) return 1;
            }
        }
    }
    {
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
        if (n > 0 && n < MAX_PATH - 32) {
            wcscat(buf, L"\\Grapher");
            CreateDirectoryW(buf, NULL);
            wcscat(buf, L"\\grapher.log");
            if (try_open(buf)) return 1;
        }
    }
    return 0;
}

void log_close(void)
{
    if (g_cs_init) EnterCriticalSection(&g_cs);
    if (g_f) {
        fclose(g_f);
        g_f = NULL;
    }
    if (g_cs_init) LeaveCriticalSection(&g_cs);
}

const wchar_t *log_path(void) { return g_path; }
int log_count(LogLevel lv) { return (lv >= 0 && lv <= 2) ? g_counts[lv] : 0; }

void log_msg(LogLevel lv, LogCat cat, const char *fmt, ...)
{
    char msg[2048];
    SYSTEMTIME st;
    va_list ap;
    if (lv < 0 || lv > 2) lv = LOG_INFO;
    if (cat < 0 || cat > 4) cat = LC_SYS;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    GetLocalTime(&st);
    if (!g_cs_init) {
        InitializeCriticalSection(&g_cs);
        g_cs_init = 1;
    }
    EnterCriticalSection(&g_cs);
    g_counts[lv]++;
    if (g_f) {
        fprintf(g_f, "%04u-%02u-%02u %02u:%02u:%02u.%03u [%s] [%s] %s\r\n", st.wYear, st.wMonth, st.wDay, st.wHour,
                st.wMinute, st.wSecond, st.wMilliseconds, lv_names[lv], cat_names[cat], msg);
        fflush(g_f);
    }
    LeaveCriticalSection(&g_cs);
}
