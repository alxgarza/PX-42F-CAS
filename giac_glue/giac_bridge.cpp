/* Giac behind a C interface for the CAS program's screen (giac_bridge.h). */
#include "giac_bridge.h"

#include <malloc.h>
#include <string.h>
#include <string>

#include "pico/time.h"

#include "config.h" /* first, as Giac's own files do: libtommath, not GMP */
#include "giac.h"

extern "C" char __end__[], __HeapLimit[];
extern "C" void back_key_reset(void); /* platform_stubs.c */

/* Giac's KhiCAS build takes any object it allocates above stackptr for the
 * heap running into the stack, and stops with "Out of memory": it was the
 * NumWorks N0110's 0x20036000, which stopped everything here after ~118 KB.
 * The heap's top, less a margin, so Giac stops by itself before malloc
 * fails (which C++ code built without exceptions can't survive). */
#define HEAP_MARGIN (24 * 1024)

static giac::context *ctx;

void giac_bridge_init(void) {
    stackptr = (size_t) __HeapLimit - HEAP_MARGIN;
    ctx = new giac::context;
    giac::python_compat(0, ctx); /* the NumWorks build starts in Python syntax */
}

uint32_t giac_bridge_eval(const char *line, char *out, size_t size) {
    giac::ctrl_c = giac::interrupted = giac::kbd_interrupted = false; /* a stop is for one evaluation */
    back_key_reset();
    uint64_t t0 = time_us_64();
    std::string text;
    {
        giac::gen g(std::string(line), ctx);
        giac::gen r = giac::eval(g, 1, ctx);
        text = r.print(ctx);
    } /* the expressions freed here, before the answer is copied */
    uint32_t ms = (uint32_t) ((time_us_64() - t0) / 1000);
    if (giac::kbd_interrupted)
        text = "Stopped (EXIT)";
    size_t n = text.size() < size - 1 ? text.size() : size - 1;
    memcpy(out, text.data(), n);
    out[n] = 0;
    return ms;
}

void giac_bridge_heap(uint32_t *in_use, uint32_t *peak) {
    struct mallinfo mi = mallinfo();
    *in_use = (uint32_t) mi.uordblks;
    *peak = (uint32_t) mi.arena;
}
