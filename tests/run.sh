#!/bin/bash
# The CAS's tests on this computer (ASan/UBSan): tests/run.sh [PNG_DIR]
# (with a folder, the gallery of answers drawn as math goes there).
# The PX's drawing code compiles here with its menu_shots tool's stand-ins
# for the SDK's headers.
set -euo pipefail
cd "$(dirname "$0")/.."
PX_DIR=${PX_DIR:-../PX-42F-Plus}
mkdir -p build/tests
cc -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I . -I "$PX_DIR" -I "$PX_DIR/fonts" -I "$PX_DIR/tools/menu_shots/stub" \
    tests/test_mathview.c mathview.c "$PX_DIR/display_draw.c" "$PX_DIR/pngwrite.c" \
    "$PX_DIR/fonts/font_8x12_data.c" "$PX_DIR/fonts/font_6x8_data.c" \
    -o build/tests/test_mathview
build/tests/test_mathview "$@"
cc -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I . -I giac_glue tests/test_complete.c complete.c -o build/tests/test_complete
build/tests/test_complete
cc -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I . -I giac_glue -I "$PX_DIR" tests/test_console.c console.c complete.c "$PX_DIR/pngwrite.c" -o build/tests/test_console
build/tests/test_console
cc -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I . -I giac_glue tests/test_session.c session.c -o build/tests/test_session -lm
build/tests/test_session
cc -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I . -I giac_glue tests/test_held.c held.c complete.c session.c -o build/tests/test_held -lm
build/tests/test_held
cc -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I . tests/test_line.c line.c -o build/tests/test_line
build/tests/test_line
# The graphs: PX-Graph's own tests of its evaluator and analysis, and
# Giac's text read by them.
cc -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I graph tests/test_expr.c graph/expr.c -o build/tests/test_expr -lm
build/tests/test_expr
cc -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I graph tests/test_calc.c graph/calc.c graph/expr.c -o build/tests/test_calc -lm
build/tests/test_calc
cc -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I graph -I "$PX_DIR" tests/test_graph_text.c graph/graph.c graph/expr.c graph/calc.c \
    -o build/tests/test_graph_text -lm
build/tests/test_graph_text
# Giac's integers in base 10 (giac_glue/bigprint.c), against libtommath's
# own (third_party: tools/fetch_giac.sh first).
TOMMATH=third_party/giac/libtommath-0.39
cc -std=c11 -O1 -w -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I "$TOMMATH" tests/test_bigprint.c giac_glue/bigprint.c "$TOMMATH"/bn*.c -o build/tests/test_bigprint -lm
build/tests/test_bigprint
