/* The parser is recursive descent, writing postfix as it goes:
 *
 *   sum     = product (('+' | '-') product)*
 *   product = signed (('*' | '/') signed | <a primary starts> signed)*
 *   signed  = ('-' | '+') signed | power
 *   power   = primary ('^' signed)?
 *   primary = number | name | function '(' sum ')' | '(' sum ')'
 *
 * The juxtaposed product takes `signed`, not `power`, only so that 2x^2
 * is 2*(x^2); it never sees a sign, since a sign doesn't start a primary.
 * The depth of the stack is counted while compiling, so expr_eval() needs
 * no checks. */
#include "expr.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { OP_NUM, OP_X, OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_POW, OP_NEG, OP_FN };

enum {
    FN_SIN, FN_COS, FN_TAN, FN_ASIN, FN_ACOS, FN_ATAN, FN_SINH, FN_COSH, FN_TANH, FN_SQRT, FN_CBRT,
    FN_ABS, FN_LN, FN_LOG, FN_EXP, FN_FLOOR, FN_CEIL, FN_ROUND, FN_SIGN,
};

#define PI 3.14159265358979323846

/* Longest first where one starts another: exp before e, asin before... */
static const struct {
    const char *name;
    int fn; /* -1: x, -2: pi, -3: e */
} NAMES[] = {
    {"asin", FN_ASIN}, {"acos", FN_ACOS}, {"atan", FN_ATAN}, {"sinh", FN_SINH}, {"cosh", FN_COSH},
    {"tanh", FN_TANH}, {"sqrt", FN_SQRT}, {"cbrt", FN_CBRT}, {"floor", FN_FLOOR}, {"round", FN_ROUND},
    {"ceil", FN_CEIL}, {"sign", FN_SIGN}, {"sin", FN_SIN},   {"cos", FN_COS},     {"tan", FN_TAN},
    {"abs", FN_ABS},   {"log", FN_LOG},   {"exp", FN_EXP},   {"ln", FN_LN},       {"pi", -2},
    {"x", -1},         {"e", -3},
};

typedef struct {
    const char *s;
    int i;
    expr_t *e;
    int depth, error, at;
} parser_t;

static void fail(parser_t *p, int code, int at) {
    if (!p->error) {
        p->error = code;
        p->at = at;
    }
}

static void emit(parser_t *p, int op, int fn, double v, int pops, int pushes) {
    if (p->error)
        return;
    if (p->e->n >= EXPR_CODE_MAX) {
        fail(p, EXPR_TOO_LONG, p->i);
        return;
    }
    p->depth += pushes - pops;
    if (p->depth > EXPR_STACK) {
        fail(p, EXPR_TOO_LONG, p->i);
        return;
    }
    p->e->step[p->e->n++] = (expr_step_t) {(uint8_t) op, (uint8_t) fn, v};
}

static char peek(parser_t *p) {
    while (p->s[p->i] == ' ')
        p->i++;
    return p->s[p->i];
}

/* The name at p->i, or -1. */
static int name_at(parser_t *p, int *len) {
    for (size_t k = 0; k < sizeof(NAMES) / sizeof(NAMES[0]); k++) {
        size_t n = strlen(NAMES[k].name);
        if (strncmp(p->s + p->i, NAMES[k].name, n) == 0) {
            *len = (int) n;
            return (int) k;
        }
    }
    return -1;
}

static bool starts_primary(parser_t *p) {
    char c = peek(p);
    return isdigit((unsigned char) c) || c == '.' || c == '(' || islower((unsigned char) c);
}

static void sum(parser_t *p);
static void signed_(parser_t *p);

static void number(parser_t *p) {
    int start = p->i;
    const char *s = p->s;
    int i = p->i, digits = 0;
    while (isdigit((unsigned char) s[i]))
        i++, digits++;
    if (s[i] == '.') {
        i++;
        while (isdigit((unsigned char) s[i]))
            i++, digits++;
    }
    if (!digits) {
        fail(p, EXPR_NUMBER, start);
        return;
    }
    if (s[i] == 'E') {
        int j = i + 1;
        if (s[j] == '-' || s[j] == '+')
            j++;
        if (!isdigit((unsigned char) s[j])) {
            fail(p, EXPR_NUMBER, i);
            return;
        }
        while (isdigit((unsigned char) s[j]))
            j++;
        i = j;
    }
    if (s[i] == '.' || s[i] == 'E') { /* 1.2.3, 1E2E3 */
        fail(p, EXPR_NUMBER, i);
        return;
    }
    /* strtod on a copy: the text must not be read past what was checked. */
    char buf[48];
    int n = i - start < (int) sizeof(buf) - 1 ? i - start : (int) sizeof(buf) - 1;
    memcpy(buf, s + start, (size_t) n);
    buf[n] = 0;
    p->i = i;
    emit(p, OP_NUM, 0, strtod(buf, NULL), 0, 1);
}

static void primary(parser_t *p) {
    char c = peek(p);
    int at = p->i;
    if (isdigit((unsigned char) c) || c == '.') {
        number(p);
    } else if (c == '(') {
        p->i++;
        sum(p);
        if (peek(p) == ')')
            p->i++;
        else if (peek(p) != 0) /* still open at the end: closed for you */
            fail(p, EXPR_SYNTAX, p->i);
    } else if (islower((unsigned char) c)) {
        int len, k = name_at(p, &len);
        if (k < 0) {
            fail(p, EXPR_UNKNOWN, at);
            return;
        }
        p->i += len;
        int fn = NAMES[k].fn;
        if (fn == -1)
            emit(p, OP_X, 0, 0, 0, 1);
        else if (fn == -2)
            emit(p, OP_NUM, 0, PI, 0, 1);
        else if (fn == -3)
            emit(p, OP_NUM, 0, 2.71828182845904523536, 0, 1);
        else {
            if (peek(p) != '(') {
                fail(p, EXPR_SYNTAX, p->i);
                return;
            }
            p->i++;
            sum(p);
            if (peek(p) == ')')
                p->i++;
            else if (peek(p) != 0)
                fail(p, EXPR_SYNTAX, p->i);
            emit(p, OP_FN, fn, 0, 1, 1);
        }
    } else if (c == ')') {
        fail(p, EXPR_CLOSE, at);
    } else {
        fail(p, c ? EXPR_SYNTAX : EXPR_SYNTAX, at);
    }
}

static void power(parser_t *p) {
    primary(p);
    if (!p->error && peek(p) == '^') {
        p->i++;
        signed_(p); /* right to left, and 2^-1 */
        emit(p, OP_POW, 0, 0, 2, 1);
    }
}

static void signed_(parser_t *p) {
    char c = peek(p);
    if (c == '-' || c == '+') {
        p->i++;
        signed_(p);
        if (c == '-')
            emit(p, OP_NEG, 0, 0, 1, 1);
    } else
        power(p);
}

static void product(parser_t *p) {
    signed_(p);
    while (!p->error) {
        char c = peek(p);
        if (c == '*' || c == '/') {
            p->i++;
            signed_(p);
            emit(p, c == '*' ? OP_MUL : OP_DIV, 0, 0, 2, 1);
        } else if (starts_primary(p)) {
            power(p);
            emit(p, OP_MUL, 0, 0, 2, 1);
        } else
            break;
    }
}

static void sum(parser_t *p) {
    product(p);
    while (!p->error) {
        char c = peek(p);
        if (c != '+' && c != '-')
            break;
        p->i++;
        product(p);
        emit(p, c == '+' ? OP_ADD : OP_SUB, 0, 0, 2, 1);
    }
}

int expr_compile(expr_t *e, const char *s, int *at) {
    parser_t p = {s, 0, e, 0, 0, 0};
    e->n = 0;
    if (peek(&p) == 0) {
        *at = 0;
        return EXPR_EMPTY;
    }
    sum(&p);
    if (!p.error && peek(&p) != 0)
        fail(&p, peek(&p) == ')' ? EXPR_CLOSE : EXPR_SYNTAX, p.i);
    if (p.error) {
        e->n = 0;
        *at = p.at;
        return p.error;
    }
    *at = 0;
    return EXPR_OK;
}

const char *expr_error(int code) {
    static const char *const text[] = {"", "Nothing typed", "Syntax error", "Unknown name",
                                       "A ) with no (", "Bad number", "Too long"};
    return code >= 0 && code < (int) (sizeof(text) / sizeof(text[0])) ? text[code] : "Error";
}

static double fn(int f, double a, bool degrees) {
    double to = degrees ? PI / 180 : 1; /* an angle in, in radians */
    switch (f) {
    case FN_SIN: return sin(a * to);
    case FN_COS: return cos(a * to);
    case FN_TAN: return tan(a * to);
    case FN_ASIN: return asin(a) / to;
    case FN_ACOS: return acos(a) / to;
    case FN_ATAN: return atan(a) / to;
    case FN_SINH: return sinh(a);
    case FN_COSH: return cosh(a);
    case FN_TANH: return tanh(a);
    case FN_SQRT: return sqrt(a);
    case FN_CBRT: return cbrt(a);
    case FN_ABS: return fabs(a);
    case FN_LN: return log(a);
    case FN_LOG: return log10(a);
    case FN_EXP: return exp(a);
    case FN_FLOOR: return floor(a);
    case FN_CEIL: return ceil(a);
    case FN_ROUND: return round(a);
    case FN_SIGN: return a > 0 ? 1 : a < 0 ? -1 : a == 0 ? 0 : a;
    }
    return NAN;
}

double expr_eval(const expr_t *e, double x, bool degrees) {
    double st[EXPR_STACK + 1];
    int sp = 0;
    if (e->n == 0)
        return NAN;
    for (int i = 0; i < e->n; i++) {
        const expr_step_t *s = &e->step[i];
        switch (s->op) {
        case OP_NUM: st[sp++] = s->value; break;
        case OP_X: st[sp++] = x; break;
        case OP_ADD: sp--, st[sp - 1] += st[sp]; break;
        case OP_SUB: sp--, st[sp - 1] -= st[sp]; break;
        case OP_MUL: sp--, st[sp - 1] *= st[sp]; break;
        case OP_DIV: sp--, st[sp - 1] /= st[sp]; break;
        case OP_POW: sp--, st[sp - 1] = pow(st[sp - 1], st[sp]); break;
        case OP_NEG: st[sp - 1] = -st[sp - 1]; break;
        case OP_FN: st[sp - 1] = fn(s->fn, st[sp - 1], degrees); break;
        }
    }
    return st[0];
}

/* The digits of a whole number n > 0, most significant first. */
static int put_int(char *p, unsigned long long n) {
    char tmp[24];
    int k = 0;
    do
        tmp[k++] = (char) ('0' + n % 10);
    while (n /= 10);
    for (int i = 0; i < k; i++)
        p[i] = tmp[k - 1 - i];
    return k;
}

void expr_format(char *buf, int size, double v, int digits) {
    char out[48];
    char *p = out;
    if (digits < 1)
        digits = 1;
    if (digits > 15)
        digits = 15;
    if (isnan(v)) {
        snprintf(buf, (size_t) size, "NaN");
        return;
    }
    if (isinf(v)) {
        snprintf(buf, (size_t) size, v < 0 ? "-Inf" : "Inf");
        return;
    }
    if (v < 0)
        *p++ = '-', v = -v;
    if (v == 0) {
        snprintf(buf, (size_t) size, "0");
        return;
    }
    /* The digits as a whole number m with m < 10^digits, and the
     * exponent of its first: v ~ m * 10^(ex - digits + 1). */
    int shift = 0; /* under 1E-300, 10^(ex - digits + 1) would round to 0: scaled up first */
    if (v < 1e-300)
        v *= 1e300, shift = 300;
    int ex = (int) floor(log10(v));
    unsigned long long m = (unsigned long long) llround(v / pow(10, ex - digits + 1));
    ex -= shift;
    unsigned long long top = 1;
    for (int i = 0; i < digits; i++)
        top *= 10;
    if (m >= top) { /* 9.99 rounded up to 10.0 */
        m /= 10;
        ex++;
    }
    while (m < top / 10) { /* log10 a hair under: 1000 as 999.99 */
        m *= 10;
        ex--;
    }
    char d[24];
    int nd = put_int(d, m); /* == digits */
    while (nd > 1 && d[nd - 1] == '0')
        nd--;
    if (ex < -4 || ex >= digits) {
        *p++ = d[0];
        if (nd > 1) {
            *p++ = '.';
            memcpy(p, d + 1, (size_t) (nd - 1));
            p += nd - 1;
        }
        *p++ = 'E';
        if (ex < 0)
            *p++ = '-', ex = -ex;
        p += put_int(p, (unsigned long long) ex);
    } else if (ex < 0) {
        *p++ = '0';
        *p++ = '.';
        for (int i = -1; i > ex; i--)
            *p++ = '0';
        memcpy(p, d, (size_t) nd);
        p += nd;
    } else {
        for (int i = 0; i <= ex; i++)
            *p++ = i < nd ? d[i] : '0';
        if (nd > ex + 1) {
            *p++ = '.';
            memcpy(p, d + ex + 1, (size_t) (nd - ex - 1));
            p += nd - ex - 1;
        }
    }
    *p = 0;
    snprintf(buf, (size_t) size, "%s", out);
}
