/* The session in the CAS's flash (session_store.h). Saved when the CAS is
 * left (the stack and definitions change all the time, and the flash has
 * no wear levelling), or as memory runs out; read at the start. */
#include "session_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/flash.h"
#include "hardware/flash.h"

#include "complete.h"
#include "display_fb.h"
#include "flash_layout.h"
#include "giac_bridge.h"

#define SLOT_SIZE (FLASH_CAS_SESSION_SIZE / 2)
static uint32_t session_seq;

static const uint8_t *slot(int i) {
    return (const uint8_t *) (XIP_BASE + FLASH_CAS_SESSION_OFFSET + (uint32_t) i * SLOT_SIZE);
}

typedef struct {
    uint32_t offset;
    const uint8_t *data;
    size_t len;
} flash_job_t;

static void flash_job(void *param) {
    const flash_job_t *j = param;
    flash_range_erase(j->offset, SLOT_SIZE);
    flash_range_program(j->offset, j->data, j->len);
}

/* ===================== the definitions ===================== */

/* name:=value for a value Giac printed (session_definition()), malloc'd
 * into *text: false if there's no memory for it; *text NULL if there's
 * nothing to save (the name unset). */
static bool definition(const char *name, const char *value, char **text) {
    size_t size = strlen(name) + strlen(value) + 4;
    if ((*text = malloc(size)) == NULL)
        return false;
    if (!session_definition(name, value, *text, size)) {
        free(*text);
        *text = NULL;
    }
    return true;
}

/* The variables and functions stored this session (complete.h remembers
 * their names) as what they hold now, name:=value (session_definition()):
 * replaying the lines that stored them could give another value (a:=1,
 * b:=a+1, a:=5: b is 2, not 6), or run a long one again. Their texts
 * malloc'd, into defs; how many. A value longer than a slot (or with no
 * memory to print it) is named in s->not_kept. */
static int saved_definitions(char **defs, session_t *s) {
    int n = 0;
    const char *dropped = complete_dropped();
    session_not_kept(s, dropped, strlen(dropped));
    for (int i = 0; i < complete_var_count() && n < SESSION_DEFS_MAX; i++) {
        const char *name = complete_var(i);
        char *value = giac_bridge_value(name, SLOT_SIZE);
        if (value == NULL) {
            session_not_kept(s, name, strlen(name));
            continue;
        }
        /* no memory for it (a 62 KB list, its print and two copies, was
         * left out unsaid): named too */
        if (!definition(name, value, &defs[n]))
            session_not_kept(s, name, strlen(name));
        else if (defs[n] != NULL)
            n++;
        free(value);
    }
    return n;
}

/* What each stored name holds, as saved_definitions() writes it, kept up
 * to date after each line that stores one: what a save has when Giac can't
 * be asked (memory has run out). Values up to HOLD_MAX: they sit on the
 * heap all the time, for a save that's rare. */
#define HOLD_MAX 4096
static char *def_texts[SESSION_DEFS_MAX];
static int def_text_count;

/* The names with a value but none held (over HOLD_MAX, or no memory for
 * it): a save as memory runs out names them (s->not_kept), as the one at
 * a leave does. They went unsaid (Nov 30 2026: a 2000-item list stored,
 * then memory ran out: gone after the restart, nothing said). 16 at most,
 * the oldest forgotten. */
#define UNHELD_MAX 16
static char unheld[UNHELD_MAX][32];
static int unheld_count;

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

/* The text held for name let go, if any. */
static void let_go(const char *name) {
    char other[64];
    bool call;
    unheld_remove(name);
    for (int i = 0; i < def_text_count; i++)
        if (complete_definition(def_texts[i], other, sizeof(other), &call) && strcmp(other, name) == 0) {
            free(def_texts[i]);
            memmove(def_texts + i, def_texts + i + 1, sizeof(def_texts[0]) * (size_t) (def_text_count - i - 1));
            def_text_count--;
            return;
        }
}

void session_store_hold(const char *text) {
    char name[64];
    bool call;
    if (!complete_definition(text, name, sizeof(name), &call))
        return;
    let_go(name);
    if (strlen(text) > HOLD_MAX + sizeof(name)) { /* one read back at the start */
        unheld_add(name);
        return;
    }
    if (def_text_count == SESSION_DEFS_MAX) { /* the oldest goes */
        free(def_texts[0]);
        memmove(def_texts, def_texts + 1, sizeof(def_texts[0]) * (SESSION_DEFS_MAX - 1));
        def_text_count--;
    }
    size_t n = strlen(text) + 1;
    char *kept = malloc(n);
    if (kept != NULL) {
        memcpy(kept, text, n);
        def_texts[def_text_count++] = kept;
    } else
        unheld_add(name);
}

void session_store_hold_value(const char *line) {
    complete_stored_t found[16];
    int n = complete_stored(line, found, 16);
    for (int i = 0; i < n; i++) {
        const char *name = found[i].name;
        /* Too big to hold (or unset): the old value isn't held either, or a
         * save after memory ran out would bring it back (x:=5, x:=a long list). */
        let_go(name);
        char *value = giac_bridge_value(name, HOLD_MAX), *text = NULL;
        if (value == NULL || !definition(name, value, &text)) /* too big, or no memory: a value, not held */
            unheld_add(name);
        else if (text != NULL)
            session_store_hold(text);
        free(text);
        free(value);
    }
}

void session_store_forget(void) {
    while (def_text_count > 0)
        free(def_texts[--def_text_count]);
    unheld_count = 0;
}

/* ===================== saving, reading ===================== */

void session_store_save(session_t *s, bool ask_giac) {
    s->seq = session_seq + 1;
    s->def_count = 0;
    char *defs[SESSION_DEFS_MAX];
    int def_count = ask_giac ? saved_definitions(defs, s) : 0;
    for (int i = 0; i < def_count; i++)
        s->defs[s->def_count++] = (session_text_t) {defs[i], (int) strlen(defs[i])};
    for (int i = 0; !ask_giac && i < def_text_count; i++)
        s->defs[s->def_count++] = (session_text_t) {def_texts[i], (int) strlen(def_texts[i])};
    if (!ask_giac) { /* what wasn't held: named, as saved_definitions() names what it can't save */
        const char *dropped = complete_dropped();
        session_not_kept(s, dropped, strlen(dropped));
        for (int i = 0; i < unheld_count; i++)
            session_not_kept(s, unheld[i], strlen(unheld[i]));
    }
    /* A slot's worth of RAM, or less if Giac's heap can't spare it: fewer
     * stack entries then. With none to spare (memory has run out), the
     * screen's: drawn again at the start. */
    static const size_t sizes[] = {SLOT_SIZE, 16 * 1024, 4 * 1024};
    uint8_t *buf = NULL;
    size_t size = 0;
    for (size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]) && buf == NULL; k++)
        buf = malloc(size = sizes[k]);
    bool screen = buf == NULL;
    if (screen) {
        buf = (uint8_t *) display_fb;
        size = FB_SIZE & ~(size_t) (FLASH_PAGE_SIZE - 1);
    }
    size_t n = session_pack(s, buf, size);
    if (n > 0) {
        size_t len = (n + FLASH_PAGE_SIZE - 1) & ~(size_t) (FLASH_PAGE_SIZE - 1);
        memset(buf + n, 0xFF, len - n);
        flash_job_t j = {FLASH_CAS_SESSION_OFFSET + (s->seq % 2) * SLOT_SIZE, buf, len};
        if (flash_safe_execute(flash_job, &j, 2000) == PICO_OK)
            session_seq = s->seq;
    }
    if (!screen)
        free(buf);
    for (int i = 0; i < def_count; i++)
        free(defs[i]);
}

const session_t *session_store_load(const giac_modes_t *defaults) {
    static session_t a, b;
    bool ok_a = session_unpack(slot(0), SLOT_SIZE, defaults, &a), ok_b = session_unpack(slot(1), SLOT_SIZE, defaults, &b);
    if (!ok_a && !ok_b)
        return NULL;
    const session_t *s = !ok_b || (ok_a && (int32_t) (a.seq - b.seq) > 0) ? &a : &b;
    session_seq = s->seq;
    return s;
}
