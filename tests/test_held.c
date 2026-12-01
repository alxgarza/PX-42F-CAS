/* held.c on a computer: what a save as memory runs out would have after
 * each line, with a table standing in for Giac's variables. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "held.h"

/* complete.c's command names: none needed here. */
int giac_bridge_name_count(void) {
    return 0;
}

const char *giac_bridge_name(int i) {
    (void) i;
    return "";
}

/* Giac's variables: name, value as printed; a value of "BIG" is longer
 * than any max. */
static struct {
    char name[16], value[64];
} vars[16];
static int var_count;

static void set(const char *name, const char *value) {
    for (int i = 0; i < var_count; i++)
        if (strcmp(vars[i].name, name) == 0) {
            snprintf(vars[i].value, sizeof(vars[i].value), "%s", value);
            return;
        }
    snprintf(vars[var_count].name, sizeof(vars[0].name), "%s", name);
    snprintf(vars[var_count++].value, sizeof(vars[0].value), "%s", value);
}

static void unset(const char *name) {
    for (int i = 0; i < var_count; i++)
        if (strcmp(vars[i].name, name) == 0) {
            vars[i] = vars[--var_count];
            return;
        }
}

static char *copy(const char *s) {
    char *p = malloc(strlen(s) + 1);
    strcpy(p, s);
    return p;
}

/* As giac_bridge_value(): the value, the name if none, NULL if too long. */
static char *value(const char *name, size_t max) {
    (void) max;
    for (int i = 0; i < var_count; i++)
        if (strcmp(vars[i].name, name) == 0)
            return strcmp(vars[i].value, "BIG") == 0 ? NULL : copy(vars[i].value);
    return copy(name);
}

static int failures;

/* What's held, as "text text ... | unheld unheld ...". */
static void expect(const char *after, const char *want) {
    char got[256] = "";
    for (int i = 0; i < held_count(); i++) {
        strcat(got, i > 0 ? " " : "");
        strcat(got, held_text(i));
    }
    strcat(got, " |");
    for (int i = 0; i < held_unheld_count(); i++) {
        strcat(got, " ");
        strcat(got, held_unheld(i));
    }
    if (strcmp(got, want) != 0) {
        printf("FAIL after %s: got \"%s\", want \"%s\"\n", after, got, want);
        failures++;
    }
}

/* A line evaluated: Giac's variables changed as it would, then held.c told. */
static void line(const char *text) {
    held_line(text, value);
}

int main(void) {
    set("x", "5");
    line("x:=5");
    expect("x:=5", "x:=5 |");
    set("f", " (x)->x^2");
    line("f(x):=x^2");
    expect("f(x):=x^2", "x:=5 f(x):=x^2 |");
    set("x", "7");
    line("x:=7");
    expect("x:=7", "f(x):=x^2 x:=7 |");
    set("L", "BIG");
    line("L:=seq(k,k,1,2000)");
    expect("a list too big to hold", "f(x):=x^2 x:=7 | L");
    set("L", "[1]");
    line("L:=[1]");
    expect("L small again", "f(x):=x^2 x:=7 L:=[1] |");
    set("a", "1");
    set("b", "2");
    line("a:=1;b:=2");
    expect("two in a line", "f(x):=x^2 x:=7 L:=[1] a:=1 b:=2 |");

    /* purge: what it removed is neither held nor named (a save as memory
     * ran out brought x back as 7, and named a purged list) */
    unset("x");
    line("purge(x)");
    expect("purge(x)", "f(x):=x^2 L:=[1] a:=1 b:=2 |");
    set("M", "BIG");
    line("M:=seq(k,k,1,3000)");
    unset("M");
    unset("a");
    line("purge(M, a)");
    expect("purge(M, a)", "f(x):=x^2 L:=[1] b:=2 |");

    /* read back at the start, a big one: named, not held */
    char big[5000];
    memset(big, '1', sizeof(big) - 1);
    memcpy(big, "N:=", 3);
    big[sizeof(big) - 1] = 0;
    held_put(big);
    expect("a big one read back", "f(x):=x^2 L:=[1] b:=2 | N");

    held_forget();
    expect("CLV", " |");

    printf(failures ? "%d failed\n" : "held: all passed\n", failures);
    return failures != 0;
}
