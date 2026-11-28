/* session.c on a computer: packed and read back, too small, damaged, cut
 * at every length, blank flash. */
#include <stdio.h>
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

    size_t n = session_pack(&s, slot, sizeof(slot));
    check(n > 0, "packed");
    check(session_unpack(slot, sizeof(slot), &defaults, &r), "read back");
    check(r.seq == 7, "seq");
    check(r.modes.angle == 1 && r.modes.exact == 1 && r.modes.digits == 12 && r.modes.newton == 40, "the ints");
    check(r.modes.epsilon == 1e-12 && r.modes.probability == 1e-15, "the doubles exactly");
    check(!r.math_display, "math display");
    check(r.axis_mini, "the axis numbers' font");
    check(r.def_count == 2 && same(r.defs[0], "a:=5") && same(r.defs[1], "f(x):=x^2+1"), "definitions");
    check(r.history_count == 3 && same(r.in[1], "2\x07") && same(r.out[1], "2*pi"), "the stack");
    check(same(r.in[2], "x\n") && same(r.out[2], ""), "a newline, an empty answer");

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

    printf(failures ? "%d failed\n" : "session: all passed\n", failures);
    return failures != 0;
}
