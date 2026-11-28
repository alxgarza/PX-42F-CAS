/* The graph's analysis on equations as people type them: roots, minimums,
 * integrals and slopes against their known values, and the cases with
 * none (an asymptote isn't a root, 1/x across 0 has no integral). */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "calc.h"
#include "expr.h"

static int failed;

static double eval(double x, void *ctx) {
    return expr_eval(ctx, x, false);
}

static expr_t *compile(const char *s) {
    static expr_t e;
    int at;
    if (expr_compile(&e, s, &at) != EXPR_OK) {
        printf("FAIL \"%s\" doesn't compile\n", s);
        failed = 1;
    }
    return &e;
}

static void near(const char *what, const char *s, double got, double want, double tol) {
    bool ok = isnan(want) ? isnan(got) : fabs(got - want) <= tol * fmax(1, fabs(want));
    if (!ok) {
        printf("FAIL %s of %s: %.15g, not %.15g\n", what, s, got, want);
        failed = 1;
    }
}

static void root(const char *s, double a, double b, double want) {
    near("root", s, calc_root(eval, compile(s), a, b), want, 1e-12);
}

static void minimum(const char *s, double a, double b, double c, double want) {
    near("min", s, calc_min(eval, compile(s), a, b, c), want, 1e-7);
}

static void integral(const char *s, double a, double b, double want, int want_status) {
    int status;
    double got = calc_integral(eval, compile(s), a, b, &status);
    near("integral", s, got, want, want_status == CALC_OK ? 1e-9 : 1e-4);
    if (status != want_status) {
        printf("FAIL integral of %s from %g to %g: status %d, not %d\n", s, a, b, status, want_status);
        failed = 1;
    }
}

static void slope(const char *s, double x, double want) {
    near("slope", s, calc_slope(eval, compile(s), x), want, 1e-8);
}

/* All of them, left to right: want[] ends with NAN; none: just {NAN}. */
static void found(const char *what, const char *s, int n, const double *got, const double *want, double tol) {
    int k = 0;
    while (!isnan(want[k]))
        k++;
    bool ok = n == k;
    for (int i = 0; ok && i < n; i++)
        ok = fabs(got[i] - want[i]) <= tol * fmax(1, fabs(want[i]));
    if (!ok) {
        printf("FAIL %s of %s: %d found (", what, s, n);
        for (int i = 0; i < n; i++)
            printf(" %.12g", got[i]);
        printf(" ), not %d\n", k);
        failed = 1;
    }
}

static void roots(const char *s, double a, double b, const double *want) {
    double got[32];
    found("roots", s, calc_roots(eval, compile(s), a, b, got, 32), got, want, 1e-12);
}

static void extremes(const char *s, double a, double b, bool highest, const double *want) {
    double got[32];
    found(highest ? "maximums" : "minimums", s, calc_extremes(eval, compile(s), a, b, highest, got, 32), got, want,
          1e-7);
}

int main(void) {
    const double pi = 3.14159265358979323846;
    root("x^2-2", 0, 2, sqrt(2));
    root("x^2-2", -2, 0, -sqrt(2));
    root("sin(x)", 3, 3.3, pi);
    root("cos(x)-x", 0, 1, 0.739085133215160642);
    root("exp(x)-10", 0, 5, log(10));
    root("x^3", -1, 2, 0);
    root("x-1", 1, 3, 1);    /* on an end */
    root("1/x", -1, 2, NAN); /* an asymptote, not a root */
    root("tan(x)", 1.5, 1.7, NAN);
    root("x^2+1", -1, 1, NAN); /* no sign change */

    minimum("(x-1)^2+3", 0, 0.5, 4, 1);
    minimum("x^4-x^2", 0.2, 0.6, 1.4, sqrt(0.5));
    minimum("-sin(x)", 1, 1.5, 2.5, pi / 2); /* a maximum of sin */
    minimum("abs(x-0.3)", -1, 0, 1, 0.3);

    integral("x^2", 0, 3, 9, CALC_OK);
    integral("exp(-x^2)", -1, 1, 1.49364826562485405, CALC_OK);
    integral("sin(x)", 0, pi, 2, CALC_OK);
    integral("1/x", 1, exp(1), 1, CALC_OK);
    integral("x", 2, -2, 0, CALC_OK);
    integral("x", 3, 1, -4, CALC_OK); /* b below a */
    integral("x^2", 1, 1, 0, CALC_OK);
    integral("abs(x)", -1, 2, 2.5, CALC_OK);
    integral("1/sqrt(x)", 0, 1, 2, CALC_OK); /* infinite at an end, its integral finite */
    integral("1/x", -1, 1, NAN, CALC_NONE);     /* across a pole */
    integral("1/x", -1, 2, NAN, CALC_NONE);     /* across it off the middle */
    integral("tan(x)", 1, 2, NAN, CALC_NONE);
    integral("1/x", 0, 1, NAN, CALC_NONE);   /* infinite at an end, and so is its integral */
    integral("ln(x)", 0, 1, -1, CALC_OK);    /* infinite at an end, its integral not */
    integral("1/x^2", -1, 2, NAN, CALC_NONE);
    integral("sqrt(x)", -1, 1, NAN, CALC_NONE); /* no value left of 0 */

    slope("sin(x)", 1, cos(1));
    slope("x^3", 2, 12);
    slope("exp(x)", 0, 1);
    slope("ln(x)", 1000, 0.001);
    slope("sqrt(x)", -1, NAN);

    slope("sin(1000x)", 0, 1000); /* faster than the first step: smaller ones */
    slope("sin(10000x)", 0, 10000);
    slope("exp(-x^2)", 1, -2 * exp(-1));

    roots("sin(x)", -5, 5, (const double[]) {-pi, 0, pi, NAN});
    roots("sin(x)", -5.02008, 5.02008, (const double[]) {-pi, 0, pi, NAN});
    roots("x^2-2", 0, 3, (const double[]) {sqrt(2), NAN});
    roots("1/x", -1, 1, (const double[]) {NAN});    /* an asymptote */
    roots("tan(x)", 1, 5, (const double[]) {pi, NAN}); /* its poles aren't */
    roots("x^2", -1, 1.3, (const double[]) {NAN});  /* touches 0, doesn't cross */
    roots("x-1", 1, 2, (const double[]) {1, NAN});  /* on an end */

    extremes("sin(x)", -5, 5, true, (const double[]) {-1.5 * pi, pi / 2, NAN}); /* tied */
    extremes("sin(x)", -5, 5, false, (const double[]) {-pi / 2, 1.5 * pi, NAN});
    extremes("x^2-2", -5, 5, false, (const double[]) {0, NAN});
    extremes("x^2-2", 0.5, 2, true, (const double[]) {2, NAN});        /* an end */
    extremes("1/x^2", -5.02008, 5.02008, true, (const double[]) {NAN}); /* a pole on a step */
    extremes("1/x^2", -4.78, 5.26, true, (const double[]) {NAN});        /* between steps */
    extremes("sqrt(x)", -4.78, 5.26, false, (const double[]) {0, NAN}); /* where it begins */
    extremes("x^3", -1, 2, false, (const double[]) {-1, NAN});

    if (!failed)
        printf("calc: all passed\n");
    return failed;
}
