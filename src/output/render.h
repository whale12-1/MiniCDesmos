/* render.h — отрисовка сцены в буфер (растеризатор + текст GDI). */
#ifndef RENDER_H
#define RENDER_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "scene/scene.h"
#include "output/raster.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RenderOpts {
    double scale;     /* масштаб DPI (1.0 = 96 dpi) */
    int selected;     /* выделенный график (ordinal) или -1 */
    int show_isects;  /* показывать точки пересечения */
    /* подсказка при наведении */
    int hover;        /* 0 — нет, 1 — точка на кривой, 2 — точка пересечения */
    int hover_graph;
    double hover_sx, hover_sy;  /* экранная точка */
    wchar_t hover_text[512];
    /* прямоугольник масштабирования (ПКМ) */
    int zoom_rect;
    double zr_x0, zr_y0, zr_x1, zr_y1;
    HFONT font;       /* подписи делений */
    HFONT font_bold;  /* подписи осей */
} RenderOpts;

/* Рисует сцену в DIB, выбранный в dc (pixels — его биты). Возвращает 0 или -1. */
int render_scene(Canvas *cv, HDC dc, const Scene *s, const RenderOpts *o);

#ifdef __cplusplus
}
#endif
#endif
