"""Goofy's shield throw (ability 429, 'Goofy Bash'): does the shield leave his hand and fly in both games? (TODO 1.575; docs/BENCHES.md)

    py tools/test_goofy_throw.py goofy_throw

Goofy has only that attack ability, in memory, and full MP; --spawn (Soldiers) x4 that don't die stand 700 away in 04/09. From outside,
60 times a second for --seconds (75), both games: his shield's parent handle (+0x6A0, 0 = off his hand), its place and his.
PASS = at least 3 throws in the Host's game (the shield off his hand and 60 or more from him), and in the Client's as many, each as far
(within 30 %, or 40) and as long (within 0.4 s), and once caught it rests in his hand as in the Host's game (no motion of its own).

    py tools/test_goofy_throw.py shield_menu                     a new shield from the Start menu while the old one is in the air (TODO 1.576)

Save, room, Soldiers and abilities as above. The game itself opens its full Start menu only with every companion's weapon in hand
(exe+0x3ABBB0), so the one way in is the link's delay: the Client presses Start as Goofy winds up, and the Host's "it flies now" comes with
the menu open. The Soldiers stop counting as enemies in the Client's game for that press (their kind, actor+0x4DC, 2 to 0), as when they are
far away. The Client then gives Goofy another shield (one is put in both bags) and closes the menu.
PASS = no crash in 10 s, the Client's Goofy holds the new shield, and each Goofy's motion list (+0x158: first +0xD8, last +0xE0) names only
the shield he holds.
"""
import json, math, os, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import peek  # noqa: E402
import test_extra_copy as t  # noqa: E402
import test_issue11 as i11  # noqa: E402
from test_extra_copy import bench, load_both  # noqa: E402

THROW, OTHERS = 429, (423, 425)  # Goofy Bash; Tornado, Turbo (OpenKH inventory.md)


def only_throw(c):
    """Goofy's record (memory only): the throw on, his two other attacks off."""
    at = c.game.base + t.RECORDS + 2 * 0x114 + 0x54
    ab = [v & 0x7FFF if v & 0x7FFF in OTHERS else v for v in struct.unpack("<80H", peek.read(c.game.h, at, 160))]
    i = next((k for k, v in enumerate(ab) if v & 0x7FFF == THROW), None)
    ab[ab.index(0) if i is None else i] = 0x8000 | THROW
    t.write_mem(c, at, struct.pack("<80H", *ab))


def record(c, rows, seen, stop):
    goofy = asked = 0
    while not stop.is_set():
        now = time.time()
        try:
            if now - asked > 0.2:
                all_, asked = bench.actors(c), now
                goofy = next((a for a, m in all_ if m.startswith("P_EX030")), 0)
                for _, m in all_:
                    seen[m] = seen.get(m, 0) + 1
                if goofy:  # full MP: he asks for some each throw
                    stats = t.read_u(c, goofy + 0x5C0, 8)
                    t.write_mem(c, stats + 0x180, struct.pack("<i", t.read_u(c, stats + 0x184)))
            if goofy:
                g = peek.read(c.game.h, goofy + 0x180, 0x500)
                w = t.read_u(c, goofy + 0xD60, 8)
                if w:
                    b = peek.read(c.game.h, w + 0x120, 0x584)
                    u = lambda at, f, src=b, base=0x120: struct.unpack_from(f, src, at - base)
                    at, him = u(0x670, "<3f"), u(0x670, "<3f", g, 0x180)
                    rows.append((now, u(0x180, "<i", g, 0x180)[0], u(0x2B8, "<Q", g, 0x180)[0] != 0, u(0x6A0, "<I")[0],
                                 u(0x180, "<i")[0], u(0x120, "<I")[0], u(0x124, "<I")[0], tuple(round(x) for x in at), tuple(round(x) for x in him)))
        except (OSError, struct.error, TypeError):
            asked = 0
        time.sleep(0.012)


def throws(rows):
    """[(start, seconds, farthest from him, his motion, the shield's motion)]: the shield off his hand and 60 or more away."""
    out, run = [], []
    for r in [*rows, None]:
        if r and r[3] == 0:
            run.append(r)
            continue
        if run and max(math.dist(x[7], x[8]) for x in run) >= 60:
            out.append((run[0][0], run[-1][0] - run[0][0], max(math.dist(x[7], x[8]) for x in run), run[0][1], run[len(run) // 2][4]))
        run = []
    return out


def pictures(copies, rows, stop):
    """Both screens in the middle of one throw, for your eyes."""
    left = {c.name: c for c in copies}
    while left and not stop.is_set():
        for n, c in list(left.items()):
            if rows[n] and rows[n][-1][3] == 0 and 250 < math.dist(rows[n][-1][7], rows[n][-1][8]) < 2000:
                bench.screenshot(c.hwnd, os.path.join(t.OUT, f"goofy_throw_{n}.png"))
                del left[n]
        time.sleep(0.03)


def start_fight(copies, a):
    load_both(copies, a.slot, a.room)
    for c in copies:
        only_throw(c)
    bench.debug("A", 12, 4, 9, 0, 0, 0, 0, 0, 0, fmt="<IiBBBBHHHH")
    bench.wait("both in 04/09", lambda: all(c.room() == (4, 9) and c.game.sora() for c in copies), 90, copies)
    time.sleep(8)
    bench.debug("A", 19, (a.spawn or 0x12D) | 4 << 16)
    time.sleep(3)


def goofy_throw(copies, a, out):
    start_fight(copies, a)
    seconds, rows, seen, stop = 75 if a.seconds == 420 else a.seconds, {c.name: [] for c in copies}, {c.name: {} for c in copies}, threading.Event()
    recs = [threading.Thread(target=record, args=(c, rows[c.name], seen[c.name], stop)) for c in copies]
    recs.append(threading.Thread(target=pictures, args=(copies, rows, stop)))
    for r in recs:
        r.start()
    end, start = time.time() + seconds, copies[0].game.sora()
    try:
        while time.time() < end:
            copies[0].game.pad.run(["tap", "cross", "wait", "500", "tap", "cross", "wait", "1500"])  # the Host fights: Goofy joins in
            me = copies[0].game.sora()
            if me and start and math.dist(me[:3], start[:3]) > 900:  # swings at nothing walked him off, Goofy after him (reg63: no throw at all)
                bench.debug("A", 15, start[0], start[1] - 30, start[2], fmt="<Iifff")
            i11.alive_or_fail(copies)
    finally:
        stop.set()
        for r in recs:
            r.join()
    folder = os.path.join(ROOT, "build", "bench", "goofy")
    os.makedirs(folder, exist_ok=True)
    got, spins = {}, {}
    for c in copies:
        path = os.path.join(folder, f"{time.strftime('%H%M%S')}_{c.name}_{os.getpid()}.txt")
        with open(path, "w", encoding="utf-8") as f:
            f.writelines(repr(r) + "\n" for r in rows[c.name])
        got[c.name] = throws(rows[c.name])
        off = sum(r[3] == 0 for r in rows[c.name])
        out.append(f"{c.name}: {len(rows[c.name])} looks, the shield off his hand in {off}; throws {len(got[c.name])}; kept in {os.path.relpath(path, ROOT)}")
        out.extend(f"   {time.strftime('%H:%M:%S', time.localtime(s))} {n:.1f} s, up to {far:.0f} away, his motion {m}, the shield's {w}" for s, n, far, m, w in got[c.name][:8])
        motions = {}
        for r in rows[c.name]:
            motions[r[1]] = motions.get(r[1], 0) + 1
        spins[c.name] = sum(r[3] != 0 and r[4] >= 0 for r in rows[c.name])
        out.append(f"   his motions {dict(sorted(motions.items(), key=lambda x: -x[1])[:12])}; in his hand with a motion of its own in {spins[c.name]} looks")
    if len(got["A"]) < 3:
        raise bench.Failed("SETUP FAILURE: fewer than 3 throws in the Host's game")
    same = len(got["A"]) == len(got["B"]) and all(abs(x[2] - y[2]) <= max(40, 0.3 * x[2]) and abs(x[1] - y[1]) <= 0.4 for x, y in zip(got["A"], got["B"]))
    return same and spins["B"] <= spins["A"] + 10


def shield_of(c):
    """(Goofy, his shield, off his hand, how far) in c's game; None while he isn't there."""
    for i in range(2):
        g = t.read_u(c, c.game.base + t.FRIEND_SLOTS + 8 * i, 8)
        if g and bench.model_of(c, g).startswith("P_EX030"):
            w = t.read_u(c, g + 0xD60, 8)
            place = lambda x: struct.unpack("<3f", peek.read(c.game.h, x + 0x670, 12))
            return g, w, bool(w) and t.read_u(c, w + 0x6A0, 4) == 0, math.dist(place(g), place(w)) if w else 0.0
    return None


def shield_menu(copies, a, out):
    host, client = copies
    start_fight(copies, a)
    u = lambda c, x, n=4: t.read_u(c, c.game.base + x, n)
    menu = lambda c: u(c, 0x7435D0, 1)
    item = lambda c: u(c, t.RECORDS + 2 * 0x114, 2)
    with open(os.path.join(ROOT, "build", "catalog", "items.json"), encoding="utf-8") as f:
        new = next(i for i in json.load(f) if i["type"] == "Shield" and i["id"] not in (item(host), item(client)))
    for c in copies:
        t.write_mem(c, c.game.base + 0x9ACE30 + new["bag"], b"\x01")
    had, was = item(client), {c.name: bench.model_of(c, shield_of(c)[1]) for c in copies}

    def press(c, *steps, wait=1200):
        c.game.pad.run([*steps, "wait", str(wait)])
        i11.alive_or_fail(copies)

    def row(c):  # the open list's highlighted row
        w = u(c, t.CAMP_WIDGET, 8)
        return sum(struct.unpack("<h", peek.read(c.game.h, w + k, 2))[0] for k in (0, 0x12)) if w else -1

    def to_row(c, k):
        for _ in range(12):
            if row(c) == k:
                return
            press(c, "tap", "down" if row(c) < k else "up", wait=400)
        raise bench.Failed(f"SETUP FAILURE: {c.name}: row {k} not reached")

    def close(c):
        for _ in range(5):
            if menu(c) == 0xFF:
                break
            press(c, "tap", "circle", wait=900)

    end, hero, tries = time.time() + 300, host.game.sora(), 0
    while True:
        if time.time() > end:
            raise bench.Failed(f"SETUP FAILURE: the shield never left his hand with the Client's menu open ({tries} tries)")
        if int(time.time() * 2) % 4 == 0:
            host.game.pad.send(btn=t.scene.buttons("cross"), ms=60)
        me = host.game.sora()
        if me and math.dist(me[:3], hero[:3]) > 900:
            bench.debug("A", 15, hero[0], hero[1] - 30, hero[2], fmt="<Iifff")
        i11.alive_or_fail(copies)
        g, _, off, _ = shield_of(client) or (0, 0, True, 0)
        if off or t.read_u(client, g + 0x180) != 192:
            time.sleep(0.008)
            continue
        tries, t0, foes = tries + 1, time.time(), i11.enemies(client)
        # the wind-up lasts about 1.45 s: each try another moment of its end
        while time.time() - t0 < 1 + 0.05 * ((tries - 1) % 10) and not shield_of(client)[2]:
            for e in foes:
                t.write_mem(client, e + 0x4DC, bytes(4))
            t.write_mem(client, client.game.base + 0x2A11410, struct.pack("<f", 60.0))  # the state changes at once, not after its delay
            time.sleep(0.004)
        pressed, at = shield_of(client)[2], time.time() - t0
        press(client, "tap", "start", wait=1500)
        when, at, air = at, menu(client), shield_of(client)[2]
        out.append(f"try {tries}: Start {when:.2f} s into the wind-up, the shield {'off' if pressed else 'in'} his hand; the Client's menu {at:#x} "
                   f"(0x0A the full one), the Host's {menu(host):#x}; the shield {'in the air' if air else 'in his hand'} with the menu open")
        if at == 0x0A and air:
            break
        for e in foes:
            t.write_mem(client, e + 0x4DC, struct.pack("<I", 2))
        close(client)
        bench.wait("both menus closed", lambda: all(menu(c) == 0xFF for c in copies), 15, copies)
        time.sleep(1)
    press(client, "tap", "cross", wait=2000)
    to_row(client, 2)
    press(client, "tap", "cross", wait=2000)  # Goofy's gear, the cursor on his shield
    to_row(client, 0)
    press(client, "tap", "cross", wait=1500)
    for _ in range(4):
        press(client, "tap", "cross", wait=1500)
        if item(client) != had:
            break
        if u(client, t.CAMP_SCREEN) == 2:
            press(client, "tap", "cross")
        press(client, "tap", "down", wait=400)
    air = shield_of(client)[2]
    out.append(f"Goofy's shield {was}: item {had} -> {item(client)} in the Client's record, {item(host)} in the Host's; "
               f"the old one still in the air in the Client's game as the menu closes: {air}")
    if item(client) == had or not air:
        raise bench.Failed("SETUP FAILURE: no new shield, or the old one was back in his hand first")
    close(client)
    bench.wait("both menus closed", lambda: all(menu(c) == 0xFF for c in copies), 15, copies)
    time.sleep(1)
    good, stop = True, time.time() + 10
    lists = {}
    while time.time() < stop:
        i11.alive_or_fail(copies)
        for c in copies:
            g, w, _, _ = shield_of(c)
            ends = tuple(t.read_u(c, g + 0x158 + k, 8) for k in (0xD8, 0xE0))
            lists[c.name] = [("his shield" if e == w + 0x158 else "nothing" if not e else "ANOTHER") for e in ends], bench.model_of(c, w) if w else "-"
        time.sleep(0.2)
    for c in copies:
        ends, model = lists[c.name]
        ok = (c is host or model not in ("-", was[c.name])) and ends == ["his shield"] * 2  # the Host's, on a wait screen, gets it in the next room
        good &= ok
        out.append(f"{c.name}: he holds {model}; his motion list's first and last: {ends}: {'right' if ok else 'WRONG'}")
    out.extend("   " + l[:170] for c in copies for l in c.since(0) if "ends while off the hand" in l)
    return good


t.SCENARIOS.update({"goofy_throw": goofy_throw, "shield_menu": shield_menu})
if __name__ == "__main__":
    sys.exit(t.main())
