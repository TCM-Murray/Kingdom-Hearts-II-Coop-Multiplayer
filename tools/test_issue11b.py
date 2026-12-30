"""The benches of GitHub issue 11's second list (session 130): each scenario's text says what it shows and what PASS means.

    py tools/test_issue11b.py <scenario> --slot 59 [--case <name>] [test_extra_copy.py's options]
The World Map's two ships (5.60, 5.61): py tools/test_gummi_menu.py ships
"""
import math, os, re, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_issue11 as i11  # noqa: E402  (also takes --case out of the arguments)
import test_extra_copy as t  # noqa: E402
from test_extra_copy import bench, find, head, load_both, peek, read_u  # noqa: E402
import vpad  # noqa: E402

CASE = i11.CASE
MOTION, STAR, FLAGS, PARENT, WEAPONS, TURN = 0x180, 0xD70, 0x9B8, 0x6A0, 0xD60, 0x680
EULER = 8
FORM = 0x9ACDD4


def f32(c, x):
    return struct.unpack("<f", peek.read(c.game.h, x, 4))[0]


def warp(copies, w, r, p1=0xFFFF, p2=0xFFFF, p3=0xFFFF, kind=0):
    """The host's room jump, asked with that kind of move (0 only moves; 1 and 2 end a form and refill; 3 refills)."""
    time.sleep(0.5)  # right after another one's release the host still sees the friend between rooms, and nobody waits
    m = {c.name: c.mark() for c in copies}
    bench.debug("A", 12, w, r, 0, kind, p1, p2, p3, 0, fmt="<IiBBBBHHHH")
    bench.wait(f"both in {w:02X}/{r:02X}", lambda: all(c.room() == (w, r) and c.game.sora() and find(c.since(m[c.name]), "load barrier")
                                                        for c in copies), 90, copies)
    return m


def sampler(stop, fn, rows, gap=0.008):
    def run():
        while not stop.is_set():
            try:
                rows.append((i11.clock(), fn()))
            except (OSError, TypeError, struct.error):
                pass
            time.sleep(gap)
    threading.Thread(target=run, daemon=True).start()


def roll(copies, a, out):
    """1.512: Sephiroth's opening attack (04/01, 4B) against a Client who does nothing but Dodge Roll, the Host out of his way;
    --seconds of fight a round, --pick rounds. Counted: his catches decided in the Host's game while the Client's own Sora
    couldn't be hit (one trip earlier). PASS = none, and his script was told 'safe' at least once. Run it with GOD=0 and --hp."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    growth = range(0x234, 0x238)
    out.append(f"Dodge Roll switched on: {[t.equip_limits(c, (1,), growth) for c in copies]} (0 = it was on, or the save has none)")
    t.HpKeeper(copies)
    rows, stop = [], threading.Event()
    sampler(stop, lambda: (read_u(friend, head(friend) + MOTION, 4), f32(friend, head(friend) + STAR)), rows)
    m, rolls = {c.name: c.mark() for c in copies}, 0
    for n in range(a.pick or 4):
        warp(copies, 4, 1, 0x4B, 0x4B, 0x4B)
        end = time.time() + 22
        while time.time() < end:
            i11.alive_or_fail(copies)
            rolls += 1
            side = 1.0 if rolls % 2 else -1.0
            friend.game.pad.send(btn=0x8000, lx=side, ms=70)
            friend.game.pad.send(lx=side, ms=330)
        if n % 2:  # back to an empty room now and then: the same room again would be 'the host starts over'
            warp(copies, 4, 6)
    stop.set()
    rolled = [r for r in rows if r[1][0] == 209]
    safe = [r for r in rows if r[1][1] > 0]
    if not rolled:
        out.append("SETUP FAILURE: the Client never rolled (motion 209)")
        return False
    hl = host.since(m["A"])
    catches = [i11.at(l) for l in hl if "N_HB630's grab motion on the copy sent" in l]
    told = [l for l in hl if "answered yes, it waits" in l and "friend's Sora" in l]

    def was_safe(at):  # the Client's own Sora in the 60 ms before (the bench link's trip and a frame)
        w = [r[1][1] for r in rows if at - 0.06 <= r[0] <= at - 0.02]
        return bool(w) and min(w) > 0
    bad = [c for c in catches if was_safe(c)]
    out.append(f"rolls pressed {rolls}, samples rolling {len(rolled)}, untouchable {len(safe)} of {len(rows)}; his catches of the Client "
               f"{len(catches)}, of them while it was untouchable {len(bad)}; his script told 'safe' {len(told)} line(s)")
    out += ["   A " + l[:170] for l in told[:4]]
    if not catches and not told:
        out.append("SETUP FAILURE: he never went for the Client")
        return False
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad and bool(told)


def strike_tilt(copies, a, out):
    """1.513: the --by player in Limit Form throws Strike Raid; read in both games while the Keyblade flies: is its turn 'three
    angles' (+0x9B8 bit 3), and which. PASS = on in both games in 9 of 10 samples, and the watcher's angles are ones the
    thrower's had. Screenshots of both windows in the summary folder for the look."""
    doer, watcher = (copies[1], copies[0]) if a.by == "B" else (copies[0], copies[1])
    t.fx_room(copies, a, out)
    form = t.drive_form(doer, [3])
    if form != 3:
        out.append(f"SETUP FAILURE: {doer.name} is in form {form}, not Limit Form")
        return False
    time.sleep(4)
    copy = t.copy_actor(watcher)
    t.LIMIT_SPECIALS = {0x2C0: "Strike Raid"}

    def flying(c, body):
        w = read_u(c, body + WEAPONS, 8)
        if not w or read_u(c, w + PARENT, 4):
            return None
        return bool(read_u(c, w + FLAGS, 4) & EULER), struct.unpack("<3f", peek.read(c.game.h, w + TURN, 12))
    rows, stop = {doer.name: [], watcher.name: []}, threading.Event()
    sampler(stop, lambda: flying(doer, head(doer)), rows[doer.name])
    sampler(stop, lambda: flying(watcher, copy), rows[watcher.name])
    t.limit_specials(copies, doer, "host" if doer is copies[0] else "friend", {}, out)
    stop.set()
    on, turns = {}, {}
    for name, r in rows.items():
        fly = [v for _, v in r if v]
        on[name], turns[name] = (sum(v[0] for v in fly), len(fly)), [v[1] for v in fly if v[0]]
    out.append(f"samples in flight with 'three angles' on: the thrower {doer.name} {on[doer.name]}, the watcher {watcher.name} {on[watcher.name]}")
    if on[doer.name][1] < 20:
        out.append("SETUP FAILURE: no throw seen in the thrower's own game")
        return False
    if not on[doer.name][0]:
        out.append("REPRODUCED: the thrown Keyblade isn't turned in the thrower's own game either "
                   f"({len(find(doer.since(0), 'effect call 8/2 not run'))} log lines of ours blocking the call)")
        return False
    if on[watcher.name][1] < 20:
        out.append("SETUP FAILURE: the watcher's Keyblade never left the hand")
        return False
    near = [min(max(abs(p - q) for p, q in zip(v, u)) for u in turns[doer.name]) for v in turns[watcher.name][::5]]
    same = sum(d < 0.05 for d in near)
    out.append(f"the watcher's angles found among the thrower's: {same} of {len(near)}")
    return on[watcher.name][0] >= 0.9 * on[watcher.name][1] and bool(near) and same >= 0.9 * len(near)


SOLO = 0x26C


def solo_trinity(copies, a, out):
    """1.514: a boss Sora fights with nobody along (Data Xemnas 12/13; --warp for another, hex, as Barbossa's 10,A,3C,3C,3C with Jack
    Sparrow), Trinity's ability on: the --by player uses the solo Trinity (command 0x26C) and taps Triangle. PASS = it was in the
    list, started, and Break (0x26D) or Stop (0x274) ran; REPRODUCED = not in the list, or Break offered and never run."""
    doer = copies[1] if a.by == "B" else copies[0]
    load_both(copies, a.slot, a.room)
    out.append(f"Limit abilities switched on {[t.equip_limits(c, (1, 2, 3, i11.RECORD)) for c in copies]}")
    w = [int(x, 16) for x in (a.warp or "12,13,61,61,61").split(",")]
    warp(copies, *w[:5])
    time.sleep(12)
    out.append(f"along with {doer.name}: {[n for _, n in bench.actors(doer) if n.startswith(('P_EX02', 'P_EX03', 'P_CA', 'P_BB'))]}")
    m = doer.mark()
    if not doer.game.sora():
        out.append(f"SETUP FAILURE: {doer.name} has no Sora in {doer.room()}")
        return False
    for _ in range(8):  # refused while a hit has him down, as in the normal game: then again
        if not t.open_limits(doer, SOLO):
            cmds = t.menu_page(doer)[1]
            out.append(f"{'SETUP FAILURE' if 0x51 in cmds else 'REPRODUCED'}: {doer.name}'s Limit list has no {SOLO:#x}: {[hex(x) for x in cmds]}")
            return False
        doer.game.pad.run(["tap", "cross", "wait", "300"])
        if find(doer.since(m), "our Limit started"):
            break
    end = time.time() + 40
    while time.time() < end and not find(doer.since(m), "our Limit's end ran"):
        i11.alive_or_fail(copies)
        doer.game.pad.run(["tap", "triangle", "wait", "120"])
    time.sleep(3)
    lines = doer.since(m)
    started = find(lines, "our Limit started")
    ended = find(lines, "our Limit's end ran")
    no = [l for l in lines if re.search(r"menu: Limit 0x26c (greyed|refused)", l, re.I)]
    offered = find(lines, "slot 1 override command 621")  # Break, on Triangle
    ran = [l for l in lines if re.search(r"menu: command 0x2(6d|74) \(type 0x51\) executed on .* -> ok", l)]
    took = i11.at(ended[0]) - i11.at(started[0]) if started and ended else 0
    out.append(f"{doer.name}: started {bool(started)}, Break offered {bool(offered)}, follow-ups run {len(ran)}, Limit motions "
               f"{len(find(lines, 'trap_limit_motion_start('))}, over after {took:.1f} s, crash {[c.crash for c in copies if c.crash] or '-'}")
    out += ["   " + l[:180] for l in (no + ran)[:8]]
    if not started or not offered:
        out.append("REPRODUCED: greyed or refused with nobody along" if no else
                   "SETUP FAILURE: the solo Trinity never " + ("offered Break" if started else "started"))
        return False
    out.append("not reproduced" if ran else "REPRODUCED")
    return bool(ran) and all(c.alive() and not c.crash for c in copies)


def solo_offer(copies, a, out):
    """1.514's question, one copy without co-op's copy: does the game itself offer the solo Trinity to a Sora with nobody
    along (Data Xemnas, 12/13)? PASS = the question is answered; the answer is in the text."""
    (one,) = copies
    load_both(copies, a.slot, a.room)
    out.append(f"Limit abilities switched on {t.equip_limits(one, (1, 2, 3))}")
    w = [int(x, 16) for x in (a.warp or "12,13,61,61,61").split(",")]
    bench.debug("A", 12, w[0], w[1], 0, 0, w[2], w[3], w[4], 0, fmt="<IiBBBBHHHH")
    bench.wait("there", lambda: one.room() == (w[0], w[1]) and one.game.sora(), 90, copies)
    time.sleep(12)
    party = [n for _, n in bench.actors(one) if n.startswith("P_EX0")]
    got = t.open_limits(one, SOLO)
    p, cmds = t.menu_page(one)[:2]
    bench.screenshot(one.hwnd, os.path.join(t.OUT, "solo_offer.png"))
    m = one.mark()
    if got:
        one.game.pad.run(["tap", "cross", "wait", "2500"])
    motion = read_u(one, head(one) + MOTION, 4)
    out.append(f"party actors {party}; the list {[hex(x) for x in cmds]}; the solo Trinity there {got}; motion after the press {motion}; "
               f"started {bool(find(one.since(m), 'our Limit started'))}")
    return one.alive() and not one.crash


def pillars(copies, a, out):
    """1.515: Sephiroth (04/01, 4B), both players attack him: how long each of his effects stood in the Client's game before its
    first place (the log's own line). PASS = his pillars (effect 4) and spheres (2) all within 17 ms (one frame)."""
    host, friend = copies
    m = friend.mark()
    a.warp, a.settle, a.seconds = "4,1,4B,4B,4B", 1, a.seconds if a.seconds != 420 else 75
    ok = t.room_smoke(copies, a, out)
    late = {}
    for l in friend.since(m):
        if k := re.search(r"world mirror: (N_HB630|B_EX360) effect (\d+): its first place (\d+) ms after", l):
            late.setdefault((k[1], int(k[2])), []).append(int(k[3]))
    for k, v in sorted(late.items()):
        out.append(f"{k[0]} effect {k[1]}: {len(v)} placed, the wait {min(v)} to {max(v)} ms, over a frame {sum(x > 17 for x in v)}")
    his = [x for k, v in late.items() if k[0] == "N_HB630" and k[1] in (2, 4, 33) for x in v]
    if not his:
        out.append("SETUP FAILURE: none of his pillars, spheres or meteors was placed")
        return False
    out.append("REPRODUCED" if any(x > 17 for x in his) else "not reproduced")
    return ok and not any(x > 17 for x in his)


def form_door(copies, a, out):
    """1.516: the Host in Valor, the Client in Wisdom Form, both at 20 HP; the Host's room jump asks for a move of kind 1, 0, 3,
    then 12 (a cup's start). PASS = after each, the Client's game did what the Host's did: the form ended or kept, HP full or not. GOD=0."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    warp(copies, 4, 6)
    time.sleep(3)
    ok, reverted = True, False
    for kind, room in ((1, (4, 0x0A)), (0, (4, 6)), (3, (4, 0x0A)), (12, (4, 6))):
        took = []
        for c, f in ((host, 1), (friend, 2)):
            took.append(read_u(c, c.game.base + FORM, 1) or t.drive_form(c, [f]))
            time.sleep(4)
        for c in copies:
            t.write_mem(c, read_u(c, head(c) + 0x5C0, 8), struct.pack("<i", 20))
        time.sleep(0.3)
        warp(copies, *room, kind=kind)
        time.sleep(4)
        got = {}
        for c in copies:
            sheet = read_u(c, head(c) + 0x5C0, 8)
            hp, most = struct.unpack("<ii", peek.read(c.game.h, sheet, 8))
            got[c.name] = (read_u(c, c.game.base + FORM, 1) != 0, hp > 0.9 * most)
        same = got["A"] == got["B"]
        reverted |= kind == 1 and not got["A"][0]
        ok &= same and took == [1, 2]
        out.append(f"kind {kind}: forms before {took}; after (still in the form, HP full): Host {got['A']}, Client {got['B']}: {'same' if same else 'DIFFERENT'}")
    if not reverted:
        out.append("SETUP FAILURE: kind 1 didn't end the Host's own form")
        return False
    return ok


def jump_gaps(charges, seen):
    """The spans (start, length) of over two frames in which the Client had charges for 0.5 s and more and its button wasn't Jump.
    charges: [(time, count)] from the Host's log; seen: [(time, is it Jump)], about 100 a second."""
    gaps, start, last = [], None, None
    for at, up in seen + [(1e9, True)]:
        now = [n for when, n in charges if when <= at]
        had = now and now[-1] > 0 and all(n > 0 for when, n in charges if at - 0.5 <= when <= at)
        had = had and next((n for when, n in reversed(charges) if when <= at - 0.5), 0) > 0
        if had and not up:
            start, last = start or at, at
        elif start:
            if last - start > 0.034:
                gaps.append((start, last - start))
            start = None
    return gaps


def jump_ends(lines):
    """Each flight (253) of this game's own Sora that no Jump follows: (its start, its first motion after it by its own game or
    None, the held stream's end or None), seconds of the day. The Client's flight starts at the Host's call, the Host's at his script's."""
    got, start = [], None
    for l in lines:
        if re.search(r"ran the host's grab motion on our Sora with our B_EX130\S* \((252|254)", l) or \
           re.search(r"trap_obj_motion_capture\(\S+ P_EX100#\w+, 25[24],", l):
            start = None
            if got and got[-1][2] is None:  # the next Jump took him again: no let go of this one
                got[-1][2] = 0
        elif re.search(r"ran the host's grab motion on our Sora with our B_EX130\S* \(253", l) or re.search(r"trap_obj_motion_capture\(\S+ P_EX100#\w+, 253,", l):
            start = i11.at(l)
        elif start and re.search(r"we used command 647 of our B_EX130", l):  # the grab lines stop after 36: 0.7 s to the flight
            start = i11.at(l) + 0.7
        elif start and (k := re.search(r"blend log: our Sora motion 253 -> (\d+)", l)):
            got.append([start, i11.at(l), None])
            start = None
        elif "held stream ended" in l:
            if start:  # the Host's let go came first: it ended the flight
                got.append([start, None, i11.at(l)])
                start = None
            elif got and got[-1][2] is None:
                got[-1][2] = i11.at(l)
    return got


def jump_blasts(lines):
    """1.528: each blast at the end of a Jump on Xaldin (attack 582), from the Host's lines: (time, whose Jump set it off, whose
    attack it is or None if that line is past the log's cap, that Jump's own swing landed, the blast landed)."""
    who = lambda model: "Client" if "RX" in model else "Host"
    made = [(i11.at(l), who(k[1])) for l in lines if (k := re.search(r"trap_attack_new\((P_EX100\w*)#\w+, 582,", l))]
    hits = [(i11.at(l), "Host" if k[1] == "our Sora" else "Client") for l in lines
            if (k := re.search(r" hit: B_EX130\S* \S+ -\d+, attacker (our Sora|the Sora copy)", l))]
    rows = []
    for l in lines:
        if k := re.search(r"trap_attack_set_obj_pax\(\S+, (P_EX100\w*)#\w+\) by B_EX130", l):
            n, by = i11.at(l), who(k[1])
            rows.append((n, by, next((o for x, o in made if abs(x - n) < 0.004), None),
                         any(o == by and 0.02 < n - x < 0.2 for x, o in hits), any(abs(x - n) <= 0.02 for x, _ in hits)))
    return rows


def double_jump(copies, a, out):
    """1.517: Data Xaldin (05/0F, 61), the Client beside him: Triangle alone (Learn: 6 to 8 per lance attack, F1212) until it has
    5 Jumps, then Cross alone until they're gone, and again (your word 2026-12-29); --case both: the Host too. PASS = the Client's Jump button never gone while it has charges (your word 2026-12-29), a Jump right after another at
    most 1.6 s later (the Host's own Sora: 1.34 s, F1761; plus the lag), and no leap (252) started again within its own take-off.
    Whoever jumps is locked on to Xaldin with R1 (your ask 2026-12-29), so the Jump comes down on him.
    After every other row of Jumps Cross goes on for 2.5 s (Attack), after the rest nobody presses for 2.5 s: 1.526, PASS = our
    Sora is held no more than 0.1 s once its own attack started, and its hits then count.
    --case both, 1.528 (your pick 2026-12-29): both may be in a Jump at once. PASS = their flights overlap 3 times and more, none
    of either is cut under 0.7 s, no press of one waits for the other's Jump, and in the Host's game both players' hits land on him
    in overlapping flights, and each blast is the attack of the player whose Jump set it off. Both start their row of Jumps at the
    same moment (your word 2026-12-29). The old version: REPRODUCED by the presses that waited."""
    host, friend = copies
    m, fm, seen, done = host.mark(), friend.mark(), [], threading.Event()
    a.warp, a.near, a.seconds = "5,F,61,61,61", "B_EX130_LV99", a.seconds if a.seconds != 420 else 100
    a.keys, a.host_keys, a.near_both = "wait,500", "wait,500", CASE == "both"  # the presses: press() below, over these
    stock, spending, aimed, downs = {host.name: 0, friend.name: 0}, {}, {}, []
    flights = {host.name: [], friend.name: []}  # each game's own player in the flight (253): [start, last look], seconds of the day

    def day():
        n = time.time()
        return (n - time.timezone + (3600 if time.localtime().tm_isdst else 0)) % 86400

    def fly(c):
        while not done.is_set():
            try:
                if read_u(c, head(c) + MOTION, 4) == 253:
                    n, f = day(), flights[c.name]
                    if f and n - f[-1][1] < 0.3:  # a look can come late; between two flights there is a take-off (252) of 0.5 s
                        f[-1][1] = n
                    else:
                        f.append([n, n])
            except (OSError, struct.error):
                pass
            time.sleep(0.008)

    def locked(c):  # R1's own lock (state 2) on him; as fight() of the Pete bench: a second R1 lets go of him
        menu = read_u(c, read_u(c, c.game.base + 0x2A171C8, 8) + 0xDC0, 8)
        foe = bench.actor_by_model(c, "B_EX130_LV99")
        return bool(foe and menu and read_u(c, menu + 0xBE8, 4) == 2 and bench.decode(c, read_u(c, menu + 0xBEC, 4)) == foe)

    def press(c):
        had, since, rows, tail, looked = 0, 0.0, 0, 0.0, 0.0
        while not done.is_set():
            if time.time() - looked > 0.4:
                looked = time.time()
                try:
                    on = locked(c)
                except (OSError, struct.error):
                    on = True  # between two rooms: no press
                aimed.setdefault(c.name, []).append(on)
                if not on:
                    c.game.pad.override = vpad.buttons("r1")
                    time.sleep(0.05)
                    c.game.pad.override = 0
                    time.sleep(0.03)
            n = stock[c.name]
            if had and not n and spending.get(c.name):  # the last one is under way
                rows, tail = rows + 1, time.time() + 2.5
            if n != had:
                had, since = n, time.time()
            after = time.time() < tail
            ready = min(stock.values()) >= 4 if CASE == "both" else n >= 5
            spending[c.name] = after or n > 0 and (spending.get(c.name) or ready or time.time() - since > 12)
            a.near = None if any(spending.values()) else "B_EX130_LV99"  # not put beside him again in the middle of a leap
            for b in (0 if after and rows % 2 == 0 else vpad.buttons("cross" if spending[c.name] else "triangle"), 0):
                c.game.pad.override = b
                time.sleep(0.025)
        c.game.pad.override = None

    def count():  # the Host's own words on both stocks
        rest = ""
        with open(host.log, encoding="utf-8", errors="replace") as fh:
            fh.seek(0, os.SEEK_END)
            while not done.is_set():
                *new, rest = (rest + fh.read()).split("\n")
                for l in new:
                    if k := re.search(r"counts ours (\d+), the friend's (\d+) \(kSoraStocks", l):
                        stock[host.name], stock[friend.name] = int(k[1]), int(k[2])
                time.sleep(0.01)

    def watch():
        while not done.is_set():
            try:  # the shown page's first row (Cross): slot 0's own record is emptied at each menu tick's end (exe+0x3B20B0)
                up = t.menu_cmds(friend)[1][:1] == [647]
                n = time.time()
                if read_u(friend, head(friend) + MOTION, 4) == 253 and (foe := bench.actor_by_model(friend, "B_EX130_LV99")):
                    p, q = t.actor_pos(friend, head(friend)), t.actor_pos(friend, foe)
                    d = ((p[0] - q[0]) ** 2 + (p[2] - q[2]) ** 2) ** 0.5
                    if downs and n - downs[-1][0] < 0.5:
                        downs[-1] = [n, min(d, downs[-1][1])]
                    else:
                        downs.append([n, d])
                seen.append(((n - time.timezone + (3600 if time.localtime().tm_isdst else 0)) % 86400, up))
            except (OSError, struct.error):
                pass
            time.sleep(0.008)
    ths = [threading.Thread(target=watch, daemon=True), threading.Thread(target=count, daemon=True)]
    ths += [threading.Thread(target=press, args=(c,), daemon=True) for c in (copies if CASE == "both" else [friend])]
    ths += [threading.Thread(target=fly, args=(c,), daemon=True) for c in copies]
    begin = time.time()

    def later():  # once both are in his room: Triangle in the menus before that would do other things
        while host.room() != (5, 0xF) or friend.room() != (5, 0xF) or not friend.game.sora():
            if done.wait(0.5) or time.time() - begin > 240:
                return
        for th in ths:
            th.start()
    starter = threading.Thread(target=later, daemon=True)
    starter.start()
    try:
        ok = t.room_smoke(copies, a, out)
    finally:
        done.set()
        for c in copies:
            c.game.pad.override = None
    starter.join()
    for th in ths:
        if th.ident:
            th.join()
    out.append(f"the most Jumps the Client held at once: {max((int(k[1]) for l in host.since(m) if (k := re.search(r"the friend's ([0-9]+) .kSoraStocks", l))), default=0)}")
    leaps, again, early, charges, hosts, last, cut = [], [], 0, [], 0, None, []
    for l in host.since(m):
        if k := re.search(r"counts ours \d+, the friend's (\d+) \(kSoraStocks", l):
            charges.append((i11.at(l), int(k[1])))
        if "the friend used command 647" in l:
            if leaps and i11.at(l) - leaps[-1] < 0.6:
                again.append(l[:12])
            leaps.append(i11.at(l))
        early += "its Sora still leaps from the last one" in l
        hosts += "spend by our Sora" in l
        if k := re.search(r"(our own|the friend used) command 647 o", l):  # the slash is over 1.2 s after the press (F1761)
            if last and last[0] != k[1] and i11.at(l) - last[1] < 1.3:
                cut.append(l[:12])
            last = (k[1], i11.at(l))
    gaps = jump_gaps(charges, [x for x in seen if charges and x[0] <= charges[-1][0]])  # the Host logs the first 80 lines of counts only
    chain = sorted(y - x for x, y in zip(leaps, leaps[1:]) if y - x < 2.5)
    out.append(f"the Client's Jumps {len(leaps)}, the Host's {hosts}; started again within a leap {len(again)} {again[:6]}; early presses refused {early}")
    out.append(f"the Client's button gone with charges left: {len(gaps)} times, {sum(g for _, g in gaps):.2f} s in all, the longest "
               f"{max((g for _, g in gaps), default=0):.2f} s, of {len(seen)} looks; Jump after Jump: {[round(c, 2) for c in chain]}")
    out.append(f"one player's Jump within 1.3 s of the other's: {len(cut)} {cut[:6]}")
    waited = len(find(host.since(m), "command 647 on B_EX130_LV99 dropped: a script holds the friend")) + len(
        find(friend.since(fm), "647 refused here, its count kept: the host's own holds him")) + len(
        [l for l in host.since(m) if re.search(r"the friend's command 647 on .* not run: a script holds our player", l)])
    mine, yours = (flights[c.name][:-1] for c in copies)  # the last one may be cut by the test's own end
    pairs = [(x, y) for x in mine for y in yours if min(x[1], y[1]) - max(x[0], y[0]) > 0.1]
    short = [(n, round(e - s, 2)) for n, f in (("Host", mine), ("Client", yours)) for s, e in f if e - s < 0.7]
    freed = find(host.since(m), "while it held the other player freed: no hook came")
    lands = {}
    for n, who, i in (("Host", "our Sora", 0), ("Client", "the Sora copy", 1)):
        at = [i11.at(l) for l in host.since(m) if re.search(rf" hit: B_EX130\S* \S+ -\d+, attacker {who} ", l)]
        lands[n] = sum(any(p[i][0] <= h <= p[i][1] + 0.3 for h in at) for p in pairs)
    out.append(f"1.528: flights: the Host {len(mine)}, the Client {len(yours)}; at the same time {len(pairs)}; under 0.7 s {short[:6]}; "
               f"freed in mid-air {len(freed)}; presses that waited for the other's Jump {waited}; of the shared flights, with a hit of the "
               f"Host's {lands['Host']}, of the Client's {lands['Client']}")
    blasts = jump_blasts(host.since(m))
    wrong = [f"{by}'s, made for the {own}" for _, by, own, _, _ in blasts if own and own != by]
    both_up = lambda n: any(max(x[0], y[0]) - 0.1 <= n <= min(x[1], y[1]) + 0.1 for x, y in pairs)
    shares = {k: [b[4] for b in blasts if b[3] and both_up(b[0]) == s] for k, s in (("shared", True), ("alone", False))}
    out.append(f"1.528: blasts {len(blasts)}; of the wrong player {len(wrong)} {wrong[:3]}; after a swing that landed, the blast landed too: "
               + ", ".join(f"{k} {sum(v)} of {len(v)}" for k, v in shares.items()))
    held, ends = jump_ends(friend.since(fm)), jump_ends(host.since(m))
    pinned = [round(e - a, 2) for _, a, e in held if a and e]
    hits = [i11.at(l) for l in find(friend.since(fm), "raw: sent whole to the host")]
    after = sum(any(x and x <= h < x + 1.5 for _, x, _ in held) for h in hits)
    out.append(f"locked on to him, share of looks: { {n: round(sum(v) / len(v), 2) for n, v in aimed.items()} }; how near to him each of "
               f"the Client's Jumps came: {[round(d) for _, d in downs]}")
    out.append(f"1.526: the Client held on after its own attack started, s: {pinned}; its hits sent to the Host in the 1.5 s after: {after}")
    out.append(f"       from the flight's start to free, s: the Client {[round((a or e) - g, 2) for g, a, e in held if a or e]}, the Host {[round(a - g, 2) for g, a, _ in ends if a]}")
    slow_end = bool(pinned) and max(pinned) > 0.1
    if len(leaps) < 3 or (not chain and CASE != "both") or not any(up for _, up in seen) or (CASE == "both" and not hosts):
        out.append("SETUP FAILURE: under 3 Jumps, none after another, or the Host never jumped (--case both)")
        return False
    slow = bool(chain) and chain[len(chain) // 2] > 1.7 + (0 if any("NET_SIM=30" in e for e in a.env) else 0.2)  # bench.py's own link is the slow one
    if CASE == "both" and not waited and len(pairs) < 3:
        out.append("SETUP FAILURE: under 3 flights at the same time, and nobody waited for the other")
        return False
    if CASE != "both" and not pinned:
        out.append("SETUP FAILURE: no attack after a last Jump (1.526)")
        return False
    apart = CASE == "both" and (waited or len(pairs) < 3 or short or freed or wrong or not all(lands.values()))
    out.append("REPRODUCED" if again or gaps or slow or apart or slow_end else "not reproduced")
    return ok and not again and not gaps and not slow and not apart and not slow_end


def cure_glow(copies, a, out):
    """1.518: each player casts Cure 5 times, first with Donald and Goofy there (04/06), then with nobody along (06/0D). Counted in
    the other game's effect log: the glow of the one who casts (entry 3) for each burst (entry 2) of that spell's file. PASS =
    exactly one for each cast, both ways, in both rooms. Needs --env KH2COOP_FX_LOG=1 --env KH2COOP_FX_LOG_MAX=4000."""
    load_both(copies, a.slot, a.room)
    ok = True
    for where in ("both companions", "nobody along"):
        if where == "nobody along":
            for c in copies:  # i11.underdrome's room and party, from the game we're in
                t.write_mem(c, c.game.base + 0x9A98B0 + 0x3534 + 4 * 6 + 1, bytes([0x12, 0x12]))
            warp(copies, 0x06, 0x0D, 0, 0, 0)
        else:
            warp(copies, 4, 6)
        time.sleep(3)
        for doer, watcher in (copies, copies[::-1]):
            slot = next((i for i in range(6) for d in [read_u(doer, doer.game.base + 0x2A23A80 + 0x50 * i + 0x48, 8)]
                         if d and read_u(doer, d + 0x26, 2) in (0x34, 0x7D, 0x7E)), None)
            if slot is None:
                out.append(f"SETUP FAILURE: {doer.name} has no Cure")
                return False
            m, per = watcher.mark(), []
            for _ in range(5):
                k = watcher.mark()
                i11.full_mp(doer)
                bench.debug(doer.name, 14, slot)
                time.sleep(3)
                i11.alive_or_fail(copies)
                fx = [(int(g[1]), g[2], "by P_EX100" in l) for l in watcher.since(k)
                      if (g := re.search(r"fx: #\d+ entry (\d+) .*instance other.*PAX (\S+?);", l))]
                cure = {p for e, p, script in fx if e == 2 and script}  # the spell's file: its burst comes from the copy's own script
                per.append((sum(e == 2 and p in cure for e, p, _ in fx), sum(e == 3 and p in cure for e, p, _ in fx)))
            cast = len(find(watcher.since(m), "spell 0x"))
            good = all(b == 1 and g == 1 for b, g in per)
            ok &= good
            out.append(f"{where}: {doer.name} casts, {watcher.name} sees (burst, caster's glow) {per}; casts played {cast}: {'right' if good else 'WRONG'}")
    return ok


def once_more_freeze(copies, a, out):
    """1.511: Sephiroth's opening attack (04/01, 4B) catches a Client who has Second Chance and Once More and little HP, so each
    hit after he lets go is cut to 0; --pick rounds. Counted: how long the Client then stays in one knockback motion (16-19)
    on one spot after the last hit. PASS = never 1.5 s, in at least one catch of that kind. Run it with GOD=0. On 0.1.1 it freezes."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    stats = lambda c: read_u(c, head(c) + 0x5C0, 8)
    hp = lambda c, v: t.write_mem(c, stats(c), struct.pack("<i", v))
    rows, stop, held = [], threading.Event(), [0.0]
    sampler(stop, lambda: (read_u(friend, head(friend) + MOTION, 4), peek.read(friend.game.h, head(friend) + 0x70, 12)), rows)

    def keep():  # both full; the Client 12 HP from 0.15 s into the hold (his big hit is over, his small ones not begun), for 5 s
        while not stop.is_set():
            try:
                x = i11.clock()
                if rows and rows[-1][1][0] == 254:
                    held[0] = held[0] if x - held[0] < 5 else x
                hp(host, read_u(host, stats(host) + 4, 4))
                if x - held[0] >= 5:
                    hp(friend, read_u(friend, stats(friend) + 4, 4))
                    s = stats(friend)
                    t.write_mem(friend, s + 0x1DC, struct.pack("<I", read_u(friend, s + 0x1DC, 4) | 1 << 31))
                    t.write_mem(friend, s + 0x1E0, struct.pack("<I", read_u(friend, s + 0x1E0, 4) | 1))
                elif x - held[0] >= 0.15 and held[1:] != [held[0]]:
                    held[1:] = [held[0]]
                    hp(friend, 12)
            except (OSError, TypeError, struct.error, bench.Failed):
                pass
            time.sleep(0.02)
    threading.Thread(target=keep, daemon=True).start()
    m = friend.mark()
    for n in range(a.pick or 5):
        warp(copies, 4, 1, 0x4B, 0x4B, 0x4B)
        end = time.time() + 14
        while time.time() < end:
            i11.alive_or_fail(copies)
            time.sleep(0.2)
        warp(copies, 4, 6)
    stop.set()
    fl = friend.since(m)
    cut = [i11.at(l) for l in fl if "Once More: lethal" in l and "trimmed to 0" in l]
    knocks = [i11.at(l) for l in fl if "hit reaction: the host's hit" in l]
    seen, worst = 0, 0.0
    for go in (i11.at(l) for l in fl if "held stream ended" in l):
        zero = [x for x in cut if go < x < go + 1.5]
        if not zero or not [x for x in knocks if go - 1 < x <= go]:
            continue  # another kind of catch: he was hit after it, or no knockback was played while he was held
        seen += 1
        w = [r for r in rows if zero[-1] <= r[0] <= zero[-1] + 6]
        moved = lambda r: r[1][0] != w[0][1][0] or max(abs(p - q) for p, q in zip(*(struct.unpack("<3f", v[1][1]) for v in (r, w[0])))) > 5
        still = next((r[0] - w[0][0] for r in w if moved(r)), 6.0) if w and 16 <= w[0][1][0] <= 19 else 0.0
        worst = max(worst, still)
        out.append(f"let go at {go:.2f}: {len(zero)} hits cut to 0 after it, {len([x for x in knocks if go < x < go + 1.5])} knockbacks played; "
                   f"then motion {w[0][1][0] if w else '?'} on one spot for {still:.1f} s")
    if not seen:
        out.append("SETUP FAILURE: no catch whose later hits were cut to 0")
        return False
    out.append("REPRODUCED" if worst >= 1.5 else "not reproduced")
    return worst < 1.5


def meteor_down(copies, a, out):
    """1.519: Sephiroth (04/01, 4B) starts Meteor (the dev act), then the player he aims it at goes down. Read in the Host's game:
    whom the target that Meteor saved points at until 5 s after. PASS = the player still up from 0.5 s after the Host knew, with
    at least 10 meteors made by then. Run it with GOD=0."""
    import kh2cmd
    host, friend = copies
    load_both(copies, a.slot, a.room)
    stats = lambda c: read_u(c, head(c) + 0x5C0, 8)
    down, stop = [], threading.Event()

    def keep():  # both full until the test's own hit; from then on the one still up
        while not stop.is_set():
            for c in copies:
                try:
                    if c not in down:
                        t.write_mem(c, stats(c), struct.pack("<i", read_u(c, stats(c) + 4, 4)))
                except (OSError, TypeError, struct.error, bench.Failed):
                    pass
            time.sleep(0.02)
    threading.Thread(target=keep, daemon=True).start()
    warp(copies, 4, 1, 0x4B, 0x4B, 0x4B)
    bench.wait("Sephiroth", lambda: bench.actor_by_model(host, "N_HB630"), 60, copies)
    slot, m, reply = 0, host.mark(), "never asked"
    for n in range(5):  # first his opening attack, and maybe a Meteor of his own
        if n:
            reply = kh2cmd.query(bench.COPIES["A"]["debug"], f"act {bench.actor_by_model(host, 'N_HB630'):x} atk_meteor")
        end = time.time() + (6 if n else 14)
        while time.time() < end and not slot:
            i11.alive_or_fail(copies)
            block = 0  # the memory his script gave the attack it starts: its target is in there (the log skips repeated 1/131 lines)
            for l in host.since(m):
                if k := re.search(r"trap_memory_alloc\(68\) = exe\+0x([0-9A-F]+) by N_HB630", l):
                    block = int(k[1], 16)
                elif "trap_magic_start_thread(7488" in l and block:
                    at = [bench.decode(host, read_u(host, host.game.base + block + i, 4)) - host.game.base for i in range(0, 68, 4)]
                    slot = next((v for v in at if 0 <= v - 0x2A163F0 < 20 * 144 and (v - 0x2A163F0) % 20 == 0), 0)
                    block = 0
            time.sleep(0.05)
        if slot:
            break
    if not slot:
        out.append(f"SETUP FAILURE: no Meteor (act atk_meteor: {reply})")
        stop.set()
        return False
    aimed = lambda: bench.decode(host, read_u(host, host.game.base + slot, 4))
    copy = t.copy_actor(host)
    first = aimed()
    if first not in (head(host), copy):
        out.append(f"SETUP FAILURE: Meteor aims at neither player ({first:x})")
        stop.set()
        return False
    hit = host if first == head(host) else friend
    up = copy if hit is host else head(host)
    down.append(hit)
    knew = 0.0
    end = time.time() + 6
    while not knew and time.time() < end:  # at 1 HP the next meteor does it (a test's own hit on the Client is dropped: the Host's game decides)
        t.write_mem(hit, stats(hit), struct.pack("<i", 1))
        time.sleep(0.1)
        knew = next((i11.at(l) for l in host.since(m) if "down in a mission" in l), 0.0)
    rows = []
    while knew and i11.clock() < knew + 5:
        i11.alive_or_fail(copies)
        rows.append((i11.clock() - knew, aimed()))
        time.sleep(0.02)
    stop.set()
    made = [i11.at(l) - knew for l in host.since(m) if "trap_attack_new(N_HB630" in l and ", 1635," in l]
    after = [x for x in made if x > 0.5]
    late = [who for s, who in rows if s > 0.5]
    out.append(f"Meteor aimed at {hit.name}, who then went down: {bool(knew)}; meteors made {len(made)}, from 0.5 s after it {len(after)}; "
               f"its target then: the player still up in {sum(w == up for w in late)} of {len(late)} samples")
    if not knew or len(after) < 10:
        out.append("SETUP FAILURE: he wasn't down, or under 10 meteors came after it")
        return False
    good = all(w == up for w in late)
    out.append("not reproduced" if good else "REPRODUCED")
    return good


def pit(copies, a, out):
    """1.523: the Postern (04/06, save 59's room): the Client drops into the hole that leads to the Cavern, the Host stays away: once,
    again in the same visit (the game asks for the exit only the first time), and with the stick held. PASS = each time it stands on
    the ground above within 4 s and stays there 3 s; then the Host drops in, and both are in the Cavern (04/15)."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    if friend.room() != (4, 6):
        warp(copies, 4, 6)
    place = lambda c, x, y, z: bench.debug(c.name, 15, x, y, z, fmt="<Iifff")
    good, m = True, friend.mark()
    for n, what in enumerate(("first drop", "second drop", "third, stick held")):
        place(friend, 1350.0, -300.0, -250.0)
        time.sleep(2)
        ground, k = friend.game.sora(), friend.mark()
        place(friend, 1700.0, -300.0, -270.0)
        if n == 2:
            threading.Thread(target=lambda: friend.game.pad.send(ly=1.0, ms=2500), daemon=True).start()
        ys, end = [], time.time() + 7
        while time.time() < end:
            i11.alive_or_fail(copies)
            ys.append((time.time(), (friend.game.sora() or ground)[1]))
            time.sleep(0.02)
        lowest, last = max(y for _, y in ys), [y for x, y in ys if x > end - 3]
        back = max(last) < ground[1] + 100
        out.append(f"{what}: from the ground at {[round(v) for v in ground[:3]]} it fell to y {lowest:.0f}; its last 3 s at y {min(last):.0f} to "
                   f"{max(last):.0f}; put back {len(find(friend.since(k), 'at the bottom of a pit'))} times")
        if lowest < ground[1] + 250 or (n == 0 and not find(friend.since(m), "refused our own move to world 0x04 room 0x15")):
            out.append("SETUP FAILURE: the Client didn't fall into the exit")
            return False
        good &= back
        if not back:
            break
    out.append("not reproduced" if good else "REPRODUCED")
    place(host, 1700.0, -300.0, -270.0)
    bench.wait("both in the Cavern (04/15)", lambda: all(c.room() == (4, 0x15) and c.game.sora() for c in copies), 60, copies)
    out.append("then the Host dropped in: both in 04/15")
    return good


LOOKS = {"luxord_look": (0x12, 0x0E, 101, "B_EX150_LV99", (9,))}  # room, programs, boss, the PAX entries that end with his motion


def roxas_look(copies, a, out):
    """Issue 11: 'Data Roxas didn't have his keyblade effects on client'. His fight (12/15 programs 99) with nobody doing anything,
    each window filmed for --seconds (default 60) to roxas_<copy>.mp4: your look, against `roxas_alone` (the same in a one-player
    game). Counted: the effects he makes, by entry, in each game, and how long his Keyblades' ribbons last (entries 15 and 16,
    TODO 1.524: they stay on his motion's list, actor+0x350, next = the handle at +0x44, until it ends). PASS = the Client makes at
    least 4 of 5 of the Host's of each, and the ribbons are there at least 0.7 times as long in all."""
    *fight, boss, entries = LOOKS.get(a.scenario, (0x12, 0x15, 99, "B_EX390", (15, 16)))
    marks = t.enter_boss(copies, *fight, boss, out)
    secs = a.seconds or 60
    films = [t.record_window(c, os.path.join(t.OUT, f"{a.scenario}_{c.name}.mp4"), secs) for c in copies]
    lives, stop = {c.name: [] for c in copies}, threading.Event()  # (made at, its address as the log writes it, how long)

    def ribbons(c):
        open_ = {}
        while not stop.is_set():
            now, got = i11.clock(), set()
            try:
                him = bench.actor_by_model(c, boss)
                fx = t.read_u(c, him + 0x350, 8) if him else 0
                while fx and len(got) < 32:
                    got.add((fx, t.read_u(c, fx + 0x30, 8)))  # +0x30: its part, another one once the memory is reused
                    fx = bench.decode(c, t.read_u(c, fx + 0x44))
            except OSError:
                pass
            for k in got - set(open_):
                open_[k] = now
            for k in set(open_) - got:
                lives[c.name].append((open_[k], k[0] & 0xFFFFFF, now - open_.pop(k)))
            time.sleep(0.004)
    for c in copies:
        threading.Thread(target=ribbons, args=(c,), daemon=True).start()
    for f in films:
        f.wait(secs + 30)
    stop.set()
    i11.alive_or_fail(copies)
    made, ribbon = [], {}
    for c in copies:
        n, ribbon[c.name] = {}, []
        for l in c.since(marks[c.name]):
            if g := re.search(r" fx: #\d+ entry (\d+) .*instance own (" + boss + r"|W_EX010_ROXAS_\w+)#", l):
                k = (g[2][-5:], int(g[1]))
                n[k] = n.get(k, 0) + 1
                if g[2] == boss and int(g[1]) in entries:
                    at, addr = i11.at(l), int(re.search(r" -> ([0-9A-F]+),", l)[1], 16)
                    ribbon[c.name].append(round(max((life for t0, fx, life in lives[c.name] if fx == addr and -0.05 < t0 - at < 0.3), default=0.0), 2))
        made.append(n)
        out.append(f"{c.name}: {dict(sorted(n.items()))}")
    if not made[0] or sum(ribbon["A"]) < 5:
        out.append(f"SETUP FAILURE: no effect of his seen, or hardly a ribbon in the Host's game ({ribbon['A']})")
        return False
    for n, v in ribbon.items():
        out.append(f"{n}: {len(v)} ribbons, there for {sum(v):.1f} s in all, each {v}")
    return (all(made[-1].get(k, 0) >= 0.8 * v - 1 for k, v in made[0].items())
            and sum(ribbon[copies[-1].name]) >= 0.7 * sum(ribbon["A"]))


def luxord_look(copies, a, out):
    """TODO 1.524's other side: Data Luxord (12/0E programs 101) starts effect 9 and then, in the same frame, the motion that ends it.
    PASS = roxas_look's rule, and those effects last no longer in the Client's game: 1.4 times the Host's at most, in all."""
    good = roxas_look(copies, a, out)
    all_ = {l[0]: float(g[1]) for l in out if (g := re.match(r"[AB]: \d+ ribbons, there for ([\d.]+) s", l))}
    return good and all_["B"] <= 1.4 * all_["A"] + 0.5


def roxas_alone(copies, a, out):
    """roxas_look in a one-player game: how he looks there."""
    return roxas_look(copies, a, out)


def facing_after(rows):
    """From samples (time, (motion, facing)): how far motion 252 turned it, how far it turned in the 1.5 s after, 252's length, and the
    motions after it that aren't standing, running or falling. None without 252 or anything after it."""
    turn = lambda x, y: abs(math.degrees(math.remainder(x - y, 2 * math.pi)))
    k = [i for i, r in enumerate(rows) if r[1][0] == 252]
    after = [r for r in rows[k[-1] + 1:] if r[0] - rows[k[-1]][0] <= 1.5] if k else []
    if not after:
        return None
    before, ended = rows[max(k[0] - 3, 0)][1][1], rows[k[-1]][1][1]
    return turn(ended, before), turn(after[-1][1][1], ended), rows[k[-1]][0] - rows[k[0]][0], sorted({r[1][0] for r in after if r[1][0] > 6})


def bomb_facing(copies, a, out):
    """1.526 / 1.245 (--slot 59): in the empty Underdrome (06/0D, no Donald or Goofy: they kill the bomb in 2 s) the Client hits a Minute
    Bomb once, which lights it, and uses its RC (311), --pick rounds (6); then nobody touches the stick.
    Run it with KH2COOP_ENEMY_GOD=1: Roxas's one hit would kill the bomb. The RC turns its Sora (motion 252) and simply ends: 1.5 s later it must still face as in the RC's last frame.
    A round where the blast throws it, or that turned it less than 30 degrees, isn't counted. PASS = 2 counted rounds or more, each
    within 10 degrees. REPRODUCED = it turned back."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    for c in copies:  # both companion places of world 06 empty, as in block_sparks
        t.write_mem(c, c.game.base + 0x9A98B0 + 0x3534 + 4 * 6 + 1, bytes([0x12, 0x12]))
    warp(copies, 6, 0x0D, 0, 0, 0)
    time.sleep(6)
    look = lambda: (read_u(friend, head(friend) + MOTION, 4), f32(friend, head(friend) + 0x68C))
    told = []
    home = {c.name: t.actor_pos(c, head(c)) for c in copies}
    for n in range((a.pick or 6) * 2):
        if len(told) == (a.pick or 6):
            break
        i11.alive_or_fail(copies)
        bench.debug("A", 15, *home["A"], fmt="<Iifff")
        bench.debug("A", 19, 7 | 1 << 16)  # M_EX550
        try:
            bench.wait("a Minute Bomb in both games", lambda: all(bench.actor_by_model(c, "M_EX550") for c in copies), 15, copies)
        except bench.Failed:
            continue
        m, end, rows, stop = friend.mark(), time.time() + 25, [], threading.Event()
        sampler(stop, look, rows)
        time.sleep(1.5)  # it lands
        struck, seen = 0.0, []
        while time.time() < end and not find(friend.since(m), "we used command 311"):
            b = bench.actor_by_model(friend, "M_EX550")
            q = t.actor_pos(friend, b) if b else None
            if not q:
                break
            p = t.actor_pos(friend, head(friend))
            if math.hypot(p[0] - q[0], p[2] - q[2]) > 170:
                bench.debug("B", 15, q[0] + 110.0, q[1], q[2], fmt="<Iifff")
                bench.debug("A", 15, q[0] - 900.0, home["A"][1], q[2], fmt="<Iifff")  # the Host's out of its blast
                time.sleep(0.3)
            mot = read_u(friend, b + MOTION, 4)
            if mot not in seen[-1:]:
                seen.append(mot)
            if mot in (151, 152, 153):  # its fuse is lit
                struck = struck or time.time()
            hit = not struck
            friend.game.pad.send(btn=0x4000 if hit else 0x1000, ms=60)
            friend.game.pad.send(ms=700 if hit else 60)
        used = bool(find(friend.since(m), "we used command 311"))
        time.sleep(3.2 if used else 0.5)  # the RC (1.2 s), the let go, 1.5 s with the stick untouched
        stop.set()
        ls = friend.since(m)
        if not used:
            out.append(f"round {n + 1}: the RC never came ({'lit' if struck else 'never lit'}; the bomb's motions {seen})")
            continue
        seen = facing_after(rows)
        if not seen:
            out.append(f"round {n + 1}: used, but its Sora never took motion 252")
            continue
        by, back, took, thrown = seen
        how = "left by itself" if find(ls, "grab's last motion") else "the Host's let go" if find(ls, "held stream ended (let go)") else "?"
        ok = not thrown and by > 30
        out.append(f"round {n + 1}: turned {by:.0f} deg in {took:.2f} s, then {back:.0f} deg in the 1.5 s after; "
                   f"end: {how}" + ("" if ok else f"; NOT COUNTED (motions after: {thrown or 'none'})"))
        if ok:
            told.append((back, how))
    if len(told) < 2:
        out.append("SETUP FAILURE: fewer than 2 rounds that count")
        return False
    bad = [b for b, _ in told if b >= 10]
    out.append(f"{'REPRODUCED' if bad else 'not reproduced'}: {len(bad)} of {len(told)} turned back; "
               f"{sum(h == 'left by itself' for _, h in told)} left before the Host's let go")
    return not bad


def lock_hidden(copies, a, out):
    """1.521 (--slot 59): Sephiroth (04/01, 4B). The Client's game makes one of his spheres (B_EX360) that the Host's hasn't: our mod hides
    it 5000 below the arena, as in the reporter's log. The Client presses R1 whenever it holds no lock, for --seconds (40). Counted: what
    its R1 lock is on, looked at every 20 ms. REPRODUCED = it was ever on the hidden sphere. PASS = never, and on him for 5 s or more."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    warp(copies, 4, 1, 0x4B, 0x4B, 0x4B)
    bench.wait("Sephiroth in both games", lambda: all(bench.actor_by_model(c, "N_HB630") for c in copies), 30, copies)
    time.sleep(6)  # his opening attack
    m = friend.mark()
    bench.debug("B", 19, 0x912 | 1 << 16)
    try:
        bench.wait("the hidden sphere", lambda: find(friend.since(m), "B_EX360 has no host match; parked"), 10, copies)
    except bench.Failed:
        out.append("SETUP FAILURE: the Client's own sphere wasn't hidden")
        return False
    looks, last = [], 0.0

    def lock():  # (the menu's state, the target's model, its height)
        menu = read_u(friend, read_u(friend, friend.game.base + 0x2A171C8, 8) + 0xDC0, 8)
        state = read_u(friend, menu + 0xBE8, 4)
        foe = bench.decode(friend, read_u(friend, menu + 0xBEC, 4)) if state else 0
        return (state, bench.model_of(friend, foe), t.actor_pos(friend, foe)[1]) if foe else (state, "", 0.0)
    end = time.time() + (40 if a.seconds == 420 else a.seconds)  # the old version was on the sphere within 0.3 s, and stayed (MODLOG 1.521)
    while time.time() < end:
        i11.alive_or_fail(copies)
        try:
            looks.append(lock())
        except (OSError, TypeError, struct.error):
            continue
        if looks[-1][0] != 2 and time.time() - last > 0.3:
            last = time.time()
            friend.game.pad.send(btn=vpad.buttons("r1"), ms=50)
            friend.game.pad.send(ms=30)  # let go: without it the game sees one long press
        time.sleep(0.02)
    out.append(f"the menu's lock state, times seen: { {k: sum(x[0] == k for x in looks) for k in sorted({x[0] for x in looks})} }")
    held = [x for x in looks if x[0] == 2]
    low = [x for x in held if x[2] > 1000.0]
    his = [x for x in held if x[1].startswith("N_HB630")]
    hidden = find(friend.since(m), "B_EX360 bound to ours")
    out.append(f"looks {len(looks)}, locked with R1 in {len(held)}: on him {len(his)}, on something below the arena {len(low)} "
               f"{sorted({x[1] for x in low})}; the hidden sphere was matched to one of the Host's {len(hidden)} time(s)")
    if not held:
        out.append("SETUP FAILURE: R1 never locked on to anything")
        return False
    out.append("REPRODUCED" if low else "not reproduced")
    return not low and len(his) * 0.02 >= 5.0


# --warp -> a tall wall across z with open ground on both sides, from the rooms' collision files: x, ground y, z, half its thickness
WALLS = {"2,25": (-198.0, 0.0, -1125.0, 150.0), "2,A": (-700.0, -1600.0, 312.0, 125.0), "10,C": (-137.0, 0.0, 217.0, 100.0)}


def duck_wall(copies, a, out):
    """1.520 (--slot 59 --warp one of WALLS, ENEMY_GOD=1): Duck Flare (0x158) beside a wall, its enemies on the far side of it from the one who
    looks. Two copies: the --by player casts it on the open side, the other stands behind the wall. `duck_alone`, a one-player game: the
    one Sora stands behind the wall and casts. Films duck_wall_<copy>.mp4 (20 s) for a look: do its rockets and bursts show through the
    wall, and do they in the one-player game too? PASS = the Limit ran and was filmed; it says nothing about the look."""
    doer = copies[0] if len(copies) == 1 or a.by == "A" else copies[1]
    looker = next((c for c in copies if c is not doer), doer)
    t.fx_room(copies, a, out)
    x, y, z, half = WALLS[a.warp]
    bench.debug("A", 15, x, y, z + half + 300.0, fmt="<Iifff")
    time.sleep(1.5)
    bench.debug("A", 19, 0x13E | 4 << 16)  # four Dusks on that side
    time.sleep(1.5)
    if doer is not looker:
        bench.debug(doer.name, 15, x, y, z + half + 200.0, fmt="<Iifff")
    bench.debug(looker.name, 15, x, y, z - half - 330.0, fmt="<Iifff")
    time.sleep(1.5)
    looker.game.goto(x, z - half - 60.0, 40, 3)  # walks up to the wall: the camera comes behind it, looking at the wall
    time.sleep(1.0)
    if any(abs(t.actor_pos(c, head(c))[1] - y) > 60 for c in copies):
        out.append(f"SETUP FAILURE: not standing on the ground ({y:.0f}): {[[round(v) for v in t.actor_pos(c, head(c))] for c in copies]}")
        return False
    for c in copies:
        bench.debug(c.name, 20, 1)
    out.append(f"places: {[(c.name, [round(v) for v in t.actor_pos(c, head(c))]) for c in copies]}")
    m = doer.mark()
    films = [t.record_window(c, os.path.join(t.OUT, f"{a.scenario}_{a.warp.replace(',', '_')}_{c.name}_{a.by}.mp4"), 20) for c in copies]
    for _ in range(5):
        if not t.open_limits(doer, 0x158):
            out.append(f"SETUP FAILURE: {doer.name}'s Limit list has no Duck Flare: {[hex(v) for v in t.menu_page(doer)[1]]}")
            return False
        doer.game.pad.run(["tap", "cross", "wait", "400"])
        if find(doer.since(m), "our Limit started"):
            break
    end = time.time() + 14
    while time.time() < end and not find(doer.since(m), "our Limit's end ran"):
        i11.alive_or_fail(copies)
        doer.game.pad.run(bench.MASH_TRIANGLE)
    for f in films:
        f.wait(40)
    started = find(doer.since(m), "our Limit started")
    if not started:
        out.append("SETUP FAILURE: Duck Flare didn't start")
        return False
    out.append(f"{doer.name} cast it, {looker.name} looks at the wall: see the films")
    return True


def duck_alone(copies, a, out):
    """duck_wall in a one-player game."""
    return duck_wall(copies, a, out)


# --case -> the room before it, the fight's room and programs, the one that hangs from another ("" = none does)
HUNG = {"oogie": ((0xE, 8, 0xFFFF), (0xE, 9, 0x37), "B_NM000"), "xemnas": ((0x12, 0x13, 0xFFFF), (0x12, 0x17, 73), "B_EX260"),
        "pirates": ((0x10, 0, 0xFFFF), (0x10, 1, 51), "B_CA060"), "field": ((0xA, 6, 0xFFFF), (0xA, 5, 0x38), "")}


def places(lines, w, r):
    """The parity lines' last word on each enemy of that room: {(model, serial): (its drawn place, its state letters,
    its offset if it hangs from another)}."""
    seen = {}
    for l in lines:
        if "parity:" in l and f" room={w:02X}{r:02X} " in l:  # (a paused game lists none)
            for m in re.finditer(r"obj=(\S+) ser=(\d+) [^;]*?pos=(\S+) [^;]*?drw=(-?\d+),(-?\d+),(-?\d+) att=(\S+)[^;]*", l):
                st = re.search(r"st=(\w+)", m[0])
                seen[m[1], m[2]] = (tuple(int(m[k]) for k in (4, 5, 6)), st[1] if st else "",
                                      tuple(int(v) for v in m[3].split(",")) if m[7] != "-" else None)
    return seen


def hung_start(copies, a, out):
    """1.530 (--case oogie --slot 22, xemnas --slot 45, pirates and field --slot 59): the fight's room is entered --pick times (4). The Host's word on the
    enemies comes a moment after they are made, so our mod hides them 5000 lower until then. Each time, 6 s in, every enemy matched
    with the Host's is looked at in both games' parity lines. REPRODUCED = one is drawn 1000 or more higher or lower than the
    Host's, or hangs from another at a place more than 3 off the Host's.
    PASS = none (pirates: nor at any look in the 40 s after), and the one that hangs from another (field: any enemy) was hidden first at least once."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    before, fight, foe = HUNG[CASE or "oogie"]
    hidden, off, looked = 0, [], 0
    for n in range(a.pick or 4):
        if n:
            warp(copies, *before)
            time.sleep(4)
        m = warp(copies, *fight, *[fight[2]] * 2)
        time.sleep(6)
        i11.alive_or_fail(copies)
        lines = friend.since(m["B"])
        first = [re.search(r"ours#\d+ (\S+)", l)[1] for l in lines if "has no host match; parked" in l]
        mine, his = places(lines, *fight[:2]), places(host.since(m["A"]), *fight[:2])
        both = [k for k in mine if k in his and "b" in mine[k][1] and "p" not in mine[k][1]]
        far = [(k[0], mine[k][0], his[k][0]) for k in both if abs(mine[k][0][1] - his[k][0][1]) >= 1000]
        far += [(k[0], "hangs at", mine[k][2], his[k][2]) for k in both if mine[k][2] and his[k][2]
                and max(abs(p - q) for p, q in zip(mine[k][2], his[k][2])) > 3]
        if CASE == "pirates":  # he throws his axe over and over in the fight: made, hung on his hand and hidden each time
            time.sleep(40)
            i11.alive_or_fail(copies)
            fight_lines = friend.since(m["B"])
            first = [foe] * sum(f" {foe} has no host match; parked" in l for l in fight_lines)
            hung = [(int(y), st) for l in fight_lines if "parity:" in l for y, st in re.findall(
                rf"obj={foe} [^;]*?pos=-?\d+,(-?\d+),[^;]*? att=[^- ;][^;]*? st=(\w+)", l)]
            low = [y for y, st in hung if y > 1000 and "p" not in st]
            back = [l[13:] for l in fight_lines if f" {foe} hangs from another: back in its place" in l]
            off += low
            out.append(f"  40 s on: {foe} hidden first {len(first)} times, put back {len(back)} times {sorted(set(re.findall('place (.*?) after', ' '.join(back))))}, "
                       f"seen hanging {len(hung)} times, of these far below {len(low)}")
        hidden += foe in first if foe else bool(first)
        looked += any(k[0] == foe for k in both) if foe else bool(both)
        off += far
        out.append(f"start {n + 1}: hidden first {first}; matched {len(both)}; {foe or 'all'}: "
                   f"{[(k[0], mine[k][0], his[k][0]) for k in both if not foe or k[0] == foe][:4]}; far from the Host's: {far or 'none'}")
        for c in copies:
            bench.screenshot(c.hwnd, os.path.join(t.OUT, f"hung_{CASE or 'oogie'}_{a.pick or 4}_{n + 1}_{c.name}.png"))
    if not hidden or looked < (a.pick or 4):
        out.append(f"SETUP FAILURE: hidden first in {hidden} start(s), looked at in {looked}")
        return False
    out.append("REPRODUCED" if off else "not reproduced")
    return not off


t.SCENARIOS.update({f.__name__: f for f in (roll, strike_tilt, solo_trinity, solo_offer, pillars, form_door, double_jump, cure_glow, once_more_freeze, meteor_down, pit,
                                                  roxas_look, luxord_look, roxas_alone, bomb_facing, lock_hidden, duck_wall, duck_alone, hung_start)})
t.ONE_COPY.update({"solo_offer", "roxas_alone", "duck_alone"})
if __name__ == "__main__":
    sys.exit(t.main())
