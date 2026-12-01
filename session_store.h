#ifndef SESSION_STORE_H
#define SESSION_STORE_H

#include <stdbool.h>
#include <stddef.h>

#include "session.h"

/* The session in the CAS's flash: two slots at its end (flash_layout.h),
 * written in turn, so a power cut while one is written leaves the other;
 * and the definitions kept for a save when Giac can't be asked. cas_main.c
 * builds the session and applies it; session.c packs it; held.c has what's
 * saved when Giac can't be asked. Hardware: the
 * flash, the screen's framebuffer. */

/* s (settings and stack filled in) saved to the next slot, with its
 * sequence number and its definitions: asked of Giac (ask_giac), or as
 * held (memory has run out). Values too big to save named in s->not_kept
 * (said at the next start). A buffer from the heap, or the screen's if
 * there's none: draw before, not after. */
void session_store_save(session_t *s, bool ask_giac);

/* The newest slot read, or NULL if neither is one; its sequence number the
 * next save's start. Its texts point into flash: it stays. */
const session_t *session_store_load(const giac_modes_t *defaults);

#endif
