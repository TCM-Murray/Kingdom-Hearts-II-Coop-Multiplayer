"""GitHub issue 13 (TODO 1.563): after the Twilight Thorn's RC a player stays unseen, only the Keyblade is left.

    py tools/test_i13_thorn.py thorn_hidden --slot 3 --by B|A     --by: whose Roxas is looked at (in his own game)
    py tools/test_i13_thorn.py thorn_cut --slot 3 --by B|A        --by: the player the boss grabs

thorn_hidden: the state itself, written by hand (his body's part-colour slot, as the grab's motion does): it says whether that is what
the report saw. PASS = he is seen again by himself within 1 s; the pictures show him before, hidden and after.
thorn_cut: the real grab, a pause of 1 s in its last motion (258) while the body is see-through (frames 128 to 168): 0.1.2's Host lets a
held Client go in a pause (TODO 1.547). PASS = 1.5 s after it his body's slots hide nothing any more, in both games.
"""
import os, struct, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import kh2cmd  # noqa: E402
import netbench  # noqa: E402
import test_extra_copy as t  # noqa: E402
from test_extra_copy import actor_pos, bench, head, load_both, peek, read_u, write_mem  # noqa: E402
from test_i12_holds import PAUSE, menu  # noqa: E402
from test_run_1230 import alive_or_fail, setup  # noqa: E402

THORN = (0x02, 0x22)  # programs 157: the boss of the prologue
SLOTS, LAST, MOTION, CLOCK = 0xAC4, 0xB34, 0x180, 0x19C
FINISH = 258
NAME = {"A": "Host", "B": "Client"}


def hidden(c, actor):
    """The parts of this body that are see-through now, by its eight slots."""
    rows = struct.iter_unpack("<IIff", peek.read(c.game.h, actor + SLOTS, 0x80))
    return [hex(parts) for parts, colour, much, _ in rows if parts and not colour >> 24 and much > 0]


def shot(c, name):
    bench.screenshot(c.hwnd, os.path.join(t.OUT, f"thorn_{name}_{c.name}.png"))


def to_thorn(copies, a):
    load_both(copies, a.slot, a.room)
    bench.warp(*THORN, 157)
    setup("both at the Twilight Thorn", lambda: all(c.room() == THORN and c.game.sora() and bench.actor_by_model(c, "B_EX100") and
                                                    netbench.find_copy(c.game) for c in copies), 90, copies)
    time.sleep(6)
    alive_or_fail(copies)


def thorn_hidden(copies, a, out):
    to_thorn(copies, a)
    me = copies[0] if a.by == "A" else copies[1]
    body = head(me)
    shot(me, "before")
    write_mem(me, body + LAST, struct.pack("<IIff", 1, 0x00808080, 1.0, 0.0))
    time.sleep(0.12)
    at_once = hidden(me, body)
    shot(me, "hidden")
    time.sleep(1.0)
    later = hidden(me, body)
    shot(me, "after")
    alive_or_fail(copies)
    out.append(f"the {NAME[me.name]}'s Roxas ({bench.model_of(me, body)}): see-through parts right after {at_once}, 1 s later {later}: "
               f"{'right' if not later else 'WRONG, he stays unseen'} (look at the three pictures)")
    return not later


def thorn_cut(copies, a, out):
    host, client = copies
    held, free = (host, client) if a.by == "A" else (client, host)
    to_thorn(copies, a)
    boss = bench.actor_by_model(host, "B_EX100")
    end, cut = time.time() + 150, None
    asked = 0
    while time.time() < end and not cut:
        alive_or_fail(copies)
        p = actor_pos(host, boss)
        body = head(held)
        motion = read_u(held, body + MOTION)
        if motion < 252:  # free: beside the boss, the other one far away, and the move asked for
            bench.debug(held.name, 15, p[0] + 200, -30.0, p[2], fmt="<Iifff")
            bench.debug(free.name, 15, p[0] - 1500, -30.0, p[2], fmt="<Iifff")
            if time.time() - asked > 15:
                asked = time.time()
                kh2cmd.query(bench.COPIES["A"]["debug"], f"act {boss:x} atk_thorn")
            time.sleep(0.3)
            continue
        if motion == FINISH:
            clock = struct.unpack("<f", peek.read(held.game.h, body + CLOCK, 4))[0]
            if clock < 134:
                continue
            if clock < 160:
                before = hidden(held, body)
                shot(held, "in_the_grab")
                held.game.pad.run(["tap", "start"])  # the interruption players can make: the old version's Host lets the Client go
                setup("both games paused", lambda: all(menu(c) == PAUSE for c in copies), 4, copies)
                at = struct.unpack("<f", peek.read(held.game.h, head(held) + CLOCK, 4))[0]
                time.sleep(1)
                cut = (clock, before, at)
                held.game.pad.run(["tap", "start"])
                break
        held.game.pad.run(["tap", "triangle", "wait", "60"])
    if not cut:
        out.append("SETUP FAILURE: his last grab motion never came, or its see-through part was missed")
        return False
    time.sleep(1.5)
    alive_or_fail(copies)
    left = {c.name: hidden(c, head(c) if c is held else netbench.find_copy(c.game)) for c in copies}
    for c in copies:
        shot(c, "after_the_cut")
    out.append(f"the {NAME[held.name]} held, paused at frame {cut[0]:.0f} of motion {FINISH} (stood at {cut[2]:.0f}), see-through then {cut[1]}; 1.5 s after the pause on the Host's screen "
               f"{left['A']}, on the Client's {left['B']}: {'right' if not any(left.values()) else 'WRONG'}")
    if not cut[1]:
        out.append("SETUP FAILURE: he wasn't see-through as it was cut: nothing proven")
        return False
    return not any(left.values())


t.SCENARIOS.update({f.__name__: f for f in (thorn_hidden, thorn_cut)})
if __name__ == "__main__":
    sys.exit(t.main())
