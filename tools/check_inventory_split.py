#!/usr/bin/env python3
"""Hold two test inventories to the one they divide: every suite's cases run in exactly one.

A sanitiser job that has grown too long for its time limit is divided in two by suite
(docs/gates/G1c-driver.md, a delegate's decision of 6 December 2026). Each half runs Fractal's
suite through tools/run_tests.py with --skip-suite for the other half's suites, held to an
inventory of its own, recorded by --write-inventory with the same options. Nothing may fall
between the two: this check reads the whole suite's inventory and the two halves' and fails
unless, for every suite of the whole,

  - one half records it as run whole (the whole inventory's passed and skipped counts) and the
    other as left out (0 passed, every test skipped); or
  - it is named with --neither, and both halves record it as left out. These are the suites a
    job leaves out on purpose (the thread-sanitiser job's single-thread search suites, ruling
    37 of that report). They are printed. A suite left out of both halves and not named here
    fails, and so does one named here that a half runs.

A suite that both halves run fails too (a new suite named in neither skip list runs in both
until it is given to one), and so does a half whose suites are not the whole's.

An inventory is tools/run_tests.py's: one line a suite, "suite<TAB>passed<TAB>skipped".

Usage:
  python tools/check_inventory_split.py --whole FILE --half FILE --half FILE [--neither SUITE]...
Exit status: 0 when the two halves hold every suite exactly once, 1 when they do not, 2 when a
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
    first: dict[str, tuple[int, int]],
    second: dict[str, tuple[int, int]],
    neither: list[str],
    names: tuple[str, str] = ("the first half", "the second half"),
) -> tuple[list[str], dict[str, list[str]]]:
    """The problems found, and the suites by where they run: "first", "second", "neither"."""
    problems: list[str] = []
    where: dict[str, list[str]] = {"first": [], "second": [], "neither": []}
    for half, name in ((first, names[0]), (second, names[1])):
        for suite in sorted(set(half) - set(whole)):
            problems.append(f"{name} records {suite}, which the whole inventory does not hold")
        for suite in sorted(set(whole) - set(half)):
            problems.append(f"{name} has no line for {suite}")
    for suite in sorted(set(neither) - set(whole)):
        problems.append(f"--neither names {suite}, which the whole inventory does not hold")
    for suite in sorted(whole):
        if suite not in first or suite not in second:
            continue
        passed, skipped = whole[suite]
        run_whole = (passed, skipped)
        left_out = (0, passed + skipped)
        a, b = first[suite], second[suite]
        if a == run_whole and b == left_out and a != b:
            ran = "first"
        elif b == run_whole and a == left_out and a != b:
            ran = "second"
        elif a == left_out and b == left_out:
            ran = "neither"
        elif a == run_whole and b == run_whole:
            problems.append(f"{suite} runs in both halves: give it to one (--skip-suite in the other)")
            continue
        else:
            problems.append(
                f"{suite}: the whole inventory records {passed} passed, {skipped} skipped; "
                f"{names[0]} {a[0]} and {a[1]}, {names[1]} {b[0]} and {b[1]}: "
                "neither run whole in one and left out of the other, nor left out of both"
            )
            continue
        if ran == "neither" and suite not in neither:
            problems.append(f"{suite} is left out of both halves and is not named with --neither")
            continue
        if ran != "neither" and suite in neither:
            problems.append(f"--neither names {suite}, but {names[0] if ran == 'first' else names[1]} runs it")
            continue
        where[ran].append(suite)
    return problems, where


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--whole", required=True, type=pathlib.Path, help="the whole suite's inventory")
    parser.add_argument("--half", required=True, action="append", type=pathlib.Path, help="a half's inventory (twice)")
    parser.add_argument("--neither", action="append", default=[], metavar="SUITE", help="a suite both halves leave out")
    try:
        args = parser.parse_args(argv)
    except SystemExit as e:
        return 2 if e.code else 0
    if len(args.half) != 2:
        print("check_inventory_split: --half is given exactly twice", file=sys.stderr)
        return 2
    if len(set(args.neither)) != len(args.neither):
        print("check_inventory_split: --neither names a suite twice", file=sys.stderr)
        return 2
    try:
        whole = read_inventory(args.whole)
        first = read_inventory(args.half[0])
        second = read_inventory(args.half[1])
    except BadInventory as e:
        print(f"check_inventory_split: {e}", file=sys.stderr)
        return 2
    names = (args.half[0].name, args.half[1].name)
    problems, where = check(whole, first, second, args.neither, names)
    for name, key in ((names[0], "first"), (names[1], "second")):
        cases = sum(whole[s][0] for s in where[key])
        print(f"{name}: {len(where[key])} suites, {cases} cases: {' '.join(where[key])}")
    cases = sum(whole[s][0] for s in where["neither"])
    print(f"left out of both: {len(where['neither'])} suites, {cases} cases: {' '.join(where['neither'])}")
    for problem in problems:
        print(f"PROBLEM {problem}")
    total = sum(passed for passed, _ in whole.values())
    held = sum(whole[s][0] for key in where for s in where[key])
    if problems:
        print(f"check_inventory_split: {len(problems)} problem(s)")
        return 1
    print(
        f"check_inventory_split: {len(whole)} suites and {total} cases of {args.whole.name}, "
        f"each in exactly one half or named as left out ({held} cases held)"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
