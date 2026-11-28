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

extern "C" char __end__[], __HeapLimit[];
extern "C" void back_key_reset(void); /* platform_stubs.c */

/* Giac's KhiCAS build takes any object it allocates above stackptr for the
 * heap running into the stack, and stops with "Out of memory": it was the
 * NumWorks N0110's 0x20036000, which stopped everything here after ~118 KB.
 * The heap's top, less a margin, so Giac stops by itself before malloc
 * fails (which C++ code built without exceptions can't survive). */
#define HEAP_MARGIN (24 * 1024)

static giac::context *ctx;
static int simplify_level; /* Simplify (giac_modes_t); 0: answers as Giac gives them */

void giac_bridge_init(void) {
    stackptr = (size_t) __HeapLimit - HEAP_MARGIN;
    ctx = new giac::context;
    giac::python_compat(0, ctx); /* the NumWorks build starts in Python syntax */
}

uint32_t giac_bridge_eval(const char *line, char *out, size_t size) {
    giac::ctrl_c = giac::interrupted = giac::kbd_interrupted = false; /* a stop is for one evaluation */
    back_key_reset();
    uint64_t t0 = time_us_64();
    std::string text;
    {
        giac::gen g(std::string(line), ctx);
        if (simplify_level != 0) /* Simplify: as Xcas's command line does it */
            g = giac::add_autosimplify(g, ctx);
        giac::gen r = giac::eval(g, 1, ctx);
        text = r.print(ctx);
    } /* the expressions freed here, before the answer is copied */
    uint32_t ms = (uint32_t) ((time_us_64() - t0) / 1000);
    if (giac::kbd_interrupted)
        text = "Stopped (EXIT)";
    size_t n = text.size() < size - 1 ? text.size() : size - 1;
    memcpy(out, text.data(), n);
    out[n] = 0;
    return ms;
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
    m->complex = giac::complex_variables(ctx);
    m->sqrt = giac::withsqrt(ctx);
    m->use_i = giac::complex_mode(ctx);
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
    giac::complex_variables(m->complex != 0, ctx);
    giac::withsqrt(m->sqrt != 0, ctx);
    giac::complex_mode(m->use_i != 0, ctx);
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
    struct mallinfo mi = mallinfo();
    *in_use = (uint32_t) mi.uordblks;
    *peak = (uint32_t) mi.arena;
}
