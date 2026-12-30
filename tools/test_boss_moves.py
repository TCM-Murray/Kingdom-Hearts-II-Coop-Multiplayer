"""The benches of what a boss's own moves do to two players (docs/BENCHES.md, N5 and N12): each scenario's text says what it plays and
what PASS means.

    py tools/test_boss_moves.py down_big_move --pick 0 --by B --env KH2COOP_GOD=0 [--case broken]
    py tools/test_boss_moves.py boss_each_move --pick 0 [--seconds 110] [--case broken|swap]
    py tools/test_boss_moves.py boss_each_move --slot 59 --warp 4,1,4B --near N_HB630      (another boss: save, room and program in hex, model)
"""
import bisect, math, os, re, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_issue11 as i11  # noqa: E402  (also takes --case out of the arguments)
import test_extra_copy as t  # noqa: E402
from test_issue11b import sampler  # noqa: E402
from test_extra_copy import bench, find, head, read_u, write_mem  # noqa: E402
import kh2cmd  # noqa: E402

BROKEN = i11.CASE == "broken"
NAME = {"A": "Host", "B": "Client"}
SHEET, TARGET, ACT_LOCK = 0x5C0, 0xBF8, 0x4BC
ATTACK = 150  # a boss's own moves have motions from here on; under it he stands, walks or is hit
SPOTS = ((1300.0, 0.0), (-1300.0, 0.0), (0.0, 1300.0), (0.0, -1300.0))  # an arena's far sides: x, or z where x has no floor (Xaldin's bridge)

# who, world, room, program, model, his big move (the name in his script), its motions
BIG = (("Xaldin", 0x05, 0x0F, 97, "B_EX130_LV99", "atk_final", {207, 208, 209}),
       ("Xigbar", 0x12, 0x0A, 100, "B_EX140_LV99", "atk_ultima_shot", {182, 183, 184, 185}),
       ("Luxord", 0x12, 0x0E, 101, "B_EX150_LV99", "atk_final", {204}),
       ("Saix", 0x12, 0x0F, 102, "B_EX160_LV99", "change_berserk", {232}))
# who, world, room, program, model, moves asked for once a half (he makes the rest by himself), motions that cover the arena,
# the longest he may stand still (Luxord waits in his last game)
EACH = (("Data Saix", 0x12, 0x0F, 102, "B_EX160_LV99", ("change_berserk",), {206}, 20),
        ("Data Xigbar", 0x12, 0x0A, 100, "B_EX140_LV99", ("atk_ultima_shot",), {182, 183, 184, 185}, 20),
        ("Data Luxord", 0x12, 0x0E, 101, "B_EX150_LV99", ("rc_card_failure", "atk_final"), {204}, 45),
        ("Data Roxas", 0x12, 0x15, 99, "B_EX390", ("atk_duelbaut_a", "atk_final_start"), {208, 210, 212}, 20),
        ("Data Xaldin", 0x05, 0x0F, 97, "B_EX130_LV99", ("atk_final", "atk_aero"), {207, 208, 209}, 20))


def enter(copies, a, world, room, prog, model, out, own_save=False):
    """t.enter_boss with nobody along: both companion places of the boss's world are emptied before its warp, as bomb_facing does, and
    so are the game's party templates, from which a boss room's own script fills them again (F125, F126)."""
    real = t.load_both

    def load(_, slot, where):
        real(copies, *((a.slot, a.room) if own_save else (slot, where)))
        for c in copies:
            write_mem(c, c.game.base + 0x9A98B0 + 0x3534 + 4 * world + 1, bytes([0x12, 0x12]))
            write_mem(c, read_u(c, c.game.base + 0x2A252E8, 8), bytes([0, 0x12, 0x12, 0x12]) * 6)  # all six as NO_FRIEND
    t.load_both = load  # enter_boss loads the save and warps in one go
    try:
        t.enter_boss(copies, world, room, prog, model, out)
    except bench.Failed as e:
        i11.alive_or_fail(copies)  # a crash is the mod's fault, never the set-up's
        raise bench.Failed(f"SETUP FAILURE: {e}")
    finally:
        t.load_both = real
    along = [n for c in copies for _, n in bench.actors(c) if n.startswith(("P_EX020", "P_EX030"))]
    if along:  # they would take his hits and make ours
        raise bench.Failed(f"SETUP FAILURE: companions are along: {along}")


def act(x, name):
    said = kh2cmd.query(bench.COPIES["A"]["debug"], f"act {x:x} {name}")
    return said[-1] if said else "no answer"


def held(c, x):
    """A grab has this body (its pose, or a boss's script on it): it must not be teleported."""
    return bool(read_u(c, x + 0x18C) >> 14 & 1 or read_u(c, x + 0xD48, 8))


def apart(c, x):
    p, q = t.actor_pos(c, head(c)), t.actor_pos(c, x)
    return math.hypot(p[0] - q[0], p[2] - q[2])


def place(c, x, beside=None):
    """That player onto the floor `beside` units from the boss x of its own game, or to the arena's far side from him."""
    q, y = t.actor_pos(c, x), t.actor_pos(c, head(c))[1]
    if beside is None:  # a floor within 500 under it (y grows downward), x before z, the farther one
        ground = lambda s: any(-150 < h - y < 500 for h in bench.floor.heights(*c.room(), *s) or [])
        to = max(SPOTS, key=lambda s: (ground(s), s[1] == 0, math.dist(s, (q[0], q[2]))))
    else:
        to = q[0] - math.copysign(beside, q[0]), q[2]
    bench.debug(c.name, 15, to[0], y - 30, to[1], fmt="<Iifff")


def time_gauges(copies, model):
    """[(game, address, its value now)] of the players' time gauge in Luxord's fight, which ends when it's empty (F270, F756)."""
    out = []
    for c in copies if model.startswith("B_EX150") else ():
        mission = read_u(c, c.game.base + 0x2A0FF68, 8)
        if not mission:
            raise bench.Failed(f"SETUP FAILURE: no time gauge in the {NAME[c.name]}'s game")
        out.append((c, mission + 0x250 + 0x38, struct.pack("<I", read_u(c, mission + 0x250 + 0x38))))
    return out


def goes_for(host, x, copy):
    """'A' or 'B': whom the boss goes for in the Host's game; '' = nobody we know."""
    who = bench.decode(host, read_u(host, x + TARGET))
    return "A" if who and who == head(host) else "B" if who and who == copy else ""


def deaf(host, x, stop):
    """--case broken: his act controller ignores every start (+0x4BC bit 0, L331), so he begins no move any more."""
    def run():
        while not stop.is_set():
            try:
                write_mem(host, x + ACT_LOCK, bytes([read_u(host, x + ACT_LOCK, 1) | 1]))
            except (OSError, bench.Failed):
                pass
            time.sleep(0.004)
    threading.Thread(target=run, daemon=True).start()


def down_big_move(copies, a, out):
    """N5: --by is knocked out beside a Data boss (--pick 0 Xaldin, 1 Xigbar, 2 Luxord, 3 Saix; nobody else along), the other one is at
    the arena's far side; about a second later the boss begins his big move (the wind dragon, the bullet storm, the last card game,
    berserk), started by its name. Then the one still up goes to him, walks and swings. Needs --env KH2COOP_GOD=0.
    PASS = the fight goes on: he makes another move within 75 s of the big one, the one up walks and lowers his HP in both games, the
    other gets up again, no Game Over, no crash. FAIL also when he never begins the big move and only stands there.
    --case broken: from 2 s into the big move he begins nothing any more: FAIL by 'no other move'."""
    who, world, room, prog, model, name, big = BIG[a.pick]
    host, friend = copies
    lies, up = (host, friend) if a.by == "A" else (friend, host)
    stop, rows, kept = threading.Event(), [], [up, lies]

    def keep():  # full HP for the one who stays up, and for the other until its knock-out: the boss may be quicker than us
        while not stop.is_set():
            for c in list(kept):
                try:
                    s = read_u(c, head(c) + SHEET, 8)
                    write_mem(c, s, struct.pack("<I", read_u(c, s + 4)))
                except (OSError, bench.Failed, struct.error):  # no body yet, or it changes in that moment: the next one
                    pass
            time.sleep(0.01)
    threading.Thread(target=keep, daemon=True).start()  # before the fight: Xaldin's first two hits take 135
    enter(copies, a, world, room, prog, model, out)
    x = {c.name: bench.actor_by_model(c, model) for c in copies}
    over = lambda: any(read_u(c, c.game.base + t.GAME_OVER, 8) for c in copies)
    gauges = time_gauges(copies, model)
    # a hit that costs something: he may be out of reach of any for a while, and that is no fault
    hit = re.compile(rf"hit: {model} exe\+0x\w+ -[1-9]\d*, attacker our Sora" if up is host else rf"friend hit our#\d+ {model} for [1-9]")
    try:
        def chances(c, on):  # Second Chance and Once More
            s = read_u(c, head(c) + SHEET, 8)
            for off, bit in ((0x1DC, 1 << 31), (0x1E0, 1)):
                v = read_u(c, s + off)
                write_mem(c, s + off, struct.pack("<I", v | bit if on else v & ~bit))
        for c in copies:
            chances(c, True)
        sampler(stop, lambda: bench.motion(host, x["A"]), rows, 0.02)
        m = lies.mark()
        fell = lambda: find(lies.since(m), "down instead of dead")
        place(up, x[up.name])
        kept.remove(lies)
        chances(lies, False)
        for _ in range(4):
            if not held(lies, head(lies)):
                place(lies, x[lies.name], 120.0)
            time.sleep(1.0)  # the other game has to see it there
            bench.debug("A", 0 if lies is host else 3, 9999)
            end = time.time() + 3
            while time.time() < end and not fell() and not over():
                time.sleep(0.05)
            if fell() or over():
                break
        if over():
            out.append(f"FAIL: Game Over as the {NAME[lies.name]} went down, with the {NAME[up.name]} still up")
            return False
        if not fell():
            out.append(f"SETUP FAILURE: the {NAME[lies.name]} didn't go down in 4 lethal hits (KH2COOP_GOD=0?)")
            return False
        down = i11.at(fell()[0])
        time.sleep(0.8)
        rose = lambda: find(lies.since(m), "downed: getting up")
        began, asked = None, i11.clock()
        for _ in range(2):
            aim, said = goes_for(host, x["A"], t.copy_actor(host)), act(x["A"], name)
            end = time.time() + 12
            while time.time() < end and not began and not over():
                i11.alive_or_fail(copies)
                began = next((ts for ts, v in list(rows) if ts > asked and v in big), None)
                time.sleep(0.05)
            if began or over() or rose():
                break
        if not began:
            other = sorted({v for ts, v in rows if ts > asked and v and v >= ATTACK})
            out.append(f"{who} goes for the {NAME.get(aim, 'nobody known')}; '{name}': {said}; other moves since: {other or 'none'}")
            out.append("FAIL: Game Over" if over() else f"SETUP FAILURE: {who}'s big move never came" if other or rose() or "started" not in said else
                       f"FAIL: {who} never began his big move and only stood there for {i11.clock() - asked:.0f} s")
            return False
        out.append(f"{who}'s big move began {began - down:.1f} s after the {NAME[lies.name]} went down; he was going for the {NAME.get(aim, 'nobody known')}")
        if rose():
            out.append(f"SETUP FAILURE: the {NAME[lies.name]} was up again by then")
            return False
        full, h0 = {c.name: t.boss_hp(c, x[c.name]) for c in copies}, host.mark()
        time.sleep(2.0)
        if BROKEN:
            deaf(host, x["A"], stop)
        walked, after, hits, hp, back = 0.0, None, [], full, False
        while i11.clock() - began < 75:
            i11.alive_or_fail(copies)
            after = after or next((ts for ts, v in list(rows) if ts > began + 2.5 and v and v >= ATTACK and v not in big), None)
            hits = [l for l in host.since(h0) if hit.search(l)]
            hp = {c.name: t.boss_hp(c, x[c.name]) for c in copies}
            back = bool(find(lies.since(m), "downed: control is back"))
            lower = all(None not in (hp[n], full[n]) and hp[n] < full[n] for n in hp)
            if over() or after and lower and hits and back and walked > 80:
                break
            for c, at, was in gauges:
                write_mem(c, at, was)
            if held(up, head(up)):
                time.sleep(0.3)
                continue
            if walked <= 80:
                p = t.actor_pos(up, head(up))
                up.game.pad.run(["stick", "0", "1", "700", "wait", "100"])
                q = t.actor_pos(up, head(up))
                walked = max(walked, math.hypot(p[0] - q[0], p[2] - q[2]))
            if apart(up, x[up.name]) > 180:
                place(up, x[up.name], 110.0)
                time.sleep(0.3)
            if up.game.lock() != 2:
                up.game.pad.run(["tap", "r1", "wait", "150"])
            up.game.pad.run(["tap", "cross", "wait", "250"] * 3)
        for c in copies:
            bench.screenshot(c.hwnd, os.path.join(t.OUT, f"down_big_move_{a.pick}_{c.name}.png"))
        out.append(f"his next move: {f'{after - began:.1f} s after the big one began' if after else 'none'}; the {NAME[up.name]} walked {walked:.0f} and hit him "
                   f"{len(hits)} times, his HP in the Host's game {full['A']} -> {hp['A']}, in the Client's {full['B']} -> {hp['B']}; "
                   f"the {NAME[lies.name]} is {'up again' if back else 'still down'}")
        faults = (["Game Over"] if over() else []) + ([] if after else [f"{who} made no other move in 75 s"]) + (
            [] if walked > 80 else [f"the {NAME[up.name]} couldn't walk"]) + (
            ["his HP didn't go down in both games"] if hits and not lower else []) + ([] if back else [f"the {NAME[lies.name]} never got up"])
        out += ["FAIL: " + f for f in faults]
        if not faults and not hits:
            out.append(f"SETUP FAILURE: no swing of the {NAME[up.name]} reached him")
        return not faults and bool(hits)
    finally:
        stop.set()


# One look at the fight: (his motion, his place, whom he goes for, the Host held, the Client held in the Host's game, the Client held
# in its own, his place in the Client's game), kept as (second of the day, look).
def runs(rows, key):
    """[[value, from, to]] of key(look) for as long as it stays the same."""
    out = []
    for ts, look in rows:
        v = key(look)
        if out and out[-1][0] == v:
            out[-1][2] = ts
        else:
            out.append([v, ts, ts])
    return out


def costumes(lines):
    """[[from, to]] of a player's times as a die or card, from its own game's log; to = None while it goes on."""
    out = []
    for l in lines:
        if "stand-in: a capture call on our Sora (object" in l and (not out or out[-1][1]):
            out.append([i11.at(l), None])
        elif "stand-in: our capture ended" in l and out and not out[-1][1]:
            out[-1][1] = i11.at(l)
    return out


def judge(rows, events, worn, arena, still_max):
    """The verdict's part that needs no game. events: [(second, 'hit' | 'changed', 'A' | 'B')]; worn: {name: costumes()}.
    Gives (the table by motion, how many events had no known target, the faults)."""
    times, last, faults, unknown = [ts for ts, _ in rows], rows[-1][0], [], 0
    events, stray = list(events), {}
    for col, who, where in ((3, "A", "the Host"), (4, "B", "the Client, in the Host's game,"), (5, "B", "the Client, in its own game,")):
        for v, frm, to in runs(rows, lambda r: r[col]):
            if not v or to - frm < 0.15:
                continue
            if col < 5:
                events.append((frm, "held", who))
            if to - frm > 15 and not any(s - 1 < to and (e or last) + 1 > frm for s, e in worn[who]):  # a die or card is held all along
                faults.append(f"{where} stayed held for {to - frm:.0f} s")
    for who, spans in worn.items():
        faults += [f"the {NAME[who]} stayed a die or card for {(e or last) - s:.0f} s" for s, e in spans if (e or last) - s > 40]
    moves = [r for r in runs(rows, lambda r: r[0]) if r[0] and r[0] >= ATTACK]
    table = {v: {"times": 0, "meant": {"A": 0, "B": 0}, "hit": {"A": 0, "B": 0}, "held": {"A": 0, "B": 0}, "changed": {"A": 0, "B": 0}}
             for v in {r[0] for r in moves} | {0}}
    for v, frm, _ in moves:
        table[v]["times"] += 1
        if who := rows[bisect.bisect_left(times, frm)][1][2]:
            table[v]["meant"][who] += 1
    for ts, kind, who in sorted(events):
        near = [r for _, r in rows[bisect.bisect_left(times, ts - 4):bisect.bisect_right(times, ts + 0.1)]]  # a shot flies for a while
        meant = {r[2] for r in near} - {""}
        move = next((v for v, frm, _ in reversed(moves) if frm <= ts), 0)
        table[move][kind][who] += 1
        if who in meant or arena & {r[0] for r in near}:
            continue
        if meant and kind == "hit":  # judged by the move, below: a sweep takes whoever is in its way
            stray.setdefault(move, []).append((ts, who))
        elif meant:
            faults.append(f"his move {move} {kind} the {NAME[who]} at {ts % 3600 // 60:02.0f}:{ts % 60:04.1f}, but he was going for the {NAME[meant.pop()]}")
        else:
            unknown += 1
    for move, hits in stray.items():
        right = sum(table[move]["hit"].values()) - len(hits)
        if len(hits) > right:
            ts, who = hits[0]
            faults.append(f"his move {move} hit the {NAME[who]} {len(hits)} times while he was going for the other player, whom it hit {right} times; "
                          f"first at {ts % 3600 // 60:02.0f}:{ts % 60:04.1f}")
    since, first, most = times[0], rows[0][1], (0.0, 0.0)
    for ts, r in rows:
        if r[0] != first[0] or math.dist(r[1], first[1]) > 10:
            since, first = ts, r
        most = max(most, (ts - since, since))
    if most[0] > still_max:
        faults.append(f"he stood still for {most[0]:.0f} s (allowed: {still_max})")
    off = [(ts, min(math.dist(r[6], q[1]) for _, q in rows[bisect.bisect_left(times, ts - 1.2):bisect.bisect_right(times, ts)]) > 250) for ts, r in rows]
    away = max((to - frm for v, frm, to in runs(off, bool) if v), default=0.0)
    if away > 3:
        faults.append(f"the Client's game showed him over 250 away from his place for {away:.0f} s")
    return table, unknown, faults


def boss_each_move(copies, a, out):
    """N12: one boss (--pick 0 Data Saix, 1 Data Xigbar, 2 Data Luxord, 3 Data Roxas, 4 Data Xaldin; or --slot, --warp W,R,P in hex and
    --near MODEL), nobody else along, both players standing: the Client beside him and the Host at the arena's far side for --seconds
    (110), then the other way round. He fights by himself and is asked for his rare moves once a half. Read in the Host's game: each
    move (its motion), whom he goes for, who is hit, held or made a die or card.
    PASS = all of that lands on a player he was going for in the 4 s before it (or it's a move over the whole arena), nobody stays held
    for over 15 s or a die or card for over 40 s, he never stands still for over 20 s (Luxord: 45), and the Client's game shows him
    where the Host's does. It ends at the first fault. Under 4 different moves, or a player he never reached: SETUP FAILURE.
    --case broken: from 20 s on he begins no move any more: FAIL by 'he stood still'. --case swap: whom he goes for is read the wrong
    way round: FAIL by 'while he was going for'. A sweep may touch the other player too: a move is at fault when most of its hits are that."""
    if a.warp:
        if not a.near:
            raise bench.Failed("SETUP FAILURE: --warp needs --near, the boss's model")
        world, room, prog = (int(v, 16) for v in a.warp.split(",")[:3])
        who, model, acts, arena, still_max = a.near, a.near, (), set(), 20
    else:
        who, world, room, prog, model, acts, arena, still_max = EACH[a.pick]
    host, friend = copies
    half = 110 if a.seconds == 420 else a.seconds
    enter(copies, a, world, room, prog, model, out, own_save=bool(a.warp))
    x, body = {c.name: bench.actor_by_model(c, model) for c in copies}, [t.copy_actor(host)]
    if not body[0]:
        raise bench.Failed("SETUP FAILURE: no copy of the Client in the Host's game")
    turned = {"A": "B", "B": "A", "": ""} if i11.CASE == "swap" else {"A": "A", "B": "B", "": ""}
    look = lambda: (bench.motion(host, x["A"]), t.actor_pos(host, x["A"]), turned[goes_for(host, x["A"], body[0])], held(host, head(host)),
                    held(host, body[0]), held(friend, head(friend)), t.actor_pos(friend, x["B"]))
    gauges = time_gauges(copies, model)
    marks, rows, stop = {c.name: c.mark() for c in copies}, [], threading.Event()
    sampler(stop, look, rows, 0.03)
    worn = lambda c: costumes(c.since(marks[c.name]))

    def verdict():
        spans = {c.name: worn(c) for c in copies}
        events = [(i11.at(l), "hit", "A" if "on our Sora" in l else "B") for l in host.since(marks["A"]) if "hit compare: on " in l and " by B_" in l or
                  "hit compare: on " in l and f" by {model}" in l]
        events += [(s, "changed", n) for n in spans for s, _ in spans[n]]
        return judge(list(rows), events, spans, arena, still_max)
    begun = checked = time.time()
    broke = failed = False
    try:
        for near, far in ((friend, host), (host, friend)):
            asks, t0, put, ask_at = list(acts), time.time(), 0.0, time.time() + 15
            while True:
                i11.alive_or_fail(copies)
                for c in copies:
                    x[c.name] = bench.actor_by_model(c, model)
                    if not x[c.name]:
                        raise bench.Failed(f"{who} is gone from the {NAME[c.name]}'s game")
                body[0] = t.copy_actor(host) or body[0]
                for c, at, was in gauges:
                    write_mem(c, at, was)
                now = time.time()
                taken = {c.name: held(c, head(c)) or any(not e for _, e in worn(c)) for c in copies}
                taken["B"] = taken["B"] or held(host, body[0])
                if now > t0 + half + (45 if any(taken.values()) else 0):  # a grab or card of the last seconds is seen to its end
                    break
                if now - checked > 10 and len(rows) > 100:
                    checked, failed = now, bool(verdict()[2])
                    if failed:  # more of the fight can't change it
                        break
                if BROKEN and not broke and now > begun + 20:
                    broke = True
                    deaf(host, x["A"], stop)
                if now - put > 2:
                    put = now
                    for c in copies:
                        d = apart(c, x[c.name])
                        if not taken[c.name] and (d > 400 if c is near else d < 900):
                            place(c, x[c.name], 150.0 if c is near else None)
                if asks and now > ask_at and not any(taken.values()) and (bench.motion(host, x["A"]) or 0) < ATTACK:
                    name, ask_at = asks.pop(0), now + 25
                    out.append(f"  {time.strftime('%H:%M:%S')} asked for '{name}': {act(x['A'], name)}")
                time.sleep(0.2)
            out += [f"  never asked for '{n}': {'a fault came first' if failed else 'no quiet moment'}" for n in asks]
            for c in copies:
                bench.screenshot(c.hwnd, os.path.join(t.OUT, f"boss_each_move_{a.pick}_{NAME[near.name]}_beside_{c.name}.png"))
            if failed:
                break
    finally:
        stop.set()
    if len(rows) < 100:
        raise bench.Failed(f"SETUP FAILURE: only {len(rows)} looks at the fight")
    table, unknown, faults = verdict()
    out.append(f"{who}, {rows[-1][0] - rows[0][0]:.0f} s; Host / Client in each column:")
    out.append("  move | times | meant for | hits | held | die or card")
    for v, r in sorted(table.items()):
        if v or any(sum(r[k].values()) for k in ("hit", "held", "changed")):
            out.append(f"  {v or 'none':>4} | {r['times']:>5} | " + " | ".join(f"{r[k]['A']} / {r[k]['B']}" for k in ("meant", "hit", "held", "changed"))
                       + ("  (whole arena)" if v in arena else ""))
    known = sum(1 for _, r in rows if r[2]) / len(rows)
    reached = {n: sum(r[k][n] for r in table.values() for k in ("hit", "held", "changed")) for n in "AB"}
    out.append(f"whom he goes for was known {known:.0%} of the time; hits, holds and costumes: Host {reached['A']}, Client {reached['B']}, {unknown} with no known target")
    if faults:
        out += ["FAIL: " + f for f in faults[:8]] + ([f"  and {len(faults) - 8} more"] if len(faults) > 8 else [])
        return False
    kinds = len(table) - 1
    if kinds < 4 or known < 0.5 or not all(reached.values()):
        out.append(f"SETUP FAILURE: {kinds} different moves (4 wanted), his target known {known:.0%}, or a player he never reached")
        return False
    return True


t.SCENARIOS.update({f.__name__: f for f in (down_big_move, boss_each_move)})
if __name__ == "__main__":
    sys.exit(t.main())
