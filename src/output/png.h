#ifndef PNG_H
#define PNG_H

#include <stdint.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

int png_write_rgb(const wchar_t *path, const uint32_t *px, int w, int h);

#ifdef __cplusplus
}
#endif

#endif /* PNG_H */
