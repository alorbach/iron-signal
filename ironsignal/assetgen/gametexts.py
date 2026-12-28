# Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
"""The English texts of the engine, for the files conquer.eng and so on. They come from the comments of redalert/conquer.h, so this
part of the game data belongs to the published source code (see ironsignal/publish/public.py)."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# Names of the own world in place of those of the original.
NAMES = {
    "TXT_ALLIES": "Eisenwacht", "TXT_SOVIET": "Schwarzkern", "TXT_GREECE": "Eisenwacht", "TXT_USSR": "Schwarzkern",
    "TXT_ENGLAND": "Harbour Watch", "TXT_GERMANY": "Forge Watch", "TXT_FRANCE": "River Watch", "TXT_SPAIN": "South Watch",
    "TXT_TURKEY": "Pass Watch", "TXT_UKRAINE": "Schwarzkern East", "TXT_EINSTEIN": "Prof. Thule", "TXT_E7": "Ida",
    "TXT_HTANK": "Siege Tank", "TXT_ORCA": "Assault Helicopter", "TXT_MIG": "Attack Jet", "TXT_YAK": "Propeller Plane",
    "TXT_TESLA": "Arc Tower", "TXT_TESLATANK": "Arc Tank", "TXT_POWER_TESLA": "Low Power: Arc Towers offline",
    "TXT_CHOOSE": "Choose the side that you want to lead in this campaign.",
    "TXT_SOVIET_TECH": "Schwarzkern Tech Center", "TXT_ADVANCED_TECH": "Eisenwacht Tech Center", "TXT_CHRONOSPHERE": "Phase Gate",
    "TXT_CHRONOSHIFT": "Phase Shift", "TXT_CHRONOTANK": "Phase Tank", "TXT_IRON_CURTAIN": "Iron Shield",
}


def table(pieces):
    """pieces: name of a piece of music in redalert/theme.cpp -> title."""
    src = (ROOT / "redalert/conquer.h").read_text("latin-1")
    found = {int(n): t.strip() for n, t in re.findall(r"^#define\s+TXT_\w+\s+(\d+)\s*//(.*)$", src, re.M)}
    defs = [int(n) for n in re.findall(r"^#define\s+TXT_\w+\s+(\d+)", src, re.M)]
    texts = [found.get(i, "") for i in range(max(d for d in defs if d < 1000) + 1)]
    for name, text in NAMES.items():
        texts[int(re.search(rf"^#define\s+{name}\s+(\d+)", src, re.M)[1])] = text
    titles = dict(re.findall(r'^\s*\{"(\w+)",\s*(TXT_THEME_\w+)', (ROOT / "redalert/theme.cpp").read_text("latin-1"), re.M))
    for piece, title in pieces.items():
        texts[int(re.search(rf"^#define\s+{titles[piece]}\s+(\d+)", src, re.M)[1])] = title
    texts = [t.replace("Red Alert", "Iron Signal") for t in texts]
    return [t.replace("\\n", "\r").replace("\\r", "\r") for t in texts]
