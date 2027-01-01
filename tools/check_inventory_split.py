#!/usr/bin/env python3
"""Hold the inventories of a test suite's parts to the one they divide: every suite's cases run in exactly one.

A sanitiser job that has grown too long for its time limit is divided by suite, in two at first
(docs/gates/G1c-driver.md, a delegate's decision of 6 December 2026) and once more when a half
outgrows its mark (ruling 46 of that report). Each part runs Fractal's suite through
tools/run_tests.py with --skip-suite for the other parts' suites, held to an inventory of its own,
recorded by --write-inventory with the same options. Nothing may fall between them: this check
reads the whole suite's inventory and the parts' and fails unless, for every suite of the whole,

  - one part records it as run whole (the whole inventory's passed and skipped counts) and every
    other as left out (0 passed, every test skipped); or
  - it is named with --neither, and every part records it as left out. These are the suites a
    job leaves out on purpose (the thread-sanitiser job's single-thread search suites, ruling
    37 of that report). They are printed. A suite left out of every part and not named here
    fails, and so does one named here that a part runs.

A suite that two parts run fails too (a new suite named in no skip list runs in all of them
until it is given to one), and so does a part whose suites are not the whole's.

An inventory is tools/run_tests.py's: one line a suite, "suite<TAB>passed<TAB>skipped".

Usage:
  python tools/check_inventory_split.py --whole FILE --part FILE --part FILE [--part FILE]... [--neither SUITE]...
Exit status: 0 when the parts hold every suite exactly once, 1 when they do not, 2 when a
file cannot be read as an inventory or the options are wrong.
"""
from __future__ import annotations

import argparse
import pathlib
import sys


class BadInventory(Exception):
    pass


def read_inventory(path: pathlib.Path) -> dict[str, tuple[int, int]]:
    """suite -> (passed, skipped), as tools/run_tests.py writes it."""
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as e:
        raise BadInventory(f"{path}: {e.strerror or e}") from e
    suites: dict[str, tuple[int, int]] = {}
    for number, line in enumerate(text.splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        cells = line.split("\t")
        if len(cells) != 3:
            raise BadInventory(f"{path}:{number}: expected suite, passed and skipped, tab-separated")
        suite, passed, skipped = cells
        if not passed.isdigit() or not skipped.isdigit():
            raise BadInventory(f"{path}:{number}: passed and skipped must be counts")
        if suite in suites:
            raise BadInventory(f"{path}:{number}: {suite} is given twice")
        suites[suite] = (int(passed), int(skipped))
    if not suites:
        raise BadInventory(f"{path}: no suite")
    return suites


def check(
    whole: dict[str, tuple[int, int]],
    parts: list[dict[str, tuple[int, int]]],
    neither: list[str],
    names: list[str] | None = None,
) -> tuple[list[str], list[list[str]], list[str]]:
    """The problems found, the suites each part runs, and the suites left out of every part by name."""
    if names is None:
        names = [f"part {i + 1}" for i in range(len(parts))]
    problems: list[str] = []
    runs: list[list[str]] = [[] for _ in parts]
    left: list[str] = []
    for part, name in zip(parts, names, strict=True):
        for suite in sorted(set(part) - set(whole)):
            problems.append(f"{name} records {suite}, which the whole inventory does not hold")
        for suite in sorted(set(whole) - set(part)):
            problems.append(f"{name} has no line for {suite}")
    for suite in sorted(set(neither) - set(whole)):
        problems.append(f"--neither names {suite}, which the whole inventory does not hold")
    for suite in sorted(whole):
        if any(suite not in part for part in parts):
            continue
        passed, skipped = whole[suite]
        run_whole = (passed, skipped)
        left_out = (0, passed + skipped)
        given = [part[suite] for part in parts]
        # A suite whose every test is skipped in the whole run reads the same run whole and left out:
        # it is no part's, as it was when there were two.
        running = [i for i, counts in enumerate(given) if counts == run_whole and counts != left_out]
        if any(counts not in (run_whole, left_out) for counts in given):
            told = ", ".join(f"{name} {a} and {b}" for name, (a, b) in zip(names, given, strict=True))
            problems.append(
                f"{suite}: the whole inventory records {passed} passed, {skipped} skipped; {told}: "
                "neither run whole in one part and left out of the others, nor left out of all"
            )
        elif len(running) > 1:
            by = " and ".join(names[i] for i in running)
            problems.append(f"{suite} runs in more than one part, {by}: give it to one (--skip-suite in the others)")
        elif not running and suite not in neither:
            problems.append(f"{suite} is left out of every part and is not named with --neither")
        elif running and suite in neither:
            problems.append(f"--neither names {suite}, but {names[running[0]]} runs it")
        else:
            (runs[running[0]] if running else left).append(suite)
    return problems, runs, left


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--whole", required=True, type=pathlib.Path, help="the whole suite's inventory")
    parser.add_argument("--part", required=True, action="append", type=pathlib.Path, help="a part's inventory (twice or more)")
    parser.add_argument("--neither", action="append", default=[], metavar="SUITE", help="a suite every part leaves out")
    try:
        args = parser.parse_args(argv)
    except SystemExit as e:
        return 2 if e.code else 0
    if len(args.part) < 2:
        print("check_inventory_split: --part is given twice or more", file=sys.stderr)
        return 2
    if len({p.resolve() for p in args.part}) != len(args.part):
        print("check_inventory_split: --part names a file twice", file=sys.stderr)
        return 2
    if len(set(args.neither)) != len(args.neither):
        print("check_inventory_split: --neither names a suite twice", file=sys.stderr)
        return 2
    try:
        whole = read_inventory(args.whole)
        parts = [read_inventory(p) for p in args.part]
    except BadInventory as e:
        print(f"check_inventory_split: {e}", file=sys.stderr)
        return 2
    names = [p.name for p in args.part]
    problems, runs, left = check(whole, parts, args.neither, names)
    for name, suites in zip(names, runs, strict=True):
        cases = sum(whole[s][0] for s in suites)
        print(f"{name}: {len(suites)} suites, {cases} cases: {' '.join(suites)}")
    print(f"left out of every part: {len(left)} suites, {sum(whole[s][0] for s in left)} cases: {' '.join(left)}")
    for problem in problems:
        print(f"PROBLEM {problem}")
    total = sum(passed for passed, _ in whole.values())
    held = sum(whole[s][0] for suites in (*runs, left) for s in suites)
    if problems:
        print(f"check_inventory_split: {len(problems)} problem(s)")
        return 1
    print(
        f"check_inventory_split: {len(whole)} suites and {total} cases of {args.whole.name}, "
        f"each in exactly one part or named as left out ({held} cases held)"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
