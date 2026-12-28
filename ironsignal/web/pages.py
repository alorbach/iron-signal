#!/usr/bin/env python3
# Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
"""Makes the finished page fit for plain web space such as GitHub Pages, which neither packs large files nor lets anyone say how long a
browser may keep them.

    pages.py <folder of the page>

The program and its data are packed, js/engine.js unpacks them. They, the scripts and the style get a mark of their content in
their names. So a browser never mixes two versions, and what did not change need not be loaded again.
"""
import gzip
import hashlib
import json
import pathlib
import re
import sys


def mark(*contents):
    total = hashlib.sha256()
    for content in contents:
        total.update(len(content).to_bytes(8, "little") + content)
    return total.hexdigest()[:10]


def once(text, old, new):
    if text.count(old) != 1:
        sys.exit(f"index.html has to contain {old} exactly once")
    return text.replace(old, new)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    site = pathlib.Path(sys.argv[1])
    index = (site / "index.html").read_text("utf-8")
    if "data-program" in index:
        sys.exit("This page is ready already")
    program = {}
    for name in ("vanillara.js", "vanillara.wasm", "vanillara.data"):
        content = (site / name).read_bytes()
        base, end = name.split(".")
        new = f"{base}-{mark(content)}.{end}"
        if end != "js":  # Servers pack scripts by themselves.
            new += ".gz"
            content = gzip.compress(content, 9, mtime=0)
        (site / new).write_bytes(content)
        (site / name).unlink()
        program[end] = [new, len(content)]
    scripts = sorted((site / "js").iterdir())
    folder = "js-" + mark(*(part for file in scripts for part in (file.name.encode(), file.read_bytes())))
    (site / "js").rename(site / folder)
    style = f"lobby-{mark((site / 'lobby.css').read_bytes())}.css"
    (site / "lobby.css").rename(site / style)
    index = once(index, 'href="lobby.css"', f'href="{style}"')
    index = once(index, '<script src="js/engine.js">', f"<script src=\"js/engine.js\" data-program='{json.dumps(program)}'>")
    index = re.sub(r'src="js/', f'src="{folder}/', index)
    (site / "index.html").write_text(index, "utf-8")
    print(f"Packed: {sum(size for _, size in program.values()) / 1e6:.1f} MB of program and data")


if __name__ == "__main__":
    main()
