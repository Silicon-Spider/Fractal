#!/usr/bin/env python3
"""The bench's signature held to its pin (docs/SPEC.md 11, NE4; 12.1, NM16).

`fractal bench` searches a fixed set of positions with one thread, a fresh table and a node
limit, never a clock, and prints a SIGNATURE that depends on nothing but the positions, the net
and the search (include/fractal/protocol.hpp, "Bench"). It is the same number on every target,
compiler and kernel path, or NE4 is broken. The number is pinned in one file,
tools/inventory/bench-signature.txt, which this tool reads and records:

  python tools/check_bench.py --exe build/engine/fractal
      runs `fractal bench --expect <pin>` and passes when the engine says its signature is the pin
      (its line `bench expect <pin> ok` and exit status 0) and the signature it printed is the pin.
      Otherwise it prints the bench's lines and both numbers, and fails.
  python tools/check_bench.py --exe build/engine/fractal --record
      runs `fractal bench` and writes its signature to the pin. Every change to the search, the
      net, the bench's positions or its limits moves the signature; it is recorded again on
      purpose, by this command, with the reason in the gate report. Never by hand.

--pin FILE reads or writes another pin (the unit tests use it). The kernel path is the engine's
own choice (FRACTAL_SIMD, if set, names it); CI runs the check once per path it holds the engine
to. Exit status: 0 when the signature is the pin (or a pin was recorded); 1 when it is not; 2 on
an error (no pin, an engine that cannot be run or prints no signature).
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PIN = ROOT / "tools" / "inventory" / "bench-signature.txt"

# Generous: the bench takes a few seconds in a release build, longer on a slow runner or path.
TIMEOUT_SECONDS = 900

PIN_HEADER = """\
# The signature of `fractal bench` with its default limits (include/fractal/protocol.hpp, "Bench";
# docs/gates/G1c-protocol.md). Checked by `python tools/check_bench.py --exe build/engine/fractal`.
# Every change to the search, the net, the bench's positions or its limits moves it: it is then
# recorded again on purpose, by `python tools/check_bench.py --exe build/engine/fractal --record`,
# with the reason in the gate report. Never edited by hand.
"""

SIGNATURE_LINE = re.compile(r"^bench signature (\d+)$")
PIN_LINE = re.compile(r"^signature (\d+)$")


class BenchError(Exception):
    """An error of the run, not a difference: exit status 2."""


def read_pin(path: Path) -> int:
    """The pinned signature: the one line `signature N` of the file, comments (#) and blank lines
    aside."""
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as e:
        raise BenchError(f"cannot read the pin {path}: {e}") from e
    found = []
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        m = PIN_LINE.match(line)
        if not m:
            raise BenchError(f"{path}: not a line of the pin: {line!r}")
        found.append(int(m.group(1)))
    if len(found) != 1:
        raise BenchError(f"{path}: {len(found)} signature lines, not 1")
    return found[0]


def write_pin(path: Path, signature: int) -> None:
    path.write_text(PIN_HEADER + f"signature {signature}\n", encoding="utf-8", newline="\n")


def signature_of(output: str) -> int:
    """The signature the bench printed: exactly one `bench signature N` line."""
    found = [int(m.group(1)) for m in (SIGNATURE_LINE.match(l.strip()) for l in output.splitlines()) if m]
    if len(found) != 1:
        raise BenchError(f"the bench printed {len(found)} signature lines, not 1")
    return found[0]


def run(command: list[str]) -> subprocess.CompletedProcess:
    try:
        return subprocess.run(command, capture_output=True, text=True, timeout=TIMEOUT_SECONDS)
    except (OSError, subprocess.TimeoutExpired) as e:
        raise BenchError(f"cannot run {' '.join(command)}: {e}") from e


def check(command: list[str], pin: Path) -> tuple[int, str]:
    """Runs `<command> bench --expect <pin>`: (exit status, message)."""
    want = read_pin(pin)
    done = run(command + ["bench", "--expect", str(want)])
    ok_line = f"bench expect {want} ok"
    lines = [l.strip() for l in done.stdout.splitlines()]
    try:
        printed = signature_of(done.stdout)
        got = str(printed)
    except BenchError as e:
        printed = None
        got = f"not printed ({e})"
    # Both: the engine says the pin is its signature, and the signature it printed is the pin.
    if done.returncode == 0 and ok_line in lines and printed == want:
        return 0, f"check_bench: the signature is {want}, as pinned ({pin.name})"
    report = [done.stdout.rstrip(), done.stderr.rstrip()]
    report.append(f"check_bench: the signature is {got}, the pin {want} ({pin.name}); exit status "
                  f"{done.returncode}. If the change was meant to move it, record it again with --record "
                  f"and give the reason in the gate report.")
    return 1, "\n".join(r for r in report if r)


def record(command: list[str], pin: Path) -> tuple[int, str]:
    """Runs `<command> bench` and writes its signature to the pin."""
    done = run(command + ["bench"])
    if done.returncode != 0:
        raise BenchError(f"the bench exited {done.returncode}:\n{done.stdout}{done.stderr}")
    signature = signature_of(done.stdout)
    write_pin(pin, signature)
    return 0, f"check_bench: recorded the signature {signature} in {pin}"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--exe", required=True, help="the engine, build/engine/fractal")
    parser.add_argument("--pin", type=Path, default=PIN, help="the pin (default: %(default)s)")
    parser.add_argument("--record", action="store_true", help="record the signature as the pin")
    args = parser.parse_args(argv)
    try:
        status, message = (record if args.record else check)([args.exe], args.pin)
    except BenchError as e:
        print(f"check_bench: error: {e}")
        return 2
    print(message)
    return status


if __name__ == "__main__":
    sys.exit(main())
