/* Giac's numbers printed: decimals (below, Digits and Number Format), and
 * integers in base 10 (mpz_get_str, mpz_sizeinbase:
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
#include <math.h>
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

/* ===================== decimals ===================== */

/* Giac's KhiCAS print_DOUBLE_ (sprint_double) always gives 9 digits, in
 * its own form, whatever Digits and Number Format say (tried, Nov 30 2026):
 * both settings did nothing. So a decimal is printed here
 * (giac_bridge.cpp's px_print_double(), giac_patches/gen.cc.patch), by
 * hand: printf's doubles gave garbage in this build. */

/* a's first digits (significant), rounded half to even as printf does:
 * into ds (digits characters), its exponent into e, a = 0.ds * 10^(e+1).
 * Exactly: a is M 2^K (frexp), so M 2^K 10^k is divided out in integers
 * (libtommath); scaling by a double 10^k lost the last digit's rounding
 * near a half. False if memory ran out. */
static bool decimal_digits(double a, int digits, char *ds, int *e) {
    int K;
    double f = frexp(a, &K);
    long long M = (long long) ldexp(f, 53);
    K -= 53;
    *e = (int) floor(log10(a));
    bool ok = false;
    mp_int num, den, q, r, two_r, limit;
    if (mp_init_multi(&num, &den, &q, &r, &two_r, &limit, NULL) != MP_OKAY)
        return false;
    for (int tries = 0; tries < 3 && !ok; tries++) {
        int k = digits - 1 - *e;
        /* num / den = M 2^K 10^k */
        mp_set(&num, 0); /* M, 16 bits at a time: mp_digit is 28 bits */
        for (int shift = 48; shift >= 0; shift -= 16) {
            mp_mul_2d(&num, 16, &num);
            mp_add_d(&num, (mp_digit) ((M >> shift) & 0xFFFF), &num);
        }
        mp_set(&den, 1);
        if (K >= 0)
            mp_mul_2d(&num, K, &num);
        else
            mp_mul_2d(&den, -K, &den);
        mp_set(&q, 10);
        mp_expt_d(&q, (mp_digit) (k >= 0 ? k : -k), &q);
        if (k >= 0)
            mp_mul(&num, &q, &num);
        else
            mp_mul(&den, &q, &den);
        if (mp_div(&num, &den, &q, &r) != MP_OKAY)
            break;
        mp_mul_2d(&r, 1, &two_r);
        int c = mp_cmp(&two_r, &den);
        if (c == MP_GT || (c == MP_EQ && mp_isodd(&q)))
            mp_add_d(&q, 1, &q);
        /* digits digits? 10^(digits-1) <= q < 10^digits */
        mp_set(&limit, 10);
        mp_expt_d(&limit, (mp_digit) digits, &limit);
        if (mp_cmp(&q, &limit) != MP_LT) {
            (*e)++;
            continue;
        }
        mp_set(&limit, 10);
        mp_expt_d(&limit, (mp_digit) (digits - 1), &limit);
        if (mp_cmp(&q, &limit) == MP_LT) {
            (*e)--;
            continue;
        }
        char buf[24];
        ok = mp_toradix(&q, buf, 10) == MP_OKAY && (int) strlen(buf) == digits;
        if (ok)
            memcpy(ds, buf, (size_t) digits);
    }
    mp_clear_multi(&num, &den, &q, &r, &two_r, &limit, NULL);
    return ok;
}

void px_format_double(double d, int digits, int format, char *out) {
    if (digits < 1)
        digits = 1;
    if (digits > 17) /* 17: any double, read back the same (saved values) */
        digits = 17;
    char *p = out;
    if (d == 0) {
        strcpy(out, "0.0");
        return;
    }
    if (d < 0) {
        *p++ = '-';
        d = -d;
    }
    int e;
    char ds[18]; /* the digits, the first first */
    if (!decimal_digits(d, digits, ds, &e)) {
        strcpy(p, "?");
        return;
    }
    int n = digits; /* without the zeros at the end */
    while (n > 1 && ds[n - 1] == '0')
        n--;
    /* Standard: fixed when the exponent is from -5 to digits - 1 (as %g) */
    if (format == 0 && e >= -5 && e < digits) {
        if (e >= 0) {
            for (int i = 0; i <= e; i++)
                *p++ = i < n ? ds[i] : '0';
            if (n > e + 1) {
                *p++ = '.';
                for (int i = e + 1; i < n; i++)
                    *p++ = ds[i];
            }
        } else {
            *p++ = '0';
            *p++ = '.';
            for (int i = 0; i < -e - 1; i++)
                *p++ = '0';
            for (int i = 0; i < n; i++)
                *p++ = ds[i];
        }
        *p = 0;
        return;
    }
    /* Scientific d.ddd, engineering the exponent a multiple of 3 (1 to 3
     * digits before the point) */
    int before = format == 2 ? ((e % 3) + 3) % 3 + 1 : 1;
    int exp = e - before + 1;
    for (int i = 0; i < before; i++)
        *p++ = i < n ? ds[i] : '0';
    if (n > before) {
        *p++ = '.';
        for (int i = before; i < n; i++)
            *p++ = ds[i];
    }
    *p++ = 'e';
    if (exp < 0) {
        *p++ = '-';
        exp = -exp;
    }
    char es[8];
    int k = 0;
    do
        es[k++] = (char) ('0' + exp % 10);
    while ((exp /= 10) != 0);
    while (k > 0)
        *p++ = es[--k];
    *p = 0;
}
