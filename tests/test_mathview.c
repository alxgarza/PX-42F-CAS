/* mathview.c on the Mac: the sizes of answers laid out as math, the texts
 * it must leave as text, and (with a folder named) pages of answers drawn
 * as the screen shows them, as PNGs to look at. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "display_fb.h"
#include "mathview.h"
#include "pngwrite.h"

static uint8_t framebuffer[DISPLAY_HEIGHT][DISPLAY_STRIDE];
uint8_t (*const display_fb)[DISPLAY_STRIDE] = framebuffer;

static int failures;

static void size_is(const char *text, int w, int h) {
    int gw, gh;
    if (!mathview_size(text, &gw, &gh)) {
        printf("FAIL %s: shown as text, wanted %d x %d\n", text, w, h);
        failures++;
    } else if (gw != w || gh != h) {
        printf("FAIL %s: %d x %d, wanted %d x %d\n", text, gw, gh, w, h);
        failures++;
    }
}

static void is_text(const char *text) {
    int w, h;
    if (mathview_size(text, &w, &h)) {
        printf("FAIL %s: laid out as math (%d x %d), wanted text\n", text, w, h);
        failures++;
    }
}

static bool write_file(void *f, const uint8_t *data, size_t len) {
    return fwrite(data, 1, len, f) == len;
}

/* Answers Giac gives (its print()), a page at a time, right-aligned as
 * the CAS's history draws them. */
static const char *const gallery[] = {
    "(x+1)^2", "-1/2", "2*x+3", "(x^2+1)/(x-1)", "sqrt(2)/2", "x^(1/3)",
    "exp(-x^2/2)", "[1,-1]", "[[1,2],[3,4]]", "abs(x-1)", "2*pi*sqrt(3)",
    "-2*x*y", "x>=0", "5!", "1.5e-10", "[[x,0,0],[0,y,0],[0,0,z]]",
    "sin(x)/x", "(a+b)*(a-b)", "x^2*y^3/(x+y)", "1/(1+1/(1+1/x))",
    "2^(2^x)", "sqrt(x^2+y^2)", "ln(x)+C", "[x=1,x=-2]",
    /* as the calculator printed them (Nov 2026) */
    "list[-sqrt(2),sqrt(2)]", "-2*x/2*exp(-x^2/2)", "x-1/6*x^3+1/120*x^5+x^6*order_size(x)",
    "1/2*x^2*ln(x)-1/4*x^2", "[[-2,1],[3/2,-1/2]]", "274177*67280421310721", "a*d-b*c", "set[1,2,3]",
};

static void draw_gallery(const char *dir) {
    int page = 0;
    size_t i = 0, count = sizeof(gallery) / sizeof(gallery[0]);
    while (i < count) {
        memset(framebuffer, 0, sizeof(framebuffer));
        int y = 1;
        for (; i < count; i++) {
            int w, h;
            if (!mathview_size(gallery[i], &w, &h)) {
                printf("FAIL %s: shown as text in the gallery\n", gallery[i]);
                failures++;
                continue;
            }
            if (y + h > DISPLAY_HEIGHT)
                break;
            mathview_draw(gallery[i], DISPLAY_WIDTH - w, y);
            y += h + 2;
        }
        char path[512];
        snprintf(path, sizeof(path), "%s/mathview_%d.png", dir, page++);
        FILE *f = fopen(path, "wb");
        if (f == NULL || !png_write_1bit(&framebuffer[0][0], DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_STRIDE,
                                         write_file, f)) {
            printf("FAIL can't write %s\n", path);
            failures++;
        }
        if (f != NULL)
            fclose(f);
    }
}

int main(int argc, char **argv) {
    size_is("2", 8, 12);
    size_is("x+1", 26, 12);
    size_is("2*x", 16, 12);   /* 2x */
    size_is("-2*x", 24, 12);  /* -2x */
    size_is("x*y", 20, 12);   /* x, a dot, y */
    size_is("x^2", 14, 14);   /* the 2 small, raised 2 rows over the x's cell */
    size_is("1/2", 10, 25);   /* 1, the bar, 2 */
    size_is("-1/2", 18, 25);
    size_is("sqrt(2)", 16, 14);
    size_is("[[1,2],[3,4]]", 38, 27);
    size_is("f(x,y)", 48, 12);
    size_is("pi", 8, 12);     /* the fonts' pi, one character */
    size_is("exp(1)", 8, 12); /* e alone, not e to the 1 */
    size_is("2*pi*sqrt(3)", 32, 14); /* 2 pi root 3, no dots */
    size_is("x*(x+1)", 50, 12);      /* x(x+1) */
    size_is("list[1,2]", 40, 12);    /* solve()'s list: [1,2] */
    size_is("set[1,2]", 40, 12);     /* {1,2} */
    size_is("matrix[[1,2],[3,4]]", 38, 27); /* tran(), idn(): as [[1,2],[3,4]] */
    size_is("1/6*x", 18, 25);        /* the fraction, x right after */
    size_is("x^6*order_size(x)", 32, 16); /* O(x^6), the parentheses drawn round the raised 6 */

    is_text("");
    is_text("Out of memory");
    is_text("x:=1");
    is_text("[1,2");
    is_text("1+");
    is_text("\"unterminated");
    is_text("((((((((((((((((((((((((((((((x))))))))))))))))))))))))))))))"); /* deeper than it goes */

    if (argc > 1)
        draw_gallery(argv[1]);
    printf(failures ? "mathview: %d failed\n" : "mathview: all passed\n", failures);
    return failures ? 1 : 0;
}
