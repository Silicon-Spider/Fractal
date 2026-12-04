"""Fractal's own tests of the corpus check's reading of git (G1a, the harness's times after the corpus grew).

`corpus.verify` asked git four questions a record, each a process of its own: about 3,000 launches
and 40 seconds for 768 records, in every `verify` and every gate run. It now asks once a pinned
source - one listing of the tree, one run that reads every blob - and answers each record from
that. These hold that the answers are the ones git gave record by record, the odd ones included,
and that the number of launches no longer grows with the corpus.
"""
import dataclasses
import subprocess
import unittest
from unittest import mock

from oracle_harness import corpus, gitutil, lockfile
from oracle_harness.corpus import Excluded, Record
from oracle_harness.util import HarnessError, sha256_bytes
from support import FAKE_LICENCE, FAKE_RECORD, Sandbox, git


def codes(findings):
    return sorted({finding.code for finding in findings})


class Launches:
    """Counts the git processes started while it is open."""

    def __enter__(self):
        self.count = 0
        real = subprocess.run

        def counting(*args, **kwargs):
            self.count += 1
            return real(*args, **kwargs)

        self.patch = mock.patch.object(gitutil.subprocess, "run", counting)
        self.patch.start()
        return self

    def __exit__(self, *exc):
        self.patch.stop()
        return False


class ReadBlobsTests(unittest.TestCase):
    def setUp(self):
        self.box = Sandbox(self)
        self.sample = git(self.box.upstream, "rev-parse", "HEAD:games/sample.5dpgn")
        self.licence = git(self.box.upstream, "rev-parse", "HEAD:LICENSE")
        self.tree = git(self.box.upstream, "rev-parse", "HEAD^{tree}")

    def test_each_blob_is_read_as_git_gives_it_one_by_one(self):
        found = gitutil.read_blobs(self.box.checkout, [self.licence, self.sample, self.licence])
        self.assertEqual(set(found), {self.sample, self.licence})
        for blob in (self.sample, self.licence):
            self.assertEqual(found[blob], gitutil.read_blob(self.box.checkout, blob))
        self.assertEqual(found[self.sample], FAKE_RECORD.encode())  # CRLF and all: nothing is converted
        self.assertEqual(found[self.licence], FAKE_LICENCE.encode())

    def test_what_is_no_blob_is_left_out_and_does_not_shift_the_rest(self):
        # A tree's bytes follow its answer and a missing name's do not: the blobs after either are still read right.
        found = gitutil.read_blobs(self.box.checkout, [self.tree, self.sample, "0" * 40, self.licence, self.box.commit])
        self.assertEqual(set(found), {self.sample, self.licence})
        self.assertEqual(found[self.sample], FAKE_RECORD.encode())
        self.assertEqual(found[self.licence], FAKE_LICENCE.encode())

    def test_all_of_them_take_one_run_of_git_and_none_takes_none(self):
        with Launches() as launches:
            gitutil.read_blobs(self.box.checkout, [self.sample, self.licence, self.tree])
        self.assertEqual(launches.count, 1)
        with Launches() as launches:
            self.assertEqual(gitutil.read_blobs(self.box.checkout, []), {})
        self.assertEqual(launches.count, 0)


class OneQuestionASourceTests(unittest.TestCase):
    def setUp(self):
        self.box = Sandbox(self)
        self.lock = self.box.lock()
        data = FAKE_RECORD.encode()
        self.record = Record(
            id="fake/sample", source="fake", path="games/sample.5dpgn",
            blob=git(self.box.upstream, "rev-parse", "HEAD:games/sample.5dpgn"),
            sha256=sha256_bytes(data), size=len(data), board="Standard", licence="Fake", tier="commit",
        )

    def many(self, count: int) -> list[Record]:
        return [dataclasses.replace(self.record, id=f"fake/sample{n}") for n in range(count)]

    def test_the_launches_do_not_grow_with_the_records(self):
        with Launches() as one:
            self.assertEqual(corpus.verify(self.many(1), self.lock), [])
        with Launches() as fifty:
            found = corpus.verify(self.many(50), self.lock)
        self.assertEqual(codes(found), ["record-duplicate"])  # the same content fifty times, and nothing else wrong
        self.assertEqual(fifty.count, one.count)
        self.assertLessEqual(one.count, 4)  # checked out? has the commit? the tree; the blobs
        # Nor with the number of different files: four paths and four blobs take the launches of one.
        paths = ["games/sample.5dpgn", "LICENSE", "src/rules.cpp", "src/tables.cpp"]
        files = [dataclasses.replace(self.record, id=f"fake/file{n}", path=path,
                                     blob=git(self.box.upstream, "rev-parse", f"HEAD:{path}"))
                 for n, path in enumerate(paths)]
        with Launches() as four:
            found = corpus.verify(files, self.lock)
        self.assertNotIn("record-blob", codes(found))  # each is read, and judged on its own bytes
        self.assertNotIn("record-missing", codes(found))
        self.assertEqual(sorted(f.message.split(":")[0] for f in found if f.code == "record-sha256"),
                         ["corpus record fake/file1", "corpus record fake/file2", "corpus record fake/file3"])
        self.assertEqual(four.count, one.count)

    def test_the_exclusions_take_one_listing_too(self):
        entries = [Excluded(source="fake", path="games/sample.5dpgn", reason="for the test") for _ in range(30)]
        with Launches() as launches:
            self.assertEqual(corpus.verify_excluded(entries, self.lock), [])
        self.assertLessEqual(launches.count, 3)
        gone = [Excluded(source="fake", path="games/gone.5dpgn", reason="for the test")]
        self.assertEqual(codes(corpus.verify_excluded(gone, self.lock)), ["excluded-missing"])

    def test_the_odd_answers_are_gits_own(self):
        tree = git(self.box.upstream, "rev-parse", "HEAD:games")
        # A path that is a directory: git names its tree, which is not the blob pinned.
        self.assertEqual(codes(corpus.verify([dataclasses.replace(self.record, path="games")], self.lock)), ["record-blob"])
        # A manifest that pins that tree as its blob is stopped where git refuses to read a tree as a blob.
        with self.assertRaises(HarnessError):
            corpus.verify([dataclasses.replace(self.record, path="games", blob=tree)], self.lock)
        # No such path, among records that are right: found for that record alone, with one more question.
        records = [*self.many(3), dataclasses.replace(self.record, id="fake/gone", path="games/gone.5dpgn")]
        with Launches() as launches:
            found = corpus.verify(records, self.lock)
        self.assertEqual(codes(found), ["record-duplicate", "record-missing"])
        self.assertEqual([f.message.split(":")[0] for f in found if f.code == "record-missing"], ["corpus record fake/gone"])
        self.assertLessEqual(launches.count, 5)
        # also_at at another path of the same source, right and wrong.
        self.assertEqual(corpus.verify([dataclasses.replace(self.record, also_at=("fake:games/sample.5dpgn",))], self.lock), [])
        self.assertEqual(codes(corpus.verify([dataclasses.replace(self.record, also_at=("fake:LICENSE",))], self.lock)),
                         ["record-also-at"])
        self.assertEqual(codes(corpus.verify([dataclasses.replace(self.record, also_at=("fake:games/gone",))], self.lock)),
                         ["record-also-at"])

    def test_nothing_is_remembered_from_one_check_to_the_next(self):
        self.assertEqual(corpus.verify([self.record], self.lock), [])
        # The source moves on: the file is gone at the commit now locked.
        git(self.box.upstream, "rm", "-q", "games/sample.5dpgn")
        git(self.box.upstream, "commit", "-q", "-m", "the game is withdrawn")
        moved = git(self.box.upstream, "rev-parse", "HEAD")
        git(self.box.checkout, "fetch", "-q", "origin")
        lock = self.box.lock()
        pin = dataclasses.replace(lock.pin("fake"), commit=moved)
        later = dataclasses.replace(lock, pins={**lock.pins, "fake": pin})
        self.assertEqual(codes(corpus.verify([self.record], later)), ["record-missing"])


class RepositoryTests(unittest.TestCase):
    def test_the_whole_corpus_is_checked_in_a_few_runs_of_git(self):
        lock = lockfile.load()
        records = corpus.load()
        sources = {record.source for record in records if record.source != corpus.LOCAL}
        for name in sources:
            pin = lock.pin(name)
            if not gitutil.is_checkout(pin.checkout) or not gitutil.has_commit(pin.checkout, pin.commit):
                self.skipTest(f"{name} is not checked out (run: python oracles/harness.py sync)")
        with Launches() as launches:
            found = corpus.verify(records, lock)
        self.assertEqual(found, [])
        self.assertGreater(len(records), 700)
        # Four runs a source, and one more for each also_at that names a path its listing has to be asked for.
        self.assertLessEqual(launches.count, 4 * len(lock.pins) + 8)


if __name__ == "__main__":
    unittest.main()
