<!--
Fractal provenance: copied from Temporal-5D (https://github.com/Silicon-Spider/temporal-5d)
  source: data/t0database/README.md
  commit: c8a9c490bfde650466609531f8083d69513c6036
  copied: 2026-11-08 (Fractal spec 3.1 and 3.4; decisions NR1, NR5)
  state:  changed: how the converter labels a game's set-up, and variants.tsv (Fractal G1a ruling 3 of 29 November 2026); see PROVENANCE.md
-->
# t0database - real games, for measurement

761 games of *5D Chess With Multiverse Time Travel* played by people (2021-2025:
the World Championships of 2022 and 2024, leagues, tournaments), from
[MageOfficial/t0database](https://github.com/MageOfficial/t0database), MIT,
"Copyright (c) 2022 MageOChicken" (`LICENSE`, beside the data).

| | |
|---|---|
| Pinned commit | `d49da4054d02fec577fd3c53368993fe453c586e` |
| `Data.csv` | git blob `35eb1010d066ebe111428c45ca29bc9fd0ae47d1`, sha256 `37fb7c1ce46efb27d42a8b9d0b230df13faff1b36bef24af8c15ba5c8a6c7a4e`, 608,066 bytes |
| `LICENSE` | git blob `8a8b359a85399a2e943b62a1acc007be5c3241c7` |
| Downloaded | 2026-10-03, with the user's approval (CHECKPOINT 3) |

Both files are byte-for-byte copies (`.gitattributes` keeps git from changing
their line endings). Do not edit them: a new version of the database is a new
pin, recorded here, in `PROVENANCE.md` and in `CHANGELOG.md`.

**What it is for:** the engine's measurements - the window's |E| phase curve (M7)
and anything else measured over real play. **Not** an oracle, not a source for a
rule (the rulebook is `docs/rules/README.md`), and not part of the gate's corpus.
The games reach about 186 boards; nothing here says anything about 200-600
boards.

**Reading it:** `py data/t0database/to_5dpgn.py OUT_DIR` writes each game as a
5dpgn record of its own (`t0db-NNNN.5dpgn`, by the row's `GameNum`), refusing a
`Data.csv` that is not the pinned file. The conversion is the source's own, but
for one thing: a game written without headers - all 761 are - gets the two
headers the source's own server puts in front of such a game before reading it,
`[Board "Standard - Turn Zero"]` and `[Mode "5D"]`; the move text is not touched.
A game that does not replay is refused by whatever reads it, never edited.

**The one thing: the set-up.** `Data.csv` has no variant column, and 18 of its
games were not played on Standard - Turn Zero. `variants.tsv`, beside the data,
lists them with the board each was played on - 15 Standard - Defended Pawn, 2
Standard - Two Timelines, 1 Standard - and the converter gives those games that
`Board` in place of the server's (Fractal, G1a ruling 3 of 29 November 2026;
`docs/gates/G1a-t0database-labels.md`). The table is Fractal's own and is never
written by hand: `python tools/t0db_labels.py --exe build/engine/t5d-gate --write`
records it from the engine's own replay of every game - a game that does not
replay to the end as the server labels it is replayed under every other set-up
the engine has on 8x8 boards, and labelled by the one it replays to the end
under - and the same command without `--write` holds the table to that, in CI.
28 more games replay to the end under no set-up (a transcription fault, an
unfinished last action, or one of the two games on a custom set-up the engine
does not have) and keep the server's label. `to_5dpgn.py OUT_DIR --as-source`
writes every game as the server labels it: the records the measurements of
`docs/MEASUREMENTS.md` entries 1 to 9 were taken on.
Columns: `GameNum`, `WhitePlayer`, `BlackPlayer`, `Game` (the move text), `White`
and `Black` (the score), `Date`, `Event`, `Link`.
