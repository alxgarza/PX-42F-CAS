#ifndef CATALOG_H
#define CATALOG_H

#include <stdbool.h>

#include "ui.h"

/* The command catalog (SHIFT then +, the HP-42S's CATALOG): Giac's
 * commands by topic, in the PX's lists (ui.h). What to type -- the
 * command's name and "(" -- or NULL for none; *quit when the port said to
 * stop (the idle timeout). It opens where it was left. */
const char *catalog_run(const ui_port_t *port, bool *quit);

#endif
