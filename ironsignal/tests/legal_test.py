#!/usr/bin/env python3
# Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
"""Checks the licences page and the links within the legal texts:  python3 ironsignal/tests/legal_test.py"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "lobby"))
import legal  # noqa: E402


class Commit(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.addCleanup(setattr, legal, "ROOT", legal.ROOT)
        legal.ROOT = Path(folder.name).resolve()

    def git(self, *words):
        return subprocess.run(["git", "-C", str(legal.ROOT), "-c", "user.name=test", "-c", "user.email=test@example.org", *words],
                              capture_output=True, text=True, check=True).stdout.strip()

    def test_only_an_unchanged_checkout_has_one(self):
        self.assertIsNone(legal.commit())
        self.git("init", "-q")
        (legal.ROOT / "file").write_text("one")
        self.git("add", "file")
        self.git("commit", "-q", "-m", "first")
        self.assertEqual(legal.commit(), self.git("rev-parse", "HEAD"))
        (legal.ROOT / "new").write_text("not part of it")
        self.assertIsNotNone(legal.commit())
        (legal.ROOT / "file").write_text("two")
        self.assertIsNone(legal.commit())


class Licences(unittest.TestCase):
    def test_way_to_the_source(self):
        for language in legal.WORDS:
            text = legal.licences(language, legal.REPOSITORY, "a" * 40)
            self.assertIn(f'href="{legal.REPOSITORY}"', text)
            self.assertIn(f'href="{legal.REPOSITORY}/tree/{"a" * 40}"', text)
            self.assertNotIn("/tree/", legal.licences(language, legal.REPOSITORY, None))
            self.assertNotIn("/tree/", legal.licences(language, "https://example.org/source", "a" * 40))


class Texts(unittest.TestCase):
    def test_link_within_the_page(self):
        text = legal.markdown("See [the end](#who-it-is-für).\n\n## Who it is, für")
        self.assertIn('<a href="#who-it-is-für">the end</a>', text)
        self.assertIn('<h2 id="who-it-is-für">Who it is, für</h2>', text)
        with self.assertRaises(SystemExit):
            legal.markdown("See [the end](#nowhere).")


if __name__ == "__main__":
    unittest.main()
