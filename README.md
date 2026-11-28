# PX-42F-CAS

[Giac](https://www-fourier.univ-grenoble-alpes.fr/~parisse/giac.html), Bernard
Parisse's computer algebra system (the one behind Xcas and the HP Prime), on
the PX-42F calculator.

It is a program of its own, separate from the PX-42F firmware (Plus42), in the
calculator's flash from 11 MB. The firmware starts it from its **CAS** icon,
and EXIT on an empty line goes back. The two take turns through a restart and
are never linked together: Giac is GPL3, Plus42 is GPL2 only.

## Build

Next to the [PX-42F-Plus](https://github.com/alxgarza/PX-42F-Plus) repo, whose
board code this builds from (`PX_DIR` if it's elsewhere):

```
git clone https://github.com/alxgarza/PX-42F-Plus ../PX-42F-Plus
tools/fetch_giac.sh                 # Giac 2.1.0 and Parisse's libtommath, once
cmake -S . -B build -G Ninja
~/.pico-sdk/ninja/v1.13.2/ninja -C build
```

`build/PX-42F-CAS.uf2` goes to 11 MB: `picotool load` it, or the PX firmware's
`tools/flash.sh` loads it with the firmware.

## On the calculator

- The keys do what's printed on them, where Giac has it. The top row is a
  menu; MORE (the XEQ key, always the last tab) shows the next, SHIFT then
  MORE the one before, EXIT on an empty line the first:
  - Σ+ `sum(`, 1/x `1/`, √x `sqrt(`, LOG `log10(`, LN `ln(`; with SHIFT
    what's printed above them, but Σ- is `ANS`: y^x `^`, x² `^2`, 10^x `10^`, e^x `exp(`;
  - what no key has printed on it: x ( ) ^ i · , [ ] ; := · = ≠ < > ! (≠ is
    given to Giac as `!=`; < then = is ≤);
  - commands: FACTR EXPND SOLVE INT DIFF · SIMPL LIMIT SERIE SUBST EVALF.
- π (SHIFT R↓) is shown as π and given to Giac as `pi`.
- Digits and + - × ÷ type themselves, SIN COS TAN their functions (SHIFT:
  the inverses). STO `=`, CHS the line's sign (`x+1` becomes `-(x+1)` and
  back; on an empty line `-ANS`), E `e`. With SHIFT: R↓ π, STO (COMPLEX)
  `i`, 7 (SOLVER) `solve(`, 8 (∫) `int(`, 9 (MATRIX) `[`, × (PROB)
  `comb(`, 1 (ASSIGN) `:=`. X<>Y types `ANS`, the last answer (`2ANS`, `sin(ANS)`), SHIFT
  X<>Y (LASTx) the last answer's text itself. RCL
  and the other SHIFT legends have nothing in Giac and type nothing.
- SHIFT then +: the catalog, Giac's commands by topic (each shown as an
  example); ENTER types the command's name.
- SHIFT then ENTER: the next of # (the keys above), a and A, shown before
  the line. a and A are ALPHA, the PX-42F's own: each key types the letter
  printed on it, lower case first (Giac's commands are: `FACTOR` isn't
  `factor`), then capitals; the top row shows the symbols menu; SHIFT then the top row the menu,
  whose tabs stay up (SHIFT then MORE the next); SHIFT then a digit, the digit; SHIFT with SIN COS TAN R↓ X<>Y CHS E:
  ( ) " π < > ^; the dot alone a comma.
- The status bar shows what answers will be (RAD/DEG/GRD, EXACT or
  DECIMAL, SCI/ENG, CPLX) and, at the right, the keys' mode ([#] these keys,
  [a] [A] ALPHA), SHIFT and the battery.
- The session is kept: the settings, the stack and what's stored with `:=`
  come back the next time the CAS starts (saved when it's left, in the
  last 128 KB of its flash; a reflash of either program keeps it).
- Answers are shown as math: fractions stacked, powers raised, roots,
  |x|, matrices in brackets. One that can't be (an error, a program) or is
  too big for the screen is shown as text.
- The line has a cursor (a line under its place): ▲ ▼ move it back and
  forward, round from one end to the other (the quick way to the start or
  the end); held, they repeat. Typing goes in at the cursor.
- ENTER evaluates. R/S evaluates as a decimal (`1/3` gives 0.333...); on
  an empty line, the last answer. BSP deletes the character before the
  cursor. SHIFT then BSP (CLEAR) clears
  the line; on an empty line it opens CLEAR's menu: CLST clears the stack,
  CLV forgets every variable (each asked first, OK CANCEL). R↓ drops the
  last answer, as a stack's drop.
- SHIFT then ▼ completes the name before the cursor, from the
  variables and functions stored with `:=` and every command Giac has
  (`fac` finds `factor(` and `factorial(`): at once if one fits, else in a
  list over the history, the line still under it. Typing letters narrows
  the list, BSP widens it, ▲ ▼ move, ENTER takes the name, EXIT closes it.
- ▲ on an empty line brings back the last line, SHIFT then ▲ (again) the
  ones before it, to change and evaluate again.
- SHIFT then +/- (MODES): CAS Settings, as the HP Prime's, on three pages
  (tabs PAGE1 PAGE2 INFO). Page 1: Angle Measure,
  Number Format (standard, scientific, engineering) and Digits, Integers
  (decimal, hex, octal, binary), Simplify (none, minimum, maximum), Exact,
  Complex, Use √, Use i (a lone capital I is i then: `56+8I`), Principal,
  Increasing. Page 2: Recursive Evaluation / Replacement / Function,
  Epsilon, Probability, Newton, Math Display. Info: the build and the
  credits (Credits: all of them). For the session: they're back to the
  next time too (the session).
- An operator (+ - × ÷ ^ !) first on an empty line works on the last answer:
  the line shows `ANS*` and Giac gets the answer in its place.
- EXIT clears the line; on an empty line it asks "Quit CAS?" (OK CANCEL) to go back to
  Plus42. Held during an evaluation, it stops it.

## From a computer

The CAS's USB serial port is a command line: open it in a terminal
(`screen /dev/cu.usbmodem*` on a Mac, PuTTY on Windows) and type. Each line
is evaluated as on the keys and goes on the calculator's stack too; lines
evaluated on the keys show up there as well. TAB completes the name being
typed (again: lists them), ← → move the cursor (Home End, Ctrl-A Ctrl-E
the ends), ↑ ↓ bring back earlier lines, BSP and Ctrl-U delete; π and ≠ can be typed as such. `!HELP` says this; `!COST ON` adds
each answer's time and memory. `tools/cas_run.py 'expr' ...` sends lines
from a script.

## Measured (V1 board, Nov 2026)

4.2 MB of flash (of the CAS's 5 MB), 78 KB of fixed RAM (a 32 KB stack for
Giac among it), about 435 KB of heap. Everyday algebra (factor, int, solve,
desolve, limit, series, 100!) takes under 0.2 s and under 15 KB of heap;
`expand((x+y+z+t)^11)` fits, `^12` fills the heap and Giac stops itself with
"Out of memory" (its `stackptr` is set 24 KB below the heap's top), the next
line working again. Not yet: long floats (`evalf(pi,100)`: Giac's libbf to
add), saving the session, a power-down of its own (10 minutes without a key,
back to Plus42, whose Sleep Timer turns it off).

## What's here

- `cas_main.c`: the screen and keys.
- `mathview.c`: answers drawn as math, from the text Giac prints.
- `complete.c`: completing names (▼ on the keys, TAB on the console).
- `console.c`: the USB console's command line.
- `tests/run.sh [DIR]` tests those three on a computer (and draws a gallery
  of answers as math, as PNGs, into DIR).
- `giac_glue/`: what Giac's NumWorks build expects from its interface and
  platform, and the bridge to it.
- `giac_patches/`: three small changes to Giac's source, applied by
  `tools/fetch_giac.sh`.

## Licence

GPL version 3 (`COPYING`), as Giac.
