#!/usr/bin/env python3
# Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
"""Puts the Android app beside the page, so that browsers offer it and installed apps notice a newer version.

    app.py <app-debug.apk, with output-metadata.json of Gradle beside it> <folder of the page> [<address of the download>]

With an address (a file of a release on GitHub) only the notice lies beside the page, not the app itself.
"""
import json
import pathlib
import shutil
import sys

NAME = "iron-signal.apk"


def main():
    apk, folder = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]) / "app"
    built = json.loads((apk.parent / "output-metadata.json").read_text())["elements"][0]
    if built["outputFile"] != apk.name:
        sys.exit(f"output-metadata.json does not belong to {apk.name}")
    folder.mkdir(exist_ok=True)
    note = {"code": built["versionCode"], "size": apk.stat().st_size}
    if len(sys.argv) > 3:
        note["url"] = sys.argv[3]
        (folder / NAME).unlink(missing_ok=True)
    else:
        note["file"] = NAME
        shutil.copyfile(apk, folder / NAME)
    (folder / "version.json").write_text(json.dumps(note) + "\n")
    print(f"Version {built['versionCode']}: {note.get('url') or folder / NAME}")


if __name__ == "__main__":
    main()
