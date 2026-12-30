"""The bench of open windows (docs/BENCHES.md, N4): one player has a window open while the other moves on.

    py tools/test_windows.py window_open --pick N --by B|A --slot S [--case broken] [test_extra_copy.py's options]
--by says who has the window open: B the Client, A the Host. Each round needs its own save:
  --pick 1 --slot 52   the Agrabah shop is open as the other player leaves the room
  --pick 2 --slot 59   the Save menu is open as a scene starts
  --pick 3 --slot 52 --env KH2COOP_GOD=0 --env KH2COOP_DOWNED=0   a talk is open at the other player's Game Over
  --pick 4 --slot 52   the 'party members have been switched' window is open as the room changes
--case broken holds the window owner's player still from outside once the window has closed: the run must then FAIL ('can't walk').
"""
import math, os, struct, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_issue11 as i11  # noqa: E402  (also takes --case out of the arguments)
import test_extra_copy as t  # noqa: E402
from test_issue11b import warp  # noqa: E402
from test_extra_copy import bench, find, load_both, peek, read_u, write_mem  # noqa: E402

BROKEN = i11.CASE == "broken"
NAMES = {"A": "Host", "B": "Client"}
MENU, FROZEN = 0x7435D0, 0x2A171E8  # VERIFIED_OFFSETS: the menu byte (0xFF none), the frozen groups (1 a Talk, 2 a scene)
SAVE = 0x9A98B0
SHOP, OWNER = (-96.0, -304.0), (534.0, -1.0)  # 07/02's shop point (its room file) and the shop's owner (talk_wait)
SKIP = ["tap", "start", "wait", "1500", "tap", "down", "wait", "400", "tap", "cross"]  # skip_passed's
DIRECTIONS = ((0, 1), (1, 0), (0, -1), (-1, 0), (1, 1), (1, -1), (-1, -1), (-1, 1))

menu = lambda c: read_u(c, c.game.base + MENU, 1)
still = lambda c: i11.word(c)  # 0: the player may move
scenes = lambda c, m, name="": [l for l in find(c.since(m), "scene log: cutscene '") if "_event_" in l and name in l]


def setup_fault(why):
    raise bench.Failed(f"SETUP FAILURE: {why}")


def before_window(copies, step, *args):
    """A step on the way to the window: its time-out is the set-up's fault. Once the window is open, a time-out is the mod's: a plain FAIL."""
    try:
        return step(*args)
    except bench.Failed as e:
        i11.alive_or_fail(copies)
        setup_fault(e)


def shot(c, name):
    path = os.path.join(t.OUT, f"window_open_{name}_{c.name}.png")
    return path if bench.screenshot(c.hwnd, path) else None


def goods(c):
    """(munny, the bag's counts) of that game."""
    return read_u(c, c.game.base + SAVE + 0x2440), peek.read(c.game.h, c.game.base + 0x9ACE30, 0x140)


def walk(c):
    """How far its player gets with the stick, in the first of four directions that takes it over 50 (a wall stops one, not four)."""
    best = 0.0
    for lx, ly in DIRECTIONS[:4]:
        p = c.game.sora()
        c.game.pad.run(["stick", str(lx), str(ly), "900", "wait", "200"])
        q = c.game.sora()
        best = max(best, math.hypot(q[0] - p[0], q[2] - p[2]) if p and q else 0.0)
        if best > 50:
            break
    return round(best)


def press_by(c, spot, kind):
    """Beside the thing at spot, turned to it from each side in turn, until its RC of that type has run (talk_wait's way)."""
    m = c.mark()
    for lx, ly in DIRECTIONS:
        bench.debug(c.name, 15, spot[0] - 90 * lx, -30.0, spot[1] + 90 * ly, fmt="<Iifff")
        time.sleep(0.6)
        c.game.goto(*spot, 70, 1.5)
        c.game.pad.run(["tap", "triangle", "wait", "1200"])
        if find(c.since(m), f"(type 0x{kind})"):
            return True
    return False


def close(c, key, tries=8):
    """That button until no window is left and its player is free again. False: a window stayed (held still is judged later: the game may
    be following the other player by now)."""
    for _ in range(tries):
        if menu(c) == 0xFF and not still(c):
            return True
        c.game.pad.run(["tap", key, "wait", "900"])
    return menu(c) == 0xFF


def read_boxes(copies, end, done=lambda: False):
    """Until then: each 'Obtained' or party window that opens is closed as its player does, OK and out."""
    presses = {c.name: 0 for c in copies}
    while time.time() < end and not done():
        i11.alive_or_fail(copies)
        for c in copies:
            if menu(c) in (0x07, 0x0A):  # OK once, then Back (F1699): on the Party page OK picks a member and Back only drops the pick
                c.game.pad.run(["wait", "1200", "tap", ("cross", "circle", "circle")[presses[c.name] % 3], "wait", "900"])
                presses[c.name] += 1
        time.sleep(0.3)


def agrabah(copies):
    before_window(copies, warp, copies, 0x07, 0x02, 1, 0, 0x15)  # talk_wait's version of the shop, its shop point included
    time.sleep(10)


def shop(copies, me, other, out):
    host, client = copies
    agrabah(copies)
    if not press_by(me, SHOP, "7F"):
        shot(me, "shop_none")
        setup_fault("the shop's RC never ran")
    end = time.time() + 4
    while time.time() < end and menu(me) == 0xFF:
        time.sleep(0.1)
    shot(me, "shop")
    if menu(me) == 0xFF:
        setup_fault("the shop's RC ran, but no window is open (menu byte 0xFF)")
    before, byte = {c.name: goods(c) for c in copies}, menu(me)
    m = other.mark()
    if other is host:
        t0 = time.time()
        bench.debug("A", 12, 0x07, 0x00, 0, 0, 0xFFFF, 0xFFFF, 0xFFFF, 0, fmt="<IiBBBBHHHH")
        bench.wait("the Host in 07/00", lambda: host.room() == (0x07, 0x00) and host.game.sora(), 60, copies, step=0.1)
        out.append(f"the Host left for 07/00 in {time.time() - t0:.0f} s, the Client's shop {byte:#x} -> {menu(me):#x} (0xff = none)")
    else:
        locked = lambda: find(client.since(m), "door lock: refused our own move")
        for _ in range(4):  # the way out, by the pad: only the Host changes room, so the Client is held at it
            bench.debug("B", 15, -40.0, -30.0, 0.0, fmt="<Iifff")
            time.sleep(0.6)
            client.game.goto(-190.0, 0.0, 30, 2.5)
            i11.alive_or_fail(copies)
            if locked():
                break
        if not locked():
            setup_fault("the Client never reached the way out")
        out.append(f"the Client walked into the way out and was held there, the Host's shop {byte:#x} -> {menu(me):#x}")
    time.sleep(5)
    return before, lambda: close(me, "circle")


def on_save_point(me, spot):
    """That player on the save point, its menu open."""
    bench.debug(me.name, 15, spot[0], spot[1] - 30.0, spot[2], fmt="<Iifff")
    time.sleep(1.5)
    me.game.pad.run(["tap", "triangle", "wait", "2500"])
    shot(me, "save")
    if menu(me) != 0x01:
        setup_fault(f"no Save menu (menu byte {menu(me):#x}, 0x1 is it)")


def save_menu(copies, me, other, out):
    host, client = copies
    if me is client:  # gift_missed's way: the scene (Riku joins, 12/10) starts as the Host's room loads, the Client is still in 04/06
        flag, gift = i11.GIFTS["Report 11 (and Riku)"]
        for c in copies:
            i11.clear(c, flag)
            i11.clear(c, gift)
            i11.put(c, 0x1B70, struct.pack("<3H", 2, 0, 5))
            i11.put(c, 0x3534 + 4 * 0x12, bytes(0x12 if x == 3 else x for x in i11.sv(c, 0x3534 + 4 * 0x12, 4)))
        time.sleep(4)
        p = client.game.sora()  # it loads on the save point: the Host makes room
        bench.debug("A", 15, p[0] + 250.0, p[1] - 30.0, p[2], fmt="<Iifff")
        on_save_point(client, p)
        before, m = {c.name: goods(c) for c in copies}, host.mark()
        bench.debug("A", 12, 0x12, 0x10, 0, 0, 2, 0, 5, 0, fmt="<IiBBBBHHHH")
        bench.wait("the scene in the Host's game", lambda: find(host.since(m), "scene log: cutscene 'eh_event_126'"), 60, copies)
        time.sleep(4)
        out.append(f"the scene runs in the Host's game, the Client's menu is {menu(client):#x} (0x1 = the Save menu)")
        if menu(client) != 0x01:
            setup_fault("the Save menu had closed before the scene")
        m = host.mark()
        host.game.pad.run(SKIP)
        free = lambda c: menu(c) == 0xFF and c.game.sora() and not still(c)
        # The room's next version loads only once its party window (Riku joins) is closed; 'released': that load is over too
        through = lambda: find(host.since(m), "load barrier: released 0x12/0x10") and free(host)
        read_boxes([host], time.time() + 45, through)
        if not through():
            raise bench.Failed(f"the Host didn't get through its party window (menu byte {menu(host):#x})")  # the Save menu is open: the mod's
        out.append(f"the Host is through the scene and its party window, the Client's menu is {menu(client):#x}")

        def finish():
            mine = client.mark()
            gone = close(client, "circle")
            read_boxes(copies, time.time() + 45, lambda: client.room() == host.room())
            if client.room() != host.room():
                raise bench.Failed("the Client never came to the Host")
            t0 = since = time.time()

            def settled():  # free for 5 s on end: a scene of its own starts 1.4 s after it comes in
                nonlocal since
                since = since if all(map(free, copies)) else time.time()
                return time.time() - since > 5
            read_boxes(copies, t0 + 200, settled)  # that whole scene lasts 2 min 34 s, and a Client can't skip
            out.append(f"the Client came to the Host; a scene of its own started {bool(scenes(client, mine))}, both free after {since - t0:.0f} s")
            return gone
        return before, finish
    # The Host in the Save menu: only a scene spot in the same room can start, and it needs both. 04/05 programs 0/0/2 has both (its
    # room file): the save point at (-550, 0, -750), a walk-in spot for hb_event_209. Its 'seen' mark is taken out as skip_passed does.
    for c in copies:
        i11.put(c, 0x1D12, bytes([i11.sv(c, 0x1D12)[0] & ~0x04]))
    time.sleep(4)
    m0 = {c.name: c.mark() for c in copies}
    before_window(copies, warp, copies, 0x04, 0x05, 0, 0, 2)
    time.sleep(8)
    box = t.walk_in_box(client)
    if not box:
        setup_fault("no scene spot in 04/05")
    if any(scenes(c, m0[c.name], "hb_event_209") for c in copies):
        setup_fault("a scene started with the room")
    on_save_point(host, (-550.0, 0.0, -750.0))
    before, m = {c.name: goods(c) for c in copies}, {c.name: c.mark() for c in copies}

    def step_in(c, done):
        for _ in range(4):
            bench.debug(c.name, 15, *box["centre"], fmt="<Iifff")
            time.sleep(0.8)
            c.game.goto(box["centre"][0], box["centre"][2], 40, 1.5)
            i11.alive_or_fail(copies)
            if done():
                return True
        return False
    if not step_in(client, lambda: find(client.since(m["B"]), "our Sora walked into area")):
        setup_fault("the Client never stood in the scene's spot")
    time.sleep(6)
    alone = [NAMES[c.name] for c in copies if scenes(c, m[c.name], "hb_event_209")]
    out.append(f"the Client waits in the scene's spot, the Host's menu is {menu(host):#x} (0x1 = the Save menu); the scene ran in {alone or 'neither game'}")
    if menu(host) != 0x01:
        setup_fault("the Save menu had closed by itself")

    def finish():
        gone = close(host, "circle")
        ran = step_in(host, lambda: all(scenes(c, m[c.name], "hb_event_209") for c in copies))
        if not ran and not find(host.since(m["A"]), "our Sora walked into area"):
            setup_fault("the Host never stood in the scene's spot")
        out.append(f"the Host's menu closed and it walked in too: the scene ran in both {ran}{'' if ran and not alone else ' WRONG'}")
        if ran:
            time.sleep(4)
            host.game.pad.run(SKIP)
            read_boxes(copies, time.time() + 12)
        return gone and ran and not alone
    return before, finish


def talk(copies, me, other, out):
    over = lambda: read_u(other, other.game.base + t.GAME_OVER, 8)
    agrabah(copies)
    if not press_by(me, OWNER, "1F") or not still(me) & 1:
        shot(me, "talk_none")
        setup_fault("the Talk never opened")
    before = {c.name: goods(c) for c in copies}
    for _ in range(4):  # over_alone's way; Second Chance and Once More can take a hit each
        bench.debug("A", 0 if other is copies[0] else 3, 9999)
        end = time.time() + 4
        while time.time() < end and not over():
            time.sleep(0.2)
        if over():
            break
    if not over():
        setup_fault(f"no Game Over for the {NAMES[other.name]} after 4 lethal hits (KH2COOP_GOD=0 and KH2COOP_DOWNED=0 given?)")
    bench.wait("the Continue menu", lambda: over() and read_u(other, over() + 0x10) == 6, 60, copies)
    shot(me, "talk")
    shot(other, "talk")
    if not still(me) & 1:
        setup_fault("the Talk was over before the Game Over's menu")
    t0 = time.time()
    while over() and time.time() - t0 < 60:  # a Client alone gets its buttons back only after some 10 s
        i11.alive_or_fail(copies)
        other.game.pad.run(["tap", "cross", "wait", "4000"])
    done = not over()
    out.append(f"the {NAMES[other.name]}'s Game Over with the {NAMES[me.name]}'s talk open; it chose Continue after {time.time() - t0:.0f} s: "
               f"{done}{'' if done else ' WRONG'}; the talk is still open {bool(still(me) & 1)}")
    time.sleep(5)

    def finish():
        gone = close(me, "cross", 14)  # the choice at its end opens on 'Not interested.'
        end = time.time() + 40
        hp = lambda c: read_u(c, c.game.base + 0x2A23598)
        while time.time() < end and not (all(c.game.sora() and hp(c) for c in copies) and not over()):
            i11.alive_or_fail(copies)
            time.sleep(0.5)
        return gone and done
    return before, finish


def party(copies, me, other, out):
    """skip_passed --what gives' Agrabah chain: scene 105, skipped, leads to 106, whose end opens the window (Aladdin joins). The load it
    came up in goes on behind it (F1699): each game has to end in the room's next version."""
    host, version = copies[0], (0, 0, 2)
    programs = lambda c: struct.unpack("<3H", peek.read(c.game.h, c.game.base + 0x717008 + 4, 6))
    for c in copies:
        i11.put(c, 0x10 + 0x180 * 7, struct.pack("<3H", *version))
        for at, bit in ((0x1D74, 0x40), (0x1D70, 0x40), (0x1D75, 0x01)):
            i11.put(c, at, bytes([i11.sv(c, at)[0] & ~bit]))
    time.sleep(3)
    m = {c.name: c.mark() for c in copies}
    bench.debug("A", 12, 7, 0, 0, 0, *version, 0, fmt="<IiBBBBHHHH")
    before_window(copies, bench.wait, "scene 105 in both", lambda: all(find(c.since(m[c.name]), "cutscene 'al_event_105'") for c in copies), 90, copies)
    time.sleep(4)
    before = {c.name: goods(c) for c in copies}
    host.game.pad.run(SKIP)
    up = lambda c: menu(c) in (0x07, 0x0A)
    t0, seen, skipped, alone, okayed, last = time.time(), {}, 0, 0.0, set(), time.time()
    while time.time() - t0 < 90 and alone < 10:
        i11.alive_or_fail(copies)
        for c in copies:
            if up(c) and c.name not in seen:
                seen[c.name] = time.time()
                shot(c, "party")
        now = time.time()
        if up(me) and other.name in seen and not up(other):  # this player's window alone, the other's closed
            alone += now - last
        last = now
        if up(other) and now - seen[other.name] > 2:  # OK, then out
            other.game.pad.run(["tap", "circle" if other.name in okayed else "cross", "wait", "700"])
            okayed.add(other.name)
        ran = scenes(host, m["A"])
        if len(ran) - 1 > skipped and menu(host) == 0xFF:  # the short scene before the window: skipped too
            skipped = len(ran) - 1
            time.sleep(3)
            host.game.pad.run(SKIP)
        time.sleep(0.1)
    if not seen:
        setup_fault("the party window never opened in either game")
    if len(seen) < 2:
        raise bench.Failed(f"the party window opened only in the {NAMES[next(iter(seen))]}'s game")
    out.append(f"the {NAMES[me.name]}'s party window stayed open {alone:.0f} s after the {NAMES[other.name]} had closed theirs; rooms then "
               f"{[f'{c.room()[0]:02X}/{c.room()[1]:02X}' for c in copies]}")
    if alone < 10:
        setup_fault("the window didn't stay open alone for 10 s")

    def finish():
        me.game.pad.run(["tap", "cross", "wait", "900"])  # OK closes the message, Back the menu (F1699)
        gone, t0 = close(me, "circle"), time.time()
        moved = lambda: programs(host) == programs(copies[1]) != version
        while time.time() - t0 < 45 and not moved():
            i11.alive_or_fail(copies)
            time.sleep(0.3)
        out.append(f"the room's version after it: {[programs(c) for c in copies]} (before: {version}): {'right' if moved() else 'WRONG'}")
        return gone and moved()
    return before, finish


ROUNDS = {1: ("a shop, the other leaves", shop), 2: ("the Save menu, a scene starts", save_menu),
          3: ("a talk, the other's Game Over", talk), 4: ("the party window, the room changes", party)}


def window_open(copies, a, out):
    """One player (--by: B the Client, A the Host) has a window open while the other moves on; then the window is closed as a player does.
    --pick: 1 the shop, the other leaves the room (the Client can't leave alone: it walks into the way out and is held). 2 the Save menu, a
    scene starts (by B: in the room the Host goes to; by A: the Client stands in a scene's spot, which waits for both). 3 a talk, the
    other's Game Over and Continue. 4 the party window, left open 10 s after the other closed theirs and the room moves on.
    PASS = both end in the same room, no window left, both walk with the stick, no black picture, no munny and no item lost."""
    if a.pick not in ROUNDS:
        setup_fault("--pick 1 to 4")
    host, client = copies
    me, other = (client, host) if a.by == "B" else (host, client)
    name, play = ROUNDS[a.pick]
    before_window(copies, load_both, copies, a.slot, a.room)
    out.append(f"round {a.pick}: {name}; the {NAMES[me.name]} has the window")
    try:
        before, finish = play(copies, me, other, out)
        closed = finish()
    except bench.Failed:
        i11.alive_or_fail(copies)  # a crash is the mod's fault, never the set-up's
        raise
    good = bool(closed)
    out.append(f"the round itself, its window closed: {closed}{'' if closed else ' WRONG'}")
    calm = lambda: host.room() == client.room() and all(c.game.sora() and menu(c) == 0xFF and not still(c) for c in copies)
    since, end = None, time.time() + 45
    while time.time() < end and not (since and time.time() - since > 4):  # calm for 4 s on end
        i11.alive_or_fail(copies)
        since = (since or time.time()) if calm() else None
        time.sleep(0.2)
    together = bool(since)
    out.append(f"rooms {[f'{c.room()[0]:02X}/{c.room()[1]:02X}' for c in copies]}, windows {[hex(menu(c)) for c in copies]} (0xff = none), held still "
               f"{[still(c) for c in copies]} (0 = free): {'right' if together else 'WRONG'}")
    if BROKEN:
        write_mem(me, me.game.base + FROZEN, struct.pack("<I", read_u(me, me.game.base + FROZEN) | 1))
        time.sleep(0.5)
    from PIL import Image, ImageStat
    for c in copies:
        path = shot(c, f"end_{a.pick}_{a.by}")
        light = ImageStat.Stat(Image.open(path).convert("L")).mean[0] if path else None
        far, (munny, bag), (munny0, bag0) = walk(c), goods(c), before[c.name]
        lost = [(i, x, y) for i, (x, y) in enumerate(zip(bag0, bag)) if y < x]
        faults = [w for w, bad in (("can't walk", far <= 50), ("black screen", light is not None and light < 6), ("munny lost", munny < munny0),
                                   ("items lost", bool(lost))) if bad]
        out.append(f"{NAMES[c.name]}: walked {far}, picture brightness {light and round(light)} of 255, munny {munny0} -> {munny}, items lost {lost}: "
                   f"{'right' if not faults else 'WRONG: ' + ', '.join(faults)}")
        if light is None:
            out.append(f"SETUP FAILURE: no picture of the {NAMES[c.name]}'s window")
            good = False
        good = good and not faults
    return good and together


t.SCENARIOS.update({f.__name__: f for f in (window_open,)})
if __name__ == "__main__":
    sys.exit(t.main())
