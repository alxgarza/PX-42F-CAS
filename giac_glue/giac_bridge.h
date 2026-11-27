#ifndef GIAC_BRIDGE_H
#define GIAC_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Giac for the CAS program's C screen (cas_main.c): one context for the
 * session, in Xcas syntax (x^2, not Python's x**2). */
void giac_bridge_init(void);

/* Evaluates the line, as Xcas's command line does, and writes the answer
 * as text into out (cut at size - 1: very long answers). Its time in ms. */
uint32_t giac_bridge_eval(const char *line, char *out, size_t size);

/* The heap: in use now, and the most it has been, in bytes. */
void giac_bridge_heap(uint32_t *in_use, uint32_t *peak);

#ifdef __cplusplus
}
#endif

#endif
