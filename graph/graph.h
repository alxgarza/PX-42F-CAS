#ifndef GRAPH_H
#define GRAPH_H

#include <stdbool.h>

/* Graphs in the CAS: up to GRAPH_MAX curves y = f(x), with PX-Graph's
 * screen (graph.c): trace, zoom, pan, and roots, minimums, maximums,
 * crossings, integrals, slopes. */

#define GRAPH_MAX 4

typedef struct {
    const char *fn[GRAPH_MAX]; /* each curve as Giac prints it */
    int n;
    bool degrees, grads;       /* the CAS's angle (grads: Giac draws every curve) */
    /* Giac, for a curve expr.c can't read: set it up (false: not a curve),
     * then its value at x (NAN: none there). */
    bool (*giac_set)(int i, const char *text);
    double (*giac_at)(int i, double x);
    /* Out: what STO put on the stack ("" none), and its label. */
    char *push, *push_label;
    int push_size, label_size;
} graph_t;

/* The graph, till BACK/EXIT or STO: 0, or PX_KEY_QUIT (turn off). */
int graph_run(graph_t *g);

/* The axis numbers in the mini font (else the small): CAS Settings, and
 * +/- on the graph. */
extern bool graph_axis_mini;

/* The window's x for the next graph (plot(f, x=a..b)). */
void graph_set_x(double a, double b);

/* Giac's text as expr.c reads it (log, exponents), or false. */
bool graph_expr_text(const char *in, char *out, int size);

#endif
