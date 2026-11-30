#ifndef LINE_TEXT_H
#define LINE_TEXT_H

#include <stdbool.h>
#include <stddef.h>

/* The line typed, made into what Giac reads, and what comes back made
 * into what's shown. No hardware: tests/test_line.c runs it on a computer. */

/* pi is typed as the font's pi (code 7), one character, and given to Giac
 * as "pi"; not-equal the same way, the font's code 12, Giac's "!=". */
#define PI "\x07"
#define NE "\x0c"

/* in as Giac reads it, into out (size bytes): pi as "pi", with "*" where it
 * touches a number, a name, another pi or a parenthesis ("2pi" isn't
 * Giac's); NE as "!="; with use_i (Use i), a lone I (ALPHA's capitals) as i;
 * ANS (Ans, ans: any case) as ans (the last answer, "0" if none) in
 * parentheses. Too long for
 * out: cut, and Giac says what's wrong with it. False if it uses an ans
 * that was cut (line_answer_cut()) or doesn't fit: a wrong number, not one
 * to go on with. */
bool line_to_giac(const char *in, const char *ans, bool use_i, char *out, size_t size);

/* An answer cut short: giac_bridge_eval() ends one too long in "...". */
bool line_answer_cut(const char *answer);

/* Giac prints decimals without the 0 before the point (.333333333): put
 * back wherever a point starts a number, outside strings, as far as size
 * has room. */
void line_leading_zeros(char *s, size_t size);

/* CHS: was with its sign changed, into out (max characters at most, and
 * the 0): -(...) around it, a lone - in front, or taken off again. Too
 * long to change: was as it is. */
void line_negated(const char *was, char *out, int max);

#endif
