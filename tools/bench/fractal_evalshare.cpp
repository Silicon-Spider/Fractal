// tools/bench/fractal_evalshare.cpp - fractal-evalshare: the evaluation's share of search time
// (docs/SPEC.md 8.5, NN12 and NQ4). New code, written for Fractal. The program is its library's
// (tools/bench/evalshare.hpp, whose header comment defines what it measures and prints); this file
// hands it the command line.
//
//   fractal-evalshare --records DIR --depth D [--stride N] [--passes P] [--net test:SEED|bootstrap]
//                     [--path NAME] [--heuristics on|off] [--switches NAMES] [--nodes N]
//                     [--json FILE] [--no-pin]
//
// It exits 1 on any refusal (two runs of one position that are not the same search, or a run whose
// timers say what they should not), 2 on an error, 0 otherwise.

#include <string>
#include <vector>

#include "evalshare.hpp"

int main(int argc, char** argv) {
  const std::vector<std::string> args(argv + 1, argv + argc);
  return fractal_evalshare::run_program(args);
}
