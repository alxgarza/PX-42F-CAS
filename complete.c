/* Completing names (complete.h). Giac's VARS() lists nothing in this
 * build, so the variables are the ones this program saw stored. */
#include "complete.h"

#include <ctype.h>
#include <string.h>

#include "giac_bridge.h"

/* 32 until Nov 30 2026: the 33rd stored name's oldest was forgotten, and
 * not saved, unsaid (session_store.c saves these names' values) */
#define VARS_MAX 128
#define VAR_LEN  32

static struct {
    char name[VAR_LEN];
    bool call;
} vars[VARS_MAX];
static int var_count;
static char dropped[96];

static bool name_start(char c) {
    return isalpha((unsigned char) c) || c == '_';
}

static bool name_char(char c) {
    return isalnum((unsigned char) c) || c == '_';
}

static bool starts_with(const char *name, const char *prefix) {
    for (; *prefix != 0; name++, prefix++)
        if (tolower((unsigned char) *name) != tolower((unsigned char) *prefix))
            return false;
    return true;
}

int complete_name_start(const char *line, int pos) {
    int start = pos;
    while (start > 0 && name_char(line[start - 1]))
        start--;
    while (start < pos && !isalpha((unsigned char) line[start]))
        start++;
    return start < pos ? start : -1;
}

int complete_find(const char *prefix, completion_t *out, int max) {
    int n = 0;
    for (int i = 0; i < var_count; i++)
        if (starts_with(vars[i].name, prefix)) {
            if (n < max)
                out[n] = (completion_t) {vars[i].name, vars[i].call};
            n++;
        }
    int count = giac_bridge_name_count();
    for (int i = 0; i < count; i++) {
        const char *name = giac_bridge_name(i);
        /* Its table also holds operators (+, %, ...): names only. */
        if (!name_start(name[0]) || !starts_with(name, prefix))
            continue;
        if (n < max)
            out[n] = (completion_t) {name, true};
        n++;
    }
    return n;
}

bool complete_definition(const char *line, char *name, int size, bool *call) {
    while (*line == ' ')
        line++;
    if (!name_start(*line))
        return false;
    int len = 0;
    while (name_char(line[len]) && len < size - 1) {
        name[len] = line[len];
        len++;
    }
    if (name_char(line[len])) /* too long */
        return false;
    name[len] = 0;
    const char *rest = line + len;
    *call = *rest == '(';
    if (*call) /* f(x, y) */
        rest = strchr(rest, ')') != NULL ? strchr(rest, ')') + 1 : rest;
    while (*rest == ' ')
        rest++;
    return strncmp(rest, ":=", 2) == 0;
}

void complete_note_line(const char *line) {
    char name[VAR_LEN];
    bool call;
    if (!complete_definition(line, name, VAR_LEN, &call))
        return;
    for (int i = 0; i < var_count; i++)
        if (strcmp(vars[i].name, name) == 0) {
            vars[i].call = call;
            return;
        }
    if (var_count == VARS_MAX) { /* the oldest goes, and is said to (complete_dropped()) */
        size_t n = strlen(dropped), len = strlen(vars[0].name);
        if (n + len + 2 <= sizeof(dropped)) {
            if (n > 0)
                dropped[n++] = ' ';
            memcpy(dropped + n, vars[0].name, len + 1);
        }
        memmove(vars, vars + 1, sizeof(vars[0]) * (VARS_MAX - 1));
        var_count--;
    }
    strcpy(vars[var_count].name, name);
    vars[var_count].call = call;
    var_count++;
}

int complete_var_count(void) {
    return var_count;
}

const char *complete_var(int i) {
    return vars[i].name;
}

const char *complete_dropped(void) {
    return dropped;
}

void complete_forget(void) {
    var_count = 0;
    dropped[0] = 0;
}
