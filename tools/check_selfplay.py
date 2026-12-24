#!/usr/bin/env python3
"""NM16's self-play slice and the short run, each held to its pin (docs/SPEC.md 12.1, NM16; 11, NE4).

`fractal-selfplay --slice` plays the 40 self-play games with g mod 25 == 0 (the fifth delegate's
condition 12 of 5 December 2026: every 25th game, fixed by rule, never chosen again after a
result), one thread and `nodes N` a turn, never a clock, and prints THE SLICE'S CHECKSUM, which
depends on nothing but the games' settings, the net, the search and the rules engine
(tools/bench/selfplay.hpp). It is the same number on every target, compiler and kernel path, or
NE4 is broken. The number, the settings it was recorded under and how its games ended are pinned
in one file, tools/inventory/selfplay-slice.txt, which this tool reads and records.

THE ENDS. A pin holds how its forty games ended: one line `ends V verdicts, C at the cap, U
undecided`, and one line `undecided G` for each game that ended undecided (no turn found and none
proven absent), by its number. A run matches its pin only when its checksum, its settings, its
three counts and its undecided games are the pin's and no game had a fault. So the checks hold
NE4, and they no longer hold NM16's clause that every game ends in a verdict or at the cap: the
1,000 games hold that. While a pin names an undecided game the clause is NOT MET, and each check
says so at every run: in the line of a pass, and in the report of a failure whatever the run
itself printed. A game that newly ends undecided, or a named one that no longer does, fails the
check until both pins are recorded again on purpose: the pins then hold the games that end
undecided, and the gate report gives the reason. A fault never passes and is never recorded.
(the owner's ruling of 24 December 2026 on ruling 18 of docs/gates/G1c-selfplay.md, its alternative
(a): docs/gates/G1c-rulings-2026-12-24.md. Until then a run with an undecided end failed both
checks and was not recorded, by the fifth delegate's condition 12.)

THE SHORT RUN is the same forty games to 60 boards: `--slice --no-recheck --cap-boards 60`, every
other setting the tool's default (the eighth delegate's decision of 6 December 2026). It is CI's
run on every push. It is not NM16's slice: what a game does past 60 boards is not in it, and its
checksum counts for nothing of NM16's. Its number and settings are pinned in a second file,
tools/inventory/selfplay-slice-short.txt, with a line `beside N`: the slice's checksum from the
same recording. The two pins hold the same setting keys, so a run at one cap fails against the
other pin on its `cap` line. The 60 is SHORT_CAP_BOARDS below; no flag sets it.

THE PAIR. With the records and the seed as they are, each record of the short run is the opening
part of the same game's record at the slice's cap, so a game that ends undecided before 60 boards
ends undecided in the slice too. That is true of these games and not by construction: the tool
draws another start when the one it drew is already at the cap (tools/bench/selfplay.cpp), no
start of the forty is at 60 boards today, and one that was would give the short run another game
there. The pins are held to it all the same: the short pin names no undecided game that the
slice's pin does not. A recording that would break that is refused and both checks fail on such a
pair; this tool is then changed on purpose, with the reason in the gate report, and never a pin.

  python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db
      runs `fractal-selfplay --slice --no-recheck --records DIR` and passes when no game of the
      run had a fault, its settings are the pin's, its slice checksum is the pin's, its games
      ended as the pin holds (the three counts, and the undecided games by number), and the short
      pin's `beside` line is the slice pin's checksum. Otherwise it prints the run's last lines
      and each difference, and fails. A pass whose pin names an undecided game ends
      "NM16 NOT MET" with the games, and a failure's report has a line that says it.
  python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db --short
      runs the short run and holds it to the short pin under the same rule: no fault, its
      settings, its slice checksum and its ends are the short pin's, and the short pin's `beside`
      line is the slice pin's checksum. It is a check only. Its line too ends "NM16 NOT MET"
      while either pin names an undecided game, and so does a failure's report.
  python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db --record
      runs the slice, then the short run, and writes both pins, or neither: when a game of either
      run had a fault, or either run prints no checksum line or errors, nothing is written. Every
      change to the search, the net, the rules engine or the tool's games moves the checksums;
      they are recorded again on purpose, by this command, with the reason in the gate report.
      Never by hand. A game that ended undecided is recorded by its number, and the command's
      last line then says "NM16 NOT MET" and names it: the gate report says why it is recorded.
      The short pin is never recorded alone: `--short --record` is refused. So the short pin can
      never be refreshed while the slice's is left as it was, nor the other way round, and both
      checks fail when the pair does not agree.

Both checks read both pins: a pin that is missing, cannot be read or is not in this form (one
recorded before the pins held their ends has no `ends` line) is an error, in either check.
--pin FILE and --short-pin FILE read or write other pins (the unit tests use them). --timeout
SECONDS is this tool's limit for one run (default 5400); a run that goes past it is an error.
Exit status: 0 when the run matches its pin and the pins agree (or both pins were recorded); 1
when it does not, or a game of the run had a fault; 2 on an error (no pin, a tool that cannot be
run, runs past the limit, prints no checksum, or prints closing lines that do not agree with
each other and with its exit status, or `--short --record`). A fault is never an error that
could be read as none: a count of faults with fewer `fault: game` lines than it counts is a
fault still, status 1.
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
# The checksum of NM16's self-play slice, the 40 games with g mod 25 == 0, the settings it was
# recorded under and how its games ended (tools/bench/selfplay.hpp; docs/gates/G1c-selfplay.md).
# Checked by `python tools/check_selfplay.py --exe build/engine/fractal-selfplay --records build/t0db`.
# Every change to the search, the net, the rules engine or the tool's games moves it: it is then
# recorded again on purpose, by the same command with --record, with the reason in the gate
# report. Never edited by hand.
# The line `ends` counts the forty games' ends, and each line `undecided G` names a game that
# ended undecided (no turn found and none proven absent). While one is named here NM16's clause
# is NOT MET, and the check says so at every run: this pin holds NE4, and the 1,000 games hold
# the clause (the owner's ruling of 24 December 2026, docs/gates/G1c-rulings-2026-12-24.md).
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
# The line `ends` counts the forty games' ends at this cap, and each line `undecided G` names a
# game that ended undecided before 60 boards (docs/gates/G1c-rulings-2026-12-24.md).
"""

# The header lines of a run that are its settings (the commit and the machine are not).
SETTING_KEYS = ("net", "seed", "cap", "nodes", "openings", "retries", "budgets", "engine", "verdicts")
# The slice is the games with g mod 25 == 0 of the tool's 1,000: forty, 0 to 975.
SLICE_GAMES = 40
SLICE_STEP = 25
SLICE_LINE = re.compile(r"^slice checksum (\d+) over 40 games")
# A run's closing lines (tools/bench/selfplay_run.cpp, nm16_lines).
NM16_LINE = re.compile(r"^nm16: (\d+) of \d+ games: (\d+) verdicts, (\d+) at the cap, (\d+) undecided, (\d+) faults: (.*)$")
NM16_MET = "every game played ended in a verdict or at the cap"
NM16_NOT_MET = "NOT MET"
RUN_UNDECIDED = re.compile(r"^undecided: game (\d+)(?!\d)")
RUN_FAULT = re.compile(r"^fault: game \d+(?!\d)")
PIN_SLICE = re.compile(r"^slice (\d+)$")
PIN_BESIDE = re.compile(r"^beside (\d+)$")
PIN_ENDS = re.compile(r"^ends (\d+) verdicts, (\d+) at the cap, (\d+) undecided$")
PIN_UNDECIDED = re.compile(r"^undecided (\d+)$")
PIN_SETTING = re.compile(r"^setting (\S+) (.*)$")


@dataclass(frozen=True)
class Run:
    """One of the two pinned runs: its name in every message, its arguments and its pin's header."""
    name: str
    arguments: tuple[str, ...]
    header: str


SLICE = Run("the slice", tuple(ARGUMENTS), PIN_HEADER)
SHORT = Run("the short run", tuple(SHORT_ARGUMENTS), SHORT_PIN_HEADER)


@dataclass(frozen=True)
class Ends:
    """How a run's forty games ended: the verdicts, the caps, and each undecided game by its number, ascending."""
    verdicts: int
    caps: int
    undecided: tuple[int, ...] = ()

    def counts(self) -> str:
        return f"{self.verdicts} verdicts, {self.caps} at the cap, {len(self.undecided)} undecided"


@dataclass(frozen=True)
class Outcome:
    """A run's closing lines: its games' ends, and what it printed of each fault (empty when none had one)."""
    ends: Ends
    faults: tuple[str, ...] = ()


class SelfplayError(Exception):
    """An error of the run, not a difference: exit status 2."""


def named(games: tuple[int, ...]) -> str:
    """"game 600", or "games 325 and 600", or "games 25, 325 and 600"."""
    numbers = [str(g) for g in games]
    if len(numbers) == 1:
        return f"game {numbers[0]}"
    return "games " + ", ".join(numbers[:-1]) + " and " + numbers[-1]


def slice_games(games: list[int], where: str) -> tuple[int, ...]:
    """The games as given, or an error unless each is one of the slice's and they ascend, each once."""
    for game in games:
        if game % SLICE_STEP != 0 or game >= SLICE_GAMES * SLICE_STEP:
            raise SelfplayError(f"{where}: game {game} is not one of the slice's (g mod {SLICE_STEP} == 0, 0 to "
                                f"{(SLICE_GAMES - 1) * SLICE_STEP})")
    if any(later <= earlier for earlier, later in zip(games, games[1:])):
        raise SelfplayError(f"{where}: the undecided games are not in ascending order, each once: {games}")
    return tuple(games)


def parse_pin(path: Path, beside: bool) -> tuple[int, dict[str, str], Ends, int | None]:
    """A pin's `slice N` line, its `setting KEY TEXT` lines, its ends (`ends ...` and `undecided G`
    lines) and, in the short pin only, its `beside N` line."""
    try:
        text = path.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as e:
        raise SelfplayError(f"cannot read the pin {path}: {e}") from e
    slices = []
    besides = []
    ends = []
    undecided = []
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
        m = PIN_ENDS.match(line)
        if m:
            ends.append(tuple(int(n) for n in m.groups()))
            continue
        m = PIN_UNDECIDED.match(line)
        if m:
            undecided.append(int(m.group(1)))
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
    if len(ends) != 1:
        raise SelfplayError(f"{path}: {len(ends)} ends lines, not 1 (a pin recorded before the pins held their ends is "
                            f"recorded again with --record, never edited)")
    verdicts, caps, count = ends[0]
    if verdicts + caps + count != SLICE_GAMES:
        raise SelfplayError(f"{path}: the ends line counts {verdicts + caps + count} games, not {SLICE_GAMES}")
    if len(undecided) != count:
        raise SelfplayError(f"{path}: {len(undecided)} undecided lines, where the ends line counts {count} undecided")
    return slices[0], settings, Ends(verdicts, caps, slice_games(undecided, str(path))), (besides[0] if beside else None)


def read_pin(path: Path) -> tuple[int, dict[str, str], Ends]:
    """The slice's pinned checksum, settings and ends."""
    checksum, settings, ends, _ = parse_pin(path, beside=False)
    return checksum, settings, ends


def read_short_pin(path: Path) -> tuple[int, dict[str, str], Ends, int]:
    """The short run's pinned checksum, settings and ends, and the slice's checksum it was recorded beside."""
    checksum, settings, ends, beside = parse_pin(path, beside=True)
    assert beside is not None
    return checksum, settings, ends, beside


def pin_text(header: str, checksum: int, settings: dict[str, str], ends: Ends, beside: int | None = None) -> str:
    lines = [header]
    for key in SETTING_KEYS:
        lines.append(f"setting {key} {settings[key]}\n")
    lines.append(f"slice {checksum}\n")
    lines.append(f"ends {ends.counts()}\n")
    for game in ends.undecided:
        lines.append(f"undecided {game}\n")
    if beside is not None:
        lines.append(f"beside {beside}\n")
    return "".join(lines)


def write_pin(path: Path, checksum: int, settings: dict[str, str], ends: Ends) -> None:
    path.write_text(pin_text(PIN_HEADER, checksum, settings, ends), encoding="utf-8", newline="\n")


def write_short_pin(path: Path, checksum: int, settings: dict[str, str], ends: Ends, beside: int) -> None:
    path.write_text(pin_text(SHORT_PIN_HEADER, checksum, settings, ends, beside), encoding="utf-8", newline="\n")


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


def outcome_of(output: str, returncode: int) -> Outcome:
    """How the run's forty games ended, read from its `nm16:` line and its `undecided: game G` and
    `fault: game G` lines. The line's counts must add to its games, the undecided lines be as many
    as it counts, and its last words and the run's exit status agree with the lines, or the run is
    not one this tool can hold to a pin: an error. The faults are not held so. The tool prints a
    `fault: game` line for each game that holds a fault text, whatever its end, so the lines can
    be more than the line counts; and a count with fewer lines than it counts is a fault still."""
    lines = [l.strip() for l in output.splitlines()]
    found = [m for m in (NM16_LINE.match(l) for l in lines) if m]
    if len(found) != 1:
        raise SelfplayError(f"the run printed {len(found)} nm16 lines, not 1")
    played, verdicts, caps, undecided_count, fault_count = (int(n) for n in found[0].groups()[:5])
    words = found[0].group(6)
    if played != SLICE_GAMES:
        raise SelfplayError(f"the run's nm16 line counts {played} games played, not {SLICE_GAMES}")
    if verdicts + caps + undecided_count + fault_count != played:
        raise SelfplayError(f"the run's nm16 line counts {verdicts + caps + undecided_count + fault_count} ends for "
                            f"{played} games")
    undecided = [int(m.group(1)) for m in (RUN_UNDECIDED.match(l) for l in lines) if m]
    if len(undecided) != undecided_count:
        raise SelfplayError(f"the run printed {len(undecided)} `undecided: game` lines, where its nm16 line counts "
                            f"{undecided_count} undecided")
    faults = tuple(l for l in lines if RUN_FAULT.match(l))
    if fault_count > len(faults):
        faults += (f"{fault_count} counted in the nm16 line, with {len(faults)} `fault: game` lines",)
    clean = not undecided and not faults
    if words not in (NM16_MET, NM16_NOT_MET):
        raise SelfplayError(f"the run's nm16 line ends {words!r}, neither {NM16_MET!r} nor {NM16_NOT_MET!r}")
    if (words == NM16_MET) != clean:
        raise SelfplayError(f"the run's nm16 line ends {words!r}, and its lines count {len(undecided)} undecided and "
                            f"{len(faults)} with a fault")
    if (returncode == 0) != clean:
        raise SelfplayError(f"the run exited {returncode}, and its lines count {len(undecided)} undecided and "
                            f"{len(faults)} with a fault")
    return Outcome(Ends(verdicts, caps, slice_games(undecided, "the run's `undecided: game` lines")), faults)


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


def nm16_words(pin: Path, slice_ends: Ends, short_ends: Ends | None = None) -> str:
    """What a passing line says of NM16's clause: nothing while no pin names an undecided game, and
    otherwise "NM16 NOT MET" with each. With `short_ends` the line is the short run's."""
    parts = []
    if short_ends is None:
        if slice_ends.undecided:
            parts.append(f"{named(slice_ends.undecided)} of the slice ended undecided, as pinned")
    else:
        if short_ends.undecided:
            parts.append(f"{named(short_ends.undecided)} of the short run ended undecided, as pinned")
        if slice_ends.undecided:
            parts.append(f"{pin.name} names {named(slice_ends.undecided)} of the slice as undecided")
    return "; NM16 NOT MET: " + "; ".join(parts) if parts else ""


def not_met_whatever_the_run(pin: Path, short_pin: Path, slice_ends: Ends, short_ends: Ends, short: bool) -> list[str]:
    """What the pins a check holds its run to say of NM16's clause, whatever the run printed: each
    game they name as undecided. A failing report says it, as a passing line does."""
    parts = []
    if short and short_ends.undecided:
        parts.append(f"{short_pin.name} names {named(short_ends.undecided)} of the short run as undecided")
    if slice_ends.undecided:
        parts.append(f"{pin.name} names {named(slice_ends.undecided)} of the slice as undecided")
    return parts


def strays(slice_ends: Ends, short_ends: Ends) -> tuple[int, ...]:
    """The games undecided in the short run's ends and not in the slice's: none, in a pair that agrees."""
    return tuple(g for g in short_ends.undecided if g not in slice_ends.undecided)


def check(command: list[str], records: str, pin: Path, short_pin: Path, *, short: bool = False,
          timeout: float = TIMEOUT_SECONDS) -> tuple[int, str]:
    """The slice held to its pin, or with `short` the short run held to the short pin; both hold the pair."""
    slice_want, slice_settings, slice_ends = read_pin(pin)
    short_want, short_settings, short_ends, beside = read_short_pin(short_pin)
    which, held, want, want_settings, want_ends = (SHORT, short_pin, short_want, short_settings, short_ends) if short else \
        (SLICE, pin, slice_want, slice_settings, slice_ends)
    try:
        done = play(command, records, which, timeout)
        outcome = outcome_of(done.stdout, done.returncode)
        got = checksum_of(done.stdout)
        got_settings = settings_of(done.stdout)
    except SelfplayError as e:
        raise SelfplayError(f"{which.name} (held to {held.name}): {e}") from e
    problems = []
    if outcome.faults:
        problems.append(f"a game of {which.name} had a fault, and a fault never passes: {'; '.join(outcome.faults)}")
    for key in SETTING_KEYS:
        if got_settings[key] != want_settings[key]:
            problems.append(f"setting {key}: the run's {got_settings[key]!r}, the pin's {want_settings[key]!r}")
    if got != want:
        problems.append(f"the slice checksum is {got}, the pin {want}")
    if outcome.ends.counts() != want_ends.counts():
        problems.append(f"its games ended {outcome.ends.counts()}, and the pin holds {want_ends.counts()}")
    new = tuple(g for g in outcome.ends.undecided if g not in want_ends.undecided)
    gone = tuple(g for g in want_ends.undecided if g not in outcome.ends.undecided)
    if new:
        problems.append(f"{named(new)} ended undecided, and the pin does not name {'it' if len(new) == 1 else 'them'}")
    if gone:
        problems.append(f"the pin names {named(gone)} as undecided, and the run's did not end so")
    if beside != slice_want:
        problems.append(f"the pins do not agree: {short_pin.name} was recorded beside the slice checksum {beside}, and "
                        f"{pin.name} holds {slice_want}; both are recorded together, by --record")
    stray = strays(slice_ends, short_ends)
    if stray:
        problems.append(f"the pins do not agree: {short_pin.name} names {named(stray)} as undecided and {pin.name} does "
                        f"not, where a game undecided in the short run is undecided in the slice; both are recorded "
                        f"together, by --record")
    if not problems:
        if short:
            return 0, (f"check_selfplay: the short run's slice checksum is {want}, as pinned ({held.name}, beside the "
                       f"slice's {slice_want} in {pin.name}){nm16_words(pin, slice_ends, short_ends)}")
        return 0, f"check_selfplay: the slice checksum is {want}, as pinned ({held.name}){nm16_words(pin, slice_ends)}"
    report = [tail(done)] + [f"check_selfplay: {which.name} against {held.name}: {p}" for p in problems]
    not_met = not_met_whatever_the_run(pin, short_pin, slice_ends, short_ends, short)
    if new:
        not_met.append(f"{named(new)} of {which.name} ended undecided in this run")
    if not_met:
        report.append(f"check_selfplay: NM16 NOT MET: {'; '.join(not_met)}")
    report.append("check_selfplay: if the change was meant to move it, record both pins again with --record and give the "
                  "reason in the gate report; a fault is mended, never recorded.")
    return 1, "\n".join(report)


def record(command: list[str], records: str, pin: Path, short_pin: Path, *,
           timeout: float = TIMEOUT_SECONDS) -> tuple[int, str]:
    """The slice, then the short run; both pins written, or neither."""
    taken = []
    for which, path in ((SLICE, pin), (SHORT, short_pin)):
        try:
            done = play(command, records, which, timeout)
            outcome = outcome_of(done.stdout, done.returncode)
            if not outcome.faults:
                taken.append((checksum_of(done.stdout), settings_of(done.stdout), outcome.ends))
        except SelfplayError as e:
            raise SelfplayError(f"{which.name} (for {path.name}): {e}; neither pin recorded") from e
        if outcome.faults:
            return 1, (f"{tail(done)}\ncheck_selfplay: not recorded: a game of {which.name} had a fault, and a fault is "
                       f"never recorded ({'; '.join(outcome.faults)}); neither {pin.name} nor {short_pin.name} was written")
    (slice_sum, slice_settings, slice_ends), (short_sum, short_settings, short_ends) = taken
    # The short run differs from the slice in its cap and nothing else, or it was not the short run.
    others = [k for k in SETTING_KEYS if k != "cap" and short_settings[k] != slice_settings[k]]
    if short_settings["cap"] == slice_settings["cap"] or others:
        raise SelfplayError(f"the short run's settings are not the slice's with another cap (cap {short_settings['cap']!r} "
                            f"against {slice_settings['cap']!r}; other keys differing: {others}); neither pin recorded")
    # Each record of the short run is the opening part of the same game's record in the slice
    # while no start is drawn again at 60 boards (THE PAIR, above), so a game undecided before 60
    # boards is undecided in the slice too. A pair that broke it is not written.
    stray = strays(slice_ends, short_ends)
    if stray:
        raise SelfplayError(f"{named(stray)} ended undecided in the short run and not in the slice, where each game of "
                            f"the short run is the opening part of the slice's; neither pin recorded")
    write_pin(pin, slice_sum, slice_settings, slice_ends)
    write_short_pin(short_pin, short_sum, short_settings, short_ends, slice_sum)
    message = (f"check_selfplay: recorded the slice checksum {slice_sum} in {pin}\n"
               f"check_selfplay: recorded the short run's slice checksum {short_sum} in {short_pin}, beside {slice_sum}")
    undecided = [f"{named(ends.undecided)} of {which.name}" for which, ends in ((SLICE, slice_ends), (SHORT, short_ends))
                 if ends.undecided]
    if undecided:
        message += (f"\ncheck_selfplay: NM16 NOT MET: recorded as undecided, by number: {'; '.join(undecided)}. The gate "
                    f"report says why each is recorded.")
    return 0, message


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
