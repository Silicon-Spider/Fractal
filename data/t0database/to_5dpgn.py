# Fractal provenance: copied from Temporal-5D (https://github.com/Silicon-Spider/temporal-5d)
#   source: data/t0database/to_5dpgn.py
#   commit: c8a9c490bfde650466609531f8083d69513c6036
#   copied: 2026-11-08 (Fractal spec 3.1 and 3.4; decisions NR1, NR5)
#   state:  changed: a game listed in variants.tsv gets the Board that table names (Fractal G1a ruling 3 of 29 November 2026); see PROVENANCE.md
"""Write each game of t0database's Data.csv as a 5dpgn record of its own.

Usage: py data/t0database/to_5dpgn.py OUT_DIR [--as-source]

The conversion is the source's own, but for one thing. A game's move text is
written unchanged (line endings as LF). A game with no headers gets the two that
the source's own server puts in front of such a game before reading it -
``[Board "Standard - Turn Zero"]`` and ``[Mode "5D"]`` (server.js, at the pinned
commit) - and a game with headers keeps its own. The one thing: Data.csv has no
variant column, and some of its games were played under another set-up, so a game
listed in variants.tsv, beside this file, gets the Board that table names in
place of the server's (Fractal, G1a ruling 3 of 29 November 2026). The table is
not written by hand: tools/t0db_labels.py records it from the engine's own replay
of every game. --as-source leaves the table out, and labels every such game as
the source's server does.

No move is read, checked or rewritten here: a record that does not replay is
refused by whatever reads it, never edited. Rows with no game text are skipped
and counted.

Standard library only; refuses a Data.csv whose bytes are not the pinned ones.
"""

from __future__ import annotations

import csv
import hashlib
import io
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
DATA = HERE / "Data.csv"
VARIANTS = HERE / "variants.tsv"
SHA256 = "37fb7c1ce46efb27d42a8b9d0b230df13faff1b36bef24af8c15ba5c8a6c7a4e"
SOURCE_BOARD = "Standard - Turn Zero"


def headers(board: str) -> str:
    """The two headers the source's server puts in front of a game with none, naming this board."""
    return f'[Board "{board}"]\n[Mode "5D"]\n'


DEFAULT_HEADERS = headers(SOURCE_BOARD)


def labels() -> dict[int, str]:
    """GameNum -> Board for the games variants.tsv lists: those not played on the source's default board."""
    try:
        lines = VARIANTS.read_text(encoding="utf-8").splitlines()
    except OSError as error:
        raise ValueError(f"variants.tsv cannot be read ({error.strerror}): record it with tools/t0db_labels.py --write, "
                         "or pass --as-source for the source's own labels") from None
    table: dict[int, str] = {}
    for line in lines:
        if not line or line.startswith("#"):
            continue
        number, tab, board = line.partition("\t")
        if not tab or not number.isdigit():
            raise ValueError(f"variants.tsv: not a line of GameNum, a tab and a Board: {line!r}")
        if int(number) in table or not board or board == SOURCE_BOARD:
            raise ValueError(f"variants.tsv: a second or an empty label for game {number}")
        table[int(number)] = board
    return table


def games(as_source: bool = False) -> tuple[list[tuple[int, str, str]], int]:
    """Every row with a game, as (GameNum, record text, how it was labelled), and the number of rows with none.

    How it was labelled: "own" (the game has headers of its own), "table" (its Board is variants.tsv's)
    or "source" (the source server's default). as_source leaves the table out.
    """
    raw = DATA.read_bytes()
    digest = hashlib.sha256(raw).hexdigest()
    if digest != SHA256:
        raise ValueError(f"Data.csv is not the pinned file (sha256 {digest}, pinned {SHA256})")
    table = {} if as_source else labels()
    found: list[tuple[int, str, str]] = []
    empty = 0
    for row in csv.DictReader(io.StringIO(raw.decode("utf-8"), newline="")):
        text = row["Game"].replace("\r\n", "\n").replace("\r", "\n")
        if not text.strip():
            empty += 1
            continue
        number = int(row["GameNum"])
        if "[" in text:
            how = "own"
        elif number in table:
            how, text = "table", headers(table[number]) + text
        else:
            how, text = "source", DEFAULT_HEADERS + text
        if not text.endswith("\n"):
            text += "\n"
        found.append((number, text, how))
    unknown = sorted(set(table) - {number for number, _, how in found if how == "table"})
    if unknown:
        raise ValueError(f"variants.tsv labels games that are not rows without headers: {unknown}")
    return found, empty


def main(argv: list[str]) -> int:
    arguments = [a for a in argv[1:] if a != "--as-source"]
    if len(arguments) != 1 or arguments[0].startswith("-"):
        print(__doc__.strip().splitlines()[2], file=sys.stderr)
        return 2
    try:
        found, empty = games(as_source="--as-source" in argv[1:])
    except ValueError as error:
        print(error, file=sys.stderr)
        return 1
    out = pathlib.Path(arguments[0])
    out.mkdir(parents=True, exist_ok=True)
    for number, text, _ in found:
        (out / f"t0db-{number:04d}.5dpgn").write_text(text, encoding="utf-8", newline="\n")
    own_headers = sum(1 for _, _, how in found if how == "own")
    from_table = sum(1 for _, _, how in found if how == "table")
    print(f"{len(found)} records written to {out} ({own_headers} with their own headers, "
          f"{from_table} with their Board from variants.tsv); {empty} rows with no game text skipped")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
