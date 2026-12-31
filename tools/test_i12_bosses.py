"""The boss faults of GitHub issue 12 (docs/BENCHES.md). No --slot needed: each goes from save 45 straight into a Data boss's arena, which
has no save point, with nobody along (Donald and Goofy taken out). Default link: 200 ms.

    py tools/test_i12_bosses.py boss_target --pick 0|1|2           TODO 1.552: Data Saix, Demyx, Luxord
    py tools/test_i12_bosses.py claymore_seen                      TODO 1.553: Data Saix
    py tools/test_i12_bosses.py luxord_arena_both --by A|B         TODO 1.554: --by is his player as the big move begins
    py tools/test_i12_bosses.py white_both --pick 0|1 --env KH2COOP_TRAP_LOG=1     TODO 1.327: Data Xigbar, Zexion
    py tools/test_i12_bosses.py floor_one --env KH2COOP_GOD=0      TODO 1.550: Data Axel
    py tools/test_i12_bosses.py vexen_circle                       TODO 1.232: Data Vexen
    py tools/test_i12_bosses.py lunge_wall                         TODO 1.565: Data Roxas

boss_target: nobody attacks; every 15 s for 90 s the other player is the one beside him. In the last 30 s he begins no move, so he picks
nobody by himself. PASS = from 5 s after each swap he goes for the nearer player most of the time, both players, in both parts.
claymore_seen: PASS = each claymore he throws is in the Client's game within 0.35 s of the Host's, and none is made twice.
luxord_arena_both: PASS = as his big move changes the arena, both players come to its middle, on both screens.
white_both: PASS = the Client's game runs the Host's white-out and white-in once each, and its screen isn't white 3 s later.
floor_one: the Client is let go at 5 HP on his burning floor. PASS = it stops at 1 HP and stays up, though the floor hits once more.
vexen_circle: his player changes while his circle is up, both ways. PASS = 1 s later the circle is at the new player's place, and his bar
fills from then on.
lunge_wall: the Client lunges at him from the arena's middle, outward, for 75 s. PASS = in the Host's game the Client's double is never over
150 off the way the Client's own player went in the last 1.5 s (drawn ahead, it went through the wall and he fell for good there).
A run in which the situation never came up says SETUP FAILURE.
"""
import math, os, re, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_boss_moves as tb  # noqa: E402
import test_issue11 as i11  # noqa: E402
import test_extra_copy as t  # noqa: E402
from test_issue11b import sampler  # noqa: E402
from test_extra_copy import bench, find, head, peek, read_u, write_mem  # noqa: E402

NAME = tb.NAME
BOSS = {"Saix": (0x12, 0x0F, 102, "B_EX160_LV99"), "Demyx": (0x04, 0x04, 114, "B_EX120_HB_LV99"), "Luxord": (0x12, 0x0E, 101, "B_EX150_LV99"),
        "Xigbar": (0x12, 0x0A, 100, "B_EX140_LV99"), "Zexion": (0x04, 0x22, 152, "B_EX370"), "Axel": (0x02, 0x14, 213, "B_EX110_LV99"),
        "Vexen": (0x04, 0x20, 146, "N_CM040_BTL"), "Roxas": (0x12, 0x15, 99, "B_EX390")}
MISSION, GAUGE, TIMER_PAUSE = 0x2A0FF68, 0x250 + 0x38, 0xABB854  # the mission, its first gauge's value (F270), the timer's pause bits (F271)
flat = lambda p, q: math.hypot(p[0] - q[0], p[2] - q[2])


def start(copies, a, who, out):
    """Into his fight: ({game: him}, {player: its body in the Host's game})."""
    tb.enter(copies, a, *BOSS[who], out)
    x, copy = {c.name: bench.actor_by_model(c, BOSS[who][3]) for c in copies}, t.copy_actor(copies[0])
    if not copy or not all(x.values()):
        raise bench.Failed(f"SETUP FAILURE: {who} {x}, the Client's double in the Host's game {copy:#x}")
    return x, {"A": head(copies[0]), "B": copy}


def spread(copies, x, near):
    """`near` beside the boss, the other one at the arena's far side; who is held stays. True when both stood right already."""
    right = True
    for c in copies:
        d = tb.apart(c, x[c.name])
        if (d > 400) if c is near else (d < 900):
            right = False
            if not tb.held(c, head(c)):
                tb.place(c, x[c.name], 150.0 if c is near else None)
    return right


def his_player(host, model):
    """'A' or 'B': whom his script takes as 'the player', by the Host's log. Not his target: before 1.552's fix that one stays on the Client."""
    said = [l for l in find(host.all, f"aggro: boss {model} ") if "goes for" in l or "keeps it as its player" in l]
    return "" if not said else "B" if "the friend's copy" in said[-1] else "A"


def ask(copies, x, act, sign, wait):
    """He is asked for that act, three times at most, until the Host's log says `sign`: that line."""
    for _ in range(3):
        m, said, end = copies[0].mark(), tb.act(x["A"], act), time.time() + wait
        while time.time() < end:
            i11.alive_or_fail(copies)
            if got := find(copies[0].since(m), sign):
                return got[0]
            time.sleep(0.05)
    raise bench.Failed(f"SETUP FAILURE: '{act}' asked for 3 times ({said}), but no '{sign}' in the Host's log")


def boss_target(copies, a, out):
    host, friend = copies
    who = ("Saix", "Demyx", "Luxord")[a.pick]
    x, body = start(copies, a, who, out)
    gauges, stop, t0, put, last, rows = tb.time_gauges(copies, BOSS[who][3]), threading.Event(), time.time(), 0.0, -1, []
    try:
        while (now := time.time() - t0) < 90:
            i11.alive_or_fail(copies)
            n = int(now // 15)
            near = (friend, host)[n % 2]
            if n == 4 != last:
                tb.deaf(host, x["A"], stop)  # his script's own next pick hides the fault: it asks for the nearer player afresh
            for c, at, was in gauges:  # nobody attacks, so Luxord's and Demyx's time would run out
                write_mem(c, at, was)
            write_mem(host, host.game.base + TIMER_PAUSE, struct.pack("<I", read_u(host, host.game.base + TIMER_PAUSE) | 2))
            if n != last or now - put > 2:
                last, put = n, now
                spread(copies, x, near)
            him = t.actor_pos(host, x["A"])
            d = {k: flat(him, t.actor_pos(host, b)) for k, b in body.items()}
            nearer = "A" if d["A"] + 300 < d["B"] else "B" if d["B"] + 300 < d["A"] else ""  # 300: the mod's own margin
            rows.append((n, now % 15, tb.goes_for(host, x["A"], body["B"]), nearer))
            time.sleep(0.1)
    finally:
        stop.set()
    share = {}
    for n in range(6):
        near = "BA"[n % 2]
        looks = [v == near for m, s, v, k in rows if m == n and s > 5 and k == near and v]  # v "": he goes for nobody, which is no fault
        first = next((s for m, s, v, _ in rows if m == n and v == near), None)
        part = share.setdefault((n > 3, near), [])
        part += looks
        out.append(f"{n * 15} to {n * 15 + 15} s{', he begins no move' if n > 3 else ''}: the {NAME[near]} beside {who}, who turns to him "
                   f"{'never' if first is None else f'after {first:.1f} s'}; from 5 s on in {sum(looks)} of {len(looks)} looks")
    if any(len(v) < 50 for v in share.values()):
        out.append("SETUP FAILURE: in a part, a player was the nearer one and his target known for less than 5 s")
        return False
    for (still, near), v in share.items():
        out.append(f"{'he begins no move' if still else 'he fights'}, the {NAME[near]} nearer: right {sum(v) / len(v):.0%} of the time: "
                   f"{'right' if sum(v) * 2 > len(v) else 'WRONG'}")
    return all(sum(v) * 2 > len(v) for v in share.values())


def pair(host, client):
    """Each of the Host's times with the first one of the Client's still free, up to 3 s later: ([delay or None], how many of the Client's are left)."""
    free, late = sorted(client), []
    for h in sorted(host):
        c = next((c for c in free if -0.05 < c - h < 3), None)
        late.append(None if c is None else c - h)
        if c is not None:
            free.remove(c)
    return late, len(free)


def claymore_seen(copies, a, out):
    x, _ = start(copies, a, "Saix", out)
    clay = lambda c: {b for b, n in bench.actors(c) if n.startswith("B_EX220")}
    seen, made = {c.name: clay(c) for c in copies}, {"A": [], "B": []}
    end, asked = time.time() + 100, 0.0
    while time.time() < end:
        for c in copies:
            now = clay(c)
            made[c.name] += [time.time()] * len(now - seen[c.name])
            seen[c.name] = now
        if len(made["A"]) >= 10 and end > made["A"][9] + 3:
            end = made["A"][9] + 3  # the last ones' time to come on the Client's side
        if time.time() - asked > 25 and (bench.motion(copies[0], x["A"]) or 0) < tb.ATTACK:
            asked = time.time()
            tb.act(x["A"], "change_berserk")  # he throws them only then
            i11.alive_or_fail(copies)
        time.sleep(0.01)
    until = end - 1.5  # one of the last moment may still be on its way
    late, twice = pair([h for h in made["A"] if h < until], made["B"])
    twice -= sum(h >= until for h in made["A"])
    out.append(f"claymores thrown in the Host's game: {len(late)}; in the Client's after {[f'{v:.2f} s' if v is not None else 'never' for v in late]}")
    out.append(f"later than 0.35 s or never: {sum(v is None or v > 0.35 for v in late)}; more in the Client's game than in the Host's: {max(twice, 0)}")
    if len(late) < 5:
        out.append("SETUP FAILURE: he threw fewer than 5")
        return False
    return all(v is not None and v <= 0.35 for v in late) and twice <= 0


def luxord_arena_both(copies, a, out):
    host, friend = copies
    his, other = (host, friend) if a.by == "A" else (friend, host)
    x, body = start(copies, a, "Luxord", out)
    bodies = ((host, body["A"]), (host, body["B"]), (friend, head(friend)), (friend, t.copy_actor(friend)))
    end = time.time() + 40
    while not (spread(copies, x, his) and his_player(host, BOSS["Luxord"][3]) == his.name):
        i11.alive_or_fail(copies)
        if time.time() > end:
            raise bench.Failed(f"SETUP FAILURE: Luxord never went for the {NAME[his.name]} beside him")
        time.sleep(1.5)
    rows, stop = [], threading.Event()
    sampler(stop, lambda: [flat(t.actor_pos(c, b), (0, 0, 0)) for c, b in bodies], rows, 0.02)
    time.sleep(0.5)
    began = i11.at(ask(copies, x, "atk_final", "cutscene 're_b_ex150-00' starts", 12))  # it swaps the arena and places his player at (0, 0, 0)
    if his_player(host, BOSS["Luxord"][3]) != his.name:  # he changed his mind just before: the other one is left behind then
        his, other = other, his
        out.append(f"he took the {NAME[his.name]} just before his big move")
    time.sleep(3)
    stop.set()
    was, then = [r for ts, r in rows if ts < began - 0.2], [r for ts, r in rows if began - 0.1 < ts < began + 2.5]
    if not was or not then:
        raise bench.Failed("SETUP FAILURE: no looks around the arena change")
    ok = True
    for k, (c, _) in enumerate(bodies):
        whom, to = "ABBA"[k], min(r[k] for r in then)
        ok = ok and to < 150
        out.append(f"the {NAME[c.name]}'s screen, the {NAME[whom]}{' (his player)' if whom == his.name else ''}: {was[-1][k]:.0f} from the new arena's middle "
                   f"before, {to:.0f} at the nearest after: {'right' if to < 150 else 'WRONG, left behind'}")
    if was[-1][0 if other is host else 2] < 400:
        out.append(f"SETUP FAILURE: the {NAME[other.name]} stood at the middle already")
        return False
    return ok


def white_both(copies, a, out):
    from PIL import Image
    host, friend = copies
    who, m0 = ("Xigbar", "Zexion")[a.pick], friend.mark()
    x, body = start(copies, a, who, out)
    if who == "Xigbar":
        ask(copies, x, "change_space", "changed the arena and placed", 15)
        time.sleep(4)  # both can move again in the new arena
    m = {c.name: c.mark() for c in copies}
    if who == "Xigbar":
        ask(copies, x, "reset_space", "func_screen_whiteout(", 10)
    else:
        ask(copies, x, "atk_mirage_circle", "trap_mission_information(21623)", 6)  # the move began; its end is about 13 s on
        try:
            bench.wait("the big move's end", lambda: find(host.since(m["A"]), "func_screen_whiteout("), 60, copies, step=0.05)
        except bench.Failed as e:
            i11.alive_or_fail(copies)
            raise bench.Failed(f"SETUP FAILURE: {e}")
    taken = [NAME[k] for k, b in body.items() if tb.held(host, b)]
    out.append(f"the Host's: {find(host.since(m['A']), 'func_screen_whiteout(')[0][:90]}")
    time.sleep(4.2)  # white for 1 s at most, then 3 s
    share = {}
    for c in copies:
        path = os.path.join(t.OUT, f"white_both_{a.pick}_{c.name}.png")
        bench.screenshot(c.hwnd, path)
        px = list(Image.open(path).convert("L").resize((32, 18)).getdata())
        share[c.name] = sum(v > 240 for v in px) / len(px)
    ran = [sum(bool(re.search(rf"ran the host's screen on our Sora.*\({n}, ", l)) for l in friend.since(m["B"])) for n in (31, 32)]
    out.append(f"the Client's game ran the Host's white-out {ran[0]} times and its white-in {ran[1]} times (once each is right)")
    out.append(f"white on the screen 3 s after: Host {share['A']:.0%}, Client {share['B']:.0%}")
    if taken:
        out.append(f"SETUP FAILURE: he held {taken} as the screen went white: the old version sends that one too")
        return False
    if ran != [1, 1] and len(find(friend.since(m0), "grab sync: ")) > 70:
        out.append("SETUP FAILURE: the Client's log had said its 80 lines of this kind for the room")
        return False
    return ran == [1, 1] and share["B"] < 0.9


def floor_one(copies, a, out):
    host, friend = copies
    stop, level = threading.Event(), {"A": -1, "B": -1}  # each player's HP kept: -1 full, 0 left alone, or that number

    def keep():
        while not stop.is_set():
            for c in copies:
                try:
                    s = read_u(c, head(c) + tb.SHEET, 8)
                    if want := level[c.name]:
                        write_mem(c, s, struct.pack("<I", read_u(c, s + 4) if want < 0 else want))
                except (OSError, bench.Failed, struct.error):  # no body yet, or it changes in that moment
                    pass
            time.sleep(0.01)
    threading.Thread(target=keep, daemon=True).start()  # before the fight: he may be quicker than us
    burns = lambda m: find(friend.since(m), "applied the peer's hit to our Sora: -1 -> HP")
    hp = lambda: read_u(friend, read_u(friend, head(friend) + tb.SHEET, 8))
    try:
        x, _ = start(copies, a, "Axel", out)
        m, end = friend.mark(), time.time() + 60
        while len(burns(m)) < 3:  # it burns his player only: the nearer one
            i11.alive_or_fail(copies)
            if time.time() > end:
                raise bench.Failed("SETUP FAILURE: his floor didn't burn the Client in 60 s (KH2COOP_GOD=0?)")
            spread(copies, x, friend)
            time.sleep(1.5)
        s = read_u(friend, head(friend) + tb.SHEET, 8)
        for off, bit in ((0x1DC, 1 << 31), (0x1E0, 1)):  # Second Chance and Once More would hide the knock-out
            write_mem(friend, s + off, struct.pack("<I", read_u(friend, s + off) & ~bit))
        # He attacks every 3 to 4 s whatever we lock, the floor burns every 0.17 s: the look fits right after one of his hits.
        his = lambda since: [l for l in find(friend.since(since), "peer says our player was hit: ") if "hit: 1 damage" not in l]
        down = lambda: find(friend.since(marks["B"]), "downed: our Sora took a lethal hit")
        for _ in range(8):
            spread(copies, x, friend)
            m, n, last = friend.mark(), 0, time.time()
            while time.time() - last < (0.35 if n else 15):  # 0.35 s after the last hit of one of his attacks
                i11.alive_or_fail(copies)
                if len(his(m)) != n:
                    n, last = len(his(m)), time.time()
                time.sleep(0.02)
            level["B"], m = 2, friend.mark()
            time.sleep(0.6)  # the Host's game hears of the 2
            if find(friend.since(m), "downed: our Sora took a lethal hit"):
                raise bench.Failed("SETUP FAILURE: an attack of his knocked the Client out at 2 HP, before the look")
            marks, seen, end = {c.name: c.mark() for c in copies}, [], time.time() + 1.6
            level["B"] = 0
            while time.time() < end and not down():
                i11.alive_or_fail(copies)
                if not seen or seen[-1] != hp():
                    seen.append(hp())
                time.sleep(0.02)
            if burns(m) and not his(m) or down():
                break
            level["B"] = -1
        lines = friend.since(marks["B"])
        hits = find(lines, "applied the peer's hit to our Sora: -")
        one = next((i11.at(l) for l in hits if re.search(r"-> HP 1\b", l)), None)
        # The hit that took it to 1 left the Host's game at least 0.105 s earlier (the default link's 0.055 and the playback's 0.05); the next
        # leaves about 0.17 s after that one, before the Host has heard of the 1 HP.
        after = [l for l in find(host.since(marks["A"]), "HP change on the Sora copy blocked: -1 (") if one and i11.at(l) > one - 0.1]
        out.append(f"the Client's HP from 2: {seen}; hits of the floor that came once it was at 1: {len(after)}; knocked out: {[l[:110] for l in down()]}")
        if len(hits) != len(burns(marks["B"])) or down() and "(1 at HP 1)" not in down()[0]:
            out.append("SETUP FAILURE: something else than the floor hit the Client")
        elif not one or not after:
            out.append("SETUP FAILURE: " + ("no hit came once it was at 1" if one else "the floor didn't take it to 1 HP"))
        else:
            out.append(f"at the end {hp()} HP, {'KNOCKED OUT by the floor' if down() else 'still up'}: {'WRONG' if down() or hp() != 1 else 'right'}")
            return not down() and hp() == 1
        return False
    finally:
        stop.set()


def circle_at(host, him):
    """Where his circle is in the Host's game: his effect 3 (his script's 1/21), by its part's place (L192); None without one."""
    for fx, row in bench.fx_starts(host, him + 0x80).items():
        try:
            if row[0] == 3 and (part := read_u(host, fx + 0x30, 8)):
                return struct.unpack("<3f", peek.read(host.game.h, part, 12))
        except OSError:
            pass
    return None


def vexen_circle(copies, a, out):
    host, friend = copies
    tb.SPOTS = ((-1000.0, -1400.0), (1000.0, -1400.0), (-1000.0, -2900.0), (1000.0, -2900.0))  # his arena isn't around (0, 0): its corners
    x, body = start(copies, a, "Vexen", out)
    bar = read_u(host, host.game.base + MISSION, 8) + GAUGE
    place = lambda c: t.actor_pos(host, body[c.name])

    def off(c):
        at = circle_at(host, x["A"])
        return flat(at, place(c)) if at else None

    def drain():
        """What came into his bar since the last look; emptied each time, or he'd make a copy of the player when it's full."""
        v = struct.unpack("<f", peek.read(host.game.h, bar, 4))[0]
        write_mem(host, bar, bytes(4))
        return v

    def settled(old):
        """He has gone for `old` for over 4 s (the mod changes his player no sooner), who stands in the circle. Nobody is moved while `old` is
        the nearer one: the circle comes at 3 a frame, and Vexen walks about."""
        since, put, end, other = None, 0.0, time.time() + 40, host if old is friend else friend
        while time.time() < end:
            i11.alive_or_fail(copies)
            drain()
            him = t.actor_pos(host, x["A"])
            if time.time() - put > 2 and flat(him, place(old)) + 400 > flat(him, place(other)):
                put = time.time()
                spread(copies, x, old)
            d = off(old)
            good = d is not None and d < 100 and tb.goes_for(host, x["A"], body["B"]) == old.name
            since = (since or time.time()) if good else None
            if since and time.time() - since > 4.5:
                return True
            time.sleep(0.1)
        return False

    # Before the fix the circle keeps the player he had as he made it: the first change is away from that one.
    first = next((c for c in (friend, host) if settled(c)), None)
    for old, new in ((first, host if first is friend else friend), (host if first is friend else friend, first)):
        if not first or old is not first and not settled(old):
            out.append(f"SETUP FAILURE: Vexen's circle never stayed for 4.5 s on {'either player' if not first else 'the ' + NAME[old.name]}")
            return False
        p = place(old)
        bench.debug(new.name, 15, p[0] + 50, p[1] - 30, p[2], fmt="<Iifff")  # into the circle too, then the old one leaves
        time.sleep(1)
        tb.place(old, x[old.name])
        end = time.time() + 8
        while tb.goes_for(host, x["A"], body["B"]) != new.name:
            i11.alive_or_fail(copies)
            if time.time() > end:
                out.append(f"SETUP FAILURE: Vexen didn't change over to the {NAME[new.name]}")
                return False
            time.sleep(0.05)
        t0, away, filled = time.time(), None, 0.0
        drain()
        while (now := time.time() - t0) < 4:
            i11.alive_or_fail(copies)
            v = drain()
            if now >= 1:
                filled += v
                away = min((d for d in (away, off(new)) if d is not None), default=None)  # it comes at 3 a frame: a player knocked aside waits for it
            time.sleep(0.1)
        good = away is not None and away <= 110 and filled > 10  # 110: his script's own reach for the bar
        out.append(f"from the {NAME[old.name]} to the {NAME[new.name]}: in the 3 s after, the circle came {'never' if away is None else f'to {away:.0f}'} from the "
                   f"{NAME[new.name]} (110 counts), his bar filled by {filled:.0f} of 100 in the 3 s after: {'right' if good else 'WRONG'}")
        if not good:
            return False
    return True


def lunge_wall(copies, a, out):
    host, client = copies
    x, body = start(copies, a, "Roxas", out)
    rows, moved, stop = [], [], threading.Event()

    def look():  # the Client's own player, its double in the Host's game; None while a grab has either
        if tb.held(client, head(client)) or tb.held(host, body["B"]):
            return None
        return t.actor_pos(client, head(client)), t.actor_pos(host, body["B"])
    sampler(stop, look, rows)
    end = time.time() + 75
    while time.time() < end:
        i11.alive_or_fail(copies)
        q = t.actor_pos(client, x["B"])
        far = math.hypot(q[0], q[2]) or 1.0
        for c, d in ((client, far - 650), (host, -900)):  # on the line from the middle through him: outward for the Client
            if not tb.held(c, head(c)):
                bench.debug(c.name, 15, q[0] / far * d, -30.0, q[2] / far * d, fmt="<Iifff")
        moved.append(i11.clock())
        time.sleep(0.9)
        client.game.pad.run(["tap", "r1", "wait", "80"] + ["tap", "cross", "wait", "250"] * 3)
        time.sleep(0.5)
    stop.set()
    off, past, fast, worst = 0.0, 0.0, 0, None
    for i, (at, r) in enumerate(rows):
        if not r or any(0 <= at - m < 0.9 for m in moved):  # a teleport is no way he went
            continue
        way = [o[1][0] for o in rows[max(0, i - 260):i + 1] if o[1] and at - o[0] < 1.5]
        d = min(flat(r[1], p) for p in way)
        if d > off:
            off, worst = d, r
        past = max(past, math.hypot(r[1][0], r[1][2]) - max(math.hypot(p[0], p[2]) for p in way))
        old = next((o for o in rows[max(0, i - 12):i] if o[1] and 0.04 < at - o[0] < 0.12), None)
        fast += bool(old) and flat(r[0], old[1][0]) / (at - old[0]) > 1500
    out.append(f"{len(moved)} rounds of lunges, {fast} of {len(rows)} samples over 1500 a second; the double at most {off:.0f} off the Client's own way "
               f"(150 counts), at most {past:.0f} farther out from the middle than the Client had been; worst: {worst}")
    if fast < 20:
        out.append("SETUP FAILURE: too few fast lunges")
        return False
    return off <= 150


t.SCENARIOS.update({f.__name__: f for f in (boss_target, claymore_seen, luxord_arena_both, white_both, floor_one, vexen_circle, lunge_wall)})
if __name__ == "__main__":
    sys.exit(t.main())
