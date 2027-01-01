#!/usr/bin/env python3
"""The calls Fractal's search may not make (docs/SPEC.md 6.3, NF13; CLAUDE.md).

The search never calls per-move exact legality, nor the unbudgeted verdict functions: a turn is
legal because the turn generator yielded it, the depth-first detector returned it, or it was
replayed whole and passed the submission test. This check reads the search's sources (SOURCES
below; each later piece of the search adds its own) and fails if any of them

  - includes t5d/legal.hpp;
  - names classify_moves, legal_moves, keep_legal_moves, can_finish_legally or
    has_legal_action, or calls outcome(...);
  - names count_legal_actions, count_legal_successors or list_legal_actions: whole-turn counts
    and listings whose default budget is unlimited, of no use to the search;
  - calls detect_mate without a budget argument (fewer than three arguments), or with an
    unlimited one: SearchBudget::unlimited(), or a default-constructed budget (SearchBudget{},
    SearchBudget(), t5d::SearchBudget{}, or a bare {}), which is as unlimited.

Comments and string literals are blanked first, so a comment may name what the code must not
call. Taking detect_mate's address (a seam's default) is not a call: a call through a pointer
cannot use the declaration's default budget, so it passes all three arguments. A source that is
missing fails the check, so that a renamed file cannot pass by being skipped.

Usage:
  python tools/check_search_calls.py [--root DIR] [FILE ...]
With FILEs, those are checked instead of SOURCES (relative to the root, or absolute).
Exit status 0 when nothing is found, 1 otherwise.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# The search's sources. Later pieces (quiescence, pruning, time, threads) add theirs here. The
# transposition table's are among them: unpack generates moves for the hint the search replays.
# The engine object's drive the search (the time manager, Lazy SMP, the memory setting); the
# time manager's are pure arithmetic on the limits of a `go`, and are held here with them. 5DUCI's
# command loop and the program `fractal` drive the engine object, so the search, through text.
# NM16's self-play tool drives the engine object too, and checks the engine's turns and verdicts
# through the rules engine (its library, tools/bench/selfplay.*, and its program). NM16's mates in
# one (fractal-searchcheck --mates) run the search and ask the rules engine whether its mates are so
# (its library, tools/bench/mates_in_one.*). NN12's tool (fractal-evalshare) runs the search to a
# fixed depth and times its evaluations (its library, tools/bench/evalshare.*, and its program).
SOURCES = [
    "include/fractal/search.hpp",
    "src/search.cpp",
    "include/fractal/tt.hpp",
    "src/tt.cpp",
    "include/fractal/turn_finder.hpp",
    "src/turn_finder.cpp",
    "include/fractal/turn_clauses.hpp",
    "src/turn_clauses.cpp",
    "include/fractal/engine.hpp",
    "src/engine.cpp",
    "include/fractal/timeman.hpp",
    "src/timeman.cpp",
    "include/fractal/protocol.hpp",
    "src/protocol.cpp",
    "src/main.cpp",
    "tools/bench/selfplay.hpp",
    "tools/bench/selfplay.cpp",
    "tools/bench/selfplay_run.cpp",
    "tools/bench/fractal_selfplay.cpp",
    "tools/bench/mates_in_one.hpp",
    "tools/bench/mates_in_one.cpp",
    "tools/bench/evalshare.hpp",
    "tools/bench/evalshare.cpp",
    "tools/bench/fractal_evalshare.cpp",
]

FORBIDDEN_NAMES = [
    # per-move exact legality
    "classify_moves", "legal_moves", "keep_legal_moves", "can_finish_legally",
    # the unbudgeted verdict
    "has_legal_action",
    # whole-turn counts and listings: their default budget is unlimited, and the search has no
    # use for them
    "count_legal_actions", "count_legal_successors", "list_legal_actions",
]
NAME = re.compile(r"\b(" + "|".join(FORBIDDEN_NAMES) + r")\b")
OUTCOME_CALL = re.compile(r"\boutcome\s*\(")
LEGAL_INCLUDE = re.compile(r"^[ \t]*#[ \t]*include[ \t]*[<\"](?:[^>\"]*/)?t5d/legal\.hpp[>\"]", re.M)
DETECT_CALL = re.compile(r"\bdetect_mate\s*\(")
# A default-constructed budget, as unlimited as unlimited(): SearchBudget{}, SearchBudget(),
# with or without the namespace, or a bare {}.
DEFAULT_BUDGET = re.compile(r"(?:(?:::\s*)?(?:t5d\s*::\s*)?SearchBudget\s*(?:\{\s*\}|\(\s*\)))|\{\s*\}")


def blank(text: str) -> tuple[str, str]:
    """The text with comments blanked (first) and with comments and literals blanked (second).

    Blanking keeps every newline, so line numbers stay true. Raw strings, escapes and
    character literals are handled; a digit separator (1'000) is not taken for a literal.
    """
    no_comments: list[str] = []
    no_literals: list[str] = []
    i, n = 0, len(text)

    def keep(s: str, literal: bool) -> None:
        no_comments.append(s)
        no_literals.append("".join(c if c == "\n" else " " for c in s) if literal else s)

    def drop(s: str) -> None:
        b = "".join(c if c == "\n" else " " for c in s)
        no_comments.append(b)
        no_literals.append(b)

    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            drop(text[i:j])
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            drop(text[i:j])
            i = j
        elif c == "R" and text.startswith('R"', i) and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")):
            m = re.match(r'R"([^ ()\\\t\n]{0,16})\(', text[i:])
            if m is None:
                keep(c, False)
                i += 1
                continue
            end = text.find(")" + m.group(1) + '"', i + m.end())
            end = n if end < 0 else end + len(m.group(1)) + 2
            keep(text[i:end], True)
            i = end
        elif c == '"' or (c == "'" and not (i > 0 and text[i - 1].isalnum())):
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            keep(text[i:j], True)
            i = j
        else:
            keep(c, False)
            i += 1
    return "".join(no_comments), "".join(no_literals)


def arguments(code: str, open_paren: int) -> list[str] | None:
    """The top-level arguments of the call whose '(' is at open_paren, or None if unclosed."""
    depth = 0
    args: list[str] = []
    start = open_paren + 1
    for k in range(open_paren, len(code)):
        ch = code[k]
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
            if depth == 0:
                last = code[start:k].strip()
                if last or args:
                    args.append(last)
                return args
        elif ch == "," and depth == 1:
            args.append(code[start:k].strip())
            start = k + 1
    return None


def line_of(text: str, pos: int) -> int:
    return text.count("\n", 0, pos) + 1


def check_text(text: str, name: str) -> list[str]:
    """Every finding in one source's text, as "name:line: what"."""
    found: list[str] = []
    no_comments, code = blank(text)
    for m in LEGAL_INCLUDE.finditer(no_comments):
        found.append(f"{name}:{line_of(text, m.start())}: includes t5d/legal.hpp (per-move exact legality)")
    for m in NAME.finditer(code):
        found.append(f"{name}:{line_of(text, m.start())}: names {m.group(1)}")
    for m in OUTCOME_CALL.finditer(code):
        found.append(f"{name}:{line_of(text, m.start())}: calls outcome() (an unbudgeted verdict)")
    for m in DETECT_CALL.finditer(code):
        args = arguments(code, m.end() - 1)
        where = f"{name}:{line_of(text, m.start())}"
        if args is None:
            found.append(f"{where}: a call of detect_mate that does not close")
        elif len(args) < 3:
            found.append(f"{where}: calls detect_mate without a budget argument")
        elif "unlimited" in args[2]:
            found.append(f"{where}: calls detect_mate with an unlimited budget")
        elif DEFAULT_BUDGET.fullmatch(args[2]):
            found.append(f"{where}: calls detect_mate with a default-constructed (unlimited) budget")
    return found


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=str(ROOT))
    ap.add_argument("files", nargs="*")
    args = ap.parse_args(argv)
    root = Path(args.root)
    files = args.files or SOURCES
    findings: list[str] = []
    for f in files:
        path = Path(f) if Path(f).is_absolute() else root / f
        if not path.is_file():
            findings.append(f"{f}: missing (a search source must exist to be checked)")
            continue
        hits = check_text(path.read_text(encoding="utf-8"), f)
        print(f"{'FAIL' if hits else 'ok  '}     {f}")
        findings.extend(hits)
    for line in findings:
        print(f"  {line}")
    print(f"check_search_calls: {len(files)} search sources, {len(findings)} findings")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
