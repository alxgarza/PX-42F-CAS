/* The calculator-platform calls Giac makes in its NumWorks build (k_csdk.h,
 * C linkage): the screen, keys, files, exam mode and the clock. The CAS
 * program draws its own screen (cas_main.c), so Giac's drawing does
 * nothing; it has no files; the clock is the RP2350's. And the back key is
 * the PX's EXIT: held during a long evaluation, it stops it. */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/stat.h>

#include "pico/time.h"

#include "keyboard.h"
#include "keymap.h"

short exam_mode = 0, nspire_exam_mode = 0;
short int nspirelua = 0;
bool warn_nr = false;
int lang = 0;            /* English */
unsigned _heap_size = 0; /* read only by the Python heap, not built here */

/* Giac's timing (time(), timeouts). */
double millis(void) {
    return (double) (time_us_64() / 1000);
}

/* Whether EXIT has been up since the evaluation began: one still held
 * from stopping the evaluation before isn't a stop for this one. */
static bool exit_armed;

void back_key_reset(void) {
    exit_armed = false;
}

/* Giac's control_c() asks this in its loops, often: the key is looked at
 * every 20 ms at most (a matrix scan of one row). */
int back_key_pressed(void) {
    static uint64_t next_us;
    uint64_t now = time_us_64();
    if (now < next_us)
        return 0;
    next_us = now + 20000;
    for (uint8_t r = 0; r < KB_ROWS; r++)
        for (uint8_t c = 0; c < KB_COLS; c++)
            if (key_matrix[r][c] == HPK_EXIT) {
                bool held = keyboard_is_held(r, c);
                if (!held)
                    exit_armed = true;
                return held && exit_armed;
            }
    return 0;
}

int inexammode(void) { return 0; }
void enable_back_interrupt(void) {}
void disable_back_interrupt(void) {}
int getkey(int allow_suspend) { (void) allow_suspend; return 0; }
int GetKey(int *key) { if (key) *key = 0; return 0; }
int select_item(const char **ptr, const char *title, bool askfor1) { (void) ptr, (void) title, (void) askfor1; return -1; }
void sync_screen(void) {}

int file_exists(const char *filename) { (void) filename; return 0; }
const char *read_file(const char *filename) { (void) filename; return NULL; }

void numworks_set_pixel(int x, int y, int c) { (void) x, (void) y, (void) c; }
int numworks_get_pixel(int x, int y) { (void) x, (void) y; return 0; }
void numworks_fill_rect(int x, int y, int w, int h, int c) { (void) x, (void) y, (void) w, (void) h, (void) c; }
int numworks_draw_string(int x, int y, int c, int bg, const char *s, int fake) {
    (void) y, (void) c, (void) bg, (void) s, (void) fake;
    return x;
}
int numworks_draw_string_small(int x, int y, int c, int bg, const char *s, int fake) {
    (void) y, (void) c, (void) bg, (void) s, (void) fake;
    return x;
}
void numworks_hide_graph(void) {}
void numworks_wait_1ms(int ms) { sleep_ms((uint32_t) ms); }

/* newlib's file calls: no file system here. */
int _stat(const char *path, struct stat *st) { (void) path, (void) st; errno = ENOENT; return -1; }
int _unlink(const char *path) { (void) path; errno = ENOENT; return -1; }
