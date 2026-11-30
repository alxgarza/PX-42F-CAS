/* session.c on a computer: packed and read back, too small, damaged, cut
 * at every length, blank flash. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "session.h"

static int failures;

static void check(bool ok, const char *what) {
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

static bool same(session_text_t t, const char *want) {
    return t.len == (int) strlen(want) && memcmp(t.text, want, (size_t) t.len) == 0;
}

static session_text_t text(const char *s) {
    return (session_text_t) {s, (int) strlen(s)};
}

int main(void) {
    static uint8_t slot[4096];
    giac_modes_t defaults = {0};
    defaults.digits = 12;
    defaults.newton = 40;

    session_t s = {0}, r;
    s.seq = 7;
    s.modes = defaults;
    s.modes.angle = 1;
    s.modes.exact = 1;
    s.modes.epsilon = 1e-12;
    s.modes.probability = 1e-15;
    s.math_display = false;
    s.axis_mini = true;
    s.def_count = 2;
    s.defs[0] = text("a:=5");
    s.defs[1] = text("f(x):=x^2+1");
    s.history_count = 3;
    s.in[0] = text("1+1");
    s.out[0] = text("2");
    s.in[1] = text("2\x07"); /* the font's pi */
    s.out[1] = text("2*pi");
    s.in[2] = text("x\n");   /* a newline in a text: its length says where it ends */
    s.out[2] = text("");
    s.exact[1] = text("evalf(884279719003555/2^48)*pi"); /* ANS's, with every digit */

    size_t n = session_pack(&s, slot, sizeof(slot));
    check(n > 0, "packed");
    check(session_unpack(slot, sizeof(slot), &defaults, &r), "read back");
    check(r.seq == 7, "seq");
    check(r.modes.angle == 1 && r.modes.exact == 1 && r.modes.digits == 12 && r.modes.newton == 40, "the ints");
    check(r.modes.epsilon == 1e-12 && r.modes.probability == 1e-15, "the doubles exactly");
    check(!r.math_display, "math display");
    check(r.axis_mini, "the axis numbers' font");
    check(!r.restarted, "not a restart's");
    s.restarted = true;
    check(session_pack(&s, slot, sizeof(slot)) > 0 && session_unpack(slot, sizeof(slot), &defaults, &r) && r.restarted,
          "a restart's");
    s.restarted = false;
    n = session_pack(&s, slot, sizeof(slot));
    session_unpack(slot, sizeof(slot), &defaults, &r); /* r's texts point into the slot */
    check(r.def_count == 2 && same(r.defs[0], "a:=5") && same(r.defs[1], "f(x):=x^2+1"), "definitions");
    check(r.history_count == 3 && same(r.in[1], "2\x07") && same(r.out[1], "2*pi"), "the stack");
    check(same(r.in[2], "x\n") && same(r.out[2], ""), "a newline, an empty answer");
    check(r.exact[0].len == 0 && same(r.exact[1], "evalf(884279719003555/2^48)*pi") && r.exact[2].len == 0,
          "an answer's exact text, and none where there was none");

    /* Every damaged byte and every cut is refused. */
    for (size_t i = 0; i < n; i++) {
        slot[i] ^= 0x5A;
        check(!session_unpack(slot, sizeof(slot), &defaults, &r), "a damaged byte refused");
        slot[i] ^= 0x5A;
        if (failures)
            break;
    }
    for (size_t cut = 0; cut < n; cut++) {
        uint8_t part[4096];
        memset(part, 0xFF, sizeof(part)); /* the rest as erased flash */
        memcpy(part, slot, cut);
        check(!session_unpack(part, sizeof(part), &defaults, &r), "a cut slot refused");
        if (failures)
            break;
    }
    memset(slot, 0xFF, sizeof(slot));
    check(!session_unpack(slot, sizeof(slot), &defaults, &r), "blank flash");

    /* Too small for everything: the oldest stack entries go first. */
    size_t room = session_pack(&s, slot, sizeof(slot)) - 1;
    n = session_pack(&s, slot, room);
    check(n > 0 && n <= room, "fits by dropping");
    check(session_unpack(slot, room, &defaults, &r) && r.history_count < 3 && r.def_count == 2 &&
                  same(r.out[r.history_count - 1], ""),
          "the newest entries and every definition kept");
    check(session_pack(&s, slot, 30) == 0, "too small even for the settings");

    /* What a definition is saved as, from the value Giac prints. */
    char def[64];
    check(session_definition("b", "2", def, sizeof(def)) && strcmp(def, "b:=2") == 0, "a value");
    check(session_definition("b", "a+1", def, sizeof(def)) && strcmp(def, "b:=a+1") == 0, "a formula, as held");
    check(session_definition("f", " (x)->x^2+1", def, sizeof(def)) && strcmp(def, "f(x):=x^2+1") == 0,
          "a function, as Giac prints it (a space first)");
    check(session_definition("g", "(x,y)->(x+y)*2", def, sizeof(def)) && strcmp(def, "g(x,y):=(x+y)*2") == 0,
          "two arguments");
    check(session_definition("v", "(1+2)*x", def, sizeof(def)) && strcmp(def, "v:=(1+2)*x") == 0,
          "parentheses that aren't a function's");
    check(!session_definition("x", "x", def, sizeof(def)), "no value: not saved");
    check(!session_definition("n", "12345...", def, sizeof(def)), "a cut value: not saved");
    check(!session_definition("n", "", def, sizeof(def)), "nothing");
    check(!session_definition("b", "123456789", def, 8), "too long for out");

    /* Decimals written exactly: read back (M, then times or over 2^K) the same. */
    const double doubles[] = {3.141592653589793, 1.5, 2.0, -0.1, 1e-20, 6.02214076e23, 1e308, 5e-324, 0.0,
                              1.0 / 3, -123456789.125};
    for (size_t i = 0; i < sizeof(doubles) / sizeof(doubles[0]); i++) {
        char t[40], *end;
        session_double(doubles[i], t);
        double back = 0;
        if (strcmp(t, "0.0") == 0)
            back = 0;
        else if (strncmp(t, "evalf(", 6) == 0) {
            long long m = strtoll(t + 6, &end, 10);
            bool over = *end == '/';
            int k = atoi(end + 3);
            back = ldexp((double) m, over ? -k : k);
            check(strncmp(end + 1, "2^", 2) == 0 && t[strlen(t) - 1] == ')', "evalf(M/2^K)'s shape");
        }
        if (back != doubles[i])
            printf("  %.17g written %s\n", doubles[i], t);
        check(back == doubles[i], "a decimal read back the same");
    }
    char t[40];
    session_double(1.5, t);
    check(strcmp(t, "evalf(3/2^1)") == 0, "1.5 short");
    session_double(-0.1, t);
    check(strcmp(t, "evalf(-3602879701896397/2^55)") == 0, "-0.1");

    printf(failures ? "%d failed\n" : "session: all passed\n", failures);
    return failures != 0;
}
