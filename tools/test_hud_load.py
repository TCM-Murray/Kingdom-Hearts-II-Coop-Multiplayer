"""TODO 3.51 (party_hud.cpp): the other player's portrait plays its hurt animation as it appears after a load, though nobody hit them.

    py tools/test_hud_load.py hud_load --slot 59

Each player is hit once by Dusks (fx_room, god mode), then both go to another world and back, four loads. PASS = no hit event on the other
player's gauge within 2 s of its first show, in both games. The old version plays one on most loads. Pictures: each game 0.3 s after the show.
"""
import os, struct, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_extra_copy as t  # noqa: E402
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


t.SCENARIOS["hud_load"] = hud_load
if __name__ == "__main__":
    sys.argv += ["--pick", "8", "--env", "KH2COOP_ENEMY_GOD=1"]  # else Donald and Goofy beat them before anyone is hit
    sys.exit(t.main())
