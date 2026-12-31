"""Your three picks of 2026-12-31 on GitHub issue 12 (docs/BENCHES.md). Default link: 200 ms.

    py tools/test_i12_picks.py down_mp --slot 59 --by A|B --env KH2COOP_GOD=0 --env KH2COOP_DOWN_SECONDS=8     TODO 1.560
    py tools/test_i12_picks.py mushroom_far --slot 59 --by A|B                                                 TODO 1.462
    py tools/test_i12_picks.py safe_spot --env KH2COOP_TRAP_LOG=1 --env KH2COOP_GOD=0 --env KH2COOP_DOWN_SECONDS=1   TODO 1.561

down_mp: the --by player is knocked out with half its MP recharge left. PASS = that stands still while they are down, what an Ether would
take off it (written, not an item used) stays off, and it goes on after.
mushroom_far: the --by player uses the Mushroom's RC and walks off, then the other one uses it. PASS = nothing starts; once the first is
back and uses it again, it starts in both.
safe_spot: Data Zexion's three circles. As the real one shows, the player he had goes 700 from it and the other one goes in: the Client
0.5 s after it shows on their own screen (he gives 0.67 s), then the Host; then both, the Client 0.35 s after it shows
for them; then nobody. PASS = the shield comes up as soon as one is in (it is a wall: the second one is shut out, your pick 2026-12-31), and
not for nobody; whoever was in first takes no hit.
A run in which the situation never came up says SETUP FAILURE.
"""
import math, os, re, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_boss_moves as tb  # noqa: E402
import test_i12_bosses as bo  # noqa: E402
import test_i12_holds as ho  # noqa: E402
import test_extra_copy as t  # noqa: E402
from test_extra_copy import actor_pos, bench, find, head, peek, read_u, write_mem  # noqa: E402

ab, i11, NAME = ho.ab, bo.i11, bo.NAME
f32 = lambda c, at: struct.unpack("<f", peek.read(c.game.h, at, 4))[0]
MP, LEFT, TOTAL = 0x180, 0x1BC, 0x1C0  # on a stat sheet (F38, F1259)


def tele(c, p):
    bench.debug(c.name, 15, *p, fmt="<Iifff")


def down_mp(copies, a, out):
    ho.load_both(copies, a.slot, a.room)
    ab.underdrome(copies, {"A": (), "B": ()}, ab.SURVIVE, True)  # no save point there; no Second Chance or Once More
    who = copies[a.by == "B"]
    sheet, m = ab.sheet(who), who.mark()
    write_mem(who, sheet + MP, struct.pack("<i", 0))
    write_mem(who, sheet + LEFT, struct.pack("<ff", 1500.0, 3000.0))
    time.sleep(0.5)
    began = f32(who, sheet + LEFT)
    if not 1000 < began < 1500:
        out.append(f"SETUP FAILURE: the MP recharge doesn't run: {began:.0f} left of 1500 after 0.5 s")
        return False
    bench.debug("A", 3 if who is copies[1] else 0, 9999)  # 3: the Client's double, 0: the Host's own Sora
    ho.setup(f"the {NAME[who.name]} down", lambda: find(who.since(m), "down instead of dead"), 8, copies)
    time.sleep(0.3)
    first, t0, rows = f32(who, sheet + LEFT), time.time(), []
    while time.time() - t0 < 4:
        i11.alive_or_fail(copies)
        rows.append((f32(who, sheet + LEFT), read_u(who, sheet + MP)))
        time.sleep(0.1)
    if find(who.since(m), "downed: control is back"):
        out.append("SETUP FAILURE: up again before the 4 s were over")
        return False
    write_mem(who, sheet + LEFT, struct.pack("<f", rows[-1][0] - 600.0))  # an Ether during a recharge takes that off (x 12 its MP)
    time.sleep(0.7)
    ether = f32(who, sheet + LEFT) - (rows[-1][0] - 600.0)
    fell, mp = first - rows[-1][0], max(r[1] for r in rows)
    held = abs(fell) <= 10 and mp == 0
    out.append(f"down: {first:.0f} of the recharge left, 4 s later {rows[-1][0]:.0f} (10 less at most), MP {mp}: {'right' if held else 'WRONG'}")
    held &= abs(ether) <= 10
    out.append(f"an Ether's 600 taken off: 0.7 s later {ether:+.0f} of it is back (10 at most): {'right' if abs(ether) <= 10 else 'WRONG'}")
    ho.setup("up again", lambda: find(who.since(m), "downed: control is back"), 40, copies)
    before = f32(who, sheet + LEFT)
    time.sleep(2)
    after, now = f32(who, sheet + LEFT), read_u(who, sheet + MP)
    goes = before - after > 100 or now > 0
    out.append(f"up again: {before:.0f} left, 2 s later {after:.0f}, MP {now}: {'right' if goes else 'WRONG'}")
    return held and goes


def mushroom_far(copies, a, out):
    pick = 8
    world, room, _ = t.MUSHROOMS[pick]
    first, second = copies if a.by == "A" else copies[::-1]
    ho.load_both(copies, a.slot, a.room)
    bench.warp(world, room)
    bench.wait("both in the Mushroom's room", lambda: all(c.room()[:2] == (world, room) and c.game.sora() for c in copies), 90, copies)
    time.sleep(8)
    marks = {c.name: c.mark() for c in copies}
    new = lambda c, what: find(c.since(marks[c.name]), what)
    spot = lambda c: next((actor_pos(c, x) for x, m in bench.actors(c) if m == f"M_EX350_{pick:02d}"), None)
    came = {c.name: actor_pos(c, head(c)) for c in copies}

    def press(c):
        for k in range(8):
            x, y, z = spot(c)
            tele(c, (x + 110 * math.cos(math.radians(45 * k)), y - 20, z + 110 * math.sin(math.radians(45 * k))))
            time.sleep(0.8)
            if t.rc_now(c) == 668:
                c.game.pad.run(["tap", "triangle", "wait", "300"])
                return
        raise bench.Failed(f"SETUP FAILURE: the {NAME[c.name]} is never offered RC 668 (last {t.rc_now(c)})")

    started = lambda: bool(new(copies[0], "RC 668 runs for both")) and bool(new(copies[1], "the signal of RC 668 run"))
    press(first)
    ho.setup("its press waits", lambda: new(first, "starts a challenge for both"), 3, copies)
    tele(first, came[first.name])  # where the room's door put them
    time.sleep(2)
    far = math.dist(actor_pos(first, head(first)), spot(first))
    if far < 700:
        out.append(f"SETUP FAILURE: only {far:.0f} away from it")
        return False
    press(second)
    time.sleep(4)
    i11.alive_or_fail(copies)
    alone = started() or bool(new(copies[0], "both players pressed RC"))
    out.append(f"the {NAME[first.name]} {far:.0f} away as the {NAME[second.name]} uses it: {'it starts: WRONG' if alone else 'it waits: right'}")
    if alone:
        return False
    press(first)
    try:
        bench.wait("it starts in both", started, 8, copies, step=0.1)
    except bench.Failed:
        i11.alive_or_fail(copies)
    out.append(f"the {NAME[first.name]} back at it, used again: {'started in both: right' if started() else 'NOT started: WRONG'}")
    return started()


RINGS = ((-300.0, 500.0), (-300.0, -500.0), (600.0, 0.0))  # his script's three places (x, z)


def ring_of(host, m, line):
    """The place his real circle shows at, or what was read instead: the mod's own log line (from the fix on), else the effect's part
    (+0x30, its place first: F268), read for 0.3 s."""
    at, end, seen = host.game.base + int(re.search(r"= exe\+0x([0-9A-F]+)", line)[1], 16), time.time() + 0.3, set()
    while time.time() < end:
        if said := re.search(r"safe spot is at \((-?\d+), (-?\d+)\)", "\n".join(find(host.since(m), "safe spot is at"))):
            return (float(said[1]), 0.0, float(said[2])), seen
        try:
            x, y, z = struct.unpack("<3f", peek.read(host.game.h, read_u(host, at + 0x30, 8), 12))
            seen.add((round(x), round(y), round(z)))
            if near := next((r for r in RINGS if abs(x - r[0]) < 30 and abs(z - r[1]) < 30), None):
                return (near[0], 0.0, near[1]), seen
        except OSError as e:
            seen.add(str(e))
        time.sleep(0.005)
    return None, seen


class Hits:
    """Counts each player's lost HP and gives it back at once (god mode off: a hit lands in full). Both get 999 HP: his meteors take 180."""
    def __init__(self, copies):
        self.copies, self.on = copies, True
        for c in copies:
            write_mem(c, ab.sheet(c), struct.pack("<ii", 999, 999))
        self.clear()
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def clear(self):
        self.n, self.lost = {"A": 0, "B": 0}, {"A": 0, "B": 0}

    def run(self):
        while self.on:
            for c in self.copies:
                try:
                    s = ab.sheet(c)
                    hp, full = read_u(c, s), read_u(c, s + 4)
                    if 0 < hp < full <= 9999:
                        self.n[c.name] += 1
                        self.lost[c.name] += full - hp
                        write_mem(c, s, struct.pack("<i", full))
                except OSError:
                    pass
            time.sleep(0.02)


def his_circle(copies, x, had):
    """Zexion asked for the move, `had` beside him and the other one far off, until his real circle shows: (the Host's log mark, its place)."""
    host, put = copies[0], 0.0
    downs = lambda c: len(find(c.all, "down instead of dead")) - len(find(c.all, "downed: control is back"))
    ho.setup("both players up", lambda: not any(downs(c) for c in copies), 40, copies)
    for _ in range(10):
        m, asked, began = host.mark(), time.time(), False
        tb.act(x["A"], "atk_mirage_circle")
        while time.time() - asked < (16 if began else 3.5):  # his circles begin 1.2 s later (effect 41), the real one shows about 8 s after that
            i11.alive_or_fail(copies)
            began = began or any("effect_start_pos(B_EX370" in l and ", 41, " in l for l in host.since(m))  # he has picked his player by then
            if shows := [l for l in host.since(m) if "effect_start_pos(B_EX370" in l and ", 35, " in l]:
                ring, seen = ring_of(host, m, shows[0])
                if not ring:
                    raise bench.Failed(f"SETUP FAILURE: his circle's place not read: {sorted(map(str, seen))[:6]}, part of {shows[0][:120]}")
                return m, ring
            if time.time() - put > 0.5:  # not each time round: every teleport starts 30 higher
                put = time.time()
                if not began:
                    bo.spread(copies, x, had)
                else:  # the arena's middle, about 590 from all three circles
                    for c, z in zip(copies, (-60.0, 60.0)):
                        p = actor_pos(c, head(c))
                        if math.hypot(p[0], p[2] - z) > 100:
                            tele(c, (0.0, -30.0, z))
            time.sleep(0.02)
    raise bench.Failed("SETUP FAILURE: asked for 10 times, his real circle never showed")


def safe_spot(copies, a, out):
    host, client = copies
    x, _ = bo.start(copies, a, "Zexion", out)
    good, hits = True, Hits(copies)
    off = lambda c, ring: math.hypot(*(p - q for p, q in zip((lambda v: (v[0], v[2]))(actor_pos(c, head(c))), (ring[0], ring[2]))))
    try:
        for name, inside in (("the Client inside", (client,)), ("the Host inside", (host,)), ("the Host inside, the Client a step behind", (host, client)),
                             ("nobody inside", ())):
            had = host if inside == (client,) else client  # his player until the circle shows
            m, ring = his_circle(copies, x, had)
            t0, came, size = time.time(), 0.0, math.hypot(ring[0], ring[2])
            toward = (-ring[0] / size, -ring[2] / size)  # from the circle to the arena's middle
            at = lambda d: (ring[0] + d * toward[0], ring[1] - 30, ring[2] + d * toward[1])
            hits.clear()
            for c in copies:
                if c not in inside:
                    tele(c, at(700))  # where the meteors land, around the shield
            if host in inside:
                tele(host, at(0))
            if inside == (host, client):
                tele(client, at(400))  # 350: the shield's wall
            while time.time() - t0 < 0.25:  # it shows on the Client's screen about that much later
                time.sleep(0.005)
            if inside == (client,):
                while time.time() - t0 < 0.75:
                    time.sleep(0.005)
                tele(client, at(0))
            elif client in inside:
                while time.time() - t0 < 0.6:  # 0.35 s after it shows for them; a teleport, as the bench's runner starts too slowly
                    time.sleep(0.005)
                tele(client, at(150))
                came = time.time()
            end, cm = time.time() + 9, client.mark()  # until his screen goes white: the Client's log has each one, the Host's leaves repeats out
            while not find(client.since(cm), "screen on our Sora (31") and time.time() < end:
                i11.alive_or_fail(copies)
                time.sleep(0.03)
            rose = [i11.at(l) for l in host.since(m) if "effect_start_bind(B_EX370" in l and ", 36, " in l]  # with 1/37, which the log skips as a repeat
            shield, clock = bool(rose), time.localtime(came)
            late = came and rose and rose[0] > clock.tm_hour * 3600 + clock.tm_min * 60 + clock.tm_sec + came % 1  # it waited for the second one
            far = {c.name: off(c, ring) for c in copies}
            ok = shield == bool(inside) and not late and all(hits.n[c.name] == 0 and far[c.name] < 350 for c in inside[:1])
            good &= ok
            out.append(f"{name}: the shield {'came up' if shield else 'stayed away'}; Host {far['A']:.0f} from the middle, hit {hits.n['A']} times "
                       f"({hits.lost['A']} HP); Client {far['B']:.0f}, hit {hits.n['B']} times ({hits.lost['B']} HP)"
                       f"{'' if not came else ', the shield waited for the Client' if late else ', the shield was up before the Client came'}: {'right' if ok else 'WRONG'}")
            out += [l[:150] for l in find(host.since(m), "safe spot")]
            time.sleep(5)  # the white screen, and he is back
    finally:
        hits.on = False
    return good


t.SCENARIOS.update({f.__name__: f for f in (down_mp, mushroom_far, safe_spot)})
if __name__ == "__main__":
    sys.exit(t.main())
