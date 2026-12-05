#!/usr/bin/env python3
"""NM16's self-play slice held to its pin (docs/SPEC.md 12.1, NM16; 11, NE4).

`fractal-selfplay --slice` plays the 40 self-play games with g mod 25 == 0 (the fifth delegate's
condition 12 of 5 December 2026: every 25th game, fixed by rule, never chosen again after a
result), one thread and `nodes N` a turn, never a clock, and prints THE SLICE'S CHECKSUM, which
depends on nothing but the games' settings, the net, the search and the rules engine
(tools/bench/selfplay.hpp). It is the same number on every target, compiler and kernel path, or
NE4 is broken. The number and the settings it was recorded under are pinned in one file,
tools/inventory/selfplay-slice.txt, which this tool reads and records:

  python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db
      runs `fractal-selfplay --slice --no-recheck --records DIR` and passes when the run exits 0
      (every game of the slice ended in a verdict or at the cap, with no fault), its settings are
      the pin's, and its slice checksum is the pin's. Otherwise it prints the run's last lines
      and both, and fails.
  python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db --record
      runs the slice and writes its settings and checksum to the pin. Every change to the search,
      the net, the rules engine or the tool's games moves the checksum; it is recorded again on
      purpose, by this command, with the reason in the gate report. Never by hand. A slice with
      an undecided end or a fault is not recorded (the delegate's condition 12: ask again).

--pin FILE reads or writes another pin (the unit tests use it). Exit status: 0 when the slice
matches the pin (or a pin was recorded); 1 when it does not, or the slice had an undecided end or
a fault; 2 on an error (no pin, a tool that cannot be run or prints no checksum).
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PIN = ROOT / "tools" / "inventory" / "selfplay-slice.txt"

# The slice's arguments, fixed here: the games are the tool's defaults (seed, nodes, caps,
# retries, Hash, the bootstrap net); the recheck of an undecided end is outside the checksum.
ARGUMENTS = ["--slice", "--no-recheck"]

# Generous: the slice takes minutes in a release build, longer on a slow runner.
TIMEOUT_SECONDS = 5400

PIN_HEADER = """\
# The checksum of NM16's self-play slice, the 40 games with g mod 25 == 0, and the settings it was
# recorded under (tools/bench/selfplay.hpp; docs/gates/G1c-selfplay.md). Checked by
# `python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db`.
# Every change to the search, the net, the rules engine or the tool's games moves it: it is then
# recorded again on purpose, by the same command with --record, with the reason in the gate
# report. Never edited by hand.
"""

# The header lines of a run that are its settings (the commit and the machine are not).
SETTING_KEYS = ("net", "seed", "cap", "nodes", "openings", "retries", "budgets", "engine", "verdicts")
SLICE_LINE = re.compile(r"^slice checksum (\d+) over 40 games")
PIN_SLICE = re.compile(r"^slice (\d+)$")
PIN_SETTING = re.compile(r"^setting (\S+) (.*)$")


class SelfplayError(Exception):
    """An error of the run, not a difference: exit status 2."""


def read_pin(path: Path) -> tuple[int, dict[str, str]]:
    """The pinned checksum and settings: one `slice N` line and `setting KEY TEXT` lines."""
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as e:
        raise SelfplayError(f"cannot read the pin {path}: {e}") from e
    slices = []
    settings: dict[str, str] = {}
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        m = PIN_SLICE.match(line)
        if m:
            slices.append(int(m.group(1)))
            continue
        m = PIN_SETTING.match(line)
        if m and m.group(1) in SETTING_KEYS:
            if m.group(1) in settings:
                raise SelfplayError(f"{path}: the setting {m.group(1)} is given twice")
            settings[m.group(1)] = m.group(2)
            continue
        raise SelfplayError(f"{path}: not a line of the pin: {line!r}")
    if len(slices) != 1:
        raise SelfplayError(f"{path}: {len(slices)} slice lines, not 1")
    if set(settings) != set(SETTING_KEYS):
        raise SelfplayError(f"{path}: the settings {sorted(set(SETTING_KEYS) - set(settings))} are missing")
    return slices[0], settings


def write_pin(path: Path, checksum: int, settings: dict[str, str]) -> None:
    lines = [PIN_HEADER]
    for key in SETTING_KEYS:
        lines.append(f"setting {key} {settings[key]}\n")
    lines.append(f"slice {checksum}\n")
    path.write_text("".join(lines), encoding="utf-8", newline="\n")


def settings_of(output: str) -> dict[str, str]:
    """The settings a run printed in its header: `KEY   TEXT` lines, the first of each key."""
    found: dict[str, str] = {}
    for raw in output.splitlines():
        parts = raw.split(None, 1)
        if len(parts) == 2 and parts[0] in SETTING_KEYS and parts[0] not in found:
            found[parts[0]] = parts[1].strip()
    if set(found) != set(SETTING_KEYS):
        raise SelfplayError(f"the run printed no setting {sorted(set(SETTING_KEYS) - set(found))}")
    return found


def checksum_of(output: str) -> int:
    """The slice's checksum the run printed: exactly one `slice checksum N over 40 games` line."""
    found = [int(m.group(1)) for m in (SLICE_LINE.match(l.strip()) for l in output.splitlines()) if m]
    if len(found) != 1:
        raise SelfplayError(f"the run printed {len(found)} slice checksum lines, not 1")
    return found[0]


def run(command: list[str]) -> subprocess.CompletedProcess:
    try:
        return subprocess.run(command, capture_output=True, text=True, timeout=TIMEOUT_SECONDS)
    except (OSError, subprocess.TimeoutExpired) as e:
        raise SelfplayError(f"cannot run {' '.join(command)}: {e}") from e


def tail(done: subprocess.CompletedProcess, n: int = 12) -> str:
    lines = [l for l in done.stdout.splitlines() if not l.startswith("data ")]
    return "\n".join(lines[-n:] + [l for l in done.stderr.splitlines() if l][-5:])


def slice_command(command: list[str], records: str) -> list[str]:
    return command + ARGUMENTS + ["--records", records]


def check(command: list[str], records: str, pin: Path) -> tuple[int, str]:
    want, want_settings = read_pin(pin)
    done = run(slice_command(command, records))
    if done.returncode not in (0, 1):
        raise SelfplayError(f"the slice exited {done.returncode}:\n{tail(done)}")
    got = checksum_of(done.stdout)
    got_settings = settings_of(done.stdout)
    problems = []
    if done.returncode != 0:
        problems.append("a game of the slice ended undecided or had a fault (exit status 1): the delegate's condition 12 says ask "
                        "again")
    for key in SETTING_KEYS:
        if got_settings[key] != want_settings[key]:
            problems.append(f"setting {key}: the run's {got_settings[key]!r}, the pin's {want_settings[key]!r}")
    if got != want:
        problems.append(f"the slice checksum is {got}, the pin {want}")
    if not problems:
        return 0, f"check_selfplay: the slice checksum is {want}, as pinned ({pin.name})"
    report = [tail(done)] + [f"check_selfplay: {p}" for p in problems]
    report.append("check_selfplay: if the change was meant to move it, record it again with --record and give the reason in the "
                  "gate report.")
    return 1, "\n".join(report)


def record(command: list[str], records: str, pin: Path) -> tuple[int, str]:
    done = run(slice_command(command, records))
    if done.returncode == 1:
        return 1, (f"{tail(done)}\ncheck_selfplay: not recorded: a game of the slice ended undecided or had a fault (the "
                   f"delegate's condition 12: ask again)")
    if done.returncode != 0:
        raise SelfplayError(f"the slice exited {done.returncode}:\n{tail(done)}")
    checksum = checksum_of(done.stdout)
    write_pin(pin, checksum, settings_of(done.stdout))
    return 0, f"check_selfplay: recorded the slice checksum {checksum} in {pin}"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--exe", required=True, help="the tool, build/engine/fractal-selfplay")
    parser.add_argument("--records", required=True, help="the t0database records, build/t0db")
    parser.add_argument("--pin", type=Path, default=PIN, help="the pin (default: %(default)s)")
    parser.add_argument("--record", action="store_true", help="record the slice as the pin")
    args = parser.parse_args(argv)
    try:
        status, message = (record if args.record else check)([args.exe], args.records, args.pin)
    except SelfplayError as e:
        print(f"check_selfplay: error: {e}")
        return 2
    print(message)
    return status


if __name__ == "__main__":
    sys.exit(main())
