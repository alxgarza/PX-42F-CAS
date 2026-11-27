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

- The top row: FACTR EXPND SOLVE INT DIFF SIMPL (SHIFT: LIMIT SERIE SUM SUBST
  EVALF SQRT).
- Digits and + - x / type themselves. STO `=`, RCL `x`, R↓ `(`, X<>Y `)`,
  CHS `,`, E `^`, R/S `pi`, SIN COS TAN their functions. With SHIFT: `:=`,
  `y`, `[`, `]`, `;`, `i`, the inverse functions.
- SHIFT then ENTER: letters (the keys' printed ones, SHIFT for capitals), and
  back.
- Answers are shown as math: fractions stacked, powers raised, roots,
  |x|, matrices in brackets. One that can't be (an error, a program) or is
  too big for the screen is shown as text.
- ENTER evaluates, BSP deletes (SHIFT: the line), ▲ ▼ bring back earlier lines.
- EXIT clears the line; on an empty line, back to Plus42. Held during an
  evaluation, it stops it.

A line typed on the USB console is evaluated too: `tools/cas_run.py`.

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
  `tests/run.sh [DIR]` tests it on a computer (and draws a gallery of
  answers as PNGs into DIR).
- `giac_glue/`: what Giac's NumWorks build expects from its interface and
  platform, and the bridge to it.
- `giac_patches/`: three small changes to Giac's source, applied by
  `tools/fetch_giac.sh`.

## Licence

GPL version 3 (`COPYING`), as Giac.
