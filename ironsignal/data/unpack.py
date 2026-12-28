#!/usr/bin/env python3
# Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
"""Unpacks the package of game data that build.sh in this folder makes.

    unpack.py <package.zip> <folder for the data>

The data for web/build.sh and Gradle go to the folder, the pictures and maps of the lobby to their places in this source tree. Git
ignores those.
"""
import shutil
import sys
import zipfile
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parents[2]
# The only places of this source tree that a package may fill.
PLACES = ("ironsignal/lobby/art", "ironsignal/lobby/maps", "ironsignal/lobby/backdrop.svg",
          "ironsignal/android/app/src/main/res/mipmap-xxxhdpi/ic_launcher_art.webp")


def target_of(name, folder):
    """Where a file of the package goes, or None when it must not be there."""
    path = PurePosixPath(name)
    if ".." in path.parts or path.is_absolute() or "\\" in name:
        return None
    if path.parts[0] == "data" and len(path.parts) > 1:
        return folder.joinpath(*path.parts[1:])
    inner = "/".join(path.parts[1:])
    if path.parts[0] == "tree" and any(inner == place or inner.startswith(place + "/") for place in PLACES):
        return ROOT / inner
    return None


def unpack(package, folder):
    if folder.exists() and any(folder.iterdir()) and not (folder / "models.bin").exists():
        sys.exit(f"{folder} holds something else than game data")
    with zipfile.ZipFile(package) as archive:
        targets = {name: target_of(name, folder) for name in archive.namelist() if not name.endswith("/")}
        if wrong := [name for name, target in targets.items() if target is None]:
            sys.exit(f"Not allowed in a package: {', '.join(wrong[:5])}")
        shutil.rmtree(folder, ignore_errors=True)
        for name, target in targets.items():
            target.parent.mkdir(parents=True, exist_ok=True)
            with archive.open(name) as source, target.open("wb") as out:
                shutil.copyfileobj(source, out)
    print(f"{len(targets)} files")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    unpack(Path(sys.argv[1]), Path(sys.argv[2]).resolve())
