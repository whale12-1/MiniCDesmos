/* par.h — параллельный цикл на пуле потоков Windows. */
#ifndef PAR_H
#define PAR_H

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ParFn)(void *ctx, int index);

/* Вызывает fn(ctx, i) для i = 0..n-1 параллельно; возвращает после завершения всех. */
void par_for(int n, ParFn fn, void *ctx);
int par_threads(void);

/* монотонное время в миллисекундах (высокое разрешение) */
double now_ms(void);

#ifdef __cplusplus
}
#endif
#endif
