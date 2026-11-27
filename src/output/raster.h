/*
 * raster.h — программный растеризатор со сглаживанием для 32-битного буфера.
 * Толстые ломаные рисуются через маску покрытия (max-объединение по сегментам),
 * поэтому стыки не «темнеют», а соединения и концы получаются скруглёнными.
 */
#ifndef RASTER_H
#define RASTER_H

#include <stdint.h>

#include "numeric/numeric.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Canvas {
    uint32_t *px; /* 0x00RRGGBB, строки сверху вниз */
    int w, h, stride;
    uint8_t *mask;
    int *rmin, *rmax;
    int ymin, ymax;
    int mw, mh; /* размер выделенной маски */
} Canvas;

int cv_attach(Canvas *c, uint32_t *px, int w, int h, int stride); /* 0 — ок, -1 — нет памяти */
void cv_free(Canvas *c);

void cv_clear(Canvas *c, uint32_t rgb);
void cv_fill_rect(Canvas *c, int x0, int y0, int x1, int y1, uint32_t rgb, double alpha); /* [x0,x1)×[y0,y1) */
void cv_vline(Canvas *c, int x, int y0, int y1, uint32_t rgb, double alpha);              /* чёткая 1px */
void cv_hline(Canvas *c, int y, int x0, int x1, uint32_t rgb, double alpha);
void cv_polyline(Canvas *c, const Pt *p, int n, double width, uint32_t rgb, double alpha);
void cv_line(Canvas *c, double x0, double y0, double x1, double y1, double width, uint32_t rgb, double alpha);
void cv_disc(Canvas *c, double cx, double cy, double r, uint32_t rgb, double alpha);
void cv_ring(Canvas *c, double cx, double cy, double r, double width, uint32_t rgb, double alpha);
void cv_frame(Canvas *c, int x0, int y0, int x1, int y1, uint32_t rgb, double alpha); /* рамка 1px */
/* скруглённый прямоугольник (заливка / контур толщины width) со сглаживанием по SDF */
void cv_round_rect(Canvas *c, double x0, double y0, double x1, double y1, double r, uint32_t rgb, double alpha);
void cv_round_frame(Canvas *c, double x0, double y0, double x1, double y1, double r, double width, uint32_t rgb,
                    double alpha);
/* мягкая тень вокруг скруглённого прямоугольника (ширина размытия blur) */
void cv_shadow(Canvas *c, double x0, double y0, double x1, double y1, double r, double blur, uint32_t rgb, double alpha);

#ifdef __cplusplus
}
#endif
#endif
