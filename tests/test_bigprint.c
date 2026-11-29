/* bigprint.c on a computer: base 10 against libtommath's own, for numbers
 * of every size around the 8-digit chunks, signs and zero; the size given
 * for the buffer exact or one more; EXIT stopping it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tommath.h"

int px_mp_radix_size(mp_int *a, int radix, int *size);
int px_mp_toradix(mp_int *a, char *str, int radix);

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
    /* other bases: libtommath's */
    mp_set_int(&n, 255);
    check(px_mp_toradix(&n, s, 16) == MP_OKAY && strcmp(s, "FF") == 0, "hex", s);
    free(s);
    mp_clear(&n);
    mp_clear(&chunk);
    printf(failures ? "%d failed\n" : "bigprint: all passed\n", failures);
    return failures != 0;
}
