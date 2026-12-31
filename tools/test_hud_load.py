"""TODO 3.51 (party_hud.cpp): the other player's portrait plays its hurt animation as it appears after a load, though nobody hit them.
And TODO 3.52: it doesn't slide in with the rest of the HUD (hud_slide).

    py tools/test_hud_load.py hud_load --slot 59

Each player is hit once by Dusks (fx_room, god mode), then both go to another world and back, four loads. PASS = no hit event on the other
player's gauge within 2 s of its first show, in both games. The old version plays one on most loads. Pictures: each game 0.3 s after the show.

    py tools/test_hud_load.py hud_slide --slot 59

New rooms, the same rooms again and two skipped scenes. Each game's animation numbers of the three gauges' root parts are read as fast as they come: 0x47 is the slide in,
0x48 / 0x43 idle, 0x44 to 0x46 a hit (F1819). PASS = each time Donald's or Goofy's gauge slides in, the other player's does too, for as long.
--seconds N: also films each window at 60 a second, N seconds from the load or the skip (hud_slide_<moment>_<copy>.mp4).
"""
import os, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_extra_copy as t  # noqa: E402
import test_boss_end  # noqa: E402
import test_issue11 as i11  # noqa: E402
from test_extra_copy import actor_pos, bench, find, peek, read_u  # noqa: E402
from test_run_1230 import NAME, alive_or_fail, setup  # noqa: E402

HIT, SHOWN = "the other Sora's gauge played hit event", "shown in the third gauge"
ROOMS = ((0x07, 0x00), (0x04, 0x06), (0x05, 0x0B), (0x04, 0x06))


def donald(c):
    """(his MP, the most, what is left of his recharge) in this game, or None."""
    act = bench.actor_by_model(c, "P_EX020")
    if not act:
        return None
    s = read_u(c, act + 0x5C0, 8)
    return read_u(c, s + 0x180), read_u(c, s + 0x184), round(struct.unpack("<f", peek.read(c.game.h, s + 0x1BC, 4))[0])


def hud_load(copies, a, out):
    host, _ = copies
    t.fx_room(copies, a, out)
    spot = next((actor_pos(host, act) for act, model in bench.actors(host) if model.startswith("M_EX")), None)
    for i, c in enumerate(copies if spot else ()):
        bench.debug(c.name, 15, spot[0] + 80.0 * i, spot[1], spot[2], fmt="<Iifff")
    setup("both players hit once", lambda: all(find(c.since(0), HIT) for c in copies), 60, copies)
    if max(len(find(c.all, HIT)) for c in copies) > 14:
        out.append("SETUP FAILURE: too many hits before the first load: the log says only 20 of them")
        return False
    wrong = 0
    for n, room in enumerate(ROOMS, 1):
        marks = {c.name: c.mark() for c in copies}
        bench.warp(*room)
        time.sleep(2)
        pictured = set()

        def shown():
            for c in copies:
                if c.name not in pictured and c.room() == room and find(c.since(marks[c.name]), SHOWN):
                    pictured.add(c.name)
                    time.sleep(0.3)
                    bench.screenshot(c.hwnd, os.path.join(t.OUT, f"hud_load_{n}_{c.name}.png"))
            return len(pictured) == 2
        setup(f"both portraits up in {room[0]:02X}/{room[1]:02X}", shown, 90, copies)
        time.sleep(3)
        alive_or_fail(copies)
        out.append(f"load {n}: Donald's MP, the most, his recharge left: Host {donald(copies[0])}, Client {donald(copies[1])}")
        for c in copies:
            lines = c.since(marks[c.name])
            shows, hits = [i11.at(l) for l in find(lines, SHOWN)], [i11.at(l) for l in find(lines, HIT)]
            false = [round(h - s, 2) for h in hits for s in shows if 0 <= h - s < 2]
            wrong += len(false)
            out.append(f"load {n} ({room[0]:02X}/{room[1]:02X}), the {NAME[c.name]}'s screen: hurts on the other's portrait as it appears "
                       f"{[f'{x} s after' for x in false] or 'none'}: {'WRONG' if false else 'right'}")
    return not wrong


HUD, FRIENDS, ROOT, SLIDE = 0xABCD20, (0xABD250, 0xABD258), 0x370, 0x47  # game.hpp kHudSystem; Donald's and Goofy's gauges; a gauge's root part


def gauges(c):
    """{who: its gauge} in this game's HUD now; the other player's is the one in group 7 with its own actor (party_hud.cpp)."""
    base = c.game.base
    out = {n: read_u(c, base + g, 8) for n, g in zip(("Donald's", "Goofy's"), FRIENDS)}
    e = read_u(c, read_u(c, base + HUD, 8) + 8, 8)
    for _ in range(400):
        if not e:
            break
        if read_u(c, e + 0x14) == 7 and read_u(c, e + 0x34) == 2 and read_u(c, e + 0x38) == 2:
            out["the other player's"] = e
            break
        e = bench.decode(c, read_u(c, e + 8))
    return {n: g for n, g in out.items() if g}


# (what, room, its programs or None, a scene to skip first): the game leaves the slide out when it shows a new room's name (F1819)
MOMENTS = (("a new room", (0x07, 0x00), None, False), ("the same room again", (0x07, 0x00), None, False),
           ("a scene that ends in its own room", (0x02, 0x1B), (1, 0, 1), True), ("a scene, then its room", (0x02, 0x19), (2, 0, 1), True),
           ("a landing from the World Map", (0x04, 0x0D), (0, 0, 18), False), ("a landing from the World Map", (0x08, 0x00), (0, 0, 17), False),
           ("a landing from the World Map", (0x0A, 0x06), None, False))


def hud_slide(copies, a, out):
    t.load_both(copies, a.slot, a.room)
    good, slid = True, 0
    for n, (what, room, programs, scene) in enumerate(MOMENTS, 1):
        rows, stop = {c.name: [] for c in copies}, threading.Event()

        def watch(c, seen):
            found, built = {}, None
            while not stop.is_set():
                try:
                    now = [read_u(c, c.game.base + g, 8) for g in FRIENDS]
                    if c.room() == room and any(now):
                        if now != built or "the other player's" not in found:
                            found, built = gauges(c), now
                        seen.append((time.time(), {who: (read_u(c, g + ROOT + 0x1D4), read_u(c, g + 0x10), read_u(c, g + 0x40, 8) != 0) for who, g in found.items()}))
                    else:
                        found = {}
                except (OSError, TypeError, struct.error):
                    found = {}
                time.sleep(0.002)

        def runs(c):  # the other player's portrait is on a HUD that isn't paused
            _, last = rows[c.name][-1] if rows[c.name] else (0, {})
            _, flags, actor = last.get("the other player's", (0, 0x100, False))
            return actor and not flags & 0x102
        door = 0x63 if "World Map" in what else 0  # what a landing asks for (F138)
        if door:
            bench.warp(0x0F, 0x00)
            setup("both on the World Map", lambda: all(c.room() == (0x0F, 0x00) and c.game.sora() for c in copies), 90, copies)
            time.sleep(6)
        marks, films = {c.name: c.mark() for c in copies}, []
        if programs:
            bench.debug("A", 12, *room, door, 0, *programs, 0, fmt="<IiBBBBHHHH")
        else:
            bench.warp(*room, door=door)
        if scene:
            setup("the scene in both", lambda: all(find(c.since(marks[c.name]), "scene log: cutscene '") for c in copies), 90, copies)
            time.sleep(4)
        for c in copies:
            threading.Thread(target=watch, args=(c, rows[c.name]), daemon=True).start()
        if a.seconds != 420:
            films = [t.record_window(c, os.path.join(t.OUT, f"hud_slide_{n}_{c.name}.mp4"), a.seconds, 60) for c in copies]
        if scene and not test_boss_end.skip(copies[0]):
            raise bench.Failed("SETUP FAILURE: the scene wasn't skipped")
        setup(f"both portraits up in {room[0]:02X}/{room[1]:02X}", lambda: all((scene or find(c.since(marks[c.name]), SHOWN)) and runs(c) for c in copies), 90, copies)
        time.sleep(4)
        stop.set()
        for f in films:
            f.wait(60)
        alive_or_fail(copies)

        def began(c):
            first = {who: next((at for at, now in rows[c.name] if who in now and now[who][0] == SLIDE and now[who][2] and not now[who][1] & 0x102), None)
                     for who in ("Donald's", "Goofy's", "the other player's")}
            return "" if None in first.values() else " (it began %+.2f s after Donald's)" % (first["the other player's"] - first["Donald's"])
        for c in copies:
            spans = {}
            for (at, now), (later, _) in zip(rows[c.name], rows[c.name][1:]):
                for who, (seq, flags, actor) in now.items():
                    if actor and not flags & 0x102:  # shown, and the HUD runs
                        spans.setdefault(who, []).append((later - at, seq))
            long = {who: sum(d for d, seq in v if seq == SLIDE) for who, v in spans.items()}
            order = {who: [hex(q) for i, (_, q) in enumerate(v) if not i or v[i - 1][1] != q][:6] for who, v in spans.items()}
            theirs = max((long.get(w, 0.0) for w in ("Donald's", "Goofy's")), default=0.0)
            ours = long.get("the other player's", 0.0)
            ok = abs(theirs - ours) < 0.1
            good &= ok
            slid += theirs > 0.1
            out.append(f"{n} {what} ({room[0]:02X}/{room[1]:02X}), the {NAME[c.name]}'s screen: the slide in lasted {theirs:.2f} s for the companions, {ours:.2f} s for "
                       f"the other player{began(c)}: {'right' if ok else 'WRONG'}; the game left it out: {read_u(c, c.game.base + 0xABC510, 1)}; animations {order}")
    if slid < 4:
        out.append(f"SETUP FAILURE: the companions' gauges slid in on only {slid} of {2 * len(MOMENTS)} screens")
        return False
    return good


t.SCENARIOS.update({"hud_load": hud_load, "hud_slide": hud_slide})
if __name__ == "__main__":
    sys.argv += ["--pick", "8", "--env", "KH2COOP_ENEMY_GOD=1"]  # else Donald and Goofy beat them before anyone is hit
    sys.exit(t.main())
