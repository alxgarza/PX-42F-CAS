#ifndef MATHVIEW_H
#define MATHVIEW_H

#include <stdbool.h>

/* Giac's answers drawn as math: fractions stacked, powers raised in the
 * small font, square roots, |x|, matrices in brackets. From the text Giac
 * prints (Xcas syntax), so it needs nothing of Giac's, and builds on a
 * computer for its test (tests/test_mathview.c). No hardware either: it
 * draws with display_set_pixel(). */

/* The size the answer takes as math, or false for text it doesn't know
 * (an error, a program, := ...) or one too deep: then it's shown as text. */
bool mathview_size(const char *text, int *w, int *h);

/* Draws it with its top left at x, y (after mathview_size() said yes). */
void mathview_draw(const char *text, int x, int y);

#endif
