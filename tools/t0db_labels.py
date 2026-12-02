#!/usr/bin/env python3
"""Which t0database games were not played on Standard - Turn Zero: the table the converter labels them from.

t0database's Data.csv has no variant column, and the source's own server reads every game as
Standard - Turn Zero. Some were played under another set-up. This tool finds them by replay, and
records them in data/t0database/variants.tsv, which data/t0database/to_5dpgn.py reads
(spec 13.4; G1a ruling 3 of 29 November 2026): each game that does not replay to the end as the
source's server labels it is replayed under every other set-up the engine has on boards of that
size, and labelled by the one it replays to the end under. A game that replays to the end under
none keeps the server's label (a transcription fault, an unfinished last action, a set-up the engine
does not have); one that replays under two is refused here, for a ruling.

The replay is the engine's own, in full: its gate adapter reads the record and holds every move
and every submission to the rules (t5d-gate, with the count of legal actions capped at 1, which
changes nothing it accepts). No move is read or judged here.

Usage:
  python tools/t0db_labels.py --exe build/engine/t5d-gate            check the recorded table
  python tools/t0db_labels.py --exe build/engine/t5d-gate --write    record it again

Without --write it exits 1 if the table is not what replay gives, or if a game the table labels
does not replay to the end as the converter now writes it. The table is recorded again only on
purpose, by --write, with the reason in the gate report: never by hand.
"""
from __future__ import annotations

import argparse
import importlib.util
import json
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONVERTER = ROOT / "data" / "t0database" / "to_5dpgn.py"
# The set-ups the engine has on 8x8 boards (t5d/variants.hpp), which is the size of every game in
# Data.csv. Each is confirmed against the engine before it is used, so a name it no longer sets up
# stops the run; a new 8x8 set-up in the engine is added here.
CANDIDATES = ("Standard", "Standard - Turn Zero", "Standard - Two Timelines", "Standard - Half Reflected",
              "Standard - Defended Pawn", "Standard - Reversed Royalty")
BOARD = re.compile(r'\[Board "([^"]*)"\]')
HEADER = ("# t0database games that were not played on Standard - Turn Zero, and the set-up each replays to the end under",
          "# (spec 13.4; G1a ruling 3 of 29 November 2026). Data.csv has no variant column: these are found by the",
          "# engine's own replay of every game, never written by hand.",
          "# Recorded by: python tools/t0db_labels.py --exe build/engine/t5d-gate --write",
          "# GameNum<TAB>Board")


def converter():
    spec = importlib.util.spec_from_file_location("t0database_to_5dpgn", CONVERTER)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def replay(exe: str, text: str) -> tuple[str, int]:
    """(status, actions accepted) of the engine's full replay of a record."""
    done = subprocess.run([exe, "--cap", "1"], input=text.encode("utf-8"), capture_output=True, timeout=900)
    lines = done.stdout.decode("utf-8", "replace").strip().splitlines()
    try:
        end = json.loads(lines[-1])
    except (IndexError, ValueError):
        raise SystemExit(f"{exe} printed no end event (exit status {done.returncode}): is it the engine's gate adapter?")
    if end.get("event") != "end":
        raise SystemExit(f"{exe}: the last line is not an end event: {lines[-1][:120]}")
    return str(end.get("status")), int(end.get("actions_accepted") or 0)


def with_board(text: str, board: str) -> str:
    changed, count = BOARD.subn(f'[Board "{board}"]', text, count=1)
    if count != 1:
        raise SystemExit("a record without a Board header")
    return changed


def found_by_replay(exe: str, jobs: int, source) -> tuple[dict[int, str], dict[int, str], int]:
    """(game -> label, game -> why it keeps the server's label though it stops early, games replayed)."""
    for board in CANDIDATES:
        if replay(exe, source.headers(board)) != ("ok", 0):
            raise SystemExit(f'the engine does not set up "{board}": CANDIDATES no longer names its 8x8 set-ups')
    if source.SOURCE_BOARD not in CANDIDATES:
        raise SystemExit("the converter's default board is not among the candidates")
    records, _ = source.games(as_source=True)
    if any(how != "source" for _, _, how in records):
        raise SystemExit("Data.csv holds a game with headers of its own: decide how it is labelled before recording")

    def judge(record: tuple[int, str, str]) -> tuple[int, str, str]:
        number, text, _ = record
        status, accepted = replay(exe, text)
        if status == "ok":
            return number, "", ""
        to_the_end = [board for board in CANDIDATES
                      if board != source.SOURCE_BOARD and replay(exe, with_board(text, board))[0] == "ok"]
        if len(to_the_end) > 1:
            raise SystemExit(f"game {number} replays to the end under {to_the_end}: which it was played on needs a ruling")
        if to_the_end:
            return number, to_the_end[0], ""
        return number, "", f"{status} after {accepted} actions, and under no other set-up to the end"

    with ThreadPoolExecutor(jobs) as pool:
        judged = list(pool.map(judge, records))
    table = {number: board for number, board, _ in judged if board}
    kept = {number: why for number, _, why in judged if why}
    return table, kept, len(records)


def rendered(table: dict[int, str]) -> str:
    return "\n".join([*HEADER, *(f"{number}\t{table[number]}" for number in sorted(table))]) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--exe", required=True, help="the engine's gate adapter (build/engine/t5d-gate)")
    ap.add_argument("--write", action="store_true", help="record data/t0database/variants.tsv again")
    ap.add_argument("--jobs", type=int, default=4)
    a = ap.parse_args()
    program = Path(a.exe)
    if not program.is_file() and program.with_suffix(".exe").is_file():
        program = program.with_suffix(".exe")  # Windows: CreateProcess wants the extension
    if not program.is_file():
        raise SystemExit(f"{a.exe}: no such program (build the engine first: cmake --build build/engine)")
    exe = str(program.resolve())
    source = converter()
    table, kept, count = found_by_replay(exe, a.jobs, source)
    text = rendered(table)
    by_board: dict[str, list[int]] = {}
    for number, board in sorted(table.items()):
        by_board.setdefault(board, []).append(number)
    print(f"{count} games replayed in full; {count - len(table) - len(kept)} replay to the end as "
          f"{source.SOURCE_BOARD}; {len(table)} replay to the end under another set-up; {len(kept)} under none")
    for board, numbers in sorted(by_board.items()):
        print(f"  {board}: {len(numbers)} ({', '.join(str(n) for n in numbers)})")
    if a.write:
        source.VARIANTS.write_text(text, encoding="utf-8", newline="\n")
        print(f"wrote {source.VARIANTS.relative_to(ROOT).as_posix()}")
    recorded = source.VARIANTS.read_text(encoding="utf-8") if source.VARIANTS.exists() else ""
    problems = []
    if recorded != text:
        was = source.labels() if recorded else {}
        for number in sorted(set(was) | set(table)):
            if was.get(number) != table.get(number):
                problems.append(f"game {number}: recorded {was.get(number) or 'no label'}, replay gives "
                                f"{table.get(number) or 'no label'}")
        problems = problems or ["the table's text differs from what --write would record (its header or its order)"]
    else:
        # The converter must apply the table: every game it labels from it replays to the end as written.
        written, _ = source.games()
        labelled = [(number, record) for number, record, how in written if how == "table"]
        if sorted(number for number, _ in labelled) != sorted(table):
            problems.append("the converter does not label exactly the games of the table")
        for number, record in labelled:
            status, accepted = replay(exe, record)
            if status != "ok":
                problems.append(f"game {number}, as the converter writes it: {status} after {accepted} actions")
    if problems:
        print("data/t0database/variants.tsv is not what replay gives:", file=sys.stderr)
        for problem in problems:
            print(f"  {problem}", file=sys.stderr)
        print("record it on purpose with --write, and say why in the gate report", file=sys.stderr)
        return 1
    print(f"variants.tsv: as recorded ({len(table)} games), and each replays to the end as the converter writes it")
    return 0


if __name__ == "__main__":
    sys.exit(main())
