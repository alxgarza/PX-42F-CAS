/* console.c on a computer: characters fed in as a terminal sends them,
 * what it writes back and the lines it gives checked. */
#include <stdio.h>
#include <string.h>

#include "console.h"

static const char *const giac_names[] = {"factor", "factorial", "fsolve", "solve", "sum"};

int giac_bridge_name_count(void) {
    return (int) (sizeof(giac_names) / sizeof(giac_names[0]));
}

const char *giac_bridge_name(int i) {
    return giac_names[i];
}

static char written[4096];

static void write_out(const char *s) {
    strncat(written, s, sizeof(written) - strlen(written) - 1);
}

static int failures;

/* Feeds keys; the last line given back (or ""), and what was written. */
static const char *feed(const char *keys) {
    static char got[512];
    got[0] = 0;
    written[0] = 0;
    for (const unsigned char *k = (const unsigned char *) keys; *k != 0; k++) {
        const char *line = console_feed(*k);
        if (line != NULL)
            strcpy(got, line);
    }
    return got;
}

static void expect(const char *what, const char *got, const char *want) {
    if (strcmp(got, want) != 0) {
        printf("FAIL %s: got \"%s\", want \"%s\"\n", what, got, want);
        failures++;
    }
}

static void expect_written(const char *what, const char *want) {
    if (strstr(written, want) == NULL) {
        printf("FAIL %s: \"%s\" not in \"%s\"\n", what, want, written);
        failures++;
    }
}

int main(void) {
    console_init(write_out);

    expect("a line", feed("1+2\r"), "1+2");
    expect_written("echoed", "1+2\n");
    expect("CRLF is one ENTER", feed("x\r\n"), "x");
    expect("an empty line", feed("\r"), "");
    expect_written("the prompt again", "> ");

    expect("BSP", feed("12\x7f" "3\r"), "13");
    expect_written("BSP rubs out", "\b \b");
    expect("Ctrl-H", feed("12\b3\r"), "13");
    expect("Ctrl-U", feed("junk\x15ok\r"), "ok");

    expect("TAB, one", feed("fs\t\r"), "fsolve(");
    expect("TAB, case", feed("SOL\t\r"), "solve(");
    expect("TAB, as far as they agree", feed("fac\t\r"), "factor");
    feed("fact\t\t");
    expect_written("TAB again lists", "factor  factorial");
    expect("the line kept", feed("\r"), "factor");
    expect("TAB, none", feed("2q\t\r"), "2q");
    expect("TAB after a number: the name", feed("2fs\t\r"), "2fsolve(");

    expect("pi in", feed("2\xCF\x80\r"), "2\x07");
    expect("not equal in", feed("x\xE2\x89\xA0" "1\r"), "x\x0c" "1");
    feed("\xCF\x80");
    expect_written("pi out", "\xCF\x80");
    expect("other UTF-8 out", feed("\x15\xC3\xA9" "a\r"), "a");

    /* The lines before, newest first: 2pi was before x!=1 and a. */
    expect("up", feed("\x1b[A\r"), "a");
    expect("up twice", feed("\x1b[A\x1b[A\r"), "x\x0c" "1");
    expect("up, down: empty", feed("\x1b[A\x1b[B\r"), "");
    expect("other sequences", feed("\x1b[1;5C" "b\r"), "b");

    /* The cursor: left, right, Home, End; typing and BSP at it; TAB
     * completing the name before it, what's after it kept. */
    expect("insert in the middle", feed("1+3\x1b[D\x1b[D2*\r"), "12*+3");
    expect("BSP in the middle", feed("abcd\x1b[D\x1b[D\x7f\r"), "acd");
    expect("Home, End", feed("bc\x1b[Ha\x1b[Fd\r"), "abcd");
    expect("Ctrl-A, Ctrl-E", feed("bc\x01" "a\x05" "d\r"), "abcd");
    expect("left at the start, right at the end", feed("a\x1b[D\x1b[D\x1b[C\x1b[Cb\r"), "ab");
    expect("TAB at the cursor", feed("fs(x)\x1b[D\x1b[D\x1b[D\t\r"), "fsolve((x)");
    feed("ab\x1b[D");
    expect_written("the terminal's cursor put back", "\b");

    feed("\x15");
    expect("!COST ON", feed("!COST ON\r"), "");
    expect_written("said", "Costs shown.");
    console_answer("1+2", "3", true, 5, 4096, 8192);
    expect_written("the cost", "[5 ms; heap in use 4 KB, most 8 KB]");
    feed("!COST OFF\r");
    console_answer("1+2", "3", true, 5, 4096, 8192);
    if (strstr(written, "ms;") != NULL) {
        printf("FAIL !COST OFF: %s\n", written);
        failures++;
    }
    expect("!x is Giac's", feed("!x\r"), "!x");

    feed("ab");
    console_answer("2\x07", "2*pi", false, 1, 0, 0);
    expect_written("from the keys: shown, then the line typed back", "> 2\xCF\x80\n2*pi\n> ab");

    printf(failures ? "%d failed\n" : "console: all passed\n", failures);
    return failures != 0;
}
