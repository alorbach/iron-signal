#!/usr/bin/env python3
# Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
"""Writes js/version.js: a short mark of the program and of its data. Two games fit each other online only with the same mark.

    version.py <data folder with *.mix> <js/version.js to write>

The builds for the browser and for Android both call it, so they get the same mark from the same sources and data.
"""
import hashlib
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SOUND = ("scores.mix", "story.mix", "sounds.mix", "speech.mix", "movies1.mix")  # They do not change what happens in a battle.


def mark(data):
    total = hashlib.sha256()
    for folder in ("common", "redalert"):
        for file in sorted((ROOT / folder).glob("*.[ch]*"), key=lambda file: file.name):
            total.update(file.name.encode() + b"\0" + file.read_bytes().replace(b"\r\n", b"\n"))
    for file in sorted(pathlib.Path(data).glob("*.mix"), key=lambda file: file.name):
        if file.name not in SOUND:
            total.update(file.name.encode() + b"\0" + file.read_bytes())
    return total.hexdigest()[:16]


if __name__ == "__main__":
    pathlib.Path(sys.argv[2]).write_text(f"export const DATA = '{mark(sys.argv[1])}'; // Written by version.py.\n")
