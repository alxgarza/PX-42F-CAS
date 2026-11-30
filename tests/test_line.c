/* line.c on a computer: the line made into Giac's text (pi, ANS, I,
 * not-equal), the 0 put back before a decimal point, and CHS. */
#include <stdio.h>
#include <string.h>

#include "line.h"

static int failures;

static void giac(const char *in, const char *ans, bool use_i, const char *want) {
    char out[128];
    bool ok = line_to_giac(in, ans, use_i, out, sizeof(out));
    if (!ok || strcmp(out, want) != 0) {
        printf("FAIL giac %s -> %s (ok %d), want %s\n", in, out, ok, want);
        failures++;
    }
}

static void refused(const char *in, const char *ans, size_t size, const char *what) {
    char out[128];
    if (line_to_giac(in, ans, false, out, size)) {
        printf("FAIL %s: %s taken\n", what, in);
        failures++;
    }
}

static void zeros(const char *in, size_t size, const char *want) {
    char s[64];
    strcpy(s, in);
    line_leading_zeros(s, size);
    if (strcmp(s, want) != 0) {
        printf("FAIL zeros %s -> %s, want %s\n", in, s, want);
        failures++;
    }
}

static void negated(const char *was, int max, const char *want) {
    char out[64];
    line_negated(was, out, max);
    if (strcmp(out, want) != 0) {
        printf("FAIL negated %s -> %s, want %s\n", was, out, want);
        failures++;
    }
}

int main(void) {
    /* pi: "*" where it touches a number, a name, pi or a parenthesis */
    giac("2" PI, "0", false, "2*pi");
    giac(PI "x", "0", false, "pi*x");
    giac(PI PI, "0", false, "pi*pi");
    giac(PI "(x)", "0", false, "pi*(x)");
    giac("(x)" PI, "0", false, "(x)*pi");
    giac("sin(" PI "/2)", "0", false, "sin(pi/2)");
    giac("x" NE "2", "0", false, "x!=2");
    /* ANS: the last answer in parentheses; not inside a name */
    giac("ANS+1", "5", false, "(5)+1");
    giac("2ANS", "5", false, "2*(5)");
    giac("ANS(x)", "5", false, "(5)*(x)");
    giac("ANS" PI, "x+1", false, "(x+1)*pi");
    giac("TRANS", "5", false, "TRANS");
    giac("ANS2", "5", false, "ANS2");
    giac("-ANS", "0", false, "-(0)");
    giac("Ans * 5", "3*x+2*i", false, "(3*x+2*i) * 5"); /* any case: Giac's own Ans is undef here */
    giac("ans^2", "7", false, "(7)^2");
    giac("answer+trans", "7", false, "answer+trans");
    /* I with Use i, alone */
    giac("56+8I", "0", true, "56+8i");
    giac("56+8I", "0", false, "56+8I");
    giac("Ix+I2", "0", true, "Ix+I2");
    giac("I", "0", true, "i");
    giac("3*I", "0", true, "3*i");
    giac("x2I+aI", "0", true, "x2I+aI");
    giac("1.5I", "0", true, "1.5i");
    /* an ANS that can't be used: cut, or too long for out */
    refused("ANS+1", "12345...", 128, "a cut answer");
    refused("ANS+1", "1234567890", 12, "an answer too long for out");
    /* too long for out otherwise: cut, inside out */
    char small[8];
    line_to_giac("1234567890" PI, "0", false, small, sizeof(small));
    if (strlen(small) >= sizeof(small)) {
        printf("FAIL cut: %s\n", small);
        failures++;
    }
    if (!line_answer_cut("123...") || line_answer_cut("1.5") || line_answer_cut("..")) {
        printf("FAIL line_answer_cut\n");
        failures++;
    }

    /* the 0 before a decimal point */
    zeros(".5", 64, "0.5");
    zeros("-.5", 64, "-0.5");
    zeros("[.5,.25]", 64, "[0.5,0.25]");
    zeros("x+.333333333", 64, "x+0.333333333");
    zeros("1.5", 64, "1.5");
    zeros("x.5", 64, "x.5");
    zeros("\".5\"", 64, "\".5\"");
    zeros("1..5", 64, "1..5");
    zeros(".5e-3", 64, "0.5e-3");
    zeros(".5", 3, ".5"); /* no room: as it was */

    /* CHS */
    negated("x", 400, "-x");
    negated("-x", 400, "x");
    negated("x+1", 400, "-(x+1)");
    negated("-(x+1)", 400, "x+1");
    negated("-(x)+(y)", 400, "-(-(x)+(y))");
    negated("1e-5", 400, "-1e-5");
    negated("-1e-5", 400, "1e-5");
    negated("x=2", 400, "-(x=2)");
    negated("[1,2]", 400, "-[1,2]");
    negated("sin(x-1)", 400, "-sin(x-1)");
    negated("x" NE "2", 400, "-(x" NE "2)");
    negated("abc", 3, "abc");       /* no room for the - */
    negated("a+b", 5, "a+b");       /* none for -( ) */
    negated("a+b", 6, "-(a+b)");

    printf(failures ? "%d failed\n" : "line: all passed\n", failures);
    return failures != 0;
}
