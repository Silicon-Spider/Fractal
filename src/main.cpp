// Fractal - src/main.cpp
//
// The program `fractal` (docs/SPEC.md 11, NE1): 5DUCI's command loop on standard input and
// standard output (include/fractal/protocol.hpp). With arguments, it runs them as one command
// line, then the end of input (so `fractal bench ...` runs from a shell); without, it reads
// commands until `quit` or the end of input. New code written for Fractal; everything it does is
// fractal::run_main's, which the tests reach.

#include <iostream>
#include <string_view>
#include <vector>

#include "fractal/protocol.hpp"

int main(int argc, char** argv) {
  std::vector<std::string_view> args;
  for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
  return fractal::run_main(args, std::cin, std::cout);
}
