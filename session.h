#ifndef SESSION_H
#define SESSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "giac_bridge.h"

/* The CAS's session, kept from one start to the next: the settings, the
 * lines that stored variables and functions (x:=5, f(x):=x^2, replayed at
 * the start: Giac's own state can't be saved), and the stack (each line
 * typed and its answer). Packed into one slot of flash (cas_main.c keeps
 * two, written in turn); no hardware here, tests/test_session.c runs it on
 * a computer. */

#define SESSION_DEFS_MAX    32
#define SESSION_HISTORY_MAX 32

typedef struct {
    const char *text;
    int len;
} session_text_t;

typedef struct {
    uint32_t seq;          /* which save: the newer slot is the one to read */
    giac_modes_t modes;
    bool math_display;
    bool axis_mini;        /* the graphs' axis numbers in the mini font */
    bool restarted;        /* saved as memory ran out, before a restart (giac_bridge_out_of_memory()) */
    int def_count;
    session_text_t defs[SESSION_DEFS_MAX];
    int history_count;     /* the oldest first */
    session_text_t in[SESSION_HISTORY_MAX], out[SESSION_HISTORY_MAX];
    session_text_t exact[SESSION_HISTORY_MAX]; /* out with every digit, for ANS (len 0: none) */
} session_t;

/* A definition to save, from a name and the value Giac prints for it
 * (eval(name,1)): name:=value, a function as f(x):=body (Giac prints it
 * (x)->body), into out (size bytes). False when there's nothing to save:
 * no value (Giac gives the name back), or one cut short ("...", too long
 * to print whole). */
bool session_definition(const char *name, const char *value, char *out, size_t size);

/* A decimal (finite) written so Giac reads back the same double:
 * evalf(M/2^K) or evalf(M*2^K), M an integer of 53 bits at most (its 9
 * digits shown aren't enough). out: 40 bytes. */
void session_double(double d, char *out);

/* s packed into buf (at most size bytes): the bytes used, 0 if not even the
 * settings and definitions fit. The oldest history entries are left out
 * until the rest fits. */
size_t session_pack(const session_t *s, uint8_t *buf, size_t size);

/* A slot read back: false if it isn't one (blank, cut short by a power
 * cut, damaged). Settings it doesn't have keep their value in defaults.
 * The texts point into slot, not 0-terminated: slot must stay (flash is
 * mapped, so it does). */
bool session_unpack(const uint8_t *slot, size_t size, const giac_modes_t *defaults, session_t *s);

#endif
