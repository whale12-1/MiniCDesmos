/* log.h — журнал ошибок и событий (UTF-8, потокобезопасный). */
#ifndef LOG_H
#define LOG_H

#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { LOG_INFO = 0, LOG_WARN, LOG_ERROR } LogLevel;
typedef enum { LC_SYS = 0, LC_INPUT, LC_CALC, LC_RENDER, LC_FILE } LogCat;

/* Открывает журнал (дописывание). path == NULL — grapher.log рядом с exe,
 * при недоступности — %LOCALAPPDATA%\Grapher\grapher.log. */
int log_open(const wchar_t *path);
void log_close(void);
void log_msg(LogLevel lv, LogCat cat, const char *fmt, ...);
const wchar_t *log_path(void);
/* счётчики записей с начала сеанса */
int log_count(LogLevel lv);

#ifdef __cplusplus
}
#endif
#endif
