"""The Light Cycle: does each game show what the other player's cycle really does? (TODO 1.573; docs/BENCHES.md)

    py tools/test_light_cycle.py cycle_look --slot 17

Both ride 11/02 side by side for --seconds (45), press Attack, Charge and Guard in turn and hit the walls. From outside, 100 times
a second: each player's own rider, bike and Keyblade, and the ones the other game shows for them. PASS = every crash, hit,
Attack, Charge and Guard is played there by the rider and by the bike, with the Keyblade out exactly in the moves where
the player's own is. Also written, not judged: how far the shown rider is from the real one and how much that jumps, and the hits of each swing.

    py tools/test_light_cycle.py second_board --slot 20

Agrabah's skateboard minigame (07/00): the game puts both players on their board, and each game has one, for its own player (TODO
1.574). For 25 s both skate, jump and do tricks. PASS = in both games a board is on its own Sora and another one, shown, on
the other player's copy, playing the move that goes with the copy's.

    py tools/test_light_cycle.py board_share --slot 17
    py tools/test_light_cycle.py board_share --slot 17 --warp 7,0,3,0,0

A skateboard for each player in every room (TODO 1.578; until 2027-01-01 one board, first come: 1.268). Timeless River (0D/01), both
orders: one rides, the other can't get on the board under them but can on their own, both skate, one gets off and on again. With
--warp (hex: world,room,map program,battle,event): both ride in that room, then a room change takes them off in mid-ride.

    py tools/test_light_cycle.py board_hits --slot 59 --by B|A     --by: who rides

A skateboard's trick hits enemies, by an attack of the board's own. Agrabah 07/00, no companions, three Dusks with 2,000 HP: the
rider does tricks beside them (not save 17: its summon keeps new enemies out). PASS = the Host's Dusks take at least 3 of those hits, and not more than the rider's game landed.
"""
import collections, os, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import peek  # noqa: E402
import test_extra_copy as t  # noqa: E402
import test_abilities as ab  # noqa: E402
import test_issue11 as i11  # noqa: E402
from test_extra_copy import bench, load_both  # noqa: E402

RIDER, BIKE, BLADE = 0x5F5, 0x654, "W_EX"  # P_EX100_TR_LIGHTCYCLE, F_TR140, the Keyblade by its model's name
NAMES = {16: "crash", 30: "hit", 31: "hit by Charge", 32: "hit by Charge", 33: "wall", 34: "wall", 181: "Attack", 184: "Attack",
         187: "Charge", 188: "Charge", 189: "Guard", 190: "Guard's hit"}
KEYS = ["tap", "cross", "wait", "1700", "tap", "square", "wait", "1700", "tap", "circle", "wait", "1700"]


def obj_of(c, a):
    row = struct.unpack("<Q", peek.read(c.game.h, a + 0x918, 8))[0]
    return struct.unpack("<I", peek.read(c.game.h, row, 4))[0] if row else 0


def find_parts(c):
    """{own rider, own bike, own blade, theirs ...: address}: the own ones hang on the own rider (+0x6A0), theirs don't."""
    acts = bench.actors(c)
    if not acts:
        return {}
    me, got = acts[0][0], {"own rider": acts[0][0]}
    for a, name in acts[1:]:
        o = obj_of(c, a)
        parent = bench.decode(c, struct.unpack("<I", peek.read(c.game.h, a + 0x6A0, 4))[0])
        kind = "rider" if o == RIDER else "bike" if o == BIKE else "blade" if name.startswith(BLADE) else None
        if kind:
            got[("own " if parent == me else "their ") + kind] = a
    return got


def look(c, parts):
    """One sample: per part its motion, motion object, clock, place and +0x124."""
    s = {}
    for k, a in parts.items():
        b = peek.read(c.game.h, a + 0x120, 0x560)  # up to the place, +0x670
        g = lambda off, f: struct.unpack_from(f, b, off - 0x120)
        s[k] = (g(0x180, "<i")[0], g(0x158 + 0x18, "<Q")[0], g(0x158 + 0x44, "<f")[0], g(0x670, "<3f"), g(0x124, "<I")[0])
    return s


def record(copies, seconds, rows, stop):
    parts, asked, end = [{}, {}], 0.0, time.time() + seconds
    while time.time() < end and not stop.is_set():
        now = time.time()
        try:
            if now - asked > 0.5:
                parts, asked = [find_parts(c) for c in copies], now
            rows.append((time.time(), look(copies[0], parts[0]), look(copies[1], parts[1])))
        except (OSError, struct.error, TypeError, IndexError):
            asked = 0.0  # something was freed as we read: look again
        time.sleep(0.008)


def moves(rows, who):
    """[(motion, first row, last row)] of that player's own rider."""
    out, last = [], None
    for i, r in enumerate(rows):
        m = r[1 + who].get("own rider", (None,))[0]
        if m != last:
            out.append([m, i, i])
            last = m
        out[-1][2] = i
    return [x for x in out if x[0] in NAMES and rows[x[2]][0] - rows[x[1]][0] > 0.12]


def judge(rows, who, name, out):
    see, bad, tab = 2 - who, 0, collections.defaultdict(lambda: [0, 0, 0, [], []])
    for m, a, b in moves(rows, who):
        span = [r for r in rows[a:] if r[0] <= rows[b][0] + 0.7]
        theirs = [r[see] for r in span if r[see].get("their rider", (None,))[0] == m]
        row = tab[m]
        row[0] += 1
        row[1] += bool(theirs)
        bikes = [s["their bike"] for s in theirs if "their bike" in s]
        clocks = {round(x[2], 1) for x in bikes if x[1] and x[0] == m}
        row[2] += len(clocks) > 3
        row[3] += [not r[1 + who]["own blade"][4] & 0x100 for r in rows[a:b + 1] if "own blade" in r[1 + who]]
        row[4] += [not s["their blade"][4] & 0x100 for s in theirs if "their blade" in s]
    share = lambda v: sum(v) / len(v) if v else 0.0
    for m, (n, rider, bike, own, shown) in sorted(tab.items()):
        wrong = [w for w, x in (("rider", rider < n), ("bike", bike < n), ("Keyblade", (share(own) > 0.5) != (share(shown) > 0.5))) if x]
        bad += bool(wrong)
        # its own bike keeps its own rider's clock in its own game (the client's ran on the host's: your picture 2026-12-31)
        gap = [abs(r[1 + who]["own rider"][2] - r[1 + who]["own bike"][2]) for a_m, a, b in moves(rows, who) if a_m == m
               for r in rows[a:b + 1] if "own bike" in r[1 + who]]
        if gap and sum(d > 2 for d in gap) / len(gap) > 0.05:
            bad += 1
            out.append(f"   {name}'s {NAMES[m]} ({m}): on its OWN screen its bike is off its rider's animation in "
                       f"{sum(d > 2 for d in gap) / len(gap):.0%} of it, {sorted(gap)[len(gap) // 2]:.0f} frames in the middle  WRONG: own bike")
        out.append(f"   {name}'s {NAMES[m]} ({m}): {n} times; in the other game the rider {rider}, the bike {bike}; Keyblade out "
                   f"{share(own):.0%} of the move, there {share(shown):.0%}{'  WRONG: ' + ', '.join(wrong) if wrong else ''}")
    return bad, len(tab)


def smooth(rows, who, name, out):
    """How far ahead or behind (along the ride) and aside the shown rider is, and how much that changes in 50 ms."""
    see, err = 2 - who, []
    for i in range(6, len(rows)):
        me, was, it = rows[i][1 + who].get("own rider"), rows[i - 6][1 + who].get("own rider"), rows[i][see].get("their rider")
        if not (me and was and it):
            continue
        d = [me[3][0] - was[3][0], me[3][2] - was[3][2]]
        n = (d[0] ** 2 + d[1] ** 2) ** 0.5
        if n > 60:  # riding, not at a wall
            e = [it[3][0] - me[3][0], it[3][2] - me[3][2]]
            err.append((rows[i][0], (e[0] * d[0] + e[1] * d[1]) / n, me[0] in NAMES or it[0] in NAMES))
    for what, pick in (("riding", False), ("in a move", True)):
        v = [x for x in err if x[2] == pick]
        jumps = sorted(abs(b[1] - a[1]) for a, b in zip(v, v[5:]) if b[0] - a[0] < 0.12)
        al = sorted(x[1] for x in v)
        if len(jumps) > 20:
            q = lambda s, p: s[int(p * (len(s) - 1))]
            out.append(f"   {name} {what}: shown {q(al, .5):+.0f} units along the ride (5 to 95 %: {q(al, .05):+.0f} to {q(al, .95):+.0f}); "
                       f"change in 50 ms: middle {q(jumps, .5):.0f}, 95 % {q(jumps, .95):.0f}, most {jumps[-1]:.0f}")


def cycle_look(copies, a, out):
    load_both(copies, a.slot, a.room)
    marks = {c.name: c.mark() for c in copies}
    bench.debug("A", 12, 0x11, 2, 0, 0, 0x3D, 0x3D, 0x3D, 0, fmt="<IiBBBBHHHH")
    bench.wait("both riding", lambda: all(c.room() == (0x11, 2) and c.game.sora() for c in copies), 90, copies)
    time.sleep(8)
    for _ in range(3):  # the how-to page
        bench.both(lambda c: c.game.pad.run(["tap", "cross", "wait", "700"]), copies)
    bench.wait("GO", lambda: all(look(c, {"r": bench.actors(c)[0][0]})["r"][0] != 44 for c in copies), 30, copies)
    seconds = 45 if a.seconds == 420 else a.seconds
    rows, stop = [], threading.Event()
    rec = threading.Thread(target=record, args=(copies, seconds, rows, stop))
    rec.start()
    end = time.time() + seconds - 3
    while time.time() < end:
        bench.both(lambda c: c.game.pad.run(KEYS), copies)
        i11.alive_or_fail(copies)
    rec.join()
    folder = os.path.join(ROOT, "build", "bench", "lc")
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, f"cycle_look_{time.strftime('%H%M%S')}_{os.getpid()}.txt")
    with open(path, "w", encoding="utf-8") as f:
        f.writelines(repr(r) + "\n" for r in rows)
    out.append(f"{len(rows)} samples in {rows[-1][0] - rows[0][0]:.0f} s, kept in {os.path.relpath(path, ROOT)}")
    bad = kinds = 0
    for who, c in enumerate(copies):
        b, k = judge(rows, who, c.name, out)
        bad, kinds = bad + b, kinds + k
        smooth(rows, who, c.name, out)
        swings = sum(m in (181, 184) for m, _, _ in moves(rows, who))
        lines = c.since(marks[c.name])
        hits = sum(("M_EX600_LC" in l and "attacker our Sora" in l) and (" hit: " in l if c.name == "A" else "claim: " in l) for l in lines)
        out.append(f"   {c.name}: {swings} Attacks, {hits} hits on enemies by Attack and Charge together")
    if kinds < 6:
        raise bench.Failed("SETUP FAILURE: too few different moves were seen")
    return not bad


def boards(c):
    """[(who, hidden, board's motion, rider's motion, board's motion object, clocks apart)] of this game's skateboards."""
    acts = bench.actors(c)
    me, out = acts[0][0], []
    rd = lambda a, off, f: struct.unpack(f, peek.read(c.game.h, a + off, struct.calcsize(f)))[0]
    for a, name in acts:
        if name.startswith("F_TT010"):
            on = bench.decode(c, rd(a, 0x6A0, "<I"))
            who = "own" if on == me else "other" if on and bench.model_of(c, on).startswith(("P_EX100", "P_EX110")) else "nobody"
            out.append((who, bool(rd(a, 0x124, "<I") & 0x100), rd(a, 0x180, "<i"), rd(on, 0x180, "<i") if on else -1,
                        rd(a, 0x170, "<Q"), abs(rd(a, 0x19C, "<f") - rd(on, 0x19C, "<f")) if on else 0.0))
    return out


def second_board(copies, a, out):
    load_both(copies, a.slot, a.room)
    bench.warp(0x07, 0x00, 0x6D)
    bench.wait("both in 07/00", lambda: all(c.room() == (0x07, 0x00) and c.game.sora() for c in copies), 90, copies)
    end = time.time() + 45
    on = lambda c: any(b[0] == "own" for b in boards(c))
    while time.time() < end and not all(on(c) for c in copies):  # its how-to windows
        bench.both(lambda c: c.game.pad.run(["tap", "cross", "wait", "500"]), copies)
    if not all(on(c) for c in copies):
        raise bench.Failed("SETUP FAILURE: the game didn't put both players on their boards")
    time.sleep(2)
    seen = {c.name: [] for c in copies}

    def skate(c):
        c.game.pad.run(["stick", "0", "1", "900", "circle", "wait", "700", "tap", "cross", "wait", "700", "tap", "circle", "wait", "300", "tap", "triangle", "wait", "700"])
        c.game.pad.run(["tap", "cross", "wait", "250"] * 5)  # the same trick again and again

    end, shot = time.time() + 25, 0
    while time.time() < end:
        th = threading.Thread(target=bench.both, args=(skate, copies))
        th.start()
        while th.is_alive():
            for c in copies:
                try:
                    seen[c.name].append(boards(c))
                except (OSError, struct.error, TypeError):
                    pass  # something was freed as we read
            time.sleep(0.05)
        i11.alive_or_fail(copies)
        if shot < 3:
            for c in copies:
                bench.screenshot(c.hwnd, os.path.join(t.OUT, f"second_board_{shot}_{c.name}.png"))
            shot += 1
    good = True
    for c in copies:
        # judged while the copy is in a riding move (its board has one for it) and our own Sora rides
        n = have = moving = same = 0
        far, tricks = [], []
        for s in seen[c.name]:
            if not any(b[0] == "own" for b in s):
                continue
            n += 1
            for b in s:
                if b[0] == "other" and not b[1]:
                    have += 1
                    moving += bool(b[4])
                    same += b[2] == b[3] - 0x65
                    far.append(b[5])
                    if b[2] == b[3] - 0x65 and b[3] not in (266, 267):  # not the two that loop
                        tricks.append((b[3], b[5]))
                    break
        far.sort()
        out.append(f"{c.name}: own Sora on a board in {n} looks; a second board shown under the other player in {have}, playing a "
                   f"move in {moving}, the one that goes with theirs in {same}; clocks apart (middle) {far[len(far) // 2] if far else -1:.0f} frames")
        off = [m for m, gap in tricks if gap > 10]
        out.append(f"   {c.name}: in a trick {len(tricks)} looks, the board over 10 frames off its rider in {len(off)} (moves {sorted(set(off))})")
        good = good and len(tricks) > 50 and len(off) < 0.1 * len(tricks)
        good = good and n > 50 and have > 0.9 * n and moving > 0.9 * n and same > 0.8 * n
    return good


TWIN_TAPS = ["tap", "triangle", "wait", "450"]


def rides(c):
    return any(b[0] == "own" for b in boards(c))


def twin(c):
    """The board shown under the other player in this game: (its motion, the copy's motion), or None."""
    return next(((b[2], b[3]) for b in boards(c) if b[0] == "other" and not b[1]), None)


def own_board(c):
    """Where this game's own free board stands, or None: shown, on nobody."""
    for a, name in bench.actors(c):
        if name.startswith("F_TT010") and not struct.unpack("<I", peek.read(c.game.h, a + 0x6A0, 4))[0]:
            p = t.actor_pos(c, a)
            if p and abs(p[0]) + abs(p[2]) > 1 and not struct.unpack("<I", peek.read(c.game.h, a + 0x124, 4))[0] & 0x100:
                return p
    return None


def put(c, p, dx=0.0):
    bench.debug(c.name, 15, p[0] + dx, p[1] - 20, p[2], fmt="<Iifff")
    time.sleep(0.6)


def hop_on(c, home):
    """To its own board and Triangle until it rides. First away from it: a board offers Hop On when its player comes near."""
    for dx in (60.0, 0.0, -60.0):
        p = own_board(c)
        if not p:
            return False
        put(c, home)
        time.sleep(1.2)
        put(c, p, dx)
        for _ in range(5):
            c.game.pad.run(TWIN_TAPS)
            if rides(c):
                return True
    return False


def get_off(c):
    for _ in range(6):
        c.game.pad.run(["hold", "square", "35", "wait", "600"])
        if not rides(c):
            return True
    return False


def gap(c, p):
    me = c.game.sora()
    return sum((me[i] - p[i]) ** 2 for i in (0, 2)) ** 0.5


def skate_both(copies, seconds, out, say):
    """Both skate and do tricks; in each game the other player's board must be shown and in the move that goes with theirs."""
    seen, end, way = {c.name: [] for c in copies}, time.time() + seconds, 1

    def skate(c):  # there and back: straight on took both out through Halloween Town's door (2027-01-01)
        c.game.pad.run(["stick", "0", str(way), "500", "wait", "300", "tap", "triangle", "wait", "600", "tap", "cross", "wait", "600"])

    while time.time() < end:
        th = threading.Thread(target=bench.both, args=(skate, copies))
        th.start()
        while th.is_alive():
            for c in copies:
                try:
                    seen[c.name].append((rides(c), twin(c)))
                except (OSError, struct.error, TypeError):
                    pass  # something was freed as we read
            time.sleep(0.05)
        i11.alive_or_fail(copies)
        way = -way
    good = True
    for c in copies:
        n = len(seen[c.name])
        own = sum(r for r, _ in seen[c.name])
        shown = [w for _, w in seen[c.name] if w]
        same = sum(w[0] == w[1] - 0x65 for w in shown)
        ok = n > 20 and own > 0.9 * n and len(shown) > 0.9 * n and same > 0.8 * n
        out.append(f"{say}{c.name}: {n} looks, rides its own board in {own}, the other player's board shown in {len(shown)}, in "
                   f"their move in {same}{'' if ok else '  <-- WRONG'}")
        good = good and ok
    return good


def board_warp(copies, w):
    bench.debug("A", 12, w[0], w[1], 0, 0, w[2], w[3], w[4], 0, fmt="<IiBBBBHHHH")
    time.sleep(3)
    bench.wait(f"both in {w[0]:02X}/{w[1]:02X}", lambda: all(c.room() == (w[0], w[1]) and c.game.sora() for c in copies), 90, copies)
    bench.wait("a board in both games", lambda: all(own_board(c) for c in copies), 40, copies)
    time.sleep(3)
    return {c.name: tuple(c.game.sora()[:3]) for c in copies}


def shot(c, name):
    bench.screenshot(c.hwnd, os.path.join(t.OUT, f"{name}_{c.name}.png"))


def board_share(copies, a, out):
    if a.warp:
        return board_world(copies, a, out)
    load_both(copies, a.slot, a.room)
    good = True

    def check(ok, text):
        nonlocal good
        out.append(f"{tag}: {text}{'' if ok else '  <-- WRONG'}")
        good = good and bool(ok)
        i11.alive_or_fail(copies)
        return ok

    for order, (first, other) in enumerate((tuple(copies), tuple(copies)[::-1])):
        tag = f"{first.name} first"
        home = board_warp(copies, (0xD, 1, 2, 0, 0))
        if not hop_on(first, home[first.name]):
            raise bench.Failed(f"SETUP FAILURE ({tag}): {first.name} never got on its board")
        time.sleep(1.5)
        free = own_board(other)
        check(twin(other) and free, f"{first.name} rides; on {other.name}'s screen they have a board: {bool(twin(other))}, and "
                                    f"{other.name}'s own is still free: {bool(free)}")
        if free:  # beside the rider, away from its own board: nothing to get on there
            for _ in range(6):
                first.game.pad.run(["stick", "0", "1", "900", "wait", "200"])
                if gap(first, free) > 400:
                    break
            put(other, first.game.sora()[:3], 70.0)
            away, offers = gap(other, free), set()
            for _ in range(5):
                offers.add(t.rc_now(other))
                other.game.pad.run(TWIN_TAPS)
            check(not rides(other) and 327 not in offers, f"{other.name} beside the rider, {away:.0f} from its own board: RCs offered "
                                                          f"{sorted(offers)} (327 = Hop On), rides: {rides(other)}")
        if not check(hop_on(other, home[other.name]), f"{other.name} gets on its own board while {first.name} rides"):
            shot(other, f"board_share_{order}_refused")
            get_off(first)
            continue
        good = skate_both(copies, 8, out, f"{tag}: ") and good
        for c in copies:
            shot(c, f"board_share_{order}_both")
        check(get_off(first), f"{first.name} gets off")
        time.sleep(1.5)
        check(not twin(other) and rides(other) and twin(first), f"then {other.name} sees them without a board: {not twin(other)}, still rides: "
                                                               f"{rides(other)}, and has a board on {first.name}'s screen: {bool(twin(first))}")
        # the first one on again, the other one and their own board far from there (more than 500: the search for a capture's source)
        at = own_board(first) or first.game.sora()[:3]
        far = max((home[other.name], free or home[other.name]), key=lambda q: (q[0] - at[0]) ** 2 + (q[2] - at[2]) ** 2)
        k = max(1.0, 1500 / max(1.0, ((far[0] - at[0]) ** 2 + (far[2] - at[2]) ** 2) ** 0.5))  # 1,500 away at least, or the ground nearest to that
        put(other, (at[0] + (far[0] - at[0]) * k, far[1], at[2] + (far[2] - at[2]) * k))
        on, still = hop_on(first, home[first.name]), rides(other)
        time.sleep(1.5)
        away = gap(other, first.game.sora()[:3])
        if away < 600 or not still:
            out.append(f"{tag}: NOT TESTED: {first.name} on again with {other.name} riding far away ({away:.0f} apart, still riding: {still})")
            good = False
        check(on and twin(other), f"{first.name} on again, {away:.0f} from {other.name}: {on}, with a board on their screen: {bool(twin(other))}")
        for c in copies:
            check(get_off(c), f"{c.name} gets off")
        time.sleep(1.5)
        check(not twin(first) and not twin(other), "both off: no board left under anyone")
    return good


def board_world(copies, a, out):
    w = tuple(int(x, 16) for x in a.warp.split(","))
    load_both(copies, a.slot, a.room)
    home = board_warp(copies, w)
    kind = {c.name: next(n for _, n in bench.actors(c) if n.startswith("F_TT010")) for c in copies}
    out.append(f"{w[0]:02X}/{w[1]:02X}: the boards are {kind}")
    on = {c.name: hop_on(c, home[c.name]) for c in copies}
    out.append(f"on their board: {on}")
    good = all(on.values()) and skate_both(copies, 10, out, "")
    for c in copies:
        shot(c, f"board_share_{w[0]:02X}{w[1]:02X}")
    bench.warp(0x02, 0x1C)  # a room without one, in mid-ride
    bench.wait("both in 02/1C", lambda: all(c.room() == (2, 0x1C) and c.game.sora() for c in copies), 90, copies)
    time.sleep(3)
    i11.alive_or_fail(copies)
    left = {c.name: len(boards(c)) for c in copies}
    out.append(f"after the room change, boards left: {left}")
    return good and not any(left.values())


def board_hits(copies, a, out):
    host, client = copies
    rider, other = (client, host) if a.by == "B" else (host, client)
    load_both(copies, a.slot, a.room)
    for c in copies:  # Agrabah's companion places empty: only the board hits the Dusks
        t.write_mem(c, c.game.base + 0x9A98B0 + 0x3534 + 4 * 7 + 1, bytes([0x12, 0x12]))
    home = board_warp(copies, (7, 0, 3, 0, 0))
    if not hop_on(rider, home[rider.name]):
        raise bench.Failed(f"SETUP FAILURE: {rider.name} never got on its board")
    before = set(i11.enemies(host))
    bench.debug("A", 19, 0x13E | 3 << 16)  # in front of the Host's Sora; the Client's game copies them
    bench.wait("3 Dusks", lambda: len(set(i11.enemies(host)) - before) >= 3, 15, copies)
    time.sleep(1.5)
    foes = sorted(set(i11.enemies(host)) - before)
    # Once, never in a loop: a Dusk may be gone by the next write, which then lands in freed memory (crash exe+0x19C366). Not more
    # than about 3,000: the enemy HP gauge makes a part per 200 HP and runs past its own memory (crash exe+0x192085).
    for foe in foes:
        t.write_mem(host, t.read_u(host, foe + ab.SHEET, 8), struct.pack("<2i", 2000, 2000))
    marks, tricks, falls, end = {c.name: c.mark() for c in copies}, 0, 0, time.time() + 40
    while time.time() < end:
        if not rides(rider):  # a Dusk knocked it off
            falls += 1
            if not hop_on(rider, home[rider.name]):
                break
        here = [f for f in foes if f in i11.enemies(host)]
        p = t.actor_pos(host, here[tricks % len(here)]) if here else None
        if p:
            bench.debug(rider.name, 15, p[0] + 40, p[1] - 20, p[2], fmt="<Iifff")
        rider.game.pad.run(["wait", "250", "tap", "triangle" if tricks % 2 else "cross", "wait", "800"])
        tricks += 1
        i11.alive_or_fail(copies)
    shot(rider, "board_hits")
    time.sleep(1.5)
    hl, cl = host.since(marks["A"]), client.since(marks["B"])
    board = lambda lines, kind: [l for l in lines if f" {kind}: " in l and "F_TT010" in l.split("attacker", 1)[-1] and "attacker" in l]
    claimed = [l for l in hl if "friend hit our#" in l and ": HP " in l]
    landed = board(hl, "hit")
    own, dropped = board(cl, "claim"), [l for l in cl if "F_TT010" in l and "dropped (a turret)" in l]
    out.append(f"{rider.name} did {tricks} tricks beside the Dusks and was knocked off {falls} times")
    out.append(f"the Host's Dusks: {len(landed)} hits by a board in its own game, {len(claimed)} hits of the Client's")
    out.append(f"the Client's game: {len(own)} hits by its board, {len(dropped)} of them thrown away")
    for l in (claimed + landed + own)[:4]:
        out.append("   " + l[:200])
    n = len(claimed) if rider is client and claimed else len(landed)
    return n >= 3 and (landed or not dropped) and not (claimed and landed) and (rider is host or not claimed or len(claimed) <= max(len(own), 3) * 1.1)


t.SCENARIOS.update({"board_hits": board_hits, "cycle_look": cycle_look, "second_board": second_board, "board_share": board_share})
if __name__ == "__main__":
    sys.exit(t.main())
