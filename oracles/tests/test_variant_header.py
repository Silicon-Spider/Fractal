"""ftxi's online games fed with their Variant header written as Board (variant_header.py; Fractal's own).

The expectations are written by hand: the notation specification's header for
the variant is `Board` ("Headers"), and the rewrite changes that one header and
nothing else (G1a rulings of 28 and 29 November 2026).
"""

import dataclasses
import unittest
from unittest import mock

from oracle_harness import corpus, variant_header
from oracle_harness.corpus import Record
from oracle_harness.util import HarnessError, sha256_bytes
from support import Sandbox, git


def online_record(data: bytes, converted: str) -> Record:
    return Record(id="ftxi/001", source="ftxi", path="test/pgn/online/001.5dpgn", blob="0" * 40,
                  sha256=sha256_bytes(data), size=len(data), board="Standard - Turn Zero",
                  licence="test", tier="nightly", converted=converted)


GAME = (b'[Event "Online Game Database"]\n[Round "1"]\n[Variant "Standard - Turn Zero"]\n\n'
        b"1.(0T1)Ng1f3/(0T1)Ng8f6\n")


class VariantHeaderTests(unittest.TestCase):
    def test_the_one_header_is_rewritten_and_nothing_else(self):
        out = variant_header.convert(GAME)
        self.assertEqual(out, GAME.replace(b'[Variant "Standard - Turn Zero"]', b'[Board "Standard - Turn Zero"]'))
        self.assertEqual(len(out), len(GAME) - len(b"Variant") + len(b"Board"))

    def test_a_header_is_found_as_the_harness_finds_one(self):
        # Any case, any spacing (headers.header()); the value is kept exactly.
        out = variant_header.convert(b'[ variant   "Standard - Defended Pawn" ]\n\n1. e4\n')
        self.assertEqual(out, b'[Board "Standard - Defended Pawn"]\n\n1. e4\n')

    def test_a_record_fed_as_it_is(self):
        # A Board header already, no Variant header, or two of them: nothing to rewrite.
        self.assertIsNone(variant_header.convert(b'[Board "Standard"]\n[Variant "Standard - Turn Zero"]\n\n1. e4\n'))
        self.assertIsNone(variant_header.convert(b"1. e4 / e5\n"))
        self.assertIsNone(variant_header.convert(b'[Variant "A"]\n[Variant "B"]\n\n1. e4\n'))

    def test_only_the_online_collection(self):
        self.assertTrue(variant_header.applies("ftxi", "test/pgn/online/123.5dpgn"))
        # ftxi's own test records, and another source's record with a Variant header
        # (notation/1.4 has one), are fed as they are.
        self.assertFalse(variant_header.applies("ftxi", "test/pgn/futures.5dpgn"))
        self.assertFalse(variant_header.applies("notation", "test/pgn/online/123.5dpgn"))

    def test_the_manifest_pins_what_is_fed(self):
        rewritten = variant_header.convert(GAME)
        good = online_record(GAME, sha256_bytes(rewritten))
        self.assertEqual(corpus._conversion(good, GAME)[1], good.converted)
        self.assertEqual(good.fed_sha256, sha256_bytes(rewritten))
        self.assertIn("Board", good.reading)


class ManifestTests(unittest.TestCase):
    """The manifest pins the rewritten text: `converted`, checked by verify and by every read, and given in the stubs.

    In a sandbox, with the fake oracle standing in for ftxi (as test_export_form.ManifestTests has it stand in for
    cwmtt), so that no oracle checkout is needed.
    """

    # A Board header already: fed as it is, whatever else the record says.
    BOARD_ALREADY = b'[Board "Standard"]\n[Variant "Standard - Turn Zero"]\n\n1. e4 / e5\n'

    def setUp(self):
        self.box = Sandbox(self)
        online = self.box.upstream / "test" / "pgn" / "online"
        online.mkdir(parents=True)
        (online / "001.5dpgn").write_bytes(GAME)
        (online / "002.5dpgn").write_bytes(self.BOARD_ALREADY)
        git(self.box.upstream, "add", "-A")
        git(self.box.upstream, "commit", "-q", "-m", "online games")
        git(self.box.checkout, "pull", "-q", "origin", "main")
        self.lock = self.box.lock(commit=git(self.box.upstream, "rev-parse", "HEAD"))
        patcher = mock.patch.object(variant_header, "SOURCE", "fake")
        patcher.start()
        self.addCleanup(patcher.stop)

    def record(self, name: str, **changes) -> Record:
        path = f"test/pgn/online/{name}.5dpgn"
        data = (self.box.upstream / path).read_bytes()
        record = Record(id=f"fake/{name}", source="fake", path=path,
                        blob=git(self.box.upstream, "rev-parse", f"HEAD:{path}"), sha256=sha256_bytes(data),
                        size=len(data), board=corpus.declared_board(data) or "", licence="Fake", tier="nightly")
        return dataclasses.replace(record, **changes)

    def test_an_entry_that_does_not_pin_the_rewritten_text_is_found_with_the_value_to_write(self):
        rewritten = variant_header.convert(GAME)
        for converted in ("", "0" * 64):
            found = corpus.verify([self.record("001", converted=converted)], self.lock)
            self.assertEqual([item.code for item in found], ["record-converted"], converted)
            self.assertIn(f'converted = "{sha256_bytes(rewritten)}"', found[0].message)
            self.assertIn("fed with its Variant header written as Board", found[0].message)

    def test_a_read_refuses_a_stale_pin_and_gives_the_rewritten_text_on_a_good_one(self):
        rewritten = variant_header.convert(GAME)
        for converted in ("", "0" * 64):
            with self.assertRaisesRegex(HarnessError, "manifest says converted"):
                corpus.feed(self.record("001", converted=converted), self.lock)
        pinned = self.record("001", converted=sha256_bytes(rewritten))
        self.assertEqual(corpus.verify([pinned], self.lock), [])
        self.assertEqual(corpus.feed(pinned, self.lock), corpus.Feed(data=rewritten))
        self.assertEqual(corpus.read(pinned, self.lock), rewritten)
        self.assertNotEqual(rewritten, GAME)
        self.assertEqual(pinned.fed_sha256, pinned.converted)

    def test_the_stub_for_an_unlisted_game_carries_the_pin(self):
        record = self.record("001")
        stub = corpus.describe_candidate("fake", record.path, record.blob, self.lock)
        self.assertEqual(stub["converted"], sha256_bytes(variant_header.convert(GAME)))
        self.assertEqual(stub["board"], "Standard - Turn Zero")

    def test_a_game_with_a_board_header_already_is_fed_as_stored_and_pins_nothing(self):
        record = self.record("002")
        self.assertEqual(corpus.verify([record], self.lock), [])
        self.assertEqual(corpus.feed(record, self.lock), corpus.Feed(data=self.BOARD_ALREADY))
        self.assertEqual((record.fed_sha256, record.reading), (record.sha256, ""))
        self.assertNotIn("converted", corpus.describe_candidate("fake", record.path, record.blob, self.lock))
        found = corpus.verify([self.record("002", converted="0" * 64)], self.lock)
        self.assertEqual([item.code for item in found], ["record-converted"])
        self.assertIn("drop converted", found[0].message)


if __name__ == "__main__":
    unittest.main()
