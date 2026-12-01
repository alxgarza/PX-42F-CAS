/* The USB console's command line (console.h). */
#include "console.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "complete.h"
#include "line.h"
#include "pngwrite.h"

#define LINE_MAX    400
#define HISTORY     16
#define LIST_MAX    64 /* names TAB lists at most */
#define LIST_WIDTH  78

static void (*out)(const char *s);
static char line[LINE_MAX + 1];
static int len, pos; /* pos: the cursor, where typing goes in */
static char typed[LINE_MAX + 1]; /* the line given back by console_feed() */
static char history[HISTORY][LINE_MAX + 1];
static int history_count, recall = -1;
static bool cost;
static int esc;          /* an escape sequence: 1 after ESC, 2 after ESC [ */
static unsigned char utf8[4];
static int utf8_len, utf8_want;
static bool after_cr;    /* \r\n is one ENTER */

void console_init(void (*write)(const char *s)) {
    out = write;
}

/* s, with the font's codes as UTF-8. */
static void show(const char *s) {
    char buf[64];
    int n = 0;
    for (; *s != 0; s++) {
        const char *u = *s == PI[0] ? "\xCF\x80" : *s == NE[0] ? "\xE2\x89\xA0" : NULL;
        if (n > (int) sizeof(buf) - 4) {
            buf[n] = 0;
            out(buf);
            n = 0;
        }
        if (u != NULL) {
            strcpy(buf + n, u);
            n += (int) strlen(u);
        } else
            buf[n++] = *s;
    }
    buf[n] = 0;
    out(buf);
}

/* The prompt and the line, the terminal's cursor put back at pos (each
 * character one column: pi and not-equal too). */
static void prompt(void) {
    out("> ");
    show(line);
    if (pos < len) {
        char back[16];
        snprintf(back, sizeof(back), "\033[%dD", len - pos);
        out(back);
    }
}

/* The line drawn again where it is. */
static void redraw(void) {
    out("\r\033[K");
    prompt();
}

/* The line set, the cursor at at (-1: the end). */
static void set_line(const char *s, int at) {
    if (s != line) {
        strncpy(line, s, LINE_MAX);
        line[LINE_MAX] = 0;
    }
    len = (int) strlen(line);
    pos = at >= 0 && at <= len ? at : len;
    redraw();
}

static void insert(char c) {
    if (len >= LINE_MAX) {
        out("\a");
        return;
    }
    memmove(line + pos + 1, line + pos, (size_t) (len - pos + 1));
    line[pos++] = c;
    len++;
    if (pos == len) { /* at the end: the character alone */
        char one[2] = {c, 0};
        show(one);
    } else
        redraw();
}

void console_banner(void) {
    out("\nPX-42F CAS (Giac). TAB completes a name, the arrows bring back earlier lines,\n"
        "Ctrl-U clears the line; !COST ON shows each answer's time and memory.\n");
    prompt();
}

static void help(void) {
    out("ENTER evaluates the line, as on the keys (the calculator shows it too).\n"
        "TAB completes the name being typed: at once if one fits, else as far as they agree,\n"
        "  and again lists them. Up and down: earlier lines. BSP, Ctrl-U: delete.\n"
        "pi and != can be typed as \xCF\x80 and \xE2\x89\xA0. ANS is the last answer.\n"
        "!COST ON / !COST OFF: each answer's time and memory after it.\n"
        "!EXACT expr: the answer's decimals with every digit (17), as saved.\n");
}

/* TAB: the name ending at the cursor completed. */
static void complete(void) {
    int start = complete_name_start(line, pos);
    if (start < 0) {
        out("\a");
        return;
    }
    char prefix[32];
    int plen = pos - start < (int) sizeof(prefix) - 1 ? pos - start : (int) sizeof(prefix) - 1;
    memcpy(prefix, line + start, (size_t) plen);
    prefix[plen] = 0;
    completion_t found[LIST_MAX];
    int n = complete_find(prefix, found, LIST_MAX), shown = n < LIST_MAX ? n : LIST_MAX;
    if (n == 0) {
        out("\a");
        return;
    }
    /* As far as they all agree (case not counted: the first's letters). */
    int agree = (int) strlen(found[0].name);
    for (int i = 1; i < shown; i++) {
        int k = 0;
        while (k < agree && found[i].name[k] != 0 &&
               tolower((unsigned char) found[i].name[k]) == tolower((unsigned char) found[0].name[k]))
            k++;
        agree = k;
    }
    if (n == 1 || agree > plen) {
        char done[LINE_MAX + 1];
        snprintf(done, sizeof(done), "%.*s%.*s%s", start, line, agree, found[0].name,
                 n == 1 && found[0].call ? "(" : "");
        int at = (int) strlen(done);
        strncat(done, line + pos, sizeof(done) - strlen(done) - 1);
        set_line(done, at);
        return;
    }
    out("\n");
    int col = 0;
    for (int i = 0; i < shown; i++) {
        int w = (int) strlen(found[i].name) + 2;
        if (col > 0 && col + w > LIST_WIDTH) {
            out("\n");
            col = 0;
        }
        out(found[i].name);
        out("  ");
        col += w;
    }
    if (n > shown) {
        char more[32];
        snprintf(more, sizeof(more), "\n(and %d more)", n - shown);
        out(more);
    }
    out("\n");
    prompt();
}

static void recall_line(int dir) {
    if (history_count == 0)
        return;
    recall = dir < 0 ? (recall < 0 ? history_count - 1 : recall > 0 ? recall - 1 : 0)
                     : (recall < 0 ? -1 : recall + 1 < history_count ? recall + 1 : -1);
    set_line(recall >= 0 ? history[recall] : "", -1);
}

static const char *enter(void) {
    out("\n");
    recall = -1;
    if (len == 0) {
        prompt();
        return NULL;
    }
    strcpy(typed, line);
    len = pos = 0;
    line[0] = 0;
    if (history_count == 0 || strcmp(history[history_count - 1], typed) != 0) { /* a line again: once */
        if (history_count == HISTORY) {
            memmove(history, history + 1, sizeof(history[0]) * (HISTORY - 1));
            history_count--;
        }
        strcpy(history[history_count++], typed);
    }
    if (typed[0] == '!') { /* the console's own */
        if (strcmp(typed, "!COST ON") == 0 || strcmp(typed, "!COST OFF") == 0) {
            cost = typed[7] == 'N';
            out(cost ? "Costs shown.\n" : "Costs not shown.\n");
        } else if (strcmp(typed, "!HELP") == 0 || strcmp(typed, "!?") == 0)
            help();
        else
            return typed; /* !x is Giac's not(x) */
        prompt();
        return NULL;
    }
    return typed;
}

const char *console_feed(int c) {
    bool cr = after_cr;
    after_cr = c == '\r';
    if (esc == 1) {
        esc = c == '[' ? 2 : 0;
        return NULL;
    }
    if (esc == 2) {
        if (isdigit(c) || c == ';') /* ESC [ 1 ; 5 A ...: still the sequence */
            return NULL;
        esc = 0;
        if (c == 'A' || c == 'B')
            recall_line(c == 'A' ? -1 : 1);
        else if (c == 'D' && pos > 0) { /* left, right: the cursor */
            pos--;
            out("\b");
        } else if (c == 'C' && pos < len) {
            char one[2] = {line[pos++], 0};
            show(one);
        } else if (c == 'H' || c == 'F') /* Home, End */
            set_line(line, c == 'H' ? 0 : -1);
        return NULL;
    }
    if (c >= 0x80) { /* UTF-8: pi and not-equal; other characters aren't Giac's */
        if (c >= 0xC0) {
            utf8_len = 0;
            utf8_want = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
        } else if (utf8_want == 0)
            return NULL;
        utf8[utf8_len++] = (unsigned char) c;
        if (utf8_len < utf8_want)
            return NULL;
        utf8_want = 0;
        if (utf8_len == 2 && utf8[0] == 0xCF && utf8[1] == 0x80)
            insert(PI[0]);
        else if (utf8_len == 3 && utf8[0] == 0xE2 && utf8[1] == 0x89 && utf8[2] == 0xA0)
            insert(NE[0]);
        else
            out("\a");
        return NULL;
    }
    switch (c) {
        case 27: esc = 1; return NULL;
        case '\n':
            if (cr)
                return NULL;
            return enter();
        case '\r': return enter();
        case '\t': complete(); return NULL;
        case 8:
        case 127:
            if (pos > 0) {
                memmove(line + pos - 1, line + pos, (size_t) (len - pos + 1));
                pos--;
                len--;
                if (pos == len)
                    out("\b \b");
                else
                    redraw();
            }
            return NULL;
        case 1: /* Ctrl-A, Ctrl-E: the start, the end */
        case 5:
            set_line(line, c == 1 ? 0 : -1);
            return NULL;
        case 3:  /* Ctrl-C */
        case 21: /* Ctrl-U */
            len = pos = 0;
            line[0] = 0;
            redraw();
            return NULL;
        default:
            if (c >= 32 && c < 127)
                insert((char) c);
            return NULL;
    }
}

void console_answer(const char *in, const char *answer, bool typed_here, uint32_t ms, uint32_t heap_used,
                    uint32_t heap_peak) {
    if (!typed_here) { /* from the keys: over what's being typed, which comes back after */
        out("\r\033[K> ");
        show(in);
        out("\n");
    }
    show(answer);
    out("\n");
    if (cost) {
        char buf[80];
        snprintf(buf, sizeof(buf), "[%lu ms; heap in use %lu KB, most %lu KB]\n", (unsigned long) ms,
                 (unsigned long) (heap_used / 1024), (unsigned long) (heap_peak / 1024));
        out(buf);
    }
    prompt();
}

/* The base64 of the PNG as it's made, 76 characters a line. */
typedef struct {
    uint8_t pending[3];
    int pending_len;
    char line[80];
    int line_len;
} base64_t;

static void base64_group(base64_t *b) {
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t v = (uint32_t) b->pending[0] << 16 | (uint32_t) b->pending[1] << 8 | b->pending[2];
    for (int i = 0; i < 4; i++)
        b->line[b->line_len++] = i <= b->pending_len ? digits[(v >> (18 - 6 * i)) & 63] : '=';
    b->pending_len = 0;
    memset(b->pending, 0, sizeof(b->pending));
}

static void base64_line(base64_t *b) {
    b->line[b->line_len++] = '\n';
    b->line[b->line_len] = 0;
    out(b->line);
    b->line_len = 0;
}

static bool base64_write(void *ctx, const uint8_t *data, size_t len) {
    base64_t *b = (base64_t *) ctx;
    for (size_t i = 0; i < len; i++) {
        b->pending[b->pending_len++] = data[i];
        if (b->pending_len == 3) {
            base64_group(b);
            if (b->line_len == 76)
                base64_line(b);
        }
    }
    return true;
}

void console_screenshot(const uint8_t *bits, int width, int height, int stride) {
    static base64_t b;
    memset(&b, 0, sizeof(b));
    out("SCREENSHOT BEGIN\n");
    png_write_1bit(bits, width, height, stride, base64_write, &b);
    if (b.pending_len > 0)
        base64_group(&b);
    if (b.line_len > 0)
        base64_line(&b);
    out("SCREENSHOT END\n");
}
