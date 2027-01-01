// tools/bench/fractal_selfplay.cpp - fractal-selfplay: NM16's 1,000 self-play games (docs/SPEC.md
// 12.1, NM16; 9.2, ND13's cap; 11, NE4). New code, written for Fractal. The games, the cap, the
// ends, the faults, the checksums, the output and the combining of runs are
// tools/bench/selfplay.hpp's (its header comment); the program itself is run_program in the
// library (tools/bench/selfplay_run.cpp, whose header comment gives the usage), so that Fractal's
// suite runs it. This file is its `main`: the arguments in, the text to standard output and the
// errors to standard error, the exit status back.
//
//   fractal-selfplay [--games LIST | --slice] [--jobs J] [--journal FILE] [--progress] [--records DIR]
//                    [settings ...]
//   fractal-selfplay [--records DIR] --combine FILE [FILE ...]
//   fractal-selfplay [--games LIST] [--recheck-nodes N] [--jobs J] [--progress] [--records DIR]
//                    --recheck FILE [FILE ...]
//
// EXIT STATUS: 0 only when every game ended in a verdict or at the cap and none had a fault (and,
// for --combine, the games are the whole run, every game 0 to 999 once; for --recheck, when every
// recheck had an answer); 1 when a game ended
// undecided or had a fault, or combined games are not the whole run (no option changes that), or a
// recheck was stopped too or failed; 2
// on an error of the run (a setting refused, a flag given twice, a file that cannot be read or is not a
// whole run's output, runs whose settings differ, a journal that is not the run's, a record whose replay
// contradicts its line, output or a journal that cannot be written, a set-up start refused, more than 64
// starts of one game refused).

#include <iostream>
#include <string>
#include <vector>

#include "selfplay.hpp"

int main(int argc, char** argv) {
  std::vector<std::string> args;
  for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
  fractal::selfplay::hold_standard_streams();
  return fractal::selfplay::run_program(args, std::cout, std::cerr);
}
