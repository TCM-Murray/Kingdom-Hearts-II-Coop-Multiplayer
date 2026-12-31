"""Four faults of GitHub issue 12 (docs/BENCHES.md): who is held, down, pushed or paused, and how it ends.

    py tools/test_i12_holds.py pause_hold --slot 45                                                    TODO 1.547
    py tools/test_i12_holds.py dash_down --slot 59 --env KH2COOP_GOD=0 --env KH2COOP_DOWN_SECONDS=8     TODO 1.548
    py tools/test_i12_holds.py same_spot --slot 59                                                     TODO 1.559
    py tools/test_i12_holds.py menu_after_restart --slot 59                                            TODO 6.23

pause_hold: Data Luxord (12/0E) holds the Client in his card game, nobody picks a card, and the Client pauses for 5 s, then in a second
fight for 70 s. PASS = no let go in the pause, still held 1 s after it, and Luxord's own let go about 5 s of play after the game began
(5.02 to 5.10 s in 60 of 76 kept games with no pick; the others had another hold in between).
dash_down: the empty Underdrome (06/0D), the Client knocked out in the middle of a Quick Run, the Host far away so nobody helps him up.
PASS = he slides 100 at most once down, and right after the get-up the stick alone moves him 200 or more in 1.5 s.
same_spot: the same room; both put on one spot at the same moment, then both run the same way for 1 s and stop, twice. PASS = each time
neither moves more than 40 in the 8 s after both stand, and they stood within 60 of each other (they touch at 63 to 77, F111) both ways.
menu_after_restart: the Client is on the shared Start menu's PAUSE; the Host's game is killed, started again, loads the save and opens
Start before it has heard from the Client (kept silent until then, as in the report: else the Host counts its menus on from the Client's
number and the fault can't show). PASS = the Client's Start menu opens too and stays, and both run again once both have closed it.

Donald and Goofy: out of the Underdrome (they push, and heal who is down); at Luxord and in the menus they change nothing. Only
menu_after_restart plays in the save's own room: both walk off its save point first.
"""
import math, os, re, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import netbench  # noqa: E402
import test_abilities as ab  # noqa: E402
import test_extra_copy as t  # noqa: E402
from test_extra_copy import actor_pos, bench, find, head, load_both, read_u, write_mem  # noqa: E402
from test_run_1230 import NAME, alive_or_fail, setup  # noqa: E402

LUXORD, BEGIN, LET_GO = "B_EX150_LV99", "we used command 458 of our B_EX150", "ran the host's let go on our Sora"
NONE, PAUSE, START = 0xFF, 0x08, 0x0A  # the open menu
DASH, QUICK_RUN = 0x10, 203  # the action, its motion

menu = lambda c: read_u(c, c.game.base + 0x7435D0, 1)
me = lambda c: actor_pos(c, head(c))
tele = lambda c, x, y, z: bench.debug(c.name, 15, x, y, z, fmt="<Iifff")


def held_for(lines):
    """From the Client's log, its card game's start first: seconds of play to the let go, the pause taken out; None = not let go yet."""
    at = lambda text: next((ab.i11.at(l) for l in lines if text in l), None)
    start, opened, closed, end = map(at, (BEGIN, "our player opened the combat pause", "our player closed the combat pause", LET_GO))
    if end is None:
        return None
    return end - start - (max(0.0, min(closed or end, end) - opened) if opened else 0.0)


def pause_hold(copies, a, out):
    host, client = copies
    held = lambda: read_u(client, head(client) + 0x18C) >> 14 & 1 and 252 <= (bench.motion(client, head(client)) or 0) <= 255
    for n, secs in ((1, 5), (2, 70)):
        if n == 1:
            load_both(copies, a.slot, a.room)
        else:
            t.luxord_retry(copies)
        bench.warp(0x12, 0x0E, 101)
        setup("both at Data Luxord", lambda: all(c.room() == (0x12, 0x0E) and c.game.sora() and bench.actor_by_model(c, LUXORD) for c in copies), 90, copies)
        m, end, put = client.mark(), time.time() + 90, 0.0
        while True:  # as card_place: the Client beside him, the Host 300 away and still
            alive_or_fail(copies)
            if find(client.since(m), BEGIN):
                m += next(i for i, l in enumerate(client.since(m)) if BEGIN in l)
                try:  # in kept logs he sometimes doesn't take a press: then the pressing goes on
                    bench.wait("Luxord to hold the Client", held, 3, copies, 0.1)
                    break
                except bench.Failed:
                    m = client.mark()
            if time.time() > end:
                out.append(f"SETUP FAILURE: round {n}: Luxord never took the Client into his card game in 90 s")
                return False
            if time.time() - put > 2:
                put = time.time()
                for c, d in ((client, 80.0), (host, 300.0)):
                    if lux := bench.actor_by_model(c, LUXORD):
                        x, y, z = actor_pos(c, lux)
                        tele(c, x + d, y, z)
            client.game.pad.run(["tap", "triangle", "wait", "8", "tap", "cross", "wait", "8"])
        h = host.mark()
        client.game.pad.run(["tap", "start"])
        setup("both games paused", lambda: all(menu(c) == PAUSE for c in copies), 4, copies)
        gone = lambda: find(client.since(m), LET_GO) or find(host.since(h), "grab sync: the copy is free again")
        start = time.time()
        while time.time() - start < secs and not gone():
            alive_or_fail(copies)
            time.sleep(0.1)
        if gone():
            out.append(f"round {n}: let go {time.time() - start:.1f} s into a pause of {secs} s: WRONG ({gone()[0][:150]})")
            return False
        client.game.pad.run(["tap", "start"])
        setup("both games running again", lambda: all(menu(c) == NONE for c in copies), 6, copies)
        time.sleep(1)
        still, motion = bool(held()), bench.motion(client, head(client))
        out.append(f"round {n}: a pause of {secs} s, no let go in it; 1 s after it the Client is {'still held' if still else 'FREE'} (motion {motion}): {'right' if still else 'WRONG'}")
        end = time.time() + 15
        while time.time() < end and (played := held_for(client.since(m))) is None:
            alive_or_fail(copies)
            time.sleep(0.1)
        good = played is not None and 4.0 <= played <= 6.5
        out.append(f"round {n}: Luxord let him go after {'never (15 s waited)' if played is None else f'{played:.2f} s'} of play, the pause not counted (5.0 alone, 4 to 6.5 allowed): {'right' if good else 'WRONG'}")
        if not (still and good):
            return False
    return True


def dash_down(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    # Second Chance and Once More out, or he stays up
    ab.underdrome(copies, {"A": (), "B": ab.GROWTH}, (*ab.GROWTH_ALL, *ab.SURVIVE), True)
    if (level := read_u(client, ab.sheet(client) + 0x1F1, 1)) != 2:
        out.append(f"SETUP FAILURE: the Client's Quick Run is at level {level}, not 2")
        return False
    x, y, z = me(client)
    cx, _, cz = client.game.camera()  # he dashes away from the camera; the Host stands behind it
    far = 1200 / (math.hypot(cx - x, cz - z) or 1.0)
    rows, stop = [], threading.Event()
    ab.sampler(stop, lambda: (bench.motion(client, head(client)), t.action_of(client, head(client))[0], me(client)), rows)
    try:
        for n in range(1, 5):
            tele(host, x + far * (cx - x), y - 30, z + far * (cz - z))
            tele(client, x, y - 30, z)
            time.sleep(1.5)
            m = client.mark()
            down = lambda: find(client.since(m), "down instead of dead")
            press = threading.Thread(target=ab.MOVES["Quick Run"][0], args=(client.game.pad,), daemon=True)
            press.start()
            end = time.time() + 1.5
            while time.time() < end and rows[-1][1][0] != QUICK_RUN:
                time.sleep(0.005)
            bench.debug("A", 3, 9999)  # a deadly hit on his double, which reaches him about 0.1 s later
            press.join()
            end = time.time() + 2
            while time.time() < end and not down():
                alive_or_fail(copies)
                time.sleep(0.05)
            if not down():
                out.append(f"try {n}: the hit didn't knock him out")
                continue
            when = ab.i11.at(down()[0])
            motion, action, _ = [r for r in rows if r[0] < when][-1][1]
            up = lambda: find(client.since(m), "downed: control is back")
            setup("the Client up again", up, 40, copies)
            if action == DASH and motion == QUICK_RUN:
                break
            out.append(f"try {n}: knocked out in motion {motion}, action {action:#x}: not in the dash")
        else:
            out.append("SETUP FAILURE: never knocked out in the middle of a Quick Run")
            return False
        here = me(client)
        client.game.run(math.degrees(math.atan2(z - here[2], x - here[0])), 1500)  # back the way he came
        walked, back = math.dist(me(client), here), ab.i11.at(up()[0])
    finally:
        stop.set()
    lying = [p for ts, (_, _, p) in rows if when <= ts < back]
    slid = max(math.dist(p, lying[0]) for p in lying)
    moves = sorted({mo for ts, (mo, _, _) in rows if ts > back})
    out.append(f"knocked out in motion {motion}, action {action:#x}, up again {back - when:.1f} s later")
    out.append(f"he slid {slid:.0f} once down (100 at most): {'right' if slid <= 100 else 'WRONG'}")
    out.append(f"after the get-up the stick alone moved him {walked:.0f} in 1.5 s (200 at least; motions {moves}): {'right' if walked >= 200 else 'WRONG'}")
    return slid <= 100 and walked >= 200  # the hit's own frame and the next still move him, about 27 each


def same_spot(copies, a, out):
    load_both(copies, a.slot, a.room)
    ab.underdrome(copies, {"A": (), "B": ()}, (), True)
    x, y, z = me(copies[0])
    stand = lambda: all(bench.motion(c, who) == 0 for c in copies for who in (head(c), netbench.find_copy(c.game)))
    close, far_off = [0, 0], []  # watched on one spot after running there, after being put there
    for n in range(1, 41):
        if close[0] and close[1] > 1:
            break  # the two run off at slightly different times: more tries until they stop on one spot
        if n % 2:
            for c, side in zip(copies, (-100, 100)):  # both come from the same side, so each sees the other arrive behind it
                tele(c, x - 500, y - 30, z + side)
            time.sleep(1.5)
            setup("both standing", stand, 5, copies)
            for _ in range(3):  # written on the floor itself: a teleport's drop is no standing. Three frames, in case the game writes too
                for c in copies:
                    write_mem(c, head(c) + 0x670, struct.pack("<3f", x, y, z))
                time.sleep(0.02)
        else:
            bench.both(lambda c: c.game.run(0, 1000), copies)
        time.sleep(0.6)  # the other's double follows a moment later
        setup("both standing on both screens", stand, 5, copies)
        at = [me(c) for c in copies]
        gap, moved, end = math.dist(*at), [0.0, 0.0], time.time() + 8
        if gap > 60 or n % 2 and close[1] > 1:  # no use watching: not on one spot, or seen twice already
            far_off += [round(gap)] if gap > 60 else []
            continue
        while time.time() < end and max(moved) < 300:
            alive_or_fail(copies)
            moved = [max(far, math.dist(p, me(c))) for far, p, c in zip(moved, at, copies)]
            time.sleep(0.05)
        close[n % 2] += 1
        good = max(moved) <= 40
        out.append(f"{'put on one spot' if n % 2 else 'ran there together'}: {gap:.0f} apart as both stand; in the next {8 - max(0.0, end - time.time()):.1f} s "
                   f"the {NAME['A']} moved {moved[0]:.0f}, the {NAME['B']} {moved[1]:.0f} (40 at most): {'right' if good else 'WRONG'}")
        if not good:
            return False
    out.append(f"tries that ended over 60 apart, not watched: {far_off}")
    if not all(close):
        out.append(f"SETUP FAILURE: never within 60 of each other after {'running there' if close[1] else 'being put there'}")
        return False
    return True


def menu_after_restart(copies, a, out):
    client = copies[1]
    session = lambda c, mark, step: int(re.search(r"session (\d+)", find(c.since(mark), f"start menu: phase {step}")[-1])[1])
    load_both(copies, a.slot, a.room)
    bench.both(lambda c: c.game.pad.run(["stick", "0", "1", "2500", "wait", "1500"]), copies)  # off the save point
    m = client.mark()
    client.game.pad.run(["tap", "start"])
    setup("the shared Start menu in both games", lambda: all(menu(c) == START for c in copies), 6, copies)
    time.sleep(1)
    client.game.pad.run(["tap", "start"])
    setup("the Client on its PAUSE", lambda: menu(client) == PAUSE and menu(copies[0]) == START and find(client.since(m), "start menu: phase 1 -> 2"), 5, copies)
    before = session(client, m, "1 -> 2")
    copies[0].proc.kill()
    setup("the Client to miss the Host", lambda: find(client.since(m), "link watch: connection lost"), 20, [client])
    bench.debug("B", 36, 600000)  # the Client's game sends nothing until the Host's menu is up
    host = copies[0] = bench.launch(a.run_env, names=("A",), keep_running=True)[0]
    t.scene.load_slot(host.game, a.slot, a.room)
    time.sleep(3)
    h = host.mark()
    host.game.pad.run(["tap", "start"])
    setup("the Host's Start menu after its restart", lambda: menu(host) == START and find(host.since(h), "start menu: phase 0 -> 1"), 6, copies)
    bench.debug("B", 36, 1)
    after = session(host, h, "0 -> 1")
    setup("the Client to hear the new game", lambda: find(client.since(m), "the other game restarted"), 30, copies)
    out.append(f"the Client left menu number {before}, the restarted Host opened number {after}")
    if after > before:
        out.append("SETUP FAILURE: the Host's number is above the Client's: the fault can't show")
        return False
    seen, start, since = [], time.time(), None
    while time.time() - start < 20 and not (since and time.time() - since > 4):  # up, and still there 4 s later
        alive_or_fail(copies)
        now = menu(client)
        seen += [f"{now:02X}"] * (seen[-1:] != [f"{now:02X}"])
        since = (since or time.time()) if now == START else None
        time.sleep(0.05)
    good = bool(since) and time.time() - since > 4 and menu(host) == START
    out.append(f"the Host in its Start menu ({menu(host):02X}), the Client's menu over {time.time() - start:.0f} s: {' '.join(seen)} "
               f"(0A its Start menu, 08 a pause, FF it plays on): {'paused with the Host: right' if good else 'NOT paused: WRONG'}")
    if not good:
        return False
    host.game.pad.run(["tap", "start", "wait", "1000"])
    client.game.pad.run(["tap", "start"])
    try:
        bench.wait("both running again", lambda: all(menu(c) == NONE for c in copies), 8, copies)
    except bench.Failed:
        alive_or_fail(copies)
        good = False
    out.append(f"both closed it: menus {menu(host):02X} and {menu(client):02X} (FF wanted): {'right' if good else 'WRONG'}")
    return good


t.SCENARIOS.update({f.__name__: f for f in (pause_hold, dash_down, same_spot, menu_after_restart)})
if __name__ == "__main__":
    sys.exit(t.main())
