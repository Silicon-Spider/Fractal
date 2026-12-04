"""Tests of tools/copy_check.py (decision NR8): what it must find, and what it must leave alone.

The sources here are made up for the tests: nothing is fetched, and no engine's code is read.
Run: python -m unittest discover -s tools/tests -t .
"""
from __future__ import annotations

import importlib.util
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parent.parent / "copy_check.py"
spec = importlib.util.spec_from_file_location("copy_check", TOOL)
copy_check = importlib.util.module_from_spec(spec)
sys.modules["copy_check"] = copy_check
spec.loader.exec_module(copy_check)

# An "engine" that exists only here.
THEIRS = """\
int evaluate_position(const Board& board, int depth) {
  int total = 0;
  for (int square = 0; square < 64; ++square) {
    const Piece piece = board.at(square);
    if (piece.empty()) continue;
    total += piece_value(piece) * (piece.white() ? 1 : -1);
    total += mobility_table[piece.kind()][count_moves(board, square)];
    if (depth > 2 && board.attacked(square)) total -= hanging_penalty(piece, depth);
  }
  return total + tempo_bonus(board.side_to_move());
}
"""
# The same lines, pasted: indented otherwise, with comments added.
PASTED = """\
// our evaluation
int evaluate_position(const Board& board, int depth) {
    int total = 0;   /* running sum */
    for (int square = 0; square < 64; ++square) {
        const Piece piece = board.at(square);
        if (piece.empty()) continue;   // nothing here
        total += piece_value(piece) * (piece.white() ? 1 : -1);
        total += mobility_table[piece.kind()][count_moves(board, square)];
        if (depth > 2 && board.attacked(square)) total -= hanging_penalty(piece, depth);
    }
    return total + tempo_bonus(board.side_to_move());
}
"""
# The same code with every name changed and the lines broken otherwise.
RENAMED = """\
int score_of(const Grid& grid, int ply) {
  int sum = 0;
  for (int cell = 0; cell < 64; ++cell) {
    const Man man = grid.at(cell);
    if (man.none())
      continue;
    sum += worth(man) * (man.light() ? 1 : -1);
    sum += reach[man.type()][moves_from(grid, cell)];
    if (ply > 2 && grid.hit(cell))
      sum -= loose(man, ply);
  }
  return sum + first_move(grid.mover());
}
"""
OURS = """\
std::string join(const std::vector<std::string>& parts, char between) {
  std::string out;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (i != 0) out.push_back(between);
    out.append(parts[i]);
  }
  return out;
}
bool starts_with(std::string_view text, std::string_view prefix) {
  return text.size() >= prefix.size() && text.substr(0, prefix.size()) == prefix;
}
"""
LONG = ("  const double blended = (opening_weight * static_cast<double>(opening_score) + "
        "endgame_weight * static_cast<double>(endgame_score)) / static_cast<double>(opening_weight + endgame_weight);\n")
PY_THEIRS = """\
def backup(node, value, discount):
    while node is not None:
        node.visits += 1
        node.total += value
        node.best = max(node.best, value) if node.visits > 1 else value
        value = -value * discount
        if node.parent is not None and node.parent.virtual_loss > 0:
            node.parent.virtual_loss -= 1
        node = node.parent
    return value
"""
PY_RENAMED = """\
def climb(leaf, score, decay):
    # walk to the root
    while leaf is not None:
        leaf.count += 1
        leaf.sum += score
        leaf.top = max(leaf.top, score) if leaf.count > 1 else score
        score = -score * decay
        if leaf.up is not None and leaf.up.pending > 0:
            leaf.up.pending -= 1
        leaf = leaf.up
    return score
"""


def kinds(report) -> list[tuple[str, str, str]]:
    return [(f.kind, f.path, f.source) for f in report.findings]


class Matching(unittest.TestCase):
    def test_a_paste_is_found_through_spacing_and_comments(self):
        report = copy_check.compare({"engine/eval.cpp": PASTED}, {"them": {"src/eval.cpp": THEIRS}})
        self.assertIn(("lines", "engine/eval.cpp", "them"), kinds(report))
        found = next(f for f in report.findings if f.kind == "lines")
        self.assertEqual((found.first, found.last), (2, 11))  # the pasted lines, as numbered in our file
        self.assertEqual((found.source_path, found.source_first, found.source_last), ("src/eval.cpp", 1, 10))

    def test_a_paste_with_the_names_changed_is_found_by_its_tokens(self):
        report = copy_check.compare({"engine/eval.cpp": RENAMED}, {"them": {"src/eval.cpp": THEIRS}})
        self.assertEqual(kinds(report), [("tokens", "engine/eval.cpp", "them")])
        self.assertGreaterEqual(report.findings[0].size, 60)

    def test_code_of_our_own_is_not_found(self):
        report = copy_check.compare({"engine/text.cpp": OURS}, {"them": {"src/eval.cpp": THEIRS}})
        self.assertEqual(report.findings, [])
        self.assertEqual((report.files, report.source_files), (1, {"them": 1}))

    def test_five_lines_and_fifty_nine_tokens_are_under_the_limits(self):
        steps = [f"counter_{name} += step_{name};\n" for name in "alpha beta gamma delta epsilon zeta".split()]
        five, six = "".join(steps[:5]), "".join(steps)  # lines of logic of four tokens each
        report = copy_check.compare({"engine/steps.cpp": five}, {"them": {"src/steps.cpp": six}})
        self.assertEqual(report.findings, [])
        report = copy_check.compare({"engine/steps.cpp": six}, {"them": {"src/steps.cpp": six}})
        self.assertEqual([f.kind for f in report.findings], ["lines"])
        # Tokens: one fewer than the limit matches nothing, the limit itself does.
        lexed = copy_check.lex(RENAMED, "c")
        limits = copy_check.Limits()
        self.assertEqual(copy_check.keys(copy_check.Lexed(lexed.tokens[:limits.tokens - 1], lexed.token_line[:limits.tokens - 1], [], []),
                                         limits, mine=True)["tokens"], [])
        self.assertEqual(len(copy_check.keys(copy_check.Lexed(lexed.tokens[:limits.tokens], lexed.token_line[:limits.tokens], [], []),
                                             limits, mine=True)["tokens"]), 1)

    def test_one_long_line_is_found(self):
        report = copy_check.compare({"engine/blend.cpp": "double f() {\n" + LONG + "  return blended;\n}\n"},
                                    {"them": {"src/blend.cpp": "double g() {\n  int unrelated = 1;\n" + LONG + "}\n"}})
        self.assertEqual(kinds(report), [("line", "engine/blend.cpp", "them")])
        self.assertEqual((report.findings[0].first, report.findings[0].source_first), (2, 3))

    def test_a_run_of_tokens_two_engines_share_is_nobodys(self):
        # Names changed, so only the tokens match - and two engines hold them: idiom, not reported.
        report = copy_check.compare({"engine/eval.cpp": RENAMED},
                                    {"them": {"src/eval.cpp": THEIRS}, "others": {"lib/eval.cc": THEIRS}})
        self.assertEqual(report.findings, [])
        self.assertGreater(report.common, 0)

    def test_an_exact_match_is_reported_whoever_else_holds_it(self):
        # One engine often carries another's code: a paste of the text itself is reported all the same,
        # against the first source that holds it, with the other engine named.
        report = copy_check.compare({"engine/eval.cpp": PASTED},
                                    {"them": {"src/eval.cpp": THEIRS}, "others": {"lib/eval.cc": THEIRS}})
        exact = [f for f in report.findings if f.kind == "lines"]
        self.assertEqual([(f.source, f.also) for f in exact], [("them", ("others",))])
        self.assertIn("also in others", exact[0].shown())
        self.assertNotIn("tokens", [f.kind for f in report.findings])  # the shared tokens stay unreported
        long = "double f() {\n" + LONG + "  return blended;\n}\n"
        report = copy_check.compare({"engine/blend.cpp": long}, {"them": {"a.cpp": long}, "others": {"b.cpp": long}})
        self.assertEqual([(f.kind, f.source, f.also) for f in report.findings], [("line", "them", ("others",))])

    def test_two_commits_of_one_engine_are_one_owner(self):
        sources = {"them": {"src/eval.cpp": THEIRS}, "them-earlier": {"old/eval.cpp": THEIRS}}
        report = copy_check.compare({"engine/eval.cpp": PASTED}, sources, engines={"them": "them", "them-earlier": "them"})
        self.assertEqual(report.common, 0)
        self.assertEqual({f.source for f in report.findings}, {"them"})  # reported once, against the first of them
        self.assertIn("lines", [f.kind for f in report.findings])

    def test_python_is_read_too(self):
        report = copy_check.compare({"trainer/tree.py": PY_RENAMED}, {"them": {"search/tree.py": PY_THEIRS}})
        self.assertEqual(kinds(report), [("tokens", "trainer/tree.py", "them")])

    def test_a_run_that_only_repeats_itself_is_not_a_token_match(self):
        fields = "struct Counts {\n" + "".join(f"  std::uint64_t {name} = 0;\n" for name in
                                               "alpha beta gamma delta epsilon zeta eta theta iota kappa lamda mu nu xi".split()) + "};\n"
        theirs = "struct Tally {\n" + "".join(f"  std::uint64_t {name} = 0;\n" for name in
                                              "one two three four five six seven eight nine ten eleven twelve thirteen fourteen".split()) + "};\n"
        report = copy_check.compare({"engine/counts.hpp": fields}, {"them": {"src/tally.h": theirs}})
        self.assertEqual(report.findings, [])
        # The same fields under the same names are the same lines, and that is found.
        report = copy_check.compare({"engine/counts.hpp": theirs}, {"them": {"src/tally.h": theirs}})
        self.assertEqual([f.kind for f in report.findings], ["lines"])

    def test_text_a_copied_file_still_holds_is_its_sources_own(self):
        # A file copied from "them" holds lines that another, uncopied file of theirs holds too.
        mine = "// header added here\n" + PASTED
        lines = set(range(2, len(mine.splitlines()) + 1))  # every line but the header is the copy's own text
        kept = copy_check.compare({"engine/eval.cpp": mine}, {"them": {"tools/other.cpp": THEIRS}},
                                  unchanged={"them": {"engine/eval.cpp": lines}})
        self.assertEqual(kept.findings, [])
        self.assertGreater(kept.own_text, 0)
        # Once those lines are ours (changed since the copy), the match is a finding.
        ours = copy_check.compare({"engine/eval.cpp": mine}, {"them": {"tools/other.cpp": THEIRS}},
                                  unchanged={"them": {"engine/eval.cpp": {1}}})
        self.assertIn("lines", [f.kind for f in ours.findings])
        # And another source is not excused by it.
        other = copy_check.compare({"engine/eval.cpp": mine}, {"others": {"tools/other.cpp": THEIRS}},
                                   unchanged={"them": {"engine/eval.cpp": lines}})
        self.assertIn("lines", [f.kind for f in other.findings])

    def test_unchanged_lines_are_the_ones_still_in_the_source(self):
        theirs = "a\nb\nc\nd\n"
        mine = "header\na\nb\nX\nd\n"
        self.assertEqual(copy_check.unchanged_lines(mine, theirs), {2, 3, 5})

    def test_a_waiver_names_the_lines_as_they_stand(self):
        report = copy_check.compare({"engine/eval.cpp": PASTED}, {"them": {"src/eval.cpp": THEIRS}})
        finding = next(f for f in report.findings if f.kind == "lines")
        first = finding.identity(PASTED.splitlines())
        self.assertEqual(first, finding.identity(PASTED.splitlines()))
        self.assertNotEqual(first, finding.identity(PASTED.replace("total", "sum").splitlines()))


def git(*args: str, cwd: Path) -> str:
    done = subprocess.run(["git", "-c", "user.name=test", "-c", "user.email=test@example.invalid", "-c", "commit.gpgsign=false",
                           *args], cwd=cwd, capture_output=True, text=True, check=True)
    return done.stdout.strip()


class WholeRuns(unittest.TestCase):
    """The tool as it is run: a made-up repository and a made-up source, each a git repository of its own."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        base = Path(self.folder.name)
        self.repo, self.theirs, self.cache = base / "repo", base / "theirs", base / "cache"
        for where in (self.repo, self.theirs):
            where.mkdir()
            git("init", "-q", cwd=where)
        (self.theirs / "src").mkdir()
        (self.theirs / "src" / "eval.cpp").write_text(THEIRS, encoding="utf-8", newline="\n")
        git("add", "-A", cwd=self.theirs)
        git("commit", "-q", "-m", "theirs", cwd=self.theirs)
        self.commit = git("rev-parse", "HEAD", cwd=self.theirs)
        (self.repo / "engine").mkdir()
        (self.repo / "PROVENANCE.md").write_text("# Provenance\n", encoding="utf-8")
        self.config = self.repo / "copy_check.toml"
        self.write_config()

    def write_config(self, extra: str = "", commit: str | None = None) -> None:
        self.config.write_text(f'[[source]]\nname = "them"\nurl = "{self.theirs.as_posix()}"\n'
                               f'commit = "{commit or self.commit}"\n{extra}', encoding="utf-8")

    def run_tool(self, *args: str) -> tuple[int, str]:
        done = subprocess.run([sys.executable, str(TOOL), "--root", str(self.repo), "--config", str(self.config),
                               "--cache", str(self.cache), *args], capture_output=True, text=True)
        return done.returncode, done.stdout + done.stderr

    def put(self, text: str) -> None:
        (self.repo / "engine" / "eval.cpp").write_text(text, encoding="utf-8", newline="\n")
        git("add", "-A", cwd=self.repo)

    def test_a_clean_tree_passes_and_a_paste_fails(self):
        self.put(OURS)
        status, said = self.run_tool()
        self.assertEqual(status, 0, said)
        self.assertIn("0 match(es) to settle", said)
        self.put(RENAMED)
        status, said = self.run_tool()
        self.assertEqual(status, 1, said)
        self.assertIn("MATCH  engine/eval.cpp", said)
        self.assertIn("them src/eval.cpp", said)
        for line in THEIRS.splitlines():  # where the match is, never what it is
            if len(line.strip()) > 12:
                self.assertNotIn(line.strip(), said)

    def test_a_waiver_excuses_its_match_and_only_while_it_matches(self):
        self.put(RENAMED)
        _, said = self.run_tool()
        identity = said.split("  id ")[1].split()[0]
        self.write_config(f'[[waiver]]\nid = "{identity}"\npath = "engine/eval.cpp"\nreason = "made up for the test"\n')
        status, said = self.run_tool()
        self.assertEqual(status, 0, said)
        self.assertIn("waived", said)
        self.write_config(f'[[waiver]]\nid = "{identity}"\npath = "engine/eval.cpp"\nreason = ""\n')
        self.assertEqual(self.run_tool()[0], 1)  # a waiver with no reason excuses nothing
        self.write_config(f'[[waiver]]\nid = "{identity}"\npath = "engine/eval.cpp"\nreason = "made up for the test"\n')
        self.put(OURS)  # the code was rewritten: the waiver now excuses nothing
        status, said = self.run_tool()
        self.assertEqual(status, 1, said)
        self.assertIn("excuses nothing", said)

    def test_a_source_that_cannot_be_read_fails_the_run(self):
        self.put(OURS)
        status, said = self.run_tool("--offline")
        self.assertEqual(status, 1, said)
        self.assertIn("--offline forbids fetching", said)
        self.assertEqual(self.run_tool()[0], 0)  # fetched
        self.assertEqual(self.run_tool("--offline")[0], 0)  # and now in the cache
        self.write_config(commit="0" * 40)
        status, said = self.run_tool()
        self.assertEqual(status, 1, said)
        self.assertIn("PROBLEM them", said)

    def test_a_cache_that_holds_another_commit_is_refused(self):
        self.put(OURS)
        self.assertEqual(self.run_tool()[0], 0)
        (held,) = [d for d in self.cache.iterdir() if d.is_dir()]
        (held / "src" / "eval.cpp").write_text(OURS, encoding="utf-8", newline="\n")  # the cache is tampered with
        git("commit", "-q", "-a", "-m", "not the pin", cwd=held)
        status, said = self.run_tool("--offline")
        self.assertEqual(status, 1, said)
        self.assertIn("not the pinned", said)

    def test_the_directory_that_holds_the_submodules_is_left_out(self):
        # The oracle harness is across the boundary: this tool reads nothing under the top-level
        # directory that holds the pinned submodules, and so reports nothing there.
        self.put(OURS)
        (self.repo / "fixtures" / "drivers").mkdir(parents=True)
        (self.repo / "fixtures" / "drivers" / "driver.cpp").write_text(THEIRS, encoding="utf-8", newline="\n")
        git("add", "-A", cwd=self.repo)
        status, said = self.run_tool()
        self.assertEqual(status, 1, said)  # no submodule there yet: an ordinary directory, and read
        self.assertIn("MATCH  fixtures/drivers/driver.cpp", said)
        git("update-index", "--add", "--cacheinfo", f"160000,{self.commit},fixtures/third_party/them", cwd=self.repo)
        status, said = self.run_tool()
        self.assertEqual(status, 0, said)
        self.assertIn("1 files of this repository", said)
        # A submodule under a second directory would take that directory out too, without a word: refused.
        git("update-index", "--add", "--cacheinfo", f"160000,{self.commit},engine/vendored/them", cwd=self.repo)
        status, said = self.run_tool()
        self.assertEqual(status, 1, said)
        self.assertIn("more than one top-level directory", said)

    def test_the_cache_may_not_be_inside_the_repository(self):
        self.put(OURS)
        done = subprocess.run([sys.executable, str(TOOL), "--root", str(self.repo), "--config", str(self.config),
                               "--cache", str(self.repo / "cache")], capture_output=True, text=True)
        self.assertEqual(done.returncode, 1)
        self.assertIn("inside the repository", done.stderr)

    def test_a_copied_file_is_held_only_to_what_fractal_changed_in_it(self):
        # "them" plays Temporal-5D here: engine/eval.cpp was copied from it, and its tools/other.cpp was not.
        (self.theirs / "engine").mkdir()
        (self.theirs / "tools").mkdir()
        (self.theirs / "engine" / "eval.cpp").write_text(THEIRS, encoding="utf-8", newline="\n")
        (self.theirs / "engine" / "tree.py").write_text(PY_THEIRS, encoding="utf-8", newline="\n")
        (self.theirs / "tools" / "other.cpp").write_text("// their other tool\n" + THEIRS, encoding="utf-8", newline="\n")
        git("rm", "-q", "-r", "src", cwd=self.theirs)
        git("add", "-A", cwd=self.theirs)
        git("commit", "-q", "-m", "as the copy's source", cwd=self.theirs)
        commit = git("rev-parse", "HEAD", cwd=self.theirs)
        (self.repo / "PROVENANCE.md").write_text(
            "## Copied files\n\n| File | Kind | Bytes | SHA-256 | Why |\n| --- | --- | --- | --- | --- |\n"
            f"| `engine/eval.cpp` | header | 1 | `{'0' * 64}` | made up |\n"
            f"| `engine/tree.py` | header | 1 | `{'0' * 64}` | made up |\n", encoding="utf-8")
        self.write_config("uncopied_only = true\n", commit=commit)
        (self.repo / "engine" / "tree.py").write_text("# provenance header\n" + PY_THEIRS, encoding="utf-8", newline="\n")
        self.put("// provenance header\n" + THEIRS)
        status, said = self.run_tool()
        self.assertEqual(status, 0, said)
        self.assertIn("inside copied text left as it was", said)
        # Code of ours that repeats a copied file is not held against the source: only its uncopied files are read.
        (self.repo / "engine" / "tree_again.py").write_text(PY_THEIRS, encoding="utf-8", newline="\n")
        git("add", "-A", cwd=self.repo)
        status, said = self.run_tool()
        self.assertEqual(status, 0, said)
        self.assertIn("them (1 files)", said)
        (self.repo / "tools").mkdir()
        (self.repo / "tools" / "ours.cpp").write_text(THEIRS, encoding="utf-8", newline="\n")  # a new file of ours
        git("add", "-A", cwd=self.repo)
        status, said = self.run_tool()
        self.assertEqual(status, 1, said)
        self.assertIn("MATCH  tools/ours.cpp", said)
        self.assertIn("them tools/other.cpp", said)


if __name__ == "__main__":
    unittest.main()
