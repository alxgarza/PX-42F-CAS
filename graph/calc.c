#include "calc.h"

#include <float.h>
#include <stdbool.h>
#include <math.h>

double calc_root(calc_fn f, void *ctx, double a, double b) {
    double fa = f(a, ctx), fb = f(b, ctx);
    if (!isfinite(fa) || !isfinite(fb) || (fa > 0) == (fb > 0)) {
        if (fa == 0)
            return a;
        if (fb == 0)
            return b;
        return NAN;
    }
    const double big = fmax(fabs(fa), fabs(fb));
    /* Brent: bisection, the secant and inverse quadratic steps */
    double c = a, fc = fa, d = b - a, e = d;
    for (int i = 0; i < 200; i++) {
        if ((fb > 0) == (fc > 0)) {
            c = a, fc = fa;
            d = e = b - a;
        }
        if (fabs(fc) < fabs(fb)) {
            a = b, b = c, c = a;
            fa = fb, fb = fc, fc = fa;
        }
        double tol = 2 * DBL_EPSILON * fabs(b) + 1e-300, m = (c - b) / 2;
        if (fabs(m) <= tol || fb == 0)
            break;
        if (fabs(e) >= tol && fabs(fa) > fabs(fb)) {
            double s = fb / fa, p, q;
            if (a == c) {
                p = 2 * m * s;
                q = 1 - s;
            } else {
                double r = fb / fc, t = fa / fc;
                p = s * (2 * m * t * (t - r) - (b - a) * (r - 1));
                q = (t - 1) * (r - 1) * (s - 1);
            }
            if (p > 0)
                q = -q;
            else
                p = -p;
            if (2 * p < fmin(3 * m * q - fabs(tol * q), fabs(e * q))) {
                e = d;
                d = p / q;
            } else
                d = e = m;
        } else
            d = e = m;
        a = b, fa = fb;
        b += fabs(d) > tol ? d : (m > 0 ? tol : -tol);
        fb = f(b, ctx);
        if (!isfinite(fb))
            return NAN;
    }
    /* Through 0, f gets small; across an asymptote it gets big. */
    return fabs(fb) <= 1e-6 * big ? b : NAN;
}

double calc_min(calc_fn f, void *ctx, double a, double b, double c) {
    const double g = (3 - sqrt(5)) / 2; /* the golden section */
    double x = b, fx = f(x, ctx);
    for (int i = 0; i < 200 && c - a > 4 * DBL_EPSILON * (fabs(x) + 1e-300); i++) {
        bool right = c - x > x - a; /* try in the bigger part */
        double u = right ? x + g * (c - x) : x - g * (x - a), fu = f(u, ctx);
        if (fu < fx) {
            if (right)
                a = x;
            else
                c = x;
            x = u, fx = fu;
        } else {
            if (right)
                c = u;
            else
                a = u;
        }
    }
    return x;
}

/* Gauss-Kronrod 7-15 on [a, b]: the 15-point value, and its error
 * estimate against the 7-point one. False if f isn't finite at a node. */
static bool gk15(calc_fn f, void *ctx, double a, double b, double *value, double *err) {
    static const double xk[8] = {0.991455371120812639206854697526329, 0.949107912342758524526189684047851,
                                 0.864864423359769072789712788640926, 0.741531185599394439863864773280788,
                                 0.586087235467691130294144845693013, 0.405845151377397166906606412076961,
                                 0.207784955007898467600689403773245, 0.0};
    static const double wk[8] = {0.022935322010529224963732008058970, 0.063092092629978553290700663189204,
                                 0.104790010322250183839876322541518, 0.140653259715525918745189590510238,
                                 0.169004726639267902826583426598550, 0.190350578064785409913256402421014,
                                 0.204432940075298892414161999234649, 0.209482141084727828012999174891714};
    static const double wg[4] = {0.129484966168869693270611432679082, 0.279705391489276667901467771423780,
                                 0.381830050505118944950369775488975, 0.417959183673469387755102040816327};
    double mid = (a + b) / 2, half = (b - a) / 2;
    double fm = f(mid, ctx);
    if (!isfinite(fm))
        return false;
    double k = wk[7] * fm, gs = wg[3] * fm;
    for (int i = 0; i < 7; i++) {
        double f1 = f(mid - half * xk[i], ctx), f2 = f(mid + half * xk[i], ctx);
        if (!isfinite(f1) || !isfinite(f2))
            return false;
        k += wk[i] * (f1 + f2);
        if (i % 2 == 1) /* the Gauss nodes are every other Kronrod one */
            gs += wg[i / 2] * (f1 + f2);
    }
    *value = k * half;
    *err = fabs((k - gs) * half);
    return true;
}

#define PIECES 200

double calc_integral(calc_fn f, void *ctx, double a, double b, int *status) {
    *status = CALC_NONE;
    if (!isfinite(a) || !isfinite(b))
        return NAN;
    if (a == b) {
        *status = CALC_OK;
        return 0;
    }
    /* Split the piece with the biggest error in two until the total is small. */
    static double lo[PIECES], hi[PIECES], val[PIECES], err[PIECES];
    int n = 1;
    lo[0] = a, hi[0] = b;
    if (!gk15(f, ctx, a, b, &val[0], &err[0]))
        return NAN;
    for (;;) {
        double total = 0, total_err = 0;
        int worst = 0;
        for (int i = 0; i < n; i++) {
            total += val[i];
            total_err += err[i];
            if (err[i] > err[worst])
                worst = i;
        }
        if (total_err <= fmax(1e-14, 1e-11 * fabs(total))) {
            *status = CALC_OK;
            return total;
        }
        /* A pole: the worst piece shrinks to nothing, but what it holds
         * doesn't (an end like 1/sqrt(x)'s at 0 holds less and less). */
        if (hi[worst] - lo[worst] < 1e-12 * fabs(b - a) && fabs(val[worst]) > 1e-6 * fabs(total))
            return NAN;
        double m = (lo[worst] + hi[worst]) / 2;
        if (n == PIECES || m == lo[worst] || m == hi[worst]) {
            /* Out of pieces: rough, unless the error is as big as the value
             * (1/x across 0 -- it has none). */
            if (total_err > 1e-3 * fmax(fabs(total), 1e-300))
                return NAN;
            *status = CALC_ROUGH;
            return total;
        }
        lo[n] = m, hi[n] = hi[worst];
        hi[worst] = m;
        if (!gk15(f, ctx, lo[worst], hi[worst], &val[worst], &err[worst]) ||
            !gk15(f, ctx, lo[n], hi[n], &val[n], &err[n]))
            return NAN;
        n++;
    }
}

double calc_slope(calc_fn f, void *ctx, double x) {
    /* Steps ten times smaller till two answers agree: a fast curve (sin(10000x))
     * needs a step small next to its waves. */
    double h = 1e-3 * fmax(1, fabs(x)), prev = NAN;
    for (int i = 0; i < 6; i++, h /= 10) {
        double d1 = (f(x + h, ctx) - f(x - h, ctx)) / (2 * h);
        double d2 = (f(x + h / 2, ctx) - f(x - h / 2, ctx)) / h;
        if (!isfinite(d1) || !isfinite(d2))
            return NAN;
        double d = (4 * d2 - d1) / 3;
        if (fabs(d - prev) <= 1e-9 * fmax(1, fabs(d)))
            return d;
        prev = d;
    }
    return prev;
}

static double step_x(double a, double b, int i) {
    return i == CALC_STEPS ? b : a + (b - a) * i / CALC_STEPS;
}

int calc_roots(calc_fn f, void *ctx, double a, double b, double *roots, int max) {
    int n = 0;
    double prev = f(a, ctx);
    if (prev == 0)
        roots[n++] = a;
    for (int i = 1; i <= CALC_STEPS && n < max; i++) {
        double x = step_x(a, b, i), v = f(x, ctx);
        if (v == 0)
            roots[n++] = x;
        else if (prev != 0 && isfinite(prev) && isfinite(v) && (prev > 0) != (v > 0)) {
            double r = calc_root(f, ctx, step_x(a, b, i - 1), x);
            if (isfinite(r)) /* else an asymptote */
                roots[n++] = r;
        }
        prev = v;
    }
    return n;
}

/* f, or -f for the highest: what calc_extremes() looks for the lowest of. */
typedef struct {
    calc_fn f;
    void *ctx;
    bool negate;
} signed_fn_t;

static double signed_eval(double x, void *ctx) {
    const signed_fn_t *s = ctx;
    double y = s->f(x, s->ctx);
    return s->negate ? -y : y;
}

int calc_extremes(calc_fn fn, void *ctx, double a, double b, bool highest, double *xs, int max) {
    enum { CANDIDATES = 64 };
    signed_fn_t sf = {fn, ctx, highest};
    calc_fn f = signed_eval;
    void *p = &sf;
    double g[CALC_STEPS + 1], cx[CANDIDATES], cg[CANDIDATES];
    double pole = INFINITY; /* the lowest step going down a pole */
    int n = 0;
    for (int i = 0; i <= CALC_STEPS; i++) {
        g[i] = f(step_x(a, b, i), p);
        if (g[i] == -INFINITY) /* a step right on a pole (1/x^2 at 0): no lowest */
            return 0;
    }
    /* Each dip in the steps (an end too), pinned down. A step with no value
     * next to it (sqrt(x) left of 0) is an edge, as an end is. */
    for (int i = 0; i <= CALC_STEPS && n < CANDIDATES; i++) {
        bool left = i > 0 && isfinite(g[i - 1]), right = i < CALC_STEPS && isfinite(g[i + 1]);
        if (!isfinite(g[i]) || (left && g[i] > g[i - 1]) || (right && g[i] > g[i + 1]))
            continue;
        if (left && g[i] == g[i - 1])
            continue; /* flat: its first step only */
        double x = step_x(a, b, i), gx = g[i];
        for (int side = -1; side <= 1; side += 2) { /* no value next to it: the curve's edge, pinned down */
            int j = i + side;
            if (j < 0 || j > CALC_STEPS || !isnan(g[j]))
                continue;
            double in = x, out = step_x(a, b, j);
            for (int k = 0; k < 60; k++) {
                double m = (in + out) / 2;
                if (isfinite(f(m, p)))
                    in = m;
                else
                    out = m;
            }
            if (f(in, p) < gx)
                x = in, gx = f(in, p);
        }
        if (left && right) {
            x = calc_min(f, p, step_x(a, b, i - 1), x, step_x(a, b, i + 1));
            gx = f(x, p);
            /* A real one is near the step's value; going down a pole (1/x^2's top) isn't. */
            if (!isfinite(gx) || g[i] - gx > fmax(g[i - 1] - g[i], g[i + 1] - g[i])) {
                pole = fmin(pole, g[i]);
                continue;
            }
        }
        cx[n] = x, cg[n] = gx, n++;
    }
    double best = INFINITY;
    for (int i = 0; i < n; i++)
        best = fmin(best, cg[i]);
    if (n == 0 || pole < best)
        return 0;
    int found = 0;
    for (int i = 0; i < n && found < max; i++)
        if (cg[i] <= best + 1e-9 * fmax(1, fabs(best))) /* a tie */
            xs[found++] = fabs(cx[i]) < 1e-7 * (b - a) ? 0 : cx[i]; /* to about 8 digits (it's flat there): 5E-9 is 0 */
    return found;
}
