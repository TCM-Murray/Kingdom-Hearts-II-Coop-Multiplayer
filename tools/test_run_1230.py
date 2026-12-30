"""The faults of the two-PC run of 2026-12-30 (docs/BENCHES.md).

    py tools/test_run_1230.py same_room_blade --slot 59        TODO 1.544
    py tools/test_run_1230.py lion_cure --slot 23 --by B|A     TODO 1.542 and 1.543: --by is the player held at low HP
    py tools/test_run_1230.py lion_cure --slot 23 --by B --pick 1   both low, the Client a bit lower and over 600 from Donald

same_room_blade: the Client equips another Keyblade, then the Cerberus Cup's arena (06/09) loads five times in a row, as between its
matches. PASS = after every load each player's double on the other screen holds that player's Keyblade.
lion_cure: Pride Lands' hyena fight (0A/02), one player held at low HP beside Donald, the other over 600 away (within 500 the mod shares
the Host's own Cure, which hides the fault), no potions on Donald and Goofy. PASS = every hit of Donald's Cures is on that player,
and each of his casts (attack spells too: the same motion) starts on the Client's screen.
"""
import math, os, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import netbench  # noqa: E402
import test_extra_copy as t  # noqa: E402
from test_extra_copy import bench, find, head, load_both, menu_swap, menu_weapon, peek, read_u, write_mem  # noqa: E402

NAME = {"A": "Host", "B": "Client"}
WEAPON, MOTION, CLOCK, SHEET = 0xD60, 0x180, 0x19C, 0x5C0  # on an actor
CUP = (0x06, 0x09)
LIONS = (0x0A, 0x02)  # program 51: the hyenas, where he cast in the run
CURE = 191  # P_LK020's Cure, 98 frames
ITEMS = [t.SORA_RECORD + 0x114 * n + 0x34 for n in (1, 2)]  # Donald's and Goofy's 8 item slots, then their 8 refills (OpenKH SaveCharacter)


def alive_or_fail(copies):
    for c in copies:
        c.lines()
        if c.crash or not c.alive():
            raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")


def setup(what, cond, seconds, copies):
    try:
        bench.wait(what, cond, seconds, copies)
    except bench.Failed as e:
        alive_or_fail(copies)
        raise bench.Failed(f"SETUP FAILURE: {e}")


def blade_of(c, actor):
    w = read_u(c, actor + WEAPON, 8) if actor else 0
    return bench.model_of(c, w).replace("_ROXAS", "") if w else "none"


def same_room_blade(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    menu_swap(copies, client, menu_weapon(a.peer_blade or 2, 3000), "the Client's Keyblade change")
    time.sleep(3)
    own = {c.name: blade_of(c, head(c)) for c in copies}
    out.append(f"the Host's own Keyblade {own['A']}, the Client's {own['B']}")
    if own["A"] == own["B"] or "none" in own.values():
        out.append("SETUP FAILURE: the two players must hold different Keyblades")
        return False
    ok, was, again = True, {}, 0
    for n in range(1, 6):
        marks = {c.name: c.mark() for c in copies}
        bench.warp(*CUP, 190)
        setup(f"load {n} of 06/09 in both", lambda: all(find(c.since(marks[c.name]), "live: room epoch") and c.room() == CUP and c.game.sora()
                                                       and netbench.find_copy(c.game) for c in copies), 60, copies)
        time.sleep(6)  # a rebuild waits for a quiet moment, 1 s after the one before
        alive_or_fail(copies)
        for c, other in ((host, "B"), (client, "A")):
            copy = netbench.find_copy(c.game)
            got, mine = blade_of(c, copy), blade_of(c, head(c))
            same = was.get(c.name) == copy
            again += same
            was[c.name] = copy
            good = got == own[other] and mine == own[c.name]
            ok = ok and good
            out.append(f"load {n}, the {NAME[c.name]}'s screen: the {NAME[other]}'s double holds {got}, its own Sora {mine}; the double at "
                       f"{copy:#x}{' again' if same else ''}: {'right' if good else 'WRONG'}")
            bench.screenshot(c.hwnd, os.path.join(t.OUT, f"same_room_blade_{n}_{c.name}.png"))
    out.append(f"doubles at the very address of the one before: {again} of 8")
    if not again:
        out.append("SETUP FAILURE: no double came back at its old address: the fault can't show")
        return False
    return ok


def lion_cure(copies, a, out):
    host, client = copies
    low, other = (client, host) if a.by == "B" else (host, client)
    load_both(copies, a.slot, a.room)
    bench.warp(*LIONS, 51)
    setup("both in 0A/02", lambda: all(c.room() == LIONS and c.game.sora() for c in copies), 90, copies)
    time.sleep(6)
    donald = {c.name: bench.actor_by_model(c, "P_LK020") for c in copies}
    if not all(donald.values()):
        out.append(f"SETUP FAILURE: no lion Donald in this party ({[bench.model_of(host, x) for x, _ in bench.actors(host)][:6]})")
        return False
    hp = lambda c: struct.unpack("<ii", peek.read(c.game.h, read_u(c, head(c) + SHEET, 8), 8))
    rows, stop = {"A": [], "B": []}, threading.Event()

    def sample():
        while not stop.is_set():
            for c in copies:
                try:
                    motion, clock = read_u(c, donald[c.name] + MOTION), struct.unpack("<f", peek.read(c.game.h, donald[c.name] + CLOCK, 4))[0]
                    rows[c.name].append((time.time(), motion, clock))
                except OSError:
                    pass
            time.sleep(0.01)

    sampler = threading.Thread(target=sample, daemon=True)
    sampler.start()
    m = host.mark()
    bench.debug(low.name, 16, a.low)
    apart, end, rounds = [], time.time() + 120, 0
    both = a.by == "B" and a.pick == 1  # he casts for the Host beside him, and the Client is lower
    needs = "the Sora copy" if a.by == "B" and not both else "our Sora"
    cures = lambda: [l for l in find(host.since(m), f"needs help {needs}") if "P_LK020" in l and "action exe+0x1CC1A0" in l and f"motion {CURE}" not in l]
    x, y, z = host.game.sora()[:3]
    at = lambda c, actor: t.actor_pos(c, actor)
    corners = [(x + dx, y - 60, z + dz) for dx, dz in ((1500, 0), (-1500, 0), (0, 1500), (0, -1500), (1100, 1100), (-1100, -1100))]
    while time.time() < end:
        alive_or_fail(copies)
        for c in copies:
            for addr in ITEMS:
                write_mem(c, c.game.base + addr, bytes(32))
        now, top = hp(low)
        if low is host or both:
            write_mem(host, read_u(host, head(host) + SHEET, 8), struct.pack("<i", 8 if both else a.low))
        if low is client and now > top // 4:
            bench.debug(other.name, 3, 1)
        d = at(host, donald["A"])
        near, far = (other, low) if both else (low, other)
        bench.debug(near.name, 15, d[0] + 120, d[1] - 30, d[2], fmt="<Iifff")
        p = far.game.sora()
        gap = math.dist(p[:3], d)
        if gap < 700:  # to the corner that is furthest from Donald
            bench.debug(far.name, 15, *max(corners, key=lambda k: math.dist(k, d)), fmt="<Iifff")
        if s := read_u(host, donald["A"] + SHEET, 8):  # his MP kept full: he spends it on attacks
            write_mem(host, s + 0x180, struct.pack("<I", read_u(host, s + 0x184)))
        apart.append(round(gap))
        if rounds < 3 and (rounds := len(cures())) == 3:
            end = time.time() + 5  # its last cast, the HP still held
        time.sleep(0.25)
    bench.debug(low.name, 16, 0)
    time.sleep(3)
    stop.set()
    sampler.join()
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(t.OUT, f"lion_cure_{a.by}_{c.name}.png"))

    def casts(name):
        """When each Cure starts: his motion becomes the Cure's, or its clock falls back."""
        found, before = [], (0, 0, 0.0)
        for r in rows[name]:
            if r[1] == CURE and (before[1] != CURE or r[2] < before[2] - 20):
                found.append(r[0])
            before = r
        return found

    on = {n: casts(n) for n in rows}
    # The Client plays what it hears a moment later: its start counts within 1.2 s of the Host's.
    missed = [x for x in on["A"] if not any(-0.1 < y - x < 1.2 for y in on["B"])]
    first = on["A"][0] if on["A"] else 0
    out.append(f"Donald's casts: {len(on['A'])} on the Host's screen, {len(on['B'])} on the Client's; not started on the Client's: "
               f"{[f'{x - first:.1f} s' for x in missed]} after the first")
    for x in missed[:4]:  # both screens around it: every change of motion and every fall of the clock, in seconds from the Host's start
        for n in rows:
            near = [r for r in rows[n] if -1.5 < r[0] - x < 2.5]
            steps = [f"{q[0] - x:+.2f}: {q[1]} at {q[2]:.0f}" for p, q in zip(near, near[1:]) if q[1] != p[1] or q[2] < p[2] - 5]
            out.append(f"   around {x - first:.1f} s, the {NAME[n]}'s: {steps}")
    if not on["A"]:
        out.append("SETUP FAILURE: Donald cast no Cure")
        return False
    lines = host.since(m)
    client_hits, host_hits = len(find(lines, "a Cure on the Sora copy heals")), len([l for l in find(lines, "our Sora +") if "from a Cure" in l])
    on_low, on_other = (client_hits, host_hits) if a.by == "B" else (host_hits, client_hits)
    out.append(f"the two players {min(apart)} to {max(apart)} apart, mostly {sorted(apart)[len(apart) // 2]}")
    out.append(f"his Cures{' (picked for the Host)' if both else ''} for the {NAME[low.name]}: {rounds}; their hits on the {NAME[low.name]} {on_low}, on the {NAME[other.name]} {on_other}; "
               f"potions used {len(find(lines, 'uses item'))}")
    if rounds < 2:
        out.append("SETUP FAILURE: Donald picked fewer than two Cures for that player")
        return False
    for l in find(lines, "'s Cure takes the other player")[:6]:
        out.append(f"   {l[:190]}")
    turns = [l for l in find(client.since(0), "world: ours#") if "P_LK0" in l]
    out.append(f"Donald's and Goofy's clocks set to the Host's: {len(turns)} times (the log's first 30) {[l.split('motion', 1)[1].strip() for l in turns][:14]}")
    good, shown = on_low >= rounds and not on_other, not missed
    out.append(f"1.542, his Cures heal the {NAME[low.name]}: {'right' if good else 'WRONG'}; 1.543, his casts on the Client's screen: {'right' if shown else 'WRONG'}")
    return good and shown


t.SCENARIOS.update({f.__name__: f for f in (same_room_blade, lion_cure)})
if __name__ == "__main__":
    sys.exit(t.main())
