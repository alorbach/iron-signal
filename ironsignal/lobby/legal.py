#!/usr/bin/env python3
# Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
"""Writes the pages with the licences, the legal notice and the privacy policy into the folder legal/ of the page.

    legal.py <folder of the page> [<folder with the texts of the operator>]

The licences are always there. Legal notice and privacy policy only come with the second folder, which belongs into no
repository because it names a person: impressum.de.md, impressum.en.md, datenschutz.de.md, datenschutz.en.md and
values.json. The names in values.json replace {{NAME}} and so on in the texts. SOURCE is the https address of the source code.
"""
import html
import json
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
TEXTS = {"imprint": "impressum", "privacy": "datenschutz"}
OPENAL = "https://github.com/kcat/openal-soft/archive/refs/tags/1.24.3.tar.gz"  # The version of android/fetch-deps.sh.
# Name of the part, where it is used, licence, file.
PARTS = [
    ("Iron Signal, Vanilla Conquer", "GPL 3 with additional terms", ROOT / "License.txt"),
    ("OpenAL Soft 1.24.3 (Android)", "LGPL 2 or later", HERE / "licences/openal-soft.txt"),
    ("PFFFT, in OpenAL Soft (Android)", "BSD", HERE / "licences/pffft.txt"),
    ("SDL2", "zlib", HERE / "licences/sdl2.txt"),
    ("stb_vorbis, stb_image", "MIT", HERE / "licences/stb.txt"),
    ("Emscripten (browser)", "MIT", HERE / "licences/emscripten.txt"),
    ("musl (browser)", "MIT", HERE / "licences/musl.txt"),
    ("libc++", "Apache 2 with LLVM exceptions", HERE / "licences/libcxx.txt"),
    ("Barlow", "SIL Open Font License 1.1", HERE / "fonts/OFL.txt"),
]
WORDS = {
    "de": {
        "title": "Lizenzen und Quellcode", "source": "Quellcode", "parts": "Lizenztexte", "credits": "Mitwirkende und Werkzeuge",
        "about": "Iron Signal ist kein Produkt von Electronic Arts und wird von Electronic Arts weder unterstützt noch geprüft. Das Programm ist eine "
                 "veränderte Fassung von Vanilla Conquer, das auf dem von Electronic Arts veröffentlichten Quellcode beruht. Es steht unter der GPL, "
                 "Version 3, mit zusätzlichen Bedingungen und kommt ohne jede Gewährleistung.",
        "link": "Den Quellcode des Programms bekommst du hier: {}", "none": "Der Quellcode ist noch nicht veröffentlicht. Diese Fassung ist nur für den internen Betatest.",
        "openal": "Die Android-App enthält OpenAL Soft unverändert als eigene Datei libopenal.so. Den Quellcode bekommst du hier: {}",
    },
    "en": {
        "title": "Licences and source code", "source": "Source code", "parts": "Texts of the licences", "credits": "Credits and tools",
        "about": "Iron Signal is not a product of Electronic Arts and is neither endorsed nor reviewed by Electronic Arts. The program is a modified "
                 "version of Vanilla Conquer, which is based on the source code that Electronic Arts released. It is licensed under the GPL, version 3, "
                 "with additional terms, and comes without any warranty.",
        "link": "You get the source code of the program here: {}", "none": "The source code has not been published yet. This version is only for the internal beta test.",
        "openal": "The Android app contains OpenAL Soft unchanged as a file of its own, libopenal.so. You get its source code here: {}",
    },
}


def link(address, text=None):
    return f'<a href="{html.escape(address)}" target="_blank" rel="noopener noreferrer">{html.escape(text or address)}</a>'


def inline(text):
    """**bold** and [text](https address), everything else stays text."""
    text = html.escape(text, quote=False)
    text = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", text)
    return re.sub(r"\[([^\]]+)\]\((https://[^)\s]+)\)", lambda found: link(html.unescape(found[2]), html.unescape(found[1])), text)


def markdown(text):
    """The little that the texts use: titles, paragraphs with line breaks, lists."""
    parts = []
    for block in re.split(r"\n\s*\n", text.strip()):
        lines = block.splitlines()
        title = re.fullmatch(r"(#{1,3}) (.+)", block)
        if title:
            parts.append(f"<h{len(title[1])}>{inline(title[2])}</h{len(title[1])}>")
        elif all(line.startswith("- ") for line in lines):
            parts.append("<ul>" + "".join(f"<li>{inline(line[2:])}</li>" for line in lines) + "</ul>")
        else:
            parts.append("<p>" + "<br>".join(inline(line) for line in lines) + "</p>")
    return "\n".join(parts)


def fill(text, values, name):
    """An address of several lines stays that way on lines of its own and gets commas inside of a sentence."""
    def value(found):
        if not str(values.get(found[1], "")).strip():
            sys.exit(f"values.json has no {found[1]}, but {name} needs it")
        return str(values[found[1]]).strip()
    text = re.sub(r"^\{\{(\w+)\}\}$", value, text, flags=re.M)
    return re.sub(r"\{\{(\w+)\}\}", lambda found: ", ".join(line.strip() for line in value(found).splitlines()), text)


def page(language, title, content, is_private=False):
    hidden = '<meta name="robots" content="noindex">\n' if is_private else ""
    return (f'<!DOCTYPE html>\n<html lang="{language}">\n<head>\n<meta charset="utf-8">\n<meta name="viewport" content="width=device-width,initial-scale=1">\n{hidden}'
            f'<title>{html.escape(title)} – Iron Signal</title>\n<link rel="stylesheet" href="legal.css">\n</head>\n<body>\n<article>\n{content}\n</article>\n'
            f'<p><a href="../">Iron Signal</a></p>\n</body>\n</html>\n')


def licences(language, source):
    words = WORDS[language]
    credits = markdown((HERE / "credits.txt").read_text("utf-8").split("\n", 1)[1])
    texts = "\n".join(f"<details><summary>{html.escape(name)} <span>{html.escape(licence)}</span></summary>\n<pre>{html.escape(file.read_text('utf-8'))}</pre></details>"
                      for name, licence, file in PARTS)
    return (f"<h1>{words['title']}</h1>\n<p>{words['about']}</p>\n<h2>{words['source']}</h2>\n<p>{words['link'].format(link(source)) if source else words['none']}</p>\n"
            f"<p>{words['openal'].format(link(OPENAL))}</p>\n<h2>{words['credits']}</h2>\n<div lang=\"en\">{credits}</div>\n<h2>{words['parts']}</h2>\n<div lang=\"en\">{texts}</div>")


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    target = Path(sys.argv[1]) / "legal"
    texts = Path(sys.argv[2]) if len(sys.argv) == 3 and sys.argv[2] else None
    values = json.loads((texts / "values.json").read_text("utf-8")) if texts else {}
    source = values.get("SOURCE") or None
    if source and not re.fullmatch(r"https://\S+", source):
        sys.exit("SOURCE in values.json has to be an https address")
    pages = {}
    for language, end in (("de", ""), ("en", ".en")):
        pages[f"licences{end}.html"] = page(language, WORDS[language]["title"], licences(language, source))
        for name, file in TEXTS.items() if texts else ():
            text = fill((texts / f"{file}.{language}.md").read_text("utf-8"), values, f"{file}.{language}.md")
            pages[f"{name}{end}.html"] = page(language, re.search(r"^# (.+)$", text, re.M)[1], markdown(text), True)
    shutil.rmtree(target, ignore_errors=True)  # Nothing of an earlier build stays.
    target.mkdir(parents=True)
    for name, content in pages.items():
        (target / name).write_text(content, "utf-8")
    shutil.copyfile(HERE / "legal.css", target / "legal.css")
    (target / "info.json").write_text(json.dumps({"pages": [*(TEXTS if texts else ()), "licences"]}) + "\n")
    print(f"Legal pages: {', '.join(sorted(pages))}")


if __name__ == "__main__":
    main()
