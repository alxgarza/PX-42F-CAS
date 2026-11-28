/* graph.c's graph_expr_text() on a computer: Giac's text as PX-Graph's
 * expr.c reads it, then what expr.c makes of it, against Giac's meaning. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "expr.h"
#include "graph.h"
#include "px_app.h"

const px_api_t *px; /* graph.c's screen isn't run here */

static int failures;

static void text(const char *giac, const char *want) {
    char out[128];
    bool ok = graph_expr_text(giac, out, sizeof(out));
    if (!ok || strcmp(out, want) != 0) {
        printf("FAIL %s: got \"%s\", want \"%s\"\n", giac, ok ? out : "(false)", want);
        failures++;
    }
}

/* Giac's text at x, through expr.c, against the value Giac means. */
static void value(const char *giac, double x, double want) {
    char out[128];
    expr_t e;
    int at;
    if (!graph_expr_text(giac, out, sizeof(out)) || expr_compile(&e, out, &at) != EXPR_OK) {
        printf("FAIL %s: not read\n", giac);
        failures++;
        return;
    }
    double got = expr_eval(&e, x, false);
    if (fabs(got - want) > 1e-12 * fmax(1, fabs(want))) {
        printf("FAIL %s at %g: got %.15g, want %.15g\n", giac, x, got, want);
        failures++;
    }
}

int main(void) {
    text("log(x)", "ln(x)");                 /* Giac's log is ln */
    text("log10(x)", "log(x)");              /* expr.c's log is log10 */
    text("2*log(x)+log10(x)", "2*ln(x)+log(x)");
    text("1.5e-3*x", "1.5E-3*x");            /* an exponent */
    text("2e+5", "2E+5");
    text("e^x", "e^x");                      /* the constant stays */
    text("2*e", "2*e");
    text("exp(x)", "exp(x)");
    text("mylog(x)", "mylog(x)");            /* a longer name isn't log */
    char tiny[4];
    if (graph_expr_text("x^2+1", tiny, sizeof(tiny))) {
        printf("FAIL: too long a text should be refused\n");
        failures++;
    }

    value("log(x)", 10, log(10));
    value("log10(x)", 100, 2);
    value("x^3-2*x", 2, 4);
    value("sin(x)/x", 0.5, sin(0.5) / 0.5);
    value("1.5e-3*x", 1000, 1.5);
    value("sqrt(x^2+1)", 1, sqrt(2));
    value("-x^2", 3, -9);

    printf(failures ? "%d failed\n" : "graph text: all passed\n", failures);
    return failures != 0;
}
