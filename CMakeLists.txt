# PX-42F-CAS: Giac (GPL3, Bernard Parisse) on the PX-42F calculator. A
# program of its own at 11 MB in flash (the PX firmware's flash_layout.h),
# not linked with the PX firmware (Plus42 is GPL2 only): the two take
# turns through a restart (cas.h in the PX firmware). It compiles the PX's
# board code (screen, keyboard) from the PX-42F-Plus repo, next to this one.
cmake_minimum_required(VERSION 3.13)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.0)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.0)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================

# The PX firmware's repo: the board, its code and the handoff (cas.h).
set(PX_DIR ${CMAKE_CURRENT_LIST_DIR}/../PX-42F-Plus CACHE PATH "The PX-42F-Plus repo")
if (NOT EXISTS ${PX_DIR}/cas.h)
    message(FATAL_ERROR "The PX-42F-Plus repo isn't at ${PX_DIR} (set PX_DIR).")
endif()
set(PICO_BOARD_HEADER_DIRS ${PX_DIR}/boards)
set(PICO_BOARD px42f CACHE STRING "Board type")

include(pico_sdk_import.cmake)
project(PX-42F-CAS C CXX ASM)
pico_sdk_init()

# Giac's source isn't in git: tools/fetch_giac.sh puts it in third_party/giac.
set(GIAC_DIR ${CMAKE_CURRENT_LIST_DIR}/third_party/giac)
if (NOT EXISTS ${GIAC_DIR}/src/gen.cc)
    message(FATAL_ERROR "Giac isn't fetched: run tools/fetch_giac.sh.")
endif()

# Giac's core with the NumWorks N0110 build's switches (its
# Makefile.numworks.n0110), libtommath for big numbers; not KhiCAS's
# interface (kdisplay.cc, kadd.cc): cas_main.c is this one's.
# libtommath's digits through the bridge's allocator, as Giac's new
# (giac_bridge.cpp: memory running out stops Giac instead of a NULL).
set(TOMMATH_HEAP XMALLOC=giac_bridge_alloc XREALLOC=giac_bridge_realloc XCALLOC=giac_bridge_calloc
        XFREE=giac_bridge_free)
set(GIAC_DEFS DEVICE NUMWORKS HAVE_CONFIG_H IN_GIAC TIMEOUT NO_STDEXCEPT GIAC_BINARY_ARCHIVE
        NO_UNARY_FUNCTION_COMPOSE NO_TEMPLATE_MULTGCD GIAC_NO_OPTIMIZATIONS STATIC_BUILTIN_LEXER_FUNCTIONS
        ${TOMMATH_HEAP})
set(GIAC_CORE sym2poly gausspol threaded maple ti89 mathml moyal misc permu desolve input_parser symbolic
        index modpoly modfactor ezgcd derive solve intg intgab risch lin series subst vecteur sparse csturm
        tex global ifactor alg_ext gauss isom help plot plot3d rpn prog pari cocoa unary usual identificateur
        gen input_lexer tinymt32 first quater)
list(TRANSFORM GIAC_CORE PREPEND ${GIAC_DIR}/src/)
list(TRANSFORM GIAC_CORE APPEND .cc)
set(GIAC_INCLUDES ${GIAC_DIR}/src ${CMAKE_CURRENT_LIST_DIR}/giac_glue ${GIAC_DIR}/libtommath-0.39)
# Size over speed (4 MB of code in the CAS's 5 MB), no exceptions; its
# warnings are its own.
set(GIAC_OPTIONS -Os -w -fno-strict-aliasing -ffunction-sections -fdata-sections
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-threadsafe-statics>)

add_library(cas_giac STATIC ${GIAC_CORE} ${GIAC_DIR}/src/sha256.c)
target_include_directories(cas_giac PRIVATE ${GIAC_INCLUDES})
target_compile_definitions(cas_giac PRIVATE ${GIAC_DEFS})
target_compile_options(cas_giac PRIVATE ${GIAC_OPTIONS})

file(GLOB TOMMATH_SRCS ${GIAC_DIR}/libtommath-0.39/bn*.c)
add_library(cas_tommath STATIC ${TOMMATH_SRCS})
target_include_directories(cas_tommath PRIVATE ${GIAC_DIR}/libtommath-0.39)
target_compile_options(cas_tommath PRIVATE -Os -w -ffunction-sections -fdata-sections)
target_compile_definitions(cas_tommath PRIVATE ${TOMMATH_HEAP})

add_executable(PX-42F-CAS
        cas_main.c
        catalog.c
        mathview.c
        giac_glue/giac_bridge.cpp
        giac_glue/khicas_stubs.cc
        giac_glue/platform_stubs.c
        giac_glue/bigprint.c
        complete.c
        line.c
        session.c
        session_store.c
        held.c
        graph/graph.c
        graph/expr.c
        graph/calc.c
        ${PX_DIR}/px_draw.c
        ${PX_DIR}/pngwrite.c
        ${PX_DIR}/battery.c
        ${PX_DIR}/icons.c
        console.c
        ${PX_DIR}/display.c
        ${PX_DIR}/display_draw.c
        ${PX_DIR}/ui.c
        ${PX_DIR}/alphakeys.c
        ${PX_DIR}/keyboard.c
        ${PX_DIR}/cpuclock.c
        ${PX_DIR}/fonts/font_8x12_data.c
        ${PX_DIR}/fonts/font_6x8_data.c
)
# Its own tusb_config.h (the console alone) before the PX's in its repo root.
target_include_directories(PX-42F-CAS BEFORE PRIVATE ${CMAKE_CURRENT_LIST_DIR})
target_include_directories(PX-42F-CAS PRIVATE ${CMAKE_CURRENT_LIST_DIR}/graph ${PX_DIR} ${PX_DIR}/fonts ${GIAC_INCLUDES})
target_compile_definitions(PX-42F-CAS PRIVATE PX_CAS_PROGRAM=1 PICO_MALLOC_PANIC=0
        PICO_CXX_DISABLE_ALLOCATION_OVERRIDES=1) # operator new is giac_bridge.cpp's
set_source_files_properties(giac_glue/giac_bridge.cpp giac_glue/khicas_stubs.cc PROPERTIES
        COMPILE_DEFINITIONS "${GIAC_DEFS}" COMPILE_OPTIONS "-fno-exceptions;-fno-threadsafe-statics")
target_link_libraries(PX-42F-CAS cas_giac cas_tommath pico_stdlib pico_multicore pico_flash hardware_flash hardware_adc hardware_spi hardware_watchdog)
target_link_options(PX-42F-CAS PRIVATE -Wl,--gc-sections -Wl,--print-memory-usage)

# Its flash is 11 MB to the end, not from 0.
pico_add_linker_script_override_path(PX-42F-CAS ${CMAKE_CURRENT_LIST_DIR} FILES pico_flash_region.ld)

pico_set_program_name(PX-42F-CAS "PX-42F-CAS")
pico_enable_stdio_usb(PX-42F-CAS 1) # the console: testing, and picotool's restart
pico_enable_stdio_uart(PX-42F-CAS 0)

# Its UF2 from the plain binary, placed at 11 MB: the SDK's (from the ELF)
# takes an image whose entry isn't at the start of flash for one that runs
# from RAM, and refuses the stacks' scratch banks. Not bootable by itself
# (picotool info says so): the PX firmware starts it (cas.h).
pico_add_bin_output(PX-42F-CAS)
pico_add_dis_output(PX-42F-CAS)
add_custom_command(TARGET PX-42F-CAS POST_BUILD
        COMMAND picotool uf2 convert --quiet $<TARGET_FILE_DIR:PX-42F-CAS>/PX-42F-CAS.bin
                $<TARGET_FILE_DIR:PX-42F-CAS>/PX-42F-CAS.uf2 --offset 0x10B00000 --family rp2350-arm-s
        VERBATIM)
