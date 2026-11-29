#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>
#include <stdint.h>

/* The USB console as a command line for a terminal (screen, PuTTY): what's
 * typed is echoed and can be edited (BSP, Ctrl-U), TAB completes the name
 * before the cursor (complete.h), left and right (Home, End, Ctrl-A,
 * Ctrl-E) move the cursor, up and down bring back earlier lines, and each
 * line is evaluated as if typed on the keys. pi and not-equal come and go
 * as UTF-8 (the line holds the font's codes, as the keys' does). No
 * hardware here: tests/test_console.c feeds it characters on a computer. */

/* Where the console writes (the USB console's stdout). */
void console_init(void (*write)(const char *s));

/* A terminal was connected: what it is, and the prompt. */
void console_banner(void);

/* One character from the terminal: the line typed, to evaluate, when it's
 * ENTER (until the next call), else NULL. Lines starting "!" are the
 * console's own (!HELP, !COST ON|OFF). */
const char *console_feed(int c);

/* A line evaluated (typed here, or on the keys: then it's shown first):
 * its answer, its cost if !COST ON, and the prompt with what's being typed. */
void console_answer(const char *in, const char *answer, bool typed_here, uint32_t ms, uint32_t heap_used,
                    uint32_t heap_peak);

/* A 1-bit picture (height rows of stride bytes, the leftmost pixel the
 * high bit, 1 black) to the terminal as a PNG in base64, between lines
 * SCREENSHOT BEGIN and END: the PX's !SCREENSHOT (its tools/screenshot.py
 * reads it, and tools/cas_shots.py). */
void console_screenshot(const uint8_t *bits, int width, int height, int stride);

#endif
