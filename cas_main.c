/* The CAS program (cas.h): Giac's command line on the PX-42F. Started by the
 * PX firmware through a restart, back to it the same way (EXIT on an empty
 * line). Giac runs on core 1 with a stack of its own and all the RAM the
 * program doesn't use as its heap; core 0 runs the USB console, where a
 * line typed is evaluated too (the answer printed with its cost: testing).
 *
 * The screen: the history (each line typed on the left, its answer on the
 * right, as math (mathview.h) or, if it can't be, as text wrapped), the
 * line being typed, and the top row's tabs.
 * The keys: the digits and + - x / type themselves; STO =, RCL x, R↓ ( and
 * X<>Y ), CHS a comma, E ^, R/S pi, SIN COS TAN their functions (SHIFT:
 * := y [ ] ; i and the inverse functions); the top row a menu of commands
 * (SHIFT: a second one); SHIFT then ENTER letters (the keys' printed ones,
 * SHIFT for capitals) and back; ENTER evaluates; BSP deletes (SHIFT: the
 * whole line); the arrows bring back earlier lines; EXIT clears the line,
 * and on an empty one goes back to Plus42. Held during an evaluation, EXIT
 * stops it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#include "cas.h"
#include "display.h"
#include "font_8x12.h"
#include "giac_bridge.h"
#include "keyboard.h"
#include "keymap.h"
#include "mathview.h"

/* ===================== leaving ===================== */

/* Back to the PX: the word that says so, and a restart. */
static void __attribute__((noreturn)) leave(void) {
    CAS_HANDOFF = CAS_HANDOFF_FROM_CAS;
    watchdog_reboot(0, 0, 0);
    while (true)
        tight_loop_contents();
}

/* No key for this long: back to the PX, whose Sleep Timer then turns the
 * calculator off (this program has no power-down of its own yet). */
#define IDLE_LEAVE_US (10ull * 60 * 1000000)

/* ===================== the history ===================== */

#define HISTORY_MAX 32
#define ANSWER_MAX  4096 /* longer answers are cut (1000! is 2568 digits) */

typedef struct {
    char *in, *out;
} entry_t;

static entry_t history[HISTORY_MAX];
static int history_count;

static char *copy(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (p != NULL)
        memcpy(p, s, n);
    return p;
}

static void history_add(const char *in, const char *out) {
    if (history_count == HISTORY_MAX) { /* the oldest goes */
        free(history[0].in);
        free(history[0].out);
        memmove(history, history + 1, sizeof(history[0]) * (HISTORY_MAX - 1));
        history_count--;
    }
    history[history_count].in = copy(in);
    history[history_count].out = copy(out);
    history_count++;
}

/* ===================== the screen ===================== */

#define COLS       (DISPLAY_WIDTH / 8)  /* 31 characters of the 8 x 12 font */
#define LINE_H     13
#define INPUT_Y    95
#define HIST_BOTTOM (INPUT_Y - 3)        /* the history's last row: the rule under it, then the line */
#define TABS_Y     110                  /* the PX's menus' (ui.h UI_TABS_Y): the bottom 12 rows */

/* Lines of text wrapped at COLS, from the last back: the k-th from the
 * end of s (0 = the last), or false if s has fewer. */
static bool wrapped_line(const char *s, int k, char *buf) {
    int len = (int) strlen(s), lines = len == 0 ? 1 : (len + COLS - 1) / COLS;
    if (k >= lines)
        return false;
    int i = lines - 1 - k, n = len - i * COLS < COLS ? len - i * COLS : COLS;
    memcpy(buf, s + i * COLS, (size_t) n);
    buf[n] = 0;
    return true;
}

/* From the newest entry up, as far as there's room: bottom is the row
 * the next thing up ends on; only what fits whole is drawn. */
static void draw_history(void) {
    int bottom = HIST_BOTTOM;
    for (int e = history_count - 1; e >= 0; e--) {
        char buf[COLS + 1];
        int w, h;
        if (mathview_size(history[e].out, &w, &h) && w <= DISPLAY_WIDTH && h <= HIST_BOTTOM + 1) {
            if (bottom - h + 1 < 0)
                return;
            mathview_draw(history[e].out, DISPLAY_WIDTH - w, bottom - h + 1);
            bottom -= h + 1;
        } else {
            for (int k = 0; wrapped_line(history[e].out, k, buf); k++, bottom -= LINE_H) {
                if (bottom - LINE_H + 2 < 0)
                    return;
                int tw = (int) strlen(buf) * font_8x12.advance;
                display_draw_string(&font_8x12, buf, (uint8_t) (DISPLAY_WIDTH - tw), (uint8_t) (bottom - LINE_H + 2),
                                    0x00);
            }
        }
        for (int k = 0; wrapped_line(history[e].in, k, buf); k++, bottom -= LINE_H) {
            if (bottom - LINE_H + 2 < 0)
                return;
            display_draw_string(&font_8x12, buf, 0, (uint8_t) (bottom - LINE_H + 2), 0x00);
        }
    }
}

/* The top row's tabs, drawn as the PX's menus draw theirs (ui_tabs() in
 * ui.c, which needs the drive's fonts to be linked): rounded at the top,
 * the small font's capitals, white on black, five letters at most. */
static void draw_tabs(const char *const tabs[6]) {
    for (int i = 0; i < 6; i++) {
        if (tabs[i][0] == 0)
            continue;
        int x0 = i * DISPLAY_WIDTH / 6, x1 = (i + 1) * DISPLAY_WIDTH / 6 - 2;
        display_fill_rect((uint8_t) (x0 + 2), TABS_Y, (uint8_t) (x1 - 2), TABS_Y, true);
        display_fill_rect((uint8_t) (x0 + 1), TABS_Y + 1, (uint8_t) (x1 - 1), TABS_Y + 1, true);
        display_fill_rect((uint8_t) x0, TABS_Y + 2, (uint8_t) x1, DISPLAY_HEIGHT - 1, true);
        int w = (int) strlen(tabs[i]) * font_8x12.advance;
        display_draw_string(&font_8x12, tabs[i], (uint8_t) (x0 + (x1 - x0 + 1 - w) / 2), TABS_Y, 0xFF);
    }
}

/* ===================== the keys ===================== */

/* The top row: what each tab types. */
typedef struct {
    const char *tab, *text;
} soft_t;

static const soft_t soft_plain[6] = {
        {"FACTR", "factor("}, {"EXPND", "expand("}, {"SOLVE", "solve("},
        {"INT", "int("},      {"DIFF", "diff("},    {"SIMPL", "simplify("},
};
static const soft_t soft_shift[6] = {
        {"LIMIT", "limit("}, {"SERIE", "series("}, {"SUM", "sum("},
        {"SUBST", "subst("}, {"EVALF", "evalf("},  {"SQRT", "sqrt("},
};

/* The other keys, by HP-42S key code (keymap.h): plain, with SHIFT. */
static const char *key_text(int code, bool shift) {
    switch (code) {
        case HPK_STO: return shift ? ":=" : "=";
        case HPK_RCL: return shift ? "y" : "x";
        case HPK_RDN: return shift ? "[" : "(";
        case HPK_SWAP: return shift ? "]" : ")";
        case HPK_CHS: return shift ? ";" : ",";
        case HPK_E: return "^";
        case HPK_RUN: return shift ? "i" : "pi";
        case HPK_SIN: return shift ? "asin(" : "sin(";
        case HPK_COS: return shift ? "acos(" : "cos(";
        case HPK_TAN: return shift ? "atan(" : "tan(";
        case HPK_DIV: return "/";
        case HPK_MUL: return "*";
        case HPK_SUB: return "-";
        case HPK_ADD: return "+";
        case HPK_DOT: return ".";
        case HPK_0: return "0";
        case HPK_1: return "1";
        case HPK_2: return "2";
        case HPK_3: return "3";
        case HPK_4: return "4";
        case HPK_5: return "5";
        case HPK_6: return "6";
        case HPK_7: return "7";
        case HPK_8: return "8";
        case HPK_9: return "9";
        default: return NULL;
    }
}

#define HPK_SHIFT 28
#define HPK_BSP   17

/* A key going down: its place, waiting for the one before to be let go. */
static bool held;

static bool next_key(uint8_t *row, uint8_t *col) {
    uint8_t r, c;
    bool down = keyboard_scan(&r, &c);
    if (held) {
        held = down;
        return false;
    }
    if (!down)
        return false;
    held = true;
    *row = r;
    *col = c;
    return true;
}

/* ===================== the command line ===================== */

#define LINE_MAX 400

static char line[LINE_MAX + 1];
static int line_len;
static bool shift, alpha;
static int recall = -1; /* the history entry brought back, -1 none */
static char answer[ANSWER_MAX];

static void type(const char *s) {
    size_t n = strlen(s);
    if (line_len + (int) n <= LINE_MAX) {
        memcpy(line + line_len, s, n);
        line_len += (int) n;
        line[line_len] = 0;
    }
}

static void draw(const char *status) {
    display_clear();
    draw_history();
    /* The line: its end, if it's longer than the screen; the mode before it. */
    char shown[COLS + 1];
    const char *mark = alpha ? (shift ? "A>" : "a>") : (shift ? "^>" : ">");
    int room = COLS - (int) strlen(mark);
    const char *tail = line_len > room ? line + line_len - room : line;
    snprintf(shown, sizeof(shown), "%s%s", mark, status != NULL ? status : tail);
    display_fill_rect(0, INPUT_Y - 2, DISPLAY_WIDTH - 1, INPUT_Y - 2, true);
    display_draw_string(&font_8x12, shown, 0, INPUT_Y, 0x00);
    if (alpha) {
        static const char *const none[6] = {"", "", "", "", "", ""};
        draw_tabs(none);
    } else {
        const soft_t *soft = shift ? soft_shift : soft_plain;
        const char *tabs[6];
        for (int i = 0; i < 6; i++)
            tabs[i] = soft[i].tab;
        draw_tabs(tabs);
    }
    display_flush();
}

static void evaluate(const char *in) {
    draw("Working... EXIT stops");
    uint32_t ms = giac_bridge_eval(in, answer, sizeof(answer));
    /* The EXIT that stopped it is still down: let go first, or it would
     * count again, and on the empty line leave the CAS. */
    held = true;
    history_add(in, answer);
    uint32_t used, peak;
    giac_bridge_heap(&used, &peak);
    printf("> %s\n%s\n[%lu ms; heap in use %lu KB, most %lu KB]\n", in, answer, (unsigned long) ms,
           (unsigned long) (used / 1024), (unsigned long) (peak / 1024));
}

/* One key: false when it's time to go back to the PX. */
static bool on_key(uint8_t row, uint8_t col) {
    int code = key_matrix[row][col];
    bool was_shift = shift;
    shift = false;
    if (code == HPK_SHIFT) {
        shift = !was_shift;
        return true;
    }
    if (code == HPK_EXIT) {
        if (line_len == 0)
            return false;
        line_len = 0;
        line[0] = 0;
        recall = -1;
        return true;
    }
    if (code == HPK_ENTER) {
        if (was_shift)
            alpha = !alpha;
        else if (line_len > 0) {
            evaluate(line);
            line_len = 0;
            line[0] = 0;
            recall = -1;
        }
        return true;
    }
    if (code == HPK_BSP) {
        if (was_shift)
            line_len = 0;
        else if (line_len > 0)
            line_len--;
        line[line_len] = 0;
        return true;
    }
    if (code == HPK_UP || code == HPK_DOWN) { /* an earlier line, to change and evaluate again */
        if (history_count == 0)
            return true;
        recall = code == HPK_UP ? (recall < 0 ? history_count - 1 : recall > 0 ? recall - 1 : 0)
                                : (recall < 0 ? -1 : recall + 1 < history_count ? recall + 1 : -1);
        line_len = 0;
        line[0] = 0;
        if (recall >= 0)
            type(history[recall].in);
        return true;
    }
    if (alpha) {
        char c = alpha_key_matrix[row][col];
        if (c != 0) {
            char s[2] = {c >= 'A' && c <= 'Z' && !was_shift ? (char) (c - 'A' + 'a') : c, 0};
            type(s);
            return true;
        }
    }
    /* The top row: R0 and XEQ (R7 C0), F1-F6. */
    int soft = row == 0 ? col : row == 7 && col == 0 ? 5 : -1;
    if (soft >= 0) {
        type((was_shift ? soft_shift : soft_plain)[soft].text);
        return true;
    }
    const char *text = key_text(code, was_shift);
    if (text != NULL)
        type(text);
    return true;
}

/* A line from the USB console: evaluated as if typed (testing). */
static bool console_line(void) {
    static char buf[LINE_MAX + 1];
    static int n;
    int c;
    while ((c = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
        if (c == '\r' || c == '\n') {
            if (n == 0)
                continue;
            buf[n] = 0;
            n = 0;
            evaluate(buf);
            return true;
        }
        if (c >= 32 && n < LINE_MAX)
            buf[n++] = (char) c;
    }
    return false;
}

/* ===================== the program ===================== */

/* Giac recurses deeply (expressions are trees): a stack of its own on core
 * 1. The deepest seen in tests was 9 KB. */
#define STACK_WORDS (32 * 1024 / 4)
static uint32_t core1_stack[STACK_WORDS];

static void cas_loop(void) {
    display_init();
    keyboard_init();
    draw("Starting Giac...");
    giac_bridge_init();
    draw(NULL);

    /* The EXIT press that may still be down from starting it: let go first. */
    uint8_t row, col;
    while (keyboard_scan(&row, &col))
        sleep_ms(10);
    uint64_t last_key = time_us_64();
    while (true) {
        bool changed = false;
        if (next_key(&row, &col)) {
            last_key = time_us_64();
            if (!on_key(row, col))
                leave();
            changed = true;
        }
        if (console_line())
            changed = true;
        if (changed)
            draw(NULL);
        if (time_us_64() - last_key > IDLE_LEAVE_US)
            leave();
        sleep_ms(10);
    }
}

int main(void) {
    stdio_init_all(); /* the USB console: testing, and picotool's restart */
    multicore_launch_core1_with_stack(cas_loop, core1_stack, sizeof(core1_stack));
    while (true)
        __wfe();
}
