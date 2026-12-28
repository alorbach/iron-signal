#!/usr/bin/env python3
"""Leaves music and the texts read aloud out of the game data. The game fetches them when it needs them (redalert/later.cpp).

    light.py <data folder of build.py> <output folder> [--web]

LATER.TXT in the output names what can be fetched. The app keeps the pieces of KEEP, so that there is music without a connection;
the browser keeps none and loads the voices and paintings after the start (ironsignal/web/build.sh).
"""
import shutil
import struct
import sys
from pathlib import Path

KEEP = ("intro", "map", "score", "gloom", "smsh226m", "run1226m", "bigf226m", "tren226m")


def seconds(path: Path) -> int:
    rate, _, size, flags, _ = struct.unpack("<HiiBB", path.read_bytes()[:12])
    return size // (rate * (4 if flags & 1 else 2))


def main():
    source, target = Path(sys.argv[1]), Path(sys.argv[2])
    is_web = "--web" in sys.argv
    target.mkdir(parents=True, exist_ok=True)
    for old in [*target.glob("*.mix"), *target.glob("*.aud"), *target.glob("art-*.jpg")]:
        old.unlink()
    empty = source / "movies1.mix"
    for path in [*source.glob("*.mix"), source / "models.bin"]:
        if path.name != "story.mix":
            is_left_out = path.name == "scores.mix" or (is_web and path.name == "speech.mix")
            shutil.copyfile(empty if is_left_out else path, target / path.name)
    lines = []
    for path in sorted((source / "music").glob("*.aud")):
        if not is_web and path.stem in KEEP:
            shutil.copyfile(path, target / path.name)
        else:
            lines.append(f"music/{path.name} {seconds(path)}")
    lines += [f"story/{path.name} 0" for path in sorted((source / "story").glob("*.aud"))]
    (target / "later.txt").write_text("\n".join(lines) + "\n")
    if not is_web:
        for path in (source / "art").glob("*.jpg"):
            shutil.copyfile(path, target / f"art-{path.name.lower()}")
        (target / "music").mkdir(exist_ok=True)
        shutil.copyfile(source / "music/theme.mp3", target / "music/theme.mp3")
    print(f"{target}: {sum(p.stat().st_size for p in target.glob('*.*')) / 1e6:.0f} MB, {len(lines)} files can be fetched later")


if __name__ == "__main__":
    main()
