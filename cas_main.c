/* The CAS program (cas.h): Giac's command line on the PX-42F. Started by the
 * PX firmware through a restart, back to it the same way (EXIT on an empty
 * line). Giac runs on core 1 with a stack of its own and all the RAM the
 * program doesn't use as its heap; core 0 runs the USB console, where a
 * line typed is evaluated too (the answer printed with its cost: testing).
 *
 * The screen: the history (each line typed on the left, its answer on the
 * right, as math (mathview.h) or, if it can't be, as text wrapped), the
 * line being typed, and the top row's tabs.
 * The keys: what's printed on them, where Giac has the thing (key_text():
 * the digits, + - x /, SIN COS TAN and SHIFT's inverses,
 * SHIFT 7 SOLVER solve, SHIFT 8 the integral, SHIFT 9 MATRIX "[", SHIFT 1
 * ASSIGN ":=", SHIFT X<>Y LASTx ANS (the last answer); STO "=", E "e");
 * R/S evaluates as a decimal (evalf); CHS changes the line's sign; the top row a menu (menus[]), MORE (the XEQ key) the next, SHIFT then
 * MORE the one before: what's printed on the keys (SHIFT: above them),
 * what no key has printed on it, commands; SHIFT then + the catalog of
 * commands by topic (catalog.h); SHIFT then MODES the settings; SHIFT
 * then ENTER the next of # (these keys), a and A: ALPHA, the PX's own
 * (alphakeys.h's [a] and [A]: the keys type their letters, SHIFT then the
 * top row the menu); ▲ ▼ move the cursor, round from end to end,
 * repeating when held; SHIFT then ▼ completes the name before it
 * (complete.h); ▲ on an empty line, and SHIFT then ▲, bring back earlier
 * lines; ENTER evaluates; BSP deletes before the cursor, on an empty line
 * drops the stack's bottom (SHIFT, CLEAR: the line, on an empty one
 * CLEAR's menu); R↓ rolls the stack down, X<>Y swaps its bottom two (SHIFT R↓:
 * pi); an operator first on an empty line works on the last answer (ANS);
 * EXIT clears the line, then goes back to the first menu; SHIFT then
 * EXIT asks to go back to Plus42. Held during an evaluation, EXIT stops
 * it. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/flash.h"
#include "pico/multicore.h"
#include "pico/stdio_usb.h"
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/flash.h"
#include "hardware/structs/scb.h"
#include "hardware/watchdog.h"

#include "alphakeys.h"
#include "battery.h"
#include "cas.h"
#include "catalog.h"
#include "cpuclock.h"
#include "complete.h"
#include "console.h"
#include "display.h"
#include "display_fb.h"
#include "flash_layout.h"
#include "font_6x8.h"
#include "font_8x12.h"
#include "giac_bridge.h"
#include "graph.h"
#include "icons.h"
#include "keyboard.h"
#include "keymap.h"
#include "session.h"
#include "tusb.h"
#include "mathview.h"
#include "pngwrite.h"
#include "px_draw.h"
#include "settings.h"

/* Giac recurses deeply (expressions are trees): a stack of its own on core
 * 1. The deepest seen in tests was 9 KB. */
#define STACK_WORDS (32 * 1024 / 4)
static uint32_t core1_stack[STACK_WORDS];
#define STACK_FILL 0x5AC5AC5Au /* the stack's words before core 1 starts: what's still so was never used */

/* The stack's lowest 512 bytes are below its hardware limit (MSPLIM, set
 * in cas_loop()): a push past the limit faults before it writes outside
 * the stack. What's below it in RAM is the session's buffers and
 * TinyUSB's state: printing 10000! (Giac's digits on the stack, 36 KB)
 * overwrote them and the calculator froze, USB dead, RESET the only way
 * out (Nov 2026). The bytes under the limit are the fault handler's. */
#define STACK_GUARD 512

/* A fault (a stack overflow above all), on either core: back into the
 * CAS (cas.h), the watchdog's scratch[2] saying why (the PX's own crash
 * report, which reads it too, only knows its own marks), the session as
 * last saved. Nothing of Giac's or the heap's is trusted then. */
#define FAULT_STACK 0x4B545343u /* "CSTK" */
#define FAULT_OTHER 0x544C4643u /* "CFLT" */

void __attribute__((used, noreturn)) fault_restart(void) {
    bool overflow = (scb_hw->cfsr & (1u << 20)) != 0; /* UFSR's STKOF */
    watchdog_hw->scratch[2] = overflow ? FAULT_STACK : FAULT_OTHER;
    CAS_HANDOFF = CAS_HANDOFF_TO_CAS;
    watchdog_reboot(0, 0, 0);
    while (true)
        tight_loop_contents();
}

/* The SDK's is a breakpoint: a hang. The limit is lifted first, so that
 * fault_restart() can use the guard's bytes. */
void __attribute__((naked)) isr_hardfault(void) {
    __asm volatile("movs r0, #0\n"
                   "msr msplim, r0\n"
                   "b fault_restart\n");
}

/* The most of core 1's stack used so far, in bytes (!STATUS). */
static uint32_t stack_used(void) {
    int i = 0;
    while (i < STACK_WORDS && core1_stack[i] == STACK_FILL)
        i++;
    return (uint32_t) (STACK_WORDS - i) * 4;
}

/* ===================== leaving ===================== */

static void session_save(bool ask_giac);
static void hold_value(const char *line);
static void forget_held(void);

/* Leaving because the Sleep Timer ran out (or the battery is empty): the
 * PX turns the calculator off, and ON comes back here (cas.h). */
static bool turn_off;

/* Back to the PX: the session kept, the word that says so, and a restart. */
static void __attribute__((noreturn)) leave(void) {
    session_save(true);
    CAS_HANDOFF = turn_off ? CAS_HANDOFF_OFF : CAS_HANDOFF_FROM_CAS;
    watchdog_reboot(0, 0, 0);
    while (true)
        tight_loop_contents();
}

/* The PX's Sleep Timer, in minutes (0 never), as it started the CAS
 * (cas.h); a value no setting gives (the word wasn't written): 10, the
 * PX's own default. */
static uint32_t sleep_minutes = 10;

/* ===================== the history ===================== */

#define HISTORY_MAX 32
#define ANSWER_MAX  4096 /* longer answers are cut (1000! is 2568 digits) */

typedef struct {
    char *in, *out;
    bool marked; /* picked in the stack browser, to graph with the others marked */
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

/* An entry has both texts, always: with the heap too full for either
 * (Giac shares it), it isn't added. */
static void history_add(const char *in, const char *out) {
    char *in_copy = copy(in), *out_copy = copy(out);
    if (in_copy == NULL || out_copy == NULL) {
        free(in_copy);
        free(out_copy);
        return;
    }
    if (history_count == HISTORY_MAX) { /* the oldest goes */
        free(history[0].in);
        free(history[0].out);
        memmove(history, history + 1, sizeof(history[0]) * (HISTORY_MAX - 1));
        history_count--;
    }
    history[history_count++] = (entry_t) {in_copy, out_copy, false};
}

/* ===================== the screen ===================== */

#define COLS       (DISPLAY_WIDTH / 8)  /* 31 characters of the 8 x 12 font */
#define LINE_H     13
#define INPUT_Y    95
#define HIST_BOTTOM (INPUT_Y - 3)        /* the history's last row: the rule under it, then the line */
#define STATUS_H   12                   /* the status bar, the PX's: font_8x12's height */
#define HIST_TOP   (STATUS_H + 1)       /* the history's first row */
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

static bool math_display = true; /* answers as math (mathview.h), else text */

/* Stack browsing (▲ on an empty line): the entry picked, the history's
 * index (history_count - 1 is X, the bottom). */
static struct {
    bool on;
    int sel;
} browse;

static int text_lines(const char *s) {
    int len = (int) strlen(s);
    return len == 0 ? 1 : (len + COLS - 1) / COLS;
}

/* An entry's answer: as math (*w wide, *h rows), or false: as text. */
static bool answer_as_math(int e, int *w, int *h) {
    return math_display && mathview_size(history[e].out, w, h) && *w <= DISPLAY_WIDTH &&
           *h <= HIST_BOTTOM - HIST_TOP + 1;
}

static int entry_height(int e) {
    int w, h;
    int answer = answer_as_math(e, &w, &h) ? h + 1 : text_lines(history[e].out) * LINE_H;
    return answer + text_lines(history[e].in) * LINE_H;
}

/* The picked entry marked: a light dither on its white (every other pixel
 * of every other row: the text stays black and readable over it), solid
 * at its top and bottom edge. */
static void dither(int top, int bottom) {
    if (top < HIST_TOP)
        top = HIST_TOP;
    for (int y = top; y <= bottom; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            bool edge = y == top || y == bottom;
            if (edge || ((y & 1) == 0 && ((x + y / 2) & 1) == 0))
                display_set_pixel((uint8_t) x, (uint8_t) y, true);
        }
}

/* From the newest entry up (skip entries left out at the bottom, to bring
 * a picked one into view), as far as there's room: bottom is the row the
 * next thing up ends on; only what fits whole is drawn. */
static void draw_history(int skip) {
    int bottom = HIST_BOTTOM;
    for (int e = history_count - 1 - skip; e >= 0; e--) {
        char buf[COLS + 1];
        int w, h, entry_bottom = bottom;
        if (answer_as_math(e, &w, &h)) {
            if (bottom - h + 1 < HIST_TOP)
                return;
            mathview_draw(history[e].out, DISPLAY_WIDTH - w, bottom - h + 1);
            bottom -= h + 1;
        } else {
            for (int k = 0; wrapped_line(history[e].out, k, buf); k++, bottom -= LINE_H) {
                if (bottom - LINE_H + 2 < HIST_TOP)
                    return;
                int tw = (int) strlen(buf) * font_8x12.advance;
                display_draw_string(&font_8x12, buf, (uint8_t) (DISPLAY_WIDTH - tw), (uint8_t) (bottom - LINE_H + 2),
                                    0x00);
            }
        }
        bool cut = false;
        for (int k = 0; wrapped_line(history[e].in, k, buf); k++, bottom -= LINE_H) {
            if (bottom - LINE_H + 2 < HIST_TOP) {
                cut = true;
                break;
            }
            display_draw_string(&font_8x12, buf, 0, (uint8_t) (bottom - LINE_H + 2), 0x00);
        }
        if (history[e].marked) /* a square at the entry's top right: marked for a graph */
            display_fill_rect(DISPLAY_WIDTH - 6, (uint8_t) (bottom + 4), DISPLAY_WIDTH - 2, (uint8_t) (bottom + 8), true);
        if (browse.on && e == browse.sel)
            dither(bottom + 1, entry_bottom);
        if (cut)
            return;
    }
}

/* How many entries to leave out at the bottom so the picked one shows
 * whole (or, taller than the screen, from its bottom). */
static int browse_skip(void) {
    int room = HIST_BOTTOM - HIST_TOP + 1, used = 0, skip = 0;
    for (int e = browse.sel; e < history_count; e++)
        used += entry_height(e);
    for (int e = history_count - 1; e > browse.sel && used > room; e--) {
        used -= entry_height(e);
        skip++;
    }
    return skip;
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

/* PI is typed as the font's pi (code 7) and given to Giac as "pi"
 * (giac_text()). */
#define PI "\x07"
/* Not equal, the same way: the font's code 12, Giac's "!=". */
#define NE "\x0c"

/* The top row's menus, one after another: MORE, the last tab of each (the
 * XEQ key), shows the next (SHIFT then MORE the one before); EXIT on an
 * empty line goes back to the first. A tab with no text is MORE. */
#define MORE {"MORE", NULL}
static const soft_t menus[][6] = {
        /* What's printed on the keys (Sigma+ is sum)... */
        {{"\x05+", "sum("}, {"1/x", "1/"}, {"\x02x", "sqrt("}, {"LOG", "log10("}, {"LN", "ln("}, MORE},
        /* ...what no key has printed on it ("[" is SHIFT 9's too, beside its "]")... */
        {{"x", "x"}, {"(", "("}, {")", ")"}, {"^", "^"}, {"i", "i"}, MORE},
        {{",", ","}, {"[", "["}, {"]", "]"}, {";", ";"}, {":=", ":="}, MORE},
        {{"=", "="}, {NE, NE}, {"<", "<"}, {">", ">"}, {"!", "!"}, MORE}, /* < then = types <= */
        /* ...and commands (the rest are in the catalog). */
        {{"FACTR", "factor("}, {"EXPND", "expand("}, {"SOLVE", "solve("}, {"INT", "int("}, {"DIFF", "diff("}, MORE},
        {{"SIMPL", "simplify("}, {"LIMIT", "limit("}, {"SERIE", "series("}, {"SUBST", "subst("}, {"EVALF", "evalf("},
         MORE},
};
#define MENUS ((int) (sizeof(menus) / sizeof(menus[0])))
/* The first menu with SHIFT: what's printed above its keys, but ANS on
 * Sigma- (which has nothing in Giac). */
static const soft_t menu_printed_shift[6] = {
        {"ANS", "ANS"}, {"y^x", "^"}, {"x^2", "^2"}, {"10^x", "10^"}, {"e^x", "exp("}, MORE,
};

/* The other keys, by HP-42S key code (keymap.h), as printed on them where
 * Giac has the thing: plain, with SHIFT. STO types "=", which equations
 * need and a CAS line has no other use for; a key printed with something
 * Giac hasn't types nothing. */
static const char *key_text(int code, bool shift) {
    switch (code) {
        case HPK_STO: return shift ? "i" : "="; /* SHIFT: COMPLEX */
        case HPK_RDN: return shift ? PI : NULL;
        case HPK_SWAP: return shift ? "ANS" : NULL; /* SHIFT: LASTx, the last answer (alone: the swap) */
        case HPK_E: return shift ? NULL : "e";
        case HPK_SIN: return shift ? "asin(" : "sin(";
        case HPK_COS: return shift ? "acos(" : "cos(";
        case HPK_TAN: return shift ? "atan(" : "tan(";
        case HPK_7: return shift ? "solve(" : "7"; /* SOLVER */
        case HPK_8: return shift ? "int(" : "8";   /* the integral */
        case HPK_9: return shift ? "[" : "9";      /* MATRIX */
        case HPK_MUL: return shift ? "comb(" : "*"; /* PROB */
        case HPK_1: return shift ? ":=" : "1";     /* ASSIGN */
        case HPK_DIV: return shift ? NULL : "/";
        case HPK_SUB: return shift ? NULL : "-";
        case HPK_ADD: return "+";
        case HPK_DOT: return shift ? NULL : ".";
        case HPK_0: return shift ? NULL : "0";
        case HPK_2: return shift ? NULL : "2";
        case HPK_3: return shift ? NULL : "3";
        case HPK_4: return shift ? NULL : "4";
        case HPK_5: return shift ? NULL : "5";
        case HPK_6: return shift ? NULL : "6";
        default: return NULL;
    }
}

#define HPK_SHIFT 28
#define HPK_BSP   17

/* A key going down: its place, waiting for the one before to be let go --
 * except an arrow moving the cursor (or the completion list), which
 * repeats while held (repeat_arrow, set by what it did): crossing a long
 * line one press a character was too slow. */
#define REPEAT_DELAY_US 400000
#define REPEAT_US       80000
static bool held, repeat_arrow;
static uint8_t held_row, held_col;
static uint64_t repeat_at;

/* Keys from the console's !KEYS (testing, the manual's and the website's
 * screenshots): pressed in turn by whatever reads keys next, the screen's
 * own loops included; SHOT among them saves the screen to the console as
 * it is then (console_screenshot()). */
#define INJECT_MAX 256
#define INJECT_SHOT 0xFF
static uint8_t inject_row[INJECT_MAX], inject_col[INJECT_MAX];
static int inject_n, inject_i;

static void console_screenshot(void);

/* An injected key, or false: SHOTs on the way taken. */
static bool injected_key(uint8_t *row, uint8_t *col) {
    while (inject_i < inject_n) {
        int i = inject_i++;
        if (inject_row[i] == INJECT_SHOT) {
            console_screenshot();
            continue;
        }
        *row = inject_row[i];
        *col = inject_col[i];
        return true;
    }
    inject_n = inject_i = 0;
    return false;
}

static bool next_key(uint8_t *row, uint8_t *col) {
    if (injected_key(row, col))
        return true;
    uint8_t r, c;
    bool down = keyboard_scan(&r, &c);
    uint64_t now = time_us_64();
    if (held) {
        held = down;
        if (down && repeat_arrow && r == held_row && c == held_col && now >= repeat_at) {
            repeat_at = now + REPEAT_US;
            *row = r;
            *col = c;
            return true;
        }
        return false;
    }
    if (!down)
        return false;
    held = true;
    held_row = r;
    held_col = c;
    repeat_arrow = false;
    repeat_at = now + REPEAT_DELAY_US;
    *row = r;
    *col = c;
    return true;
}

/* The key down now (that opened a dialog, stopped an evaluation...) is
 * spent: let go first. */
static void swallow_key(void) {
    held = true;
    repeat_arrow = false;
}

/* ===================== waiting, and power ===================== */

static uint64_t last_key;

/* A computer has the USB port: power doesn't matter, and the console needs
 * looking at (the PX's idle_usb_host_active()). */
static bool on_usb(void) {
    return tud_mounted() && !tud_suspended();
}

/* Time to turn off: the Sleep Timer's minutes without a key, not on USB
 * (off would drop the computer's console), or the battery empty (checked
 * every 10 s: before it gives out mid-write, as the PX does). */
static bool time_to_turn_off(void) {
    static uint64_t battery_checked;
    uint64_t now = time_us_64();
    if (on_usb())
        return false;
    if (now - battery_checked > 10000000) {
        battery_checked = now;
        if (battery_empty())
            return turn_off = true;
    }
    if (sleep_minutes != 0 && now - last_key > (uint64_t) sleep_minutes * 60000000u)
        return turn_off = true;
    return false;
}

/* Until something may have happened: on USB, 10 ms at full speed (the
 * console's characters come in on core 0, which a sleep here wouldn't
 * see); on battery, the slow clock and a sleep until a key goes down or a
 * second passes (the Sleep Timer, the battery). While a key is down, 10 ms:
 * the sleep only sees keys going down, and a held arrow repeats. */
static void wait_a_moment(void) {
    if (on_usb()) {
        cpuclock_set_fast(true);
        sleep_ms(10);
        return;
    }
    cpuclock_set_fast(false);
    if (held)
        sleep_ms(10);
    else
        keyboard_wait_any(make_timeout_time_ms(1000));
}

/* ===================== the PX's lists (ui.h) ===================== */

/* The port ui.c draws and reads keys through: the catalog's lists look
 * and work as the PX's menus. */

static bool shift;

static void port_fill(int x, int y, int w, int h, int black) {
    int x1 = x + w - 1, y1 = y + h - 1;
    x = x < 0 ? 0 : x;
    y = y < 0 ? 0 : y;
    x1 = x1 >= DISPLAY_WIDTH ? DISPLAY_WIDTH - 1 : x1;
    y1 = y1 >= DISPLAY_HEIGHT ? DISPLAY_HEIGHT - 1 : y1;
    if (x <= x1 && y <= y1)
        display_fill_rect((uint8_t) x, (uint8_t) y, (uint8_t) x1, (uint8_t) y1, black != 0);
}

/* The large font isn't linked: the lists use the small one alone. */
static const display_font_t *port_font(int font) {
    return font == PX_FONT_MINI || font == PX_FONT_CHOSEN_MINI ? &font_6x8 : &font_8x12;
}

static int port_text(int x, int y, const char *s, int font, int inverse) {
    const display_font_t *f = port_font(font);
    for (; *s != 0 && x < DISPLAY_WIDTH; s++, x += f->advance)
        if (x >= 0 && y >= 0 && y < DISPLAY_HEIGHT)
            display_draw_char(f, *s, (uint8_t) x, (uint8_t) y, inverse ? 0xFF : 0x00);
    return x;
}

static int port_text_width(const char *s, int font) {
    return (int) strlen(s) * port_font(font)->advance;
}

/* A key going down, as a place (the app API's: XEQ and TAN, the matrix's
 * row 7, are the top row's and the next one's last); SHIFT is the port's
 * own. PX_UI_QUIT when it's been idle long enough to leave. */
static int port_key(void) {
    while (true) {
        uint8_t row, col;
        if (next_key(&row, &col)) {
            last_key = time_us_64();
            if (key_matrix[row][col] == HPK_SHIFT) {
                shift = !shift;
                return UI_REDRAW;
            }
            int place = row == 7 ? PX_KEY(col, 5) : PX_KEY(row, col);
            if (shift)
                place |= UI_SHIFTED;
            shift = false;
            return place;
        }
        if (time_to_turn_off())
            return PX_UI_QUIT;
        wait_a_moment();
    }
}

static int port_shifted(void) {
    return shift;
}

/* F6 is BACK on every screen of the CAS's, as on the PX's settings (the
 * user's choice): the catalog's lists, the views, the forms. */
static const ui_port_t cas_ui = {port_fill, port_text, port_text_width, display_flush,
                                 port_key,  port_shifted, NULL,          NULL,
                                 "BACK"};

/* ===================== the command line ===================== */

#define LINE_MAX 400

static char line[LINE_MAX + 1];
static int line_len, cursor; /* the cursor: where typing goes in, 0..line_len */
/* ALPHA: off (0, "#"), or the PX's ALPHA_MODE_UPPER [A] or ALPHA_MODE_LOWER
 * [a] (its third, [ ], picks from Plus42's ALPHA menu, which isn't here).
 * SHIFT then ENTER goes round them: # A a. */
static int alpha;

static int menu; /* the top row's (menus[]) */
static int menu_before_alpha;

/* Lower case first: Giac's commands are (FACTOR isn't factor). ALPHA opens
 * on the symbols menu ( ( ) , come after a name), and leaving it puts the
 * menu back. */
static void next_mode(void) {
    if (alpha == 0) {
        menu_before_alpha = menu;
        menu = 1;
    }
    alpha = alpha == 0 ? ALPHA_MODE_LOWER : alpha == ALPHA_MODE_LOWER ? ALPHA_MODE_UPPER : 0;
    if (alpha == 0)
        menu = menu_before_alpha;
}
static bool clearing;   /* CLEAR's menu is up (SHIFT then BSP on an empty line) */
static char answer[ANSWER_MAX];

/* Typing goes in at the cursor. */
static void type(const char *s) {
    size_t n = strlen(s);
    if (line_len + (int) n <= LINE_MAX) {
        memmove(line + cursor + n, line + cursor, (size_t) (line_len - cursor + 1));
        memcpy(line + cursor, s, n);
        line_len += (int) n;
        cursor += (int) n;
    }
}

/* n characters before the cursor gone. */
static void delete_before(int n) {
    if (n > cursor)
        n = cursor;
    memmove(line + cursor - n, line + cursor, (size_t) (line_len - cursor + 1));
    line_len -= n;
    cursor -= n;
}

static void clear_line(void) {
    line_len = cursor = 0;
    line[0] = 0;
}

/* What the top row is now. */
/* CLEAR's menu, as the HP-42S's (CLST, the stack); CLV forgets every
 * variable (after x:=5, solve(...,x) can't solve for x). */
static const soft_t clear_menu[6] = {
        {"CLST", NULL}, {"CLV", NULL}, {"", ""}, {"", ""}, {"", ""}, {"BACK", NULL},
};

static const soft_t *top_row(void) {
    if (clearing)
        return clear_menu;
    return menu == 0 && shift && !alpha ? menu_printed_shift : menus[menu];
}

/* A character a name or number is made of (pi next to one needs a "*":
 * "2pi" isn't Giac's). */
static bool word_char(char c) {
    return c == '_' || (c >= '0' && c <= '9') || ((c | 0x20) >= 'a' && (c | 0x20) <= 'z');
}

/* The line as Giac reads it: the font's pi as "pi", with "*" where it
 * touches a number, a name, another pi or a parenthesis; ANS (an operator
 * typed first on an empty line, as a calculator's stack) as the last
 * answer, in parentheses. Too long for out: cut, and Giac says what's
 * wrong with it. False if it uses an ANS that was cut (giac_bridge_eval())
 * or doesn't fit: a wrong number, not one to go on with. */
static bool answer_cut(const char *s) {
    size_t n = strlen(s);
    return n >= 3 && strcmp(s + n - 3, "...") == 0;
}

static bool giac_text(const char *in, char *out, size_t size) {
    const char *ans = history_count > 0 ? history[history_count - 1].out : "0";
    size_t n = 0, ans_len = strlen(ans);
    giac_modes_t m;
    giac_bridge_get_modes(&m);
    bool ok = true;
    for (const char *s = in; *s != 0 && n + 5 < size; s++) {
        char before = s > in ? s[-1] : 0;
        if (strncmp(s, "ANS", 3) == 0 && (!word_char(before) || (before >= '0' && before <= '9')) && !word_char(s[3])) {
            if (answer_cut(ans) || n + ans_len + 5 >= size) {
                ok = false;
                break;
            }
            if (word_char(before) || before == ')' || before == PI[0]) /* 2ANS */
                out[n++] = '*';
            out[n++] = '(';
            memcpy(out + n, ans, ans_len);
            n += ans_len;
            out[n++] = ')';
            if (s[3] == '(') /* a pi after has its own */
                out[n++] = '*';
            s += 2;
            continue;
        }
        /* With Use i, a lone I (ALPHA's capitals) is i: 56+8I. */
        if (*s == 'I' && m.use_i && !word_char(before) && !word_char(s[1])) {
            out[n++] = 'i';
            continue;
        }
        if (*s == NE[0]) {
            memcpy(out + n, "!=", 2);
            n += 2;
            continue;
        }
        if (*s != PI[0]) {
            out[n++] = *s;
            continue;
        }
        if (word_char(before) || before == ')' || before == PI[0])
            out[n++] = '*';
        memcpy(out + n, "pi", 2);
        n += 2;
        if (word_char(s[1]) || s[1] == '(')
            out[n++] = '*';
    }
    out[n] = 0;
    return ok;
}

/* An operator typed first on an empty line works on the last answer:
 * the line starts "ANS" (giac_text()). */
static void type_operator(const char *op) {
    if (line_len == 0 && history_count > 0 && op[0] != 0 && strchr("+-*/^!", op[0]) != NULL)
        type("ANS");
    type(op);
}

#define FOUND_MAX 300
#define PICK_ROWS 6 /* 13 px each, over the history */
static completion_t found[FOUND_MAX];
static struct {
    bool on;
    int n, sel, top;
} pick;

/* The names that fit line[start..]; false when none. */
static bool pick_find(int start) {
    char prefix[32];
    int plen = cursor - start < (int) sizeof(prefix) - 1 ? cursor - start : (int) sizeof(prefix) - 1;
    memcpy(prefix, line + start, (size_t) plen);
    prefix[plen] = 0;
    pick.n = complete_find(prefix, found, FOUND_MAX);
    if (pick.n > FOUND_MAX)
        pick.n = FOUND_MAX;
    pick.sel = pick.top = 0;
    return pick.n > 0;
}

static void pick_take(int start) {
    delete_before(cursor - start);
    type(found[pick.sel].name);
    if (found[pick.sel].call)
        type("(");
}

static void draw_pick(void) {
    display_fill_rect(0, HIST_TOP, DISPLAY_WIDTH - 1, INPUT_Y - 3, false);
    if (pick.sel < pick.top)
        pick.top = pick.sel;
    if (pick.sel >= pick.top + PICK_ROWS)
        pick.top = pick.sel - PICK_ROWS + 1;
    for (int r = 0; r < PICK_ROWS && pick.top + r < pick.n; r++) {
        int i = pick.top + r, y = HIST_TOP + r * LINE_H;
        bool on = i == pick.sel;
        if (on)
            display_fill_rect(0, (uint8_t) y, DISPLAY_WIDTH - 1, (uint8_t) (y + LINE_H - 1), true);
        char row[COLS + 1];
        snprintf(row, sizeof(row), "%s%s", found[i].name, found[i].call ? "(" : "");
        display_draw_string(&font_8x12, row, 4, (uint8_t) (y + 1), on ? 0xFF : 0x00);
    }
    char count[16]; /* where in the list, at the top right */
    snprintf(count, sizeof(count), "%d/%d", pick.sel + 1, pick.n);
    int w = (int) strlen(count) * font_6x8.advance;
    display_fill_rect((uint8_t) (DISPLAY_WIDTH - w - 2), HIST_TOP, DISPLAY_WIDTH - 1, HIST_TOP + 8, pick.sel != 0);
    display_draw_string(&font_6x8, count, (uint8_t) (DISPLAY_WIDTH - w - 1), HIST_TOP, pick.sel != 0 ? 0xFF : 0x00);
}

/* The status bar, as the PX's: what the answers will be (the angle, exact
 * or decimal, the number format, complex), and at the right the keys' mode
 * ([#] these keys, [a] [A] ALPHA), SHIFT, the battery. */
static void draw_status(void) {
    static const char *const angles[] = {"RAD", "DEG", "GRD"};
    giac_modes_t m;
    giac_bridge_get_modes(&m);
    char left[32];
    snprintf(left, sizeof(left), "%s %s%s%s", angles[m.angle % 3], m.exact ? "EXACT" : "DECIMAL",
             m.format == 1 ? " SCI" : m.format == 2 ? " ENG" : "", m.complex || m.use_i ? " CPLX" : "");
    display_fill_rect(0, 0, DISPLAY_WIDTH - 1, STATUS_H - 1, true);
    display_draw_string(&font_8x12, left, 2, 0, 0xFF);
    int x = DISPLAY_WIDTH - 19; /* icons.h's 18 x 10 gauge, a 1 px margin */
    icon_battery((uint8_t) x, 1, battery_level());
    x -= 2 + font_8x12.advance;
    if (shift)
        display_draw_char(&font_8x12, '\r', (uint8_t) x, 0, 0xFF); /* ↵, the PX's SHIFT sign */
    x -= 2 + 3 * font_8x12.advance;
    display_draw_string(&font_8x12, alpha == ALPHA_MODE_UPPER ? "[A]" : alpha ? "[a]" : "[#]", (uint8_t) x, 0, 0xFF);
}

static void draw(const char *status) {
    display_clear();
    draw_status();
    draw_history(browse.on ? browse_skip() : 0);
    if (pick.on)
        draw_pick();
    /* The line: its end, if it's longer than the screen; the mode before it. */
    char shown[COLS + 1];
    const char *mark = ">"; /* the keys' mode and SHIFT are in the status bar */
    /* What of the line shows: from view, moved to keep the cursor's cell
     * on the screen (at the end, the cell after the last character). */
    static int view;
    int marked = (int) strlen(mark), room = COLS - marked;
    if (cursor < view)
        view = cursor;
    if (cursor > view + room - 1)
        view = cursor - room + 1;
    if (view > 0 && line_len - view < room - 1) /* no empty room at the end while there's more before */
        view = line_len - room + 1 > 0 ? line_len - room + 1 : 0;
    snprintf(shown, sizeof(shown), "%s%.*s", mark, room, status != NULL ? status : line + view);
    display_fill_rect(0, INPUT_Y - 2, DISPLAY_WIDTH - 1, INPUT_Y - 2, true);
    display_draw_string(&font_8x12, shown, 0, INPUT_Y, 0x00);
    if (status == NULL) { /* the cursor: a line under its cell, steady */
        int x = (marked + cursor - view) * font_8x12.advance;
        display_fill_rect((uint8_t) x, INPUT_Y + 12, (uint8_t) (x + font_8x12.advance - 2), INPUT_Y + 13, true);
    }
    if (pick.on || browse.on) {
        /* No tabs: the top row types letters while the list is up (a USE
         * tab on F1 typed an "a"); what the keys do instead. */
        /* Four parts (the picker's in the user's words), spread evenly
         * across the row: the room left shared out between and around them. */
        static const char *const pick_hint[] = {"ENTER:select", "\x5e\x0e:move", "\x10:del", "EXIT:cancel"};
        static const char *const browse_hint[] = {"ENTER:edit", "\rENTER:answer", "\x10:drop", "+:mark"};
        const char *const *hint = pick.on ? pick_hint : browse_hint;
        display_fill_rect(0, TABS_Y, DISPLAY_WIDTH - 1, DISPLAY_HEIGHT - 1, true);
        int used = 0;
        for (int i = 0; i < 4; i++)
            used += (int) strlen(hint[i]) * font_6x8.advance;
        int x = 0, room = DISPLAY_WIDTH - used;
        for (int i = 0; i < 4; i++) {
            x += room * (i + 1) / 5 - room * i / 5; /* the gap before this part */
            x = display_draw_string(&font_6x8, hint[i], (uint8_t) x, TABS_Y + 2, 0xFF);
        }
    } else {
        const soft_t *soft = top_row();
        const char *tabs[6];
        for (int i = 0; i < 6; i++)
            tabs[i] = soft[i].tab;
        draw_tabs(tabs);
    }
    display_flush();
}

/* What an ALPHA key's character types: Giac's names for the PX's divide,
 * multiply and pi. */
static const char *alpha_text(int ch) {
    static char one[2];
    switch (ch) {
        case 0x00F7: return "/";
        case 0x00D7: return "*";
        case 0x03C0: return PI;
        default:
            one[0] = (char) ch;
            return one;
    }
}

/* Giac prints decimals without the 0 before the point (.333333333): put
 * back wherever a point starts a number, outside strings, as far as the
 * buffer has room. */
static void leading_zeros(char *s, size_t size) {
    size_t len = strlen(s);
    bool quoted = false;
    for (size_t i = 0; i < len; i++) {
        if (s[i] == '"')
            quoted = !quoted;
        if (quoted || s[i] != '.' || !(s[i + 1] >= '0' && s[i + 1] <= '9'))
            continue;
        if (i > 0 && (word_char(s[i - 1]) || s[i - 1] == ')' || s[i - 1] == ']' || s[i - 1] == '.'))
            continue;
        if (len + 2 > size)
            return;
        memmove(s + i + 1, s + i, len - i + 1);
        s[i] = '0';
        len++;
        i++;
    }
}

/* The line evaluated, and its answer added to the history; decimal (R/S):
 * as a decimal number, through evalf. */
static void evaluate_from(const char *in, bool decimal, bool console) {
    draw("Working... EXIT stops");
    static char text[LINE_MAX * 4 + ANSWER_MAX * 2 + 8];
    bool ok;
    if (decimal) {
        strcpy(text, "evalf(");
        ok = giac_text(in, text + 6, sizeof(text) - 7);
        strcat(text, ")");
    } else
        ok = giac_text(in, text, sizeof(text));
    uint32_t ms = 0;
    if (ok) {
        ms = giac_bridge_eval(text, answer, sizeof(answer));
        leading_zeros(answer, sizeof(answer));
    } else
        snprintf(answer, sizeof(answer), "Error: ANS is too long to use");
    complete_note_line(in); /* what it stores, saved as its value (session_save()) */
    /* The EXIT that stopped it is still down: let go first, or it would
     * count again, and on the empty line leave the CAS. */
    swallow_key();
    history_add(in, answer);
    uint32_t used, peak;
    giac_bridge_heap(&used, &peak);
    console_answer(in, answer, console, ms, used, peak);
    if (ok)
        hold_value(in);
}

static bool plot_command(const char *in);

static void evaluate(const char *in, bool decimal) {
    if (!decimal && plot_command(in))
        return;
    evaluate_from(in, decimal, false);
}

/* Where a sum's + or - (not a sign, not an exponent's: 1e-5), or an
 * equation's or list's =, <, >, !=, comma, is outside every parenthesis
 * and bracket in s[from..] (a minus in front would bind tighter): -1 none. */
static int top_level_op(const char *s, int from) {
    int depth = 0;
    for (int i = from; s[i] != 0; i++) {
        char c = s[i];
        if (c == '(' || c == '[')
            depth++;
        else if (c == ')' || c == ']')
            depth--;
        else if (depth == 0 && i > from && strchr("+-=<>,;" NE, c) != NULL &&
                 !(s[i - 1] == 'e' && i >= 2 && s[i - 2] >= '0' && s[i - 2] <= '9'))
            return i;
    }
    return -1;
}

/* s[from] is "(" and its ")" is s's last character. */
static bool wrapped(const char *s, int from) {
    int len = (int) strlen(s), depth = 0;
    if (s[from] != '(' || len == 0 || s[len - 1] != ')')
        return false;
    for (int i = from; i < len; i++) {
        depth += s[i] == '(' ? 1 : s[i] == ')' ? -1 : 0;
        if (depth == 0 && i < len - 1)
            return false;
    }
    return true;
}

/* CHS: the line's sign changed, -(...) around it or taken off again (on
 * an empty line, the last answer's: -ANS). */
static void change_sign(void) {
    if (line_len == 0) {
        if (history_count == 0) {
            type("-");
            return;
        }
        type("ANS");
    }
    char was[LINE_MAX + 1];
    strcpy(was, line);
    clear_line();
    if (was[0] == '-' && wrapped(was, 1)) { /* -(...): the parentheses go too */
        was[strlen(was) - 1] = 0;
        type(was + 2);
    } else if (was[0] == '-' && top_level_op(was, 1) < 0)
        type(was + 1);
    else if (top_level_op(was, 0) < 0 && (int) strlen(was) < LINE_MAX) {
        type("-");
        type(was);
    } else if ((int) strlen(was) + 3 <= LINE_MAX) {
        type("-(");
        type(was);
        type(")");
    } else
        type(was);
}

/* The newest n answers (the stack's top) gone. */
static void drop(int n) {
    for (; n > 0 && history_count > 0; n--) {
        history_count--;
        free(history[history_count].in);
        free(history[history_count].out);
    }
}

/* CLEAR's CLST (stack) or CLV (variables), asked first. */
static void clear_what(bool stack) {
    if (stack && history_count == 0)
        return;
    swallow_key(); /* the key that asked */
    if (ui_dialog(&cas_ui, PX_UI_ICON_CAUTION, stack ? "Clear the stack?" : "Forget all variables?", "OK",
                  "CANCEL") != PX_UI_ENTER)
        return;
    if (stack)
        drop(history_count);
    else {
        char out[64];
        giac_bridge_eval("rm_all_vars()", out, sizeof(out));
        complete_forget();
        forget_held();
    }
}

/* SHIFT then ▼: the name before the cursor completed -- at once if
 * only one fits, else from a list drawn over the history, the line still
 * under it: letters typed go on the line and narrow the list, BSP widens it
 * (closes it, the name gone), the arrows move, ENTER takes the name, EXIT
 * closes it keeping what's typed, as does nothing fitting any more. While
 * it's open every lettered key types its letter, whatever the mode. */
/* A key going down, waiting; false at the idle timeout. */
static bool wait_key(uint8_t *row, uint8_t *col) {
    while (!next_key(row, col)) {
        if (time_to_turn_off())
            return false;
        wait_a_moment();
    }
    cpuclock_set_fast(true);
    last_key = time_us_64();
    return true;
}

/* Where the name ending at the cursor starts (2x: the name is x), or -1. */
static int name_at_cursor(void) {
    int start = cursor;
    while (start > 0 && (isalnum((unsigned char) line[start - 1]) || line[start - 1] == '_'))
        start--;
    while (start < cursor && !isalpha((unsigned char) line[start]))
        start++;
    return start < cursor ? start : -1;
}

static bool complete_name(void) {
    int start = name_at_cursor();
    if (start < 0 || !pick_find(start))
        return true;
    if (pick.n == 1) {
        pick_take(start);
        return true;
    }
    pick.on = true;
    while (pick.on) {
        draw(NULL);
        uint8_t row, col;
        if (!wait_key(&row, &col)) {
            pick.on = false;
            return false;
        }
        int code = key_matrix[row][col];
        bool was_shift = shift;
        shift = false;
        if (code == HPK_SHIFT)
            shift = !was_shift;
        else if (code == HPK_UP) {
            pick.sel = pick.sel > 0 ? pick.sel - 1 : pick.n - 1;
            repeat_arrow = true;
        } else if (code == HPK_DOWN) {
            pick.sel = pick.sel + 1 < pick.n ? pick.sel + 1 : 0;
            repeat_arrow = true;
        }
        else if (code == HPK_ENTER) {
            pick_take(start);
            pick.on = false;
        } else if (code == HPK_EXIT)
            pick.on = false;
        else if (code == HPK_BSP) {
            delete_before(1);
            pick.on = cursor > start && pick_find(start);
        } else {
            alpha_state_t st = {alpha == ALPHA_MODE_UPPER ? ALPHA_MODE_UPPER : ALPHA_MODE_LOWER, was_shift,
                                ALPHA_MENU_PAGE1, false, 0, false};
            alpha_key_t k = alpha_key(row, col, &st);
            if (k.kind == ALPHA_KEY_CHAR && k.value < 128 && (isalnum(k.value) || k.value == '_')) {
                char one[2] = {(char) k.value, 0};
                type(one);
                pick.on = pick_find(start);
            }
        }
    }
    return true;
}

/* The stack browsed (▲ on an empty line): the picked entry dithered, X
 * first; ▲ ▼ move (stopping at the ends: on a long stack a wrap would throw
 * you across it), ENTER copies its line onto the line to change and
 * evaluate again, SHIFT then ENTER its answer, BSP drops it, SHIFT then ▼
 * shows its answer whole, EXIT goes back. False when the idle timeout
 * said to leave. */
static bool plot_entries(int sel);
static bool plot_line(void);

static bool browse_stack(void) {
    if (history_count == 0)
        return true;
    browse.on = true;
    browse.sel = history_count - 1;
    while (browse.on) {
        char where[24];
        snprintf(where, sizeof(where), "%d/%d \r\x0e:view \rR/S:plot", history_count - browse.sel, history_count);
        draw(where);
        uint8_t row, col;
        if (!wait_key(&row, &col)) {
            browse.on = false;
            return false;
        }
        int code = key_matrix[row][col];
        bool was_shift = shift;
        shift = false;
        if (code == HPK_SHIFT)
            shift = !was_shift;
        else if (code == HPK_UP && browse.sel > 0) {
            browse.sel--;
            repeat_arrow = true;
        } else if (code == HPK_DOWN && was_shift) {
            swallow_key();
            ui_view_leave(&cas_ui, "Answer", history[browse.sel].out, "BACK");
        } else if (code == HPK_DOWN && browse.sel < history_count - 1) {
            browse.sel++;
            repeat_arrow = true;
        } else if (code == HPK_ENTER) {
            const char *text = was_shift ? history[browse.sel].out : history[browse.sel].in;
            if ((int) strlen(text) > LINE_MAX) { /* a long answer: said, not dropped without a word */
                swallow_key();
                if (ui_dialog(&cas_ui, PX_UI_ICON_NOTE, "Too long for the line.", "OK", NULL) == PX_UI_QUIT) {
                    browse.on = false;
                    return false;
                }
            } else {
                clear_line();
                type(text);
                browse.on = false;
            }
        } else if (code == HPK_BSP) { /* this entry dropped */
            free(history[browse.sel].in);
            free(history[browse.sel].out);
            memmove(history + browse.sel, history + browse.sel + 1,
                    sizeof(history[0]) * (size_t) (history_count - browse.sel - 1));
            history_count--;
            if (browse.sel >= history_count)
                browse.sel = history_count - 1;
            browse.on = history_count > 0;
        } else if (code == HPK_ADD) /* marked for a graph with the others marked, or not */
            history[browse.sel].marked = !history[browse.sel].marked;
        else if (code == HPK_RUN && was_shift) { /* PLOT: the marked ones, or this one */
            browse.on = false;
            return plot_entries(browse.sel);
        } else if (code == HPK_EXIT)
            browse.on = false;
    }
    return true;
}

/* SHIFT then EXIT: back to the PX, if so. The dialog dims the
 * screen it's drawn over; the screen is drawn again after. */
static bool ask_quit(void) {
    swallow_key(); /* the EXIT that asked */
    int r = ui_dialog(&cas_ui, PX_UI_ICON_CAUTION, "Quit CAS?", "OK", "CANCEL");
    return r == PX_UI_ENTER || r == PX_UI_QUIT;
}

/* All the credits, a page of their own (INFO's Credits row). */
static void credits(const ui_port_t *port) {
    ui_view_leave(port, "CAS Credits",
                  "PX-42F CAS, built " __DATE__ " " __TIME__ ".\n\n"
                  "Design: Alex Garza, the PX-42F (github.com/alxgarza).\n\n"
                  "Giac 2.1.0, the computer algebra system behind Xcas and the HP Prime: Bernard Parisse, "
                  "Institut Fourier, Universite Grenoble Alpes. GNU GPL version 3.\n\n"
                  "libtommath 0.39 by Tom St Denis, in Bernard Parisse's version: public domain.\n\n"
                  "The screen, keys, math display, catalog and console: the PX-42F project, GNU GPL version 3. "
                  "Source: github.com/alxgarza/PX-42F-CAS",
                  "BACK");
}

/* Powers of ten a choice picks from: the nearest to v. */
static int nearest(double v, const double *choices, int n) {
    int best = 0;
    for (int i = 1; i < n; i++)
        if (fabs(log10(v) - log10(choices[i])) < fabs(log10(v) - log10(choices[best])))
            best = i;
    return best;
}

/* SHIFT then MODES: CAS Settings, as the HP Prime's, on three pages its
 * tabs pick (F1-F3; the form only shows 16 rows, FORM_MAX in ui.c): Giac's
 * everyday settings, its limits with the PX's Math Display, and Info.
 * Each change counts at once, as the PX's settings forms; for this session
 * only (the CAS keeps nothing yet). False when the port said to stop. */
#define PAGES 3
static bool settings(void) {
    static const char *const angles[] = {"Radians", "Degrees", "Grads"};
    static const char *const formats[] = {"Standard", "Scientific", "Engineering"};
    static const char *const integers[] = {"Decimal", "Hex", "Octal", "Binary"};
    static const char *const simplify[] = {"None", "Minimum", "Maximum"};
    static const char *const epsilons[] = {"1E-6", "1E-8", "1E-10", "1E-12", "1E-14"};
    static const double epsilon_values[] = {1e-6, 1e-8, 1e-10, 1e-12, 1e-14};
    static const char *const probabilities[] = {"1E-10", "1E-12", "1E-15", "1E-20"};
    static const double probability_values[] = {1e-10, 1e-12, 1e-15, 1e-20};
    static int page, selected[PAGES];
    giac_modes_t m;
    giac_bridge_get_modes(&m);
    int math = math_display, axis = graph_axis_mini;
    static const char *const axis_fonts[] = {"Small", "Mini"};
    int eps = nearest(m.epsilon, epsilon_values, 5), prob = nearest(m.probability, probability_values, 4);
    px_ui_field_t everyday[] = {
            {"Angle Measure", PX_UI_CHOICE, 0, &m.angle, angles, 3, NULL, 0, 0, 0, NULL},
            {"Number Format", PX_UI_CHOICE, 0, &m.format, formats, 3, NULL, 0, 0, 0, NULL},
            {"Digits", PX_UI_NUMBER, 0, &m.digits, NULL, 0, NULL, 1, 14, 0, NULL},
            {"Integers", PX_UI_CHOICE, 0, &m.integers, integers, 4, NULL, 0, 0, 0, NULL},
            {"Simplify", PX_UI_CHOICE, 0, &m.simplify, simplify, 3, NULL, 0, 0, 0, NULL},
            {"Exact", PX_UI_TOGGLE, 0, &m.exact, NULL, 0, NULL, 0, 0, 0, NULL},
            {"Complex", PX_UI_TOGGLE, 0, &m.complex, NULL, 0, NULL, 0, 0, 0, NULL},
            {"Use \x02", PX_UI_TOGGLE, 0, &m.sqrt, NULL, 0, NULL, 0, 0, 0, NULL},
            {"Use i", PX_UI_TOGGLE, 0, &m.use_i, NULL, 0, NULL, 0, 0, 0, NULL},
            {"Principal", PX_UI_TOGGLE, 0, &m.principal, NULL, 0, NULL, 0, 0, 0, NULL},
            {"Increasing", PX_UI_TOGGLE, 0, &m.increasing, NULL, 0, NULL, 0, 0, 0, NULL},
    };
    px_ui_field_t limits[] = {
            {"Recursive Evaluation", PX_UI_NUMBER, 0, &m.rec_eval, NULL, 0, NULL, 1, 100, 0, NULL},
            {"Recursive Replacement", PX_UI_NUMBER, 0, &m.rec_replace, NULL, 0, NULL, 1, 100, 0, NULL},
            {"Recursive Function", PX_UI_NUMBER, 0, &m.rec_function, NULL, 0, NULL, 1, 100, 0, NULL},
            {"Epsilon", PX_UI_CHOICE, 0, &eps, epsilons, 5, NULL, 0, 0, 0, NULL},
            {"Probability", PX_UI_CHOICE, 0, &prob, probabilities, 4, NULL, 0, 0, 0, NULL},
            {"Newton", PX_UI_NUMBER, 0, &m.newton, NULL, 0, NULL, 1, 200, 0, NULL},
            {"Math Display", PX_UI_TOGGLE, 0, &math, NULL, 0, NULL, 0, 0, 0, NULL},
            {"Axis Numbers", PX_UI_CHOICE, 0, &axis, axis_fonts, 2, NULL, 0, 0, 0, NULL},
    };
    /* Info: rows to read; ENTER on Credits shows them all. */
    px_ui_field_t info[] = {
            {"Program", PX_UI_BUTTON, 0, NULL, NULL, 0, NULL, 0, 0, 0, "PX-42F CAS"},
            {"Built", PX_UI_BUTTON, 0, NULL, NULL, 0, NULL, 0, 0, 0, __DATE__},
            {"Giac", PX_UI_BUTTON, 0, NULL, NULL, 0, NULL, 0, 0, 0, "2.1.0, GPL3"},
            {"libtommath", PX_UI_BUTTON, 0, NULL, NULL, 0, NULL, 0, 0, 0, "public domain"},
            {"Credits", PX_UI_BUTTON, 0, NULL, NULL, 0, NULL, 0, 0, 0, "ENTER"},
    };
    struct {
        px_ui_field_t *fields;
        int count;
    } pages[PAGES] = {{everyday, 11}, {limits, 8}, {info, 5}};
    ui_port_t port = cas_ui;
    int r;
    while (true) {
        px_ui_form_t form = {"CAS Settings", pages[page].fields, pages[page].count, {"PAGE1", "PAGE2", "INFO"},
                             NULL, NULL, selected[page]};
        swallow_key(); /* the key that opened it, turned the page, or closed Credits */
        r = ui_form(&port, &form);
        selected[page] = form.selected;
        m.epsilon = epsilon_values[eps];
        m.probability = probability_values[prob];
        giac_bridge_set_modes(&m);
        math_display = math != 0;
        graph_axis_mini = axis != 0;
        if (r >= 0 && r < PAGES)
            page = r;
        else if (r == PX_UI_ENTER && page == 2 && form.selected == 4)
            credits(&port);
        else if (r != PX_UI_ENTER)
            break;
    }
    return r != PX_UI_QUIT;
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
    if (code == HPK_RUN && was_shift) /* PLOT (PRGM on the key): the line, or X */
        return plot_line();
    if (code == HPK_RUN && !was_shift) { /* R/S: as a decimal (in ALPHA too, where it was "?") */
        if (line_len > 0 || history_count > 0) /* an empty line: the last answer */
            evaluate(line_len > 0 ? line : "ANS", true);
        clear_line();
        return true;
    }
    if (clearing) { /* CLEAR's menu: its keys, or any other closes it */
        clearing = false;
        int soft = row == 0 ? col : row == 7 && col == 0 ? 5 : -1;
        if (soft == 0 || soft == 1)
            clear_what(soft == 0);
        if (soft >= 0 || code == HPK_EXIT)
            return true;
    }
    if (code == HPK_CHS && !was_shift && !alpha) {
        change_sign();
        return true;
    }
    if (alpha) {
        alpha_state_t st = {(uint8_t) alpha, was_shift, ALPHA_MENU_PAGE1, false, 0, false};
        alpha_key_t k = alpha_key(row, col, &st);
        if (k.kind == ALPHA_KEY_NEXT_MODE) {
            next_mode();
            return true;
        }
        if (k.kind == ALPHA_KEY_CHAR) {
            type(alpha_text(k.value));
            return true;
        }
        /* SHIFT then the top row, ENTER, BSP, EXIT, the arrows: as out of
         * ALPHA (alpha_key() leaves the top row with SHIFT to the menu). */
    }
    if (code == HPK_ADD && was_shift) { /* CATALOG, as on the HP-42S */
        bool quit;
        const char *text = catalog_run(&cas_ui, &quit);
        if (quit)
            return false;
        if (text != NULL)
            type(text);
        return true;
    }
    /* SHIFT then EXIT: back to Plus42, asked first (the user's choice: a
     * plain EXIT, pressed to clear the line, can't leave the CAS). EXIT
     * clears the line, then goes back to the first menu. */
    if (code == HPK_EXIT && was_shift)
        return !ask_quit();
    if (code == HPK_EXIT) {
        if (line_len > 0)
            clear_line();
        else
            menu = 0;
        return true;
    }
    if (code == HPK_ENTER) {
        if (was_shift)
            next_mode();
        else if (line_len > 0) {
            evaluate(line, false);
            clear_line();
        }
        return true;
    }
    /* The stack, as the HP-42S's with X at the bottom (each entry a line
     * and its answer; ANS is X): R↓ rolls it down, the bottom entry to the
     * top; X<>Y swaps the bottom two. */
    if (code == HPK_RDN && !was_shift && !alpha) {
        if (history_count > 1) {
            entry_t x = history[history_count - 1];
            memmove(history + 1, history, sizeof(history[0]) * (size_t) (history_count - 1));
            history[0] = x;
        }
            return true;
    }
    if (code == HPK_SWAP && !was_shift && !alpha) {
        if (history_count > 1) {
            entry_t x = history[history_count - 1];
            history[history_count - 1] = history[history_count - 2];
            history[history_count - 2] = x;
        }
            return true;
    }
    if (code == HPK_BSP && was_shift) { /* CLEAR: the line, or on an empty one CLEAR's menu */
        clearing = line_len == 0;
        clear_line();
        return true;
    }
    if (code == HPK_CHS && was_shift) /* MODES */
        return settings();
    if (code == HPK_BSP) { /* on an empty line, as the HP 48's: the stack's bottom dropped */
        if (line_len == 0)
            drop(1);
        else
            delete_before(1);
        return true;
    }
    /* SHIFT then ▼: the name at the cursor completed. */
    if (code == HPK_DOWN && was_shift)
        return complete_name();
    /* ▲ on an empty line: the stack, to pick an entry from. */
    if (code == HPK_UP && line_len == 0 && !was_shift)
        return browse_stack();
    /* ▲ ▼: the cursor back and forward, round from one end to the other
     * (the quick way to the start or the end); held, they repeat. */
    if (code == HPK_UP || code == HPK_DOWN) {
        cursor = code == HPK_UP ? (cursor > 0 ? cursor - 1 : line_len) : (cursor < line_len ? cursor + 1 : 0);
        repeat_arrow = true;
        return true;
    }
    /* The top row: R0 and XEQ (R7 C0), F1-F6. */
    int soft = row == 0 ? col : row == 7 && col == 0 ? 5 : -1;
    if (soft >= 0) {
        shift = was_shift;
        const soft_t *k = &top_row()[soft];
        shift = false;
        if (k->text == NULL) /* MORE; with SHIFT (not in ALPHA, where SHIFT is the menu's) back */
            menu = (menu + (was_shift && !alpha ? MENUS - 1 : 1)) % MENUS;
        else
            type_operator(k->text);
        return true;
    }
    const char *text = key_text(code, was_shift);
    if (text != NULL)
        type_operator(text);
    return true;
}

/* The USB console (console.h): its characters, a line typed there
 * evaluated as if on the keys; a terminal opening it gets the banner. */
static void console_write(const char *text) {
    fputs(text, stdout);
    fflush(stdout);
}

/* !KEYS: the keys by name, spaces between (F1-F6, STO RCL RDN SIN COS TAN
 * ENTER SWAP CHS E BSP UP DOWN SHIFT EXIT RS, 0-9 DOT ADD SUB MUL DIV; one
 * as NAME*n n times; SHOT a screenshot there), queued for whatever reads
 * keys next. */
static void console_keys(const char *names) {
    static const struct {
        const char *name;
        int code;
    } keys[] = {
            {"F1", 1},     {"F2", 2},   {"F3", 3},     {"F4", 4},     {"F5", 5},    {"F6", 6},   {"XEQ", 6},
            {"STO", 7},    {"RCL", 8},  {"RDN", 9},    {"SIN", 10},   {"COS", 11},  {"TAN", 12}, {"ENTER", 13},
            {"SWAP", 14},  {"CHS", 15}, {"E", 16},     {"BSP", 17},   {"UP", 18},   {"7", 19},   {"8", 20},
            {"9", 21},     {"DIV", 22}, {"DOWN", 23},  {"4", 24},     {"5", 25},    {"6", 26},   {"MUL", 27},
            {"SHIFT", 28}, {"1", 29},   {"2", 30},     {"3", 31},     {"SUB", 32},  {"EXIT", 33}, {"0", 34},
            {"DOT", 35},   {"RS", 36},  {"ADD", 37},
    };
    inject_n = inject_i = 0;
    char name[12];
    int len;
    while (sscanf(names, " %11s%n", name, &len) == 1 && inject_n < INJECT_MAX) {
        names += len;
        /* NAME*n: n times (a line is 400 characters at most) */
        int times = 1;
        char *star = strchr(name, '*');
        if (star != NULL) {
            times = atoi(star + 1);
            *star = 0;
        }
        if (strcmp(name, "SHOT") == 0) {
            inject_row[inject_n++] = INJECT_SHOT;
            continue;
        }
        int code = -1, row = -1, col = -1;
        for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++)
            if (strcmp(name, keys[k].name) == 0)
                code = keys[k].code;
        for (int r = 0; r < KB_ROWS && code >= 0; r++)
            for (int c = 0; c < KB_COLS; c++)
                if (key_matrix[r][c] == code)
                    row = r, col = c;
        if (row < 0)
            printf("!KEYS: no key %s\n", name);
        for (; row >= 0 && times > 0 && inject_n < INJECT_MAX; times--) {
            inject_row[inject_n] = (uint8_t) row;
            inject_col[inject_n++] = (uint8_t) col;
        }
    }
    printf("> ");
}

/* The screen to the console as a PNG in base64 between SCREENSHOT BEGIN
 * and END, as the PX's !SCREENSHOT. */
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
    b->line[b->line_len] = 0;
    puts(b->line);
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

static void console_screenshot(void) {
    static base64_t b;
    memset(&b, 0, sizeof(b));
    puts("SCREENSHOT BEGIN");
    png_write_1bit((const uint8_t *) display_fb, DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_STRIDE, base64_write, &b);
    if (b.pending_len > 0)
        base64_group(&b);
    if (b.line_len > 0)
        base64_line(&b);
    puts("SCREENSHOT END");
    fflush(stdout);
}

static bool console_poll(void) {
    static bool connected;
    bool now = stdio_usb_connected();
    if (now && !connected)
        console_banner();
    connected = now;
    int c;
    while ((c = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
        const char *in = console_feed(c);
        if (in != NULL && strcmp(in, "!SCREENSHOT") == 0) { /* as the PX's: the PX's tools/screenshot.py reads it */
            console_screenshot();
            printf("> ");
            return false;
        }
        if (in != NULL && strncmp(in, "!KEYS ", 6) == 0) {
            console_keys(in + 6);
            return false;
        }
        if (in != NULL && strcmp(in, "!STATUS") == 0) { /* the CAS's own, as the PX's !STATUS */
            uint32_t used, peak;
            giac_bridge_heap(&used, &peak);
            int mv = battery_read_mv();
            printf("clock: %lu MHz\nbattery: %d mV, level %d\nusb: %s\nsleep timer: %lu min\nheap: %lu KB in use\n"
                   "Giac's stack: %lu of %lu bytes at most\n> ",
                   (unsigned long) (clock_get_hz(clk_sys) / 1000000), mv, battery_level(),
                   on_usb() ? "a computer has it" : "no", (unsigned long) sleep_minutes,
                   (unsigned long) (used / 1024), (unsigned long) stack_used(), (unsigned long) STACK_WORDS * 4);
            return false;
        }
        if (in != NULL) {
            evaluate_from(in, false, true);
            return true;
        }
    }
    return false;
}

/* ===================== graphs ===================== */

/* The app API's table, for the graph screen (graph.c, from PX-Graph): what
 * it draws and reads keys with, on the CAS's display and keyboard. */
static px_canvas_t screen(void) {
    return (px_canvas_t) {(uint8_t *) display_fb, DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_STRIDE};
}

static void api_clear(void) {
    display_clear();
}

static void api_pixel(int x, int y, int black) {
    if (x >= 0 && x < DISPLAY_WIDTH && y >= 0 && y < DISPLAY_HEIGHT)
        display_set_pixel((uint8_t) x, (uint8_t) y, black != 0);
}

static void api_line(int x0, int y0, int x1, int y1, int black) {
    px_canvas_t c = screen();
    px_draw_line(&c, x0, y0, x1, y1, 1, black);
}

static void api_box(int x, int y, int w, int h, int t, int black) {
    px_canvas_t c = screen();
    px_draw_box(&c, x, y, w, h, t, black);
}

static void api_ellipse(int x, int y, int rx, int ry, int t, int black) {
    px_canvas_t c = screen();
    px_draw_ellipse(&c, x, y, rx, ry, t, black);
}

static void api_thick_line(int x0, int y0, int x1, int y1, int t, int black) {
    px_canvas_t c = screen();
    px_draw_line(&c, x0, y0, x1, y1, t, black);
}

static int api_font_height(int font) {
    return port_font(font)->height;
}

static uint32_t api_millis(void) {
    return (uint32_t) (time_us_64() / 1000);
}

/* Keys as the app API gives them: each going down and coming up, one a
 * call, as places; PX_KEY_NONE when wait_ms runs out (-1: no end),
 * PX_KEY_QUIT when it's time to turn off. */
static uint64_t api_keys_down;

static int api_key(int wait_ms) {
    static int injected_up = -1; /* an injected key's release, next */
    if (injected_up >= 0) {
        int k = injected_up;
        injected_up = -1;
        return k | PX_KEY_RELEASED;
    }
    uint8_t ir, ic;
    if (injected_key(&ir, &ic)) {
        injected_up = ir == 7 ? PX_KEY(ic, 5) : PX_KEY(ir, ic);
        return injected_up;
    }
    uint64_t until = wait_ms < 0 ? UINT64_MAX : time_us_64() + (uint64_t) wait_ms * 1000;
    while (true) {
        uint64_t now = keyboard_held(), changed = now ^ api_keys_down;
        if (changed != 0) {
            int bit = __builtin_ctzll(changed), row = bit / KB_COLS, col = bit % KB_COLS;
            api_keys_down ^= 1ull << bit;
            cpuclock_set_fast(true);
            last_key = time_us_64();
            int place = row == 7 ? PX_KEY(col, 5) : PX_KEY(row, col);
            return now & (1ull << bit) ? place : place | PX_KEY_RELEASED;
        }
        if (time_us_64() >= until)
            return PX_KEY_NONE;
        if (time_to_turn_off())
            return PX_KEY_QUIT;
        if (on_usb() || now != 0 || wait_ms >= 0) /* a key down: its release; a short wait: its end */
            sleep_ms(10);
        else {
            cpuclock_set_fast(false);
            keyboard_wait_any(make_timeout_time_ms(1000));
        }
    }
}

static const px_api_t cas_px = {
        .show = display_flush,
        .clear = api_clear,
        .pixel = api_pixel,
        .fill = port_fill,
        .line = api_line,
        .text = port_text,
        .text_width = port_text_width,
        .font_height = api_font_height,
        .key = api_key,
        .millis = api_millis,
        .box = api_box,
        .ellipse = api_ellipse,
        .thick_line = api_thick_line,
};
const px_api_t *px = &cas_px;

static bool graph_giac_set(int i, const char *text) {
    return giac_bridge_fn_set(i, text);
}

static double graph_giac_at(int i, double x) {
    return giac_bridge_fn_at(i, x);
}

/* The curves graphed: a list's items ([sin(x),cos(x)]) each one, as many
 * as GRAPH_MAX; what STO brought back goes on the stack. False when it's
 * time to turn off. */
static bool plot(const char *const *answers, int n) {
    static char texts[GRAPH_MAX][ANSWER_MAX / 4];
    const char *fn[GRAPH_MAX];
    int count = 0;
    for (int k = 0; k < n && count < GRAPH_MAX; k++) {
        const char *a = answers[k];
        if (strncmp(a, "list[", 5) == 0)
            a += 4;
        if (a[0] != '[') {
            snprintf(texts[count], sizeof(texts[0]), "%s", a);
            fn[count] = texts[count];
            count++;
            continue;
        }
        /* [f,g,...]: split at its top-level commas */
        const char *p = a + 1;
        while (*p != 0 && *p != ']' && count < GRAPH_MAX) {
            int depth = 0, len = 0;
            while (p[len] != 0 && !(depth == 0 && (p[len] == ',' || p[len] == ']'))) {
                depth += p[len] == '(' || p[len] == '[' ? 1 : p[len] == ')' || p[len] == ']' ? -1 : 0;
                len++;
            }
            snprintf(texts[count], sizeof(texts[0]), "%.*s", len, p);
            fn[count] = texts[count];
            count++;
            p += len + (p[len] == ',');
        }
    }
    if (count == 0)
        return true;
    giac_modes_t m;
    giac_bridge_get_modes(&m);
    static char push[64], label[48];
    graph_t g = {{fn[0], fn[1], fn[2], fn[3]}, count, m.angle == 1, m.angle == 2, graph_giac_set, graph_giac_at,
                 push, label, sizeof(push), sizeof(label)};
    api_keys_down = keyboard_held(); /* the key that asked isn't a press for the graph */
    int r = graph_run(&g);
    swallow_key();
    if (push[0] != 0)
        history_add(label, push);
    if (r == PX_KEY_QUIT) {
        turn_off = true;
        return false;
    }
    return true;
}

/* SHIFT then R/S (PLOT): the line, evaluated first (it goes on the stack),
 * or on an empty line X. */
static bool plot_line(void) {
    if (line_len > 0) {
        evaluate(line, false);
        clear_line();
    }
    if (history_count == 0 || answer_cut(history[history_count - 1].out))
        return true;
    const char *x = history[history_count - 1].out;
    return plot(&x, 1);
}

/* From the stack browser: the marked entries, or the one picked. */
static bool plot_entries(int sel) {
    const char *answers[GRAPH_MAX];
    int n = 0;
    for (int i = 0; i < history_count && n < GRAPH_MAX; i++)
        if (history[i].marked && !answer_cut(history[i].out))
            answers[n++] = history[i].out;
    if (n == 0 && !answer_cut(history[sel].out))
        answers[n++] = history[sel].out;
    for (int i = 0; i < history_count; i++)
        history[i].marked = false;
    return plot(answers, n);
}

/* plot(f), plot([f,g]), plot(f, x=a..b) typed: graphed here (Giac's own
 * plot makes a picture object nothing here can show). The window's x from
 * x=a..b. True if it was one. */
static bool plot_command(const char *in) {
    while (*in == ' ')
        in++;
    const char *open = strncmp(in, "plot(", 5) == 0 ? in + 5 : strncmp(in, "plotfunc(", 9) == 0 ? in + 9 : NULL;
    if (open == NULL)
        return false;
    /* the arguments: the first, and an x=a..b */
    char first[LINE_MAX + 1], range[LINE_MAX + 1] = "";
    int depth = 0, len = 0;
    while (open[len] != 0 && !(depth == 0 && (open[len] == ',' || open[len] == ')'))) {
        depth += open[len] == '(' || open[len] == '[' ? 1 : open[len] == ')' || open[len] == ']' ? -1 : 0;
        len++;
    }
    snprintf(first, sizeof(first), "%.*s", len, open);
    if (open[len] == ',') {
        const char *r = open + len + 1, *end = strrchr(r, ')');
        snprintf(range, sizeof(range), "%.*s", end != NULL ? (int) (end - r) : (int) strlen(r), r);
    }
    static char text[LINE_MAX * 4 + 1];
    if (!giac_text(first, text, sizeof(text)))
        return false; /* evaluated as a line instead: it says why */
    giac_bridge_eval(text, answer, sizeof(answer));
    const char *eq = strstr(range, "="), *dots = strstr(range, "..");
    if (eq != NULL && dots != NULL && dots > eq) {
        char a[64], b[64], out[64];
        snprintf(a, sizeof(a), "evalf(%.*s)", (int) (dots - eq - 1), eq + 1);
        snprintf(b, sizeof(b), "evalf(%s)", dots + 2);
        giac_bridge_eval(a, out, sizeof(out));
        double lo = atof(out);
        giac_bridge_eval(b, out, sizeof(out));
        double hi = atof(out);
        if (lo < hi)
            graph_set_x(lo, hi);
    }
    const char *x = answer;
    swallow_key();
    if (!plot(&x, 1))
        leave(); /* the Sleep Timer ran out in the graph */
    return true;
}

/* ===================== the session ===================== */

/* Two slots at the CAS's flash's end (flash_layout.h), written in turn: a
 * power cut while one is written leaves the other. Saved when the CAS is
 * left (the stack and definitions change all the time, and the flash has
 * no wear levelling), read at the start. */
#define SLOT_SIZE (FLASH_CAS_SESSION_SIZE / 2)
static uint32_t session_seq;

static const uint8_t *slot(int i) {
    return (const uint8_t *) (XIP_BASE + FLASH_CAS_SESSION_OFFSET + (uint32_t) i * SLOT_SIZE);
}

typedef struct {
    uint32_t offset;
    const uint8_t *data;
    size_t len;
} flash_job_t;

static void flash_job(void *param) {
    const flash_job_t *j = param;
    flash_range_erase(j->offset, SLOT_SIZE);
    flash_range_program(j->offset, j->data, j->len);
}

/* The variables and functions stored this session (complete.h remembers
 * their names) as what they hold now, name:=value (session_definition()):
 * replaying the lines that stored them could give another value (a:=1,
 * b:=a+1, a:=5: b is 2, not 6), or run a long one again. Their texts
 * malloc'd, into defs; how many. */
static int saved_definitions(char **defs) {
    int n = 0;
    for (int i = 0; i < complete_var_count() && n < SESSION_DEFS_MAX; i++) {
        const char *name = complete_var(i);
        giac_bridge_value(name, answer, sizeof(answer));
        size_t size = strlen(name) + strlen(answer) + 4;
        char *text = malloc(size);
        if (text != NULL && session_definition(name, answer, text, size))
            defs[n++] = text;
        else
            free(text);
    }
    return n;
}

/* The session read at the start (session_load()): its texts are in flash,
 * in the slot the next save doesn't write. NULL before, or if none. */
static const session_t *loaded;
static bool session_ready; /* loaded (or none was there): a save now loses nothing */

/* The session saved. ask_giac false when memory has run out (Giac can't be
 * asked what the definitions hold): the definitions as held (hold()), and
 * marked as a restart's. */
/* What each stored name holds, as saved_definitions() writes it, kept up
 * to date after each line that stores one (hold_value()): what a save
 * has when Giac can't be asked (memory has run out). */
static char *def_texts[SESSION_DEFS_MAX];
static int def_text_count;

static void hold(const char *text) {
    char name[64], other[64];
    bool call;
    if (!complete_definition(text, name, sizeof(name), &call))
        return;
    for (int i = 0; i < def_text_count; i++)
        if (complete_definition(def_texts[i], other, sizeof(other), &call) && strcmp(other, name) == 0) {
            free(def_texts[i]);
            memmove(def_texts + i, def_texts + i + 1, sizeof(def_texts[0]) * (size_t) (def_text_count - i - 1));
            def_text_count--;
            break;
        }
    if (def_text_count == SESSION_DEFS_MAX) { /* the oldest goes */
        free(def_texts[0]);
        memmove(def_texts, def_texts + 1, sizeof(def_texts[0]) * (SESSION_DEFS_MAX - 1));
        def_text_count--;
    }
    if ((def_texts[def_text_count] = copy(text)) != NULL)
        def_text_count++;
}

/* The line stored something: what that name holds now, held. */
static void hold_value(const char *line) {
    char name[64];
    bool call;
    if (!complete_definition(line, name, sizeof(name), &call))
        return;
    giac_bridge_value(name, answer, sizeof(answer));
    size_t size = strlen(name) + strlen(answer) + 4;
    char *text = malloc(size);
    if (text != NULL && session_definition(name, answer, text, size))
        hold(text);
    free(text);
}

static void forget_held(void) {
    while (def_text_count > 0)
        free(def_texts[--def_text_count]);
}

static void session_save(bool ask_giac) {
    static session_t s;
    memset(&s, 0, sizeof(s));
    s.seq = session_seq + 1;
    giac_bridge_get_modes(&s.modes);
    s.math_display = math_display;
    s.axis_mini = graph_axis_mini;
    s.restarted = !ask_giac;
    char *defs[SESSION_DEFS_MAX];
    int def_count = ask_giac ? saved_definitions(defs) : 0;
    for (int i = 0; i < def_count; i++)
        s.defs[s.def_count++] = (session_text_t) {defs[i], (int) strlen(defs[i])};
    for (int i = 0; !ask_giac && i < def_text_count; i++)
        s.defs[s.def_count++] = (session_text_t) {def_texts[i], (int) strlen(def_texts[i])};
    for (int i = 0; i < history_count; i++) {
        s.in[s.history_count] = (session_text_t) {history[i].in, (int) strlen(history[i].in)};
        s.out[s.history_count++] = (session_text_t) {history[i].out, (int) strlen(history[i].out)};
    }
    /* A slot's worth of RAM, or less if Giac's heap can't spare it: fewer
     * stack entries then. With none to spare (memory has run out), the
     * screen's: drawn again at the start. */
    draw(ask_giac ? "Saving..." : "Out of memory: restarting");
    static const size_t sizes[] = {SLOT_SIZE, 16 * 1024, 4 * 1024};
    uint8_t *buf = NULL;
    size_t size = 0;
    for (size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]) && buf == NULL; k++)
        buf = malloc(size = sizes[k]);
    bool screen = buf == NULL;
    if (screen) {
        buf = (uint8_t *) display_fb;
        size = FB_SIZE & ~(size_t) (FLASH_PAGE_SIZE - 1);
    }
    size_t n = session_pack(&s, buf, size);
    if (n > 0) {
        size_t len = (n + FLASH_PAGE_SIZE - 1) & ~(size_t) (FLASH_PAGE_SIZE - 1);
        memset(buf + n, 0xFF, len - n);
        flash_job_t j = {FLASH_CAS_SESSION_OFFSET + (s.seq % 2) * SLOT_SIZE, buf, len};
        if (flash_safe_execute(flash_job, &j, 2000) == PICO_OK)
            session_seq = s.seq;
    }
    if (!screen)
        free(buf);
    for (int i = 0; i < def_count; i++)
        free(defs[i]);
}

/* A text from the slot, 0-terminated (malloc'd). */
static char *text_copy(session_text_t t) {
    char *p = malloc((size_t) t.len + 1);
    if (p != NULL) {
        memcpy(p, t.text, (size_t) t.len);
        p[t.len] = 0;
    }
    return p;
}

static void session_load(void) {
    static session_t a, b;
    giac_modes_t now;
    giac_bridge_get_modes(&now);
    bool ok_a = session_unpack(slot(0), SLOT_SIZE, &now, &a), ok_b = session_unpack(slot(1), SLOT_SIZE, &now, &b);
    if (!ok_a && !ok_b)
        return;
    const session_t *s = !ok_b || (ok_a && (int32_t) (a.seq - b.seq) > 0) ? &a : &b;
    loaded = s;
    session_seq = s->seq;
    giac_bridge_set_modes(&s->modes);
    math_display = s->math_display;
    graph_axis_mini = s->axis_mini;
    for (int i = 0; i < s->def_count; i++) { /* name:=value, stored again */
        char *text = text_copy(s->defs[i]);
        if (text == NULL)
            continue;
        giac_bridge_eval(text, answer, sizeof(answer));
        complete_note_line(text);
        hold(text);
        free(text);
    }
    for (int i = 0; i < s->history_count; i++) {
        char *in = text_copy(s->in[i]), *out = text_copy(s->out[i]);
        if (in != NULL && out != NULL)
            history_add(in, out);
        free(in);
        free(out);
    }
}

/* Memory ran out with nothing left to give up (giac_bridge.h): the
 * session saved (unless it isn't loaded yet: that would lose it), the
 * definitions as held, and this program again, straight from the PX's start (cas.h);
 * it says so then (cas_loop()). */
void giac_bridge_out_of_memory(void) {
    if (session_ready)
        session_save(false);
    CAS_HANDOFF = CAS_HANDOFF_TO_CAS;
    watchdog_reboot(0, 0, 0);
    while (true)
        tight_loop_contents();
}

/* The battery's reading waits out a tone's sag (battery.c); the CAS has no
 * sounds. */
uint64_t speaker_last_tone_us(void) {
    return 0;
}

/* ===================== the program ===================== */

static void cas_loop(void) {
    __asm volatile("msr msplim, %0" : : "r"((uint32_t) core1_stack + STACK_GUARD));
    display_init();
    keyboard_init();
    console_init(console_write);
    draw("Starting Giac...");
    giac_bridge_init();
    session_load();
    session_ready = true;
    /* After such a restart, or a fault's (fault_restart()), said on the
     * line until a key. */
    const char *notice = loaded != NULL && loaded->restarted ? "Restarted: memory ran out" : NULL;
    if (watchdog_hw->scratch[2] == FAULT_STACK || watchdog_hw->scratch[2] == FAULT_OTHER) {
        notice = watchdog_hw->scratch[2] == FAULT_STACK ? "Restarted: stack ran out" : "Restarted after a crash";
        watchdog_hw->scratch[2] = 0;
    }
    draw(notice);

    /* The EXIT press that may still be down from starting it: let go first. */
    uint8_t row, col;
    while (keyboard_scan(&row, &col))
        sleep_ms(10);
    last_key = time_us_64();
    while (true) {
        bool changed = false;
        if (next_key(&row, &col)) {
            cpuclock_set_fast(true); /* full speed for the work: Giac, drawing */
            last_key = time_us_64();
            if (!on_key(row, col))
                leave();
            changed = true;
        }
        if (console_poll()) {
            last_key = time_us_64();
            changed = true;
        }
        if (changed) {
            notice = NULL;
            draw(NULL);
        }
        if (time_to_turn_off())
            leave();
        /* The gauge, every few seconds while nothing happens: drawn only
         * on keys, it kept a level from the start (the divider still
         * settling) and never followed the battery down. */
        static uint64_t gauge_checked;
        static int gauge_shown = -1;
        if (!changed && time_us_64() - gauge_checked > 3000000) {
            gauge_checked = time_us_64();
            int level = battery_level();
            if (level != gauge_shown) {
                gauge_shown = level;
                draw(notice);
            }
        }
        if (!changed)
            wait_a_moment();
    }
}

int main(void) {
    cpuclock_init(); /* first, as the PX's: the peripheral clock SPI is set up with, for the speed changes */
    /* Next: the battery's pin comes out of the restart pulled down, which
     * drags its 1M/1M divider low, and it takes a while to come back -- the
     * first gauge read empty. Off the pull as early as can be. */
    battery_init();
    if (CAS_SLEEP_MINUTES <= 24 * 60)
        sleep_minutes = CAS_SLEEP_MINUTES;
    stdio_init_all(); /* the USB console: testing, and picotool's restart */
    flash_safe_execute_core_init(); /* core 1 parks this core to write the session */
    for (int i = 0; i < STACK_WORDS; i++)
        core1_stack[i] = STACK_FILL;
    multicore_launch_core1_with_stack(cas_loop, core1_stack, sizeof(core1_stack));
    while (true) {
        cpuclock_core0_before_sleep(); /* deep only during core 1's key wait */
        __wfe();
    }
}
