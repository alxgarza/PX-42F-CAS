/* What Giac's core expects from KhiCAS's interface (kdisplay.cc, kadd.cc),
 * which the CAS program leaves out (its own screen is cas_main.c): Giac's
 * console output goes to the USB console, and the turtle, editor, catalog
 * and graph commands answer that they aren't here. */
#include "config.h"
#include "giac.h"

#include <stdio.h>

const char *gettext(const char *s) {
    return s;
}

namespace xcas {
int dconsole_mode = 0;

/* Giac's own messages ("Warning: ...", print()): to the console. */
void dConsolePut(const char *s) {
    fputs(s, stdout);
}

int console_main(const giac::context *, const char *) {
    return 0;
}

int displaygraph(const giac::gen &, const giac::gen &, const giac::context *) {
    return 0;
}

int displaylogo() {
    return 0;
}

giac::gen eqw(const giac::gen &ge, bool, const giac::context *) {
    return ge;
}

void save_session(const giac::context *, int) {}

bool textedit(char *, int, bool, const giac::context *, const char *) {
    return false;
}
} // namespace xcas

namespace giac {
static gen not_here(void) {
    return gensizeerr("Not on the PX-42F");
}

/* The turtle (logo graphics): KhiCAS draws it on its own screen. */
logo_turtle *turtleptr = 0;

logo_turtle &turtle() {
    if (!turtleptr)
        turtleptr = new logo_turtle;
    return *turtleptr;
}

gen turtle_state(const context *) {
    return not_here();
}

int inputline(const char *, const char *, std::string &, bool, int, const context *) {
    return 0;
}

gen select_var(const context *) {
    return undef;
}

int showCatalog(char *, int, int, const context *) {
    return 0;
}

gen _ecris(const gen &, GIAC_CONTEXT) { return not_here(); }
gen _efface_logo(const gen &, GIAC_CONTEXT) { return not_here(); }
gen _position(const gen &, GIAC_CONTEXT) { return not_here(); }
gen _rond(const gen &, GIAC_CONTEXT) { return not_here(); }
gen _tourne_droite(const gen &, GIAC_CONTEXT) { return not_here(); }
gen _tourne_gauche(const gen &, GIAC_CONTEXT) { return not_here(); }

static gen _px_turtle(const gen &, GIAC_CONTEXT) {
    return not_here();
}

/* Each turtle command a real Giac command (as plot.cc defines them), so the
 * lexer's table holds it; called, it says it isn't here. */
#define PX_COMMAND(f, fn)                                                                  \
    static const char _##f##_s[] = #f;                                                     \
    static define_unary_function_eval2(__##f, fn, _##f##_s, &printastifunction);           \
    define_unary_function_ptr5(at_##f, alias_at_##f, &__##f, 0, T_LOGO);

PX_COMMAND(ecris, &_ecris)
PX_COMMAND(efface, &_efface_logo)
PX_COMMAND(position, &_position)
PX_COMMAND(rond, &_rond)
PX_COMMAND(tourne_droite, &_tourne_droite)
PX_COMMAND(tourne_gauche, &_tourne_gauche)
PX_COMMAND(avance, &_px_turtle)
PX_COMMAND(backward, &_px_turtle)
PX_COMMAND(baisse_crayon, &_px_turtle)
PX_COMMAND(cache_tortue, &_px_turtle)
PX_COMMAND(cap, &_px_turtle)
PX_COMMAND(clearscreen, &_px_turtle)
PX_COMMAND(crayon, &_px_turtle)
PX_COMMAND(current_sheet, &_px_turtle)
PX_COMMAND(debut_enregistrement, &_px_turtle)
PX_COMMAND(dessine_tortue, &_px_turtle)
PX_COMMAND(disque, &_px_turtle)
PX_COMMAND(disque_centre, &_px_turtle)
PX_COMMAND(fin_enregistrement, &_px_turtle)
PX_COMMAND(forward, &_px_turtle)
PX_COMMAND(heading, &_px_turtle)
PX_COMMAND(hideturtle, &_px_turtle)
PX_COMMAND(jump, &_px_turtle)
PX_COMMAND(leve_crayon, &_px_turtle)
PX_COMMAND(montre_tortue, &_px_turtle)
PX_COMMAND(pas_de_cote, &_px_turtle)
PX_COMMAND(pencolor, &_px_turtle)
PX_COMMAND(penup, &_px_turtle)
PX_COMMAND(polygone_rempli, &_px_turtle)
PX_COMMAND(rectangle_plein, &_px_turtle)
PX_COMMAND(recule, &_px_turtle)
PX_COMMAND(repete, &_px_turtle)
PX_COMMAND(saute, &_px_turtle)
PX_COMMAND(showturtle, &_px_turtle)
PX_COMMAND(signe, &_px_turtle)
PX_COMMAND(skip, &_px_turtle)
PX_COMMAND(speed, &_px_turtle)
PX_COMMAND(towards, &_px_turtle)
PX_COMMAND(triangle_plein, &_px_turtle)
PX_COMMAND(turtle_stack, &_px_turtle)
PX_COMMAND(vers, &_px_turtle)
} // namespace giac
