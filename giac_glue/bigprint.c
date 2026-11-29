/* Giac's integers in base 10 (mpz_get_str, mpz_sizeinbase:
 * giac_patches/gmp_replacements.h.patch). libtommath's own divides the whole
 * number by 10 for each digit, twice (once to count them for the buffer),
 * and nothing in it looks at the keys: 3000! took 9.8 s to print, the
 * string of 10000! 148 s, and EXIT couldn't stop either (Nov 2026). Here a
 * division by 10^8 gives 8 digits (10^8 fits libtommath's 28-bit digit),
 * the count comes from the bits, and EXIT is looked at (px_exit_pressed())
 * every 8 divisions: every 256 was 1.5 s apart on 2^200000's 60206 digits,
 * and EXIT held for a second fell between two. It costs nothing: the keys
 * are scanned once in 20 ms at most (back_key_pressed()). Other bases are
 * libtommath's. No hardware here:
 * tests/test_bigprint.c checks it against libtommath's on a computer. */
#include <stdbool.h>
#include <string.h>

#include "tommath.h"

int px_exit_pressed(void); /* giac_bridge.cpp: EXIT held, as Giac's own loops ask */

#define CHUNK        100000000u /* 10^8 */
#define CHUNK_DIGITS 8

/* The digits it takes (its sign and the 0 at the end too), exact or one
 * more: what GMP's mpz_sizeinbase promises, which Giac was written for. */
int px_mp_radix_size(mp_int *a, int radix, int *size) {
    if (radix != 10)
        return mp_radix_size(a, radix, size);
    if (mp_iszero(a)) {
        *size = 2;
        return MP_OKAY;
    }
    /* bits b: the number is below 2^b, so it has at most b log10(2) + 1 digits */
    int digits = (int) ((double) mp_count_bits(a) * 0.30102999566398120) + 1;
    *size = digits + (a->sign == MP_NEG ? 1 : 0) + 1;
    return MP_OKAY;
}

/* str has room for px_mp_radix_size()'s count. Stopped by EXIT: MP_VAL,
 * str a short text that's no number (the evaluation is "Stopped" then). */
int px_mp_toradix(mp_int *a, char *str, int radix) {
    if (radix != 10)
        return mp_toradix(a, str, radix);
    if (mp_iszero(a)) {
        strcpy(str, "0");
        return MP_OKAY;
    }
    mp_int t;
    int res = mp_init_copy(&t, a);
    if (res != MP_OKAY)
        return res;
    char *digits = str;
    if (t.sign == MP_NEG) {
        *digits++ = '-';
        t.sign = MP_ZPOS;
    }
    int n = 0; /* the digits, the last first */
    for (unsigned k = 1; !mp_iszero(&t); k++) {
        mp_digit d;
        if ((res = mp_div_d(&t, CHUNK, &t, &d)) != MP_OKAY)
            break;
        bool last = mp_iszero(&t); /* the leading chunk: no zeros before it */
        for (int i = 0; i < CHUNK_DIGITS && (!last || d != 0); i++) {
            digits[n++] = (char) ('0' + d % 10);
            d /= 10;
        }
        if (k % 8 == 0 && px_exit_pressed()) {
            res = MP_VAL;
            break;
        }
    }
    mp_clear(&t);
    if (res != MP_OKAY) {
        strcpy(str, "?");
        return res;
    }
    for (int i = 0, j = n - 1; i < j; i++, j--) {
        char c = digits[i];
        digits[i] = digits[j];
        digits[j] = c;
    }
    digits[n] = 0;
    return MP_OKAY;
}
