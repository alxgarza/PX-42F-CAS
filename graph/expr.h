/* y = f(x): an equation as typed, compiled to a little stack program and
 * run for each x. No px calls, so tests/test_expr.c runs it on the Mac.
 *
 * What it reads: numbers (2, .5, 1.5E-3: E is the exponent, e the
 * constant), x, pi, e; + - * / ^ (right to left: 2^3^2 is 2^9), unary
 * minus below ^ (-x^2 is -(x^2)); parentheses, and the ones still open at
 * the end closed for you; functions with their argument in parentheses:
 * sin cos tan asin acos atan sinh cosh tanh sqrt cbrt abs ln log exp
 * floor ceil round sign; and multiplication without the * where it's
 * plain: 2x, 3sin(x), (x+1)(x-1), 2pi, x(x+1). Names need no spaces
 * between them: xsin(x) is x*sin(x). */
#ifndef EXPR_H
#define EXPR_H

#include <stdbool.h>
#include <stdint.h>

#define EXPR_TEXT_MAX 80 /* characters typed */
#define EXPR_CODE_MAX 96 /* steps compiled */
#define EXPR_STACK    32 /* deepest the stack may go */

typedef struct {
    uint8_t op;
    uint8_t fn;   /* which function, for OP_FN */
    double value; /* for OP_NUM */
} expr_step_t;

typedef struct {
    int n;
    expr_step_t step[EXPR_CODE_MAX];
} expr_t;

/* What expr_compile() can say. */
enum {
    EXPR_OK,
    EXPR_EMPTY,       /* nothing typed */
    EXPR_SYNTAX,      /* something where it can't be */
    EXPR_UNKNOWN,     /* a name it doesn't know */
    EXPR_CLOSE,       /* a ) with no ( */
    EXPR_NUMBER,      /* a number it can't read: 1.2.3 */
    EXPR_TOO_LONG,    /* past EXPR_CODE_MAX or EXPR_STACK */
};

/* s compiled into e: EXPR_OK, or what's wrong and where (*at, the index
 * in s). */
int expr_compile(expr_t *e, const char *s, int *at);
const char *expr_error(int code);
/* f(x); NaN where it has no value (sqrt(-1), ln 0 is -Inf). Angles in
 * degrees if degrees, else radians. */
double expr_eval(const expr_t *e, double x, bool degrees);

/* v as text with at most `digits` significant digits, trailing zeros
 * dropped: 0.25, -3, 1.5E-7, 2.5E12 (E when it's under 1E-4 or from
 * 1E{digits} up), "Inf", "-Inf", "NaN". It's the app's own: newlib-nano's
 * printf has no %g. size at least 24. */
void expr_format(char *buf, int size, double v, int digits);

#endif
