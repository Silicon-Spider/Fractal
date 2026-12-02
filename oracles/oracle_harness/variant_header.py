"""ftxi's online games, read with the notation's Board header (Fractal's own; G1a rulings of 28 and 29 November 2026).

ftxi's checkout holds a collection of online games under test/pgn/online/, among
them t0database's, converted to 5dpgn by ftxi. Each names its variant in a
`Variant` header, which ftxi's parser reads and the notation specification does
not define: its header for the variant is `Board` ("Headers": "`Board`: which
variation was chosen"). Of the gate's other sources, cwmtt and Chess in 5D read
only `Board`, so they refused the games, or would replay them on Standard.

So, for a record of that collection, the header is rewritten before any source
reads it, the engine included: `[Variant "X"]` becomes `[Board "X"]`. Nothing
else changes and nothing is added. A record with a Board header already, or with
no Variant header or more than one, is fed as it is. As with the export form
(export_form.py), the manifest pins the text every source reads, by its SHA-256
in the record's `converted`.

This is notation, not play: nothing here reads a move or a position.
"""

from __future__ import annotations

import re

from .headers import header

SOURCE = "ftxi"
PATH_PREFIX = "test/pgn/online/"

# The Variant header, found as headers.header() finds a header: any case, any spacing.
_VARIANT = re.compile(rb'\[\s*Variant\s+"([^"]*)"\s*\]', re.I)


def applies(source: str, path: str) -> bool:
    """Is a record at `path` in pinned source `source` one of the collection read this way?"""
    return source == SOURCE and path.startswith(PATH_PREFIX)


def convert(fed: bytes) -> bytes | None:
    """The record with its Variant header written as a Board header; None where it is fed as it is."""
    if header(fed, "Board") is not None:
        return None
    found = list(_VARIANT.finditer(fed))
    if len(found) != 1:
        return None
    match = found[0]
    return fed[:match.start()] + b'[Board "' + match.group(1) + b'"]' + fed[match.end():]
