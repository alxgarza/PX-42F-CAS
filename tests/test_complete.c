/* complete.c on a computer, against a few of Giac's names (sorted as
 * strcmp() sorts them, as its table is). */
#include <stdio.h>
#include <string.h>

#include "complete.h"

static const char *const giac_names[] = {"%", "+", "Det", "diff", "factor", "factorial", "fsolve", "solve", "sum"};

int giac_bridge_name_count(void) {
    return (int) (sizeof(giac_names) / sizeof(giac_names[0]));
}

const char *giac_bridge_name(int i) {
    return giac_names[i];
}

static int failures;

/* What prefix finds, as "name( name ..." ("(" after a call). */
static void expect(const char *prefix, const char *want) {
    completion_t out[8];
    int n = complete_find(prefix, out, 8);
    char got[200] = "";
    for (int i = 0; i < n && i < 8; i++) {
        strcat(got, i ? " " : "");
        strcat(got, out[i].name);
        strcat(got, out[i].call ? "(" : "");
    }
    if (strcmp(got, want) != 0) {
        printf("FAIL %s: got \"%s\", want \"%s\"\n", prefix, got, want);
        failures++;
    }
}

int main(void) {
    expect("fac", "factor( factorial(");
    expect("FAC", "factor( factorial(");
    expect("s", "solve( sum(");
    expect("det", "Det(");
    expect("q", "");
    expect("", "Det( diff( factor( factorial( fsolve( solve( sum("); /* no operators */

    complete_note_line("a:=5");
    complete_note_line("  f(x,y):=x+y");
    complete_note_line("sx := 2");
    complete_note_line("x+1");      /* no := */
    complete_note_line("2:=3");     /* not a name */
    complete_note_line("a:=6");     /* known */
    expect("a", "a");
    expect("f", "f( factor( factorial( fsolve(");
    expect("s", "sx solve( sum(");

    complete_note_line("f:=3"); /* not a function any more */
    expect("f", "f factor( factorial( fsolve(");

    complete_forget();
    expect("a", "");
    expect("f", "factor( factorial( fsolve(");

    completion_t one[1];
    if (complete_find("f", one, 1) != 3 || strcmp(one[0].name, "factor") != 0) {
        printf("FAIL max: the count, and only max written\n");
        failures++;
    }
    for (int i = 0; i < 136; i++) { /* the oldest go, and are said to */
        char line[16];
        snprintf(line, sizeof(line), "v%d:=1", i);
        complete_note_line(line);
    }
    expect("v0", "");
    expect("v135", "v135");
    if (complete_var_count() != 128 || strcmp(complete_var(0), "v8") != 0 || strcmp(complete_var(127), "v135") != 0) {
        printf("FAIL the names, the oldest first\n");
        failures++;
    }
    if (strcmp(complete_dropped(), "v0 v1 v2 v3 v4 v5 v6 v7") != 0) {
        printf("FAIL the names forgotten: %s\n", complete_dropped());
        failures++;
    }
    complete_note_line("averyveryverylongnameofavariable_123456:=1"); /* too long to keep */
    expect("avery", "");

    /* What a line stores: every name, the ways Giac stores one. */
    static const struct {
        const char *line, *want; /* names, a function's with "()" */
    } stores[] = {
            {"x:=5", "x"},
            {"f(x):=x^2", "f()"},
            {"g(x, y) := x*y", "g()"},
            {"a:=1;b:=2", "a b"},
            {"a:=b:=3", "a b"},
            {"5=>x", "x"},
            {"[1,2] => v", "v"},
            {"[p,q]:=[1,2]", "p q"},
            {"[ p , q ]:=[1,2]", "p q"},
            {"L[2]:=5", "L"},
            {"m[1,2]:=0", "m"},
            {"\"a:=1\"", ""},
            {"s:=\"x:=1\"", "s"},
            {"h(x):={local y; y:=x; return y}", "h() y"},
            {"x==5", ""},
            {"x>=5", ""},
            {"(1):=2", ""},
            {"averyveryverylongnameofavariable_123456:=1", ""},
    };
    for (size_t i = 0; i < sizeof(stores) / sizeof(stores[0]); i++) {
        complete_stored_t found[16];
        int n = complete_stored(stores[i].line, found, 16);
        char got[128] = "";
        for (int k = 0; k < n; k++) {
            strcat(got, k > 0 ? " " : "");
            strcat(got, found[k].name);
            strcat(got, found[k].call ? "()" : "");
        }
        if (strcmp(got, stores[i].want) != 0) {
            printf("FAIL stored by %s: got \"%s\", want \"%s\"\n", stores[i].line, got, stores[i].want);
            failures++;
        }
    }

    /* where the name before the cursor starts */
    static const struct {
        const char *line;
        int pos, want;
    } starts[] = {{"2x", 2, 1}, {"fac", 3, 0}, {"x+", 2, -1}, {"", 0, -1}, {"a_b1", 4, 0}, {"12", 2, -1},
                  {"sin(x", 5, 4}, {"factor(x", 3, 0}, {"_x", 2, 1}};
    for (size_t i = 0; i < sizeof(starts) / sizeof(starts[0]); i++)
        if (complete_name_start(starts[i].line, starts[i].pos) != starts[i].want) {
            printf("FAIL name start: %s at %d\n", starts[i].line, starts[i].pos);
            failures++;
        }

    printf(failures ? "%d failed\n" : "complete: all passed\n", failures);
    return failures != 0;
}
