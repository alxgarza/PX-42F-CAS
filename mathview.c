/* Giac's answers drawn as math (mathview.h). Two steps: Giac's printed
 * text parsed into a tree of nodes (a fixed pool: nothing to free, and a
 * text too big for it is shown as text), then each node laid out as a box
 * around the math axis -- the row a fraction's bar is on -- and drawn.
 * Parentheses are left out of the tree and put back where the layout needs
 * them (a fraction's own bar groups it; a power's base may need them). */
#include "mathview.h"

#include <stdint.h>
#include <string.h>

#include "display.h"
#include "font_6x8.h"
#include "font_8x12.h"

/* ===================== the tree ===================== */

enum { K_NUM, K_SYM, K_STR, K_BIN, K_NEG, K_FACT, K_CALL, K_LIST };

/* K_BIN's operators: one byte each, the comparisons too. */
#define OP_LE 'l'
#define OP_GE 'g'
#define OP_NE 'n'
#define OP_EQ '='

#define NODES_MAX 300
#define DEPTH_MAX 24 /* deeper than this is text: the recursion stays small */

typedef struct {
    uint8_t kind, op;
    int16_t kid, next; /* first child, next sibling; -1 none */
    const char *s;     /* K_NUM, K_SYM, K_STR, K_CALL's name */
    uint16_t len;
} node_t;

static node_t nodes[NODES_MAX];
static int node_count;

typedef struct {
    const char *p;
    int depth;
    bool bad;
} parser_t;

static int new_node(parser_t *ps, int kind) {
    if (node_count == NODES_MAX) {
        ps->bad = true;
        return -1;
    }
    node_t *n = &nodes[node_count];
    memset(n, 0, sizeof(*n));
    n->kind = (uint8_t) kind;
    n->kid = n->next = -1;
    return node_count++;
}

static int bin(parser_t *ps, int op, int a, int b) {
    if (ps->bad)
        return -1;
    int n = new_node(ps, K_BIN);
    if (n < 0)
        return -1;
    nodes[n].op = (uint8_t) op;
    nodes[n].kid = (int16_t) a;
    nodes[a].next = (int16_t) b;
    return n;
}

static void skip_space(parser_t *ps) {
    while (*ps->p == ' ')
        ps->p++;
}

static bool eat(parser_t *ps, const char *tok) {
    skip_space(ps);
    size_t n = strlen(tok);
    if (strncmp(ps->p, tok, n) != 0)
        return false;
    ps->p += n;
    return true;
}

static bool is_alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static int expr(parser_t *ps);

/* Arguments or elements up to the closing bracket, chained as siblings. */
static int items(parser_t *ps, const char *close) {
    if (eat(ps, close))
        return -1;
    int first = -1, last = -1;
    do {
        int e = expr(ps);
        if (ps->bad)
            return -1;
        if (last < 0)
            first = e;
        else
            nodes[last].next = (int16_t) e;
        last = e;
    } while (eat(ps, ","));
    if (!eat(ps, close))
        ps->bad = true;
    return first;
}

static int primary(parser_t *ps) {
    skip_space(ps);
    const char *s = ps->p;
    int n;
    if (is_digit(*s) || (*s == '.' && is_digit(s[1]))) {
        const char *p = s;
        while (is_digit(*p) || *p == '.')
            p++;
        if ((*p == 'e' || *p == 'E') && (is_digit(p[1]) || ((p[1] == '-' || p[1] == '+') && is_digit(p[2])))) {
            p += 2;
            while (is_digit(*p))
                p++;
        }
        n = new_node(ps, K_NUM);
        if (n < 0)
            return -1;
        nodes[n].s = s;
        nodes[n].len = (uint16_t) (p - s);
        ps->p = p;
        return n;
    }
    if (is_alpha(*s)) {
        const char *p = s;
        while (is_alpha(*p) || is_digit(*p))
            p++;
        ps->p = p;
        /* Giac's list[...] (solve's answers) and matrix[...] (tran, idn)
         * are lists; its set[...] one in braces. */
        bool list = (p - s == 4 && memcmp(s, "list", 4) == 0) || (p - s == 6 && memcmp(s, "matrix", 6) == 0),
             set = p - s == 3 && memcmp(s, "set", 3) == 0;
        if ((list || set) && eat(ps, "[")) {
            n = new_node(ps, K_LIST);
            if (n < 0)
                return -1;
            nodes[n].op = set ? '{' : '[';
            nodes[n].kid = (int16_t) items(ps, "]");
            return n;
        }
        bool call = eat(ps, "(");
        n = new_node(ps, call ? K_CALL : K_SYM);
        if (n < 0)
            return -1;
        nodes[n].s = s;
        nodes[n].len = (uint16_t) (p - s);
        if (call)
            nodes[n].kid = (int16_t) items(ps, ")");
        return n;
    }
    if (*s == '"') {
        const char *p = strchr(s + 1, '"');
        if (p == NULL) {
            ps->bad = true;
            return -1;
        }
        n = new_node(ps, K_STR);
        if (n < 0)
            return -1;
        nodes[n].s = s;
        nodes[n].len = (uint16_t) (p + 1 - s);
        ps->p = p + 1;
        return n;
    }
    if (eat(ps, "(")) {
        n = expr(ps);
        if (!eat(ps, ")"))
            ps->bad = true;
        return n;
    }
    if (eat(ps, "[")) {
        n = new_node(ps, K_LIST);
        if (n < 0)
            return -1;
        nodes[n].op = '[';
        nodes[n].kid = (int16_t) items(ps, "]");
        return n;
    }
    ps->bad = true;
    return -1;
}

static int unary(parser_t *ps);

static int power(parser_t *ps) {
    int n = primary(ps);
    while (!ps->bad && eat(ps, "!")) {
        int f = new_node(ps, K_FACT);
        if (f < 0)
            return -1;
        nodes[f].kid = (int16_t) n;
        n = f;
    }
    if (!ps->bad && eat(ps, "^"))
        n = bin(ps, '^', n, unary(ps)); /* right to left: x^-1, a^b^c */
    return n;
}

static int unary(parser_t *ps) {
    if (++ps->depth > DEPTH_MAX) {
        ps->bad = true;
        return -1;
    }
    int n;
    if (eat(ps, "-")) {
        int a = unary(ps);
        n = ps->bad ? -1 : new_node(ps, K_NEG);
        if (n >= 0)
            nodes[n].kid = (int16_t) a;
    } else {
        eat(ps, "+");
        n = power(ps);
    }
    ps->depth--;
    return n;
}

static int term(parser_t *ps) {
    int n = unary(ps);
    while (!ps->bad) {
        int op = eat(ps, "*") ? '*' : eat(ps, "/") ? '/' : 0;
        if (op == 0)
            break;
        n = bin(ps, op, n, unary(ps));
    }
    return n;
}

static int sum(parser_t *ps) {
    int n = term(ps);
    while (!ps->bad) {
        int op = eat(ps, "+") ? '+' : eat(ps, "-") ? '-' : 0;
        if (op == 0)
            break;
        n = bin(ps, op, n, term(ps));
    }
    return n;
}

static int expr(parser_t *ps) {
    int n = sum(ps);
    if (ps->bad)
        return -1;
    /* The two-letter ones first: "<=" isn't "<" then "=". */
    int op = eat(ps, "==")   ? OP_EQ
             : eat(ps, "<=") ? OP_LE
             : eat(ps, ">=") ? OP_GE
             : eat(ps, "!=") ? OP_NE
             : eat(ps, "=")  ? OP_EQ
             : eat(ps, "<")  ? '<'
             : eat(ps, ">")  ? '>'
                             : 0;
    if (op != 0)
        n = bin(ps, op, n, sum(ps));
    return n;
}

/* The whole text, or -1 if any of it isn't math this knows. */
static int parse(const char *text) {
    node_count = 0;
    parser_t ps = {text, 0, false};
    int n = expr(&ps);
    skip_space(&ps);
    return ps.bad || *ps.p != 0 ? -1 : n;
}

/* ===================== the layout ===================== */

/* A box: its width, and its rows above the axis (asc) and from it down
 * (desc, the axis row among them). */
typedef struct {
    int w, asc, desc;
} ext_t;

/* Level 0 the 8 x 12 font, 1 the 6 x 8 (exponents, and theirs). Where the
 * axis falls in each one's cell: the middle of its digits' ink (rows 1-10
 * of 12, 0-6 of 8), the row a "-" is on. */
static const display_font_t *const FONT[2] = {&font_8x12, &font_6x8};
static const int ASC[2] = {6, 3}, DESC[2] = {6, 5};
static const int OP_GAP[2] = {1, 0}; /* each side of + - = */

/* A row being laid out, left to right, measured or drawn: x where it
 * starts, y its axis. */
typedef struct {
    bool draw;
    int x, y, level;
    ext_t e;
} row_t;

static void pixel(int x, int y) {
    if (x >= 0 && x < DISPLAY_WIDTH && y >= 0 && y < DISPLAY_HEIGHT)
        display_set_pixel((uint8_t) x, (uint8_t) y, true);
}

static void hline(int x0, int x1, int y) {
    for (int x = x0; x <= x1; x++)
        pixel(x, y);
}

static void vline(int x, int y0, int y1) {
    for (int y = y0; y <= y1; y++)
        pixel(x, y);
}

static void line(int x0, int y0, int x1, int y1) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    while (true) {
        pixel(x0, y0);
        if (x0 == x1 && y0 == y1)
            return;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/* Only the ink: display_draw_char() also clears its cell's blank pixels,
 * which would cut a line drawn beside it. */
static void ink_char(const display_font_t *f, char c, int x, int y) {
    if ((uint8_t) c < f->first_char || (uint8_t) c > f->last_char)
        return; /* a string's UTF-8 */
    const uint8_t *g = f->data + ((uint8_t) c - f->first_char) * f->bytes_per_char;
    for (int i = 0; i < f->width * f->height; i++)
        if (g[i >> 3] & (0x80 >> (i & 7)))
            pixel(x + i % f->width, y + i / f->width);
}

static void grow(row_t *r, ext_t e) {
    r->e.w += e.w;
    if (e.asc > r->e.asc)
        r->e.asc = e.asc;
    if (e.desc > r->e.desc)
        r->e.desc = e.desc;
}

static int here(const row_t *r) {
    return r->x + r->e.w;
}

static void text(row_t *r, const char *s, int len) {
    const display_font_t *f = FONT[r->level];
    if (r->draw)
        for (int i = 0; i < len; i++)
            ink_char(f, s[i], here(r) + i * f->advance, r->y - ASC[r->level]);
    grow(r, (ext_t) {len * f->advance, ASC[r->level], DESC[r->level]});
}

static void gap(row_t *r, int w) {
    r->e.w += w;
}

/* An opening or closing ( [ | around something of ext e: the font's
 * when it's a line high, else drawn to its height. */
static void bracket(row_t *r, char c, ext_t e) {
    int lv = r->level;
    if (e.asc <= ASC[lv] && e.desc <= DESC[lv]) {
        text(r, &c, 1);
        return;
    }
    int x = here(r), top = r->y - e.asc - 1, bot = r->y + e.desc;
    bool open = c == '(' || c == '[';
    int stem = open ? x + 1 : x + 3, tip = open ? x + 3 : x + 1;
    if (r->draw) {
        if (c == '(' || c == ')') {
            vline(stem, top + 2, bot - 2);
            pixel((stem + tip) / 2, top + 1);
            pixel(tip, top);
            pixel((stem + tip) / 2, bot - 1);
            pixel(tip, bot);
        } else if (c == '|') {
            vline(x + 2, top, bot);
        } else {
            vline(stem, top, bot);
            hline(open ? stem : tip, open ? tip : stem, top);
            hline(open ? stem : tip, open ? tip : stem, bot);
        }
    }
    grow(r, (ext_t) {5, e.asc + 1, e.desc + 1});
}

static ext_t layout(int n, int level, bool draw, int x, int y);
static void put(row_t *r, int n, bool parens);

/* An exponent after what's in the row: in the small font, its foot a
 * little below the top of what it raises. */
static void superscript(row_t *r, int n) {
    ext_t ex = layout(n, 1, false, 0, 0);
    int ey = r->y - r->e.asc + (r->level == 0 ? 6 : 3) - ex.desc;
    if (r->draw)
        layout(n, 1, true, here(r), ey);
    grow(r, (ext_t) {ex.w, ex.asc + (r->y - ey), 0});
}

/* num over den, the bar on the axis, a pixel wider than both each side. */
static void fraction(row_t *r, int num_n, int den_n) {
    ext_t num = layout(num_n, r->level, false, 0, 0), den = layout(den_n, r->level, false, 0, 0);
    int w = (num.w > den.w ? num.w : den.w) + 2, x = here(r);
    if (r->draw) {
        hline(x, x + w - 1, r->y);
        layout(num_n, r->level, true, x + (w - num.w) / 2, r->y - num.desc);
        layout(den_n, r->level, true, x + (w - den.w) / 2, r->y + 1 + den.asc);
    }
    grow(r, (ext_t) {w, num.asc + num.desc, 1 + den.asc + den.desc});
}

/* A node in the row, in parentheses if asked. */
static void put(row_t *r, int n, bool parens) {
    ext_t e = layout(n, r->level, false, 0, 0);
    if (parens)
        bracket(r, '(', e);
    layout(n, r->level, r->draw, here(r), r->y);
    grow(r, e);
    if (parens)
        bracket(r, ')', e);
}

/* Siblings from n, with commas between. */
static void put_items(row_t *r, int n) {
    for (; n >= 0; n = nodes[n].next) {
        put(r, n, false);
        if (nodes[n].next >= 0)
            text(r, ",", 1);
    }
}

/* Siblings in brackets: measured first, for the brackets' height. */
static void put_group(row_t *r, char open, char close, int first) {
    row_t m = {false, 0, 0, r->level, {0, 0, 0}};
    put_items(&m, first);
    bracket(r, open, m.e);
    put_items(r, first);
    bracket(r, close, m.e);
}

static bool is_op(int n, const char *ops) {
    return n >= 0 && nodes[n].kind == K_BIN && strchr(ops, nodes[n].op) != NULL;
}

#define SUMS  "+-"
#define RELS  "=<>lgn"
#define LOOSE "+-=<>lgn" /* what a product's or a power's part needs parentheses for */

/* A number, -3, 1/6: what can go right before a letter (2x, 1/6 x^3). */
static bool is_number(int n) {
    const node_t *nd = &nodes[n];
    if (nd->kind == K_NEG)
        return is_number(nd->kid);
    if (nd->kind == K_BIN && nd->op == '/')
        return is_number(nd->kid) && is_number(nodes[nd->kid].next);
    return nd->kind == K_NUM;
}

/* Whether n shows a number first (or a fraction): what 2 can't be put
 * right before. */
static bool starts_with_number(int n) {
    switch (nodes[n].kind) {
        case K_NUM:
        case K_NEG: return true;
        case K_FACT: return starts_with_number(nodes[n].kid);
        case K_BIN: return nodes[n].op == '/' || starts_with_number(nodes[n].kid);
        default: return false;
    }
}

static bool is_name(int n, const char *name) {
    return nodes[n].len == strlen(name) && memcmp(nodes[n].s, name, nodes[n].len) == 0;
}

static bool is_op(int n, const char *ops);

/* Whether n shows a sign first that no name runs into: pi, a root, |, a
 * parenthesis. */
static bool starts_with_sign(int n) {
    switch (nodes[n].kind) {
        case K_SYM: return is_name(n, "pi");
        case K_CALL: return is_name(n, "sqrt") || is_name(n, "abs");
        case K_LIST: return true;
        case K_BIN: return is_op(n, "+-=<>lgn") || (nodes[n].op != '/' && starts_with_sign(nodes[n].kid));
        default: return false;
    }
}

static int count(int n) {
    int k = 0;
    for (; n >= 0; n = nodes[n].next)
        k++;
    return k;
}

#define COLS_MAX 16

/* A list of lists all as long: a matrix. Its columns, or 0 (and for one
 * too wide to show). */
static int matrix_cols(int n) {
    int first = nodes[n].kid, cols = -1;
    if (first < 0)
        return 0;
    for (int row = first; row >= 0; row = nodes[row].next) {
        if (nodes[row].kind != K_LIST)
            return 0;
        int c = count(nodes[row].kid);
        if (c == 0 || c > COLS_MAX || (cols >= 0 && c != cols))
            return 0;
        cols = c;
    }
    return cols;
}

static ext_t matrix(int n, int level, bool draw, int x, int y, int cols) {
    int col_w[COLS_MAX] = {0}, h = 0, rows = 0;
    const int col_gap = level == 0 ? 8 : 5, row_gap = 1;
    for (int row = nodes[n].kid; row >= 0; row = nodes[row].next, rows++) {
        int asc = 0, desc = 0, c = 0;
        for (int cell = nodes[row].kid; cell >= 0; cell = nodes[cell].next, c++) {
            ext_t e = layout(cell, level, false, 0, 0);
            if (e.w > col_w[c])
                col_w[c] = e.w;
            asc = e.asc > asc ? e.asc : asc;
            desc = e.desc > desc ? e.desc : desc;
        }
        h += asc + desc;
    }
    h += (rows - 1) * row_gap;
    int w = 0;
    for (int c = 0; c < cols; c++)
        w += col_w[c] + (c > 0 ? col_gap : 0);
    ext_t inner = {w, h / 2, h - h / 2};
    row_t r = {draw, x, y, level, {0, 0, 0}};
    bracket(&r, '[', inner);
    gap(&r, 2);
    if (draw) {
        int top = y - inner.asc;
        for (int row = nodes[n].kid; row >= 0; row = nodes[row].next) {
            int asc = 0, desc = 0;
            for (int cell = nodes[row].kid; cell >= 0; cell = nodes[cell].next) {
                ext_t e = layout(cell, level, false, 0, 0);
                asc = e.asc > asc ? e.asc : asc;
                desc = e.desc > desc ? e.desc : desc;
            }
            int cx = here(&r), c = 0;
            for (int cell = nodes[row].kid; cell >= 0; cell = nodes[cell].next, c++) {
                ext_t e = layout(cell, level, false, 0, 0);
                layout(cell, level, true, cx + (col_w[c] - e.w) / 2, top + asc); /* centred in its column */
                cx += col_w[c] + col_gap;
            }
            top += asc + desc + row_gap;
        }
    }
    grow(&r, inner);
    gap(&r, 2);
    bracket(&r, ']', inner);
    return r.e;
}

/* The box of node n at that level, drawn too if draw: its axis at y, its
 * left at x. */
static ext_t layout(int n, int level, bool draw, int x, int y) {
    node_t *nd = &nodes[n];
    row_t r = {draw, x, y, level, {0, 0, 0}};
    int a = nd->kid, b = a >= 0 ? nodes[a].next : -1;
    switch (nd->kind) {
        case K_NUM:
        case K_STR: text(&r, nd->s, nd->len); break;
        case K_SYM:
            if (is_name(n, "pi"))
                text(&r, "\x07", 1); /* the fonts' pi */
            else
                text(&r, nd->s, nd->len);
            break;
        case K_NEG:
            text(&r, "-", 1);
            put(&r, a, is_op(a, LOOSE) || nodes[a].kind == K_NEG);
            break;
        case K_FACT:
            put(&r, a, nodes[a].kind != K_NUM && nodes[a].kind != K_SYM && nodes[a].kind != K_CALL);
            text(&r, "!", 1);
            break;
        case K_CALL:
            if (is_name(n, "sqrt") && count(a) == 1) {
                ext_t e = layout(a, level, false, 0, 0);
                if (draw) {
                    int top = y - e.asc - 2, bot = y + e.desc - 1;
                    line(x, bot - 4, x + 1, bot - 4);
                    line(x + 2, bot - 3, x + 3, bot);
                    line(x + 4, bot - 1, x + 5, top);
                    hline(x + 6, x + 7 + e.w, top);
                    layout(a, level, true, x + 7, y);
                }
                return (ext_t) {8 + e.w, e.asc + 2, e.desc};
            }
            if (is_name(n, "exp") && count(a) == 1) { /* e to the power; exp(1) is e */
                text(&r, "e", 1);
                if (!(nodes[a].kind == K_NUM && nodes[a].len == 1 && nodes[a].s[0] == '1'))
                    superscript(&r, a);
                break;
            }
            if (is_name(n, "abs") && count(a) == 1) {
                put_group(&r, '|', '|', a);
                break;
            }
            text(&r, nd->s, nd->len);
            put_group(&r, '(', ')', a);
            break;
        case K_LIST: {
            int cols = nd->op == '[' ? matrix_cols(n) : 0;
            if (cols > 0)
                return matrix(n, level, draw, x, y, cols);
            put_group(&r, (char) nd->op, nd->op == '{' ? '}' : ']', a);
            break;
        }
        case K_BIN:
            switch (nd->op) {
                case '/':
                    if (nodes[a].kind == K_NEG) { /* -1/2: the sign before the bar */
                        text(&r, "-", 1);
                        a = nodes[a].kid;
                    }
                    fraction(&r, a, b);
                    break;
                case '^': {
                    int k = nodes[a].kind; /* the base in parentheses unless it's one thing */
                    put(&r, a, !(k == K_NUM || k == K_SYM || k == K_CALL || k == K_LIST));
                    superscript(&r, b);
                    break;
                }
                case '*': {
                    if (nodes[b].kind == K_CALL && is_name(b, "order_size")) {
                        /* series()'s remainder, x^6*order_size(x): O(x^6) */
                        text(&r, "O", 1);
                        put(&r, a, true); /* a alone: put_group() would go on to its sibling, b */
                        break;
                    }
                    put(&r, a, is_op(a, LOOSE));
                    /* 2x, -2x, 2 pi sqrt(3), (a+b)(a-b); a dot before a
                     * number (2 3, and 2 1/3 not to look like two and a
                     * third) and between letters (x y isn't the name xy). */
                    bool juxtapose = !starts_with_number(b) && (is_number(a) || starts_with_sign(b));
                    if (!juxtapose) {
                        int d = level == 0 ? 4 : 3;
                        if (draw) {
                            pixel(here(&r) + 1, y - 1);
                            pixel(here(&r) + 2, y - 1);
                            pixel(here(&r) + 1, y);
                            pixel(here(&r) + 2, y);
                        }
                        gap(&r, d);
                    }
                    put(&r, b, is_op(b, LOOSE) || nodes[b].kind == K_NEG);
                    break;
                }
                default: { /* + - and the comparisons */
                    static const char shown[][2] = {{'l', 9}, {'g', 11}, {'n', 12}};
                    char c = (char) nd->op;
                    for (unsigned i = 0; i < sizeof(shown) / sizeof(shown[0]); i++)
                        if (shown[i][0] == c)
                            c = shown[i][1];
                    bool rel = strchr(RELS, nd->op) != NULL;
                    put(&r, a, rel && is_op(a, RELS));
                    gap(&r, OP_GAP[level] + rel);
                    text(&r, &c, 1);
                    gap(&r, OP_GAP[level] + rel);
                    /* a - (b + c), a + (-b) */
                    bool parens = rel ? is_op(b, RELS)
                                      : nodes[b].kind == K_NEG || (nd->op == '-' && is_op(b, SUMS));
                    put(&r, b, parens);
                    break;
                }
            }
            break;
    }
    return r.e;
}

/* ===================== mathview.h ===================== */

bool mathview_size(const char *text, int *w, int *h) {
    int n = parse(text);
    if (n < 0)
        return false;
    ext_t e = layout(n, 0, false, 0, 0);
    *w = e.w;
    *h = e.asc + e.desc;
    return true;
}

void mathview_draw(const char *text, int x, int y) {
    int n = parse(text);
    if (n < 0)
        return;
    ext_t e = layout(n, 0, false, 0, 0);
    layout(n, 0, true, x, y + e.asc);
}
