// Fractal - include/fractal/protocol.hpp
//
// 5DUCI's command loop (docs/SPEC.md 11, NE1 and NE2; step 9 of spec 14.2, its second piece):
// what reads the commands of a match tool or a GUI, drives the engine object
// (include/fractal/engine.hpp) and writes its answers, one line at a time; with `bench` (spec
// 12.1, NM16; NE4) and `eval`, the two commands of its own. The text of moves, turns, lines and
// positions is include/fractal/notation.hpp's; the bench's positions are include/fractal/bench.hpp's.
//
// New code written for Fractal, from the spec's text, ftxi's 5DUCI draft 0.3.3 (docs/5duci.md in
// ftxi/5dchess_engine: "Commands", "Engine States", "Notes"), the UCI specification's text
// ("Description of the universal chess interface (UCI)", April 2006) for what the draft leaves
// out, and Kairos's documents for the names of the two delays (the session's reading notes; no
// code of any engine was opened). It drives the search only through the engine object, implements
// no rule, and calls neither per-move exact legality nor the unbudgeted verdict functions
// (CLAUDE.md; spec 6.3, NF13); tools/check_search_calls.py holds these files to that. No floating
// point anywhere.
//
// THE DEFINITIONS, in this file's words.
//
// A LINE OF INPUT. Every CR and LF in it is read as a space; its tokens are the runs of characters
// other than spaces and tabs. The first token is the COMMAND, matched exactly (the words are lower
// case). An unknown command is ignored, the whole line with it, and nothing is written (the
// draft's Notes 2). A known command ignores a token it does not know (UCI's rule) and goes on with
// the next. An empty line is ignored.
//
// THE COMMANDS and what each writes:
//   5duci          `id name Fractal <version>`, `id author <the copyright holder>`, one `option`
//                  line per option of NE2 (its defaults and range are engine.hpp's constants),
//                  then `5duciok`.
//   isready        `readyok`, at once, thinking or not. While no search runs it first builds what
//                  the options need (Engine::prepare); a failure, and the engine's memory note when
//                  it has one, are each an `info string` before `readyok`.
//   setoption name <key> [value <value>]
//                  The key is the words between `name` and `value`, one word for every option
//                  Fractal has; the value is the rest of the line after `value`, its spaces kept
//                  (a path may hold them), and `<empty>` or no value at all means the empty value.
//                  Refused (an unknown key, a value that is not an integer or out of range, a
//                  search running): an `info string` with the engine's reason; nothing changes.
//   5ducinewgame   empties the table and every evaluator cache (refused while thinking, by an
//                  `info string`).
//   position <arguments>
//                  notation.hpp's parse_position on the text after the word. Refused (text that
//                  does not read, a search running): an `info string` naming the token at fault
//                  by its index among the arguments (0: the first), and the position stays as it
//                  was.
//   go [token ...] the limits, then the search (THE GO, below). Refused while a search runs: an
//                  `info string`, and no end mark for it (the running search has its own).
//   stop           ends the search: the end mark comes from the search. Ignored when idle.
//   quit           stops a search that runs, writes no end mark for it and no `info` line after
//                  the word was read, then writes `bye`; the loop ends.
//   bench [depth <D>] [nodes <N>] [--expect <S>]
//                  the bench (BENCH, below).
//   eval           the evaluation's parts for the position as it stands (EVAL, below).
// THE END OF INPUT ends the loop the same way, but writes the search's end mark and no `bye`: a
// search that ends by itself (bounded by `depth`, `nodes`, `movetime` or the mover's clock, and
// not `infinite`) is waited for, any other is stopped; then stop() releases a search that waits
// for it. So a script can pipe its commands in and read every answer of ONE search: a `go` or a
// `position` that arrives while a search runs is refused (an `info string`), and a piped
// script's lines arrive faster than a search ends, so a second `go` in it is refused or not as
// the timing falls. A script that runs several searches writes each `go` and waits for its end
// mark (`bestmove` or `nobestmove`) before it writes its next command, as a GUI does.
//
// THE GO. `movetime`, `depth`, `nodes`, `wtime`, `btime`, `winc`, `binc`, `wdelay`, `bdelay`,
// `wtldelay` and `btldelay` each take the integer that follows (milliseconds, turns, nodes;
// `nodes` at least 0); `movestogo` takes one too and does not use it; `infinite` takes none. A
// value that is not such an integer is reported in an `info string` and its token ignored (the
// token after it is then read as a token of its own). Every other token is skipped. No `position`
// yet: the engine's own, `startpos`.
//
// THE INFO LINE, one for each complete iteration and one before the end mark of a search that ran:
//   info depth <turns> [score <score>] nodes <n> [nps <n> time <ms>] [pv <turn> submit ...]
// `nps` and `time` only when the engine's record carries a time (none is read for one thread under
// `nodes` alone; under Nodestime both are counts: engine.hpp, "The time"). `pv` only when the line
// holds a turn, each turn closed by `submit` (notation.hpp's write_line). THE SCORE is the side to
// move's, from its result (search.hpp, "Results"):
//   - a proven win (proves_win): `mate <p>`, p the turns from the root to the mated node, positive;
//     `lowerbound` after it when the result is LOWER (mate in at most p turns);
//   - a proven loss (proves_loss): `mate -<p>`, negative (`mate 0`: the mover is mated now);
//     `upperbound` after it when the result is UPPER;
//   - any other result: `cp <v>`, v the value clamped to -kScoreClamp .. kScoreClamp, so that a
//     value in the mate range that is not a proven win or loss (which the search never gives) is
//     never printed as a mate, nor past the evaluation's range; `lowerbound` or `upperbound` after
//     it for a LOWER or UPPER result;
//   - a result with bound NONE says nothing of its node: no score is written.
// One `cp` is one unit of the evaluation as it is: the score whose logistic over 400 is the win
// probability (spec 9, NL5; the bootstrap net's pawn is 100 of them).
//
// THE END MARK. `bestmove <moves>`: every move of the turn in the order the search holds them (an
// order in which they can be played), written by write_turn, without `submit`. `nobestmove` after
// a proof that the mover has no legal turn (the info line before it carries `score mate 0` for a
// mate, `score cp 0` for a stalemate), or after an `info string` that gives another reason: the
// position ends in the middle of a turn (not searched; delegate B4), no turn was found and none
// was proven absent, or the search failed. Exactly one end mark for every `go` the engine
// accepted, whatever happens, quit excepted.
//
// BENCH. Searches each of bench.hpp's positions in its order on an ENGINE OF ITS OWN, so that the
// loop's engine (its options, table and position) is not touched: one thread (kBenchThreads),
// Hash kBenchHashMiB MiB (so the table its division gives), the net the loop's engine uses (its
// EvalFile), and the loop's clock seam. For each position: the position, a fresh engine state
// (Engine::new_game: every slot of the table empty, its generation 0, every evaluator cache
// empty), then one `go` limited to N nodes
// (kBenchNodes by default) and, when `depth` is given, to D turns, waited for. On that path the
// engine reads no clock (engine.hpp, "The clock is not read"), so what bench writes depends on
// nothing but the positions, the net, the limits and the search: the same text on every target,
// compiler and kernel path (NE4). It writes, one line each, i counting from 1:
//   bench position <i> nodes <n> depth <d> [score <score>] [bestmove <turn>] name <name>
//   bench nodes <total>
//   bench signature <s>
// n, d and the score are the end record's nodes, depth and result (the main thread's outcome,
// which may be that of an iteration the node limit cut short), the score as the info line writes
// it (none for a result with bound NONE), the turn as `bestmove` writes it (none without one); <total> is the sum of the n. Under a node limit n is mostly the
// limit itself, so the total alone would barely see a change to the search; the SIGNATURE sees
// one. It is FNV-1a (64 bits; offset 14695981039346656037, prime 1099511628211) over the TRACE,
// the text of every position in order: `position <i>`, then for each complete iteration
// `iteration <depth> nodes <nodes> score <score> pv <line>` (the info record's, the line as `pv`
// writes it), then `end <kind> ` and the position's bench line (end_kind_name's kind), each
// followed by a newline. So it changes with any count, score, line or turn of any iteration. With
// `--expect S` a last line follows: `bench expect <S> ok` when S is the signature; otherwise
// `bench expect <S> differs from the signature <s>`, and the exit status becomes 1. The
// arguments are strict, as a check's should be: each is a word and its value, and a value that is
// not an integer in range (depth 1 .. kMaxPly, nodes 1 or more, S 0 or more) or a word bench does
// not know is reported in an `info string`, nothing is searched and the exit status becomes 1. So
// does a position that is refused or does not end in a search that ran (its end record MidTurn or
// Failed), and an option the bench's engine refuses. Refused while a search runs (an `info
// string`; with `--expect`, the exit status becomes 1: the check asked for was not made). bench
// writes no time: it reads no clock.
//
// EVAL. The evaluation of the position as it stands, by an evaluator (include/fractal/evaluator.hpp)
// of the loop's engine's net with the options the engine's searches use (its relation scope and
// its kernels' path), made for the command. It writes the parts the evaluation holds, one line
// each, and computes nothing of its own:
//   eval mover white|black
//   eval score <v>          the evaluation, clamped, the mover's (Evaluation::score; cp units)
//   eval output <v>         the head's output
//   eval material <v>       the material term
//   eval countclass <c>     the active timelines' count class (net.hpp)
//   eval stack <k>          the stack whose weights served
//   eval royal white <yes|no> black <yes|no>
//                           whether a royal of each colour is attacked (read from the facts, not
//                           by the net)
//   eval scope <name>       the relations the evaluation read (relations.hpp's scope_name)
// The head's input, its hidden layers and the clip counters are not written. A position that
// ends in the middle of a turn has no evaluation (the net reads turn starts): an `info string`
// says so and nothing else is written. eval may run while a search runs: it reads the net and
// the position, which no search changes.
//
// THE OUTPUT. Every line is written whole, under one lock, and flushed at once; a line is never
// interleaved with another, and the lines of an end mark (the last info line, an `info string`,
// the end mark) are written under one hold of the lock, so nothing comes between them. The
// engine's records arrive on its main search thread (engine.hpp, "The sinks"): the loop's sinks
// only format and write lines and read the loop's own flag; they never call the engine. Text the
// loop writes from elsewhere (an error from the engine or the reader) has its CR and LF written
// as spaces, so that one message is one line.
//
// THE THREADS. One thread, the reader, calls execute(), end_of_input(), run() and wait(); they
// are not to be called from two threads at once. A `position` or `go` that comes while the last
// end mark is still being written waits inside the engine for it (engine.hpp, "Thinking ends
// before the end record"), so the loop needs no wait of its own.
//
// ADDING A COMMAND: declare a member `void name(const CommandLine&)`,
// define it, and add one row to the table in protocol.cpp (kCommands). write_line, write_lines and
// info_string write; engine_ is the engine; exit_status_ is what run() and run_main() return.

#ifndef FRACTAL_PROTOCOL_HPP
#define FRACTAL_PROTOCOL_HPP

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <istream>
#include <mutex>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "fractal/engine.hpp"
#include "fractal/search.hpp"
#include "t5d/move.hpp"

namespace fractal {

/// The engine's name and its version (the build's project version), as `id name` gives them.
const char* engine_version() noexcept;
/// Who `id author` names: the copyright holder, as the repository's register names him
/// (docs/DECISIONS.md, NE5).
inline constexpr std::string_view kAuthor = "Silicon Spider";

/// The bench's engine (header comment, "Bench"): one thread, the least table.
inline constexpr int kBenchThreads = kThreadsMin;
inline constexpr std::int64_t kBenchHashMiB = kHashMinMiB;
/// The content cache of the evaluator `eval` makes, in entries: room for one evaluation's boards
/// (the cache changes no value, evaluator.hpp).
inline constexpr std::size_t kEvalCommandCache = 4096;

/// The score of a result as the info line writes it, without the word `score` (header comment,
/// "The info line"); empty for a result with bound NONE.
std::string score_text(const SearchResult& result);

/// An info line (header comment), without its newline.
std::string info_text(int depth, const SearchResult& result, std::uint64_t nodes, std::optional<std::int64_t> time,
                      std::uint64_t nps, std::span<const std::vector<t5d::Move>> line);
std::string info_text(const InfoRecord& record);
/// The info line before an end mark, from the end record of a search that ran.
std::string info_text(const EndRecord& record);

/// Test seams. The defaults are the loop's own.
struct ProtocolSeams {
  /// The engine's own seams (engine.hpp).
  EngineSeams engine;
  /// Called with every line written, without its newline, after it is flushed and still under
  /// the output lock (so in the order written). It may be called on the engine's search thread;
  /// it must not call the loop or the engine.
  std::function<void(std::string_view)> on_line;
  /// Called with the limits of every `go`, on the reader's thread, before the engine is asked.
  std::function<void(const GoLimits&)> on_go;
  /// Called with bench's own engine once its options are set and before it searches, on the
  /// reader's thread (so a test can hold what the header comment says it is: "Bench").
  std::function<void(const Engine&)> on_bench_engine;
};

class Protocol {
 public:
  /// A line of input split into tokens (header comment, "A line of input").
  struct CommandLine {
    /// The line, its CR and LF read as spaces.
    std::string text;
    /// Its tokens, views into `text`; tokens[0] is the command.
    std::vector<std::string_view> tokens;
    /// The text from token `i` to the end, its own spaces kept (empty when i is past the end).
    std::string_view rest(std::size_t i) const noexcept;
  };

  /// A loop that writes to `out` (which must outlive it), with an engine of the default options.
  explicit Protocol(std::ostream& out, ProtocolSeams seams = {});
  /// Stops a search that runs, writes nothing more, and waits for the search to end.
  ~Protocol();
  Protocol(const Protocol&) = delete;
  Protocol& operator=(const Protocol&) = delete;

  /// One line of input: false once `quit` has been read (the loop is over), else true.
  bool execute(std::string_view line);
  /// The end of input (header comment).
  void end_of_input();
  /// Reads lines until `quit` or the end of input; then exit_status().
  int run(std::istream& in);
  /// Waits for the search of the last `go`, if any, to end and its end mark to be written.
  void wait();
  /// What the program exits with: 0 unless a command set it.
  int exit_status() const noexcept { return exit_status_; }
  /// Whether `quit` has been read.
  bool quit() const noexcept { return quit_; }

  Engine& engine() noexcept { return engine_; }
  const Engine& engine() const noexcept { return engine_; }

 private:
  using Handler = void (Protocol::*)(const CommandLine&);
  struct Command {
    std::string_view name;
    Handler handler;
  };
  static const Command kCommands[];

  // The commands (header comment, "The commands").
  void cmd_5duci(const CommandLine& c);
  void cmd_isready(const CommandLine& c);
  void cmd_setoption(const CommandLine& c);
  void cmd_newgame(const CommandLine& c);
  void cmd_position(const CommandLine& c);
  void cmd_go(const CommandLine& c);
  void cmd_stop(const CommandLine& c);
  void cmd_quit(const CommandLine& c);
  void cmd_bench(const CommandLine& c);
  void cmd_eval(const CommandLine& c);

  // Writing (header comment, "The output").
  void write_line(std::string_view line);
  void write_lines(std::span<const std::string> lines);
  void info_string(std::string_view text);
  // The sinks of a go: they write and read silent_, nothing else.
  EngineSink sink();
  void on_end(const EndRecord& r);

  // Declared before engine_, so that they outlive it: the engine's destructor may still deliver
  // an end record.
  std::ostream& out_;
  ProtocolSeams seams_;
  std::mutex out_m_;
  std::atomic<bool> silent_{false};  // quit read, or the loop destroyed: the sinks write nothing
  bool quit_ = false;
  bool bounded_ = false;             // the last accepted go ends by itself
  int exit_status_ = 0;
  Engine engine_;
};

/// The program `fractal` (src/main.cpp): with arguments, runs them as one command line and then
/// the end of input; without, reads `in` until `quit` or its end. Its exit status.
int run_main(std::span<const std::string_view> args, std::istream& in, std::ostream& out);

}  // namespace fractal

#endif  // FRACTAL_PROTOCOL_HPP
