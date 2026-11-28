/* The equations as people type them, against what they mean; errors and
 * where; and every cut and a few thousand random strings, for crashes
 * (ASan, UBSan). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "expr.h"

static int failed;

static void value(const char *s, double x, double want) {
    expr_t e;
    int at, r = expr_compile(&e, s, &at);
    if (r != EXPR_OK) {
        printf("FAIL \"%s\": %s at %d\n", s, expr_error(r), at);
        failed = 1;
        return;
    }
    double got = expr_eval(&e, x, false);
    if (!(fabs(got - want) <= 1e-9 * fmax(1, fabs(want))) && !(isnan(want) && isnan(got)) &&
        !(isinf(want) && got == want)) {
        printf("FAIL \"%s\" at x=%g: %.12g, not %.12g\n", s, x, got, want);
        failed = 1;
    }
}

static void error(const char *s, int want, int want_at) {
    expr_t e;
    int at, r = expr_compile(&e, s, &at);
    if (r != want || at != want_at) {
        printf("FAIL \"%s\": %s at %d, not %s at %d\n", s, expr_error(r), at, expr_error(want), want_at);
        failed = 1;
    }
}

int main(void) {
    const double pi = 3.14159265358979323846;
    value("2", 0, 2);
    value(" 1.5E3 ", 0, 1500);
    value(".5", 0, 0.5);
    value("1E-2", 0, 0.01);
    value("x", 3, 3);
    value("1+2*3", 0, 7);
    value("(1+2)*3", 0, 9);
    value("10-4-3", 0, 3);
    value("12/3/2", 0, 2);
    value("2^3^2", 0, 512);
    value("-x^2", 3, -9);
    value("(-x)^2", 3, 9);
    value("2^-1", 0, 0.5);
    value("--x", 4, 4);
    value("x*-2", 4, -8);
    value("2x", 4, 8);
    value("2x^2", 3, 18);
    value("2x+1", 3, 7);
    value("3sin(x)", pi / 2, 3);
    value("(x+1)(x-1)", 5, 24);
    value("x(x+1)", 2, 6);
    value("2pi", 0, 2 * pi);
    value("xsin(x)", pi / 2, pi / 2);
    value("x2", 3, 6);
    value("e", 0, exp(1));
    value("exp(1)", 0, exp(1));
    value("2e", 0, 2 * exp(1));
    value("ex", 2, 2 * exp(1));
    value("sqrt(x", 9, 3);
    value("sin(x)^2+cos(x)^2", 1.234, 1);
    value("ln(e^3)", 0, 3);
    value("log(1000)", 0, 3);
    value("abs(-3)+sign(-2)+floor(2.5)+ceil(2.5)+round(2.5)", 0, 3 - 1 + 2 + 3 + 3);
    value("asin(1)", 0, pi / 2);
    value("cbrt(-8)", 0, -2);
    value("tanh(0)+cosh(0)+sinh(0)", 0, 1);
    value("1/x", 0, INFINITY);
    value("sqrt(x)", -1, NAN);
    value("((((x))))", 7, 7);
    value("1/(x-2", 3, 1);

    expr_t e;
    int at;
    expr_compile(&e, "sin(x)", &at);
    if (fabs(expr_eval(&e, 90, true) - 1) > 1e-12) {
        printf("FAIL sin(90) in degrees\n");
        failed = 1;
    }
    expr_compile(&e, "atan(1)", &at);
    if (fabs(expr_eval(&e, 0, true) - 45) > 1e-12) {
        printf("FAIL atan(1) in degrees\n");
        failed = 1;
    }

    error("", EXPR_EMPTY, 0);
    error("   ", EXPR_EMPTY, 0);
    error("1+", EXPR_SYNTAX, 2);
    error("*2", EXPR_SYNTAX, 0);
    error("2)", EXPR_CLOSE, 1);
    error("foo(x)", EXPR_UNKNOWN, 0);
    error("2+y", EXPR_UNKNOWN, 2);
    error("sin x", EXPR_SYNTAX, 4);
    error("1.2.3", EXPR_NUMBER, 3);
    error("1E", EXPR_NUMBER, 1);
    error(".", EXPR_NUMBER, 0);
    error("2X", EXPR_SYNTAX, 1);
    error("(1)2)", EXPR_CLOSE, 4);

    /* Too long: past the code, and past the stack. */
    char big[4096];
    strcpy(big, "x");
    for (int i = 0; i < 100; i++)
        strcat(big, "+x");
    {
        int r = expr_compile(&e, big, &at);
        if (r != EXPR_TOO_LONG)
            printf("FAIL long sum: %s\n", expr_error(r)), failed = 1;
    }
    big[0] = 0;
    for (int i = 0; i < 40; i++)
        strcat(big, "(x+");
    strcat(big, "1");
    {
        int r = expr_compile(&e, big, &at);
        if (r != EXPR_TOO_LONG)
            printf("FAIL deep: %s\n", expr_error(r)), failed = 1;
    }
    /* Deep but within the stack: runs. */
    big[0] = 0;
    for (int i = 0; i < 20; i++)
        strcat(big, "(1+");
    strcat(big, "x");
    value(big, 1, 21);

    /* Every cut of a long one, and random strings of its characters: no
     * crash, and whatever compiles evaluates. */
    const char *full = "-2.5E-1x^2+3sin(x)/(1+abs(x))-sqrt(pi)e^(-x)+log(10)ln(e)";
    char cut[128];
    for (size_t n = 0; n <= strlen(full); n++) {
        memcpy(cut, full, n);
        cut[n] = 0;
        if (expr_compile(&e, cut, &at) == EXPR_OK)
            (void) expr_eval(&e, 0.7, false);
        else if (at < 0 || at > (int) n)
            printf("FAIL cut %zu: error at %d\n", n, at), failed = 1;
    }
    const char alphabet[] = "0123456789.Ex+-*/^()sincoqrtlgpeab ";
    srand(42);
    for (int t = 0; t < 20000; t++) {
        int n = rand() % 40;
        for (int i = 0; i < n; i++)
            cut[i] = alphabet[rand() % (sizeof(alphabet) - 1)];
        cut[n] = 0;
        if (expr_compile(&e, cut, &at) == EXPR_OK)
            (void) expr_eval(&e, 1.3, false);
        else if (at < 0 || at > n)
            printf("FAIL random \"%s\": error at %d\n", cut, at), failed = 1;
    }

    static const struct {
        double v;
        int digits;
        const char *want;
    } fmt[] = {
        {0, 6, "0"},          {1, 6, "1"},         {-3, 6, "-3"},          {0.25, 6, "0.25"},
        {1.0 / 3, 6, "0.333333"}, {2.0 / 3, 4, "0.6667"}, {123456, 6, "123456"}, {1234567, 6, "1.23457E6"},
        {9.9999999, 6, "10"}, {999999.7, 6, "1E6"}, {1E-4, 6, "0.0001"},     {1.5E-7, 6, "1.5E-7"},
        {2.5E12, 6, "2.5E12"}, {1000, 4, "1000"},  {10000, 4, "1E4"},        {-0.05, 3, "-0.05"},
        {3.14159265358979, 15, "3.14159265358979"}, {0.1, 15, "0.1"},       {-1E-300, 6, "-1E-300"},
        {4.9406564584124654E-324, 6, "4.94066E-324"}, {1E-310, 6, "1E-310"}, {-2.5E-310, 3, "-2.5E-310"}, /* below the smallest normal */
        {1.7E308, 6, "1.7E308"}, {INFINITY, 6, "Inf"}, {-INFINITY, 6, "-Inf"}, {NAN, 6, "NaN"},
    };
    for (size_t i = 0; i < sizeof(fmt) / sizeof(fmt[0]); i++) {
        char buf[32];
        expr_format(buf, sizeof(buf), fmt[i].v, fmt[i].digits);
        if (strcmp(buf, fmt[i].want) != 0)
            printf("FAIL format %.17g (%d digits): %s, not %s\n", fmt[i].v, fmt[i].digits, buf, fmt[i].want),
                    failed = 1;
    }
    /* Back through strtod at 15 digits: the window's numbers in the file. */
    for (int t = 0; t < 10000; t++) {
        double v = (rand() / (double) RAND_MAX - 0.5) * pow(10, rand() % 40 - 20);
        char buf[32];
        expr_format(buf, sizeof(buf), v, 15);
        double back = strtod(buf, NULL);
        if (fabs(back - v) > 1e-14 * fabs(v))
            printf("FAIL format round trip %.17g: %s\n", v, buf), failed = 1;
    }

    puts(failed ? "expr: FAILED" : "expr: all passed");
    return failed;
}
