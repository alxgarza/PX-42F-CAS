/* The graph's analysis: roots, extremes, the integral and the slope of a
 * function f(x), given as a callback. Plain C, no screen: tests/test_calc.c
 * checks it on the Mac. */
#ifndef CALC_H
#define CALC_H

#include <stdbool.h>

typedef double (*calc_fn)(double x, void *ctx);

/* A root of f between a and b, where f(a) and f(b) have opposite signs
 * (Brent's method). NAN if f changes sign there by jumping, not through 0:
 * an asymptote (1/x at 0). */
double calc_root(calc_fn f, void *ctx, double a, double b);

/* The x of f's lowest value between a and c, b between them with f(b) at
 * most f(a) and f(c) (golden section search). */
double calc_min(calc_fn f, void *ctx, double a, double b, double c);

/* The integral from a to b (adaptive Gauss-Kronrod 7-15). *status: */
#define CALC_OK    0 /* to about 10 digits */
#define CALC_ROUGH 1 /* the error estimate didn't get small: a value, roughly */
#define CALC_NONE  2 /* no value: f isn't finite in between, or it diverges */
double calc_integral(calc_fn f, void *ctx, double a, double b, int *status);

/* f'(x), from differences either side (Richardson's), the step made smaller
 * till two answers agree: NAN where f has no value near x. */
double calc_slope(calc_fn f, void *ctx, double x);

/* A range from a to b (a < b) is looked at in this many steps, then each
 * find refined: two roots or peaks closer than a step count as one. */
#define CALC_STEPS 256

/* The roots from a to b, left to right, at most max: how many. A sign
 * change that's an asymptote isn't one. */
int calc_roots(calc_fn f, void *ctx, double a, double b, double *roots, int max);

/* The lowest points from a to b (the highest if `highest`), left to right,
 * at most max: how many -- several if they tie (sin(x)'s peaks); an end, or
 * where the curve begins (sqrt(x)'s 0), if it's there. 0 if the curve isn't
 * finite where it would be (a pole's). x within 1E-7 of the range from 0
 * is 0: an extreme is found to about 8 digits. */
int calc_extremes(calc_fn f, void *ctx, double a, double b, bool highest, double *xs, int max);

#endif
