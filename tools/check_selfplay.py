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
      pin's `beside` line is the slice pin's checksum. Otherwise it prints the run's games (WHICH
      GAME, below), its last lines, its records' lines and each difference, and fails. A pass
      whose pin names an undecided game ends "NM16 NOT MET" with the games, and a failure's report
      has a line that says it.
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

WHICH GAME. A pin holds one checksum over the forty games, so a run that differs from it does not
say by itself which game differs. Every report of a run that failed therefore lists each game line
the run printed, after the FNV-1a 64 of that game's record (the `record=` text of its line of
data, without the newline the checksums add). A record is the same on every target, so the first
game whose hash differs between two targets' logs is where they part. A run stopped at --timeout
or by an error is listed as far as it went, with the game it was in. A run that passes lists none:
its records are in the output --output keeps.

THE RECORDS. The slice's games 800 to 975 start from t0database's record games, drawn from those
the tool loaded from --records DIR. The tool counts an absent record and goes on, so an incomplete
directory gives other games, and a moved checksum that no change to the engine explains. Every
report of a run that failed has the run's `records` line, which counts the absent ones, and its
`setting records` line. A run that counts one absent, or loaded none, or does not say, is held to
no pin and recorded in none: it is an error that names the directory. Both lines tell which
records were loaded and not what they hold: a file that was cut or changed, and still replays,
moves neither.

THE OUTPUT. --output FILE holds the run's whole standard output, written there as the tool prints
it, so the file is there when the check fails and when a run is stopped. A write to it that fails
stops the run and is an error. With --record it holds the slice's, and FILE with `-short` before
its suffix the short run's. `fractal-selfplay --combine FILE` reads it when the run went to its
end. A line this tool does not know (another header line, another `setting`, another field of a
line of data) is passed over.

Both checks read both pins: a pin that is missing, cannot be read or is not in this form (one
recorded before the pins held their ends has no `ends` line) is an error, in either check.
--pin FILE and --short-pin FILE read or write other pins (the unit tests use them). --timeout
SECONDS is this tool's limit for one run (default 5400); a run that goes past it is an error.
Exit status: 0 when the run matches its pin and the pins agree (or both pins were recorded); 1
when it does not, or a game of the run had a fault; 2 on an error (no pin, a tool that cannot be
run, runs past the limit, prints no checksum, loaded its records from an incomplete directory, or
prints closing lines that do not agree with each other and with its exit status, an --output FILE
that cannot be written, or `--short --record`). A fault is never an error that could be read as
none: a count of faults with fewer `fault: game` lines than it counts is a fault still, status 1,
and so is a fault text on a game that ended otherwise.
"""
from __future__ import annotations

import argparse
import contextlib
import re
import subprocess
import sys
import tempfile
import threading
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
RUN_FAULT = re.compile(r"^fault: game (\d+)(?!\d)")
# A header line of a run: its name, padded to a column by two spaces at least, and its text. A name
# of two words (`undecided ends`) is none of the settings', whatever its first word.
HEADER_LINE = re.compile(r"^(\S+) {2,}(\S.*)$")
# The records a run loaded: the header's line, with its count of absent ones, and the setting.
RUN_RECORDS = re.compile(r"^records {2,}.*: \d+ start games listed, .*\b(\d+) absent\b")
RUN_RECORDS_SETTING = re.compile(r"^setting records (.*)$")
RECORD_DRAWN = re.compile(r"^0*[1-9]\d* record games\b")
# A game's line for people; and in its line of data, the length written before a text with spaces.
GAME_LINE = re.compile(r"^game +(\d+) \|")
SIZED_TEXT = re.compile(rb"#(\d{1,9}):")
FNV_OFFSET = 0xCBF29CE484222325
FNV_PRIME = 0x100000001B3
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
    """An error of the run, not a difference: exit status 2. `evidence` is what is printed above it:
    the run's games, its last lines and its records' lines, or nothing when no run was made."""

    def __init__(self, message: str, evidence: str = "") -> None:
        super().__init__(message)
        self.evidence = evidence


class Stopped(SelfplayError):
    """A run this tool stopped before its end; `done` holds what it had printed."""

    def __init__(self, message: str, done: subprocess.CompletedProcess) -> None:
        super().__init__(message)
        self.done = done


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
        m = HEADER_LINE.match(raw)
        if m and m.group(1) in SETTING_KEYS and m.group(1) not in found:
            found[m.group(1)] = m.group(2).strip()
    if set(found) != set(SETTING_KEYS):
        raise SelfplayError(f"the run printed no setting {sorted(set(SETTING_KEYS) - set(found))}")
    return found


def checksum_of(output: str) -> int:
    """The slice's checksum the run printed: exactly one `slice checksum N over 40 games` line."""
    found = [int(m.group(1)) for m in (SLICE_LINE.match(l.strip()) for l in output.splitlines()) if m]
    if len(found) != 1:
        raise SelfplayError(f"the run printed {len(found)} slice checksum lines, not 1")
    return found[0]


def fnv1a(text: bytes) -> int:
    """FNV-1a 64, as the tool's checksums are made (tools/bench/selfplay.hpp)."""
    h = FNV_OFFSET
    for byte in text:
        h = ((h ^ byte) * FNV_PRIME) & 0xFFFFFFFFFFFFFFFF
    return h


def data_fields(line: str) -> dict[str, bytes] | None:
    """The fields of a game's line of data, whatever their names, or None when it cannot be read. A
    field is `KEY=VALUE` to the next space, or `KEY=#N:` and N bytes, which may hold spaces and
    whatever looks like another field; `record=` is the last, to the end of the line."""
    text = line.encode("utf-8")
    fields: dict[str, bytes] = {}
    at = len(b"data ")
    while True:
        equals = text.find(b"=", at)
        if equals < 0:
            return None
        key = text[at:equals].decode("utf-8")
        start = equals + 1
        if key == "record":
            fields[key] = text[start:]
            return fields
        sized = SIZED_TEXT.match(text, start)
        if sized:
            start = sized.end()
            end = start + int(sized.group(1))
        else:
            end = text.find(b" ", start)
        if end < 0 or text[end:end + 1] != b" ":
            return None
        fields[key] = text[start:end]
        at = end + 1


def whole_lines(output: str) -> list[str]:
    """The lines a run printed, without a last one that a stopped run left cut."""
    return output[:output.rfind("\n") + 1].splitlines()


def games_data(output: str) -> dict[int, dict[str, bytes]]:
    """The fields of each game's line of data, by the game's number. A line that cannot be read is no game's."""
    found: dict[int, dict[str, bytes]] = {}
    for line in whole_lines(output):
        fields = data_fields(line) if line.startswith("data ") else None
        if fields and fields.get("game", b"").isdigit():
            found[int(fields["game"])] = fields
    return found


def games_printed(output: str) -> list[tuple[int, str]]:
    """Each game line a run printed, with the game's number, in the run's order."""
    return [(int(m.group(1)), m.string) for m in (GAME_LINE.match(l) for l in whole_lines(output)) if m]


def games_lines(output: str, which: Run) -> list[str]:
    """The report's list of the games a run printed, each after its record's hash; nothing for no game."""
    games = games_printed(output)
    if not games:
        return []
    data = games_data(output)
    lines = [f"check_selfplay: the games {which.name} printed ({len(games)} of {SLICE_GAMES}), each after the FNV-1a 64 of its "
             f"record. A record is the same on every target: the first hash that differs in two logs names the game."]
    for number, line in games:
        record = fnv1a(data[number]["record"]) if number in data else "no record read"
        lines.append(f"{record:>20}  {line}")
    return lines


def where_it_was(output: str) -> str:
    """The game an unfinished run was playing: the first of the slice's, in order, that it had not printed."""
    if not output:
        return "before its first game: it had printed nothing"
    printed = {number for number, _ in games_printed(output)}
    left = [g for g in range(0, SLICE_GAMES * SLICE_STEP, SLICE_STEP) if g not in printed]
    if not left:
        return f"after its last game: it had printed all {SLICE_GAMES}"
    return f"in game {left[0]}: it had printed {SLICE_GAMES - len(left)} of its {SLICE_GAMES} games"


def records_lines(output: str) -> list[str]:
    """What a run printed of its records, for the report: the header's line, which counts the absent
    ones, and the setting, each as printed or as missing."""
    lines = output.splitlines()
    header = next((l for l in lines if RUN_RECORDS.match(l)), None)
    setting = next((l for l in lines if RUN_RECORDS_SETTING.match(l)), None)
    return ["check_selfplay: the t0database records the run loaded:",
            f"  {header or '(the run printed no `records` line that counts the absent ones)'}",
            f"  {setting or '(the run printed no `setting records` line)'}"]


def records_refused(output: str, directory: str) -> str | None:
    """Why the run's records are not the whole of what its games are drawn from, or None. Both of this
    tool's runs hold games 800 to 975, so both need them."""
    lines = output.splitlines()
    absent = next((int(m.group(1)) for m in (RUN_RECORDS.match(l) for l in lines) if m), None)
    setting = next((m.group(1) for m in (RUN_RECORDS_SETTING.match(l) for l in lines) if m), None)
    if absent:
        why = f"{absent} of the t0database records the run looks for {'is' if absent == 1 else 'are'} absent from {directory}"
    elif setting is None:
        why = f"the run does not say which t0database records it loaded from {directory}"
    elif not RECORD_DRAWN.match(setting):
        why = f"the run loaded no t0database record from {directory} (`setting records {setting}`)"
    elif absent is None:
        why = f"the run does not count the t0database records absent from {directory}"
    else:
        return None
    return (f"{why}, so its games from 800 on may start from other record games than the pinned run's; write the "
            f"directory again (python -I data/t0database/to_5dpgn.py {directory}) and run this again")


def outcome_of(output: str, returncode: int) -> Outcome:
    """How the run's forty games ended, read from its `nm16:` line and its `undecided: game G` and
    `fault: game G` lines. The line's counts must add to its games, the undecided lines be as many
    as it counts, and its last words and the run's exit status agree with the lines, or the run is
    not one this tool can hold to a pin: an error. The faults are not held so. The tool prints a
    `fault: game` line for each game that holds a fault text, whatever its end, so the lines can
    be more than the line counts; a count with fewer lines than it counts is a fault still, and so
    is a fault text in a line of data that no `fault: game` line names. A game that holds a fault
    text and ended otherwise may be in the line's count of its end, of the faults or of both, so
    the counts may add to more than its games, and an undecided one may be named and not counted
    as undecided. In a run with no fault the counts and the lines are held exactly."""
    lines = [l.strip() for l in output.splitlines()]
    found = [m for m in (NM16_LINE.match(l) for l in lines) if m]
    if len(found) != 1:
        raise SelfplayError(f"the run printed {len(found)} nm16 lines, not 1")
    played, verdicts, caps, undecided_count, fault_count = (int(n) for n in found[0].groups()[:5])
    words = found[0].group(6)
    if played != SLICE_GAMES:
        raise SelfplayError(f"the run's nm16 line counts {played} games played, not {SLICE_GAMES}")
    decided_or_not = verdicts + caps + undecided_count
    if decided_or_not > played or decided_or_not + fault_count < played:
        raise SelfplayError(f"the run's nm16 line counts {verdicts + caps + undecided_count + fault_count} ends for "
                            f"{played} games")
    faults = tuple(l for l in lines if RUN_FAULT.match(l))
    faulted = {int(RUN_FAULT.match(l).group(1)) for l in faults}
    if fault_count > len(faults):
        faults += (f"{fault_count} counted in the nm16 line, with {len(faults)} `fault: game` lines",)
    for game, fields in games_data(output).items():
        if fields.get("fault") and game not in faulted:
            faulted.add(game)
            faults += (f"game {game} has a fault text in its line of data, with no `fault: game` line: "
                       f"{text_of(fields['fault'])}",)
    undecided = [int(m.group(1)) for m in (RUN_UNDECIDED.match(l) for l in lines) if m]
    if not undecided_count <= len(undecided) <= undecided_count + sum(game in faulted for game in undecided):
        raise SelfplayError(f"the run printed {len(undecided)} `undecided: game` lines, where its nm16 line counts "
                            f"{undecided_count} undecided")
    clean = not undecided and not faults
    counted = f"its lines count {len(undecided)} undecided and {len(faults)} with a fault"
    if faults:
        counted += f" ({'; '.join(faults)})"
    if words not in (NM16_MET, NM16_NOT_MET):
        raise SelfplayError(f"the run's nm16 line ends {words!r}, neither {NM16_MET!r} nor {NM16_NOT_MET!r}")
    if (words == NM16_MET) != clean:
        raise SelfplayError(f"the run's nm16 line ends {words!r}, and {counted}")
    if (returncode == 0) != clean:
        raise SelfplayError(f"the run exited {returncode}, and {counted}")
    return Outcome(Ends(verdicts, caps, slice_games(undecided, "the run's `undecided: game` lines")), faults)


def text_of(printed: bytes | None) -> str:
    """What a run printed, as text: the tool writes ASCII, and a byte that is not UTF-8 is shown by its number."""
    return (printed or b"").decode("utf-8", "backslashreplace").replace("\r\n", "\n")


def run(command: list[str], timeout: float = TIMEOUT_SECONDS,
        output: Path | None = None) -> subprocess.CompletedProcess:
    """Runs the command. Its standard output comes through a pipe and goes on into the file `output`, when
    one is given, as it is printed. So `output` is there even when this tool is itself stopped, and the
    run's next write then fails, where into a file of its own it would play on to its end unread."""
    try:
        saved = open(output, "wb", buffering=0) if output else contextlib.nullcontext()
        errors = tempfile.TemporaryFile()
    except OSError as e:
        raise SelfplayError(f"cannot write the run's output: {e}") from e
    printed = bytearray()
    past_limit = threading.Event()
    unwritten = None
    with saved, errors:
        try:
            tool = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=errors, bufsize=0)
        except OSError as e:
            raise SelfplayError(f"cannot run {' '.join(command)}: {e}") from e

        def stop() -> None:
            past_limit.set()
            tool.kill()
        limit = threading.Timer(timeout, stop)
        limit.start()
        with tool:
            try:
                while chunk := tool.stdout.read(1 << 16):
                    printed += chunk
                    while output and chunk:
                        chunk = chunk[saved.write(chunk):]
                tool.wait()
            except OSError as e:
                unwritten = e
            finally:
                limit.cancel()
                tool.kill()
        errors.seek(0)
        done = subprocess.CompletedProcess(command, tool.returncode, text_of(printed), text_of(errors.read()))
    if unwritten:
        raise Stopped(f"cannot write the run's output: {unwritten}", done)
    if past_limit.is_set():
        raise Stopped(f"{' '.join(command)} ran past the limit of {timeout:g} s (--timeout)", done)
    return done


def tail(printed: str, n: int) -> list[str]:
    """The last lines of a run's output but for its games', which a report lists by themselves."""
    return [l for l in printed.splitlines() if l and not l.startswith("data ") and not GAME_LINE.match(l)][-n:]


def evidence(done: subprocess.CompletedProcess, which: Run) -> str:
    """What every report of a run that failed shows of it: its games, its last lines and its records' lines."""
    return "\n".join(games_lines(done.stdout, which) + tail(done.stdout, 12) + tail(done.stderr, 5) +
                     records_lines(done.stdout))


def run_command(command: list[str], records: str, which: Run) -> list[str]:
    return command + list(which.arguments) + ["--records", records]


def play(command: list[str], records: str, which: Run, timeout: float,
         output: Path | None) -> subprocess.CompletedProcess:
    """Runs one of the two runs; one that was stopped, or with an exit status other than 0 or 1, is an
    error that says which game it was in (the caller names the run)."""
    try:
        done = run(run_command(command, records, which), timeout, output)
    except Stopped as e:
        raise SelfplayError(f"{e}, {where_it_was(e.done.stdout)}", evidence(e.done, which)) from e
    if done.returncode not in (0, 1):
        raise SelfplayError(f"the run exited {done.returncode}, {where_it_was(done.stdout)}", evidence(done, which))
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
          timeout: float = TIMEOUT_SECONDS, output: Path | None = None) -> tuple[int, str]:
    """The slice held to its pin, or with `short` the short run held to the short pin; both hold the pair.
    The run's standard output is left in the file `output`, when one is given."""
    slice_want, slice_settings, slice_ends = read_pin(pin)
    short_want, short_settings, short_ends, beside = read_short_pin(short_pin)
    which, held, want, want_settings, want_ends = (SHORT, short_pin, short_want, short_settings, short_ends) if short else \
        (SLICE, pin, slice_want, slice_settings, slice_ends)
    done = None
    try:
        done = play(command, records, which, timeout, output)
        outcome = outcome_of(done.stdout, done.returncode)
        refused = records_refused(done.stdout, records)
        if refused and not outcome.faults:
            raise SelfplayError(f"not compared with its pin: {refused}")
        got = checksum_of(done.stdout)
        got_settings = settings_of(done.stdout)
    except SelfplayError as e:
        raise SelfplayError(f"{which.name} (held to {held.name}): {e}",
                            evidence(done, which) if done else e.evidence) from e
    problems = []
    if outcome.faults:
        problems.append(f"a game of {which.name} had a fault, and a fault never passes: {'; '.join(outcome.faults)}")
    if refused:
        problems.append(refused)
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
    report = [evidence(done, which)] + [f"check_selfplay: {which.name} against {held.name}: {p}" for p in problems]
    not_met = not_met_whatever_the_run(pin, short_pin, slice_ends, short_ends, short)
    if new:
        not_met.append(f"{named(new)} of {which.name} ended undecided in this run")
    if not_met:
        report.append(f"check_selfplay: NM16 NOT MET: {'; '.join(not_met)}")
    report.append("check_selfplay: if the change was meant to move it, record both pins again with --record and give the "
                  "reason in the gate report; a fault is mended, never recorded.")
    return 1, "\n".join(report)


def short_output(output: Path) -> Path:
    """Where a recording leaves the short run's output: beside the slice's, as the short pin is named beside the slice's."""
    return output.with_name(f"{output.stem}-short{output.suffix}")


def record(command: list[str], records: str, pin: Path, short_pin: Path, *,
           timeout: float = TIMEOUT_SECONDS, output: Path | None = None) -> tuple[int, str]:
    """The slice, then the short run; both pins written, or neither. The slice's standard output is left in
    the file `output`, when one is given, and the short run's in short_output(output)."""
    taken = []
    for which, path, saved in ((SLICE, pin, output), (SHORT, short_pin, short_output(output) if output else None)):
        done = None
        try:
            done = play(command, records, which, timeout, saved)
            outcome = outcome_of(done.stdout, done.returncode)
            if not outcome.faults:
                refused = records_refused(done.stdout, records)
                if refused:
                    raise SelfplayError(refused)
                taken.append((checksum_of(done.stdout), settings_of(done.stdout), outcome.ends))
        except SelfplayError as e:
            raise SelfplayError(f"{which.name} (for {path.name}): {e}; neither pin recorded",
                                evidence(done, which) if done else e.evidence) from e
        if outcome.faults:
            return 1, (f"{evidence(done, which)}\n"
                       f"check_selfplay: not recorded: a game of {which.name} had a fault, and a fault is "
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
    if not 0 < value <= threading.TIMEOUT_MAX:
        raise argparse.ArgumentTypeError(f"not a positive number of seconds: {text!r}")
    return value


def file_path(text: str) -> Path:
    path = Path(text)
    if not path.name:
        raise argparse.ArgumentTypeError(f"not a file: {text!r}")
    return path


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
    parser.add_argument("--output", type=file_path, metavar="FILE",
                        help="keep the run's whole standard output in FILE, whether or not the check passes (with --record, "
                             "the short run's in FILE with -short before its suffix)")
    args = parser.parse_args(argv)
    if args.short and args.record:
        print("check_selfplay: error: --short is a check only; --record records the slice and the short run together, "
              "never the short pin alone")
        return 2
    if args.output:
        written = [args.output] + ([short_output(args.output)] if args.record else [])
        if {args.pin.resolve(), args.short_pin.resolve()} & {path.resolve() for path in written}:
            print(f"check_selfplay: error: --output {args.output} would write a run's output over a pin")
            return 2
    try:
        if args.record:
            status, message = record([args.exe], args.records, args.pin, args.short_pin, timeout=args.timeout,
                                     output=args.output)
        else:
            status, message = check([args.exe], args.records, args.pin, args.short_pin, short=args.short,
                                    timeout=args.timeout, output=args.output)
    except SelfplayError as e:
        if e.evidence:
            print(e.evidence)
        print(f"check_selfplay: error: {e}")
        return 2
    print(message)
    return status


if __name__ == "__main__":
    sys.exit(main())
