"""Draws the graphs of docs/HOW-IT-WORKS.md, each for a light and a dark page.

  python -I tools/graphs.py [folder]        without a folder: docs/graphs
They are 400 units wide, so that the text can be read on a phone. Every number in them is also in docs/ or in a comment in src/.
"""
import sys
from pathlib import Path
from xml.sax.saxutils import escape

THEMES = {"light": dict(text="#1f2328", soft="#59636e", grey="#59636e", new="#0969da", play="#1a7f37", bad="#d1242f"),
          "dark": dict(text="#f0f6fc", soft="#9198a1", grey="#9198a1", new="#4493f8", play="#3fb950", bad="#f85149")}
FONT = "-apple-system, BlinkMacSystemFont, 'Segoe UI', 'Noto Sans', Helvetica, Arial, sans-serif"
W = 400
C = THEMES["light"]


def text(x, y, line, size=15, color="text", anchor="start", weight=400):
    return f'<text x="{x:g}" y="{y:g}" font-size="{size}" fill="{C[color]}" text-anchor="{anchor}" font-weight="{weight}">{escape(line)}</text>'


def path(d, color="soft"):
    return f'<path d="{d}" fill="none" stroke="{C[color]}" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>'


def down(x, y1, y2): return path(f"M{x:g} {y1:g}V{y2:g}m-4-4l4 4l4-4")
def right(x1, y, x2): return path(f"M{x1:g} {y:g}H{x2:g}m-4-4l4 4l-4 4")
def left(x1, y, x2): return path(f"M{x1:g} {y:g}H{x2:g}m4-4l-4 4l4 4")


def box(x, y, w, h, kind, lines, more=()):
    """grey: the engine. new: the plugin. play: you play. ask: a question. more: smaller lines below"""
    color, fill, edge = {"grey": ("grey", .08, .35), "new": ("new", .1, .5), "play": ("play", .12, .5), "ask": ("grey", 0, .7)}[kind]
    parts = [f'<rect x="{x + .5:g}" y="{y + .5:g}" width="{w - 1:g}" height="{h - 1:g}" rx="6" fill="{C[color]}" fill-opacity="{fill}" stroke="{C[color]}" stroke-opacity="{edge}"/>']
    at = y + h / 2 - (len(lines) * 19 + len(more) * 17) / 2 + 14.5
    for line in lines:
        parts.append(text(x + w / 2, at, line, anchor="middle"))
        at += 19
    for line in more:
        parts.append(text(x + w / 2, at - 1, line, 13, "soft", "middle"))
        at += 17
    return "".join(parts)


def who_loads():
    """what a load can keep"""
    b = []
    asks = ((("Is it the world", "you are in?"), ("The world file and", "every object"), "are read"),
            (("Did you load a", "save here before?"), ("The ground stays,", "every object"), "is read"))
    for i, (ask, answer, more) in enumerate(asks):
        y = i * 104
        b += [box(0, y, 160, 64, "ask", ask), right(167, y + 32, 213), text(190, y + 23, "no", 13, "soft", "middle"), box(220, y, 180, 64, "grey", answer, (more,)),
              down(80, y + 71, y + 97), text(90, y + 88, "yes", 13, "play")]
    b.append(box(0, 208, W, 58, "new", ("Objects can stay, in Archolos 53,000",), ("only the others are read",)))
    return 266, "A save from another world: everything is read. The first load in a world: every object is read. After that objects can stay, in Archolos 53,000.", b


def world_file():
    """WorldCacheFile"""
    b = [box(50, 0, 300, 40, "grey", ("The game loads a world",)), down(200, 46, 66), box(50, 72, 300, 40, "ask", ("Is there a file for this world?",))]
    for x, answer, color in ((90, "no", "soft"), (310, "yes", "play")): b += [down(x, 119, 145), text(x + 10, 136, answer, 13, color)]
    b += [box(0, 152, 190, 58, "grey", ("The engine works", "out every answer")), down(95, 216, 236), box(0, 242, 190, 58, "new", ("zFastSaveLoad", "remembers them")),
          down(95, 306, 326), box(0, 332, 190, 58, "new", ("Another thread", "writes the file")),
          box(210, 152, 190, 238, "new", ("The answers come", "from the file")),
          down(95, 396, 416), down(305, 396, 416), box(0, 422, W, 40, "play", ("You play",))]
    return 462, "The first time the engine works out the answers and the plugin writes them to a file. The next time they come from the file.", b


def background_save():
    b = [text(0, 14, "The game", weight=600), text(210, 14, "Its copy", color="new", weight=600), box(0, 26, 190, 40, "grey", ("You save",)), down(95, 72, 88),
         box(0, 94, 190, 76, "grey", ("Frees the slot,", "copies the files", "of other worlds")), down(95, 176, 192), box(0, 198, 190, 40, "new", ("Copies itself",)), right(196, 218, 206),
         box(210, 198, 190, 58, "new", ("Has the world as", "it was just now")), down(305, 262, 278), box(210, 284, 190, 76, "new", ("Writes the save", "with the functions", "of the engine")),
         down(305, 366, 382), box(210, 388, 190, 40, "new", ("Reports and ends",)), left(204, 408, 194),
         down(95, 244, 260), box(0, 266, 190, 116, "play", ("You play on",)), box(0, 388, 190, 40, "play", ("“Game saved”",))]
    b += [text(210, 98, "The game stands", 13, "soft"), text(210, 115, "still for", 13, "soft"), text(210, 136, "0.05 - 0.14 s", 15, "new", weight=600),
          text(0, 454, "The copy needs 0.5 - 1.5 s. Version 1.2 in Archolos,", 13, "soft"), text(0, 471, "laptop with an i5-12500H.", 13, "soft")]
    return 478, "The game frees the slot, copies itself and goes on. The copy writes the save, reports and ends.", b


def kept_objects():
    b, share = [text(0, 14, "Archolos: about 100,000 objects", weight=600)], .53
    split = W * share
    for x, w, kind in ((0, split - 2, "new"), (split + 2, W - split - 2, "grey")): b.append(box(x, 26, w, 40, kind, ()))
    b += [text(14, 51, "53,000 stay", weight=600), text(split + 16, 51, "deleted, read again")]
    lists = ((0, ("decoration", "lights", "spots")), (split + 2, ("characters", "items", "chests, doors, fires", "all that changed")))
    for x, lines in lists: b += [text(x + 14, 92 + i * 22, line, 14, "soft") for i, line in enumerate(lines)]
    return 166, "Archolos: of about 100,000 objects 53,000 stay: decoration, lights and spots. Characters, items, chests, doors, fires and all that changed are read again.", b


GRAPHS = {"who-loads": who_loads, "world-file": world_file, "background-save": background_save, "kept-objects": kept_objects}


def main():
    global C
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / "docs" / "graphs"
    out.mkdir(parents=True, exist_ok=True)
    for theme in THEMES:
        C = THEMES[theme]
        for name, draw in GRAPHS.items():
            height, title, parts = draw()
            svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {height}" width="{W}" height="{height}" role="img" aria-labelledby="t" font-family="{FONT}">'
                   f'<title id="t">{escape(title)}</title>{"".join(parts)}</svg>\n')
            (out / f"{name}-{theme}.svg").write_text(svg, encoding="utf-8", newline="\n")
    print(f"{len(GRAPHS)} graphs in {out}")


if __name__ == "__main__": main()
