/* What each stored name holds, for a save as memory runs out (held.h).
 * Moved from session_store.c (Nov 30 2026) so it runs in a test: only the
 * hardware ran it, and a purged variable came back after such a save. */
#include "held.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "complete.h"
#include "session.h"

/* Values up to HOLD_MAX: they sit on the heap all the time, for a save
 * that's rare. */
#define HOLD_MAX 4096
static char *texts[SESSION_DEFS_MAX];
static int text_count;

/* The names with a value but none held (over HOLD_MAX, or no memory for
 * it): a save as memory runs out names them (s->not_kept), as the one at
 * a leave does. They went unsaid (Nov 30 2026: a 2000-item list stored,
 * then memory ran out: gone after the restart, nothing said). 16 at most,
 * the oldest forgotten. */
#define UNHELD_MAX 16
static char unheld[UNHELD_MAX][COMPLETE_NAME_LEN];
static int unheld_count;

bool held_definition(const char *name, const char *value, char **text) {
    size_t size = strlen(name) + strlen(value) + 4;
    if ((*text = malloc(size)) == NULL)
        return false;
    if (!session_definition(name, value, *text, size)) {
        free(*text);
        *text = NULL;
    }
    return true;
}

static void unheld_remove(const char *name) {
    for (int i = 0; i < unheld_count; i++)
        if (strcmp(unheld[i], name) == 0) {
            memmove(unheld + i, unheld + i + 1, sizeof(unheld[0]) * (size_t) (unheld_count - i - 1));
            unheld_count--;
            return;
        }
}

static void unheld_add(const char *name) {
    unheld_remove(name);
    if (unheld_count == UNHELD_MAX) {
        memmove(unheld, unheld + 1, sizeof(unheld[0]) * (UNHELD_MAX - 1));
        unheld_count--;
    }
    snprintf(unheld[unheld_count++], sizeof(unheld[0]), "%s", name);
}

/* What's held for name let go: its text, its being unheld. */
static void let_go(const char *name) {
    char other[64];
    bool call;
    unheld_remove(name);
    for (int i = 0; i < text_count; i++)
        if (complete_definition(texts[i], other, sizeof(other), &call) && strcmp(other, name) == 0) {
            free(texts[i]);
            memmove(texts + i, texts + i + 1, sizeof(texts[0]) * (size_t) (text_count - i - 1));
            text_count--;
            return;
        }
}

void held_put(const char *text) {
    char name[64];
    bool call;
    if (!complete_definition(text, name, sizeof(name), &call))
        return;
    let_go(name);
    if (strlen(text) > HOLD_MAX + sizeof(name)) { /* one read back at the start */
        unheld_add(name);
        return;
    }
    if (text_count == SESSION_DEFS_MAX) { /* the oldest goes */
        free(texts[0]);
        memmove(texts, texts + 1, sizeof(texts[0]) * (SESSION_DEFS_MAX - 1));
        text_count--;
    }
    size_t n = strlen(text) + 1;
    char *kept = malloc(n);
    if (kept != NULL) {
        memcpy(kept, text, n);
        texts[text_count++] = kept;
    } else
        unheld_add(name);
}

void held_line(const char *line, held_value_fn value) {
    complete_stored_t found[16];
    /* What a purge removed let go, and everything after rm_all_vars(): a
     * save as memory ran out brought purge(x)'s x back, and named a purged
     * list as not kept (Nov 30 2026). */
    if (strstr(line, "rm_all_vars(") != NULL)
        held_forget();
    int gone = complete_purged(line, found, 16);
    for (int i = 0; i < gone; i++)
        let_go(found[i].name);
    int n = complete_stored(line, found, 16);
    for (int i = 0; i < n; i++) {
        const char *name = found[i].name;
        /* Too big to hold (or unset): the old value isn't held either, or a
         * save after memory ran out would bring it back (x:=5, x:=a long list). */
        let_go(name);
        char *v = value(name, HOLD_MAX), *text = NULL;
        if (v == NULL || !held_definition(name, v, &text)) /* too big, or no memory: a value, not held */
            unheld_add(name);
        else if (text != NULL)
            held_put(text);
        free(text);
        free(v);
    }
}

void held_forget(void) {
    while (text_count > 0)
        free(texts[--text_count]);
    unheld_count = 0;
}

int held_count(void) {
    return text_count;
}

const char *held_text(int i) {
    return texts[i];
}

int held_unheld_count(void) {
    return unheld_count;
}

const char *held_unheld(int i) {
    return unheld[i];
}
