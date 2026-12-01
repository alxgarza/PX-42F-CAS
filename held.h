#ifndef HELD_H
#define HELD_H

#include <stdbool.h>
#include <stddef.h>

/* What each stored name holds, kept up to date after each line: what the
 * session's save has when Giac can't be asked (memory has run out). The
 * definitions' texts (name:=value) up to 4 KB, held on the heap; the names
 * with a bigger value (or none held for lack of memory), so that save can
 * name them. No hardware, no Giac: tests/test_held.c runs it on a
 * computer, with its own value(). */

/* What a name holds, printed so name:=it reads back the same (Giac's:
 * giac_bridge_value()), malloc'd; NULL when longer than max (or stopped,
 * or no memory). The name itself when it holds nothing. */
typedef char *(*held_value_fn)(const char *name, size_t max);

/* name:=value for a value printed so, malloc'd into *text: false if
 * there's no memory for it; *text NULL if there's nothing to save. */
bool held_definition(const char *name, const char *value, char **text);

/* A definition's text (name:=value, as read back at the start) held: its
 * name's earlier one let go; too big to hold, the name noted instead. */
void held_put(const char *text);

/* A line evaluated: what the names it stores (complete_stored()) hold
 * now, asked of value() and held; what it purges (complete_purged()), or
 * all after rm_all_vars(), let go. */
void held_line(const char *line, held_value_fn value);

/* All forgotten (CLV). */
void held_forget(void);

/* The texts held, the oldest first. */
int held_count(void);
const char *held_text(int i);

/* The names with a value not held, the oldest first (16 at most). */
int held_unheld_count(void);
const char *held_unheld(int i);

#endif
