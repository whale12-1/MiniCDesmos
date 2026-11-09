/* svg.h — сохранение графиков в векторный файл SVG. */
#ifndef SVG_H
#define SVG_H

#include <wchar.h>

#include "scene/scene.h"

#ifdef __cplusplus
extern "C" {
#endif

/* only — ordinal единственного сохраняемого графика (с его цветом и толщиной)
 * или -1 — все видимые графики. scale — пикселей устройства на логический
 * пиксель (DPI); размеры SVG задаются в логических пикселях.
 * Возвращает 0; при ошибке -1 и текст ошибки (UTF-8) в err. */
int svg_export(const Scene *s, int only, double scale, const wchar_t *path, char *err, int errcap);

#ifdef __cplusplus
}
#endif
#endif
