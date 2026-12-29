"""Makes src/dll/story_gifts.inc: which event rewards a story flag means you have (TODO 5.56).

    py tools/make_story_gifts.py [rooms.json]

Reads the game's room scripts from build/catalog/rooms.json (made by `dotnet run --project tools/catalog`). A scene's
settings (AreaSettings) set a story flag and give treasure rows; settings without a flag of their own count for the flag
of the scene that leads to them (SetJump). Left out: a row only one of a flag's scenes gives (the Struggle's prize is the
winner's or the loser's), and one no flag leads to.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MASTER = (0x1016, 266)
WORLDS = "ZZ ES TT DI HB BB HE AL MU PO LK LM DC WI NM WM CA TR EH".split()


def scenes(rooms):
    out = []
    for r in rooms:
        for programs in r["programs"].values():
            for number, commands in programs.items():
                for c in commands:
                    if not c.startswith("AreaSettings"):
                        continue
                    flag = re.search(r"SetProgressFlag (0x[0-9A-Fa-f]+)", c)
                    jump = re.search(r"SetJump Type (\d+) World (\w+) Area (\d+) Entrance \d+ LocalSet (\d+)", c)
                    out.append({
                        "at": (r["world"], r["room"], int(number)),
                        "flag": int(flag[1], 16) if flag else None,
                        "rows": list(dict.fromkeys(int(x) for g in re.findall(r"SetInventory ([\d ]+)", c) for x in g.split())),
                        # a type 2 jump's room comes from the program number, one of a kind in its world (07localset.bin)
                        "to": (WORLDS.index(jump[2]), None if jump[1] == "2" else int(jump[3]), int(jump[4])) if jump else None,
                    })
    return out


def leads_to(scene, at):
    to = scene["to"]
    return to and to[2] and to[0] == at[0] and to[2] == at[2] and to[1] in (None, at[1])


def flags_before(all_scenes, at, seen=()):
    """The flags of the nearest scenes with one that lead to this one."""
    found = set()
    for s in all_scenes:
        if s["at"] not in seen and leads_to(s, at):
            found |= {s["flag"]} if s["flag"] is not None else flags_before(all_scenes, s["at"], (*seen, s["at"]))
    return found


def gifts(all_scenes):
    own, later = {}, {}
    for s in all_scenes:
        if not s["rows"]:
            continue
        if s["flag"] is not None:
            own[s["flag"]] = [r for r in own.get(s["flag"], s["rows"]) if r in s["rows"]]
        else:
            for flag in flags_before(all_scenes, s["at"]):
                later.setdefault(flag, []).extend(s["rows"])
    # In the script's order: a Drive Form looks for its second Keyblade once, as it is given. Master Form last, after every
    # world's Keyblade.
    table = dict.fromkeys((f, row) for d in (own, later) for f, rows in d.items() for row in rows)
    return sorted(table, key=lambda p: (p == MASTER, p[0]))


def check(table):
    # Seen in 263 of the players' saves: each of these flags comes with its item
    for pair in ((0x481E, 535), (0x300F, 262), (0x4814, 278), (0x4814, 496), (0x481A, 536), (0x862, 519)):
        assert pair in table, f"{pair[0]:#x} -> {pair[1]} is missing"
    assert table.index((0x8AA, 304)) < table.index((0x8AA, 286)), "Valor Form before Star Seeker"
    assert table[-1] == MASTER, "Master Form before a Keyblade"
    assert not {389, 390} & {row for _, row in table}, "the Struggle's prize differs per player"
    assert all(f & 0x3FF < 0x100 and f >> 10 < 0x13 for f, _ in table), "a flag outside the save's"


def main():
    source = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build/catalog/rooms.json"
    table = gifts(scenes(json.loads(source.read_text(encoding="utf-8"))))
    check(table)
    lines = ["// Story flag -> event reward (treasure row of type 1), made by tools/make_story_gifts.py. Don't edit by hand."]
    lines += [f"{{0x{f:04X}, {row}}}," for f, row in table]
    out = ROOT / "src/dll/story_gifts.inc"
    out.write_text("\n".join(lines) + "\n", encoding="ascii", newline="\r\n")
    print(f"{out}: {len(table)} rewards of {len({f for f, _ in table})} story flags")


if __name__ == "__main__":
    main()
