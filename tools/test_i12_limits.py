"""GitHub issue 12's faults with Limits and Cure (docs/BENCHES.md).

    py tools/test_i12_limits.py laser_limit --slot 45 --env KH2COOP_TRAP_LOG=1                TODO 1.545
    py tools/test_i12_limits.py trinity_revert --slot 59 --env KH2COOP_NET_SIM=180,0,0,256    TODO 1.546
    py tools/test_i12_limits.py reversal_session --slot 45 --env KH2COOP_ENEMY_GOD=1          TODO 1.555
    py tools/test_i12_limits.py cure_reach --slot 59 --env KH2COOP_GOD=0                      TODO 1.549
    py tools/test_i12_limits.py trinity_pull --slot 59 --env KH2COOP_ENEMY_GOD=1              TODO 1.567

laser_limit: Data Final Xemnas (12/14, 98), the Client in Limit Form throws Strike Raid, so Riku is away in both games; now his HP goes
low and hits bring on his laser attack, which waits for Riku. PASS = it waited over a second (else nothing is tested), the Client's Xemnas
starts it from its first act 'btl_super_hard', its scene at most 3 s after the Host's, one laser dome in each game, no crash, both let go.
trinity_revert: 04/06, the Host in Final Form, so Donald and Goofy are away. He Reverts, and the Client picks solo Trinity so that they come
back while it still waits for the Host's yes (360 ms there and back: it stops waiting at 500). PASS = no Limit file
missed, no exception, and the Client walks and attacks afterwards.
reversal_session: Data Final Xemnas again, the Client in Riku's Session taps Triangle only, the Host beside it, while Xemnas is made to throw
the thorns that offer Reversal. PASS = Reversal was offered to the Client in that time, never stood on Triangle, and only Session's own commands ran.
cure_reach: 04/0E (flat, no enemies, no save point, Donald and Goofy only follow), both with Curaga: each casts it in turn with the other
at 900 (healed) and at 1350 (not healed), at 10 HP; then the Client knocked out at 900 gets up by the Host's.
trinity_pull: 04/0E, three Soldiers held about 600 from the Client, who does the full Trinity with Donald and Goofy (--by A: the Host, as
one plays alone). PASS = in the Host's game at least one took the pull's motion (20 or 21) while the finisher's pull stood.
"""
import collections, math, os, re, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import netbench  # noqa: E402
import test_issue11 as i11  # noqa: E402
import test_extra_copy as t  # noqa: E402
from test_boss_moves import act, held  # noqa: E402
from test_issue11b import sampler, warp  # noqa: E402
from test_powers import TOP, form_of, swing, turn_page, until, walk  # noqa: E402
from test_extra_copy import bench, find, head, load_both, peek, read_u, write_mem  # noqa: E402

NAME = {"A": "Host", "B": "Client"}
RAID, SOLO, SESSION, REVERSAL, TRINITY = 0x2C0, 0x26C, 0x239, 635, 0x1E4
SOLDIER, MOTION = 0x12D, 0x180
CURES = (0x34, 0x7D, 0x7E)
SHEET, MENU, SLOT1 = 0x5C0, 0xDD0, 0x9D4 + 2  # on an actor, on an actor, in its menu: the command on Triangle
CURE_LEVEL = 0x9A98B0 + 0x3597  # the save's Cure Elements: 3 = Curaga
FIRST_ACT = "btl_super_hard"
LOW = 100  # his script: the first hit under 60 % brings 'btl_hard', the first under 4 % after that FIRST_ACT; 4 % of 3400 is 136
when = lambda line: t.secs(line[:12])
verdict = lambda good: "right" if good else "WRONG"
ended = lambda c, m: find(c.since(m), "our Limit's end ran")
sheet = lambda c: read_u(c, head(c) + SHEET, 8)
hp = lambda c: struct.unpack("<i", peek.read(c.game.h, sheet(c), 4))[0]


def fault(copies, why):
    i11.alive_or_fail(copies)  # a crash is the mod's fault, never the set-up's
    raise bench.Failed(f"SETUP FAILURE: {why}")


def drive(c, form):
    """Into that Drive Form; a hit can swallow a press, so up to four times."""
    for _ in range(4):
        if form_of(c) != form and turn_page(c, *TOP):
            write_mem(c, c.game.base + t.ANTI_POINTS, bytes(4))
            t.drive_form(c, [form])
            time.sleep(4)
        if form_of(c) == form:
            return True
    return False


def data_xemnas(copies, a, out):
    """Both in Data Final Xemnas: the one of his two bodies whose own script picks his moves, in the Host's game."""
    a.program, host = 98, copies[0]
    t.to_final(copies, a, out)
    seen = lambda: [m[1] for l in host.since(0) if (m := re.search(r"act 'mode_battle_boss' started on B_EX170_LAST \(exe\+0x([0-9A-F]+)\) by its own", l))]
    if not until(seen, 15):
        fault(copies, "Xemnas began no move in the Host's game")
    return host.game.base + int(seen()[-1], 16)


def beside(c, host, who, far):
    """That player `far` from an actor of the Host's game, on the arena's middle side: its edge is a wall nobody sees."""
    if not held(c, head(c)):
        x, y, z = t.actor_pos(host, who)
        bench.debug(c.name, 15, x - math.copysign(far, x), y - 30, z, fmt="<Iifff")


def laser_limit(copies, a, out):
    host, client = copies
    if "KH2COOP_TRAP_LOG=1" not in a.env:
        fault(copies, "needs --env KH2COOP_TRAP_LOG=1: without it no dome is logged")
    boss = data_xemnas(copies, a, out)
    acts = lambda m: find(host.since(m), f"act '{FIRST_ACT}' started")
    scene = lambda c, m: find(c.since(m), "scene log: cutscene 're_b_ex170-60' starts")
    for n in range(1, 6):
        if not drive(client, 3):
            fault(copies, f"the Client is in form {form_of(client)}, not Limit Form")
        until(lambda: bench.actor_by_model(host, "P_EH000_LAST"), 6)  # Riku, back from the last one
        t.fill_mp(client)
        beside(client, host, boss, 300)
        ready = turn_page(client, *TOP) and t.special_cursor(client, RAID)[2]
        mh, mc = host.mark(), client.mark()
        client.game.pad.run(["tap", "cross" if ready else "circle", "wait", "100"])
        # Only once Riku is gone: with him there the attack starts at once and nothing waits.
        if not ready or not until(lambda: find(host.since(mh), "leaves for the other player's Limit"), 3):
            i11.alive_or_fail(copies)
            client.game.pad.run(["tap", "circle", "wait", "400"] * 2)
            continue
        for c in copies:
            bench.debug(c.name, 13, LOW)
        end = time.time() + 40
        while time.time() < end and not ended(client, mc) and not scene(host, mh):
            i11.alive_or_fail(copies)
            if acts(mh):  # nobody hits him any more (it would start the act and the wait anew); pressing on, the Client's Limit lasts
                client.game.pad.run(t.MASH_X_TRIANGLE)
                continue
            beside(host, host, boss, 90)
            bench.both(lambda c: c.game.pad.run(["tap", "cross", "wait", "50"] if c is host else t.MASH_X_TRIANGLE), copies)
        if acts(mh) or scene(host, mh):
            break
        for c in copies:
            bench.debug(c.name, 13, 9999)  # full again: his attack must not come between two Limits
        if bench.actor_by_model(host, "P_EX100_LAST"):  # he grabbed the Host's Sora: Riku frees him
            t.riku_part(copies, out)
    else:
        fault(copies, f"no hit brought on '{FIRST_ACT}' in 5 tries ({len(find(host.all, 'shared move: act '))} of his acts logged, the log stops at 60)")
    if not acts(mh):
        fault(copies, "his laser attack came after the log's first 60 acts: how long it waited can't be read")
    if not until(lambda: scene(host, mh), 10):
        fault(copies, "his laser attack began, its scene never came in the Host's game")
    shown = when(scene(host, mh)[0])
    waited = shown - max(when(l) for l in acts(mh) if when(l) <= shown)
    out.append(f"Strike Raid {n}: his laser attack waited {waited:.2f} s in the Host's game before its scene")
    out += ["   " + l[:200] for l in find(host.since(mh), "shared move: scene 're_b_ex170-60'")]
    starts = lambda: [m[1] for l in client.since(mc) if (m := re.search(r"runs its own brain and starts act '(\w+)'", l))]
    until(starts, 5)
    out.append(f"the Client's Xemnas starts it from act {starts() or 'none'}: {verdict(starts() == [FIRST_ACT])}")
    if waited < 1.1 and starts() == [FIRST_ACT]:
        fault(copies, "under a second (60 frames) the old version sends the right act too: nothing proven")
    if starts() != [FIRST_ACT]:
        return False  # known: 0.1.2 then played the whole attack once more by itself, and crashed 70 s later
    until(lambda: scene(client, mc), 4)
    late = when(scene(client, mc)[0]) - shown if scene(client, mc) else 99
    out.append(f"its scene in the Client's game {late:.2f} s after the Host's (99: never): {verdict(late <= 3)}")
    let_go = lambda: [bool(find(c.since(m), "shared move: its script let go of our Sora")) for c, m in ((host, mh), (client, mc))]
    end = time.time() + 150
    while time.time() < end and not all(let_go()):
        i11.alive_or_fail(copies)
        bench.both(lambda c: c.game.pad.run(t.MASH_X_TRIANGLE), copies)  # as xend: his lasers are to be reflected
    time.sleep(3)
    domes = [len(find(c.since(m), " trap 8/3 ")) for c, m in ((host, mh), (client, mc))]
    second = len(find(client.since(mc), "a second laser dome"))
    out.append(f"laser domes started: Host {domes[0]}, Client {domes[1]}, a second one refused {second}: {verdict(domes == [1, 1] and not second)}")
    out.append(f"the attack let go of its player (Host, Client) {let_go()}: {verdict(all(let_go()))}")
    return late <= 3 and domes == [1, 1] and not second and all(let_go())


def trinity_revert(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    out.append(f"Limit abilities switched on {[t.equip_limits(c, (1, 2, 3, i11.RECORD)) for c in copies]}")
    warp(copies, 4, 6)
    time.sleep(3)  # by the room's door, 1,700 from the save point; no walk: the hole to the Cavern lies near (TODO 1.523)
    for c in copies:
        bench.debug(c.name, 20, 1)  # a fight's state, with no enemies: Limits are offered
    time.sleep(2)
    command = f"our command 0x{SOLO:X}"
    delay = 0.2  # from the end of the Host's form to the Client's press: Donald and Goofy are back about 0.4 s after it
    for n in range(1, 7):
        t.fill_mp(client)
        if not drive(host, 5) or not until(lambda: not any(t.party_now(client)), 8):
            fault(copies, f"the Host in form {form_of(host)}, Donald and Goofy in the Client's game {t.party_now(client)}")
        time.sleep(3)  # solo Trinity's file loads
        if not t.open_limits(client, SOLO):
            fault(copies, f"solo Trinity isn't in the Client's list: {[hex(x) for x in t.menu_page(client)[1]]}")
        if not turn_page(host, *TOP) or not t.cursor_to(host, lambda i, x, count: i == count - 1):
            fault(copies, "no Revert in the Host's menu")
        m = client.mark()
        press = threading.Thread(target=host.game.pad.run, args=(["tap", "cross"],))
        press.start()
        over = until(lambda: not form_of(host), 6, 0.005)
        time.sleep(delay)
        client.game.pad.run(["tap", "cross", "wait", "100"])
        press.join()
        if not over:
            fault(copies, "the Host's Revert didn't take")
        line = lambda *words: next((l for l in client.since(m) if all(w in l for w in words)), None)
        until(lambda: line(command, "carried out") and line("ours brought back"), 4)
        ask, back, done = line(command, "asking the host first"), line("ours brought back"), line(command, "carried out")
        if ask and back and done and when(ask) < when(back) <= when(done):
            break
        out.append(f"try {n}, pressed {delay:.2f} s after the form's end: not inside the wait (asked {bool(ask)}, companions back {bool(back)}, answered {bool(done)})")
        if ask and back and done:  # next time they come back in the middle of the wait
            delay += when(back) - when(ask) - (when(done) - when(ask)) / 2
        elif not ask:
            delay -= 0.15
        delay = max(0.0, delay)
        end = time.time() + 45
        while find(client.since(m), "our Limit started") and not ended(client, m) and time.time() < end:
            client.game.pad.run(bench.MASH_TRIANGLE)
        client.game.pad.run(["tap", "circle", "wait", "400"] * 2)
        if not until(lambda: all(all(t.party_now(c)) for c in copies), 15):
            fault(copies, "Donald and Goofy didn't come back between two tries")
    else:
        fault(copies, "they never came back inside the Client's wait in 6 tries")
    out.append(f"try {n}: Donald and Goofy back {when(back) - when(ask):.2f} s into the Client's wait of {when(done) - when(ask):.2f} s; then: {done[13:200]}")
    time.sleep(3)
    bad = [l for l in client.since(m) if "MISS: limit/" in l or "CRASH (" in l or "exception in" in l]
    out.append(f"Limit files missed and exceptions in the Client's log: {len(bad)}: {verdict(not bad)}")
    out += ["   " + l[:160] for l in bad[:6]]
    client.game.pad.run(["tap", "circle", "wait", "1200"] * 2)  # out of a list left open; else two jumps
    far, seen = walk(client), set()
    turn_page(client, *TOP)
    t.cursor_to(client, lambda i, x, count: i == 0)
    for _ in range(3):
        client.game.pad.run(["tap", "cross"])
        until(lambda: seen.add(bench.motion(client, head(client))) or any(map(swing, seen)), 1, 0.02)
    acted = any(map(swing, seen))
    out.append(f"afterwards the Client walks {far} and its attacks play motions {sorted(x for x in seen if x is not None)}: {verdict(far > 50 and acted)}")
    return not bad and far > 50 and acted


def reversal_session(copies, a, out):
    host, client = copies
    boss = data_xemnas(copies, a, out)
    for _ in range(6):  # a hit can swallow a press
        t.fill_mp(client)
        beside(client, host, boss, 300)
        listed = t.open_limits(client, SESSION)
        mh, m = host.mark(), client.mark()
        client.game.pad.run(["tap", "cross" if listed else "circle", "wait", "100"])
        if listed and until(lambda: find(client.since(m), "our Limit started"), 3):
            break
    else:
        fault(copies, f"Session didn't start; the Client's list: {[hex(x) for x in t.menu_page(client)[1]]}")
    done = lambda: when(ended(client, m)[0]) if ended(client, m) else math.inf
    used = lambda: [l for l in find(client.since(m), f"we used command {REVERSAL} ") if when(l) < done()]  # after the Limit it's his again
    time.sleep(0.3)  # what stood on Triangle before the Limit is gone
    rows, stop = [], threading.Event()
    sampler(stop, lambda: read_u(client, read_u(client, head(client) + MENU, 8) + SLOT1, 2), rows)
    end, thorns, said = time.time() + 60, 0, collections.Counter()
    while time.time() < end and not ended(client, m) and not used():
        i11.alive_or_fail(copies)
        if time.time() > thorns:
            if double := netbench.find_copy(host.game):  # the thorns fly at the one he goes for: both in one place
                beside(host, host, double, 90)
            said[act(boss, "run3_start")] += 1
            thorns = time.time() + 1.5
        client.game.pad.run(bench.MASH_TRIANGLE)
    stop.set()
    over = min(done(), i11.clock())
    start = when(find(client.since(m), "our Limit started")[0])
    offers = [l for l in find(host.since(mh), f"offers command {REVERSAL} to the friend's copy") if start < when(l) < over - 0.5]  # later ones don't reach the Client in the Limit
    own = [k[1] for l in client.since(m) if (k := re.search(r"command: Sora carries out command (0x23[A-F]) ", l))]
    slot = collections.Counter(x for at, x in rows if at < over - 0.05)
    out.append(f"the Client's Session: {over - start:.0f} s; its own commands run {own}; the thorns asked for: {dict(said)}")
    out.append(f"Reversal offered to the Client in it {len(offers)} times (the log stops at 80 lines for the whole fight)")
    out.append(f"what stood on the Client's Triangle, in samples: {dict(slot)}: {verdict(not slot[REVERSAL])}")
    out.append(f"Reversal run by the Client's Triangle {len(used())} times: {verdict(not used())}")
    if used() or slot[REVERSAL]:
        return False
    if not offers or not own:
        fault(copies, "Xemnas never offered Reversal in the Limit" if not offers else "Triangle ran none of Session's commands")
    return True


def cure_reach(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    warp(copies, 4, 0x0E, 0, 0, 0)
    time.sleep(4)
    slots = {c.name: next((i for i in range(6) if (d := read_u(c, c.game.base + 0x2A23A80 + 0x50 * i + 0x48, 8)) and read_u(c, d + 0x26, 2) in CURES), None)
             for c in copies}
    levels = [read_u(c, c.game.base + CURE_LEVEL, 1) for c in copies]
    if None in slots.values() or min(levels) < 3:
        fault(copies, f"no Curaga in both games: spell slots {slots}, Cure Elements {levels}")
    x, y, z = host.game.sora()[:3]

    def apart(c):  # as c's game measures it: on the flat, from its own Sora to the other's double
        p, q = t.actor_pos(c, head(c)), t.actor_pos(c, netbench.find_copy(c.game))
        return math.hypot(p[0] - q[0], p[2] - q[2])

    def put(caster, other, far):
        for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            bench.debug(caster.name, 15, x, y - 30, z, fmt="<Iifff")
            bench.debug(other.name, 15, x + dx * far, y - 30, z + dz * far, fmt="<Iifff")
            time.sleep(1.5)
            if abs(apart(caster) - far) < 60:
                return
        fault(copies, f"no spot {far} from the {NAME[caster.name]} holds the other player ({apart(caster):.0f})")

    def cast(caster):
        i11.full_mp(caster)
        bench.debug(caster.name, 14, slots[caster.name])

    ok = True
    for far, heals in ((900, True), (1350, False)):
        for caster, other in (copies, copies[::-1]):
            put(caster, other, far)
            for c in copies:
                write_mem(c, sheet(c), struct.pack("<i", 10))
            time.sleep(0.5)
            before, gap, m = hp(other), apart(caster), caster.mark()
            cast(caster)
            most, end = before, time.time() + 4
            while time.time() < end and not (heals and most > before):
                most = max(most, hp(other))
                time.sleep(0.05)
            i11.alive_or_fail(copies)
            if not find(caster.since(m), "from a Cure"):
                fault(copies, f"the {NAME[caster.name]}'s Curaga didn't land on itself")
            # Its own word for it: Donald's Cure would raise the HP too.
            good = most > before and bool(find(caster.since(m), "reaches the other player")) if heals else most == before
            ok = ok and good
            out.append(f"the {NAME[caster.name]}'s Curaga, the {NAME[other.name]} {gap:.0f} away: HP {before} -> {most}, {'must' if heals else 'must not'} rise: {verdict(good)}")
            out += ["   " + l[13:140] for l in find(caster.since(m), "heal: our Cure (")[:1]]
    put(host, client, 900)
    m = client.mark()
    for _ in range(4):  # Once More can keep the first hit from downing him
        write_mem(client, sheet(client), struct.pack("<i", 1))
        bench.debug("A", 3, 9999)
        if until(lambda: find(client.since(m), "down instead of dead"), 2):
            break
    else:
        fault(copies, "the Client can't be knocked out")
    time.sleep(1.5)
    gap, m, mh = apart(host), client.mark(), host.mark()
    if not 600 < gap < 1150:
        fault(copies, f"the knocked-out Client lies {gap:.0f} away")
    cast(host)
    up = until(lambda: find(client.since(m), "the other player's Cure (+") and hp(client) > 1, 6) and bool(find(host.since(mh), "reaches the other player"))
    out.append(f"the Host's Curaga, the knocked-out Client {gap:.0f} away: HP {hp(client)}, gets up: {verdict(up)}")
    return ok and up


def trinity_pull(copies, a, out):
    host, doer = copies[0], copies[0] if a.by == "A" else copies[1]
    load_both(copies, a.slot, a.room)
    out.append(f"Limit abilities switched on {[t.equip_limits(c, (1, 2, 3)) for c in copies]}")
    warp(copies, 4, 0x0E, 0, 0, 0)
    time.sleep(5)
    before = set(i11.enemies(host))
    bench.debug("A", 19, SOLDIER | 3 << 16)
    bench.wait("3 Soldiers", lambda: len(set(i11.enemies(host)) - before) >= 3, 15, copies)
    foes, rows, stop = sorted(set(i11.enemies(host)) - before), [], threading.Event()
    sampler(stop, lambda: [(read_u(host, e + MOTION), t.actor_pos(host, e)) for e in foes], rows)
    x, y, z = doer.game.sora()[:3]
    other = copies[1] if doer is host else host
    bench.debug(other.name, 15, x + 1500, y - 30, z, fmt="<Iifff")
    m = doer.mark()
    for _ in range(8):
        if not t.open_limits(doer, TRINITY):
            fault(copies, f"no Trinity in the Limit list: {[hex(c) for c in t.menu_page(doer)[1]]}")
        doer.game.pad.run(["tap", "cross", "wait", "300"])
        if find(doer.since(m), "our Limit started"):
            break
    else:
        fault(copies, "Trinity never started")
    began, end = i11.clock(), time.time() + 45
    while time.time() < end and not ended(doer, m):
        i11.alive_or_fail(copies)
        doer.game.pad.run(["tap", "triangle", "wait", "120"])
    over = i11.clock()
    stop.set()
    spot = doer.game.sora()[:3]
    i11.alive_or_fail(copies)
    pulled, moved, late = 0, [], 0
    for k in range(3):
        mine = [(s, r[k]) for s, r in rows if began <= s <= over]
        frames = [(s, p) for s, (mo, p) in mine if mo in (20, 21)]
        pulled += bool(frames)
        late += bool(frames) and frames[-1][0] > over - 1  # the pull is over about 3 s before the Limit is
        off = lambda q: math.hypot(q[0] - spot[0], q[2] - spot[2])
        moved.append(f"{len(frames)} samples in motion 20/21" + (f" from {frames[0][0] - began:.1f} s, {off(frames[0][1]):.0f} -> {off(frames[-1][1]):.0f} from its user" if frames else ""))
    out.append(f"{NAME[doer.name]}'s Trinity took {over - began:.1f} s; the Host's Soldiers: {moved}")
    out += ["   " + l[13:190] for l in find(host.since(0), "pull")[-6:]]
    if late:
        out.append(f"WRONG: {late} of them still pulled as the Limit ends")
    return pulled > 0 and not late


t.SCENARIOS.update({f.__name__: f for f in (laser_limit, trinity_revert, reversal_session, cure_reach, trinity_pull)})
if __name__ == "__main__":
    sys.exit(t.main())
