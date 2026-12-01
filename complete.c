/* Completing names (complete.h). Giac's VARS() lists nothing in this
 * build, so the variables are the ones this program saw stored. */
#include "complete.h"

#include <ctype.h>
#include <string.h>

#include "giac_bridge.h"

/* 32 until Nov 30 2026: the 33rd stored name's oldest was forgotten, and
 * not saved, unsaid (session_store.c saves these names' values) */
#define VARS_MAX 128
#define VAR_LEN  COMPLETE_NAME_LEN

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

/* out[n] from name..name+len, if it's a name that fits: n, or n + 1. */
static int add_stored(const char *name, int len, bool call, complete_stored_t *out, int n, int max) {
    if (n >= max || len <= 0 || len >= COMPLETE_NAME_LEN || !name_start(name[0]))
        return n;
    for (int k = 0; k < len; k++)
        if (!name_char(name[k]))
            return n;
    memcpy(out[n].name, name, (size_t) len);
    out[n].name[len] = 0;
    out[n].call = call;
    return n + 1;
}

/* Where the bracket closing at line[end] opens (open, close: "()" or "[]"),
 * or -1. */
static int opening(const char *line, int end, char open, char close) {
    int depth = 0;
    for (int k = end; k >= 0; k--) {
        depth += line[k] == close ? 1 : line[k] == open ? -1 : 0;
        if (depth == 0)
            return k;
    }
    return -1;
}

/* The name ending just before line[end] (spaces skipped): its start, or end. */
static int name_before(const char *line, int end) {
    int s = end;
    while (s > 0 && name_char(line[s - 1]))
        s--;
    return s;
}

int complete_stored(const char *line, complete_stored_t *out, int max) {
    int n = 0;
    bool quoted = false;
    for (int i = 0; line[i] != 0; i++) {
        if (line[i] == '"')
            quoted = !quoted;
        if (quoted)
            continue;
        if (line[i] == '=' && line[i + 1] == '>') { /* 5=>x */
            int a = i + 2;
            while (line[a] == ' ')
                a++;
            int b = a;
            while (name_char(line[b]))
                b++;
            n = add_stored(line + a, b - a, false, out, n, max);
            continue;
        }
        if (line[i] != ':' || line[i + 1] != '=')
            continue;
        int j = i;
        while (j > 0 && line[j - 1] == ' ')
            j--;
        if (j > 0 && line[j - 1] == ')') { /* f(x,y):= */
            int k = opening(line, j - 1, '(', ')');
            if (k > 0) {
                int s = name_before(line, k);
                n = add_stored(line + s, k - s, true, out, n, max);
            }
        } else if (j > 0 && line[j - 1] == ']') {
            int k = opening(line, j - 1, '[', ']');
            if (k > 0 && name_char(line[k - 1])) { /* L[2]:= changes L */
                int s = name_before(line, k);
                n = add_stored(line + s, k - s, false, out, n, max);
            } else if (k >= 0) /* [a,b]:= */
                for (int a = k + 1; a < j - 1;) {
                    while (a < j - 1 && (line[a] == ' ' || line[a] == ','))
                        a++;
                    int b = a;
                    while (b < j - 1 && line[b] != ',')
                        b++;
                    int e = b;
                    while (e > a && line[e - 1] == ' ')
                        e--;
                    n = add_stored(line + a, e - a, false, out, n, max);
                    a = b;
                }
        } else {
            int s = name_before(line, j);
            n = add_stored(line + s, j - s, false, out, n, max);
        }
    }
    return n;
}

int complete_purged(const char *line, complete_stored_t *out, int max) {
    int n = 0;
    bool quoted = false;
    for (int i = 0; line[i] != 0; i++) {
        if (line[i] == '"')
            quoted = !quoted;
        if (quoted || strncmp(line + i, "purge(", 6) != 0 || (i > 0 && name_char(line[i - 1])))
            continue;
        for (int a = i + 6; line[a] != 0 && line[a] != ')';) {
            while (line[a] == ' ' || line[a] == ',')
                a++;
            int b = a;
            while (line[b] != 0 && line[b] != ',' && line[b] != ')')
                b++;
            int e = b;
            while (e > a && line[e - 1] == ' ')
                e--;
            n = add_stored(line + a, e - a, false, out, n, max);
            a = b;
        }
    }
    return n;
}

/* name remembered (again: its call updated). */
static void note(const char *name, bool call) {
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

/* Only a line starting name:= counted until Nov 30 2026: a:=1;b:=2, 5=>x,
 * [p,q]:=[1,2] stored names that weren't saved, unsaid. */
void complete_note_line(const char *line) {
    complete_stored_t found[16];
    int n = complete_stored(line, found, 16);
    for (int i = 0; i < n; i++)
        note(found[i].name, found[i].call);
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
