#!/usr/bin/env python3
"""Run the copied t5d-tests runner and report pass and fail counts per suite.

The copied runner (engine/tests/test_main.cpp) has no suites: a suite here is the
source file a TEST case is defined in, found by reading engine/tests/*.cpp. The runner
itself, and every test, run unchanged. Fractal's own tests (tests/*.cpp) are built
into a second program on the same runner, fractal-tests; run it with --tests-dir tests.

The runner has no way to exclude a test. When the skip list names tests, this script
runs every other selected test by exact name, as name fragments, in batches, and
checks that each batch selects exactly the tests it names (the runner matches
fragments as substrings). Each skipped test must exist; a stale skip list is an error.

The inventory. --inventory FILE names the tests a default run must hold: one line
per suite, "suite<TAB>passed<TAB>skipped". A run whose counts differ fails, so a test
can't drop out of the build, be skipped or be added without the file saying so (spec
3.6). --write-inventory records the file from a run in which nothing failed; read its
diff before committing it. A --long run is not held to the inventory.

Leaving a suite out. --skip-suite FILE (repeatable) leaves out every test the source file
FILE defines: none of them is passed to the program, and the run records the suite as
"0 passed, N skipped". It is for the thread-sanitiser job, which leaves out suites that run
on one thread (docs/gates/G1c-driver.md). Such a run must be held to an inventory of its own
that says so, recorded by --write-inventory with the same --skip-suite options: without
--inventory the option is an error. Before any test runs, the suites left out are held to
that inventory, so that a suite added to the build and named in neither stops the run with a
message, not with a job's timeout; a suite not named is never left out.

The program's output as it arrives. Every line the program prints on its standard output
while it runs tests is printed here as it arrives, under the prefix "| ", flushed line by
line, in order, and batch after batch in a run of several batches, before the table. So a run
stopped from outside (a job's time limit) shows the last case that finished, and what a case
prints reaches the log. The prefix keeps those lines apart from this script's own: no
line of the table, of the inventory check or of the summary below it begins with "| ", so a
reader of the log that anchors a pattern at the start of a line (`^total +\\d+`) never
matches a line the program printed. The names --list prints are not passed through. The
results are still read from those lines, never from the program's exit status. Its standard
error is read beside them, so that neither pipe can fill while the other is read, and is
printed (its last 20,000 characters) only when a test failed, as before.

Usage:
  python tools/run_tests.py --exe build/engine/t5d-tests [--long] [--json out.json]
                            [--tests-dir DIR] [--inventory FILE [--write-inventory]]
                            [--skip-suite FILE]...
Exit status: 0 when every test that ran passed and the inventory holds, 1 otherwise.
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import threading
import time
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Tests of the copied suite that need a program Fractal doesn't build, with the reason
# (docs/gates/G0.md). Fractal's own suite skips nothing in a default run.
COPIED_TESTS = ROOT / "engine" / "tests"
COPIED_SKIP = {
    "measure_exe_turns_on_hand_written_records":
        "runs t5d-measure (not copied: it includes t5d/expand.hpp, spec 3.2) on engine/testdata/turn-width (not copied)",
    "measure_exe_turn_summary_classifies_records":
        "runs t5d-measure (not copied: it includes t5d/expand.hpp, spec 3.2) on engine/testdata/turn-width (not copied)",
    "measure_exe_turn_summary_ranges_at_their_edges":
        "runs t5d-measure (not copied: it includes t5d/expand.hpp, spec 3.2) on engine/testdata/turn-width (not copied)",
}

TEST_DEF = re.compile(r"^\s*TEST\s*\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)", re.M)
RESULT = re.compile(r"^\[( ok |FAIL)\] (\S+)")


def suites_by_name(tests_dir: Path) -> dict[str, str]:
    owner: dict[str, str] = {}
    for f in sorted(tests_dir.glob("*.cpp")):
        for name in TEST_DEF.findall(f.read_text(encoding="utf-8", errors="replace")):
            if name in owner:
                raise SystemExit(f"test {name} is defined in both {owner[name]} and {f.name}")
            owner[name] = f.name
    return owner


def run(exe: str, args: list[str]) -> subprocess.CompletedProcess:
    """Runs the program. A listing (--list) is captured; a run of tests is passed through."""
    if "--list" in args:
        return subprocess.run([exe, *args], capture_output=True, text=True, errors="replace")
    return passed_through([exe, *args])


ECHO = "| "  # the prefix of every line the program printed (the docstring)


def echo(line: str) -> None:
    """Prints one of the program's lines under the prefix, flushed, in a form the output can encode."""
    encoding = getattr(sys.stdout, "encoding", None) or "utf-8"
    text = (ECHO + line).encode(encoding, errors="replace").decode(encoding, errors="replace")
    print(text, flush=True)


def passed_through(command: list[str]) -> subprocess.CompletedProcess:
    """Runs command; prints each line of its standard output as it arrives and keeps it all.

    Standard error is read on a thread of its own, so that the program can't stop on a full
    pipe while this reads the other. The result holds both, as subprocess.run's would."""
    p = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace")
    err: list[str] = []
    reader = threading.Thread(target=lambda: err.append(p.stderr.read()), daemon=True)
    reader.start()
    out: list[str] = []
    for line in p.stdout:
        out.append(line)
        echo(line[:-1] if line.endswith("\n") else line)
    p.stdout.close()
    reader.join()
    p.stderr.close()
    return subprocess.CompletedProcess(command, p.wait(), "".join(out), "".join(err))


def batches(names: list[str], every: list[str], limit: int = 28000) -> list[list[str]]:
    """Split names into batches whose fragments select exactly themselves."""
    def selects(batch: list[str]) -> set[str]:
        return {t for t in every if any(f in t for f in batch)}

    out, cur, size = [], [], 0
    for n in names:
        if cur and size + len(n) + 1 > limit:
            out.append(cur)
            cur, size = [], 0
        cur.append(n)
        size += len(n) + 1
    if cur:
        out.append(cur)
    for b in out:
        extra = selects(b) - set(b)
        if extra:
            raise SystemExit(f"a name fragment also selects {sorted(extra)}: run them separately")
    return out


def check_inventory(inventory: Path, counts: dict[str, tuple[int, int]], quiet: bool = False) -> int:
    """Compare a run's per-suite (passed, skipped) with the recorded inventory.

    quiet: say nothing when they agree (the check made before a --skip-suite run)."""
    if not inventory.is_file():
        print(f"INVENTORY  {inventory}: no such file (record it with --write-inventory)")
        return 1
    want: dict[str, tuple[int, int]] = {}
    for n, line in enumerate(inventory.read_text(encoding="utf-8").splitlines(), 1):
        parts = line.split("\t")
        if len(parts) != 3 or not parts[1].isdigit() or not parts[2].isdigit() or parts[0] in want:
            print(f"INVENTORY  {inventory}:{n}: not 'suite<TAB>passed<TAB>skipped', or a suite twice")
            return 1
        want[parts[0]] = (int(parts[1]), int(parts[2]))
    drift = 0
    for suite in sorted(set(want) | set(counts)):
        if want.get(suite) != counts.get(suite):
            was = "absent" if suite not in want else f"{want[suite][0]} passed, {want[suite][1]} skipped"
            now = "absent" if suite not in counts else f"{counts[suite][0]} passed, {counts[suite][1]} skipped"
            print(f"INVENTORY  {suite}: recorded {was}; this run {now}")
            drift += 1
    if not drift and not quiet:
        print(f"inventory: {len(want)} suites as recorded ({inventory.name})")
    return drift


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--tests-dir", default=str(COPIED_TESTS))
    ap.add_argument("--long", action="store_true", help="also run the long_ cross-checks")
    ap.add_argument("--json", help="write the per-test results here")
    ap.add_argument("--inventory", help="the tests a default run must hold: suite, passed, skipped")
    ap.add_argument("--write-inventory", action="store_true",
                    help="record --inventory from this run instead of checking it")
    ap.add_argument("--skip-suite", action="append", default=[], metavar="FILE",
                    help="leave out every test this source file defines (repeatable); needs --inventory")
    a = ap.parse_args()
    if a.write_inventory and not a.inventory:
        ap.error("--write-inventory needs --inventory FILE")
    if a.write_inventory and a.long:
        ap.error("the inventory is a default run's: not with --long")
    if a.skip_suite and not a.inventory:
        ap.error("--skip-suite needs --inventory FILE: a run that leaves a suite out is held to an "
                 "inventory that says so")
    if a.skip_suite and a.long:
        ap.error("--skip-suite is a default run's: not with --long")
    # The skip list is the copied suite's; a stale entry is an error there.
    listed_skip = COPIED_SKIP if Path(a.tests_dir).resolve() == COPIED_TESTS.resolve() else {}

    exe = Path(a.exe)
    if not exe.is_file() and exe.with_suffix(".exe").is_file():
        exe = exe.with_suffix(".exe")  # Windows: CreateProcess wants the extension
    a.exe = str(exe.resolve())
    owner = suites_by_name(Path(a.tests_dir))
    flag = ["--long"] if a.long else []
    listed = run(a.exe, ["--list", *flag])
    if listed.returncode != 0:
        print(listed.stdout, listed.stderr)
        raise SystemExit("t5d-tests --list failed")
    selected = [ln.strip() for ln in listed.stdout.splitlines() if ln.strip()]
    stale = sorted(n for n in listed_skip if n not in selected)
    if stale:
        raise SystemExit(f"skip list names tests the runner doesn't have: {stale}")
    # What this run skips: the list above, and every test of a suite left out. A copy: the
    # list itself is never changed.
    SKIP = dict(listed_skip)
    left_out: dict[str, int] = {}
    for suite in a.skip_suite:
        names = [n for n in selected if owner.get(n) == suite]
        if not names:
            raise SystemExit(f"--skip-suite {suite}: no selected test is defined in a file of that name "
                             f"under {a.tests_dir}")
        left_out[suite] = len(names)
        for n in names:
            SKIP.setdefault(n, "its suite is left out of this run (--skip-suite)")
    to_run = [n for n in selected if n not in SKIP]
    if a.skip_suite and not a.write_inventory:
        # Before any test runs: what this run would record if every test passed, held to the
        # inventory. A suite the build gained and neither names stops here, with a message.
        would = defaultdict(Counter)
        for n in selected:
            would[owner.get(n, "?")]["skipped" if n in SKIP else "pass"] += 1
        if check_inventory(Path(a.inventory), {s: (c["pass"], c["skipped"]) for s, c in would.items()}, quiet=True):
            print("nothing was run: the suites left out and the inventory do not agree "
                  "(record it again with --write-inventory and the same --skip-suite options, on purpose)")
            return 1

    t0 = time.monotonic()
    outputs = []
    if len(to_run) == len(selected):
        outputs.append(run(a.exe, flag))  # exactly as upstream: no selection at all
    else:
        for b in batches(to_run, selected):
            outputs.append(run(a.exe, [*flag, *b]))
    seconds = time.monotonic() - t0

    status: dict[str, str] = {}
    stderr = []
    for p in outputs:
        stderr.append(p.stderr)
        for line in p.stdout.splitlines():
            m = RESULT.match(line)
            if m:
                status[m.group(2)] = "pass" if m.group(1) == " ok " else "fail"
    missing = [n for n in to_run if n not in status]
    for n in missing:
        status[n] = "not reported"
    for n in SKIP:
        status[n] = "skipped"

    per = defaultdict(Counter)
    for n in selected:
        per[owner.get(n, "?")][status[n]] += 1
    total = Counter(status[n] for n in selected)
    width = max(len(s) for s in per) if per else 10
    print(f"{'suite (source file)':<{width}}  pass  fail  skip")
    for suite in sorted(per):
        c = per[suite]
        print(f"{suite:<{width}}  {c['pass']:4}  {c['fail'] + c['not reported']:4}  {c['skipped']:4}")
    print(f"{'total':<{width}}  {total['pass']:4}  {total['fail'] + total['not reported']:4}  "
          f"{total['skipped']:4}   ({len(selected)} selected, {seconds:.1f} s)")
    for n in listed_skip:
        print(f"skipped {n}: {listed_skip[n]}")
    for suite in sorted(left_out):
        print(f"left out {suite}: {left_out[suite]} tests (--skip-suite)")
    failed = [n for n in selected if status[n] in ("fail", "not reported")]
    for n in failed:
        print(f"FAILED  {n} ({owner.get(n, '?')}): {status[n]}")
    if failed:
        print("".join(stderr)[-20000:], file=sys.stderr)
    if a.json:
        Path(a.json).write_text(json.dumps({
            "selected": len(selected), "seconds": seconds, "long": a.long,
            "tests": [{"name": n, "suite": owner.get(n, "?"), "status": status[n]} for n in selected],
            "skipped": SKIP}, indent=1) + "\n", encoding="utf-8")
    drift = 0
    if a.inventory and not a.long:
        counts = {suite: (c["pass"], c["skipped"]) for suite, c in per.items()}
        inventory = Path(a.inventory)
        if a.write_inventory:
            if failed:
                print("inventory not written: tests failed")
            else:
                inventory.parent.mkdir(parents=True, exist_ok=True)
                inventory.write_bytes("".join(
                    f"{suite}\t{counts[suite][0]}\t{counts[suite][1]}\n" for suite in sorted(counts)).encode("utf-8"))
                print(f"inventory written: {inventory} ({len(counts)} suites, {total['pass']} passed, "
                      f"{total['skipped']} skipped)")
        else:
            drift = check_inventory(inventory, counts)
    return 1 if failed or drift else 0


if __name__ == "__main__":
    sys.exit(main())
