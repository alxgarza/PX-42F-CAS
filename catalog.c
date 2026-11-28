/* The command catalog (catalog.h). Each command is shown as an example of
 * it, which says what goes in the parentheses better than a list of
 * argument names; choosing it types the name and "(". The examples are
 * also the catalog's test: tools/catalog_check.py sends each one to the
 * CAS and reports any this Giac doesn't know. */
#include "catalog.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    const char *example, *what;
} command_t;

typedef struct {
    const char *name;
    const command_t *commands;
    int count;
} topic_t;

static const command_t algebra[] = {
    {"factor(x^2-1)", "Factor"},
    {"expand((x+1)^3)", "Expand"},
    {"simplify(sin(x)^2+cos(x)^2)", ""},
    {"normal((x^2-1)/(x-1))", "Normal"},
    {"partfrac(1/(x^2-1))", "Part frac"},
    {"subst(x^2+1,x=3)", "Substitute"},
    {"numer(x/(x+1))", "Numerator"},
    {"denom(x/(x+1))", "Denominator"},
    {"gcd(x^2-1,x^2+x)", "GCD"},
    {"lcm(x^2-1,x+1)", "LCM"},
    {"quo(x^3+1,x-1)", "Quotient"},
    {"rem(x^3+1,x-1)", "Remainder"},
};

static const command_t calculus[] = {
    {"diff(x^3,x)", "Derivative"},
    {"int(x^2,x)", "Integral"},
    {"int(x^2,x,0,1)", "Definite"},
    {"limit(sin(x)/x,x,0)", "Limit"},
    {"series(exp(x),x,0,4)", "Series"},
    {"taylor(sin(x),x=0,5)", "Taylor"},
    {"sum(k^2,k,1,n)", "Sum"},
    {"product(k,k,1,n)", "Product"},
    {"desolve(diff(y)=y,y)", "Diff eq"},
    {"laplace(sin(t),t,s)", "Laplace"},
    {"ilaplace(1/s^2,s,t)", "Inverse"},
};

static const command_t solving[] = {
    {"solve(x^2=2,x)", "Exact"},
    {"fsolve(cos(x)=x,x)", "Numeric"},
    {"csolve(x^2=-1,x)", "Complex"},
    {"solve([x+y=1,x-y=3],[x,y])", ""},
    {"proot([1,0,-2])", "Poly roots"},
};

static const command_t matrices[] = {
    {"det([[1,2],[3,4]])", "Determinant"},
    {"inv([[1,2],[3,4]])", "Inverse"},
    {"tran([[1,2],[3,4]])", "Transpose"},
    {"rref([[1,2],[3,4]])", "Row reduce"},
    {"rank([[1,2],[2,4]])", "Rank"},
    {"trace([[1,2],[3,4]])", "Trace"},
    {"ker([[1,2],[2,4]])", "Kernel"},
    {"eigenvals([[2,1],[1,2]])", ""},
    {"eigenvects([[2,1],[1,2]])", ""},
    {"idn(3)", "Identity"},
    {"dot([1,2],[3,4])", "Dot"},
    {"cross([1,0,0],[0,1,0])", "Cross"},
};

static const command_t arithmetic[] = {
    {"ifactor(360)", "Prime factors"},
    {"isprime(97)", "Is prime"},
    {"nextprime(100)", "Next prime"},
    {"iquo(17,5)", "Int quotient"},
    {"irem(17,5)", "Int remainder"},
    {"gcd(12,18)", "GCD"},
    {"lcm(4,6)", "LCM"},
    {"comb(5,2)", "Combinations"},
    {"perm(5,2)", "Permutations"},
    {"idivis(12)", "Divisors"},
    {"euler(12)", "Euler phi"},
    {"iegcd(12,18)", "Bezout"},
};

static const command_t complex_numbers[] = {
    {"re(3+4*i)", "Real part"},
    {"im(3+4*i)", "Imaginary"},
    {"abs(3+4*i)", "Modulus"},
    {"arg(1+i)", "Argument"},
    {"conj(3+4*i)", "Conjugate"},
};

static const command_t numbers[] = {
    {"evalf(sqrt(2))", "Decimal"},
    {"exact(0.25)", "Fraction"},
    {"round(2.567,2)", "Round"},
    {"floor(2.7)", "Floor"},
    {"ceil(2.1)", "Ceiling"},
};

static const command_t trig[] = {
    {"texpand(sin(2*x))", "Expand"},
    {"tcollect(sin(x)*cos(x))", "Combine"},
    {"tlin(sin(x)^2)", "Linearize"},
    {"halftan(sin(x))", "Half angle"},
    {"trig2exp(cos(x))", "To exp"},
    {"exp2trig(exp(i*x))", "To trig"},
};

#define TOPIC(name, list) {name, list, (int) (sizeof(list) / sizeof(list[0]))}
static const topic_t topics[] = {
    TOPIC("Algebra", algebra),       TOPIC("Calculus", calculus),        TOPIC("Solve", solving),
    TOPIC("Matrices", matrices),     TOPIC("Arithmetic", arithmetic),    TOPIC("Complex", complex_numbers),
    TOPIC("Numbers", numbers),       TOPIC("Trigonometry", trig),
};
#define TOPICS ((int) (sizeof(topics) / sizeof(topics[0])))
#define COMMANDS_MAX 16 /* the longest topic's */

/* A list's row is 29 characters (ui.c): the example, a space, the
 * description at the right if it fits. */
#define ROW_CHARS 29

static void topic_count(int item, char *buf, int size, void *ctx) {
    (void) ctx;
    snprintf(buf, (size_t) size, "%d", topics[item].count);
}

static void command_what(int item, char *buf, int size, void *ctx) {
    const topic_t *t = ctx;
    const command_t *c = &t->commands[item];
    buf[0] = 0;
    if ((int) (strlen(c->example) + 1 + strlen(c->what)) <= ROW_CHARS && (int) strlen(c->what) < size)
        strcpy(buf, c->what);
}

const char *catalog_run(const ui_port_t *port, bool *quit) {
    static int topic_selected, command_selected[TOPICS];
    static char typed[16];
    *quit = false;
    const char *topic_names[TOPICS];
    for (int i = 0; i < TOPICS; i++)
        topic_names[i] = topics[i].name;
    while (true) {
        px_ui_list_t tl = {"Catalog", topic_names, TOPICS, topic_count, NULL, NULL, {NULL}, 0, 0, topic_selected};
        int r = ui_list(port, &tl);
        topic_selected = tl.selected;
        if (r == PX_UI_QUIT)
            *quit = true;
        if (r != PX_UI_ENTER)
            return NULL;

        const topic_t *t = &topics[topic_selected];
        const char *examples[COMMANDS_MAX];
        int count = t->count < COMMANDS_MAX ? t->count : COMMANDS_MAX;
        for (int i = 0; i < count; i++)
            examples[i] = t->commands[i].example;
        int *selected = &command_selected[topic_selected];
        px_ui_list_t cl = {t->name, examples, count, command_what, (void *) t, NULL, {"USE"}, 0, 0, *selected};
        r = ui_list(port, &cl);
        *selected = cl.selected;
        if (r == PX_UI_QUIT) {
            *quit = true;
            return NULL;
        }
        if (r == PX_UI_ENTER || r == 0) {
            /* The name and its "(": what the example starts with. */
            const char *ex = t->commands[*selected].example;
            size_t n = (size_t) (strchr(ex, '(') - ex) + 1;
            if (n >= sizeof(typed))
                n = sizeof(typed) - 1;
            memcpy(typed, ex, n);
            typed[n] = 0;
            return typed;
        }
    }
}
