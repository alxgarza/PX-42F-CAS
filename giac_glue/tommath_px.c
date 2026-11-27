/* alloc_mp_div() for Giac's ifactor.cc (USE_GMP_REPLACEMENTS): quotient c
 * and remainder d of a / b. Parisse's patched libtommath takes the
 * caller's temporaries t1..t5 for speed; the published 0.39 hasn't the
 * function at all, and mp_div() allocates its own (giac_patches). */
#include "tommath.h"

int alloc_mp_div(mp_int *a, mp_int *b, mp_int *c, mp_int *d, mp_int *t1, mp_int *t2, mp_int *t3, mp_int *t4,
                 mp_int *t5) {
    (void) t1, (void) t2, (void) t3, (void) t4, (void) t5;
    return mp_div(a, b, c, d);
}
