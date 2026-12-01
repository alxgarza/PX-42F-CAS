/* Giac behind a C interface for the CAS program's screen (giac_bridge.h). */
#include "giac_bridge.h"

#include <malloc.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "pico/time.h"

#include "config.h" /* first, as Giac's own files do: libtommath, not GMP */
#include "giac.h"
#include "input_lexer.h" /* builtin_lexer_functions: the command names */

extern "C" {
}

extern "C" void back_key_reset(void); /* platform_stubs.c */

/* ===================== memory =====================
 * Giac's KhiCAS build judges memory by address: an object above stackptr
 * is the heap running into the stack, and Giac stops ("Out of memory").
 * Here that was wrong both ways (Nov 2026). After one big evaluation had
 * grown the heap, newlib handed its top out again to small objects, and
 * ordinary lines failed with 18 KB in use (or hung). And a malloc failing
 * lower down (the heap in pieces: a list's 32 KB block, 275 KB in use) gave
 * Giac NULL, which it doesn't check: a hang. So stackptr is off, and what
 * Giac allocates (new; libtommath's digits, XMALLOC in CMakeLists.txt) comes
 * here, counted:
 * - An object near the heap's top while it's at least half in use stops
 *   Giac, as stackptr did (a heap in pieces fills from the top: the early
 *   sign), while there's still room for it to stop in; half in use, so the
 *   top handed out again later isn't taken for the heap running out.
 * - A malloc failing all the same (the heap in pieces) gives up the
 *   reserve, stops Giac, and tries again. The reserve covers what an
 *   evaluation still asks for while it stops (Giac's loops look at the stop
 *   late: expand((x+y+z+t)^12) took 40 KB more), not a 4096-item list's
 *   32 KB block: a reserve that big left expand((x+y+z+t)^11) no room (it
 *   needs ~370 KB of the 382 KB). Taken back before the next evaluation.
 * - When even that fails, the program saves the session and restarts
 *   (giac_bridge_out_of_memory()): seen after ^12, and after 7 stored
 *   4096-item lists.
 * The SDK's operator new (plain malloc) is left out:
 * PICO_CXX_DISABLE_ALLOCATION_OVERRIDES. */
extern "C" char __end__[], __HeapLimit[];
#define RESERVE  (12 * 1024)
#define TOP_ROOM (8 * 1024) /* an object in the heap's last 8 KB: near the top */
static void *reserve;
static size_t counted, counted_peak; /* in use through these functions, now and most */
static size_t others;                /* the rest in use (the program's, the reserve), at the evaluation's start */
static size_t heap_size, top_line;

static void stop_giac(void) {
    giac::ctrl_c = giac::interrupted = true;
}

static void *count(void *p) {
    size_t n = malloc_usable_size(p);
    counted += n;
    if (counted > counted_peak)
        counted_peak = counted;
    if ((size_t) p + n > top_line && others + counted > heap_size / 2)
        stop_giac();
    return p;
}

static void uncount(void *p) {
    if (p != nullptr)
        counted -= malloc_usable_size(p);
}

/* Memory has run out: Giac stopped, and the reserve given up. */
static void ran_out(void) {
    stop_giac();
    if (reserve != nullptr) {
        free(reserve);
        reserve = nullptr;
        others -= RESERVE;
    }
}

extern "C" void *giac_bridge_alloc(size_t n) {
    void *p = malloc(n != 0 ? n : 1);
    if (p == nullptr) {
        ran_out();
        if ((p = malloc(n != 0 ? n : 1)) == nullptr)
            giac_bridge_out_of_memory();
    }
    return count(p);
}

extern "C" void *giac_bridge_realloc(void *old, size_t n) {
    size_t was = old != nullptr ? malloc_usable_size(old) : 0;
    void *p = realloc(old, n);
    if (p == nullptr && n != 0) {
        ran_out();
        if ((p = realloc(old, n)) == nullptr)
            giac_bridge_out_of_memory();
    }
    counted -= was;
    return p != nullptr ? count(p) : p;
}

extern "C" void *giac_bridge_calloc(size_t items, size_t n) {
    void *p = calloc(items, n);
    if (p == nullptr && items != 0 && n != 0) {
        ran_out();
        if ((p = calloc(items, n)) == nullptr)
            giac_bridge_out_of_memory();
    }
    return p != nullptr ? count(p) : p;
}

extern "C" void giac_bridge_free(void *p) {
    uncount(p);
    free(p);
}

void *operator new(std::size_t n) { return giac_bridge_alloc(n); }
void *operator new[](std::size_t n) { return giac_bridge_alloc(n); }
void operator delete(void *p) noexcept { giac_bridge_free(p); }
void operator delete[](void *p) noexcept { giac_bridge_free(p); }
void operator delete(void *p, std::size_t) noexcept { giac_bridge_free(p); }
void operator delete[](void *p, std::size_t) noexcept { giac_bridge_free(p); }

/* Before an evaluation: the reserve back if it was given up (and there's
 * room), the rest in use measured, the peak from here. */
static void memory_before(void) {
    if (reserve == nullptr)
        reserve = malloc(RESERVE);
    others = (size_t) mallinfo().uordblks - counted;
    counted_peak = counted;
}

/* bigprint.c's question, as Giac's own loops ask it (control_c(), which
 * reads EXIT): held? Only EXIT counts, not a stop for memory (Giac often
 * finishes then, and its digits are wanted). */
extern "C" int px_exit_pressed(void) {
    giac::control_c();
    return giac::kbd_interrupted;
}

static giac::context *ctx;
static int simplify_level; /* Simplify (giac_modes_t); 0: answers as Giac gives them */
/* Use i: line.c's, a lone I typed is i. Complex is Giac's complex_mode,
 * which gives complex results: Use i was, and Complex was complex_variables
 * (variables may be complex), which changed nothing a test showed (Nov 30
 * 2026: solve(x^2+1=0,x) gave no solution with it, [i,-i] with
 * complex_mode); the HP Prime's Complex is the box for complex results. */
static int use_i;

void giac_bridge_init(void) {
    stackptr = SIZE_MAX; /* off: memory is watched above */
    heap_size = (size_t) (__HeapLimit - __end__);
    top_line = (size_t) __HeapLimit - TOP_ROOM;
    memory_before();
    /* Factorials: Giac's KhiCAS builds stop at 254! (global.cc, for the
     * NumWorks's memory), above it +infinity: 255! was "oo". Up to 10000!
     * (comb and perm to 20000 digits), on the calculator (Nov 30 2026):
     * 3000! 0.5 s, 10000! 4 s and 15 KB, its 35660 digits printed by
     * string() in 9 s; 20000! would be 15.5 s. EXIT stops both (Giac's
     * loop, bigprint.c's printing). Over it, an error (gen.cc.patch: it was
     * oo, an answer). It was 3000 while printing 3000! took 9.8 s, EXIT not
     * stopping it. */
    giac::FACTORIAL_SIZE_LIMIT = 10000;
    /* Lists (seq, makelist; a matrix's rows times columns): the same
     * block's 1000, where seq(k,k,1,1001) was "Invalid dimension". A list's
     * items are 8 bytes and it grows by doubling, so its block is up to 8 x
     * the limit: 4096 is 32 KB. (seq(k,k,1,4096): 76 ms, 85 KB at most.) */
    giac::LIST_SIZE_LIMIT = 4096;
    ctx = new giac::context;
    /* Recursive Evaluation: the HP Prime's and Xcas's 25 (a:=b+1, b:=5:
     * a is 6). This build starts at 1, where a stays b+1. */
    giac::eval_level(ctx) = 25;
    giac::python_compat(0, ctx); /* the NumWorks build starts in Python syntax */
}

/* A line evaluated, its answer printed into out. as_typed: as Giac's own
 * front end does it (protecteval(): evalf when Exact is off, at Recursive
 * Evaluation's level) with Simplify; else exact and at level 1, as saved
 * values are written and read back (giac_bridge_value(), _restore()), so a
 * session comes back as it was whatever the settings. It was always level
 * 1 and eval, never evalf (Nov 30 2026): Exact off left 1/3 a fraction, and
 * Recursive Evaluation did nothing (a:=b+1, b:=5: a stayed b+1). */
/* The last evaluation gave an error or was stopped (giac_bridge_failed()). */
static bool failed;

/* While true, Giac's decimals are printed exactly (px_print_double()). */
static bool exact_doubles;

/* The last answer printed exactly, when it holds a decimal: ANS uses it
 * (giac_bridge_take_exact()). The answer shown has Digits' digits, and
 * ANS was that text: evalf(pi) then ANS-pi gave 2.1e-13 (Nov 30 2026). */
static char *last_exact;
/* 500 decimals are 12 KB so, 2000 4-digit integers 9 KB. Not 32 KB: read
 * back (ANS), Giac needs ~10 times the text (9 KB: 85 KB more), and ANS of
 * 4000 7-digit integers (32 KB) ran out of memory (Nov 30 2026). */
#define EXACT_MAX (16 * 1024)

/* A decimal anywhere in g (numbers, lists, expressions). */
static bool has_double(const giac::gen &g, int depth) {
    if (depth > 64)
        return true; /* too deep to look: printed exactly anyway */
    switch (g.type) {
        case giac::_DOUBLE_: return true;
        case giac::_CPLX: return has_double(g._CPLXptr[0], depth + 1) || has_double(g._CPLXptr[1], depth + 1);
        case giac::_VECT:
            for (const giac::gen &x : *g._VECTptr)
                if (has_double(x, depth + 1))
                    return true;
            return false;
        case giac::_SYMB: return has_double(g._SYMBptr->feuille, depth + 1);
        default: return false;
    }
}

/* whole: the answer as printed, not cut (out NULL then); empty if stopped. */
static uint32_t evaluate(const char *line, char *out, size_t size, bool as_typed, std::string *whole = nullptr) {
    giac::ctrl_c = giac::interrupted = giac::kbd_interrupted = false; /* a stop is for one evaluation */
    memory_before();
    back_key_reset();
    uint64_t t0 = time_us_64();
    std::string text;
    {
        giac::first_error_line(0, ctx);
        giac::gen g(std::string(line), ctx);
        /* A syntax error: Giac's parser says so on the console and gives
         * undef, which isn't an error (1+ went on the stack as undef) */
        bool syntax = giac::first_error_line(ctx) != 0;
        if (as_typed && simplify_level != 0 && !syntax) /* Simplify: as Xcas's command line does it */
            g = giac::add_autosimplify(g, ctx);
        int level = as_typed ? giac::eval_level(ctx) : 1;
        giac::gen r = syntax ? giac::gen(0)
                      : as_typed && giac::approx_mode(ctx) ? giac::evalf(g, level, ctx)
                                                          : giac::eval(g, level, ctx);
        failed = syntax || (r.type == giac::_STRNG && r.subtype == -1); /* Giac's errors: is_undef() */
        std::string token = syntax ? giac::error_token_name(ctx) : ""; /* the line's row: 30 characters */
        text = syntax ? "Error: syntax error at " + (token == "end of input" ? std::string("end") : token)
               : failed ? *r._STRNGptr
                        : r.print(ctx);
        free(last_exact);
        last_exact = nullptr;
        /* For ANS, the answer whole: its decimals with every digit, or
         * longer than out (cut there, ANS refused it: a 1000-item list) */
        if (as_typed && !giac::kbd_interrupted) {
            std::string whole;
            if (has_double(r, 0)) {
                exact_doubles = true;
                whole = r.print(ctx);
                exact_doubles = false;
            } else if (text.size() > size - 1)
                whole = text;
            /* the text shown is cut below: whole == text then */
            if (!whole.empty() && (whole != text || text.size() > size - 1) && whole.size() <= EXACT_MAX &&
                (last_exact = (char *) malloc(whole.size() + 1)) != nullptr)
                memcpy(last_exact, whole.c_str(), whole.size() + 1);
        }
    } /* the expressions freed here, before the answer is copied */
    uint32_t ms = (uint32_t) ((time_us_64() - t0) / 1000);
    if (whole != nullptr) {
        *whole = giac::kbd_interrupted || failed ? std::string() : std::move(text);
        return ms;
    }
    if (giac::kbd_interrupted) {
        text = "Stopped (EXIT)";
        failed = true;
    }
    if (text.size() > size - 1) /* cut, and marked: 2000! cut is still a number, a wrong one */
        text = text.substr(0, size - 4) + "...";
    memcpy(out, text.data(), text.size());
    out[text.size()] = 0;
    return ms;
}

uint32_t giac_bridge_eval(const char *line, char *out, size_t size) {
    return evaluate(line, out, size, true);
}

bool giac_bridge_failed(void) {
    return failed;
}

char *giac_bridge_take_exact(void) {
    char *exact = last_exact;
    last_exact = nullptr;
    return exact;
}

void giac_bridge_restore(const char *text, char *out, size_t size) {
    evaluate(text, out, size, false);
}

/* Giac's print_DOUBLE_ asks this first (giac_patches/gen.cc.patch): a
 * decimal as Digits and Number Format say (bigprint.c: Giac's own always
 * gave 9 digits), or while a value is saved, with 17 digits: read back the
 * same double (412 random ones saved, read back and written again the same
 * on the calculator). It was evalf(M/2^K) (Nov 30 2026): read back, each a
 * tree of big integers, ~700 bytes, and a saved 500-item list ran the start
 * out of memory, every start; and evalf(9007199254740991*2^971), the
 * largest double, came back inf. Giac's decimals here have a 45-bit
 * mantissa (gen.h without DOUBLEVAL: the low 8 bits are the type), so
 * pi is 3.1415926535897825: Giac's, not the save's. */
extern "C" void px_format_double(double d, int digits, int format, char *out);

extern "C" bool px_print_double(char *s, double d) {
    if (!isfinite(d))
        return false;
    if (exact_doubles) /* 17 digits: read back the same double (the C library's strtod) */
        px_format_double(d, 17, 1, s);
    else
        px_format_double(d, giac::decimal_digits(ctx), giac::scientific_format(ctx), s);
    return true;
}

char *giac_bridge_value(const char *name, size_t max) {
    std::string ask = std::string("eval(") + name + ",1)", value;
    exact_doubles = true;
    evaluate(ask.c_str(), nullptr, 0, false, &value);
    exact_doubles = false;
    /* Giac prints an integer over 10000 digits as this: saved, the value
     * came back as that name (big:=Integer_too_large_for_display, seen) */
    if (value.empty() || value.size() > max || value.find("Integer_too_large_for_display") != std::string::npos)
        return nullptr;
    char *text = (char *) malloc(value.size() + 1);
    if (text != nullptr)
        memcpy(text, value.c_str(), value.size() + 1);
    return text;
}

static const int integer_bases[] = {10, 16, 8, 2};
static const char *const simplifiers[] = {"Nop", "regroup", "simplify"};

void giac_bridge_get_modes(giac_modes_t *m) {
    m->angle = giac::angle_mode(ctx);
    m->format = giac::scientific_format(ctx);
    m->digits = giac::decimal_digits(ctx);
    m->integers = 0;
    for (int i = 0; i < 4; i++)
        if (giac::integer_format(ctx) == integer_bases[i])
            m->integers = i;
    m->simplify = simplify_level;
    m->exact = !giac::approx_mode(ctx);
    m->complex = giac::complex_mode(ctx);
    m->sqrt = giac::withsqrt(ctx);
    m->use_i = use_i;
    m->principal = !giac::all_trig_sol(ctx);
    m->increasing = giac::increasing_power(ctx);
    m->rec_eval = giac::eval_level(ctx);
    m->rec_replace = giac::prog_eval_level_val(ctx);
    m->rec_function = giac::MAX_RECURSION_LEVEL;
    m->epsilon = giac::epsilon(ctx);
    m->probability = giac::proba_epsilon(ctx);
    m->newton = giac::NEWTON_DEFAULT_ITERATION;
}

void giac_bridge_set_modes(const giac_modes_t *m) {
    giac::angle_mode(m->angle, ctx);
    giac::scientific_format(m->format, ctx);
    giac::decimal_digits(m->digits, ctx);
    giac::integer_format(integer_bases[m->integers & 3], ctx);
    simplify_level = m->simplify;
    giac::autosimplify(simplifiers[m->simplify % 3], ctx);
    giac::approx_mode(!m->exact, ctx);
    giac::complex_mode(m->complex != 0, ctx);
    giac::withsqrt(m->sqrt != 0, ctx);
    use_i = m->use_i != 0;
    giac::all_trig_sol(!m->principal, ctx);
    giac::increasing_power(m->increasing != 0, ctx);
    giac::eval_level(ctx) = m->rec_eval;
    giac::prog_eval_level_val(m->rec_replace, ctx);
    giac::MAX_RECURSION_LEVEL = m->rec_function;
    giac::epsilon(m->epsilon, ctx);
    giac::proba_epsilon(ctx) = m->probability;
    giac::NEWTON_DEFAULT_ITERATION = m->newton;
}

/* Giac's French names (factoriser for factor, si for if, somme for sum):
 * functions of their own in its table, nothing marks them, so they're
 * listed, picked by hand from static_lexer.h (Giac 2.1.0). Sorted, for
 * bsearch(). They still work when typed; completion doesn't offer them. */
static const char *const french[] = {
        "alors", "avance", "baisse_crayon", "batons", "bezout_entiers", "cache_tortue", "convertir",
        "courbe_parametrique", "courbe_polaire", "debut_enregistrement", "deriver", "dessine_tortue", "developper",
        "developper_transcendant", "disque", "disque_centre", "droite_tangente", "ecart_type",
        "ecart_type_population", "ecris", "efface", "et", "facteurs_premiers", "factoriser", "factoriser_entier",
        "factoriser_sur_C", "factoriser_xn", "faire", "fin_enregistrement", "fonction", "fonction_derivee",
        "graphe", "graphe3d", "graphe_suite", "hasard", "inferieur_strict_sort", "integrer", "jusque",
        "leve_crayon", "ligne_polygonale", "ligne_polygonale_pointee", "limite", "lineariser", "lineariser_trigo",
        "lis", "lis_phrase", "makesuite", "montre_tortue", "moustache", "multiplier_conjugue",
        "multiplier_conjugue_complexe", "non", "nuage_points", "ou", "pas", "pas_de_cote", "polygone_rempli",
        "pour", "ramene", "rassembler_trigo", "rectangle_plein", "recule", "repete", "resoudre", "resoudre_dans_C",
        "resoudre_systeme_lineaire", "si", "sialorssinon", "signe", "simplifier", "sinon", "somme", "sommet",
        "substituer", "tangente", "tantque", "taux_accroissement", "tourne_droite", "tourne_gauche",
        "triangle_plein", "vers",
};

static int compare_name(const void *a, const void *b) {
    return strcmp((const char *) a, *(const char *const *) b);
}

/* The names completion offers: an entry is kept when it's its function's
 * own name (an alias's function is named in English), doesn't start with
 * a capital and isn't French. Found once, at the first call. */
static uint16_t *names;
static int name_count;

static void find_names(void) {
    if (names != NULL)
        return;
    int n = (int) giac::builtin_lexer_functions_number;
    names = (uint16_t *) malloc(sizeof(uint16_t) * (size_t) n);
    if (names == NULL)
        return;
    for (int i = 0; i < n; i++) {
        const char *s = giac::builtin_lexer_functions[i].s;
        if ((s[0] >= 'A' && s[0] <= 'Z') ||
            bsearch(s, french, sizeof(french) / sizeof(french[0]), sizeof(french[0]), compare_name) != NULL)
            continue;
        /* The function the name stands for, as Giac's own lexer finds it
         * (global.cc, in its KhiCAS build): its name is the English one. */
#if defined KHICAS && !defined SDL_KHICAS
        const giac::unary_function_ptr *f = *giac::builtin_lexer_functions_[i];
#else
        const giac::unary_function_ptr *f = (const giac::unary_function_ptr *) giac::builtin_lexer_functions_[i];
#endif
        if (f == NULL || f->ptr() == NULL || strcmp(f->ptr()->s, s) == 0)
            names[name_count++] = (uint16_t) i;
    }
}

int giac_bridge_name_count(void) {
    find_names();
    return name_count;
}

const char *giac_bridge_name(int i) {
    return giac::builtin_lexer_functions[names[i]].s;
}

static giac::gen curves[4];

bool giac_bridge_fn_set(int i, const char *text) {
    if (i < 0 || i >= 4)
        return false;
    giac::ctrl_c = giac::interrupted = giac::kbd_interrupted = false;
    curves[i] = giac::gen(std::string(text), ctx);
    return !giac::is_undef(curves[i]);
}

double giac_bridge_fn_at(int i, double x) {
    if (i < 0 || i >= 4)
        return NAN;
    static giac::gen var;
    if (var.type != giac::_IDNT)
        var = giac::gen(std::string("x"), ctx);
    giac::gen y = giac::evalf_double(giac::subst(curves[i], var, giac::gen(x), false, ctx), 1, ctx);
    if (y.type == giac::_DOUBLE_)
        return y._DOUBLE_val;
    if (y.type == giac::_INT_)
        return (double) y.val;
    return NAN;
}

void giac_bridge_heap(uint32_t *in_use, uint32_t *peak) {
    *in_use = (uint32_t) mallinfo().uordblks;
    *peak = (uint32_t) (others + counted_peak); /* during the last evaluation */
}
