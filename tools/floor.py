"""floor.py: where a room has ground, from its own collision file (OpenKH docs/kh2/file/type/coct.md), so a bench never puts a
player over a drop. `py tools/floor.py [log ...]`: checks it against the places a Sora really stood at in those logs."""
import functools
import os
import struct
import sys

import numpy as np

MAPS = "D:/SteamLibrary/steamapps/common/KINGDOM HEARTS openkh/data/kh2/map"
WORLDS = "zz es tt di hb bb he al mu po lk lm dc wi nm wm ca tr eh".split()
LIFT = 30.0  # a player is put this far above the ground (y grows downward)
DROP = 2500.0  # a floor deeper than this under the place asked for is no ground: the player would fall out of the room
RISE = 300.0  # one higher than this over it neither: a roof or a wall's top
EDGE = 3  # steps of 50 units kept from an edge


@functools.lru_cache(None)
def triangles(world, room):
    """The room's walkable triangles (n, 3, xyz) in the game's own coordinates, or None with no such file."""
    try:
        data = open(os.path.join(MAPS, f"{WORLDS[world]}{room:02d}.map"), "rb").read()
    except (OSError, IndexError):
        return None
    out = []
    for i in range(struct.unpack_from("<I", data, 4)[0]):
        kind, _, _, at, _ = struct.unpack_from("<HH4sII", data, 0x10 + 0x10 * i)
        if kind != 6 or data[at:at + 4] != b"COCT":  # 6: the players' and enemies' collision (not the camera's or the light's)
            continue
        part = lambda n: struct.unpack_from("<II", data, at + 0x10 + 8 * n)
        off, size = part(4)
        points = np.frombuffer(data, "<f4", size // 4, at + off).reshape(-1, 4)[:, :3]
        off, size = part(3)
        for a, b, c, d in np.frombuffer(data, "<i2", size // 2, at + off).reshape(-1, 8)[:, 1:5]:
            out += [points[[a, b, c]]] + ([points[[a, c, d]]] if d >= 0 else [])
    if not out:
        return None
    t = np.array(out, float)
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    return t[np.abs(n[:, 1]) > 0.5 * np.linalg.norm(n, axis=1)]  # no walls, nothing too steep to stand on


def heights(world, room, x, z):
    """The y of every floor over or under (x, z), top first; [] = none; None = the room's file isn't here."""
    t = triangles(world, room)
    if t is None:
        return None
    a, b, c = t[:, 0], t[:, 1], t[:, 2]
    area = (b[:, 0] - a[:, 0]) * (c[:, 2] - a[:, 2]) - (c[:, 0] - a[:, 0]) * (b[:, 2] - a[:, 2])
    v = ((x - a[:, 0]) * (c[:, 2] - a[:, 2]) - (c[:, 0] - a[:, 0]) * (z - a[:, 2])) / area
    w = ((b[:, 0] - a[:, 0]) * (z - a[:, 2]) - (x - a[:, 0]) * (b[:, 2] - a[:, 2])) / area
    on = (v >= -1e-3) & (w >= -1e-3) & (v + w <= 1.001)
    return sorted(set(np.round((a[:, 1] + v * (b[:, 1] - a[:, 1]) + w * (c[:, 1] - a[:, 1]))[on], 1).tolist()))


def stands(world, room, at):
    """Whether a player at `at` has the file's floor right under it."""
    return any(abs(h - at[1]) < LIFT + 15 for h in heights(world, room, at[0], at[2]) or [])


def spot(world, room, x, y, z, here=None):
    """The place asked for, at least LIFT above its floor; over no ground (or a drop of more than DROP): the nearest place on the
    way to `here`, where the player last stood, that has some. Unchanged where the file can't tell (a boss's own arena, a ship)."""
    def ground(x, z, y=y):  # the height to be put at there, None = no ground
        near = [h for h in heights(world, room, x, z) or [] if y - RISE <= h <= y + DROP]
        under = [h for h in near if h >= y - 2 * LIFT]
        return min(y, (min(under) if under else max(near)) - LIFT) if near else None
    if (top := ground(x, z)) is not None:
        return x, top, z
    if here is None or not stands(world, room, here):
        return x, y, z
    y = here[1]  # its level from here on: what it was to stand beside may be falling itself
    dx, dz = here[0] - x, here[2] - z
    steps = max(1, int((dx * dx + dz * dz) ** 0.5 // 50))
    on = [k for k in range(1, steps + 1) if ground(x + dx * k / steps, z + dz * k / steps, y) is not None] or [steps]
    k = on[0] + EDGE if on[0] + EDGE in on else on[0]
    x, z = x + dx * k / steps, z + dz * k / steps
    return x, ground(x, z, y) if k < steps else y - LIFT, z


def main():
    import collections
    import re
    rooms, seen = collections.defaultdict(list), {}
    for path in sys.argv[1:]:
        last = []
        for l in open(path, encoding="utf-8", errors="replace"):
            m = "parity: " in l and re.search(r" room=(\w\w)(\w\w) .*? sora=(-?\d+),(-?\d+),(-?\d+)", l)
            if not m:
                continue
            place = (int(m[1], 16), int(m[2], 16), *map(int, m.groups()[2:]))
            last = (last + [place])[-4:]
            if len(last) == 4 and len({(p[0], p[1], p[3]) for p in last}) == 1 and place[2:] != (0, 0, 0) and (place[:2], place[2] // 50, place[4] // 50) not in seen:
                seen[(place[:2], place[2] // 50, place[4] // 50)] = 1
                rooms[place[:2]].append(place[2:])
    if not sys.argv[1:]:  # the courtyard al03, a drop past x 1600 (falls of 2026-12-28)
        stood = (-400.0, 0.0, 700.0)
        assert spot(7, 3, 100.0, 0.0, 700.0, stood) == (100.0, -LIFT, 700.0) == spot(7, 3, 100.0, 80.0, 700.0, stood)
        assert spot(7, 3, 100.0, -1500.0, 700.0, stood) == (100.0, -1500.0, 700.0)  # in the air on purpose
        for far in ((1999.0, 0.0, 489.0), (-2000.0, 3.0, 0.0), (1810.0, 9000.0, -197.0)):
            assert stands(7, 3, spot(7, 3, *far, stood)) and spot(7, 3, *far) == far
        print("floor.py: ok")
        return
    good = total = 0
    for (w, r), places in sorted(rooms.items()):
        gaps = [min((abs(y - h) for h in hs), default=9999) if (hs := heights(w, r, x, z)) is not None else None for x, y, z in places]
        if None in gaps:
            print(f"{w:02X}/{r:02X}: no file")
            continue
        ok = sum(g <= 12 for g in gaps)
        good, total = good + ok, total + len(gaps)
        print(f"{WORLDS[w]}{r:02d} {w:02X}/{r:02X}: {ok} of {len(gaps)} places on a floor of the file"
              + "".join(f" {p}:{g:.0f}" for p, g in list(zip(places, gaps)) if g > 12)[:150])
    print(f"in all {good} of {total}")


if __name__ == "__main__":
    main()
