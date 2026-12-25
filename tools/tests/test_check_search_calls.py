"""Tests of tools/check_search_calls.py: the offenders it must find, planted one at a time, and what
it must leave alone.

The sources here are made up for the tests. Run: python -m unittest discover -s tools/tests
(the copy check's CI job runs it so), or python -m unittest tools/tests/test_check_search_calls.py.
"""
from __future__ import annotations

import importlib.util
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parent.parent / "check_search_calls.py"
spec = importlib.util.spec_from_file_location("check_search_calls", TOOL)
check_search_calls = importlib.util.module_from_spec(spec)
sys.modules["check_search_calls"] = check_search_calls
spec.loader.exec_module(check_search_calls)

# A clean search source: everything a search may do, and comments and strings that name what it
# may not.
CLEAN = """\
// The search never calls classify_moves, legal_moves, keep_legal_moves or can_finish_legally,
// nor outcome() or has_legal_action (spec 6.3), nor count_legal_actions, count_legal_successors
// or list_legal_actions, nor detect_mate(s, d, SearchBudget{}).
/* Nor detect_mate(s, d) without a budget. */
#include "t5d/search.hpp"
#include "t5d/turngen.hpp"
struct Seams {
  t5d::MateResult (*detect_mate)(const t5d::GameState&, t5d::Detector, const t5d::SearchBudget&) = &t5d::detect_mate;
};
int f(const Seams& seams, const t5d::GameState& s, std::uint64_t budget) {
  const char* note = "legal_moves(s) and outcome(s) are not called";
  const auto r = seams.detect_mate(s, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(budget));
  const auto q = t5d::detect_mate(s, t5d::Detector::Hypercuboid,
                                  t5d::SearchBudget::nodes(f(seams, s, budget)));
  const char c = '(';
  int count_legal_moves_here = 1'000;
  t5d::Outcome verdict = t5d::Outcome::Unknown;
  (void)note; (void)c; (void)verdict;
  return count_legal_moves_here + static_cast<int>(r.witness.size() + q.witness.size());
}
"""

OFFENDERS = {
    "include": '#include "t5d/legal.hpp"\n',
    "include with angle brackets": "#  include <t5d/legal.hpp>\n",
    "classify_moves": "void g(const S& s) { t5d::classify_moves(s, out); }\n",
    "legal_moves": "void g(const S& s, MoveList& m) { legal_moves(s, m); }\n",
    "keep_legal_moves": "void g(const S& s, MoveList& m) { t5d::keep_legal_moves(s, m); }\n",
    "can_finish_legally": "bool g(const S& s) { return can_finish_legally(s).value_or(false); }\n",
    "outcome": "auto g(const S& s) { return t5d::outcome(s, t5d::standard_check_ruling()); }\n",
    "has_legal_action": "auto g(const S& s) { return t5d::standard_check_ruling().has_legal_action(s); }\n",
    "detect_mate, two arguments": "auto g(const S& s) { return t5d::detect_mate(s, t5d::Detector::Hypercuboid); }\n",
    "detect_mate, one argument": "auto g(const S& s) { return detect_mate(s); }\n",
    "detect_mate, unlimited": "auto g(const S& s) { return detect_mate(s, d, t5d::SearchBudget::unlimited()); }\n",
    "detect_mate, through a seam, two arguments": "auto g(const S& s) { return seams_.detect_mate(s, d); }\n",
    "detect_mate, nested call as the only argument": "auto g(const S& s) { return detect_mate(pick(s, d, b)); }\n",
    "count_legal_actions": "auto g(const S& s) { return t5d::count_legal_actions(s, 1, d, t5d::SearchBudget::nodes(9)); }\n",
    "count_legal_successors": "auto g(const S& s) { return count_legal_successors(s, 1, d); }\n",
    "list_legal_actions": "auto g(const S& s) { return t5d::list_legal_actions(s, 4); }\n",
    "detect_mate, SearchBudget{}": "auto g(const S& s) { return detect_mate(s, d, SearchBudget{}); }\n",
    "detect_mate, SearchBudget()": "auto g(const S& s) { return detect_mate(s, d, SearchBudget()); }\n",
    "detect_mate, t5d::SearchBudget{}": "auto g(const S& s) { return t5d::detect_mate(s, d, t5d::SearchBudget{ }); }\n",
    "detect_mate, a bare {}": "auto g(const S& s) { return seams_.detect_mate(s, d, {}); }\n",
}


class CheckSearchCalls(unittest.TestCase):
    def test_a_clean_source_passes(self):
        self.assertEqual(check_search_calls.check_text(CLEAN, "clean.cpp"), [])

    def test_each_planted_offender_is_found_on_its_line(self):
        for what, line in OFFENDERS.items():
            with self.subTest(what):
                found = check_search_calls.check_text(CLEAN + line, "planted.cpp")
                self.assertEqual(len(found), 1, found)
                self.assertTrue(found[0].startswith(f"planted.cpp:{CLEAN.count(chr(10)) + 1}:"), found)

    def test_the_repository_sources_pass(self):
        root = TOOL.parent.parent
        for f in check_search_calls.SOURCES:
            with self.subTest(f):
                self.assertTrue((root / f).is_file(), f"{f} is missing")
                self.assertEqual(check_search_calls.check_text((root / f).read_text(encoding="utf-8"), f), [])

    def test_the_list_names_every_library_source_of_the_search(self):
        # Every library file that holds the search or its table (the driver's probe and store,
        # the hint's unpacking) is on the hand-kept list, so none escapes the check.
        root = TOOL.parent.parent
        holders = set()
        for d in ("src", "include/fractal"):
            for f in sorted((root / d).iterdir()):
                if f.suffix in (".cpp", ".hpp") and any(
                        w in f.read_text(encoding="utf-8") for w in ("TranspositionTable", "Search::", "class Search ")):
                    holders.add(f.relative_to(root).as_posix())
        self.assertTrue({"src/search.cpp", "src/tt.cpp", "include/fractal/search.hpp", "include/fractal/tt.hpp"} <= holders, holders)
        self.assertEqual(holders - set(check_search_calls.SOURCES), set())

    def test_the_list_names_every_source_that_drives_the_engine(self):
        # Every library or program file that includes the engine object's header, or the command
        # loop's (which drives the engine), is on the list: the loop and `fractal` reach the
        # search through the engine, so they are held to the same calls.
        root = TOOL.parent.parent
        drivers = set()
        for d in ("src", "include/fractal"):
            for f in sorted((root / d).iterdir()):
                if f.suffix in (".cpp", ".hpp") and any(
                        w in f.read_text(encoding="utf-8") for w in ('"fractal/engine.hpp"', '"fractal/protocol.hpp"')):
                    drivers.add(f.relative_to(root).as_posix())
        self.assertTrue({"src/engine.cpp", "include/fractal/protocol.hpp", "src/protocol.cpp", "src/main.cpp"} <= drivers, drivers)
        self.assertEqual(drivers - set(check_search_calls.SOURCES), set())

    def test_the_command_fails_on_an_offender_and_on_a_missing_source(self):
        with tempfile.TemporaryDirectory() as d:
            good = Path(d) / "good.cpp"
            bad = Path(d) / "bad.cpp"
            good.write_text(CLEAN, encoding="utf-8")
            bad.write_text(CLEAN + OFFENDERS["outcome"], encoding="utf-8")
            run = lambda *files: subprocess.run([sys.executable, str(TOOL), "--root", d, *files], capture_output=True, text=True)
            self.assertEqual(run("good.cpp").returncode, 0)
            failed = run("good.cpp", "bad.cpp")
            self.assertEqual(failed.returncode, 1)
            self.assertIn("bad.cpp:", failed.stdout)
            self.assertEqual(run("good.cpp", "absent.cpp").returncode, 1)


if __name__ == "__main__":
    unittest.main()
