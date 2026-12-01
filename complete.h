#ifndef COMPLETE_H
#define COMPLETE_H

#include <stdbool.h>

/* Completing the name being typed (▼ at a name, as PX-BASIC's TAB):
 * the variables and functions stored with := this session first, then
 * Giac's commands (giac_bridge_name()), each list in its own order. No
 * hardware here: tests/test_complete.c runs it on a computer. */

typedef struct {
    const char *name;
    bool call; /* a function: "(" goes after it */
} completion_t;

/* Where the name ending at pos in line starts (a name starts with a
 * letter: in 2x it's x), or -1 if none ends there. */
int complete_name_start(const char *line, int pos);

/* What starts with prefix (case not counted: FAC finds factor), up to max:
 * how many there are in all (more than max: only max written). */
int complete_find(const char *prefix, completion_t *out, int max);

/* The line stores something (x:=5, f(x):=x^2): its name into name (size
 * bytes, a longer one isn't), and whether it's a function. */
bool complete_definition(const char *line, char *name, int size, bool *call);

/* A name a line stores, and whether it's a function. */
#define COMPLETE_NAME_LEN 32
typedef struct {
    char name[COMPLETE_NAME_LEN];
    bool call;
} complete_stored_t;

/* The names line stores, up to max, into out: how many. Each name := (x:=,
 * f(x):=, a:=1;b:=2: both), each in [a,b]:=, L for L[2]:=, the name after
 * =>; not inside quotes. Names too long are left out. */
int complete_stored(const char *line, complete_stored_t *out, int max);

/* The names line purges (each in purge(a, b)), up to max: how many. */
int complete_purged(const char *line, complete_stored_t *out, int max);

/* A line evaluated: what it stores remembered (complete_stored(); f(x):=x^2
 * is the function f). */
void complete_note_line(const char *line);

/* The names remembered (the oldest first): how many, and the i-th. */
int complete_var_count(void);
const char *complete_var(int i);

/* The names forgotten as more than 128 were stored (the oldest go),
 * space-separated: their values aren't saved. */
const char *complete_dropped(void);

/* rm_all_vars(): the names remembered forgotten. */
void complete_forget(void);

#endif
