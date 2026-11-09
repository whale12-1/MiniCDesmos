#ifndef PNG_H
#define PNG_H

#include <stdint.h>
#include <wchar.h>

int png_write_rgb(const wchar_t *path, const uint32_t *px, int w, int h);

#endif /* PNG_H */
