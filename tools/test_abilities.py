"""The benches of the abilities (docs/BENCHES.md, category Abilities): each scenario's text says what it shows and what PASS means.

    py tools/test_abilities.py <scenario> --slot 59 [--case broken] [test_extra_copy.py's options]   (all but abil_attacks: --env KH2COOP_GOD=0)
Each round gives the abilities to one player and takes them from the other, so an ability that works for the wrong player shows too.
--case broken takes them out of the stat sheets again after the check that they are there: the scenario must then FAIL.
"""
import itertools, math, os, re, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_issue11 as i11  # noqa: E402  (also takes --case out of the arguments)
import test_extra_copy as t  # noqa: E402
from test_issue11b import f32, sampler, warp  # noqa: E402
from test_extra_copy import bench, head, load_both, peek, read_u, write_mem  # noqa: E402

BROKEN = i11.CASE == "broken"
MOTION, SHEET = 0x180, 0x5C0
SECOND_CHANCE, ONCE_MORE, DEFENDER, DAMAGE_CONTROL = 415, 416, 414, 542
SURVIVE = (SECOND_CHANCE, ONCE_MORE, DEFENDER, DAMAGE_CONTROL)
DUSK = 0x13E


def switch(c, on, off):
    """Sora's record, in memory only (his sheet takes it at the next room load): one entry of each of `on` equipped, none of `off`."""
    at = c.game.base + t.RECORDS + 0x54
    ab = list(struct.unpack("<80H", peek.read(c.game.h, at, 160)))
    ab = [v & 0x7FFF if (v & 0x7FFF) in (*on, *off) else v for v in ab]
    for item in on:
        i = ab.index(item) if item in ab else ab.index(0)
        ab[i] = 0x8000 | item
    write_mem(c, at, struct.pack("<80H", *ab))


def sheet(c, actor=0):
    return read_u(c, (actor or head(c)) + SHEET, 8)


def settle(copies, m):
    """After the warp of m into 06/0D: until each game has built the other's sheet there and moves their Sora, then 2.5 s (in 8 logs a last
    sheet came 0.75 s after the load at most); 6 s in all if that never shows."""
    end = time.time() + 6
    while time.time() < end and not all(
            any("copy sheet: built" in l for l in new) and any("puppet: driving the Sora copy" in l for l in new)
            for new in (list(itertools.dropwhile(lambda l: "load barrier: released" not in l, c.since(m[c.name]))) for c in copies)):
        time.sleep(0.1)
    time.sleep(max(0.0, min(2.5, end - time.time())))


def underdrome(copies, on, every, first):
    """Both in 06/0D (no programs, no companions) with sheets built from the records: on = {copy name: the ones of `every` it gets}."""
    for c in copies:
        switch(c, on[c.name], every)
        write_mem(c, c.game.base + 0x9A98B0 + 0x3534 + 4 * 6 + 1, bytes([0x12, 0x12]))
    if not first:
        warp(copies, 0x02, 0x28, 0, 0, 0)
    settle(copies, warp(copies, 0x06, 0x0D, 0, 0, 0))


def survive_fields(c, s):
    """What the sheet s says of the four: (Second Chance, Once More, Defender's points, Damage Control's share of the HP)."""
    return (read_u(c, s + 0x1DC) >> 31 & 1, read_u(c, s + 0x1E0) & 1, read_u(c, s + 0x204, 1), round(f32(c, s + 0x248), 3))


class Arena:
    """Dusks for each player, who is kept beside its first and far from the other's; their HP and the Dusks' strength held by a thread.
    want[name] = the HP to hold, or a function of the motion that gives it (None = leave it); base[name] = (strength over the
    player's defense, cap, floor) of that player's Dusks."""

    def __init__(self, copies):
        self.copies, self.host, self.friend = copies, copies[0], copies[1]
        self.want, self.base, self.stop = {c.name: None for c in copies}, {}, threading.Event()
        self.rows, self.foes, self.keep = {c.name: [] for c in copies}, {}, {c.name: True for c in copies}
        self.copy = t.copy_actor(self.host)
        if not self.copy:
            raise bench.Failed("SETUP FAILURE: no copy of the Client in the Host's game")

    def body(self, name):
        """That player in the Host's game, where every hit is worked out."""
        return head(self.host) if name == "A" else self.copy

    def full(self, c):
        return read_u(c, sheet(c) + 4)

    def spawn(self, names, each=3):
        for name in names:
            before = set(i11.enemies(self.host))
            bench.debug("A", 19, DUSK | each << 16)
            bench.wait(f"{each} Dusks", lambda: len(set(i11.enemies(self.host)) - before) >= each, 15, self.copies)
            self.foes[name] = sorted(set(i11.enemies(self.host)) - before)
            time.sleep(0.5)
        every = [e for foes in self.foes.values() for e in foes]
        if len({sheet(self.host, e) for e in every}) < len(every):
            raise bench.Failed("SETUP FAILURE: the Dusks share one stat sheet")
        threading.Thread(target=self.hold, daemon=True).start()
        threading.Thread(target=self.near, daemon=True).start()

    def hold(self):
        h = self.host
        while not self.stop.is_set():
            for c in self.copies:
                try:
                    want = self.want[c.name]
                    if callable(want):
                        want = want(read_u(c, head(c) + MOTION))
                    if want is not None:
                        write_mem(c, sheet(c), struct.pack("<i", want))
                    body = self.body(c.name)
                    if c.name in self.base and self.foes.get(c.name):
                        over, cap, floor = self.base[c.name]
                        for foe in self.foes[c.name]:
                            s = sheet(h, foe)
                            write_mem(h, s, peek.read(h.game.h, s + 4, 4))
                            write_mem(h, s + 0x188, struct.pack("<H", read_u(h, sheet(h, body) + 0x18C, 2) + over))
                            write_mem(h, s + 0x198, struct.pack("<2i", cap, floor))
                        self.rows[c.name].append((i11.clock(), read_u(h, sheet(h, body)),
                                                  {e: read_u(h, e + MOTION) for foes in self.foes.values() for e in foes}))
                except (OSError, TypeError, struct.error, bench.Failed):
                    pass
            time.sleep(0.005)

    def near(self):
        """A player further than 350 from its Dusk goes beside it (each game moves its own)."""
        while not self.stop.is_set():
            for c in self.copies:
                try:
                    foe = next(iter(self.foes.get(c.name, ())), 0)
                    if foe and self.keep[c.name] and read_u(c, head(c) + MOTION) not in (252, 253):
                        x, y, z = t.actor_pos(self.host, foe)
                        px, _, pz = t.actor_pos(self.host, self.body(c.name))
                        if math.hypot(px - x, pz - z) > 350:
                            bench.debug(c.name, 15, x + 120, y - 30, z, fmt="<Iifff")
                except (OSError, TypeError, struct.error, bench.Failed):
                    pass
            time.sleep(0.7)

    def hits(self, name, mark):
        """The hits on that player since `mark` (a mark of the Host's log): (time, damage, its HP and the Dusk's motion just before, its own motion)."""
        text = "hit compare: on our Sora: " if name == "A" else "hit compare: on the copy: "
        got, rows = [], self.rows[name]
        for l in self.host.since(mark):
            if text in l and (g := re.search(r": (-?\d+) raw.*by M_EX990 \(exe\+0x([0-9A-Fa-f]+)\), motion (-?\d+)", l)):
                when, foe = i11.at(l), self.host.game.base + int(g[2], 16)
                was = [r for r in rows[-20000:] if when - 0.25 < r[0] < when - 0.002]
                if was:
                    got.append((when, int(g[1]), was[-1][1], was[-1][2].get(foe), int(g[3])))
        return got


def check_fields(copies, arena, on, out):
    """Both sheets of each player (its own, and its copy's in the Host's game) as asked, or a setup failure."""
    good = True
    for c in copies:
        want = tuple(v if k in on[c.name] else 0 for k, v in ((SECOND_CHANCE, 1), (ONCE_MORE, 1), (DEFENDER, 3), (DAMAGE_CONTROL, 0.25)))
        seen = {survive_fields(c, sheet(c)), survive_fields(arena.host, sheet(arena.host, arena.body(c.name)))}
        good &= seen == {want}
        out.append(f"  {'Host' if c.name == 'A' else 'Client'}: full HP {arena.full(c)}, abilities (Second Chance, Once More, Defender, Damage Control) "
                   f"{want}, its sheets say {sorted(seen)}{'' if seen == {want} else ': NOT AS ASKED'}")
    if not good:
        out.append("SETUP FAILURE: a stat sheet isn't as asked")
    return good


def strip(arena):
    """--case broken: the abilities out of every sheet that decides, over and over (our copy's sheet is built again)."""
    def run():
        while not arena.stop.is_set():
            for c in arena.copies:
                for g, s in ((c, sheet(c)), (arena.host, sheet(arena.host, arena.body(c.name)))):
                    if not s:  # that Sora is being built again
                        continue
                    write_mem(g, s + 0x1DC, struct.pack("<2I", read_u(g, s + 0x1DC) & 0x3FFFFFFF, read_u(g, s + 0x1E0) & ~1))
                    write_mem(g, s + 0x204, b"\0")
                    write_mem(g, s + 0x248, struct.pack("<f", 0.0))
            time.sleep(0.01)
    threading.Thread(target=run, daemon=True).start()


def abil_damage(copies, a, out):
    """Defender and Damage Control, one player with both, the other with neither, then the reverse. A Dusk hits each player at one HP
    over a quarter of the full HP, then at a quarter with a hit no defense can lower, then at a quarter with one it can. PASS = at a
    quarter the hits on the one with them are halved (Damage Control), and lower still when defense counts (Defender); those on the
    other one are the same in all three. Hits are compared by the Dusk's own motion. Run it with GOD=0."""
    load_both(copies, a.slot, a.room)
    good, known = True, {}  # known: every hit an attack has, seen above a quarter of the HP on either player
    for n, who in enumerate("AB"):
        on = {c.name: (DEFENDER, DAMAGE_CONTROL) if c.name == who else () for c in copies}
        underdrome(copies, on, SURVIVE, not n)
        arena = Arena(copies)
        try:
            out.append(f"round {n + 1}: the {'Host' if who == 'A' else 'Client'} has both, the other neither")
            if not check_fields(copies, arena, on, out):
                return False
            if BROKEN:
                strip(arena)
            seen = {c.name: {} for c in copies}
            for part, over, cap, floor, extra in (("above", 0, 7, 7, 1), ("quarter", 0, 7, 7, 0), ("defense", 7, 9999, 1, 0)):
                for c in copies:
                    arena.base[c.name] = (over, cap, floor)
                    arena.want[c.name] = arena.full(c) // 4 + extra
                if not arena.foes:
                    arena.spawn("AB")
                time.sleep(1.5)
                m, end = arena.host.mark(), time.time() + 45
                while time.time() < end:
                    i11.alive_or_fail(copies)
                    for c in copies:
                        got = {}
                        for _, raw, hp, motion, _ in arena.hits(c.name, m):
                            if hp == arena.want[c.name]:
                                got.setdefault(motion, []).append(raw)
                        seen[c.name][part] = got
                    if all(sum(len(v) for k, v in seen[c.name][part].items() if part == "above" or k in seen[c.name]["above"]) >= 5 for c in copies):
                        break
                    time.sleep(0.5)
            for c in copies:
                for motion, raws in seen[c.name]["above"].items():
                    known.setdefault(motion, set()).update(raws)  # an attack can hit twice (4, then 10) and one player meet the 10 only
            for c in copies:
                s, has = seen[c.name], bool(on[c.name])
                line, ok, pairs = [], True, 0
                for motion in s["above"]:
                    base = known[motion]
                    low, dfn = set(s["quarter"].get(motion, [])), set(s["defense"].get(motion, []))
                    if not low or not dfn:
                        continue
                    pairs += 1
                    half = {math.ceil(x / 2) for x in base}
                    fine = low <= half and max(dfn) < max(half) and dfn <= {x for x in range(1, max(half))} if has else low <= base and dfn <= base
                    ok &= fine
                    line.append(f"motion {motion}: above {sorted(base)}, at a quarter {sorted(low)}, with defense {sorted(dfn)}{'' if fine else ' WRONG'}")
                name = "Host" if c.name == "A" else "Client"
                if not pairs:
                    out.append(f"SETUP FAILURE: {name}: no Dusk attack seen in all three parts: {s}")
                    return False
                good &= ok
                out.append(f"  {name} ({'with' if has else 'without'}): " + "; ".join(line))
        finally:
            arena.stop.set()
    out.append("PASS rule: with them halved and lowered, without them unchanged: " + ("right" if good else "WRONG"))
    return good


def abil_lives(copies, a, out):
    """Second Chance, one player with it, the other without, then the reverse: a real Dusk's deadly hit at full HP. PASS = the one with it
    keeps 1 HP, the one without goes down. (Once More: abil_once_more.) Run it with GOD=0 and DOWN_SECONDS=8."""
    load_both(copies, a.slot, a.room)
    good = True
    for n, who in enumerate("AB"):
        on = {c.name: (SECOND_CHANCE,) if c.name == who else () for c in copies}
        underdrome(copies, on, SURVIVE, not n)
        arena = Arena(copies)
        try:
            out.append(f"round {n + 1}: the {'Host' if who == 'A' else 'Client'} has it, the other doesn't")
            if not check_fields(copies, arena, on, out):
                return False
            if BROKEN:
                strip(arena)
            full = {c.name: arena.full(c) for c in copies}
            for c in copies:
                arena.want[c.name], arena.base[c.name] = full[c.name], (0, 1, 1)
            arena.spawn("AB", 1)
            time.sleep(2)
            for c in copies:
                has, name = bool(on[c.name]), "Host" if c.name == "A" else "Client"
                mine, m, hits, end = c.mark(), arena.host.mark(), 0, time.time() + 60
                arena.want[c.name], arena.base[c.name] = None, (0, 9999, 9999)
                while time.time() < end and not hits:
                    i11.alive_or_fail(copies)
                    # Only a hit on a player who stands or walks: one still reeling from the other Dusk's (motions 10 to 39) may take nothing.
                    hits = sum(h[1] >= full[c.name] and not 10 <= h[4] <= 39 for h in arena.hits(c.name, m))
                    if not hits and 1 < read_u(c, sheet(c)) < full[c.name]:  # a weak hit first (it began before the Dusks got strong)
                        write_mem(c, sheet(c), struct.pack("<i", full[c.name]))
                    time.sleep(0.02)
                arena.base[c.name] = (0, 1, 1)
                time.sleep(0.8)
                hp = read_u(c, sheet(c))  # 0 = the second one down: a Game Over, with no 'lethal hit' line
                down = not hp or any("took a lethal hit" in l for l in c.since(mine))
                arena.want[c.name] = None if down else full[c.name]
                if not hits:
                    out.append(f"SETUP FAILURE: {name}: no deadly hit in 60 s")
                    return False
                ok = (not down and hp == 1) if has else down
                good &= ok
                out.append(f"  {name} {'with' if has else 'without'} Second Chance: {'went down' if down else f'still up with {hp} HP'}: {'right' if ok else 'WRONG'}")
                if not hp:
                    out.append("  both down at once: the Game Over ends the run")
                    return False
                if down:
                    bench.wait(f"the {name} up again", lambda: any("downed: control is back" in l for l in c.since(mine)), 40, copies)
                    arena.want[c.name] = full[c.name]
                time.sleep(2)
        finally:
            arena.stop.set()
    out.append("PASS rule: with it 1 HP kept, without it down: " + ("right" if good else "WRONG"))
    return good


def abil_once_more(copies, a, out):
    """Once More against a real combo (the user's idea, 2027-01-01): Sephiroth's opening attack (04/01, 4B), its RC not pressed, catches
    both players at once: one hit as he grabs, then half a second later 13 or more small ones in 0.8 s, then none for 1.5 s. One player
    has Once More, the other doesn't, then the reverse; each is put at 12 HP between the grab and the small hits. PASS = the one with it
    ends the combo up at 1 HP after at least 3 deadly hits, the one without goes down. Run it with GOD=0 and DOWN_SECONDS=8."""
    load_both(copies, a.slot, a.room)
    for n, who in enumerate("AB"):
        for _ in range(3):  # he can miss one of them
            for c in copies:
                switch(c, (ONCE_MORE,) if c.name == who else (), SURVIVE)
            m = warp(copies, 0x04, 0x01, 0x4B, 0x4B, 0x4B)
            fields = {c.name: survive_fields(c, sheet(c))[:2] for c in copies}
            if fields != {c.name: (0, int(c.name == who)) for c in copies}:
                out.append(f"SETUP FAILURE: (Second Chance, Once More) in the sheets: {fields}")
                return False
            caught, low, ends, end = {}, {}, {}, time.time() + 20
            up = lambda c: not ends[c.name][1] or any("downed: control is back" in l for l in c.since(low[c.name][1]))
            while time.time() < end and not (len(ends) == 2 and all(up(c) for c in copies)):
                i11.alive_or_fail(copies)
                for c in copies:
                    now, s = time.time(), sheet(c)
                    if not s:  # its Sora is being built again
                        continue
                    if BROKEN:
                        write_mem(c, s + 0x1E0, struct.pack("<I", read_u(c, s + 0x1E0) & ~1))
                    if c.name not in caught or (c.name in ends and up(c)):
                        write_mem(c, s, peek.read(c.game.h, s + 4, 4))  # full HP outside the combo
                        if c.name not in caught and read_u(c, head(c) + MOTION) == 254:
                            caught[c.name] = now
                    elif c.name not in low and now - caught[c.name] >= 0.15:
                        low[c.name] = now, c.mark()
                        write_mem(c, s, struct.pack("<i", 12))
                    elif c.name in low and c.name not in ends and now - low[c.name][0] >= 2:
                        hp = read_u(c, s)  # 0 = the second one down: a Game Over, with no 'lethal hit' line
                        ends[c.name] = hp, not hp or any("took a lethal hit" in l for l in c.since(low[c.name][1])), i11.clock()
                        end = now + 40
                if len(ends) == 2 and all(e[1] for e in ends.values()):
                    break  # both down is a Game Over, and a wrong result already
                time.sleep(0.01)
            if len(ends) == 2:
                break
            warp(copies, 0x04, 0x06)
        else:
            out.append(f"SETUP FAILURE: round {n + 1}: his opening attack never caught both players (caught: {sorted(caught)})")
            return False
        good = True
        for c in copies:
            hp, down, judged = ends[c.name]
            combo = [l for l in c.since(low[c.name][1]) if i11.at(l) < judged]
            left, kept = 12, sum("Once More: lethal" in l for l in combo)
            for raw in (int(g[1]) for l in combo if c.name == "A" and (g := re.search(r"hit compare: on our Sora: (\d+) raw.*by N_HB630", l))):
                left, kept = (left - raw, kept) if left > raw else (1, kept + 1)  # the Host's own game trims without a word in the log
            ok = (not down and hp == 1 and kept >= 3) if c.name == who else down
            good &= ok
            out.append(f"round {n + 1}: the {'Host' if c.name == 'A' else 'Client'} {'with' if c.name == who else 'without'} Once More: "
                       f"{'went down' if down else f'still up with {hp} HP, {kept} deadly hits kept'}: {'right' if ok else 'WRONG'}")
        if not good:
            return False
        warp(copies, 0x04, 0x06)
    return True


# Each growth ability at a level of its own, so the sheet's level bytes (+0x1F0 on) can't be mixed up: High Jump 1, Quick Run 2,
# Aerial Dodge 3, Glide MAX, Dodge Roll 1. A record holds one level of each.
GROWTH = (94, 99, 104, 109, 564)
GROWTH_ALL = (*range(94, 110), *range(564, 568))
CIRCLE, SQUARE = 0x2000, 0x8000
MOVES = {  # what the player presses, the motions the ability plays, the ones that must not come
    "High Jump": (lambda p: p.send(btn=CIRCLE, ms=500), (201,), (202, 205, 209)),
    "Aerial Dodge": (lambda p: (p.send(btn=CIRCLE, ms=250), p.send(ms=200), p.send(btn=CIRCLE, ms=120)), (201, 202), (205, 209)),
    "Glide": (lambda p: (p.send(btn=CIRCLE, ms=450), p.send(btn=SQUARE, ly=1.0, ms=1200)), (201, 205), (202, 209)),
    "Dodge Roll": (lambda p: (p.send(btn=SQUARE, ly=1.0, ms=70), p.send(ly=1.0, ms=330)), (209,), (201, 203)),
    "Quick Run": (lambda p: p.send(btn=SQUARE, ly=1.0, ms=850), (209, 203), (201, 205)),
}


def compare_track(doer, copy, start):
    """The copy's track against the doer's: (lag, mean distance, 95 % of the samples under, highest points' difference)."""
    import bisect
    mine = [r for r in doer if start <= r[0] <= start + 2.6]
    times = [r[0] for r in copy]
    best = None
    for k in range(4, 70):
        lag, dist = k / 100, []
        for r in mine[::3]:
            i = bisect.bisect_left(times, r[0] + lag)
            if i < len(copy):
                dist.append(math.dist(r[1][1], copy[i][1][1]))
        if dist and (best is None or sum(dist) / len(dist) < best[1]):
            dist.sort()
            best = (lag, sum(dist) / len(dist), dist[int(len(dist) * 0.95)])
    seen = [r for r in copy if start + best[0] <= r[0] <= start + 2.6 + best[0]]
    return (*best, abs(min(r[1][1][1] for r in mine) - min(r[1][1][1] for r in seen)))


def moves_of(rows, start, end):
    """The motions of `rows` in order: (motion, when it began), those of a jump or a growth ability only."""
    got, last = [], None
    for when, (motion, _) in rows:
        if start <= when <= end and motion != last:
            last = motion
            if motion == 3 or 201 <= motion <= 209 and motion != 204:
                got.append((motion, when))
    return got


def abil_moves(copies, a, out):
    """High Jump, Aerial Dodge, Glide, Dodge Roll and Quick Run (06/0D, nobody else there), one player with all five and the other
    with none, then the reverse; each player does each move --pick times (default 2). PASS = the one with them does the move and the
    one without never does; the copy on the other screen plays the same motions in the same order, each within 0.5 s, and follows the
    same path (mean distance 40 at its best lag, highest point within 25)."""
    load_both(copies, a.slot, a.room)
    good = True
    for n, who in enumerate("AB"):
        on = {c.name: GROWTH if c.name == who else () for c in copies}
        underdrome(copies, on, GROWTH_ALL, not n)
        out.append(f"round {n + 1}: the {'Host' if who == 'A' else 'Client'} has all five, the other none")
        for c in copies:
            want = (1, 2, 3, 4, 1) if on[c.name] else (0,) * 5
            got = tuple(peek.read(c.game.h, sheet(c) + 0x1F0, 5))
            if got != want:
                out.append(f"SETUP FAILURE: {c.name}'s sheet has the levels {got}, not {want}")
                return False
            if BROKEN:
                write_mem(c, sheet(c) + 0x1F0, bytes(5))
        spots = {c.name: t.actor_pos(c, head(c)) for c in copies}
        out.append(f"  they stand at {[tuple(round(v) for v in s) for s in spots.values()]}")
        for c, other in (copies, copies[::-1]):
            name, has, copy = "Host" if c.name == "A" else "Client", bool(on[c.name]), t.copy_actor(other)
            stop, mine, seen = threading.Event(), [], []
            look = lambda g, x: (read_u(g, x + MOTION), t.actor_pos(g, x))
            sampler(stop, lambda: look(c, head(c)), mine)
            sampler(stop, lambda: look(other, copy), seen)
            try:
                for move, (press, plays, never) in MOVES.items():
                    for _ in range(a.pick or 2):
                        i11.alive_or_fail(copies)
                        bench.debug(c.name, 15, spots[c.name][0], spots[c.name][1] - 30, spots[c.name][2], fmt="<Iifff")
                        time.sleep(1.2)
                        start = i11.clock()
                        press(c.game.pad)
                        time.sleep(2.8)
                        did, shown = moves_of(mine, start, start + 2.6), moves_of(seen, start, start + 3.2)
                        ids = [m for m, _ in did]
                        right = [m for m in ids if m in plays] == list(plays) and not set(ids) & set(never) if has else not [m for m in ids if m > 200]
                        lags = [round(y[1] - x[1], 2) for x, y in zip(did, shown)]
                        same = ids == [m for m, _ in shown] and all(0 < v < 0.5 for v in lags)
                        lag, mean, most, high = compare_track(mine, seen, start)
                        path = mean <= 40 and high <= 25
                        good &= right and same and path
                        out.append(f"  {name} {'with' if has else 'without'} {move}: plays {ids}{'' if right else ' WRONG'}; the copy {[m for m, _ in shown]} "
                                   f"{lags} s later{'' if same else ' WRONG'}; path {mean:.0f} off (95 % under {most:.0f}) at {lag:.2f} s, "
                                   f"top {high:.0f} off{'' if path else ' WRONG'}")
            finally:
                stop.set()
    out.append("PASS rule: with them the move, without them none, the copy the same: " + ("right" if good else "WRONG"))
    return good


CROSS, R1 = 0x4000, 0x0800
SOLDIER, KNOCKER = 0x12D, 0x14
# Each action ability: (bit in the sheet's block, how it is done, distance from the enemy, its motion, the attack ids its hits carry).
# Bits from 03system.bin's item rows, motions and ids from kept logs, distances from 00battle.bin's ptya (MODLOG 131).
ATTACKS = {
    "Slapshot": (90, "open", 80, 162, (890,)),
    "Dodge Slash": (91, "open", 190, 163, (1007, 1898, 1899)),
    "Flash Step": (177, "open", 300, 169, (1896, 1897)),
    "Slide Dash": (92, "open", 450, 164, (968, 975)),
    "Vicinity Break": (180, "around", 90, 170, (1869,)),
    "Guard Break": (93, "finish", 90, 165, (876,)),
    "Explosion": (94, "finish", 90, 166, (911, 912)),
    "Upper Slash": (18, "square1", 90, 161, (170,)),
    "Finishing Leap": (95, "square2", 90, 167, (854,)),
    "Aerial Spiral": (98, "air", 120, 192, (1131,)),
    "Aerial Finish": (100, "airfinish", 90, 194, (915, 916, 917, 927)),
    "Magnet Burst": (179, "airfinish", 90, 197, (1901, 1903)),  # the finisher with another enemy at the side
    "Horizontal Slash": (99, "airsquare", 90, 193, (963, 967)),
    "Aerial Sweep": (97, "below", 80, 191, (909,)),
    "Aerial Dive": (178, "below", 80, 196, (1882,)),
    "Counterguard": (96, "block", 90, 171, (1581,)),
    "Retaliating Slash": (101, "thrown", 110, 172, (1582, 1583)),
    "Guard": (1, "guard", 200, 173, ()),
}
COMBO_MASTER = 173


def abil_attacks(copies, a, out):
    """Each action ability, one at a time, by --by (B = the Client, A = the Host) on an enemy kept alive in 06/0D: up to 8 tries until two
    were played, then two tries with it off. Switched in the stat sheet, which the game reads at each press. PASS, for each ability that
    was played: the other screen's copy plays it too within 0.6 s, a hit of its own attack lands in the Host's game (the Client's:
    'played whole' with its id) and the enemy loses HP in both games; and with it off it never comes. Those never played, or whose
    swings met nobody, are listed: at most 3 may be. --pick N runs only the Nth. Run it with god mode on (the default)."""
    host, friend = copies
    doer, other = (host, friend) if a.by == "A" else (friend, host)
    load_both(copies, a.slot, a.room)
    underdrome(copies, {c.name: () for c in copies}, (), True)
    copy, stop = [t.copy_actor(other)], threading.Event()
    lost = {c.name: [] for c in copies}  # (when, how much)
    foes = lambda c: [e for e in i11.enemies(c) if read_u(c, sheet(c, e) + 4) > 0]

    def keep():  # the enemies at 600 of 600 HP in both games (what they lose is counted), the combo's numbers as without gear
        while not stop.is_set():
            try:
                for c in copies:
                    for e in foes(c):
                        x = sheet(c, e)
                        hp, top = struct.unpack("<2i", peek.read(c.game.h, x, 8))
                        if top == 600 and 0 < hp < 600:
                            lost[c.name].append((i11.clock(), 600 - hp))
                        if (hp, top) != (600, 600) and hp > 0:
                            write_mem(c, x, struct.pack("<2i", 600, 600))
                write_mem(doer, sheet(doer) + 0x200, bytes([3, 3, 1]))
            except (OSError, TypeError, struct.error, bench.Failed):
                pass
            time.sleep(0.03)

    def bits(on):
        x, block = sheet(doer) + 0x1D0, 0
        for b, *_ in ATTACKS.values():
            block |= 1 << b
        have = int.from_bytes(peek.read(doer.game.h, x, 24), "little") & ~block | sum(1 << b for b in on)
        write_mem(doer, x, have.to_bytes(24, "little"))

    def beside(dist, foe):
        x, y, z = t.actor_pos(doer, foe)
        px, _, pz = t.actor_pos(doer, head(doer))
        away = math.hypot(px - x, pz - z) or 1.0
        bench.debug(doer.name, 15, x + dist * (px - x) / away, y - 30, z + dist * (pz - z) / away, fmt="<Iifff")

    def locked():
        menu = read_u(doer, head(doer) + 0xDC0, 8)
        return bool(menu and read_u(doer, menu + 0xBE8) == 2 and bench.decode(doer, read_u(doer, menu + 0xBEC)) in foes(doer))

    def landed():  # the doer's swing took HP in its own game
        return sum(n for _, n in lost[doer.name])

    def until(fn, secs):
        end = time.time() + secs
        while time.time() < end:
            if fn():
                return True
            time.sleep(0.01)
        return False

    motion = lambda: read_u(doer, head(doer) + MOTION)
    pad = doer.game.pad

    def play(how):
        tap = lambda btn, gap=120: (pad.send(btn=btn, ms=60), pad.send(ms=gap))
        if how in ("open", "around", "below"):
            tap(CROSS)
        elif how == "finish":
            for _ in range(9):
                tap(CROSS)
        elif how in ("square1", "square2", "airsquare"):
            if how == "airsquare":
                pad.send(btn=CIRCLE, ms=250)
            for k in range(2 if how == "square2" else 1):
                was = landed()
                for _ in range(4):
                    tap(CROSS, 100)
                    if until(lambda: landed() > was, 0.25):
                        break
            for _ in range(8):
                tap(SQUARE, 60)
        elif how in ("air", "airfinish"):
            pad.send(btn=CIRCLE, ms=280)
            for _ in range(1 if how == "air" else 9):
                tap(CROSS)
        elif how == "block":
            end = time.time() + 6
            while time.time() < end and motion() != 171:
                tap(CROSS if motion() == 42 else SQUARE, 40)
        elif how == "thrown":
            bench.debug(doer.name, 35, 4 | 60 << 8)
            until(lambda: 16 <= motion() <= 19, 1.0)
            time.sleep(0.2)
            for _ in range(10):
                tap(SQUARE, 50)
        elif how == "guard":
            tap(SQUARE)

    threading.Thread(target=keep, daemon=True).start()
    mine, seen, good, never = [], [], True, []
    sampler(stop, lambda: read_u(doer, head(doer) + MOTION), mine, 0.006)
    sampler(stop, lambda: read_u(other, copy[0] + MOTION), seen, 0.006)
    try:
        for n, (name, (bit, how, dist, plays, ids)) in enumerate(ATTACKS.items(), 1):
            if a.pick and n != a.pick:
                continue
            obj, need = (KNOCKER, 1) if how == "below" else (SOLDIER, 3 if how == "block" or name == "Magnet Burst" else 4 if how == "around" else 2 if name == "Explosion" else 1)
            always = [COMBO_MASTER] + [1] * (how == "block")  # 1 = Guard: no counter without a block
            flyer = any(x.startswith("M_EX780") for _, x in bench.actors(host))
            if flyer != (how == "below"):  # the other kind goes: each ability has only the enemies it is about
                warp(copies, 0x02, 0x28, 0, 0, 0)
                settle(copies, warp(copies, 0x06, 0x0D, 0, 0, 0))
                copy[0] = t.copy_actor(other)
            if len(foes(host)) < need:
                bench.debug("A", 19, obj | need - len(foes(host)) << 16)
                time.sleep(4)
            tries, did_instead = {True: [], False: []}, []
            for on in (True, False):
                if not on and not any(x[0] for x in tries[True]):
                    break  # never played with it on: tries with it off would say nothing (not read below)
                bits([bit] * on + always)
                for _ in range(8 if on else 2):
                    i11.alive_or_fail(copies)
                    near = sorted(foes(doer), key=lambda e: math.dist(t.actor_pos(doer, e), t.actor_pos(doer, head(doer))))
                    if not near:
                        bench.debug("A", 19, obj | need << 16)
                        time.sleep(4)
                        continue
                    if not locked():
                        pad.send(btn=R1, ms=80)
                        pad.send(ms=150)
                    if how == "around" and len(near) > 1:  # between two that stand close: one in front, the other behind
                        spot = lambda e: t.actor_pos(doer, e)
                        pair = lambda: min(itertools.combinations(near, 2), key=lambda p: math.dist(spot(p[0]), spot(p[1])))
                        until(lambda: math.dist(*map(spot, pair())) < 220, 12)
                        (x, y, z), (x2, _, z2) = map(spot, pair())
                        bench.debug(doer.name, 15, (x + x2) / 2, y - 30, (z + z2) / 2, fmt="<Iifff")
                    else:
                        beside(dist, near[0])
                    time.sleep(0.15)
                    until(lambda: motion() in (0, 1, 2), 2.0)  # down from the teleport's height
                    m, start = host.mark(), i11.clock()
                    play(how)
                    time.sleep(1.4)
                    began = [r[0] for r in mine if r[0] >= start and r[1] == plays]
                    shown = [r[0] for r in seen if began and r[0] >= began[0] and r[1] == plays]
                    hits = [int(g[1]) for l in host.since(m) if (g := re.search(r"world: friend hit our#.*played whole \(part \d+, attack (\d+)", l))]
                    if on and not began:
                        did_instead.append(list(dict.fromkeys(r[1] for r in mine if r[0] >= start and r[1] > 5)))
                    tries[on].append((bool(began), round(shown[0] - began[0], 2) if shown else None,
                                      [h for h in hits if h in ids], {k: sum(n for at, n in v if at > (began[0] + 0.12 if began else start)) for k, v in lost.items()}))
                    if on and sum(x[0] and (not ids or x[3][doer.name] > 0) for x in tries[on]) >= 2:
                        break
            did = [x for x in tries[True] if x[0]]
            if not did:
                never.append(name)
                out.append(f"  {name}: never played in {len(tries[True])} tries (how: {how}, from {dist}); played instead {did_instead}, locked {locked()}")
                continue
            struck = [x for x in did if x[3][doer.name] > 0]
            copied = all(x[1] is not None and x[1] < 0.6 for x in did)
            told = not ids or not struck or (all(min(x[3].values()) > 0 for x in struck) if doer is host
                                             else any(x[2] for x in struck) and all(x[3]["A"] > 0 for x in did if x[2]))
            if ids and not struck:  # it came, but met nobody in the doer's own game: its hits weren't tried
                never.append(f"{name} (hit nobody)")
            off = not any(x[0] for x in tries[False])
            ok = copied and told and off
            good &= ok
            out.append(f"  {name}: played {len(did)} of {len(tries[True])}, on the other screen {[x[1] for x in did]} s later{'' if copied else ' WRONG'}; "
                       + (f"hits with its id {[x[2] for x in did]}, HP lost (Host, Client) {[(x[3]['A'], x[3]['B']) for x in did]}{'' if told else ' WRONG'}; " if ids else "")
                       + f"with it off {'never' if off else 'STILL PLAYED: WRONG'}")
    finally:
        stop.set()
    if len(never) > (0 if a.pick else 3):
        out.append(f"SETUP FAILURE: {len(never)} abilities not tried in full: {never}")
        return False
    out.append(f"not tried in full: {never or 'none'}; PASS rule: " + ("right" if good else "WRONG"))
    return good


DRAW, JACKPOT, LUCKY, MP_HASTE, MP_RAGE, DAMAGE_DRIVE, DRIVE_BOOST = BOOSTS = (405, 406, 407, 413, 412, 396, 397)
KINGDOM_KEY = 0x29  # a Keyblade without a boost of its own
BOXES = range(0x3B8, 0x3BC)  # PRIZE_BOX_YELLOW to GREEN: a dropped item


def boost_fields(c, s):
    """Draw's reach, Jackpot, Lucky Lucky, MP Haste's rate, MP Rage, Damage Drive, Drive Boost, as the sheet s adds them up."""
    return tuple(round(f32(c, s + o), 2) for o in (0x208, 0x238, 0x23C, 0x20C, 0x22C, 0x228, 0x210))


def prizes(c):
    """The orbs and munny on that game's floor: {address: (place, can be picked up, somebody is taking it)}."""
    got, item = {}, read_u(c, read_u(c, read_u(c, c.game.base + 0x2A24E40, 8) + 0xBF8, 8) + 0x10, 8)
    while item and len(got) < 256:
        got[item] = (struct.unpack("<3f", peek.read(c.game.h, item, 12)), read_u(c, item + 0x28) & 1, bool(read_u(c, item + 0x48, 8)))
        item = bench.decode(c, read_u(c, item + 0x24))
    return got


def boxes(c):
    return {x for x, _ in bench.actors(c) if read_u(c, read_u(c, x + 0x918, 8)) in BOXES}


def abil_boosts(copies, a, out):
    """Draw, Jackpot, Lucky Lucky, MP Haste, MP Rage, Damage Drive and Drive Boost (06/0D, no companions, a Keyblade without any):
    one player with one of each, the other with none, then the reverse. PASS = in each game its own player's only:
    - its MP comes back 1.25 times as fast; a Dusk's hits give it MP and Drive (75 and 50 for a full HP bar), 2.4 times the Drive
      and no MP while its MP comes back; the other player gets neither.
    - three Soldiers felled by the Host, then three by the Client: 6 prizes each in the game of the one with them, 4 in the other's;
      an item for each of the 9 rolls against fewer over all 18 (TEST SETTING: a Soldier's items set to 67 in 100 in both games).
    - it picks prizes up from 245 away, the other from 120. Run it with GOD=0."""
    load_both(copies, a.slot, a.room)
    good = True
    for n, who in enumerate("AB"):
        on = {c.name: BOOSTS if c.name == who else () for c in copies}
        for c in copies:
            write_mem(c, c.game.base + t.RECORDS, struct.pack("<H", KINGDOM_KEY))
        underdrome(copies, on, (*BOOSTS, 404, 421, 422, 540), not n)
        out.append(f"round {n + 1}: the {'Host' if who == 'A' else 'Client'} has all seven, the other none")
        for c, other in (copies, copies[::-1]):
            want = (125.0, 0.5, 0.5, 1.25, 75.0, 50.0, 1.2) if on[c.name] else (0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 1.0)
            got = [boost_fields(c, sheet(c)), boost_fields(other, sheet(other, t.copy_actor(other)))]
            if got != [want, want]:
                out.append(f"SETUP FAILURE: {c.name}'s sheets (own, its copy's) say {got}, not {want}")
                return False
        if BROKEN:
            for c in copies:
                write_mem(c, sheet(c) + 0x208, struct.pack("<f", 0.0))
                write_mem(c, sheet(c) + 0x20C, struct.pack("<3f", 1.0, 1.0, f32(c, sheet(c) + 0x214)))
                write_mem(c, sheet(c) + 0x228, bytes(8))
                write_mem(c, sheet(c) + 0x238, bytes(8))
        name = {"A": "Host", "B": "Client"}

        # 1. hits taken, first with MP left, then while it comes back
        arena, stop, rows = Arena(copies), threading.Event(), {c.name: [] for c in copies}
        for c in copies:
            arena.base[c.name] = (0, 12, 12)
        state = lambda c: (read_u(c, sheet(c)), read_u(c, sheet(c) + 0x180), read_u(c, sheet(c) + 0x1B0, 1) + 100 * read_u(c, sheet(c) + 0x1B1, 1), f32(c, sheet(c) + 0x1BC))

        def refill(c):  # HP full, 10 MP and no Drive again once a hit has been counted
            write_mem(c, sheet(c), peek.read(c.game.h, sheet(c) + 4, 4))
            write_mem(c, sheet(c) + 0x1B0, bytes(2))
            if f32(c, sheet(c) + 0x1C0) <= 0:
                write_mem(c, sheet(c) + 0x180, struct.pack("<i", 10))
        try:
            arena.spawn("AB")
            for back in (False, True):
                for c in copies:
                    if back:
                        bench.debug(c.name, 31, 1)  # MP 0, 3000 to come back
                    rows[c.name] = []
                time.sleep(0.5)
                hits = {c.name: [] for c in copies}
                speed = {c.name: [] for c in copies}

                def taken(c):
                    while not stop.is_set() and len(hits[c.name]) < 4:
                        refill(c)
                        time.sleep(0.1)
                        was, t0 = state(c), i11.clock()
                        while not stop.is_set() and state(c)[0] >= was[0]:
                            time.sleep(0.005)
                        time.sleep(0.6)
                        now = state(c)
                        if back:
                            speed[c.name].append((was[3] - now[3]) / (i11.clock() - t0))
                        hits[c.name].append((was[0] - now[0], now[1] - was[1], now[2] - was[2]))
                workers = [threading.Thread(target=taken, args=(c,), daemon=True) for c in copies]
                for w in workers:
                    w.start()
                end = time.time() + 40
                while time.time() < end and any(w.is_alive() for w in workers):
                    i11.alive_or_fail(copies)
                    for c in copies:
                        if len(hits[c.name]) >= 4:  # counted: the Dusks go on hitting it, and at 0 HP it's a Game Over for both
                            refill(c)
                    time.sleep(0.2)
                for c in copies:
                    has, full = bool(on[c.name]), arena.full(c)
                    if len(hits[c.name]) < 2:
                        out.append(f"SETUP FAILURE: the {name[c.name]} was hit {len(hits[c.name])} times in 40 s")
                        return False
                    ok = True
                    for hp, mp, drive in hits[c.name]:
                        ok &= abs(drive - hp / full * 50 * (2.4 if back else 1) * has) <= 2 and (back or abs(mp - hp / full * 75 * has) <= 2)
                    if back:
                        rate = sum(speed[c.name]) / len(speed[c.name])
                        ok &= abs(rate / 60 - (1.25 if has else 1.0)) < 0.08
                    good &= ok
                    out.append(f"  {name[c.name]} {'with' if has else 'without'}, {'MP coming back' if back else 'MP left'}: (HP lost, MP, Drive) {hits[c.name]}"
                               + (f", MP back at {rate:.0f} a second" if back else "") + ("" if ok else " WRONG"))
        finally:
            stop.set()
            arena.stop.set()
        warp(copies, 0x02, 0x28, 0, 0, 0)  # the Dusks go
        settle(copies, warp(copies, 0x06, 0x0D, 0, 0, 0))

        # 2. prizes and items of a kill, and the reach
        for c in copies:
            table = read_u(c, c.game.base + 0x2AE5858, 8)
            row = next((r for r in range(table + 8, table + 8 + 0x18 * read_u(c, table + 4), 0x18) if read_u(c, r, 2) == 1), 0)
            if not row:
                out.append(f"SETUP FAILURE: {c.name} has no drop row 1")
                return False
            write_mem(c, row + 0xC, struct.pack("<6H", *(1, 67) * 3))
        home = t.actor_pos(copies[0], head(copies[0]))
        place = lambda c, x, z: bench.debug(c.name, 15, x, home[1] - 30, z, fmt="<Iifff")
        made, items, reach = ({(g.name, k): [] for g in copies for k in "AB"} for _ in range(3))
        for killer, away in (copies, copies[::-1]):
            for _ in range(3):
                i11.alive_or_fail(copies)
                place(copies[0], home[0], home[2])
                time.sleep(1.0)
                before = set(i11.enemies(copies[0]))
                bench.debug("A", 19, SOLDIER | 1 << 16)
                bench.wait("a Soldier in both games", lambda: set(i11.enemies(copies[0])) - before and i11.enemies(copies[1]), 15, copies)
                time.sleep(2)
                foe = (set(i11.enemies(copies[0])) - before).pop()
                fx, _, fz = t.actor_pos(copies[0], foe)
                ang = math.atan2(home[2] - fz, home[0] - fx)
                place(away, fx + 800 * math.cos(ang + 1.5), fz + 800 * math.sin(ang + 1.5))
                counts = {g.name: 0 for g in copies}
                fell, done = {g.name: 0 for g in copies}, threading.Event()

                def count(g):
                    last = t.prize_free(g)
                    old = boxes(g)  # an address is used again once an older item is gone: each new one counts when it comes
                    while not done.is_set():
                        try:
                            v = t.prize_free(g)
                            if v is not None and last is not None and v < last:
                                counts[g.name] += last - v
                            last = v
                            here = boxes(g)
                            fell[g.name] += len(here - old)
                            old = here
                        except OSError:
                            pass
                        time.sleep(0.015)
                for g in copies:
                    threading.Thread(target=count, args=(g,), daemon=True).start()
                end = time.time() + 20
                while foe in i11.enemies(copies[0]) and read_u(copies[0], sheet(copies[0], foe)) and time.time() < end:
                    write_mem(copies[0], sheet(copies[0], foe), struct.pack("<i", 1))
                    mine = next(iter(i11.enemies(killer)), 0)
                    if mine:
                        x, y, z = t.actor_pos(killer, mine)
                        place(killer, x + 100 * math.cos(ang), z + 100 * math.sin(ang))
                        time.sleep(0.15)
                    killer.game.pad.run(["tap", "cross", "wait", "150"] * 2)
                place(killer, fx + 800 * math.cos(ang - 1.5), fz + 800 * math.sin(ang - 1.5))  # nobody picks them up yet
                time.sleep(2.5)
                done.set()
                for g in copies:
                    made[g.name, killer.name].append(counts[g.name])
                    items[g.name, killer.name].append(fell[g.name])

                def walk(g, side):  # 15 nearer each time; how far away was the first prize it took
                    for d in range(500, 40, -15):
                        place(g, fx + d * math.cos(ang + side), fz + d * math.sin(ang + side))
                        end = time.time() + 0.15
                        while time.time() < end:
                            px, _, pz = t.actor_pos(g, head(g))
                            taken = [math.hypot(px - q[0][0], pz - q[0][2]) for q in prizes(g).values() if q[2]]
                            if taken:
                                reach[g.name, killer.name].append(round(max(taken)))
                                return
                            time.sleep(0.008)
                bench.both(lambda g: walk(g, 1.5 if g is away else -1.5), copies)
        for g in copies:
            has = bool(on[g.name])
            every = [x for k in "AB" for x in made[g.name, k]]
            drops = [sum(items[g.name, k]) for k in "AB"]
            far = [x for k in "AB" for x in reach[g.name, k]]
            want = 6 if has else 4  # an orb left from the last kill, taken in the same frame, makes one count one short
            ok_made = sorted(every)[2] == want and all(want - 1 <= n <= want for n in every)
            ok_items = drops == [9, 9] if has else sum(drops) < 18
            ok_far = bool(far) and (205 <= max(far) <= 250 if has else 85 <= max(far) <= 125)  # nearer ones hadn't landed yet
            good &= ok_made and ok_items and ok_far
            out.append(f"  {name[g.name]}'s game, {'with' if has else 'without'}: prizes of the Host's kills {made[g.name, 'A']}, of the Client's {made[g.name, 'B']}"
                       f"{'' if ok_made else ' WRONG'}; items {drops} of 9 and 9{'' if ok_items else ' WRONG'}; picks up from {far}{'' if ok_far else ' WRONG'}")
    out.append("PASS rule: each player's own boosts, in its own game only: " + ("right" if good else "WRONG"))
    return good


def dance_prizes(copies, a, out):
    """TODO 1.532: Demyx's water forms (0x4A0), beaten by the Client with Wild Dance (397, 504, 504) in the Underdrome, the Host 900 away:
    they end their own act inside the kill, then drop their prizes in the same frame: 1 a form, 2 with Jackpot. Round 1 only the Host has
    Jackpot, round 2 only the Client. PASS = most of those forms drop 2 in the game of the one who has it, 1 in the other's."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    got, good = {}, True
    for n, who in enumerate("AB"):
        for c in copies:
            write_mem(c, c.game.base + t.RECORDS, struct.pack("<H", KINGDOM_KEY))
        underdrome(copies, {c.name: (JACKPOT,) if c.name == who else () for c in copies}, (*BOOSTS, 404, 421, 422, 540), not n)
        stop, seen = threading.Event(), {c.name: [] for c in copies}

        def count(c):
            last = t.prize_free(c)
            while not stop.is_set():
                v = t.prize_free(c)
                if v is not None and last is not None and v < last:
                    seen[c.name].append((i11.clock(), last - v))
                last = v
                time.sleep(0.008)
        for c in copies:
            threading.Thread(target=count, args=(c,), daemon=True).start()
        forms = lambda c: [x for x, m in bench.actors(c) if m.startswith("M_EX880") and t.actor_pos(c, x)]
        m, end, put = host.mark(), time.time() + 100, 0.0
        inside = lambda: [i11.at(l) for l in host.since(m) if "trap_vacuum_destroy(" in l and "(inside another call)" in l]
        try:
            while time.time() < end and len(inside()) < 4:
                i11.alive_or_fail(copies)
                if len(forms(host)) < 2:
                    bench.debug("A", 19, (a.spawn or 0x4A0) | 3 << 16)
                    time.sleep(3)
                near = forms(friend)
                if near and time.time() - put > 4:
                    put = time.time()
                    x, y, z = t.actor_pos(friend, near[0])
                    bench.debug("B", 15, x + 70.0, y + 5.0, z, fmt="<Iifff")
                    bench.debug("A", 15, x - 900.0 if x > 0 else x + 900.0, y - 20.0, z, fmt="<Iifff")
                friend.game.pad.run(bench.MASH_TRIANGLE)
                for c in copies:
                    c.lines()
            time.sleep(1.5)
        finally:
            stop.set()
        every = {c.name: [next((k for at, k in seen[c.name] if -0.03 < at - fell < (0.08 if c is host else 0.6)), 0) for fell in inside()] for c in copies}
        got[who] = {g: [k for k in v if k] for g, v in every.items()}  # 0: it only ended a move, it didn't fall
        right = {g: sum(k == (2 if g == who else 1) for k in v) * 2 > len(v) for g, v in got[who].items()}
        out.append(f"round {n + 1}, Jackpot on the {'Host' if who == 'A' else 'Client'} only: prizes of the forms that ended their act inside the kill: "
                   f"Host's game {got[who]['A']}{'' if right['A'] else ' WRONG'}, Client's {got[who]['B']}{'' if right['B'] else ' WRONG'}")
        if min(map(len, got[who].values())) < 2:
            out.append("SETUP FAILURE: fewer than two forms fell to the Client's dance")
            return False
        good &= all(right.values())
    return good


t.SCENARIOS.update({f.__name__: f for f in (abil_damage, abil_lives, abil_once_more, abil_moves, abil_attacks, abil_boosts, dance_prizes)})
if __name__ == "__main__":
    sys.exit(t.main())
