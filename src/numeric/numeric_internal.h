#ifndef NUMERIC_INTERNAL_H
#define NUMERIC_INTERNAL_H

#include "numeric/numeric.h"

/* ---- roots.c ---- */
double find_edge(Evaluator *ev, int var, double other, double tf, double vf, double tn, double *vout, long *evals);

#endif /* NUMERIC_INTERNAL_H */
