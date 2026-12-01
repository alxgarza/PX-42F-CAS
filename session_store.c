/* The session in the CAS's flash (session_store.h). Saved when the CAS is
 * left (the stack and definitions change all the time, and the flash has
 * no wear levelling), or as memory runs out; read at the start. */
#include "session_store.h"

#include <stdlib.h>
#include <string.h>

#include "pico/flash.h"
#include "hardware/flash.h"

#include "complete.h"
#include "display_fb.h"
#include "flash_layout.h"
#include "giac_bridge.h"
#include "held.h"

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
        if (!held_definition(name, value, &defs[n]))
            session_not_kept(s, name, strlen(name));
        else if (defs[n] != NULL)
            n++;
        free(value);
    }
    return n;
}

/* ===================== saving, reading ===================== */

void session_store_save(session_t *s, bool ask_giac) {
    s->seq = session_seq + 1;
    s->def_count = 0;
    char *defs[SESSION_DEFS_MAX];
    int def_count = ask_giac ? saved_definitions(defs, s) : 0;
    for (int i = 0; i < def_count; i++)
        s->defs[s->def_count++] = (session_text_t) {defs[i], (int) strlen(defs[i])};
    for (int i = 0; !ask_giac && i < held_count(); i++) /* Giac can't be asked: what's held */
        s->defs[s->def_count++] = (session_text_t) {held_text(i), (int) strlen(held_text(i))};
    if (!ask_giac) { /* what wasn't held: named, as saved_definitions() names what it can't save */
        const char *dropped = complete_dropped();
        session_not_kept(s, dropped, strlen(dropped));
        for (int i = 0; i < held_unheld_count(); i++)
            session_not_kept(s, held_unheld(i), strlen(held_unheld(i)));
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
