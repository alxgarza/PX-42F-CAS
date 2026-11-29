/* The CAS's graphs (graph.h): PX-Graph's graph screen (../PX-Graph,
 * src/app.c, the same author's, under the CAS's GPL3 here), taken as it
 * is but for how a curve is evaluated (feval(): PX-Graph's expr.c when it
 * reads Giac's text, else Giac itself), no file of its own, STO putting a
 * value on the CAS's stack, and y fitted to the curves as it opens. Its
 * px->* calls go to the CAS's stand-in table (cas_main.c). Keep it close
 * to PX-Graph's, so a fix there comes over. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "calc.h"
#include "expr.h"
#include "graph.h"
#include "px_app.h"

extern const px_api_t *px;

#define W        PX_SCREEN_W
#define H        PX_SCREEN_H
#define MENU_H   14 /* Plus42's menu tabs: the small font and 2 rows under it */
#define MENU_Y   (H - MENU_H)
#define GH       MENU_Y /* the graph's height; the menu below it */
#define NEQ      GRAPH_MAX
#define TEXT_CW  8 /* PX_FONT_SMALL */

/* HP-42S characters. */
#define S_UP    "\x5e"
#define S_DOWN  "\x0e"
#define S_LEFT  "\x10"
#define S_PI    "\x07"
#define S_SIGMA "\x05"

/* Keys by place (px_app.h). */
#define K_TOP(c)  PX_KEY(0, c)
#define K_STO     PX_KEY(1, 0)
#define K_ENTER   PX_KEY_ENTER
#define K_SWAP    PX_KEY(2, 1)
#define K_CHS     PX_KEY(2, 2)
#define K_E       PX_KEY(2, 3)
#define K_BACK    PX_KEY_BACKSPACE
#define K_UP      PX_KEY_ARROW_UP
#define K_DOWN    PX_KEY_ARROW_DN
#define K_SHIFT   PX_KEY_SHIFT
#define K_EXIT    PX_KEY_ON
#define K_RS      PX_KEY_RS
#define K_DIV     PX_KEY(3, 4)
#define K_MUL     PX_KEY(4, 4)
#define K_SUB     PX_KEY(5, 4)
#define K_ADD     PX_KEY(6, 4)

/* HP-42S characters. */
#define S_UP    "\x5e"
#define S_DOWN  "\x0e"

/* ===================== the state ===================== */

static graph_t *g;
static expr_t code[NEQ];
static bool fast[NEQ]; /* code[i] is the curve (expr.c read it): else Giac, a point at a time */
static bool live[NEQ];
static double xmin = -10, xmax = 10, ymin = -10, ymax = 10;
static bool degrees;
bool graph_axis_mini; /* graph.h */
static bool shift;
static char message[48];

/* Curve i at x: expr.c's code, or Giac. */
static double feval(int i, double x) {
    return fast[i] ? expr_eval(&code[i], x, degrees) : g->giac_at(i, x);
}

/* ===================== keys ===================== */

static bool arrow_tabs; /* the 2nd to 5th tabs are arrows (the zoom box, going round roots) */

/* Keys that repeat while held: the arrows, <-, the digits (they pan and
 * move the zoom box's cross), and the tabs while they're arrows. */
static bool repeats(int k) {
    int r = PX_KEY_ROW(k), c = PX_KEY_COL(k);
    return k == K_UP || k == K_DOWN || k == K_BACK || (r >= 3 && c >= 1 && c <= 3) ||
           (arrow_tabs && r == 0 && c >= 1 && c <= 4);
}

/* The next key pressed; one held repeats (after 400 ms, every 70). SHIFT
 * is noted in `shift`, not returned. PX_KEY_QUIT ends the app. */
static int next_key(void) {
    static int held = -1;
    static uint32_t repeat_at;
    for (;;) {
        int wait = -1;
        if (held >= 0) {
            int32_t left = (int32_t) (repeat_at - px->millis());
            wait = left > 0 ? (int) left : 0;
        }
        int k = px->key(wait);
        if (k == PX_KEY_NONE) {
            if (held >= 0) {
                repeat_at = px->millis() + 70;
                return held;
            }
            continue;
        }
        if (k == PX_KEY_QUIT)
            return k;
        if (k & PX_KEY_RELEASED) {
            if ((k & ~PX_KEY_RELEASED) == held)
                held = -1;
            continue;
        }
        if (k == K_SHIFT) {
            shift = !shift;
            held = -1; /* a key still down from before doesn't repeat: it would use up the SHIFT */
            return k;  /* to redraw the menu's labels */
        }
        held = repeats(k) ? k : -1;
        repeat_at = px->millis() + 400;
        return k;
    }
}

/* The menu at the bottom: six labels over the top row's keys, as Plus42
 * draws them -- tabs in the small font chosen in Settings -> Fonts, white
 * on black, the top corners rounded, a label cut to what fits. Tab `on`
 * (-1: none) is underlined, as Plus42 marks RAD in MODES. */
static void menu_at(int y, const char *const labels[6], int on) {
    px->fill(0, y, W, MENU_H, 0);
    for (int i = 0; i < 6; i++) {
        int x0 = i * W / 6, x1 = (i + 1) * W / 6 - 2, w = x1 - x0 + 1;
        if (!labels[i] || !labels[i][0])
            continue;
        px->fill(x0 + 2, y, w - 4, 1, 1);
        px->fill(x0 + 1, y + 1, w - 2, 1, 1);
        px->fill(x0, y + 2, w, MENU_H - 2, 1);
        char t[8];
        int n = snprintf(t, sizeof(t), "%s", labels[i]);
        if (n > (int) sizeof(t) - 1)
            n = (int) sizeof(t) - 1;
        while (n > 0 && px->text_width(t, PX_FONT_CHOSEN_SMALL) > w)
            t[--n] = 0;
        int tw = px->text_width(t, PX_FONT_CHOSEN_SMALL);
        px->text(x0 + (w - tw) / 2, y, t, PX_FONT_CHOSEN_SMALL, 1);
        /* the top corners trimmed again: a label as wide as the tab paints them */
        px->fill(x0, y, 2, 1, 0);
        px->fill(x0, y + 1, 1, 1, 0);
        px->fill(x1 - 1, y, 2, 1, 0);
        px->fill(x1, y + 1, 1, 1, 0);
        if (i == on)
            px->fill(x0, y + MENU_H - 2, w, 2, 0);
    }
}

static void menu(const char *const labels[6], int on) {
    menu_at(MENU_Y, labels, on);
}

/* A line's style, 0..3: solid, thick, dotted, dashed. on(i) says whether
 * the i-th pixel along it is drawn. */
static bool style_on(int style, int i) {
    switch (style) {
    case 2: return i % 3 == 0;
    case 3: return i % 7 < 4;
    default: return true;
    }
}

static void style_pixel(int style, int x, int y) {
    px->pixel(x, y, 1);
    if (style == 1) {
        px->pixel(x, y + 1, 1);
        px->pixel(x + 1, y, 1);
    }
}

/* A line in a style; *count goes on along a curve so dots and dashes
 * don't restart at each column. */
static void style_line(int style, int x0, int y0, int x1, int y1, int *count) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        if (x0 >= -1 && x0 <= W && y0 >= -1 && y0 <= GH && style_on(style, (*count)++))
            if (y0 < GH)
                style_pixel(style, x0, y0);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy)
            err += dy, x0 += sx;
        if (e2 <= dx)
            err += dx, y0 += sy;
    }
}


static bool window_ok(double a, double b) {
    return isfinite(a) && isfinite(b) && a < b && b - a > 1e-12 * fmax(fabs(a), fabs(b)) && b - a < 1e300;
}

/* The number pad: what a key types there ("7", "."), or NULL. */
static const char *number_key(int k) {
    static const char *const keys[4][3] = {{"7", "8", "9"}, {"4", "5", "6"}, {"1", "2", "3"}, {"0", ".", NULL}};
    int r = PX_KEY_ROW(k), c = PX_KEY_COL(k);
    return r >= 3 && c >= 1 && c <= 3 ? keys[r - 3][c - 1] : NULL;
}

/* The key's digit, 0-9, or -1: 4 6 8 2 pan and move the zoom box's cross. */
static int digit_of(int k) {
    const char *s = number_key(k);
    return s && *s != '.' ? *s - '0' : -1;
}

/* ===================== the graph ===================== */

static int col_of(double x) {
    double v = (x - xmin) / (xmax - xmin) * (W - 1);
    return (int) fmax(-4000, fmin(4000, lround(v)));
}

static int row_of(double y) {
    double v = (ymax - y) / (ymax - ymin) * (GH - 1);
    return isnan(v) ? -4000 : (int) fmax(-4000, fmin(4000, lround(v)));
}

static double x_of(int col) {
    return xmin + col * (xmax - xmin) / (W - 1);
}

static double y_of(int row) {
    return ymax - row * (ymax - ymin) / (GH - 1);
}

/* A tick spacing: 1, 2 or 5 times a power of ten, about range/n. */
static double nice_step(double range, int n) {
    double raw = range / n, p = pow(10, floor(log10(raw))), f = raw / p;
    return (f < 1.5 ? 1 : f < 3.5 ? 2 : f < 7.5 ? 5 : 10) * p;
}

/* A label with a white margin, so it reads over the curves. */
static void label(int x, int y, const char *s, int font) {
    int w = px->text_width(s, font);
    if (x < 1)
        x = 1;
    if (x + w > W - 1)
        x = W - 1 - w;
    px->fill(x - 1, y - 1, w + 2, px->font_height(font) + 1, 0);
    px->text(x, y, s, font, 0);
}

static void draw_axes(bool labels) {
    double xs = nice_step(xmax - xmin, 8), ys = nice_step(ymax - ymin, 5);
    int ax = col_of(0), ay = row_of(0);
    bool x_axis = ay >= 0 && ay < GH, y_axis = ax >= 0 && ax < W;
    /* Ticks on the axis, or on the edge it's beyond. */
    int ty = x_axis ? ay : ay < 0 ? 0 : GH - 1;
    int tx = y_axis ? ax : ax < 0 ? 0 : W - 1;
    if (x_axis)
        px->line(0, ay, W - 1, ay, 1);
    if (y_axis)
        px->line(ax, 0, ax, GH - 1, 1);
    for (double v = ceil(xmin / xs) * xs; v <= xmax; v += xs) {
        int c = col_of(v);
        px->line(c, ty - 2, c, ty + 2, 1);
    }
    for (double v = ceil(ymin / ys) * ys; v <= ymax; v += ys) {
        int r = row_of(v);
        px->line(tx - 2, r, tx + 2, r, 1);
    }
    if (!labels)
        return;
    /* Labels at every other tick or as room allows, never on 0. */
    char buf[24];
    int font = graph_axis_mini ? PX_FONT_MINI : PX_FONT_SMALL, fh = px->font_height(font);
    int last = -100;
    int ly = ty + 4 > GH - fh - 2 ? ty - fh - 3 : ty + 4;
    for (double v = ceil(xmin / xs) * xs; v <= xmax; v += xs) {
        if (fabs(v) < xs / 2)
            continue;
        expr_format(buf, sizeof(buf), v, 4);
        int w = px->text_width(buf, font), c = col_of(v) - w / 2;
        if (c < last + 8 || c < 0 || c + w > W)
            continue;
        label(c, ly, buf, font);
        last = c + w;
    }
    last = 10000; /* going up the screen: each label above the last */
    for (double v = ceil(ymin / ys) * ys; v <= ymax; v += ys) {
        if (fabs(v) < ys / 2)
            continue;
        int r = row_of(v) - fh / 2;
        if (r < 0 || r + fh > GH || r + fh + 2 > last)
            continue;
        expr_format(buf, sizeof(buf), v, 4);
        int w = px->text_width(buf, font);
        label(tx + 4 + w > W - 1 ? tx - 4 - w : tx + 4, r, buf, font);
        last = r;
    }
}

/* One curve, a value a column; joined unless a value is missing or the
 * curve jumps across an asymptote (the value between two columns isn't
 * between theirs: 1/x at 0, tan at pi/2). */
static void draw_curve(int i) {
    int count = 0, prev_r = 0;
    double prev = NAN;
    for (int c = 0; c < W; c++) {
        double y = feval(i, x_of(c));
        int r = row_of(y);
        if (isfinite(y) && isfinite(prev)) {
            bool joined = true;
            if (abs(r - prev_r) > GH / 2) {
                double mid = feval(i, (x_of(c - 1) + x_of(c)) / 2);
                joined = isfinite(mid) && mid >= fmin(prev, y) && mid <= fmax(prev, y);
            }
            if (joined)
                style_line(i, c - 1, prev_r, c, r, &count);
            else
                style_line(i, c, r, c, r, &count);
        } else if (isfinite(y))
            style_line(i, c, r, c, r, &count);
        prev = y;
        prev_r = r;
    }
}

/* y from the curves over the window's x: from the lowest to the highest
 * value, or, if a few values are far out (an asymptote's), the 2nd to the
 * 98th percentile; and a margin. */
static int compare(const void *a, const void *b) {
    double x = *(const double *) a, y = *(const double *) b;
    return x < y ? -1 : x > y;
}

static void fit(void) {
    static double v[NEQ * W];
    int n = 0;
    for (int i = 0; i < NEQ; i++)
        if (live[i])
            for (int c = 0; c < W; c++) {
                double y = feval(i, x_of(c));
                if (isfinite(y))
                    v[n++] = y;
            }
    if (n == 0) {
        snprintf(message, sizeof(message), "No values to fit");
        return;
    }
    qsort(v, (size_t) n, sizeof(v[0]), compare);
    double lo = v[0], hi = v[n - 1];
    double plo = v[n * 2 / 100], phi = v[n - 1 - n * 2 / 100];
    if (hi - lo > 10 * (phi - plo) && phi > plo)
        lo = plo, hi = phi;
    if (hi - lo < 1e-9 * fmax(1, fabs(hi))) {
        lo -= 1;
        hi += 1;
    }
    double m = (hi - lo) * 0.05;
    ymin = lo - m;
    ymax = hi + m;
}

static void zoom(double f, double cx, double cy) {
    double nx0 = cx - (cx - xmin) * f, nx1 = cx + (xmax - cx) * f;
    double ny0 = cy - (cy - ymin) * f, ny1 = cy + (ymax - cy) * f;
    if (window_ok(nx0, nx1) && window_ok(ny0, ny1)) {
        xmin = nx0, xmax = nx1, ymin = ny0, ymax = ny1;
    } else
        snprintf(message, sizeof(message), "Can't zoom further");
}


/* `fmt` with its %s filled with v's numbers (n of them, at most 3), with
 * as many digits as fit across the screen: 6 down to 3. */
static void fit_numbers(char *out, int size, const char *fmt, const double *v, int n) {
    char s[3][24] = {"", "", ""};
    for (int digits = 6; digits >= 3; digits--) {
        for (int i = 0; i < n; i++) {
            if (isfinite(v[i]))
                expr_format(s[i], sizeof(s[i]), v[i], digits);
            else
                snprintf(s[i], sizeof(s[i]), "none");
        }
        snprintf(out, (size_t) size, fmt, s[0], s[1], s[2]);
        if (px->text_width(out, PX_FONT_SMALL) + 4 <= W - 2)
            break;
    }
}

/* The trace: a dot on curve `t` at x, and in a box at the top, on the side
 * away from it, `text` -- or the curve, x and y. */
static void draw_trace(int t, double x, const char *text) {
    double y = feval(t, x);
    if (fabs(y) < 1e-12 * (ymax - ymin))
        y = 0; /* rounding's, at a root found: sin(4pi) is -4.9E-16 */
    int col = col_of(x);
    char line_[80];
    if (text == NULL) {
        char fmt[24];
        double v[2] = {x, y};
        snprintf(fmt, sizeof(fmt), "Y%d x=%%s y=%%s", t + 1);
        fit_numbers(line_, sizeof(line_), fmt, v, 2);
        text = line_;
    }
    if (isfinite(y)) {
        int r = row_of(y);
        if (r >= 0 && r < GH) { /* a dot, ringed in white to stand off the curve */
            px->ellipse(col, r, 4, 4, 0, 0);
            px->ellipse(col, r, 3, 3, 0, 1);
        }
    } else
        px->line(col, 0, col, GH - 1, 1); /* where, at least */
    int w = px->text_width(text, PX_FONT_SMALL) + 4;
    int bx = col < W / 2 ? W - w - 1 : 1;
    px->fill(bx, 0, w, 14, 0);
    px->box(bx, 0, w, 14, 1, 1);
    px->text(bx + 2, 1, text, PX_FONT_SMALL, 0);
}

/* ===================== the analysis: SHIFT on the graph ===================== */

typedef struct {
    int t, u; /* curve t, less curve u (-1: nothing): ISECT's crossings are where that's 0 */
} pair_t;

static double pair_eval(double x, void *ctx) {
    const pair_t *p = ctx;
    double y = feval(p->t, x);
    return p->u < 0 ? y : y - feval(p->u, x);
}

static int clamp_col(int c) {
    return c < 0 ? 0 : c >= W ? W - 1 : c;
}

#define MAX_FOUND 32 /* roots, or tied minimums or maximums */

/* The area between curve t and the x axis from a to b, in grey. */
static void shade(int t, double a, double b) {
    int r0 = row_of(0);
    r0 = r0 < 0 ? 0 : r0 >= GH ? GH - 1 : r0;
    for (int c = clamp_col(col_of(fmin(a, b))); c <= clamp_col(col_of(fmax(a, b))); c++) {
        double y = feval(t, x_of(c));
        if (!isfinite(y))
            continue;
        int r = row_of(y);
        r = r < 0 ? 0 : r >= GH ? GH - 1 : r;
        for (int rr = r < r0 ? r : r0; rr <= (r < r0 ? r0 : r); rr++)
            if ((rr + c) % 2 == 0)
                px->pixel(c, rr, 1);
    }
}

/* The range last chosen, From and To: the next one starts there. */
static double range_from = NAN, range_to = NAN;

/* x if it's on the screen, else the default: a fraction of the way across. */
static double on_screen(double x, double fraction) {
    return isfinite(x) && x >= xmin && x <= xmax ? x : x_of((int) lround((W - 1) * fraction));
}

/* The axes (their numbers if `labels`) and the curves on a clear screen: how
 * many curves. */
static int draw_plot(bool labels) {
    px->clear();
    draw_axes(labels);
    int any = 0;
    for (int i = 0; i < NEQ; i++)
        if (live[i]) {
            draw_curve(i);
            any++;
        }
    return any;
}

/* The zoom box (ZOOM, 5): a cross a quarter of the way in; the arrow tabs,
 * 4 6 8 2 or ▲ ▼ move it (SHIFT: 10), ENTER marks a corner, again the other,
 * and the box is the window: 1. BACK or EXIT: 0, the window as it was.
 * PX_KEY_QUIT. */
static int zoom_box(void) {
    static const char *const tabs[6] = {"ENTER", "\x10", "\x0f", S_UP, S_DOWN, "BACK"};
    int c = (W - 1) / 4, r = (GH - 1) / 4, corners = 0;
    double x0 = 0, y0 = 0; /* the first corner */
    message[0] = 0;
    for (;;) {
        draw_plot(true);
        if (corners) { /* from the first corner to the cross, dashed */
            int c0 = col_of(x0), r0 = row_of(y0), count = 0;
            style_line(3, c0, r0, c, r0, &count);
            style_line(3, c, r0, c, r, &count);
            style_line(3, c, r, c0, r, &count);
            style_line(3, c0, r, c0, r0, &count);
        }
        px->line(c - 4, r, c + 4, r, 1);
        px->line(c, r - 4, c, r + 4, 1);
        double v[2] = {x_of(c), y_of(r)};
        char text[64];
        fit_numbers(text, sizeof(text), corners ? "Corner 2: x=%s y=%s" : "Corner 1: x=%s y=%s", v, 2);
        label(2, 2, message[0] ? message : text, PX_FONT_SMALL);
        menu(tabs, -1);
        px->show();
        arrow_tabs = true; /* held, they repeat */
        int k = next_key();
        arrow_tabs = false;
        if (k == PX_KEY_QUIT)
            return k;
        if (k == K_SHIFT)
            continue;
        bool sh = shift;
        shift = false;
        message[0] = 0;
        int step = sh ? 10 : 1, digit = digit_of(k);
        if (digit == 4 || k == K_TOP(1))
            c -= step;
        else if (digit == 6 || k == K_TOP(2))
            c += step;
        else if (digit == 8 || k == K_TOP(3) || k == K_UP)
            r -= step;
        else if (digit == 2 || k == K_TOP(4) || k == K_DOWN)
            r += step;
        else if (k == K_EXIT || k == K_BACK || k == K_TOP(5))
            return 0;
        else if ((k == K_ENTER || k == K_TOP(0)) && !corners) {
            x0 = x_of(c), y0 = y_of(r);
            corners = 1;
            c = (W - 1) * 3 / 4, r = (GH - 1) * 3 / 4;
        } else if (k == K_ENTER || k == K_TOP(0)) {
            double a = fmin(x0, x_of(c)), b = fmax(x0, x_of(c)), lo = fmin(y0, y_of(r)), hi = fmax(y0, y_of(r));
            if (!window_ok(a, b) || !window_ok(lo, hi)) {
                snprintf(message, sizeof(message), "Too small a box");
                continue;
            }
            xmin = a, xmax = b, ymin = lo, ymax = hi;
            return 1;
        }
        c = c < 0 ? 0 : c >= W ? W - 1 : c;
        r = r < 0 ? 0 : r >= GH ? GH - 1 : r;
    }
}

/* The graph: back to the editor with EXIT or <-; PX_KEY_QUIT ends all. */
static int graph(void) {
    bool tracing = false;
    int t = 0, col = W / 2;
    double at = NAN;                     /* the dot's x, when an analysis put it between columns */
    int pick = -1;    /* ROOT MIN MAX \x03dx dy/dx (the SHIFT tab) while its range or point is chosen */
    double end = NAN; /* the range's first end, chosen */
    double found[MAX_FOUND + 1]; /* ROOT's, MIN's, MAX's, ISECT's points: with more than one, ▲ ▼ go round them */
    bool found_more = false; /* there were more than MAX_FOUND: the count says 32+ */
    int found_with[MAX_FOUND];  /* ISECT's: the curve t meets there */
    bool follow = true; /* the window goes to the dot if it's off the screen: not after a pan */
    int nfound = 0, ifound = 0, found_by = 0; /* how many, the dot's, and which (0 ROOT, 1 MIN, 2 MAX, 3 ISECT) */
    double shade_a = NAN, shade_b = NAN; /* the area just integrated, till the next key */
    double tangent_x = NAN, tangent_m = NAN; /* dy/dx's point and slope: its line, till the next key */
    char result[64] = "";                /* an analysis's, in the trace box till the next key */
    double last_area = NAN, last_slope = NAN; /* the last \x03dx and dy/dx: STO's */
    message[0] = 0;
    for (;;) {
        if (tracing && follow) { /* the dot's point off the screen: the window goes to it, the same size */
            double x = isfinite(at) ? at : x_of(col), y = feval(t, x);
            if (x < xmin || x > xmax) {
                double half = (xmax - xmin) / 2;
                xmin = x - half, xmax = x + half;
                col = col_of(x);
            }
            if (isfinite(y) && (y < ymin || y > ymax)) {
                double half = (ymax - ymin) / 2;
                ymin = y - half, ymax = y + half;
            }
        }
        int any = draw_plot(!tracing);
        if (tracing && isfinite(shade_a))
            shade(t, shade_a, shade_b);
        if (tracing && pick == 5) { /* choosing dy/dx's point: its tangent as the dot goes */
            pair_t p = {t, -1};
            tangent_x = isfinite(at) ? at : x_of(col);
            tangent_m = calc_slope(pair_eval, &p, tangent_x);
        }
        if (tracing && isfinite(tangent_m)) { /* the tangent: 60 pixels each way from the point, solid */
            double y = feval(t, tangent_x);
            double slope = -tangent_m * ((xmax - xmin) / (W - 1)) / ((ymax - ymin) / (GH - 1)); /* rows a column */
            double reach = 60 / sqrt(1 + slope * slope);
            int c0 = col_of(tangent_x), r0 = row_of(y), count = 0;
            if (isfinite(y) && isfinite(reach))
                style_line(0, (int) lround(c0 - reach), (int) lround(r0 - slope * reach), (int) lround(c0 + reach),
                           (int) lround(r0 + slope * reach), &count);
        }
        if (tracing && isfinite(end)) /* the range's first end: a dashed line */
            for (int r = 0; r < GH; r++)
                if (r / 3 % 2 == 0)
                    px->pixel(col_of(end), r, 1);
        for (int i = 0; tracing && i < nfound; i++) /* what was found: rings on the curve */
            px->ellipse(col_of(found[i]), row_of(feval(t, found[i])), 2, 2, 1, 1);
        if (tracing && pick >= 0) /* where the dot is, a dotted line: seen with the curve off the screen too */
            for (int r = 0, dc = col_of(isfinite(at) ? at : x_of(col)); r < GH; r += 2)
                px->pixel(dc, r, 1);
        static const char *const more[6] = {"ROOT", "MIN", "MAX", "ISECT", ("\x03" "dx"), "dy/dx"}; /* by pick */
        if (tracing && nfound > 1) { /* going round them: which one */
            static const char *const what[3] = {"root", "min", "max"};
            char fmt[64];
            double v[2] = {found[ifound], feval(t, found[ifound])};
            if (found_by == 3) /* a crossing */
                snprintf(fmt, sizeof(fmt), "Y%d=Y%d %d/%d%s x=%%s y=%%s", t + 1, found_with[ifound] + 1, ifound + 1,
                         nfound, found_more ? "+" : "");
            else
                snprintf(fmt, sizeof(fmt), found_by == 0 ? "Y%d %s %d/%d%s x=%%s" : "Y%d %s %d/%d%s x=%%s y=%%s",
                         t + 1, what[found_by], ifound + 1, nfound, found_more ? "+" : "");
            fit_numbers(result, sizeof(result), fmt, v, found_by == 0 ? 1 : 2);
        }
        if (tracing && pick >= 0 && !result[0]) { /* choosing: From, To (dy/dx: At) and where the dot is */
            double v[2] = {isfinite(at) ? at : x_of(col), 0};
            char fmt[64];
            v[1] = pick == 5 ? tangent_m : feval(t, v[0]); /* dy/dx: the slope there */
            if (pick == 5)
                snprintf(fmt, sizeof(fmt), "At: x=%%s dy/dx=%%s");
            else
                snprintf(fmt, sizeof(fmt), "%s %s: x=%%s y=%%s", more[pick], isnan(end) ? "From" : "To");
            fit_numbers(result, sizeof(result), fmt, v, 2);
        }
        if (tracing)
            draw_trace(t, isfinite(at) ? at : x_of(col), result[0] ? result : NULL);
        else if (message[0])
            label(2, 2, message, PX_FONT_SMALL);
        else if (!any)
            label(2, 2, "Nothing to draw: EXIT", PX_FONT_SMALL);
        static const char *const labels[6] = {"TRACE", "FIT", "EQUAL", "HOME", "ZOOM", "BACK"};
        const char *shifted[6] = {"ROOT", "MIN", "MAX", ("\x03" "dx"), "dy/dx", "ISECT"};
        if (any < 2)
            shifted[5] = ""; /* ISECT: with one curve, nothing to meet */
        static const char *const root_tabs[6] = {"", "", "", S_UP, S_DOWN, "BACK"};
        arrow_tabs = nfound > 1 && !shift;
        if (shift)
            menu(shifted, -1);
        else if (nfound > 1) /* going round what was found */
            menu(root_tabs, -1);
        else
            menu(labels, tracing ? 0 : -1);
        px->show();

        int k = next_key();
        arrow_tabs = false; /* the tabs are words again elsewhere */
        if (k == PX_KEY_QUIT)
            return k;
        if (k == K_SHIFT)
            continue;
        bool sh = shift;
        shift = false; /* SHIFT is for one key */
        message[0] = 0;
        result[0] = 0;
        follow = true; /* a pan turns it off (SHIFT, not a key of its own, leaves it) */
        int r = PX_KEY_ROW(k), c = PX_KEY_COL(k), digit = digit_of(k);
        if (k == K_STO && tracing) { /* the CAS's: the value onto its stack, and back there */
            /* expr_format, not printf's %g: the calculator's printed 1E-16 as 0.0000000000000 */
            double x = isfinite(at) ? at : x_of(col), y = feval(t, x);
            char n1[32], n2[32];
            if (isfinite(shade_a)) {
                expr_format(g->push, g->push_size, last_area, 12);
                expr_format(n1, sizeof(n1), shade_a, 6);
                expr_format(n2, sizeof(n2), shade_b, 6);
                snprintf(g->push_label, (size_t) g->label_size, "\x03Y%d %s..%s", t + 1, n1, n2);
            } else if (isfinite(tangent_m)) {
                expr_format(g->push, g->push_size, last_slope, 12);
                expr_format(n1, sizeof(n1), tangent_x, 6);
                snprintf(g->push_label, (size_t) g->label_size, "dY%d/dx at %s", t + 1, n1);
            } else {
                if (fabs(y) < 1e-12 * (ymax - ymin))
                    y = 0; /* rounding's, at a root found (as the trace shows it) */
                expr_format(n1, sizeof(n1), x, 12);
                expr_format(n2, sizeof(n2), y, 12);
                snprintf(g->push, (size_t) g->push_size, "[%s,%s]", n1, n2);
                snprintf(g->push_label, (size_t) g->label_size, "Y%d point", t + 1);
            }
            return 0;
        }
        if (nfound > 1 && !sh && (k == K_EXIT || k == K_BACK || k == K_TOP(5))) {
            nfound = 0; /* done with them: tracing on from this one */
            continue;
        }
        if (nfound > 1 && !sh && (k == K_TOP(0) || k == K_TOP(1) || k == K_TOP(2)))
            continue; /* no tabs there */
        if (nfound > 1 && !sh && (k == K_UP || k == K_DOWN || k == K_TOP(3) || k == K_TOP(4) || k == K_ENTER)) {
            /* the next root to the right (down: to the left), round */
            ifound = (ifound + (k == K_DOWN || k == K_TOP(4) ? nfound - 1 : 1)) % nfound;
            at = found[ifound];
            col = col_of(at);
            continue;
        }
        nfound = 0;
        shade_a = NAN;
        tangent_m = NAN;
        double cx = (xmin + xmax) / 2, cy = (ymin + ymax) / 2;
        if (tracing) {
            cx = isfinite(at) ? at : x_of(col);
            double y = feval(t, cx);
            if (isfinite(y))
                cy = y;
        }
        int curves = 0;
        for (int i = 0; i < NEQ; i++)
            curves += live[i];
        if (sh && k == K_TOP(5) && curves < 2)
            continue; /* ISECT, not on the menu */
        if (sh && r == 0) { /* ROOT MIN MAX \x03dx dy/dx ISECT, TRACE on if it isn't */
            if (!tracing) {
                for (t = 0; t < NEQ && !live[t]; t++)
                    ;
                if (t == NEQ) {
                    t = 0;
                    snprintf(message, sizeof(message), "Nothing to draw");
                    continue;
                }
                tracing = true;
                col = W / 2;
                at = NAN;
                cx = x_of(col);
            }
            end = NAN;
            pick = -1;
            static const int tab_pick[6] = {0, 1, 2, 4, 5, 3}; /* the tab's: 3 ISECT, 4 \x03dx, 5 dy/dx */
            pick = tab_pick[c]; /* the range (dy/dx: the point) first, with ENTER */
            if (pick != 5) { /* From: the last range's, or a quarter of the way across */
                at = on_screen(range_from, 0.25);
                col = col_of(at);
            }
            continue;
        }
        if (pick >= 0 && k == K_ENTER && pick != 5 && isnan(end)) {
            end = cx; /* From; then To: the last range's, or three quarters of the way */
            at = on_screen(range_to, 0.75);
            col = col_of(at);
            continue;
        }
        if (pick >= 0 && k == K_ENTER) { /* the other end (dy/dx: the point): the answer */
            pair_t p = {t, -1};
            double a = fmin(end, cx), b = fmax(end, cx), v[3];
            if (pick != 5)
                range_from = end, range_to = cx; /* the next one's */
            char fmt[64];
            ifound = 0;
            found_by = pick;
            found_more = false;
            if (pick == 0 || pick == 3) { /* ROOT: its roots; ISECT: where it meets the others. All, left to right */
                nfound = 0;
                for (int u = pick == 0 ? -1 : 0; u < (pick == 0 ? 0 : NEQ); u++) { /* -1: the roots */
                    pair_t q = {t, u};
                    double xs[MAX_FOUND + 1]; /* one more than kept: to know there were more */
                    int n = u < 0 || (u != t && live[u]) ? calc_roots(pair_eval, &q, a, b, xs, MAX_FOUND + 1) : 0;
                    if (n > MAX_FOUND)
                        found_more = true, n = MAX_FOUND;
                    for (int i = 0; i < n; i++) { /* in place, in order; past MAX_FOUND the rightmost go */
                        if (nfound == MAX_FOUND && xs[i] >= found[nfound - 1]) {
                            found_more = true;
                            continue;
                        }
                        if (nfound == MAX_FOUND)
                            found_more = true, nfound--;
                        int j = nfound++;
                        for (; j > 0 && found[j - 1] > xs[i]; j--)
                            found[j] = found[j - 1], found_with[j] = found_with[j - 1];
                        found[j] = xs[i], found_with[j] = u;
                    }
                }
                if (nfound == 0)
                    snprintf(result, sizeof(result), pick == 0 ? "Y%d: no root there" : "Y%d meets no curve there",
                             t + 1);
                else { /* one: said here; several: as they're gone round */
                    at = v[0] = found[0];
                    v[1] = feval(t, at);
                    if (pick == 3)
                        snprintf(fmt, sizeof(fmt), "Y%d=Y%d x=%%s y=%%s", t + 1, found_with[0] + 1);
                    else
                        snprintf(fmt, sizeof(fmt), "Y%d root x=%%s", t + 1);
                    fit_numbers(result, sizeof(result), fmt, v, pick == 3 ? 2 : 1);
                }
            } else if (pick == 1 || pick == 2) {
                const char *what = pick == 2 ? "max" : "min"; /* all the tied ones, as ROOT's */
                nfound = calc_extremes(pair_eval, &p, a, b, pick == 2, found, MAX_FOUND + 1);
                if (nfound > MAX_FOUND)
                    found_more = true, nfound = MAX_FOUND;
                if (nfound == 0)
                    snprintf(result, sizeof(result), "Y%d: no %s, not finite", t + 1, what);
                else {
                    at = found[0];
                    v[0] = at;
                    v[1] = feval(t, at);
                    snprintf(fmt, sizeof(fmt), "Y%d %s x=%%s y=%%s", t + 1, what); /* several: drawn as they're gone round */
                    fit_numbers(result, sizeof(result), fmt, v, 2);
                }
            } else if (pick == 4) {
                int status;
                v[0] = a, v[1] = b;
                v[2] = last_area = calc_integral(pair_eval, &p, a, b, &status);
                if (status == CALC_NONE)
                    snprintf(result, sizeof(result), "\x03Y%d: none, not finite", t + 1);
                else {
                    shade_a = a, shade_b = b;
                    snprintf(fmt, sizeof(fmt), "\x03 %%s to %%s %s%%s", status == CALC_ROUGH ? "~" : "=");
                    fit_numbers(result, sizeof(result), fmt, v, 3);
                }
            } else {
                v[0] = cx;
                v[1] = last_slope = calc_slope(pair_eval, &p, cx);
                tangent_x = cx, tangent_m = v[1];
                snprintf(fmt, sizeof(fmt), "Y%d x=%%s dy/dx=%%s", t + 1);
                fit_numbers(result, sizeof(result), fmt, v, 2);
            }
            if (isfinite(at))
                col = col_of(at);
            pick = -1;
            end = NAN;
            continue;
        }
        if (k == K_EXIT || k == K_BACK || k == K_TOP(5)) { /* the BACK tab too */
            if (pick >= 0)
                pick = -1, end = NAN; /* the range, forgotten */
            else if (tracing)
                tracing = false;
            else
                return 0;
        } else if (k == K_TOP(0)) { /* TRACE: on, then the next curve (EXIT ends it) */
            if (!tracing) {
                for (t = 0; t < NEQ && !live[t]; t++)
                    ;
                tracing = t < NEQ;
                col = W / 2;
                at = NAN;
                pick = -1;
                end = NAN;
            } else
                for (int n = 0; n < NEQ; n++) { /* the next curve there is, at the same x */
                    t = (t + 1) % NEQ;
                    if (live[t])
                        break;
                }
        } else if (k == K_TOP(1)) { /* FIT, EQUAL, HOME: the window they set stays; the dot keeps its column */
            fit();
            at = NAN, follow = false;
        } else if (k == K_TOP(2)) {
            double half = (xmax - xmin) / (W - 1) * (GH - 1) / 2;
            ymin = cy - half; /* about the middle, or the traced point */
            ymax = cy + half;
            at = NAN, follow = false;
        } else if (k == K_TOP(3)) {
            xmin = ymin = -10;
            xmax = ymax = 10;
            at = NAN, follow = false;
        } else if (k == K_TOP(4) || digit == 5) { /* ZOOM, 5: the zoom box; a range being chosen is forgotten */
            pick = -1, end = NAN;
            int z = zoom_box();
            if (z == PX_KEY_QUIT)
                return z;
            if (z == 1)
                tracing = false; /* else the window would go back to the dot */
        } else if (k == K_CHS) { /* the axis numbers: small or mini */
            graph_axis_mini = !graph_axis_mini;
        } else if (k == K_ADD || k == K_SUB) {
            zoom(k == K_ADD ? 0.5 : 2, cx, cy);
            if (tracing)
                col = col_of(cx);
        } else if (tracing && (k == K_UP || k == K_DOWN)) {
            /* along the curve: up to a bigger x, down to a smaller */
            if (isfinite(at)) {
                col = col_of(at);
                if (col < 0 || col >= W) { /* panned off the screen: the window back on it first */
                    double half = (xmax - xmin) / 2;
                    xmin = at - half, xmax = at + half;
                    col = col_of(at);
                }
            }
            at = NAN;
            col += (k == K_UP ? 1 : -1) * (sh ? 10 : 1);
            if (col < 0 || col >= W) { /* off the edge: the window follows */
                double shift_x = (xmax - xmin) / 4 * (col < 0 ? -1 : 1);
                xmin += shift_x;
                xmax += shift_x;
                col = col < 0 ? col + (W - 1) / 4 : col - (W - 1) / 4;
            }
        } else if (digit == 4 || digit == 6 || digit == 8 || digit == 2) {
            /* pan a quarter (SHIFT: an eighth); tracing, the dot stays on its point,
             * going with the graph -- off the screen too, till it's moved */
            double sx = (xmax - xmin) / (sh ? 8 : 4), sy = (ymax - ymin) / (sh ? 8 : 4);
            if (!isfinite(at))
                at = x_of(col);
            follow = false;
            if (digit == 4)
                xmin -= sx, xmax -= sx;
            if (digit == 6)
                xmin += sx, xmax += sx;
            if (digit == 8)
                ymin += sy, ymax += sy;
            if (digit == 2)
                ymin -= sy, ymax -= sy;
            col = col_of(at);
        } else if (tracing && k == K_ENTER) { /* the point to the middle */
            double hx = (xmax - xmin) / 2, hy = (ymax - ymin) / 2;
            xmin = cx - hx, xmax = cx + hx, ymin = cy - hy, ymax = cy + hy;
            col = col_of(cx);
        }
    }
}

static bool isdigit_(char c) {
    return c >= '0' && c <= '9';
}

static bool isalnum_(char c) {
    return isdigit_(c) || ((c | 0x20) >= 'a' && (c | 0x20) <= 'z');
}

/* ===================== from Giac's text ===================== */

/* Giac's text as expr.c reads it, or false: log is ln to Giac and log10
 * to expr.c, and a number's exponent is e to Giac, E to expr.c (e alone is
 * the constant to both). */
bool graph_expr_text(const char *in, char *out, int size) {
    int n = 0;
    for (const char *s = in; *s != 0; s++) {
        const char *put = NULL;
        char one[2] = {*s, 0};
        bool word_before = s > in && (isalnum_(s[-1]) || s[-1] == '_');
        if (!word_before && strncmp(s, "log10(", 6) == 0) {
            put = "log(";
            s += 5;
        } else if (!word_before && strncmp(s, "log(", 4) == 0) {
            put = "ln(";
            s += 3;
        } else if (*s == 'e' && s > in && s[-1] >= '0' && s[-1] <= '9' &&
                   (isdigit_(s[1]) || ((s[1] == '-' || s[1] == '+') && isdigit_(s[2])))) {
            put = "E"; /* 1.5e-3 */
        } else
            put = one;
        int len = (int) strlen(put);
        if (n + len >= size)
            return false;
        memcpy(out + n, put, (size_t) len);
        n += len;
    }
    out[n] = 0;
    return true;
}

/* ===================== the CAS's ===================== */

void graph_set_x(double a, double b) {
    if (window_ok(a, b))
        xmin = a, xmax = b;
}

int graph_run(graph_t *request) {
    g = request;
    degrees = g->degrees;
    g->push[0] = 0;
    for (int i = 0; i < NEQ; i++) {
        live[i] = i < g->n;
        fast[i] = false;
        if (!live[i])
            continue;
        char text[EXPR_TEXT_MAX + 1];
        int at;
        fast[i] = !g->grads && graph_expr_text(g->fn[i], text, sizeof(text)) && expr_compile(&code[i], text, &at) == EXPR_OK;
        if (!fast[i])
            live[i] = g->giac_set(i, g->fn[i]);
    }
    fit();
    return graph();
}
