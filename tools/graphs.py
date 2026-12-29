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
            (("Did you save or", "load here before?"), ("The ground stays,", "every object"), "is read"))
    for i, (ask, answer, more) in enumerate(asks):
        y = i * 104
        b += [box(0, y, 160, 64, "ask", ask), right(167, y + 32, 213), text(190, y + 23, "no", 13, "soft", "middle"), box(220, y, 180, 64, "grey", answer, (more,)),
              down(80, y + 71, y + 97), text(90, y + 88, "yes", 13, "play")]
    b += [box(0, 208, 160, 64, "ask", ("Is it the save", "you used last?")), right(167, 240, 213), text(190, 231, "no", 13, "soft", "middle"),
          box(220, 208, 180, 64, "new", ("Its file is read.", "Does it fit?")),
          down(80, 279, 321), text(70, 304, "yes", 13, "play", "end"), path("M260 279V300H140V321m-4-4l4 4l4-4"), text(200, 294, "yes", 13, "play", "middle"), down(320, 279, 321), text(330, 304, "no", 13, "soft"),
          box(0, 328, 190, 58, "new", ("The whole world stays",), ("only changes go back",)), box(210, 328, 190, 58, "grey", ("The engine loads",), ("Archolos: 53,000 stay",))]
    return 386, "A save from another world: everything is read. No save or load in this world before: every object is read. The save you used last: the whole world stays. Another save: its file is read. If it fits, the whole world stays. Otherwise the engine loads, and in Archolos 53,000 objects stay.", b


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


def changes():
    """FastKeepWorld: what happens to an object"""
    b = [text(0, 14, "An object of the world", weight=600), text(250, 14, "The load", color="new", weight=600)]
    rows = (("Is as in the save", "leaves it"), ("Has other data", "gives them back"), ("Is gone, or too different", "makes it again"), ("Was not there yet", "removes it"))
    for i, (state, result) in enumerate(rows):
        y = 26 + i * 50
        b += [box(0, y, 210, 40, "ask", (state,)), right(217, y + 20, 243), box(250, y, 150, 40, "new", (result,))]
    return 216, "An object that is as in the save stays. One with other data gets them back. One that is gone or too different is made again. One that was not there yet is removed.", b


def snapshot_save():
    """FastKeepWorld: a save"""
    b = [text(0, 14, "The game", weight=600), text(210, 14, "Another thread", color="new", weight=600), box(0, 26, 190, 40, "grey", ("You save",)), down(95, 72, 88),
         box(0, 94, 190, 58, "new", ("Puts the older save", "aside")), down(95, 158, 174), box(0, 180, 190, 58, "new", ("Writes every object", "into memory")), right(196, 209, 206),
         box(210, 180, 190, 58, "new", ("Makes the file of the", "world from that")), down(305, 244, 260), box(210, 266, 190, 58, "new", ("Copies the files", "of other worlds")),
         down(305, 330, 346), box(210, 352, 190, 58, "new", ("Waits until all of it", "is on the disk")), left(204, 390, 194),
         down(95, 244, 260), box(0, 266, 190, 98, "grey", ("Waits",), ("or you play on, with", "SaveWhilePlaying")), box(0, 370, 190, 40, "play", ("“Game saved”",))]
    return 410, "The game puts the older save aside, writes every object into memory and waits. Another thread makes the file of the world, copies the files of other worlds and waits until all of it is on the disk. Then the game shows Game saved. With SaveWhilePlaying you play on instead of waiting.", b


def previous_save():
    """the folders of one slot"""
    b, y = [], 0
    rows = (("Before", (("savegame5", "older save", "grey"),)), ("While the game saves", (("savegame5", "new save, not complete", "new"), ("savegame5.old", "older save", "grey"))),
            ("After it", (("savegame5", "new save", "new"), ("previous-savegame5", "older save", "grey"))), ("When it was cut short", (("savegame5", "older save", "grey"),)))
    for label, folders in rows:
        b.append(text(0, y + 14, label, weight=600))
        b += [box(i * 205, y + 24, 195, 54, kind, (name,), (more,)) for i, (name, more, kind) in enumerate(folders)]
        y += 100
    return y - 22, "Before a save the slot holds the older one. While the game saves, the older one is in savegame5.old. After it, it is in previous-savegame5. When the save was cut short, the older one is back in the slot.", b


GRAPHS = {"who-loads": who_loads, "world-file": world_file, "kept-objects": kept_objects, "changes": changes, "background-save": background_save, "snapshot-save": snapshot_save, "previous-save": previous_save}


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
