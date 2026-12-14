"""Measure the UI hint strings against the generated TRMNL16 font widths.

The demo draws footers at x = 8 on a 400 px panel, so a hint wider than
392 px would run off the right edge. About-page strings are drawn centred
instead, so they may use the full 400 px. Both board variants live in
components/zectrix_board/include/zectrix_ui_hints.h, so every string in that
file is checked, whichever branch it belongs to.

Run:  python tools/check_ui_hints.py
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
FONT = ROOT / "components/zectrix_demo_ui/font/zectrix_ascii_font_8x16.h"
HINTS = ROOT / "components/zectrix_board/include/zectrix_ui_hints.h"

MAX_WIDTH = 400 - 8
TEXT_X = 8
CENTERED_MAX_WIDTH = 400


def load_widths():
    text = FONT.read_text(encoding="utf-8")
    match = re.search(r"kZectrixAsciiFontWidths\[95\]\s*=\s*\{([^}]*)\}", text)
    if match is None:
        raise SystemExit("font width table not found in " + str(FONT))
    widths = [int(value) for value in re.findall(r"\d+", match.group(1))]
    if len(widths) != 95:
        raise SystemExit("expected 95 glyph widths, got %d" % len(widths))
    return widths


def text_width(widths, text):
    total = 0
    for char in text:
        code = ord(char)
        if code < 0x20 or code > 0x7E:
            code = ord("?")
        total += widths[code - 0x20]
    return total


def main():
    widths = load_widths()
    hints = HINTS.read_text(encoding="utf-8")
    entries = re.findall(
        r'#define\s+(ZECTRIX_(?:HINT|KEY|ABOUT)\w*)\s+"([^"]*)"', hints)
    if not entries:
        raise SystemExit("no hint strings found in " + str(HINTS))

    failed = []
    for name, value in entries:
        width = text_width(widths, value)
        centered = name.startswith("ZECTRIX_ABOUT")
        limit = CENTERED_MAX_WIDTH if centered else MAX_WIDTH
        used = width if centered else TEXT_X + width
        status = "ok " if used <= limit else "OVER"
        if status == "OVER":
            failed.append((name, value, width, limit))
        print("%-4s %-26s %3d px  %s" % (status, name, width, value))

    if failed:
        print("\n%d string(s) exceed their width budget:" % len(failed))
        for name, value, width, limit in failed:
            print("  %s = %d px > %d px  %r" % (name, width, limit, value))
        return 1
    print("\nall %d strings fit (%d px footers, %d px centred)"
          % (len(entries), MAX_WIDTH, CENTERED_MAX_WIDTH))
    return 0


if __name__ == "__main__":
    sys.exit(main())
