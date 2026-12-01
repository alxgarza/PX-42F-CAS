# PX-42F-CAS

Giac 2.1.0 (Bernard Parisse's CAS, GPL3) as a program of its own on the **PX-42F**, the RP2350A calculator
whose firmware (Plus42, GPL2 or 3 since Nov 28 2026) is the sibling repo `../PX-42F-Plus` (its CLAUDE.md has the board, the
hardware rules and the firmware). Public: github.com/alxgarza/PX-42F-CAS. The user sells the hardware (kits and
assembled), not the CAS; calculators may ship with it installed, so the GPL3's source obligations apply.

## Licence: the rules that shaped everything

- **Separate from Plus42, for now.** Giac is GPL3; Plus42 was GPL2 only, so the two are separate programs in flash that
  take turns through a restart. Don't share code with the firmware beyond the board files built from `PX_DIR`
  (below); those are the user's own and go into both. On Nov 28 2026 Thomas Okken relicensed Free42 and Plus42 as
  "GPL version 2 or 3" (upstream commit e86dd59, "Dual licensing: GPLv2 and GPLv3", new COPYING files), so linking
  Giac into the firmware is now allowed, the whole under GPL3 -- but only from a Plus42 with the new headers:
  `src/core/` is still the 1.5.2 copy saying version 2 until it's updated. Whether to merge them is the user's call,
  not taken yet.
- **No KhiCAS code, ever** (Giac's NumWorks/Casio interface: `kdisplay.cc`, `kadd.cc`, the editor, the catalog).
  Bernard (Nov 2026): it keeps a few % of the original Eigenmath code and he can't be sure it's GPL2-or-later. So
  the screen, the keys, the math display and the catalog here are written from scratch; Giac's core only.
  `giac_glue/khicas_stubs.cc` stands in for what the core expects from that interface.
- Bernard is happy with this arrangement ("perfectly clean") and offered to relicense Giac to GPL2 if told why GPL3
  won't do; with Thomas's change that's no longer needed.

## Build

- `tools/fetch_giac.sh` once: Giac's `giac_stable.tgz` (stops unless it's 2.1.0, which the patches are for) and
  Parisse's libtommath (`libtommath.tgz`, sha256 pinned: it has `alloc_mp_div`, which Giac's `ifactor.cc` calls
  and the published 0.39 lacks) into `third_party/giac` (not in git), then the patches. Extracted with `tar -m`:
  the archives' 2012 dates made ninja skip recompiling a changed file.
- `cmake -S . -B build -G Ninja`, then `~/.pico-sdk/ninja/v1.13.2/ninja -C build` (not on PATH; same SDK 2.3.0
  and toolchain as the firmware). Output `build/PX-42F-CAS.uf2`, linked at 11 MB (`pico_flash_region.ld`).
- Built from `PX_DIR` (default `../PX-42F-Plus`): `display.c`, `display_draw.c`, `ui.c`, `alphakeys.c`,
  `keyboard.c`, `cpuclock.c`, `fonts/font_8x12_data.c`, `fonts/font_6x8_data.c`, `cas.h`, `keymap.h`,
  `boards/px42f.h`. A change there must still build here (the firmware's CLAUDE.md says so too).
  `display.c`'s `PX_CAS_PROGRAM` keeps the screen in this program's RAM.
- Flashing: building the firmware doesn't build or load this. The firmware's `tools/flash.sh` (`/flash` there)
  loads this UF2 first, then the firmware (whose load restarts the calculator). By hand: `picotool load
  build/PX-42F-CAS.uf2`, then the firmware with `-x`. Only when the user asks; a reflash is a Memory Clear of
  Plus42.
- Flash (the firmware's `flash_layout.h`): firmware 0-4 MB, drive 4-11 MB, this 11-16 MB (5 MB; 4.24 MB used).

## How it runs

- The firmware's CAS icon (or `!CAS` on its console) saves Plus42's memory as OFF does, leaves
  `CAS_HANDOFF_TO_CAS` in retained RAM (`cas.h`) and restarts; the firmware's `main()` jumps here first thing.
  Power (as the PX's, Nov 2026): `cpuclock_init()` first in `main()`, core 0's loop through
  `cpuclock_core0_before_sleep()`; waiting (`wait_a_moment()`) on battery is the slow clock and `keyboard_wait_any()`
  (a key going down, or 1 s), on USB 10 ms polls at full speed (the console), and while a key is held 10 ms polls (the
  wait only sees keys going down; arrows repeat); a key sets full speed for the work. The Sleep Timer's minutes come
  from the PX (`CAS_SLEEP_MINUTES`, written by `cas_start()`); when they run out with no key, not on USB, or the battery
  is empty (checked every 10 s), `leave()` writes `CAS_HANDOFF_OFF`: the PX powers down through its own OFF (splash,
  alarms, clock chip) and sets `CAS_RESUME`, so ON restarts into the CAS. Unverified on the hardware, the current above all.
  Leaving: OK in the quit dialog (SHIFT then EXIT, the user's choice: a plain EXIT, pressed to clear the line, never
  leaves; it clears the line, then goes back to the first menu), or the Sleep Timer (no question: turned off, see Power),
  writes `CAS_HANDOFF_FROM_CAS` and restarts (`leave()`); the firmware takes it as ON from OFF. No power-down of
  its own yet: the firmware's Sleep Timer turns it off after.
- Core 1: everything (screen, keys, Giac) with a 32 KB stack (`core1_stack`; Giac recurses, 9 KB seen). Core 0:
  the USB console, where a typed line is evaluated as on the keys and printed with its cost (`[ms; heap]`).
- The stack (Nov 29 2026): `size(string(product(k,k,1,10000)))` froze the calculator dead, USB too, only RESET
  out. Giac printed a big integer into a buffer on the stack (`char s[l]`, l its digits: `string()` lifts the
  10000-digit display limit to 1000000), 35662 bytes on 32 KB, over what's below `core1_stack` in RAM: the
  session's buffers, then TinyUSB's `_cdcd_itf`. Measured with `!STATUS`'s "Giac's stack" (the stack filled with
  `STACK_FILL` before core 1 starts): 5000 terms 18.9 KB, 7000 26.5 KB; now 6.2 KB for both, the buffers on the
  heap (`gen.cc.patch`). And a guard: core 1's MSPLIM 512 bytes above the stack's bottom, so any overflow faults
  before writing outside it; `isr_hardfault` (cas_main.c, either core) lifts the limit, leaves `FAULT_STACK` /
  `FAULT_OTHER` in the watchdog's scratch[2] and restarts into the CAS, which says "Restarted: stack ran out" (or
  "after a crash"). No save there (nothing is trusted in a fault): the session as last saved. Tried with a
  deliberate recursion: restarted, USB back by itself. While the start stores definition i again, scratch[2]
  is `FAULT_LOADING | i` (a fault or memory restart leaves it): the next start skips that one, saves at once
  without it and says "Restarted: D not restored". A saved 500-decimal list that ran the start out of memory
  restarted it every 2 s, USB coming and going, until BOOTSEL (Nov 30 2026).
- Heap: all RAM the program doesn't use, 382 KB (`__end__` to `__HeapLimit`). Memory (`giac_bridge.cpp`, "memory";
  Nov 28-29 2026, each step measured on the calculator):
  - Giac's own `stackptr` check (an object above it = out of memory) is off (`SIZE_MAX`). It was wrong both ways:
    after a big evaluation grew the heap, its top was handed out again to small objects and ordinary lines failed
    ("User interrupt or Out of memory": `factor(x^20-1)` with 18 KB in use) or hung; and a malloc failing below it
    (the heap in pieces) gave Giac NULL, unchecked: a hang (the SDK's `operator new` is plain malloc,
    `PICO_MALLOC_PANIC=0`). E.g. a 32776-byte list block with 84 KB free in pieces.
  - Instead Giac's allocations (`operator new`: the SDK's left out by `PICO_CXX_DISABLE_ALLOCATION_OVERRIDES`;
    libtommath's `XMALLOC`/`XREALLOC`/`XCALLOC`/`XFREE`, CMakeLists.txt `TOMMATH_HEAP`) go through
    `giac_bridge_alloc()` & co, counted (`malloc_usable_size`). Stop (`ctrl_c`, as stackptr did): an object in the
    top 8 KB while over half the heap is in use. Giac often finishes anyway (`expand((x+y+z+t)^11)`: "Stopped in
    in_eval", then 364, correct: Giac's answer is never replaced). A failed malloc gives up a 12 KB reserve, stops
    Giac and retries; still failing, `giac_bridge_out_of_memory()` (cas_main.c) saves the session without asking
    Giac (definitions from `held.c`, `held_line()`, kept current after each line; packed into the framebuffer when no
    heap is left) marked `restarted`, and restarts into the CAS (CAS_HANDOFF_TO_CAS); the line then says
    "Restarted: memory ran out" until a key. Seen: `^12` (Giac's loops look at the stop late: 40 KB more after it),
    the 8th stored 4096-item list. Held definitions are values up to 4 KB printed (`HOLD_MAX`, held.c, which
    `tests/test_held.c` runs with a stand-in for Giac's variables; a `purge(...)` or `rm_all_vars()` lets go of
    what it removed: a purged x came back after such a save until Nov 30 2026: they sit on the heap), so a
    bigger one isn't in a save made as memory runs out: its name is (`unheld[]`,
    16 at most), and the start says "Memory ran out; not kept: M" (it said only "Restarted: memory ran out", and
    the value was gone).
  - Saved values (Nov 30 2026): `giac_bridge_value()` returns the whole print, malloc'd (it was cut at
    `ANSWER_MAX` and a longer value was silently not saved: a 1000-item list lost). One longer than a slot,
    with an integer over 10000 digits (printed `Integer_too_large_for_display`, which was saved as the value),
    with no memory to copy it, or if the definitions don't all fit (`session_pack()` leaves out the largest
    first, before any stack entry), is named in a `K` record and the next start says "Not kept: L". So is a name `complete.c` forgot: it keeps
    the last 128 stored (`VARS_MAX`, `SESSION_DEFS_MAX`; 32 until then, and the 33rd's oldest went unsaid).
    Tried: 2000 integers (10 KB) and 500 decimals (9 KB) back whole, 2600 decimals (62 KB) and 2^40000 named.
  - Why not a reserve big enough for a 32 KB list block: `^11` needs ~370 KB of the 382; a 33 KB reserve left it
    no room. The cost line's "most" is the peak in use during that line.
- ANS's digits: the answer shown has Digits' digits, and ANS was that text (Nov 30 2026: `evalf(pi)` then `ANS-pi` gave
  2.1e-13, `sqrt(2.0)` then `ANS^2-2` -8.8e-12). Now an answer holding a decimal (`has_double()` on Giac's value) is
  printed a second time exactly (17 digits, as the session's values), taken with `giac_bridge_take_exact()`
  into the entry's `exact`, which ANS uses (`giac_text()`); kept in the session (an `X` record after the `O`; older
  builds skip it). SHIFT ENTER copies the answer as shown.
- Long answers: `giac_bridge_eval()` cuts one that doesn't fit (`ANSWER_MAX`, 4096) and ends it in "..."
  (`2000!` cut is still a number, a wrong one); the whole one is the entry's `exact` then, up to 16 KB
  (`EXACT_MAX`, giac_bridge.cpp: read back, Giac needs ~10 times the text; 32 KB ran out), so ANS works on a 2000-item list (until Nov 30 2026 `exact` stopped at 4096 and a
  cut ANS was refused). Only the newest entry keeps an `exact` over `ANSWER_MAX` (`history_add()` frees every
  other one: 32 wouldn't fit the heap, and R↓/X<>Y move the newest up, which kept each rolled-away one); `evaluate_from()` mallocs the line Giac gets to fit it. Past 16 KB, or an older entry's,
  `line_to_giac()` refuses the cut ANS ("Error: ANS is too long to use"); plotting skips cut answers. A save as
  memory runs out leaves out `exact` texts over `ANSWER_MAX` (it may have only the framebuffer's 4 KB: one pushed
  the whole stack out).
- Stopping: Giac's `control_c()` calls `back_key_pressed()` (KHICAS defined), which reads EXIT
  (`giac_glue/platform_stubs.c`). A held EXIT only counts once it's been up since the evaluation began
  (`exit_armed`, reset by `back_key_reset()` from `giac_bridge_eval()`), and after an evaluation the main loop
  waits for EXIT to be let go (`held = true` in `evaluate()`): without both, the EXIT that stopped one line stopped
  the next or quit the CAS.

## Giac's changes (`giac_patches/`, applied by fetch_giac.sh)

- `ifactor.cc`: Pollard rho's inner loop checks `control_c()` every 256 rounds. It never looked at the keys:
  `ifactor(100!+1)` froze the calculator for minutes with EXIT held (now stops in ~80 s worst case, tried).
- `global.cc`: `kdisplay.h`'s printf takes one argument.
- `prog.cc`: `SHA256_CTX`/`BYTE` without GMP.
- `input_lexer.cc`: the line read from a `std::string`, as Giac's other builds, not NumWorks' 4 KB stack buffer:
  a longer line (a saved 800-item list) became the name `Parse_string_too_large`.
- `gmp_replacements.h`: `mpz_get_str` and `mpz_sizeinbase` call `px_mp_toradix`/`px_mp_radix_size`
  (`giac_glue/bigprint.c`, `tests/test_bigprint.c`): base 10 by 10^8 chunks, the size from the bits (exact or one
  more, as GMP's), EXIT looked at every 8 divisions (`px_exit_pressed()`, giac_bridge.cpp: Giac's `control_c()`,
  only `kbd_interrupted` counts). libtommath's divided by 10 a digit, twice (counting first), with no key check:
  3000! printed in 9.8 s, now 0.74 s; `string()` of 10000! 148 s, now 12.7 s. Every 256 divisions was too rare
  (1.5 s apart on 60206 digits: a second's EXIT fell between). Tried on the calculator: EXIT stops
  `size(string(2^200000))` (26 s otherwise).
- `gen.cc`: `print_ZINT` and its hex, octal and binary sisters take their digits' buffer from the heap, not the
  stack (a 10000! printed by `string()` overflowed Giac's 32 KB stack: see "The stack").
- `gen.cc`: `print_DOUBLE_` asks `px_print_double()` (giac_bridge.cpp) first. KhiCAS's `sprint_double` always keeps
  9 digits in its own form: Digits and Number Format did nothing (tried, Nov 30 2026). So a decimal is printed by
  `px_format_double()` (bigprint.c, `tests/test_bigprint.c`): Digits significant digits, Standard (fixed when the
  exponent is -5 to Digits-1, as %g) / Scientific / Engineering, trailing zeros dropped, rounded half to even
  exactly (M 2^K 10^k divided in libtommath integers: scaling by a double 10^k got the 14th digit wrong near a
  half), matching the Mac's printf on 20000 random values. No printf: its `%g` gave garbage here (pi read back as
  8.6e97). While a value is saved, with 17 digits (Scientific), which read back the same double: 412 random
  ones saved, read back and written again the same on the calculator. It was `evalf(M/2^K)`: a tree of big
  integers each when read back (~700 bytes: a 500-item list ran the start out of memory), the largest double
  `inf`. The console's `!EXACT expr` prints an answer so.
- Giac's decimals have a 45-bit mantissa here (~13.5 digits): without `DOUBLEVAL` (gen.h) a `gen` is 8 bytes
  and a double's low 8 bits are its type. `evalf(pi)` is 3.1415926535897825, `1.0/10` 9.9999999999999645e-2
  (`!EXACT`, Nov 30 2026). `DOUBLEVAL` would make every `gen` 12 bytes; tried (Nov 30 2026), it doesn't build
  here: on a 32-bit CPU it changes the built-in constants' layout (`define_alias_gen`, gen.h) and drops
  `STATIC_BUILTIN_LEXER_FUNCTIONS` (first.h), which Giac's `KHICAS && DEVICE` code, `static_lexer.h` and
  `giac_bridge_name()` assume; gen.cc's KHICAS `stackptr` casts fail too. A port of Giac's data layout, untried
  anywhere, not a switch: left. Giac's `==` and `-` on decimals round
  differences under `epsilon` to 0: no use for checking bits.
- Not a patch: `giac_bridge_init()` raises `FACTORIAL_SIZE_LIMIT` from the KhiCAS builds' 254 (global.cc; 255! was
  `oo`) to 10000 (Nov 30 2026: 10000! 4 s, 15 KB; 20000! 15.5 s; it was 3000 while printing 3000! took 9.8 s). Over
  it `factorial()` gives "Error: over 10000!", `comb`/`perm` "Error: over 20000 digits" (`gen.cc.patch`: `oo` and
  `undef` were answers, on the stack).
  The same block's `LIST_SIZE_LIMIT` (1000: `seq` past it "Invalid dimension") is raised to 4096 (a list's
  block is up to 8 x it: 32 KB), on top of the memory handling below.
- Known, not patched: `maxiter` in ifactor overflows an int for 150+ digit numbers (INT_MAX on ARM). Both
  reported to Bernard in a draft the user may send.

## The program (`cas_main.c`)

- Screen: history from the bottom up (input left, answer right, as math or wrapped text), a rule, the line (its
  mode mark first: `#>`, `A>`, `a>`, `^` when SHIFT), the top row's tabs drawn as the PX's (`draw_tabs()`).
- F6 is BACK on every screen of the CAS's (`cas_ui.leave`, the graph's tabs too), never EXIT: the user's choice.
- Keys, by the user's choices (Nov 2026): what's printed on the keys where Giac has it (`key_text()`). The top row
  is one cycle of menus (`menus[]`), each ending in MORE on the XEQ key: next, SHIFT then MORE back (in ALPHA,
  where SHIFT is the menu's, only next), EXIT on an empty line back to the first. The first is the printed top
  row (Σ+ `sum(`, 1/x, √x, LOG, LN), with SHIFT what's printed above it (`menu_printed_shift`: ANS on Σ-, the user's choice, y^x x² 10^x
  e^x); then three of things no key has printed (x ( ) ^ i / , [ ] ; := / = ≠ < > !; ≠ is the font's code 12, `NE`, given to Giac as `!=`); then two of commands.
  STO types `=` (equations need it). R/S evaluates as a decimal (`evalf(...)` around the line; an empty line: `ANS`), in ALPHA too. CHS changes the line's sign (`line_negated()`, line.c: `-` in front, or `-(...)` when a top-level + - = < > , would bind looser; the same undone). With Use i a lone `I` is given to Giac as `i` (`line_to_giac()`; after a number too, `8I`, not after a name, `x2I`: Giac reads `8i` as `8*i`, but `I` is a variable, and ALPHA starts in capitals). SHIFT X<>Y (LASTx) types `ANS` (as SHIFT Σ+), SHIFT + the catalog, SHIFT MODES the
  settings form (`settings()`, the HP Prime's CAS Settings in its order, the user's choice: each a Giac context setting
  through `giac_bridge_set_modes()` -- angle_mode, scientific_format (no Fixed in Giac), decimal_digits, integer_format,
  autosimplify (applied with `add_autosimplify()` in the bridge, only when not None: before, nothing was), approx_mode,
  complex_mode (Complex: complex results, as the HP Prime's box; until Nov 30 2026 it was complex_variables, which
  changed nothing seen, and Use i was complex_mode -- swapped, the user's choice), withsqrt, Use i (not Giac's: a lone
  capital I typed is i, `line_to_giac()`), all_trig_sol (Principal), increasing_power, eval_level
  (Recursive Evaluation: 25 by default, the session's key `eval_level` -- this build starts at 1, and `rec_eval`, the
  old key, held that 1 nobody chose), prog_eval_level_val, epsilon, proba_epsilon, NEWTON_DEFAULT_ITERATION
  (Recursive Function, MAX_RECURSION_LEVEL, is off the form: only Giac's debugger reads it, `rf(80)` ran at 9).
  Each setting tried on the calculator, Nov 30 2026: Exact off gave decimals only for numeric commands and Recursive
  Evaluation did nothing, because the bridge evaluated with `eval(g, 1)`; now as Giac's own front end
  (`protecteval()`): `evalf` when not Exact, at eval_level (`evaluate()`; saved values written and read back exact
  at level 1: `giac_bridge_value()`, `giac_bridge_restore()`); Math Display, Axis Numbers (`graph_axis_mini`, kept in the session as `axis_mini`); three pages
  on tabs PAGE1 PAGE2 INFO, F1-F3 -- `ui_form()` shows at most 16 rows, `FORM_MAX`, so one long form lost its last
  rows; the words are in ui.c's tab list and the guidelines; INFO's rows read the build and credits, its Credits row
  a page of them; the session's only), SHIFT ENTER cycles # → a → A (lower case first: Giac's names are; `alpha_key()`, the PX's ALPHA; entering it
  shows the symbols menu, `menu_before_alpha` comes back after; SHIFT then the top row types its tabs). CHS is N in
  ALPHA (only out of it the sign). Keys printed with something Giac hasn't type nothing.
- A stack, as the user asked (the HP-42S's, X at the bottom = the history's last entry = ANS): R↓ rolls it down (X to the
  top), X<>Y swaps X and Y, BSP on an empty line drops X (`drop()`, as the HP 48), SHIFT R↓ is π (printed there);
  with text, BSP edits the line; SHIFT BSP (CLEAR) empties it, and on an empty line opens `clear_menu` (tabs CLST CLV BACK; CLST the stack, CLV `rm_all_vars()`: after `x:=5`, solve can't solve for x; each a dialog first); + - × ÷ ^ ! first on an empty line type
  `ANS` and the operator, and `line_to_giac()` (line.c) puts the last answer there in parentheses when it's evaluated (a recalled line uses the answer before it then). The quit dialog says "Quit CAS?".
  A line with no answer (Giac's error, a `_STRNG` of subtype -1: `giac_bridge_failed()`; a syntax error, which
  Giac only says on the console and evaluates as `undef`: `first_error_line(ctx)` after parsing, "Error: syntax
  error at )"; or stopped by EXIT)
  doesn't go on the stack, as on the HP 48: the line stays, its message (from "Error: ") on it until a key
  (`line_error()`). An error was an entry, and ANS its text (Nov 30 2026: `tan(1)+ans` gave
  `tan(1)Gen [int] Error: Bad Argument Type`).
- Decimals get their 0 back (`line_leading_zeros()` on each answer: Giac prints `.333333333`), as the user asked.
- The line has a cursor (`cursor`, the user's design, Nov 2026): `type()` inserts there, `delete_before()` is BSP,
  `clear_line()` empties it; ▲ ▼ move it, wrapping end to end (the user wanted the wrap: the way to the ends); held
  arrows repeat (`next_key()`: 0.4 s then every 80 ms, only when what they did set `repeat_arrow`; `swallow_key()`
  where a key must be let go first); `draw()` scrolls the line to keep the cursor's cell on screen and underlines it.
  ▲ on an empty line browses the stack (`browse_stack()`, the user's design): the picked entry dithered over its
  white, solid at its edges (`dither()`, through `display_fb.h`, after it's drawn: glyphs paint their whole cell),
  the history scrolled to show it (`browse_skip()`); ▲ ▼ stop at the ends; ENTER copies its line, SHIFT ENTER its
  answer (what LASTx did), BSP drops it, SHIFT ▼ `ui_view_leave()` of its answer; the line shows "Stack n of N", the
  tab row a hint. It replaced recalling earlier lines with ▲ / SHIFT ▲: the stack is those lines, with answers.
- Completion (`complete.c`, `tests/test_complete.c`): SHIFT then ▼ completes the name before the cursor
  (`complete_name_start()`, the console's TAB too), case not counted, from the names stored this session (`complete_note_line()`, `complete_stored()`: every `x:=`,
  `f(x):=`, `[a,b]:=`, `L[2]:=`, `=> x` in a line, not in quotes; until Nov 30 2026 only a line starting `name:=`, and
  `a:=1;b:=2` or `5=>x` stored names that weren't saved; these names are what the session saves; Giac's `VARS()`
  lists nothing in this build) then Giac's own sorted command table (`giac_bridge_name()`, `builtin_lexer_functions`,
  in flash; operators, capitalized inert forms, aliases (a name kept only when it's its function's own) and Giac's French
  names skipped -- those are functions of their own, nothing marks them, so `french[]` in the bridge lists 81 by hand
  from `static_lexer.h`: check it after a Giac update); one at once, several in the picker (`complete_name()`, 300 at most): drawn over the history by `draw()` while
  `pick.on`, the line under it; letters (every lettered key, `alpha_key()`, whatever the mode) narrow it, BSP widens
  it, ENTER takes, EXIT keeps what's typed. No tabs while it's up, a hint line instead ("ENTER:select ↑↓:move ←:del EXIT:cancel", the user's words, its parts
  spread evenly across the row): the top row types a-f
  there (a USE tab on F1 typed "a", the user found). Before the cursor, plain ▼ completed only right after a letter (after taking `sign(` and ← its `(`, it went to the history).
- The status bar (`draw_status()`, 12 px, as the PX's): angle, EXACT/DECIMAL, SCI/ENG, CPLX at the left; the keys' mode
  [#] [a] [A] (moved there from before the line, the user's choice), SHIFT's ↵ and the battery (`battery.c`,
  `icons.c` from PX_DIR; `speaker_last_tone_us()` stubbed: no sounds) at the right. The history and the picker start
  under it (`HIST_TOP`).
- The session (`session.c` packs it, `tests/test_session.c`; `session_store.c` the flash slots and the definitions
  kept; `session_save()`/`session_load()` in cas_main.c build it from the stack and apply it): the settings by
  name, the definitions and the stack. Definitions are saved as values, not the lines typed (`saved_definitions()` in session_store.c:
  for each name complete.c remembers, `giac_bridge_value()`: `eval(name,1)`, decimals exact (`gen.cc.patch`; answers otherwise show 9 digits), made `name:=value` / `f(x):=body` by
  `session_definition()`; run again at the start, since Giac's state can't be saved; CLV forgets the names). Replaying
  the lines gave wrong values (a:=1, b:=a+1, a:=5 came back with b 6) and re-ran a stopped one at every start. Two 64 KB slots in the CAS's flash's last 128 KB
  (`FLASH_CAS_SESSION_OFFSET`, flash_layout.h; the linker region is 4992 KB so the program can't grow into it), written
  in turn with a sequence number and a CRC over header and payload: a power cut mid-save keeps the other. Saved only
  in `leave()` (no wear levelling), through `flash_safe_execute()` (core 0 is `flash_safe_execute_core_init()`'s
  victim); the oldest stack entries left out if a slot (or the RAM to pack it) is short. A crash loses what changed
  since the last leave. Unverified on the hardware.
- Graphs (`graph/`, Nov 2026): PX-Graph's (`../PX-Graph`, the user's, moved under GPL3 here by their choice) `expr.c`,
  `calc.c` and their tests unchanged, and `graph.c`, its graph screen taken from its `app.c` by script (keep it close,
  so fixes come over) with: `feval()` (expr.c when `graph_expr_text()` reads Giac's print -- Giac's log is ln, expr.c's
  log10; a number's e exponent is E -- else Giac a point at a time, `giac_bridge_fn_set()/_at()`; grads always Giac), no
  file, STO putting the traced point, area or slope on the stack and going back, y fitted on opening. It draws through
  `px->*`: cas_main.c's stand-in `px_api_t` (`cas_px`: the display, `px_draw.c` from PX_DIR for lines and circles,
  `api_key()` the app API's press/release events from `keyboard_held()`). PLOT is SHIFT R/S (the line, evaluated
  first, or X; a list's items each a curve, 4 at most); in the stack browser + marks entries and SHIFT R/S graphs the
  marked ones; `plot(f[, x=a..b])` typed on the keys is graphed (`plot_command()`; on the console it's Giac's).
  Unverified on the hardware: Giac's speed a point, the screen through the stand-in.
- π: typed and shown as the font's code 7, given to Giac as `pi` with `*` where it touches a name, number, π or
  parenthesis (`line_to_giac()`). Font codes are the HP-42S's: 0 ÷, 1 ×, 2 √, 3 ∫, 5 Σ, 7 π, 94 `^` shown as ↑.
  (A √x tab once used 3 and showed ∫.)
- The PX's standard screens (`ui.c`) through `cas_ui`, a `ui_port_t` (`port_key()` maps the matrix to places,
  matrix row 7 = `PX_KEY(col,5)`; the large font isn't linked, so everything but MINI is 8x12): the catalog's
  lists and the quit dialog (`ui_dialog`, OK CANCEL).
- `catalog.c`: SHIFT then +, 8 topics, 68 commands, each shown as an example; USE/ENTER types the name and `(`.
  `tools/catalog_check.py` sends every example to the CAS on the calculator and flags errors, `undef`, echoed
  (unknown) answers, rows over 29 characters: run it after changing the list (all 68 known, Nov 2026).
- `mathview.c`: Giac's printed answer parsed (sum/term/power/call/list grammar; `list[`, `matrix[`, `set[`,
  `order_size`, `pi`, `sqrt`, `abs`, `exp`) and laid out as boxes: fractions, powers, roots, matrices; anything it
  can't parse or that doesn't fit falls back to text. `tests/run.sh [DIR]` (Mac, ASan/UBSan, the firmware's
  `tools/menu_shots/stub/` for SDK headers) checks exact sizes and fallbacks and draws a PNG gallery into DIR.
  It also runs `test_complete`, `test_console`, `test_held` and the rest: run it after touching any of them. Giac's real output forms: `list[...]`, `matrix[...]`, `x^6*order_size(x)`,
  `3,1` (a bare sequence: text).

## Testing on the device

- The USB console is a command line for a terminal (`console.c`, `tests/test_console.c` feeds it keys on the Mac):
  echo, a cursor (← → Home End Ctrl-A Ctrl-E; typing and BSP at it, the line redrawn and the terminal's cursor put
  back with ESC [ n D), Ctrl-U, ↑ ↓ its own 16 lines, TAB completion (complete.h: as far as the names agree, again the list),
  π and ≠ in and out as UTF-8, `!HELP`, `!COST ON|OFF` (the cost line), `!EXACT expr` (decimals with 17 digits, no
  cost line; other `!x` is Giac's `not(x)`), a banner when a
  terminal opens it (`stdio_usb_connected()`). Lines evaluated on the keys are shown there too, the line being typed
  drawn again after. `cas_run.py`'s `start()` skips the banner and sends `!COST ON`; `ask()` waits for the cost line
  and the prompt.
- Screenshots from the device (the PNG's base64: `console_screenshot()`, console.c, tested): the console's `!SCREENSHOT` (the PX's format: its `tools/screenshot.py` reads it) and
  `!KEYS k1 k2 ...` (key names, `NAME*n` n times, `SHOT` a screenshot where it falls: the keys are queued for whatever
  reads keys next, the graph and the lists too; a console line is 400 characters, the queue 256 keys). While a
  screen of the CAS's own has the keys (`port_key()`, `wait_key()`, `api_key()`: lists, forms, dialogs, the stack
  browser, the picker, the graph), `console_poll_busy()` answers `!KEYS`, `!SCREENSHOT`, `!STATUS` and says
  "Busy: a screen is open..." to any other line (`cas_run.py` stops there): until Nov 30 2026 nothing read the
  console there, and a line waited unanswered. `tools/cas_shots.py SCRIPT OUTDIR [--site]` runs a script of `EVAL expr` /
  `KEYS ... SHOT:name ...` steps and saves each PNG (`--site`: the website's 3x LCD style). The website's CAS pictures
  were taken so (paxerlabs.com/px42f, the `#cas` section, `img/screens/cas-*.png`, `cas.gif` on its card); a restart
  without leaving the CAS drops what the shots added to the stack.
- The website: `../release/publish_downloads.py` uploads the CAS's `.uf2` with the firmware (`CAS` there); its manual
  is uploaded by hand as `cas_manual.html` (scp to newgiga, the firmware's CLAUDE.md and memory say where).
- `tools/cas_run.py 'expr' ...` (or `-f file`) evaluates over the USB console; start the CAS first
  (`tools/console.py '!CAS'` from the firmware repo). With the CAS up, the firmware's `!` commands don't exist:
  `!STATUS` comes back as Giac's `not(STATUS)`.
- The user tests the keys and screen on the hardware and reports back. Verified (Nov 2026): math display,
  `ifactor(2^64+1)`, EXIT stopping a long factoring with the next line working; the user has since used the key
  layout, menus, R/S, ANS, the settings form and the completion picker, reporting what to change (those changes made).
  Not yet reported: the status bar, the session kept across starts, the cursor and repeating arrows, the three settings pages, the console's cursor on a real terminal.
- Not done: long floats (`evalf(pi,100)` needs Giac's libbf).

## Style

As the firmware's: C11, 4-space indent, comments that say why (measured numbers, past failures). No new
dependencies. Commit and push only when the user asks; flash only when asked.
