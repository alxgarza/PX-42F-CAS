#ifndef GIAC_BRIDGE_H
#define GIAC_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Giac for the CAS program's C screen (cas_main.c): one context for the
 * session, in Xcas syntax (x^2, not Python's x**2). */
void giac_bridge_init(void);

/* Evaluates the line, as Xcas's command line does, and writes the answer
 * as text into out (size at least 4). A very long answer is cut to fit and
 * ends in "...". Its time in ms. */
uint32_t giac_bridge_eval(const char *line, char *out, size_t size);

/* The last giac_bridge_eval() gave no answer: an error (Giac's, as a
 * string with subtype -1: out is its message, without quotes), or stopped
 * (EXIT: "Stopped (EXIT)"). */
bool giac_bridge_failed(void);

/* The program's own (cas_main.c): memory ran out even after the reserve
 * kept for it was given up (giac_bridge.cpp). Saves what it can without
 * Giac and restarts; doesn't return. */
void giac_bridge_out_of_memory(void) __attribute__((noreturn));

/* The last giac_bridge_eval()'s answer whole, for ANS: its decimals with
 * 17 digits (the answer shown keeps Digits' digits), or not cut at size
 * (the answer shown was); malloc'd and the caller's now. NULL when it's the
 * answer shown, or over 16 KB. */
char *giac_bridge_take_exact(void);

/* A saved definition (name:=value) stored again: exact and at level 1,
 * as giac_bridge_value() wrote it, whatever Exact and Recursive Evaluation
 * say. Its answer into out. */
void giac_bridge_restore(const char *text, char *out, size_t size);

/* What a name holds, as giac_bridge_eval() writes it: eval(name,1) (not
 * evaluated again: b:=a+1 with a unset holds a+1), decimals with every
 * digit (answers show 9), so that name:=it reads back the same. Whole,
 * malloc'd and the caller's; NULL when longer than max characters, holding
 * an integer too long to print (over 10000 digits), stopped (EXIT) or no
 * memory. Until Nov 30 2026 it was cut at the answer's 4096
 * and a longer value wasn't saved, unsaid: a 1000-item list was lost. */
char *giac_bridge_value(const char *name, size_t max);

/* Giac's settings for the session (SHIFT then MODES), as the HP Prime's
 * CAS Settings name them. */
typedef struct {
    int angle;        /* 0 radians, 1 degrees, 2 grads (angle_mode) */
    int format;       /* numbers: 0 standard, 1 scientific, 2 engineering (scientific_format) */
    int digits;       /* the decimals' significant digits (decimal_digits) */
    int integers;     /* 0 decimal, 1 hex, 2 octal, 3 binary (integer_format 10 16 8 2) */
    int simplify;     /* 0 none, 1 minimum (regroup), 2 maximum (simplify): autosimplify */
    int exact;        /* not approx_mode */
    int complex;      /* complex_mode: complex results (solve, factor), as the HP Prime's Complex */
    int sqrt;         /* withsqrt: quadratics factored with square roots */
    int use_i;        /* the CAS's own, not Giac's: a lone capital I typed is i (line_to_giac()) */
    int principal;    /* not all_trig_sol: trig equations' principal solution */
    int increasing;   /* increasing_power: polynomials lowest power first */
    int rec_eval;     /* eval_level */
    int rec_replace;  /* prog_eval_level_val */
    int rec_function; /* MAX_RECURSION_LEVEL */
    double epsilon;   /* below it, a number counts as 0 (epsilon) */
    double probability; /* a probabilistic answer's chance of being wrong (proba_epsilon) */
    int newton;       /* Newton's method's steps (NEWTON_DEFAULT_ITERATION) */
} giac_modes_t;
void giac_bridge_get_modes(giac_modes_t *m);
void giac_bridge_set_modes(const giac_modes_t *m);

/* Giac's command names, sorted as strcmp() sorts them (its lexer's own
 * table, in flash, less the aliases -- factoriser is factor in French --
 * and the capitalized inert forms, Factor): the count, and the i-th. */
int giac_bridge_name_count(void);
const char *giac_bridge_name(int i);

/* Curves for a graph, when the graph's own evaluator can't read them:
 * curve i (0-3) from Giac's text of a function of x (false: it isn't
 * one), and its value at x (NAN where it has none, or isn't real). */
bool giac_bridge_fn_set(int i, const char *text);
double giac_bridge_fn_at(int i, double x);

/* The heap: in use now, and the most during the last evaluation, in bytes. */
void giac_bridge_heap(uint32_t *in_use, uint32_t *peak);

#ifdef __cplusplus
}
#endif

#endif
