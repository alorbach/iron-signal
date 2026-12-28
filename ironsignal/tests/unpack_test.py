#!/usr/bin/env python3
# Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
"""Checks that data/unpack.py fills only the places it should:  python3 ironsignal/tests/unpack_test.py"""
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "data"))
import unpack  # noqa: E402


class Unpack(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.addCleanup(setattr, unpack, "ROOT", unpack.ROOT)
        unpack.ROOT = self.folder / "tree"

    def run_with(self, files):
        package = self.folder / "data.zip"
        with zipfile.ZipFile(package, "w") as archive:
            for name in files:
                archive.writestr(name, name)
        unpack.unpack(package, self.folder / "out")

    def test_right_package(self):
        self.run_with(["data/models.bin", "data/music/a.aud", "tree/ironsignal/lobby/art/title.jpg"])
        self.assertEqual((self.folder / "out/music/a.aud").read_text(), "data/music/a.aud")
        self.assertTrue((self.folder / "tree/ironsignal/lobby/art/title.jpg").exists())

    def test_other_folder_stays(self):
        (self.folder / "out").mkdir()
        (self.folder / "out/mine.txt").write_text("x")
        with self.assertRaises(SystemExit):
            self.run_with(["data/models.bin"])
        self.assertTrue((self.folder / "out/mine.txt").exists())

    def test_no_file_outside_of_its_place(self):
        for name in ("data/../../x", "/data/x", "x", "data", "tree/ironsignal/web/build.sh", "tree/ironsignal/lobby/art/../js/main.js",
                     "tree/.github/workflows/x.yml", "tree/ironsignal/lobby/artx", "data\\..\\x"):
            with self.subTest(name), self.assertRaises(SystemExit):
                self.run_with(["data/models.bin", name])
            self.assertFalse((self.folder / "out").exists())


if __name__ == "__main__":
    unittest.main()
