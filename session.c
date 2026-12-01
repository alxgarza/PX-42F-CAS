/* The session's packing (session.h). A slot: "PXCS", the version, the
 * sequence number, the payload's length and the CRC-32 of those three and
 * the payload, then the payload:
 * records "T len\n" + len bytes + "\n" -- S a setting ("name value"), D a
 * definition, I and O a stack entry's line and answer, X that answer with
 * every digit (ANS's, when it holds a decimal; an older build skips it),
 * K the names whose values were too big to save (an older build skips it).
 * Settings by name, so a later version with more of them still reads this
 * one's. */
#include "session.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAGIC   "PXCS"
#define VERSION 1
#define HEADER  20

static uint32_t crc_bytes(uint32_t c, const uint8_t *p, size_t n) {
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return c;
}

/* The CRC-32 of the header's version, sequence and length, then the
 * payload: a damaged sequence number could make an old slot the newer. */
static uint32_t slot_crc(const uint8_t *slot, size_t n) {
    return ~crc_bytes(crc_bytes(0xFFFFFFFFu, slot + 4, 12), slot + HEADER, n);
}

static void put32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = (uint8_t) (v >> (8 * i));
}

static uint32_t get32(const uint8_t *p) {
    return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

/* The settings, by name: an int field's offset in giac_modes_t. */
static const struct {
    const char *name;
    size_t at;
} ints[] = {
        {"angle", offsetof(giac_modes_t, angle)},
        {"format", offsetof(giac_modes_t, format)},
        {"digits", offsetof(giac_modes_t, digits)},
        {"integers", offsetof(giac_modes_t, integers)},
        {"simplify", offsetof(giac_modes_t, simplify)},
        {"exact", offsetof(giac_modes_t, exact)},
        {"complex", offsetof(giac_modes_t, complex)},
        {"sqrt", offsetof(giac_modes_t, sqrt)},
        {"use_i", offsetof(giac_modes_t, use_i)},
        {"principal", offsetof(giac_modes_t, principal)},
        {"increasing", offsetof(giac_modes_t, increasing)},
        /* "eval_level", not "rec_eval": sessions saved before Nov 30 2026 hold
         * the 1 nobody chose (and that did nothing then), left out so 25 applies */
        {"eval_level", offsetof(giac_modes_t, rec_eval)},
        {"rec_replace", offsetof(giac_modes_t, rec_replace)},
        {"rec_function", offsetof(giac_modes_t, rec_function)},
        {"newton", offsetof(giac_modes_t, newton)},
};
#define INTS ((int) (sizeof(ints) / sizeof(ints[0])))

typedef struct {
    uint8_t *buf;
    size_t size, n;
    bool full;
} out_t;

static void record(out_t *o, char tag, const char *text, size_t len) {
    char head[16];
    int h = snprintf(head, sizeof(head), "%c %u\n", tag, (unsigned) len);
    if (o->full || o->n + (size_t) h + len + 1 > o->size) {
        o->full = true;
        return;
    }
    memcpy(o->buf + o->n, head, (size_t) h);
    memcpy(o->buf + o->n + h, text, len);
    o->buf[o->n + h + len] = '\n';
    o->n += (size_t) h + len + 1;
}

static void setting(out_t *o, const char *name, const char *value) {
    char text[48];
    int len = snprintf(text, sizeof(text), "%s %s", name, value);
    record(o, 'S', text, (size_t) len);
}

/* The payload, the history from entry first on: its length, or 0 if it
 * doesn't fit. */
static size_t payload(const session_t *s, int first, uint8_t *buf, size_t size) {
    out_t o = {buf, size, 0, false};
    char v[32];
    for (int i = 0; i < INTS; i++) {
        snprintf(v, sizeof(v), "%d", *(const int *) ((const char *) &s->modes + ints[i].at));
        setting(&o, ints[i].name, v);
    }
    snprintf(v, sizeof(v), "%.17g", s->modes.epsilon);
    setting(&o, "epsilon", v);
    snprintf(v, sizeof(v), "%.17g", s->modes.probability);
    setting(&o, "probability", v);
    setting(&o, "math", s->math_display ? "1" : "0");
    setting(&o, "axis_mini", s->axis_mini ? "1" : "0");
    if (s->restarted)
        setting(&o, "restarted", "1");
    if (s->not_kept[0] != 0)
        record(&o, 'K', s->not_kept, strlen(s->not_kept));
    for (int i = 0; i < s->def_count; i++)
        record(&o, 'D', s->defs[i].text, (size_t) s->defs[i].len);
    for (int i = first; i < s->history_count; i++) {
        record(&o, 'I', s->in[i].text, (size_t) s->in[i].len);
        record(&o, 'O', s->out[i].text, (size_t) s->out[i].len);
        if (s->exact[i].len > 0)
            record(&o, 'X', s->exact[i].text, (size_t) s->exact[i].len);
    }
    return o.full ? 0 : o.n;
}

void session_not_kept(session_t *s, const char *name, size_t len) {
    size_t n = strlen(s->not_kept);
    if (len == 0 || n + len + 2 > sizeof(s->not_kept))
        return;
    if (n > 0)
        s->not_kept[n++] = ' ';
    memcpy(s->not_kept + n, name, len);
    s->not_kept[n + len] = 0;
}

size_t session_pack(session_t *s, uint8_t *buf, size_t size) {
    if (size <= HEADER)
        return 0;
    while (true) {
        for (int first = 0; first <= s->history_count; first++) {
            size_t n = payload(s, first, buf + HEADER, size - HEADER);
            if (n == 0)
                continue;
            memcpy(buf, MAGIC, 4);
            put32(buf + 4, VERSION);
            put32(buf + 8, s->seq);
            put32(buf + 12, (uint32_t) n);
            put32(buf + 16, slot_crc(buf, n));
            return HEADER + n;
        }
        if (s->def_count == 0)
            return 0;
        /* Not even the definitions fit: the largest left out, named
         * (a definition starts with its name: x:=, f(x):=). */
        int big = 0;
        for (int i = 1; i < s->def_count; i++)
            if (s->defs[i].len > s->defs[big].len)
                big = i;
        session_not_kept(s, s->defs[big].text, strcspn(s->defs[big].text, ":("));
        s->defs[big] = s->defs[--s->def_count];
    }
}

bool session_unpack(const uint8_t *slot, size_t size, const giac_modes_t *defaults, session_t *s) {
    memset(s, 0, sizeof(*s));
    s->modes = *defaults;
    if (size < HEADER || memcmp(slot, MAGIC, 4) != 0 || get32(slot + 4) != VERSION)
        return false;
    uint32_t n = get32(slot + 12);
    if (n > size - HEADER || slot_crc(slot, n) != get32(slot + 16))
        return false;
    s->seq = get32(slot + 8);
    s->math_display = true;
    const char *p = (const char *) slot + HEADER, *end = p + n;
    while (p < end) {
        /* "T len\n" */
        char tag = *p;
        char *after;
        if (end - p < 4 || p[1] != ' ')
            return false;
        unsigned long len = strtoul(p + 2, &after, 10);
        if (after >= end || *after != '\n' || len > (unsigned long) (end - after - 2) || after[1 + len] != '\n')
            return false;
        const char *text = after + 1;
        if (tag == 'S') {
            char name[24], value[40];
            if (len < sizeof(name) + sizeof(value)) {
                char buf[64];
                memcpy(buf, text, len);
                buf[len] = 0;
                if (sscanf(buf, "%23s %39s", name, value) == 2) {
                    for (int i = 0; i < INTS; i++)
                        if (strcmp(name, ints[i].name) == 0)
                            *(int *) ((char *) &s->modes + ints[i].at) = atoi(value);
                    if (strcmp(name, "epsilon") == 0)
                        s->modes.epsilon = atof(value);
                    if (strcmp(name, "probability") == 0)
                        s->modes.probability = atof(value);
                    if (strcmp(name, "math") == 0)
                        s->math_display = atoi(value) != 0;
                    if (strcmp(name, "axis_mini") == 0)
                        s->axis_mini = atoi(value) != 0;
                    if (strcmp(name, "restarted") == 0)
                        s->restarted = atoi(value) != 0;
                }
            }
        } else if (tag == 'D' && s->def_count < SESSION_DEFS_MAX)
            s->defs[s->def_count++] = (session_text_t) {text, (int) len};
        else if (tag == 'I' && s->history_count < SESSION_HISTORY_MAX)
            s->in[s->history_count] = (session_text_t) {text, (int) len};
        else if (tag == 'O' && s->history_count < SESSION_HISTORY_MAX)
            s->out[s->history_count++] = (session_text_t) {text, (int) len};
        else if (tag == 'X' && s->history_count > 0) /* the answer before it, exactly */
            s->exact[s->history_count - 1] = (session_text_t) {text, (int) len};
        else if (tag == 'K' && len < sizeof(s->not_kept)) {
            memcpy(s->not_kept, text, len);
            s->not_kept[len] = 0;
        }
        p = text + len + 1;
    }
    return true;
}

bool session_definition(const char *name, const char *value, char *out, size_t size) {
    while (*value == ' ') /* a function's: " (x)->x^2" */
        value++;
    size_t n = strlen(value);
    if (n == 0 || strcmp(value, name) == 0 || (n >= 3 && strcmp(value + n - 3, "...") == 0))
        return false;
    if (value[0] == '(') { /* (x,y)->body: f(x,y):=body */
        int depth = 0;
        for (size_t i = 0; i < n; i++) {
            depth += value[i] == '(' ? 1 : value[i] == ')' ? -1 : 0;
            if (depth == 0) {
                if (strncmp(value + i + 1, "->", 2) == 0)
                    return snprintf(out, size, "%s%.*s:=%s", name, (int) i + 1, value, value + i + 3) < (int) size;
                break;
            }
        }
    }
    return snprintf(out, size, "%s:=%s", name, value) < (int) size;
}

