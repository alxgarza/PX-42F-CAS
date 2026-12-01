/* bigprint.c on a computer: base 10 against libtommath's own, for numbers
 * of every size around the 8-digit chunks, signs and zero; the size given
 * for the buffer exact or one more; EXIT stopping it. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tommath.h"

int px_mp_radix_size(mp_int *a, int radix, int *size);
int px_mp_toradix(mp_int *a, char *str, int radix);
void px_format_double(double d, int digits, int format, char *out);

static int failures, exit_after = -1;

int px_exit_pressed(void) {
    return exit_after >= 0 && exit_after-- == 0;
}

static void check(int ok, const char *what, const char *number) {
    if (!ok) {
        printf("FAIL %s: %.60s\n", what, number);
        failures++;
    }
}

/* n printed both ways, and its size. */
static void same(mp_int *n) {
    int want_size;
    mp_radix_size(n, 10, &want_size);
    char *want = malloc((size_t) want_size), *got = malloc((size_t) want_size + 1);
    mp_toradix(n, want, 10);
    int size;
    px_mp_radix_size(n, 10, &size);
    check(size == want_size || size == want_size + 1, "the size exact or one more", want);
    memset(got, 'X', (size_t) size);
    check(px_mp_toradix(n, got, 10) == MP_OKAY && strcmp(got, want) == 0, "the digits", want);
    check(strlen(got) + 1 <= (size_t) size, "within the size", want);
    free(want);
    free(got);
}

int main(void) {
    mp_int n, chunk;
    mp_init(&n);
    mp_init(&chunk);
    mp_zero(&n);
    same(&n);
    /* around 10^8k: 10^8k - 1, 10^8k, 10^8k + 1, negative too */
    mp_set(&n, 1);
    mp_set_int(&chunk, 10);
    for (int k = 0; k < 40; k++) {
        for (int d = -1; d <= 1; d++) {
            mp_int m;
            mp_init(&m);
            if (d < 0)
                mp_sub_d(&n, 1, &m);
            else
                mp_add_d(&n, (mp_digit) d, &m);
            same(&m);
            mp_neg(&m, &m);
            same(&m);
            mp_clear(&m);
        }
        mp_mul(&n, &chunk, &n);
    }
    /* random numbers up to ~3000 digits */
    srand(42);
    for (int i = 0; i < 300; i++) {
        mp_rand(&n, 1 + rand() % 360);
        if (rand() % 2)
            mp_neg(&n, &n);
        same(&n);
    }
    /* 1000!: 2568 digits, starting 402387260077 */
    mp_set(&n, 1);
    for (int k = 2; k <= 1000; k++)
        mp_mul_d(&n, (mp_digit) k, &n);
    char *s = malloc(4000);
    check(px_mp_toradix(&n, s, 10) == MP_OKAY && strlen(s) == 2568 && strncmp(s, "402387260077", 12) == 0, "1000!",
          s);
    /* EXIT: stopped, MP_VAL, no number */
    exit_after = 0;
    check(px_mp_toradix(&n, s, 10) == MP_VAL && strcmp(s, "?") == 0, "stopped by EXIT", s);
    exit_after = -1;
    /* Decimals: as the computer's printf rounds them, to digits digits,
     * read back; and the forms. */
    srand(7);
    int mismatches = 0;
    for (int i = 0; i < 20000; i++) {
        double d = ldexp((double) rand() / RAND_MAX + 0.5, rand() % 2000 - 1000) * (rand() % 2 ? 1 : -1);
        int digits = 1 + rand() % 14, format = rand() % 3;
        char got[40], want[40];
        px_format_double(d, digits, format, got);
        snprintf(want, sizeof(want), "%.*e", digits - 1, d);
        if (strtod(got, NULL) != strtod(want, NULL)) {
            if (mismatches++ < 5)
                printf("  %.17g digits %d format %d: %s, printf %s\n", d, digits, format, got, want);
        }
    }
    check(mismatches == 0, "decimals as printf rounds them", "");
    /* 17 digits (saved values): any double, every bit pattern, subnormals
     * too, read back the same. */
    mismatches = 0;
    for (int i = 0; i < 20000; i++) {
        uint64_t bits = (uint64_t) rand() << 62 ^ (uint64_t) rand() << 31 ^ (uint64_t) rand();
        if (i < 2000)
            bits &= 0x800FFFFFFFFFFFFFull; /* subnormals */
        double d;
        memcpy(&d, &bits, sizeof(d));
        if (!isfinite(d))
            continue;
        char got[40];
        px_format_double(d, 17, 1, got);
        if (strtod(got, NULL) != d && mismatches++ < 5)
            printf("  %.17g written %s\n", d, got);
    }
    const double edges[] = {5e-324, 2.2250738585072009e-308, 2.2250738585072014e-308, 1.7976931348623157e308,
                            0.1, 1.0 / 3, -123456789.125};
    for (size_t i = 0; i < sizeof(edges) / sizeof(edges[0]); i++) {
        char got[40];
        px_format_double(edges[i], 17, 1, got);
        if (strtod(got, NULL) != edges[i] && mismatches++ < 10)
            printf("  %.17g written %s\n", edges[i], got);
    }
    check(mismatches == 0, "17 digits read back the same", "");

    static const struct {
        double d;
        int digits, format;
        const char *want;
    } forms[] = {
        {3.141592653589793, 12, 0, "3.14159265359"},
        {3.141592653589793, 5, 0, "3.1416"},
        {1.0 / 3, 12, 0, "0.333333333333"},
        {2.0, 12, 0, "2"},
        {-2.5, 12, 0, "-2.5"},
        {123456.789, 12, 0, "123456.789"},
        {123456.789, 4, 0, "1.235e5"},
        {1e-5, 12, 0, "0.00001"},
        {1.5e-6, 12, 0, "1.5e-6"},
        {1e-20, 12, 0, "1e-20"},
        {6.02214076e23, 12, 0, "6.02214076e23"},
        {123456.789, 12, 1, "1.23456789e5"},
        {0.5, 12, 1, "5e-1"},
        {123456.789, 12, 2, "123.456789e3"},
        {0.00123, 12, 2, "1.23e-3"},
        {12.5, 12, 2, "12.5e0"},
        {999.9999, 3, 0, "1e3"}, /* 1000 has 4 digits: as %g */
        {9.9999, 3, 1, "1e1"},
        {0.0, 12, 0, "0.0"},
    };
    for (size_t i = 0; i < sizeof(forms) / sizeof(forms[0]); i++) {
        char got[40];
        px_format_double(forms[i].d, forms[i].digits, forms[i].format, got);
        if (strcmp(got, forms[i].want) != 0) {
            printf("FAIL format %.17g digits %d format %d: %s, want %s\n", forms[i].d, forms[i].digits, forms[i].format,
                   got, forms[i].want);
            failures++;
        }
    }

    /* other bases: libtommath's */
    mp_set_int(&n, 255);
    check(px_mp_toradix(&n, s, 16) == MP_OKAY && strcmp(s, "FF") == 0, "hex", s);
    free(s);
    mp_clear(&n);
    mp_clear(&chunk);
    printf(failures ? "%d failed\n" : "bigprint: all passed\n", failures);
    return failures != 0;
}
