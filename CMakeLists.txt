# Fractal: a CPU-only engine for 5D Chess With Multiverse Time Travel (docs/SPEC.md).
#
# It builds the rules engine copied from Temporal-5D (spec 3.1; PROVENANCE.md, which
# also lists every change made to it since), with its own tests and the gate's engine
# adapter, plus Fractal's own tests of it and the measurement tools in tools/.
#
#   t5d_core         static library: the copied rules engine
#   t5d              shared library: the C API (engine/include/t5d/capi.h)
#   t5d-tests        the copied tests, in their own in-house runner
#   t5d-gate         the differential harness's engine adapter
#   fractal_core     static library: Fractal's own engine code (include/fractal, src/)
#   fractal          the engine: 5DUCI's command loop on standard input and output (src/main.cpp)
#   fractal-tests    Fractal's tests of the copied code and of its own, on the same runner (tests/)
#   fractal-blocktests  tests of the programs' operator new and delete (src/small_blocks.cpp);
#                    fractal-blocktests-checked: the same, with the checks for wrong frees
#   fractal-bench    Phase 0 baseline speeds (docs/MEASUREMENTS.md)
#   fractal-legality where the time of legality goes, and its answers by second routes
#   fractal-relhist  attack-distance and placement histograms over t0database
#   fractal-net      writes the bootstrap and test nets to net files, and inspects a net file
#   fractal-evalcost what an evaluation costs by bucket, and the attack channel's share (NM6)
#   fractal-searchcheck the search held to the rules engine on every t0database turn start
#   fractal-evalshare the evaluation's share of search time at a fixed depth (NN12)
#   fractal-notation every t0database game written as 5DUCI's position and read back
#   fractal-optional what the t0database games play on optional boards, against the candidate set
#
# Configure into build/engine: the harness runs ./build/engine/t5d-gate.
#   cmake -S . -B build/engine -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/engine
#   python tools/run_tests.py --exe build/engine/t5d-tests --inventory tools/inventory/t5d-tests.tsv
#   python tools/run_tests.py --exe build/engine/fractal-tests --tests-dir tests --inventory tools/inventory/fractal-tests.tsv
#
# Nothing here may refer to anything under the harness's directory: the engine's
# build never depends on the test harness or an oracle. Nothing here fetches code,
# and nothing depends on Temporal-5D (NS2).

cmake_minimum_required(VERSION 3.20)

project(fractal
  VERSION 0.1.0
  DESCRIPTION "5D chess engine: alpha-beta over whole turns, scored by an NNUE"
  LANGUAGES CXX)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING
      "Build type: Release, Debug, RelWithDebInfo or MinSizeRel" FORCE)
endif()

option(FRACTAL_WERROR "Treat compiler warnings as errors" OFF)

# Sanitisers (spec 12.1, NM17; 8.4: "CI builds the scalar path with the undefined-behaviour
# sanitiser"). A list of -fsanitize= values - "address;undefined", or "thread" - compiled and
# linked into every target. Empty, the default, adds nothing. The undefined-behaviour checks do
# not recover (-fno-sanitize-recover=all): the first report ends the program. AddressSanitizer
# ends at its first report already; ThreadSanitizer's reports are made fatal at run time, by
# halt_on_error=1 in TSAN_OPTIONS (the CI jobs set every runtime option, .github/workflows/ci.yml).
# Frame pointers are kept, for the stacks the reports print; a RelWithDebInfo build adds the
# file and line to each frame. MinGW has no sanitiser runtime: there the undefined-behaviour
# checks alone run, each as a trap, with
#   -DFRACTAL_SANITIZE=undefined -DCMAKE_CXX_FLAGS=-fsanitize-undefined-trap-on-error
# In such a build the sweeps of tests/test_search_quiescence.cpp, tests/test_search_heuristics.cpp,
# tests/test_search_order.cpp, tests/test_search_neutral.cpp and tests/test_search_mate_check.cpp take a
# sample of their positions through one helper, tests/sanitiser_sample.hpp
# (docs/gates/G1c-quiescence.md, "The suite under the sanitisers"). The full sample: run the tests
# with the environment variable FRACTAL_FULL_SAMPLE=1, which only a sanitised build reads.
set(FRACTAL_SANITIZE "" CACHE STRING
    "Sanitisers for every target, compiled and linked: a list such as address;undefined, or thread (empty: none)")
set(FRACTAL_SANITIZE_FLAGS "")
if(FRACTAL_SANITIZE)
  string(REPLACE "," ";" fractal_sanitizers "${FRACTAL_SANITIZE}")
  if(MSVC)
    message(FATAL_ERROR "FRACTAL_SANITIZE: GCC or Clang only")
  endif()
  foreach(s IN LISTS fractal_sanitizers)
    if(NOT s MATCHES "^(address|undefined|thread|leak)$")
      message(FATAL_ERROR "FRACTAL_SANITIZE: '${s}' is not address, undefined, thread or leak")
    endif()
  endforeach()
  if("thread" IN_LIST fractal_sanitizers AND ("address" IN_LIST fractal_sanitizers OR "leak" IN_LIST fractal_sanitizers))
    message(FATAL_ERROR "FRACTAL_SANITIZE: thread cannot be combined with address or leak")
  endif()
  list(JOIN fractal_sanitizers "," fractal_sanitizers)
  set(FRACTAL_SANITIZE_FLAGS "-fsanitize=${fractal_sanitizers} -fno-sanitize-recover=all -fno-omit-frame-pointer")
  add_compile_options(-fsanitize=${fractal_sanitizers} -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=${fractal_sanitizers})
  # What a test must not do under a sanitiser, it can tell by this: tests/test_net_file.cpp
  # leaves the global operator new and delete to the sanitiser's runtime.
  add_compile_definitions(FRACTAL_SANITIZED=1)
  message(STATUS "Fractal sanitisers, every target: ${fractal_sanitizers}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Every binary at the top of the build tree, as the copied tests and the harness expect.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# Release optimises at -O2, as the copied engine was built and measured
# (CMake's own default for GCC and Clang is -O3).
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  string(REPLACE "-O3" "-O2" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
endif()

set(T5D_ENGINE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/engine)

# ---- options shared by every target ---------------------------------------------

add_library(t5d_options INTERFACE)
target_compile_features(t5d_options INTERFACE cxx_std_20)
if(MSVC)
  target_compile_options(t5d_options INTERFACE /W4 /permissive- /utf-8
    $<$<BOOL:${FRACTAL_WERROR}>:/WX>)
else()
  target_compile_options(t5d_options INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
    $<$<BOOL:${FRACTAL_WERROR}>:-Werror>)
endif()
target_compile_definitions(t5d_options INTERFACE T5D_VERSION_STRING="${PROJECT_VERSION}")

# ---- the copied rules engine (spec 3.1) -------------------------------------------
#
# Every copied module except certificate: engine/include/t5d/certificate.hpp
# includes t5d/prover.hpp, a spec 3.2 module that is not copied, so certificate.cpp
# can't be built here (docs/gates/G0.md).

add_library(t5d_core STATIC
  engine/src/attacks.cpp
  engine/src/board.cpp
  engine/src/check.cpp
  engine/src/fen.cpp
  engine/src/fingerprint.cpp
  engine/src/gate.cpp
  engine/src/hypercuboid.cpp
  engine/src/legal.cpp
  engine/src/md5.cpp
  engine/src/move.cpp
  engine/src/movegen.cpp
  engine/src/multiverse.cpp
  engine/src/pgn.cpp
  engine/src/pool.cpp
  engine/src/rules.cpp
  engine/src/search.cpp
  engine/src/state.cpp
  engine/src/timeline.cpp
  engine/src/types.cpp
  engine/src/variants.cpp
  engine/src/zobrist.cpp)
target_include_directories(t5d_core PUBLIC ${T5D_ENGINE_DIR}/include)
target_link_libraries(t5d_core PUBLIC t5d_options)
# The core is linked into the shared library, so it must be position-independent.
set_target_properties(t5d_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---- the C API shared library -------------------------------------------------------

add_library(t5d SHARED engine/src/capi.cpp)
target_link_libraries(t5d PRIVATE t5d_core)
target_compile_definitions(t5d PRIVATE T5D_BUILDING_DLL)
if(WIN32)
  set_target_properties(t5d PROPERTIES PREFIX "")  # t5d.dll, not libt5d.dll
else()
  # Export the C API only, not the C++ core inside the library.
  set_target_properties(t5d_core t5d PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
endif()

# ---- the copied tools the tests and the gate need -----------------------------------

add_library(t5d_tools STATIC
  engine/tools/synthetic.cpp
  engine/tools/tool_support.cpp
  engine/tools/turn_width.cpp)
target_include_directories(t5d_tools PUBLIC ${T5D_ENGINE_DIR}/tools)
target_link_libraries(t5d_tools PUBLIC t5d_core)

add_executable(t5d-gate engine/tools/t5d_gate.cpp)
target_link_libraries(t5d-gate PRIVATE t5d_core)

# ---- the copied tests ------------------------------------------------------------
#
# All 64 files in engine/tests are copied; these are the test sources that build
# without a spec 3.2 module, an uncopied tool or a removed capi entry point
# (docs/gates/G0.md lists the rest and why). As upstream, one runner holds them all
# and the C API is tested linked in statically, from the same source as the library.
#
# test_search is built with its one case that calls the uncopied expansion trimmed
# (spec 3.6; PROVENANCE.md, "Changes since the copy").
#
# Not built (each needs something outside the copy):
#   test_alloc test_assets test_audit test_capi_game test_capi_search
#   test_certificate test_expand test_expand_reference test_guard test_hunt
#   test_hunt_truth test_ladder test_mcts test_mcts_memory test_mcts_tree
#   test_play_exe test_prover test_scanner test_selfplay test_shared_stores
#   test_sixbpp test_turn_state test_views

add_executable(t5d-tests
  engine/tests/test_main.cpp
  engine/tests/test_apply.cpp
  engine/tests/test_attacks.cpp
  engine/tests/test_board.cpp
  engine/tests/test_capi.cpp
  engine/tests/test_check.cpp
  engine/tests/test_detectors.cpp
  engine/tests/test_fen.cpp
  engine/tests/test_fingerprint.cpp
  engine/tests/test_gate.cpp
  engine/tests/test_gate_exe.cpp
  engine/tests/test_md5.cpp
  engine/tests/test_movegen.cpp
  engine/tests/test_movegen_timelines.cpp
  engine/tests/test_multiverse.cpp
  engine/tests/test_pgn_examples.cpp
  engine/tests/test_pgn_read.cpp
  engine/tests/test_pgn_replay.cpp
  engine/tests/test_random_play.cpp
  engine/tests/test_rules.cpp
  engine/tests/test_search.cpp
  engine/tests/test_special_moves.cpp
  engine/tests/test_state.cpp
  engine/tests/test_synthetic.cpp
  engine/tests/test_timeline.cpp
  engine/tests/test_turngen.cpp
  engine/tests/test_turnwidth.cpp
  engine/tests/test_types.cpp
  engine/tests/test_variants.cpp
  engine/tests/test_zobrist.cpp
  engine/src/capi.cpp)
target_include_directories(t5d-tests PRIVATE ${T5D_ENGINE_DIR}/tests)
target_link_libraries(t5d-tests PRIVATE t5d_core t5d_tools)
# test_gate_exe.cpp runs the adapter itself. test_turnwidth.cpp's three measure_exe
# cases run t5d-measure, which is not copied (it needs a spec 3.2 module): the path
# is defined so the file builds unchanged, and tools/run_tests.py skips those cases.
add_dependencies(t5d-tests t5d-gate)
target_compile_definitions(t5d-tests PRIVATE
  "T5D_GATE_EXE=\"$<TARGET_FILE:t5d-gate>\""
  "T5D_MEASURE_EXE=\"${CMAKE_BINARY_DIR}/t5d-measure${CMAKE_EXECUTABLE_SUFFIX}\""
  "T5D_TEST_SCRATCH=\"${CMAKE_CURRENT_BINARY_DIR}/test-scratch\""
  "T5D_ENGINE_DIR=\"${T5D_ENGINE_DIR}\"")

# ---- Fractal's own engine code (new code, not copied) --------------------------------
#
# Written for Fractal, over the copied rules engine's public headers only (spec 3.3).
#   relations  the relation-fact source of spec 3.3 item 4 and 7.3
#   features   the feature index of spec 7: views, piece and relation rows, the live-row
#              map, roles and placement
#   net        the net in memory (spec 8, 8.1, 8.4): its weights, its validation, the
#              bootstrap net and the seeded test nets
#   eval       a position's inputs and the scalar integer evaluation from scratch (spec 8)
#   evaluator  the same evaluation through per-board records built from the lineage parent
#              and kept in a bounded content cache (spec 8.2, 8.3)
#   net_file   the net file (spec 10, NL5): the format, its hashes, writing and reading
#   kernels    the integer pipeline's kernels (spec 8.4, NM4): the scalar path, and the SIMD
#              paths of the target - AVX2 and AVX-512 on x86-64, NEON on AArch64 - chosen at
#              run time (include/fractal/kernels.hpp)
#   search     the base of the search (spec 5.3-5.5, 6.1, 6.3): option scores, the candidate
#              set, the budget rule, alpha-beta over whole turns with the proof rules
#              (include/fractal/search.hpp); tools/check_search_calls.py holds its sources to
#              the calls the search may not make
#   tt         the transposition table (spec 6, NA2): the packed sub-move, the entries and
#              their check word, replacement, and mate scores re-based by ply
#              (include/fractal/tt.hpp); check_search_calls.py holds it to the same calls.
#              The search's driver (the probe and store, the hint, PVS, iterative
#              deepening, aspiration) is in search.cpp
#   notation   the text of 5DUCI (spec 11): moves, turns, lines and `position`, read and
#              written (include/fractal/notation.hpp)
#
# Each SIMD path is a file of its own, and only that file is compiled with its instruction
# set: kernels_avx2.cpp with -mavx2, kernels_avx512.cpp with -mavx512f -mavx512bw. Those
# files export nothing but a table of kernels, which kernels.cpp hands out only on a machine
# that runs them (src/kernels_avx2.cpp says why). NEON is part of every AArch64 processor and
# needs no flag. Another architecture, or another compiler on x86-64, builds the scalar path
# alone.

set(FRACTAL_KERNEL_SOURCES src/kernels.cpp src/kernels_scalar.cpp)
set(FRACTAL_KERNEL_PATHS "scalar")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|x64|X64)$" AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  list(APPEND FRACTAL_KERNEL_SOURCES src/kernels_avx2.cpp src/kernels_avx512.cpp)
  set_source_files_properties(src/kernels_avx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2")
  set_source_files_properties(src/kernels_avx512.cpp PROPERTIES COMPILE_OPTIONS "-mavx512f;-mavx512bw")
  set(FRACTAL_KERNEL_DEFINE FRACTAL_KERNELS_X86)
  string(APPEND FRACTAL_KERNEL_PATHS " avx2 avx512")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  list(APPEND FRACTAL_KERNEL_SOURCES src/kernels_neon.cpp)
  set(FRACTAL_KERNEL_DEFINE FRACTAL_KERNELS_NEON)
  string(APPEND FRACTAL_KERNEL_PATHS " neon")
endif()
message(STATUS "Fractal kernel paths compiled: ${FRACTAL_KERNEL_PATHS} (${CMAKE_SYSTEM_PROCESSOR})")

add_library(fractal_core STATIC
  src/bench.cpp
  src/engine.cpp
  src/eval.cpp
  src/evaluator.cpp
  src/features.cpp
  ${FRACTAL_KERNEL_SOURCES}
  src/net.cpp
  src/net_file.cpp
  src/notation.cpp
  src/protocol.cpp
  src/relations.cpp
  src/search.cpp
  src/timeman.cpp
  src/tt.cpp
  src/turn_clauses.cpp
  src/turn_finder.cpp)
target_include_directories(fractal_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# The engine object (src/engine.cpp) runs its searches on threads of their own (Lazy SMP, NA8).
find_package(Threads REQUIRED)
target_link_libraries(fractal_core PUBLIC t5d_core Threads::Threads)
if(FRACTAL_KERNEL_DEFINE)
  target_compile_definitions(fractal_core PRIVATE ${FRACTAL_KERNEL_DEFINE})
endif()
# `id name` (src/protocol.cpp) names the project's version.
target_compile_definitions(fractal_core PRIVATE "FRACTAL_VERSION=\"${PROJECT_VERSION}\"")

# The programs' own operator new and delete (fractal/small_blocks.hpp): small blocks from per-thread lists. For programs,
# never for a library: a program can have one replacement, and some tests and tools bring their own. It changes no
# answer, only the time a search takes. OFF: the system's allocator everywhere, to compare with. In a sanitised build the
# file leaves operator new to the sanitiser's runtime.
option(FRACTAL_SMALL_BLOCKS "Link the programs with their own operator new and delete (src/small_blocks.cpp)" ON)
function(fractal_small_blocks)
  if(FRACTAL_SMALL_BLOCKS)
    foreach(exe ${ARGV})
      target_sources(${exe} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/small_blocks.cpp)
    endforeach()
  endif()
endfunction()

# The engine (spec 11, NE1): 5DUCI's command loop, reading standard input.
add_executable(fractal src/main.cpp)
target_link_libraries(fractal PRIVATE fractal_core t5d_core)
fractal_small_blocks(fractal)

# ---- Fractal's own tests (new code, not copied; spec 3.6) ----------------------------
#
# The copied runner and framework (engine/tests/test_main.cpp, test_framework.hpp),
# unchanged, with test sources written for Fractal in tests/: tests of the copied code,
# and test_relations, test_features, test_eval, test_evaluator, test_kernels and
# test_net_file of Fractal's own (which share the random games and the colour swap of
# tests/relation_games.hpp, and the last three the hand-built positions of
# tests/eval_positions.hpp). test_symmetry holds the copied rules engine to the colour swap
# and the file mirror (spec 12.1, NM18). test_search_base holds the base of the search to plain
# minimax on tiny multiverses (NM15) and to the proof rules (spec 5.3-5.5, 6.3); it shares the
# hand-built checkmate and stalemate of tests/mate_positions.hpp with test_symmetry, and keeps its
# reference minimax, positions and node checks in tests/search_reference.hpp for the search's
# later suites. test_tt holds the transposition table and the packed sub-move (spec 6, NA2).
# test_search_driver holds the driver - the table in the search, the hint, PVS, iterative
# deepening and aspiration (spec 6, 6.1; NA1, NA2) - to the same reference, NM15 again.
# test_search_quiescence holds quiescence (spec 6.2, NA5): the quiescence scorer and the exchange
# test to the reference's own reading of a capture turn, the evaluator's facts, the table's tag,
# and the q-node to plain minimax with Q at its horizon (NM15 again), its caps, check status from
# the royal flags and the table at the horizon. test_search_heuristics holds the heuristics (spec
# 5.3, 6.1 steps 3, 4, 6 and 8; NT4, NA3, NA4): their options and tag, the typing of a result of
# less depth than needed, every switch off as the quiescence piece's search node for node, and
# every node's claims and stores to the same reference at the depth each is of (NM15 again).
# test_turn_finder holds the turn finder, its clause search and the q-nodes' own generator budget
# (docs/gates/G1c-selfplay-review.md) to the rules engine, the detector and every legal turn listed.
# test_search_order holds the order of moves that make a timeline (spec 5.3, 5.5; NT3, NT6): every
# option's score and every node's turns to the rule stated again in the test, and NM15 again.
# test_search_neutral holds the score of the boards that no piece moves from (spec 5.3, NT3): every option's
# score, every turn's sum, the order the search takes, and NM15 again.
# test_search_mate_check holds the root's mate check (spec 5.4, 6.3; NM16) to the mates that turn
# generators alone find, and the search after it to the one with the check off.
# test_notation holds the text of 5DUCI to the moves and states of the rules engine (spec 11).
# test_timeman holds the time manager's limits to hand-computed cases (spec 6, NA7); test_engine
# the engine object - its options, its one end record a go, its limits and NE4's determinism -
# and the memory division (G1b.md ruling 11); test_threads Lazy SMP (NA8), the suite the
# thread-sanitiser job is for (NM17). test_selfplay holds NM16's self-play tool (its library,
# tools/bench/selfplay.cpp) to its definitions. test_evalshare holds NN12's tool, the evaluation's
# share of search time (its library, tools/bench/evalshare.cpp), to its definitions; it starts no
# thread. test_engine, test_threads and test_selfplay start threads.
# A second runner, so the copied suite stays exactly
# the copied suite. test_net_file replaces the program's global operator new and delete with
# malloc and free, to watch allocations (its header comment).
#
# test_capi_game and test_turn_state cover the copied-code cases of the two copied
# test files of those names, which cannot be built (above). They need the C API's
# source, linked in statically as the copied suite links it.

add_executable(fractal-tests
  engine/tests/test_main.cpp
  tests/test_capi_game.cpp
  tests/test_engine.cpp
  tests/test_eval.cpp
  tests/test_evalshare.cpp
  tests/test_evaluator.cpp
  tests/test_evaluator_parts.cpp
  tests/test_features.cpp
  tests/test_inline_vector.cpp
  tests/test_kernels.cpp
  tests/test_legality.cpp
  tests/test_mates_in_one.cpp
  tests/test_net_file.cpp
  tests/test_notation.cpp
  tests/test_pool.cpp
  tests/test_protocol.cpp
  tests/test_relation_scan.cpp
  tests/test_relations.cpp
  tests/test_search_base.cpp
  tests/test_search_driver.cpp
  tests/test_search_heuristics.cpp
  tests/test_search_mate_check.cpp
  tests/test_search_neutral.cpp
  tests/test_search_order.cpp
  tests/test_search_quiescence.cpp
  tests/test_selfplay.cpp
  tests/test_small_words.cpp
  tests/test_symmetry.cpp
  tests/test_threads.cpp
  tests/test_timeman.cpp
  tests/test_tt.cpp
  tests/test_turn_finder.cpp
  tests/test_turn_state.cpp
  engine/src/capi.cpp)
target_include_directories(fractal-tests PRIVATE ${T5D_ENGINE_DIR}/tests)
# test_legality runs generators on threads of their own (a search's tables are kept per thread).
find_package(Threads REQUIRED)
target_link_libraries(fractal-tests PRIVATE fractal_evalshare fractal_mates fractal_selfplay fractal_core t5d_core t5d_tools Threads::Threads)
# test_selfplay reads the repository's split of t0database (data/splits) and its set-up table.
target_compile_definitions(fractal-tests PRIVATE "FRACTAL_SOURCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}\"")

# The programs' operator new and delete has test programs of its own, one of them the checked build: test_net_file.cpp
# above brings another operator new. Run them as the others, with --tests-dir tests/blocks and
# --inventory tools/inventory/fractal-blocktests.tsv. A sanitised build has nothing for them to test.
if(NOT FRACTAL_SANITIZE)
  foreach(exe fractal-blocktests fractal-blocktests-checked)
    add_executable(${exe} engine/tests/test_main.cpp tests/blocks/test_small_blocks.cpp src/small_blocks.cpp)
    target_include_directories(${exe} PRIVATE ${T5D_ENGINE_DIR}/tests ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(${exe} PRIVATE t5d_options Threads::Threads)
    if(MINGW)  # as every program, at the end of this file
      target_link_options(${exe} PRIVATE -static)
    endif()
  endforeach()
  target_compile_definitions(fractal-blocktests-checked PRIVATE FRACTAL_CHECK_BLOCKS)
endif()

# ---- Fractal's Phase 0 tools (new code, not copied) ---------------------------------

add_executable(fractal-bench tools/bench/fractal_bench.cpp)
target_link_libraries(fractal-bench PRIVATE t5d_tools)
string(TOUPPER "${CMAKE_BUILD_TYPE}" FRACTAL_BUILD_TYPE_UPPER)
# A sanitised build says so in what the measurement tools print (FRACTAL_SANITIZE, above).
string(STRIP "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${FRACTAL_BUILD_TYPE_UPPER}} ${FRACTAL_SANITIZE_FLAGS}" FRACTAL_FLAGS_TEXT)
target_compile_definitions(fractal-bench PRIVATE
  "FRACTAL_BUILD_TYPE=\"${CMAKE_BUILD_TYPE}\""
  "FRACTAL_CXX_FLAGS=\"${FRACTAL_FLAGS_TEXT}\""
  "FRACTAL_COMPILER=\"${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}\"")

add_executable(fractal-relhist tools/relhist/fractal_relhist.cpp)
# --check-source holds its reading equal to the library's (fractal_core, relations).
target_link_libraries(fractal-relhist PRIVATE fractal_core t5d_core)

add_executable(fractal-net tools/net/fractal_net.cpp)
target_link_libraries(fractal-net PRIVATE fractal_core t5d_core)

add_executable(fractal-legality tools/bench/fractal_legality.cpp)
target_link_libraries(fractal-legality PRIVATE t5d_core)
target_compile_definitions(fractal-legality PRIVATE
  "FRACTAL_BUILD_TYPE=\"${CMAKE_BUILD_TYPE}\""
  "FRACTAL_CXX_FLAGS=\"${FRACTAL_FLAGS_TEXT}\""
  "FRACTAL_COMPILER=\"${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}\"")

# NM6 (spec 8.5, 12.1): the evaluation's cost by bucket, under each relation scope.
add_executable(fractal-evalcost tools/bench/fractal_evalcost.cpp)
target_link_libraries(fractal-evalcost PRIVATE fractal_core t5d_core)
target_compile_definitions(fractal-evalcost PRIVATE
  "FRACTAL_BUILD_TYPE=\"${CMAKE_BUILD_TYPE}\""
  "FRACTAL_CXX_FLAGS=\"${FRACTAL_FLAGS_TEXT}\""
  "FRACTAL_COMPILER=\"${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}\"")

# Spec 5.4, 6.3 (NA6, NA9), NM16: the search on every t0database turn start under a node limit,
# held to the rules engine, with what its generators spent; with --mates, NM16's mates in one
# (fractal_mates, below).
add_executable(fractal-searchcheck tools/bench/fractal_searchcheck.cpp)
target_link_libraries(fractal-searchcheck PRIVATE fractal_mates fractal_selfplay fractal_core t5d_core)

# Spec 11 (NE1): every t0database game written as 5DUCI's `position` and read back.
add_executable(fractal-notation tools/bench/fractal_notation.cpp)
target_link_libraries(fractal-notation PRIVATE fractal_core t5d_core)

# Spec 5.3, 5.5 (NT6): the turns the t0database games play on optional boards, by class, read by
# the search's own scorer; a measurement for docs/MEASUREMENTS.md, run by no test.
add_executable(fractal-optional tools/bench/fractal_optional.cpp)
target_link_libraries(fractal-optional PRIVATE fractal_core t5d_core)

# NM16 (spec 12.1; 9.2, ND13): the self-play games, their cap, their ends and their checksums.
# The logic and the program's run are a library (tools/bench/selfplay.cpp, selfplay_run.cpp) that
# Fractal's suite links too (tests/test_selfplay.cpp); the program is its main.
add_library(fractal_selfplay STATIC tools/bench/selfplay.cpp tools/bench/selfplay_run.cpp)
target_include_directories(fractal_selfplay PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tools/bench)
target_link_libraries(fractal_selfplay PUBLIC fractal_core t5d_core)
add_executable(fractal-selfplay tools/bench/fractal_selfplay.cpp)
target_link_libraries(fractal-selfplay PRIVATE fractal_selfplay fractal_core t5d_core)
fractal_small_blocks(fractal-selfplay)

# NM16's first clause (spec 12.1): every mate in one in the start games found at depth one, the
# mode `fractal-searchcheck --mates`. Its library (tools/bench/mates_in_one.cpp) reads the start
# games through the self-play tool's library; Fractal's suite links it too (tests/test_mates_in_one.cpp).
add_library(fractal_mates STATIC tools/bench/mates_in_one.cpp)
target_include_directories(fractal_mates PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tools/bench)
target_link_libraries(fractal_mates PUBLIC fractal_selfplay fractal_core t5d_core)

# NN12 (spec 8.5): the evaluation's share of search time, each position searched to a fixed depth
# with the evaluator's timers on and off. Its library (tools/bench/evalshare.cpp) is the program's
# work; Fractal's suite links it too (tests/test_evalshare.cpp).
add_library(fractal_evalshare STATIC tools/bench/evalshare.cpp)
target_include_directories(fractal_evalshare PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tools/bench)
target_link_libraries(fractal_evalshare PUBLIC fractal_core t5d_core)
target_compile_definitions(fractal_evalshare PRIVATE
  "FRACTAL_BUILD_TYPE=\"${CMAKE_BUILD_TYPE}\""
  "FRACTAL_CXX_FLAGS=\"${FRACTAL_FLAGS_TEXT}\""
  "FRACTAL_COMPILER=\"${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}\"")
add_executable(fractal-evalshare tools/bench/fractal_evalshare.cpp)
target_link_libraries(fractal-evalshare PRIVATE fractal_evalshare fractal_core t5d_core)

# ---- MinGW: no dependence on the toolchain's runtime DLLs ---------------------------
#
# With MSYS2's MinGW-w64 g++, libstdc++, libgcc and winpthreads are DLLs of the
# toolchain. Link them in, so the binaries and the DLL run without MSYS2 on the PATH.

if(MINGW)
  target_link_options(t5d PRIVATE -static-libgcc -static-libstdc++ -static)
  foreach(exe t5d-tests t5d-gate fractal fractal-tests fractal-bench fractal-relhist fractal-net fractal-legality fractal-evalcost fractal-searchcheck fractal-evalshare fractal-notation fractal-optional fractal-selfplay)
    target_link_options(${exe} PRIVATE -static)
  endforeach()
endif()

# ---- tests ---------------------------------------------------------------------

enable_testing()
find_package(Python3 3.10 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME t5d-tests
    COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/run_tests.py
            --exe $<TARGET_FILE:t5d-tests> --tests-dir ${T5D_ENGINE_DIR}/tests)
endif()
