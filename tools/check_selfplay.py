#!/usr/bin/env python3
"""NM16's self-play slice and the short run, each held to its pin (docs/SPEC.md 12.1, NM16; 11, NE4).

`fractal-selfplay --slice` plays the 40 self-play games with g mod 25 == 0 (the fifth delegate's
condition 12 of 5 December 2026: every 25th game, fixed by rule, never chosen again after a
result), one thread and `nodes N` a turn, never a clock, and prints THE SLICE'S CHECKSUM, which
depends on nothing but the games' settings, the net, the search and the rules engine
(tools/bench/selfplay.hpp). It is the same number on every target, compiler and kernel path, or
NE4 is broken. The number and the settings it was recorded under are pinned in one file,
tools/inventory/selfplay-slice.txt, which this tool reads and records.

THE SHORT RUN is the same forty games to 60 boards: `--slice --no-recheck --cap-boards 60`, every
other setting the tool's default (the eighth delegate's decision of 6 December 2026). It is CI's
run on every push. It is not NM16's slice: what a game does past 60 boards is not in it, and its
checksum counts for nothing of NM16's. Each record of the short run is the opening part of the
same game's record at the slice's cap. Its number and settings are pinned in a second file,
tools/inventory/selfplay-slice-short.txt, with a line `beside N`: the slice's checksum from the
same recording. The two pins hold the same setting keys, so a run at one cap fails against the
other pin on its `cap` line. The 60 is SHORT_CAP_BOARDS below; no flag sets it.

  python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db
      runs `fractal-selfplay --slice --no-recheck --records DIR` and passes when the run exits 0
      (every game of the slice ended in a verdict or at the cap, with no fault), its settings are
      the pin's, its slice checksum is the pin's, and the short pin's `beside` line is the slice
      pin's checksum. Otherwise it prints the run's last lines and both, and fails.
  python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db --short
      runs the short run and holds it to the short pin under the same rule: the run exits 0, its
      settings are the short pin's, its slice checksum is the short pin's, and the short pin's
      `beside` line is the slice pin's checksum. It is a check only.
  python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db --record
      runs the slice, then the short run, and writes both pins, or neither: when either run exits
      non-zero, prints no checksum line or errors, nothing is written. Every change to the
      search, the net, the rules engine or the tool's games moves the checksums; they are
      recorded again on purpose, by this command, with the reason in the gate report. Never by
      hand. A run with an undecided end or a fault is not recorded (the delegate's condition 12:
      ask again). The short pin is never recorded alone: `--short --record` is refused. So the
      short pin can never be refreshed while the slice's is left as it was, nor the other way
      round, and both checks fail when the pair does not agree.

Both checks read both pins: a pin that is missing or cannot be read is an error, in either check.
--pin FILE and --short-pin FILE read or write other pins (the unit tests use them). --timeout
SECONDS is this tool's limit for one run (default 5400); a run that goes past it is an error.
Exit status: 0 when the run matches its pin and the pins agree (or both pins were recorded); 1
when it does not, or the run had an undecided end or a fault; 2 on an error (no pin, a tool that
cannot be run, runs past the limit or prints no checksum, or `--short --record`).
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PIN = ROOT / "tools" / "inventory" / "selfplay-slice.txt"
SHORT_PIN = ROOT / "tools" / "inventory" / "selfplay-slice-short.txt"

# The slice's arguments, fixed here: the games are the tool's defaults (seed, nodes, caps,
# retries, Hash, the bootstrap net); the recheck of an undecided end is outside the checksum.
ARGUMENTS = ["--slice", "--no-recheck"]

# The short run's cap in boards (the eighth delegate's decision of 6 December 2026). Fixed here;
# no flag sets it.
SHORT_CAP_BOARDS = 60
SHORT_ARGUMENTS = ARGUMENTS + ["--cap-boards", str(SHORT_CAP_BOARDS)]

# Generous: the slice takes minutes in a release build, longer on a slow runner. --timeout sets
# another limit for one run.
TIMEOUT_SECONDS = 5400

PIN_HEADER = """\
# The checksum of NM16's self-play slice, the 40 games with g mod 25 == 0, and the settings it was
# recorded under (tools/bench/selfplay.hpp; docs/gates/G1c-selfplay.md). Checked by
# `python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db`.
# Every change to the search, the net, the rules engine or the tool's games moves it: it is then
# recorded again on purpose, by the same command with --record, with the reason in the gate
# report. Never edited by hand.
"""

SHORT_PIN_HEADER = """\
# The checksum of the short run, the 40 games with g mod 25 == 0 played to 60 boards
# (`--cap-boards 60`), and the settings it was recorded under (tools/check_selfplay.py;
# docs/gates/G1c-selfplay.md). CI's build jobs run it on every push:
# `python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db --short`.
# It is not NM16's slice: what a game does past 60 boards is not in it. NM16's slice is pinned in
# tools/inventory/selfplay-slice.txt; the line `beside` is that pin's checksum from the same
# recording. Recorded only by `--record`, which records the slice and this pin together. Never
# edited by hand.
"""

# The header lines of a run that are its settings (the commit and the machine are not).
SETTING_KEYS = ("net", "seed", "cap", "nodes", "openings", "retries", "budgets", "engine", "verdicts")
SLICE_LINE = re.compile(r"^slice checksum (\d+) over 40 games")
PIN_SLICE = re.compile(r"^slice (\d+)$")
PIN_BESIDE = re.compile(r"^beside (\d+)$")
PIN_SETTING = re.compile(r"^setting (\S+) (.*)$")


@dataclass(frozen=True)
class Run:
    """One of the two pinned runs: its name in every message, its arguments and its pin's header."""
    name: str
    arguments: tuple[str, ...]
    header: str


SLICE = Run("the slice", tuple(ARGUMENTS), PIN_HEADER)
SHORT = Run("the short run", tuple(SHORT_ARGUMENTS), SHORT_PIN_HEADER)


class SelfplayError(Exception):
    """An error of the run, not a difference: exit status 2."""


def parse_pin(path: Path, beside: bool) -> tuple[int, dict[str, str], int | None]:
    """A pin's `slice N` line, its `setting KEY TEXT` lines and, in the short pin only, its `beside N` line."""
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as e:
        raise SelfplayError(f"cannot read the pin {path}: {e}") from e
    slices = []
    besides = []
    settings: dict[str, str] = {}
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        m = PIN_SLICE.match(line)
        if m:
            slices.append(int(m.group(1)))
            continue
        m = PIN_BESIDE.match(line)
        if m and beside:
            besides.append(int(m.group(1)))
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
    if beside and len(besides) != 1:
        raise SelfplayError(f"{path}: {len(besides)} beside lines, not 1")
    if set(settings) != set(SETTING_KEYS):
        raise SelfplayError(f"{path}: the settings {sorted(set(SETTING_KEYS) - set(settings))} are missing")
    return slices[0], settings, (besides[0] if beside else None)


def read_pin(path: Path) -> tuple[int, dict[str, str]]:
    """The slice's pinned checksum and settings: one `slice N` line and `setting KEY TEXT` lines."""
    checksum, settings, _ = parse_pin(path, beside=False)
    return checksum, settings


def read_short_pin(path: Path) -> tuple[int, dict[str, str], int]:
    """The short run's pinned checksum and settings, and the slice's checksum it was recorded beside."""
    checksum, settings, beside = parse_pin(path, beside=True)
    assert beside is not None
    return checksum, settings, beside


def pin_text(header: str, checksum: int, settings: dict[str, str], beside: int | None = None) -> str:
    lines = [header]
    for key in SETTING_KEYS:
        lines.append(f"setting {key} {settings[key]}\n")
    lines.append(f"slice {checksum}\n")
    if beside is not None:
        lines.append(f"beside {beside}\n")
    return "".join(lines)


def write_pin(path: Path, checksum: int, settings: dict[str, str]) -> None:
    path.write_text(pin_text(PIN_HEADER, checksum, settings), encoding="utf-8", newline="\n")


def write_short_pin(path: Path, checksum: int, settings: dict[str, str], beside: int) -> None:
    path.write_text(pin_text(SHORT_PIN_HEADER, checksum, settings, beside), encoding="utf-8", newline="\n")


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


def run(command: list[str], timeout: float = TIMEOUT_SECONDS) -> subprocess.CompletedProcess:
    try:
        return subprocess.run(command, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired as e:
        raise SelfplayError(f"{' '.join(command)} ran past the limit of {timeout:g} s (--timeout)") from e
    except OSError as e:
        raise SelfplayError(f"cannot run {' '.join(command)}: {e}") from e


def tail(done: subprocess.CompletedProcess, n: int = 12) -> str:
    lines = [l for l in done.stdout.splitlines() if not l.startswith("data ")]
    return "\n".join(lines[-n:] + [l for l in done.stderr.splitlines() if l][-5:])


def run_command(command: list[str], records: str, which: Run) -> list[str]:
    return command + list(which.arguments) + ["--records", records]


def play(command: list[str], records: str, which: Run, timeout: float) -> subprocess.CompletedProcess:
    """Runs one of the two runs; an exit status other than 0 or 1 is an error (the caller names the run)."""
    done = run(run_command(command, records, which), timeout)
    if done.returncode not in (0, 1):
        raise SelfplayError(f"the run exited {done.returncode}:\n{tail(done)}")
    return done


def check(command: list[str], records: str, pin: Path, short_pin: Path, *, short: bool = False,
          timeout: float = TIMEOUT_SECONDS) -> tuple[int, str]:
    """The slice held to its pin, or with `short` the short run held to the short pin; both hold the pair."""
    slice_want, slice_settings = read_pin(pin)
    short_want, short_settings, beside = read_short_pin(short_pin)
    which, held, want, want_settings = (SHORT, short_pin, short_want, short_settings) if short else \
        (SLICE, pin, slice_want, slice_settings)
    try:
        done = play(command, records, which, timeout)
        got = checksum_of(done.stdout)
        got_settings = settings_of(done.stdout)
    except SelfplayError as e:
        raise SelfplayError(f"{which.name} (held to {held.name}): {e}") from e
    problems = []
    if done.returncode != 0:
        problems.append(f"a game of {which.name} ended undecided or had a fault (exit status 1): the delegate's condition 12 "
                        f"says ask again")
    for key in SETTING_KEYS:
        if got_settings[key] != want_settings[key]:
            problems.append(f"setting {key}: the run's {got_settings[key]!r}, the pin's {want_settings[key]!r}")
    if got != want:
        problems.append(f"the slice checksum is {got}, the pin {want}")
    if beside != slice_want:
        problems.append(f"the pins do not agree: {short_pin.name} was recorded beside the slice checksum {beside}, and "
                        f"{pin.name} holds {slice_want}; both are recorded together, by --record")
    if not problems:
        if short:
            return 0, (f"check_selfplay: the short run's slice checksum is {want}, as pinned ({held.name}, beside the "
                       f"slice's {slice_want} in {pin.name})")
        return 0, f"check_selfplay: the slice checksum is {want}, as pinned ({held.name})"
    report = [tail(done)] + [f"check_selfplay: {which.name} against {held.name}: {p}" for p in problems]
    report.append("check_selfplay: if the change was meant to move it, record both pins again with --record and give the "
                  "reason in the gate report.")
    return 1, "\n".join(report)


def record(command: list[str], records: str, pin: Path, short_pin: Path, *,
           timeout: float = TIMEOUT_SECONDS) -> tuple[int, str]:
    """The slice, then the short run; both pins written, or neither."""
    taken = []
    for which, path in ((SLICE, pin), (SHORT, short_pin)):
        try:
            done = play(command, records, which, timeout)
            if done.returncode == 0:
                taken.append((checksum_of(done.stdout), settings_of(done.stdout)))
        except SelfplayError as e:
            raise SelfplayError(f"{which.name} (for {path.name}): {e}; neither pin recorded") from e
        if done.returncode == 1:
            return 1, (f"{tail(done)}\ncheck_selfplay: not recorded: a game of {which.name} ended undecided or had a fault "
                       f"(the delegate's condition 12: ask again); neither {pin.name} nor {short_pin.name} was written")
    (slice_sum, slice_settings), (short_sum, short_settings) = taken
    # The short run differs from the slice in its cap and nothing else, or it was not the short run.
    others = [k for k in SETTING_KEYS if k != "cap" and short_settings[k] != slice_settings[k]]
    if short_settings["cap"] == slice_settings["cap"] or others:
        raise SelfplayError(f"the short run's settings are not the slice's with another cap (cap {short_settings['cap']!r} "
                            f"against {slice_settings['cap']!r}; other keys differing: {others}); neither pin recorded")
    write_pin(pin, slice_sum, slice_settings)
    write_short_pin(short_pin, short_sum, short_settings, slice_sum)
    return 0, (f"check_selfplay: recorded the slice checksum {slice_sum} in {pin}\n"
               f"check_selfplay: recorded the short run's slice checksum {short_sum} in {short_pin}, beside {slice_sum}")


def positive_seconds(text: str) -> float:
    try:
        value = float(text)
    except ValueError as e:
        raise argparse.ArgumentTypeError(f"not a number of seconds: {text!r}") from e
    if not value > 0:
        raise argparse.ArgumentTypeError(f"not a positive number of seconds: {text!r}")
    return value


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--exe", required=True, help="the tool, build/engine/fractal-selfplay")
    parser.add_argument("--records", required=True, help="the t0database records, build/t0db")
    parser.add_argument("--pin", type=Path, default=PIN, help="the slice's pin (default: %(default)s)")
    parser.add_argument("--short-pin", type=Path, default=SHORT_PIN, help="the short run's pin (default: %(default)s)")
    parser.add_argument("--short", action="store_true",
                        help=f"check the short run (the slice to {SHORT_CAP_BOARDS} boards) against the short pin")
    parser.add_argument("--record", action="store_true", help="record the slice and the short run as the two pins")
    parser.add_argument("--timeout", type=positive_seconds, default=TIMEOUT_SECONDS,
                        help="the limit for one run in seconds (default: %(default)s)")
    args = parser.parse_args(argv)
    if args.short and args.record:
        print("check_selfplay: error: --short is a check only; --record records the slice and the short run together, "
              "never the short pin alone")
        return 2
    try:
        if args.record:
            status, message = record([args.exe], args.records, args.pin, args.short_pin, timeout=args.timeout)
        else:
            status, message = check([args.exe], args.records, args.pin, args.short_pin, short=args.short,
                                    timeout=args.timeout)
    except SelfplayError as e:
        print(f"check_selfplay: error: {e}")
        return 2
    print(message)
    return status


if __name__ == "__main__":
    sys.exit(main())
