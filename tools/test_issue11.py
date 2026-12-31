"""The benches of GitHub issue 11 (sessions 128 and 129): each scenario's text says what it shows and what PASS means.

    py tools/test_issue11.py <scenario> --slot N [--case <name>] [test_extra_copy.py's options]
"""
import math, os, random, re, shutil, struct, sys, threading, time, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import kh2cmd  # noqa: E402
import netbench  # noqa: E402
import test_extra_copy as t  # noqa: E402
import test_new_game as ng  # noqa: E402
import test_roles as roles  # noqa: E402
from test_extra_copy import bench, copies_made, f3, find, head, load_both, OUT, peek, read_u, scene  # noqa: E402
from vpad import buttons  # noqa: E402

CASE = ""  # --case <name>: which round (test_extra_copy's --what has a fixed list)
if "--case" in sys.argv:
    _i = sys.argv.index("--case")
    CASE = sys.argv[_i + 1]
    del sys.argv[_i:_i + 2]


def counter0(c):
    m = read_u(c, c.game.base + 0x2A0FF68, 8)
    if not m:
        return None
    return struct.unpack("<i", peek.read(c.game.h, m + 0x160 + 0x38, 4))[0] if read_u(c, m + 0x160 + 0x18) & 1 else None


def wood_score(copies, a, out):
    """R4: a 100 Acre Wood minigame (--warp W,R,P in hex; default Hunny Slider 9,7,39), only the friend plays. REPRODUCED =
    its counter rises by itself and is put back, the host's score never changes."""
    host, friend = copies
    w = [int(x, 16) for x in (a.warp or "9,7,39").split(",")]
    load_both(copies, a.slot, a.room)
    marks = {c.name: c.mark() for c in copies}
    bench.warp(*w)
    bench.wait("both in the minigame's room", lambda: all(c.room() == (w[0], w[1]) for c in copies), 90, copies)
    t0, seen, shot = time.time(), {c.name: [] for c in copies}, 0
    n = 0
    while time.time() - t0 < (90 if a.seconds == 420 else a.seconds):
        for c in copies:
            c.lines()
            if c.crash or not c.alive():
                raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
            v = counter0(c)
            if not seen[c.name] or seen[c.name][-1][1] != v:
                seen[c.name].append((round(time.time() - t0, 2), v))
        # the how-to-play page: both; then the friend alone
        if time.time() - t0 < 25 and any(read_u(c, c.game.base + 0x2A16328, 1) or read_u(c, c.game.base + 0x7435D0, 1) == 0x0E for c in copies):
            bench.both(lambda c: c.game.pad.run(["tap", "cross", "wait", "400"]), copies)
        else:
            x = ("-1", "0", "1", "0")[n % 4]
            b = "circle" if w[1] == 8 else "cross"  # Balloon Bounce: B bounces
            friend.game.pad.run(["stick", x, "1" if w[1] != 8 else ("0.6", "-0.6")[n // 8 % 2], "200", "tap", b, "wait", "60"])
        n += 1
        if shot < 3 and time.time() - t0 > 20 + 20 * shot:
            for c in copies:
                bench.screenshot(c.hwnd, os.path.join(OUT, f"wood_{w[1]}_{shot}_{c.name}.png"))
            shot += 1
    put_back = find(friend.since(marks["B"]), "the host's")
    put_back = [l for l in put_back if "counter 0" in l and "by itself" in l]
    score = find(host.since(marks["A"]), "mission sync: counter 0 ")
    for c in copies:
        out.append(f"   {c.name}: counter 0 over time {seen[c.name][:40]}")
        out.extend("   " + c.name + " " + l[:200] for l in find(c.since(marks[c.name]), "mission sync:")[:6])
    out.append(f"the friend's own points put back {len(put_back)}: {[l[13:170] for l in put_back[:3]]}; the host's score changed {len(score)} times")
    out.append("REPRODUCED" if put_back and not score else "not reproduced")
    return bool(score)  # nobody scored: nothing tested


def join_mid_fight(copies, a, out):
    """R16: the friend joins while the host is already in Marluxia's fight (04/26 programs 0x91). --case quiet: it goes silent
    4 s as the host sees it come back; anything else: plain. --by B: it was never there before (no Continue Alone).
    REPRODUCED = the friend's control word stays 3 for 20 s in the room, or the host has no copy of it there."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    m = host.mark()
    friend.proc.kill()
    bench.wait("the host sees the link lost", lambda: find(host.since(m), "link watch: connection lost"), 25, [host])
    time.sleep(2)
    bench.debug("A", 10, 3)
    bench.wait("playing on", lambda: find(host.since(m), "link watch: playing on with Donald and Goofy"), 20, [host])
    time.sleep(3)
    late = a.pick == 0  # --pick 1: it arrives while his opening still runs
    new = bench.launch(a.run_env, names=("B",), keep_running=True)[0]
    copies[1] = friend = new
    m2 = host.mark()
    bench.debug("A", 12, 0x04, 0x26, 0, 0, 0x91, 0x91, 0x91, 0, fmt="<IiBBBBHHHH")
    bench.wait("the host in 04/26", lambda: host.room() == (0x04, 0x26) and host.game.sora(), 90, [host, new])
    word = lambda c: read_u(c, c.game.base + 0x2A171E8) & 3
    if late:
        time.sleep(3)
        bench.wait("his opening over", lambda: word(host) == 0, 60, [host, new])
        time.sleep(3)
    t0 = time.time()
    mb = new.mark()
    quiet = CASE == "quiet"
    import threading
    done = []

    def load():
        try:
            scene.load_slot(new.game, a.slot, None)
        except Exception as e:  # its own room check: the friend goes to the host's room instead
            done.append(str(e)[:120])
    th = threading.Thread(target=load)
    th.start()
    silenced, rows = 0.0, []
    while time.time() - t0 < 110:
        for c in copies:
            c.lines()
            if c.crash or not c.alive():
                raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
        if quiet and not silenced and find(host.since(m2), "co-op again"):
            bench.debug("B", 36, 4000)
            silenced = time.time() - t0
        try:
            r = (round(time.time() - t0, 1), host.room(), word(host), new.room(), word(new) if new.room() else None)
        except Exception:
            r = (round(time.time() - t0, 1), None, None, None, None)
        if not rows or rows[-1][1:] != r[1:]:
            rows.append(r)
        time.sleep(0.25)
    th.join(5)
    at = {}
    for c in copies:  # does each Sora walk when pushed?
        p = f3(c, head(c) + 0x70) if head(c) else None
        c.game.pad.run(["stick", "0", "1", "900"])
        q = f3(c, head(c) + 0x70) if head(c) else None
        at[c.name] = round(math.hypot(q[0] - p[0], q[2] - p[2])) if p and q else None
        bench.screenshot(c.hwnd, os.path.join(OUT, f"join_mid_{CASE}_{a.pick}_{c.name}.png"))
    keys = ("link watch:", "reloads so", "extra copy:", "load barrier: released", "already there", "the host is in")
    for c, mm in ((host, m2), (new, mb)):
        out.extend(f"   {c.name} " + l[:190] for l in [l for l in c.since(mm) if any(k in l for k in keys)][:22])
    out.append(f"rooms and control words over time (s, host room, word, friend room, word): {rows}")
    stuck = rows[-1][4] == 3 and rows[-1][3] == (4, 0x26)
    made = [l for l in copies_made(host.since(m2))]
    out.append(f"silenced at {silenced:.1f} s; load errors {done}; the friend's Sora stuck {stuck}; the host's copies made {len(made)}; walked {at}")
    bad = stuck or not made
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


def clock():
    x = time.time()
    lt = time.localtime(x)
    return lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec + x % 1


def at(l):
    k = re.match(r"(\d+):(\d+):(\d+\.\d+)", l)
    return int(k[1]) * 3600 + int(k[2]) * 60 + float(k[3]) if k else 0.0


def underdrome(copies, a, foes=(0x12D, 0x131, 0x12D, 0x131)):
    """block_sparks' room: save 59, 06/0D, no companions, these enemies made by the host."""
    load_both(copies, a.slot, a.room)
    for c in copies:
        t.write_mem(c, c.game.base + 0x9A98B0 + 0x3534 + 4 * 6 + 1, bytes([0x12, 0x12]))
    bench.debug("A", 12, 0x06, 0x0D, 0, 0, 0, 0, 0, 0, fmt="<IiBBBBHHHH")
    bench.wait("in the Underdrome 06/0D", lambda: all(c.room() == (0x06, 0x0D) and c.game.sora() for c in copies), 90, copies)
    time.sleep(6)
    for obj in foes:
        bench.debug("A", 19, obj | 1 << 16)
        time.sleep(1.5)
    if foes:
        bench.wait("the enemies in both", lambda: all(len(enemies(c)) >= len(foes) - 1 for c in copies), 20, copies)


def enemies(c):
    return [e for e, name in bench.actors(c) if name.startswith("M_")]


def full_mp(c):
    if sh := read_u(c, head(c) + 0x5C0, 8):
        t.write_mem(c, sh + 0x180, peek.read(c.game.h, sh + 0x184, 4))


def reflect_slot(c):
    for i in range(6):
        d = read_u(c, c.game.base + 0x2A23A80 + 0x50 * i + 0x48, 8)
        if d and 0xB1 <= read_u(c, d + 0x26, 2) <= 0xB3:
            return i
    raise bench.Failed(f"no Reflect in {c.name}'s menu")


def reflect_both(copies, a, out):
    """R17 and R18. Part 1 (with GOD=0 --hp): one player casts Reflect every 2.5 s far from the other, who stands among the
    enemies; hits on that other one with a barrier up against without. Part 2: both cast together / 0.15 / 0.4 / 3 s apart;
    each barrier attack (573) by its caster: how long it lived in each game, and whether it was cut."""
    import threading
    host, friend = copies
    underdrome(copies, a)
    slots = {c.name: reflect_slot(c) for c in copies}
    keeper = t.HpKeeper(copies)
    marks = {c.name: c.mark() for c in copies}
    stop, up = threading.Event(), {c.name: [] for c in copies}

    def watch(c):
        last = None
        while not stop.is_set():
            try:
                v = barrier(c)[0]
                if v != last:
                    up[c.name].append((clock(), v))
                last = v
            except (OSError, TypeError, struct.error):
                pass
            time.sleep(0.005)
    for c in copies:
        threading.Thread(target=watch, args=(c,), daemon=True).start()

    def live(c, s):  # was a barrier up in that game then?
        v = [x for x in up[c.name] if x[0] <= s]
        return bool(v and v[-1][1])

    rounds = []
    for caster, idle in ((host, friend), (friend, host)):
        t0, begin, cast, put = time.time(), clock(), 0.0, 0.0
        while time.time() - t0 < 40:
            for c in copies:
                c.lines()
                if c.crash or not c.alive():
                    raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
            if time.time() - put > 1.5:
                put = time.time()
                near = [q for q in (t.actor_pos(idle, e) for e in enemies(idle)) if q]
                if near:
                    bench.debug(idle.name, 15, near[0][0] + 90, near[0][1], near[0][2], fmt="<Iifff")
                    far = -1500.0 if near[0][0] > 0 else 1500.0
                    bench.debug(caster.name, 15, far, near[0][1], 0.0, fmt="<Iifff")
            if time.time() - cast > 2.5:
                cast = time.time()
                full_mp(caster)
                bench.debug(caster.name, 14, slots[caster.name])
            time.sleep(0.05)
        rounds.append((caster, idle, begin, clock()))
    fl = friend.since(marks["B"])
    for caster, idle, lo, hi in rounds:
        mine = [x for x in up[idle.name] if lo <= x[0] <= hi]
        secs = sum(b[0] - x[0] for x, b in zip(mine, mine[1:]) if x[1])
        if idle is friend:  # the host's hits on it: taken or refused by its own game
            took = [at(l) for l in fl if lo <= at(l) <= hi and "applied the peer's hit to our Sora" in l]
            ref = [at(l) for l in fl if lo <= at(l) <= hi and "the peer's hit" in l and "protected" in l]
        else:
            hl = host.since(marks["A"])
            took = [at(l) for l in hl if lo <= at(l) <= hi and "hit compare: on our Sora" in l]
            ref = []
        out.append(f"{caster.name} casts, {idle.name} idle {hi - lo:.0f} s: a barrier up {secs:.0f} s in the idle player's game; "
                   f"hits taken with it up {sum(live(idle, s) for s in took)}, without {sum(not live(idle, s) for s in took)}; "
                   f"refused with it up {sum(live(idle, s) for s in ref)}, without {sum(not live(idle, s) for s in ref)}")
    # part 2
    for c, x in ((host, -300.0), (friend, 300.0)):
        bench.debug(c.name, 15, x, 0.0, -1200.0, fmt="<Iifff")
    time.sleep(2)
    order = []
    for gap, first in [(None, host), (None, friend)] + [(g, f) for f in (host, friend) for g in (0.0, 0.15, 0.4, 3.0)]:
        for _ in range(3):
            for c in copies:
                full_mp(c)
            second = friend if first is host else host
            begin = clock()
            bench.debug(first.name, 14, slots[first.name])
            if gap is not None:
                time.sleep(gap)
                bench.debug(second.name, 14, slots[second.name])
            time.sleep(4.0)
            order.append((gap, first.name, begin, clock()))
    stop.set()
    keeper.stop()
    for c in copies:
        ls = c.since(marks[c.name])
        news = [(at(l), m[1], m[2]) for l in ls if (m := re.search(r"trap 2/10 trap_attack_new\((\S+), 573,.*\) = (\S+) by", l))]
        ends = [(at(l), m[1]) for l in ls if (m := re.search(r"trap 2/13 \S+\((exe\+0x[0-9A-F]+)", l))]
        bursts = [(at(l), m[1], m[2]) for l in ls if (m := re.search(r"trap 2/10 trap_attack_new\((\S+), (574|576|578),", l))]
        own = f"#{head(c) & 0xFFFFFF:X}"
        for gap, first, lo, hi in order:
            row = []
            for s, who, atk in [n for n in news if lo - 0.05 <= n[0] <= hi]:
                e = [x for x, k in ends if k == atk and x > s]
                row.append(("own" if own in who else "copy") + f" {s - lo:.2f}s lived {e[0] - s:.2f}" + (
                    " burst" if any(w == who and s < b < s + 3 for b, w, _ in bursts) else "") if e else "own?" )
            out.append(f"   {c.name}'s screen, gap {gap} first {first}: {row}")
    return True


def lone_stagger(copies, a, out):
    """R9 and R10: the friend runs about among the enemies and never guards. Its staggers with no hit of the host's within 0.7 s,
    and the copy's staggers in the host's game with no stagger of the real Sora in the 0.8 s before."""
    import netbench
    import threading
    host, friend = copies
    underdrome(copies, a)
    keeper = t.HpKeeper(copies)
    host.game.pad.run(["stick", "0", "-1", "2500", "wait", "300"])
    bench.debug("A", 15, -1800.0, 0.0, -1800.0, fmt="<Iifff")
    marks = {c.name: c.mark() for c in copies}
    stop, real, shown = threading.Event(), [], []

    def watch(c, actor, got):
        last = None
        while not stop.is_set():
            try:
                x = actor()
                now = bench.motion(c, x) if x else None
                if now != last and now is not None and (10 <= now <= 18 or now in (23, 24)):
                    got.append((clock(), now, last))
                last = now
            except (OSError, TypeError, struct.error):
                pass
            time.sleep(0.004)
    threading.Thread(target=watch, args=(friend, lambda: head(friend), real), daemon=True).start()
    threading.Thread(target=watch, args=(host, lambda: netbench.find_copy(host.game), shown), daemon=True).start()
    t0, n = time.time(), 0
    while time.time() - t0 < (90 if a.seconds == 420 else a.seconds):
        for c in copies:
            c.lines()
            if c.crash or not c.alive():
                raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
        near = [q for q in (t.actor_pos(friend, e) for e in enemies(friend)) if q]
        me = friend.game.sora()
        if me and near and min(math.hypot(q[0] - me[0], q[2] - me[2]) for q in near) > 450:
            bench.debug("B", 15, near[n % len(near)][0] + 150, near[0][1], near[n % len(near)][2], fmt="<Iifff")
        x, y = (("1", "0"), ("0", "1"), ("-1", "0"), ("0", "-1"))[n % 4]
        friend.game.pad.run(["stick", x, y, "450"])
        n += 1
    stop.set()
    keeper.stop()
    hits = [at(l) for l in friend.since(0) if "applied the peer's hit to our Sora" in l]  # from the start: a stagger can be under way
    sent = [at(l) for l in host.since(marks["A"]) if "hit compare: on the copy" in l]
    real = [r for r in real if r[1] != 17]  # 17: the landing of a hit that threw it (16), up to 0.8 s later
    starts = [r for i, r in enumerate(real) if not i or r[0] - real[i - 1][0] > 0.5]
    lone = [r for r in starts if not any(abs(h - r[0]) < 0.7 for h in hits)]
    never = [r for r in lone if not any(-1.0 < h - r[0] < 0.5 for h in sent)]
    out.append(f"the friend's staggers {len(starts)}, with no HP lost {len(lone)} ({len(lone) / max(1, len(starts)):.0%}); of those the host's game "
               f"had no hit on the copy either {len(never)}; the host's hits taken {len(hits)}")
    seen = [r for i, r in enumerate(shown) if r[1] != 17 and (not i or r[0] - shown[i - 1][0] > 0.3)]
    ghost = [r for r in seen if not any(-0.1 < r[0] - q[0] < 0.9 for q in real)]
    out.append(f"staggers of the copy on the host's screen {len(seen)}, with no real one before {len(ghost)}: {ghost[:8]}")
    # the other way round (audit 2026-12-28): the host's hit took HP, and its stagger was left out for one of our own that never played
    left = [at(l) for l in friend.since(marks["B"]) if "not played: our own game hit our Sora too" in l]
    mute = [round(x, 2) for x in left if not any(-0.6 < r[0] - x < 0.3 for r in real)]
    out.append(f"the host's hits left without their stagger because the friend's own game had played one {len(left)}, with none seen {len(mute)}: {mute[:8]}")
    out.append("REPRODUCED" if lone or ghost or mute else "not reproduced")
    return not lone and not ghost and not mute


SAVE = 0x9A98B0
# what a scene of the story gives: (flag byte, bits), (its mark or count, bits or None for a count)
GIFTS = {"Wisdom Form": ((0x1E11, 0x80), (0x36C0, 0x04)), "Oblivion": ((0x1ED2, 0x10), (0x35A3, None)),
         "Report 11 (and Riku)": ((0x1ED3, 0x40), (0x36C6, 0x01))}


def sv(c, off, size=1):
    return peek.read(c.game.h, c.game.base + SAVE + off, size)


def put(c, off, data):
    t.write_mem(c, c.game.base + SAVE + off, data)


def has(c, what):
    off, bits = what
    return sv(c, off)[0] if bits is None else int(bool(sv(c, off)[0] & bits))


def clear(c, what):
    off, bits = what
    put(c, off, bytes([0 if bits is None else sv(c, off)[0] & ~bits]))


def missing(c, room):
    return struct.unpack("<HH", sv(c, room, 4))


def gift_missed(copies, a, out):
    """R20. --case late: the friend's save is older than the host's (it lacks three rewards the host's story has passed, and one
    chest as the control), and lacks the opening of two mansion rooms (R20f). no case: the friend has a save
    point's menu open while the host enters the room where Riku joins and Report 11 comes (12/10 version 2/0/5); --pick 1 = the
    control, no menu. REPRODUCED = the flag is set in both, the reward only in the host's save."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    marks = {c.name: c.mark() for c in copies}
    show = lambda c: {k: (has(c, f), has(c, g)) for k, (f, g) in GIFTS.items()}
    if CASE == "late":
        for k, (flag, gift) in GIFTS.items():
            if not has(host, flag):
                put(host, flag[0], bytes([sv(host, flag[0])[0] | flag[1]]))
            if not has(host, gift):
                put(host, gift[0], bytes([1 if gift[1] is None else sv(host, gift[0])[0] | gift[1]]))
            clear(friend, flag)
            clear(friend, gift)
        clear(friend, (0x3D8C, 0x08))  # Oblivion was ever ours: with it the mod gives none again
        chest = next(n for n in range(1, 0x34 * 8) if all(sv(c, 0x23AC + n // 8)[0] >> n % 8 & 1 for c in copies))
        put(friend, 0x23AC + chest // 8, bytes([sv(friend, 0x23AC + chest // 8)[0] & ~(1 << chest % 8)]))
        doors = {"Basement Corridor": 0x20FC, "Library": 0x2100, "control 07/09": 0x1F48}
        for c in copies:  # the story flags of the mansion agree
            put(c, 0x1CE8, bytes([sv(c, 0x1CE8)[0] | 0x08]))
            put(c, 0x1CEF, bytes([sv(c, 0x1CEF)[0] | 0x08]))
        for k, v in {"Basement Corridor": (40784, 40803), "Library": (40783, 40802), "control 07/09": (40784, 40803)}.items():
            put(host, doors[k], bytes(4))
            put(friend, doors[k], struct.pack("<HH", *v))
        time.sleep(4)  # the host's next story block has them
        out.append(f"before: host {show(host)}, friend {show(friend)} (flag, reward)")
        ok = True
        for i, room in enumerate(((4, 9), (4, 6))):
            bench.warp(*room)
            bench.wait(f"both in {room}", lambda: all(c.room() == room and c.game.sora() for c in copies), 90, copies)
            time.sleep(10)
            bench.screenshot(friend.hwnd, os.path.join(OUT, f"gift_late_{i}_B.png"))
            lost = [k for k, v in show(friend).items() if v[0] and not v[1]]
            shut = {k: missing(friend, off) for k, off in doors.items()}
            out.append(f"after load {i + 1}: host {show(host)}, friend {show(friend)}; story passed but reward missing: {lost}; "
                       f"the friend's blocked rooms (0, 0 = open; the host's are all open): {shut}; chest {chest} given "
                       f"{[l[13:120] for l in find(friend.since(marks['B']), 'opened without us')]}")
            ok = not lost and not any(any(v) for v in shut.values())
        out.append("REPRODUCED" if not ok else "not reproduced")
        return ok
    flag, gift = GIFTS["Report 11 (and Riku)"]
    party = lambda c: [x for x in sv(c, 0x3534 + 4 * 0x12, 4)]
    for c in copies:
        clear(c, flag)
        clear(c, gift)
        put(c, 0x1B70, struct.pack("<3H", 2, 0, 5))
        put(c, 0x3534 + 4 * 0x12, bytes(0x12 if x == 3 else x for x in party(c)))
    time.sleep(4)
    before = {c.name: party(c) for c in copies}
    menu = lambda c: read_u(c, c.game.base + 0x7435D0, 1)
    if a.pick != 1:
        friend.game.pad.run(["tap", "triangle", "wait", "1500"])
        out.append(f"the friend's menu {menu(friend):#x} (0xff = none)")
        if menu(friend) == 0xFF:
            out.append("SETUP FAILURE: no save menu")
            return False
    bench.screenshot(friend.hwnd, os.path.join(OUT, f"gift_menu_{a.pick}_open_B.png"))
    bench.debug("A", 12, 0x12, 0x10, 0, 0, 2, 0, 5, 0, fmt="<IiBBBBHHHH")
    bench.wait("the host in 12/10", lambda: host.room() == (0x12, 0x10), 60, copies)
    skip = ["tap", "start", "wait", "1500", "tap", "down", "wait", "400", "tap", "cross"]
    t0, skipped, closed, moved = time.time(), False, False, False
    while time.time() - t0 < 130:
        for c in copies:
            c.lines()
            if c.crash or not c.alive():
                raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
        if not skipped and find(host.since(marks["A"]), "scene log: cutscene 'eh_event_126'"):
            time.sleep(4)
            host.game.pad.run(skip)
            skipped = True
        for c in copies:  # 'Obtained' or the party window: OK, then out
            if menu(c) in (0x07, 0x0A):
                bench.screenshot(c.hwnd, os.path.join(OUT, f"gift_menu_{a.pick}_window_{c.name}.png"))
                c.game.pad.run(["wait", "1200", "tap", "cross", "wait", "900", "tap", "circle", "wait", "700"])
        if a.pick == 2 and skipped and not moved and time.time() - t0 > 20 and menu(host) != 0xFF:  # the Party page of the main menu
            host.game.pad.run(["tap", "circle", "wait", "900"])
        if a.pick == 2 and skipped and not moved and time.time() - t0 > 30 and menu(host) == 0xFF and host.game.sora():
            bench.warp(4, 9)  # the host has gone on to another room before the friend leaves its menu
            bench.wait("the host in 04/09", lambda: host.room() == (4, 9) and host.game.sora(), 60, copies)
            moved = True
        if a.pick != 1 and not closed and skipped and (moved or a.pick == 0) and time.time() - t0 > 35:  # the friend leaves its menu
            friend.game.pad.run(["tap", "circle", "wait", "600"] * 3)
            closed = menu(friend) == 0xFF
        if (closed or a.pick == 1) and all(c.room() == ((4, 9) if a.pick == 2 else (0x12, 0x10)) and c.game.sora() for c in copies) and (
                time.time() - t0 > 85 or skipped and time.time() - t0 > 30 and all(has(c, gift) and 3 in party(c) and menu(c) == 0xFF for c in copies)):
            break  # both have the reward and Riku, with no window open: nothing is left to come (else 85 s for it)
        time.sleep(0.3)
    time.sleep(8)
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"gift_menu_{a.pick}_end_{c.name}.png"))
        keys = ("load barrier:", "menu open", "eh_event_126", "story sync:", "can't follow")
        out.extend(f"   {c.name} " + l[:180] for l in [l for l in c.since(marks[c.name]) if any(k in l for k in keys)][:14])
    got = {c.name: (has(c, flag), has(c, gift)) for c in copies}
    riku = {c.name: 3 in party(c) for c in copies}
    out.append(f"rooms {[c.room() for c in copies]}; (flag, Report 11) {got}; Riku in the party {riku} (before {before}, after { {c.name: party(c) for c in copies} })")
    bad = got["A"][1] and not got["B"][1] or riku["A"] and not riku["B"]
    if a.pick == 2 and not bad:  # a room of that world: does Riku walk with both? (audit 2026-12-28: the save's bytes alone don't show it)
        bench.warp(0x12, 0x12)
        bench.wait("both in 12/12", lambda: all(c.room() == (0x12, 0x12) and c.game.sora() for c in copies), 90, copies)
        time.sleep(8)
        here = {c.name: bool(bench.actor_by_model(c, "P_EH000")) for c in copies}
        for c in copies:
            bench.screenshot(c.hwnd, os.path.join(OUT, f"gift_riku_{c.name}.png"))
        out.append(f"in 12/12 Riku stands in the game of {[k for k, v in here.items() if v]}" + ("" if any(here.values()) else ": NOT MEASURED, neither has him"))
        bad = here["A"] and not here["B"]
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


def alive_or_fail(copies):
    for c in copies:
        c.lines()
        if c.crash or not c.alive():
            raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")


def summon_scene(copies, a, out):
    """R11: in --warp's room (default 08/03 programs 71, a walk-in scene with companions there) --by summons (--pick, 2 =
    Stitch), then both walk into the scene's area. REPRODUCED = a game crashes as the scene starts with the summon out."""
    load_both(copies, a.slot, a.room)
    host, friend = copies
    p, o = (friend, host) if a.by == "B" else (host, friend)
    w = [int(x, 16) for x in (a.warp or "8,3,47,47,47").split(",")]
    m0 = {c.name: c.mark() for c in copies}
    bench.debug("A", 12, w[0], w[1], 0, 0, w[2], w[3], w[4], 0, fmt="<IiBBBBHHHH")
    bench.wait("both there", lambda: all(c.room() == (w[0], w[1]) and c.game.sora() for c in copies), 90, copies)
    word = lambda c: read_u(c, c.game.base + 0x2A171E8) & 3
    time.sleep(6)
    bench.wait("control in both", lambda: all(word(c) == 0 for c in copies), 60, copies)
    time.sleep(2)
    box = {"id": "--at", "centre": [float(v) for v in a.at.split(",")], "half": None} if a.at else t.walk_in_box(host)
    out.append(f"the area {box and (box['id'], [round(x) for x in box['centre']], box['half'])}; the Soras at {[[round(x) for x in c.game.sora()[:3]] for c in copies]}")
    m1 = {c.name: c.mark() for c in copies}
    for turn in range(2):
        p.game.pad.run(t.PAGE2 + ["tap", "up", "wait", "500", "tap", "up", "wait", "500", "tap", "cross", "wait", "1500"] +
                       ["tap", "down", "wait", "300"] * a.pick + ["tap", "cross", "wait", "300"])
        try:
            bench.wait("the summon built in the other game", lambda: find(o.since(m1[o.name]), "summon sync: built"), 15, copies)
            break
        except bench.Failed:
            for c in copies:
                bench.screenshot(c.hwnd, os.path.join(OUT, f"summon_scene_{a.by}_{a.pick}_nosummon_{c.name}.png"))
            if turn or any(c.crash or not c.alive() for c in copies):
                raise
    built = find(o.since(m1[o.name]), "summon sync: built")
    out.append(f"built: {built[-1][:120]}")
    time.sleep(4)
    m2 = {c.name: c.mark() for c in copies}
    scenes = lambda c: find(c.since(m2[c.name]), "scene log: cutscene '")
    out.append(f"scenes before: {[l[13:80] for l in find(host.since(m0['A']), chr(39)) if 'scene log: cutscene' in l]}")
    t0, shot, put_ = time.time(), 0.0, 0.0
    while time.time() - t0 < 45:
        for c in copies:
            c.lines()
        if any(c.crash or not c.alive() for c in copies) or (shot and time.time() - shot > 6):  # the crash came within 0.03 s of the scene
            break
        if box and not scenes(host) and time.time() - put_ > 2:
            put_ = time.time()
            for c in copies:
                bench.debug(c.name, 15, *box["centre"], fmt="<Iifff")
        if scenes(host) and not shot:
            shot = time.time()
            time.sleep(1.5)
            for c in copies:
                if c.alive():
                    bench.screenshot(c.hwnd, os.path.join(OUT, f"summon_scene_{a.by}_{a.pick}_{c.name}.png"))
        time.sleep(0.1)
    for c in copies:
        keys = ("summon sync:", "scene log: cutscene '", "CRASH", "crash", "walk-in area")
        out.extend(f"   {c.name} " + l[:190] for l in [l for l in c.since(m2[c.name]) if any(k in l for k in keys)][:14])
    freed = [l for l in find(o.since(m1[o.name]), "summon sync: our summon") if "freed" in l]
    order = bool(scenes(o) and (not freed or freed[0][:12] >= scenes(o)[0][:12]))
    dead = [c.name for c in copies if c.crash or not c.alive()]
    out.append(f"the summon still out as the scene started: {order}; crashed {dead} {[c.crash for c in copies]}")
    out.append("REPRODUCED" if dead else "not reproduced" if order else "NOT TESTED: no scene with the summon out")
    return order and not dead


def marl_digits(copies, a, out):
    """R5: Marluxia's number on the friend's screen while its camera looks from other sides; the number in the host's memory
    beside each picture. Then who he picks: 60 s with the host 200 away and the friend 800 away."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    marks = {c.name: c.mark() for c in copies}
    bench.debug("A", 12, 0x04, 0x26, 0, 0, 0x91, 0x91, 0x91, 0, fmt="<IiBBBBHHHH")
    bench.wait("Marluxia in both", lambda: all(c.room() == (4, 0x26) and bench.actor_by_model(c, "N_CM000_BTL") for c in copies), 90, copies)
    if a.pick:  # the host right at him for the opening
        for _ in range(12):
            q = t.actor_pos(host, bench.actor_by_model(host, "N_CM000_BTL"))
            if q:
                bench.debug("A", 15, q[0] + 80.0, q[1], q[2], fmt="<Iifff")
                bench.debug("B", 15, q[0] + 900.0, q[1], q[2], fmt="<Iifff")
            time.sleep(0.4)
    word = lambda c: read_u(c, c.game.base + 0x2A171E8) & 3
    time.sleep(8)
    bench.wait("control back in both", lambda: all(word(c) == 0 for c in copies), 60, copies)

    def number():
        m = bench.actor_by_model(host, "N_CM000_BTL")
        wp = m and read_u(host, read_u(host, m + 0x5B0, 8) + 0x20, 8)
        block = bench.decode(host, read_u(host, wp)) if wp else 0
        return struct.unpack("<ii", peek.read(host.game.h, block + 68, 8)) if block else None
    grabs = [l for l in host.since(marks["A"]) if "grabs the friend's Sora copy" in l or "grab motion" in l][:3]
    out.append(f"the opening: {[l[:150] for l in grabs] or 'the host itself was taken'}")
    pics, t0 = 0, time.time()
    while pics < 8 and time.time() - t0 < 80:
        alive_or_fail(copies)
        n = number()
        if n and n[0] >= 99 and time.time() - t0 < 30:  # two different digits first
            q = t.actor_pos(friend, bench.actor_by_model(friend, "N_CM000_BTL"))
            if q:
                bench.debug("B", 15, q[0] + 150.0, q[1], q[2], fmt="<Iifff")
            time.sleep(1.0)
            continue
        for c in copies:
            bench.screenshot(c.hwnd, os.path.join(OUT, f"digits_{a.pick}_{pics}_{c.name}.png"))
        out.append(f"   picture {pics}: his number in the host's memory {n} -> {number()}")
        friend.game.pad.run(["cam", "1", "0", "700"])
        time.sleep(0.6)
        pics += 1
    m = host.mark()
    t1, put_ = time.time(), 0.0
    while time.time() - t1 < 60:
        alive_or_fail(copies)
        if time.time() - put_ > 1.5:
            put_ = time.time()
            boss = bench.actor_by_model(host, "N_CM000_BTL")
            if not boss:  # his count reached 0: the fight is over
                break
            q = t.actor_pos(host, boss)
            if q:
                k = 1.0 if q[0] < 0 else -1.0
                bench.debug("A", 15, q[0] + 200.0 * k, q[1], q[2], fmt="<Iifff")
                bench.debug("B", 15, q[0] + 800.0 * k, q[1], q[2], fmt="<Iifff")
        time.sleep(0.1)
    hl = host.since(m)
    on = {w: sum(f"hit compare: on {w}" in l for l in hl) for w in ("our Sora", "the copy")}
    out.append(f"the host near him, the friend 800 away, 60 s: his hits on the host {on['our Sora']}, on the friend's copy {on['the copy']}; "
               f"targets {[l[13:150] for l in hl if 'SetTarget' in l or 'aggro' in l][:6]}")
    return True


def zexion(copies, a, out):
    """R14 (no case: his trap on the friend, both menus pictured, the host taps cross; --case lost: the friend's Turn press while
    the host's game stands still 1.6 s) and R13 (--case world: the friend 1250 from the middle as his book opens)."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    marks = {c.name: c.mark() for c in copies}
    bench.warp(0x04, 0x22, 0x98)
    bench.wait("Zexion in both", lambda: all(c.room() == (4, 0x22) and bench.actor_by_model(c, "B_EX370") for c in copies), 90, copies)
    time.sleep(6)
    where = lambda c: t.actor_pos(c, bench.actor_by_model(c, "B_EX370"))
    if CASE == "world":
        t0, put_ = time.time(), 0.0
        opened = lambda: find(host.since(marks["A"]), "trap_bg_hide(1) by B_EX370") or find(host.since(marks["A"]), "changed the arena")
        while time.time() - t0 < 120 and not opened():
            alive_or_fail(copies)
            q = where(host)
            if q and time.time() - put_ > 1:
                put_ = time.time()
                bench.debug("A", 15, q[0] + (150.0 if q[0] < 0 else -150.0), q[1], q[2], fmt="<Iifff")
                bench.debug("B", 15, 880.0, 0.0, 880.0, fmt="<Iifff")
            time.sleep(0.01)
        if not opened():
            out.append("NOT TESTED: he never opened his book")
            return False
        rows = []
        for _ in range(14):
            rows.append([(round(q[0]), round(q[1]), round(q[2])) if (q := f3(c, head(c) + 0x70)) else None for c in copies]
                        + [hex(read_u(c, c.game.base + 0xABCBD8, 8)) for c in copies])
            time.sleep(0.5)
        for c in copies:
            bench.screenshot(c.hwnd, os.path.join(OUT, f"zexion_world_{c.name}.png"))
        out.extend(f"   {r}" for r in rows)
        out.extend("   " + l[:190] for l in find(host.since(marks["A"]), "changed the arena")[:3])
        far = math.hypot(rows[-1][1][0], rows[-1][1][2]) > 700 or rows[-1][1][1] > 400
        out.append("REPRODUCED" if far or rows[-1][2] != rows[-1][3] else "not reproduced")
        return not far
    slot1 = lambda c: struct.unpack("<H", peek.read(c.game.h, read_u(c, head(c) + 0xDD0, 8) + 0x9D4 + 2, 2))[0]
    t0, put_, caught = time.time(), 0.0, None
    while time.time() - t0 < 150 and not caught:
        alive_or_fail(copies)
        q = where(friend)
        if q and time.time() - put_ > 4:
            put_ = time.time()
            bench.debug("B", 15, q[0] + 150.0, q[1], q[2], fmt="<Iifff")
            bench.debug("A", 15, q[0] - 1000.0 if q[0] > 0 else q[0] + 1000.0, q[1], q[2], fmt="<Iifff")
        friend.game.pad.run(["tap", "cross", "wait", "200"] * 3)
        caught = find(host.since(marks["A"]), "the book's hit landed on")
    if not caught:
        out.append("NOT TESTED: his trap caught nobody")
        return False
    out.append("   " + caught[-1][:190])
    time.sleep(2.5)
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"zexion_{CASE or 'trap'}_1_{c.name}.png"))
    m = {c.name: c.mark() for c in copies}
    seen = []
    if CASE == "lost":
        th = __import__("threading").Thread(target=t.suspend, args=(host, 1.6))
        th.start()
        time.sleep(0.3)
        friend.game.pad.run(["tap", "triangle", "wait", "100"])
        th.join()
    else:
        host.game.pad.run(["tap", "cross", "wait", "250"] * 8)
    t1 = time.time()
    while time.time() - t1 < 14:
        alive_or_fail(copies)
        v = tuple(slot1(c) for c in copies)
        if not seen or seen[-1][1] != v:
            seen.append((round(time.time() - t1, 1), v))
        time.sleep(0.1)
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"zexion_{CASE or 'trap'}_2_{c.name}.png"))
        keys = ("command 714", "book", "1/359", "1/360", "used command 7", "our own command")
        out.extend(f"   {c.name} " + l[:180] for l in [l for l in c.since(m[c.name]) if any(k in l for k in keys)][:10])
    out.append(f"the RC slot of (host, friend) over 14 s: {seen}")
    out.append(f"the host's own motion after 8 taps of cross: {bench.motion(host, head(host))}")
    return True


def chest_large(copies, a, out):
    """R25 and R26 (save 82: 11/05, large chests 153 and 369 closed). No case: the host opens 153 and the friend 369 at once
    (--gap: the friend that much later); --case same: both 153; --case alone: the host only; --case map: the host's chest has
    the room's map; the other game's minimap byte (exe+0x2A10560) before and after a room load. REPRODUCED = a game's menu
    byte stays 7 for 5 s with no picture in its window and Cross doesn't close it / the byte is 0 in the other game."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    time.sleep(4)
    marks = {c.name: c.mark() for c in copies}
    ours = {c.name: t.chests(c) for c in copies}
    out.append(f"chests {[{k: (v[2], [round(x) for x in v[1]]) for k, v in o.items()} for o in ours.values()]}")
    inside = host.game.sora()[:3]
    who, bits = [host, friend], [153, 153 if CASE == "same" else 369]
    if CASE in ("alone", "map"):
        who, bits = [friend if a.by == "B" else host], [153]
    for c, bit in zip(who, bits):
        if not ours[c.name].get(bit) or ours[c.name][bit][2]:
            out.append(f"SETUP FAILURE: chest {bit} missing or open in {c.name}'s game")
            return False
        miss = t.stand_at_open(c, ours[c.name][bit][1], inside)
        if miss:
            out.append(f"no 'Open' offered to {c.name} at chest {bit} (RC ids {miss}): test command openchest instead")
    time.sleep(1.5)
    offered = all(t.rc_now(c) == 0x20 for c in who)
    menu = lambda c: read_u(c, c.game.base + 0x7435D0, 1)
    probe = lambda c: (menu(c), read_u(c, c.game.base + 0x716884, 4), read_u(c, c.game.base + 0x2A11880), read_u(c, c.game.base + 0x74ACF0))
    radar = lambda c: read_u(c, c.game.base + 0x2A10560, 1)
    before = {c.name: (radar(c), sv(c, 0x36C9)[0] >> 2 & 1) for c in copies}
    t0 = time.time()
    if offered:
        if len(who) == 2 and not a.gap:
            bench.both(lambda c: c.game.pad.run(["tap", "triangle"]), who)
        else:
            for i, c in enumerate(who):
                if i:
                    time.sleep(a.gap)
                c.game.pad.run(["tap", "triangle"])
    else:
        for i, (c, bit) in enumerate(zip(who, bits)):
            if i:
                time.sleep(a.gap)
            bench.debug(c.name, 22, bit)
    seen, shots, taps = {c.name: [] for c in copies}, [2.0, 4.0, 8.0, 13.0], 0
    while time.time() - t0 < 15:
        for c in copies:
            c.lines()
            v = probe(c)
            if not seen[c.name] or seen[c.name][-1][1] != v:
                seen[c.name].append((round(time.time() - t0, 2), v))
        if shots and time.time() - t0 > shots[0]:
            for c in copies:
                bench.screenshot(c.hwnd, os.path.join(OUT, f"chest_large_{CASE or 'both'}_{a.gap}_{shots[0]:.0f}_{c.name}.png"))
            shots.pop(0)
        if time.time() - t0 > 6.5 + 1.5 * taps and taps < 4:
            bench.both(lambda c: c.game.pad.run(["tap", "cross"]), copies)
            taps += 1
        time.sleep(0.03)
    stuck = {c.name: menu(c) == 7 for c in copies}
    walked = {}
    for c in copies:
        p = f3(c, head(c) + 0x70)
        c.game.pad.run(["stick", "0", "-1", "800"])
        q = f3(c, head(c) + 0x70)
        walked[c.name] = round(math.hypot(q[0] - p[0], q[2] - p[2]))
        out.append(f"   {c.name}: (menu byte, field, icon slot, loaded icon) over time {seen[c.name][:24]}")
        out.extend(f"   {c.name} " + l[:170] for l in find(c.since(marks[c.name]), "opened chest")[:4])
    out.append(f"pressed with the pad {offered}; after 15 s and 4 taps of Cross: window still up {stuck}, Soras walked {walked}")
    if CASE == "map":
        after = {c.name: (radar(c), sv(c, 0x36C9)[0] >> 2 & 1) for c in copies}
        for c in copies:
            bench.screenshot(c.hwnd, os.path.join(OUT, f"chest_large_map_{a.by}_{c.name}.png"))
        bench.warp(0x11, 5)
        time.sleep(3)
        bench.wait("both back in the room", lambda: all(c.room() == (0x11, 5) and c.game.sora() for c in copies), 60, copies)
        time.sleep(4)
        load = {c.name: radar(c) for c in copies}
        out.append(f"(minimap byte, map owned): before {before}, 15 s after the chest {after}, the byte after a room load {load}")
        other = host if who[0] is friend else friend
        bad = after[other.name] == (0, 1)
    else:
        bad = any(stuck.values())
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


def talk_gone(copies, a, out):
    """R28: the friend talks to an NPC (its box stays open), the host's own copy of that NPC goes away, the friend closes the
    box. --case forced (default: the host's NPC is faded out by hand, as its game does with townspeople) / natural (the host
    walks away: --at X,Y,Z) / none (forced, with no Talk open: the control). --warp W,R,P1,P2,P3 hex (default 2,9,5,14,4),
    --npc in KH2_NPC (default P_EX020_RTN). REPRODUCED = the friend crashes or can't move after the box."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    npc = os.environ.get("KH2_NPC", "P_EX020_RTN")
    case = CASE or "forced"
    w = [int(x, 16) for x in (a.warp or "2,9,5,14,4").split(",")]
    bench.debug("A", 12, w[0], w[1], 0, 0, w[2], w[3], w[4], 0, fmt="<IiBBBBHHHH")
    bench.wait("both there", lambda: all(c.room() == (w[0], w[1]) and c.game.sora() for c in copies), 90, copies)
    time.sleep(6)
    if os.environ.get("KH2_NEAR"):  # the host beside the NPC first: some come and go with the host's place
        bench.debug("A", 15, *(float(v) for v in os.environ["KH2_NEAR"].split(",")), fmt="<Iifff")
    time.sleep(5)
    out.append(f"the friend's actors: {[n for _, n in bench.actors(friend)]}")
    bad = False
    for turn in range(3):
        m = {c.name: c.mark() for c in copies}
        talked = lambda: find(friend.since(m["B"]), "(type 0x1F)")
        gone = lambda: [l for l in find(friend.since(m["B"]), "removed without a death") if npc in l]
        try:
            # after turn 1 the Host's is gone for good: it never came back within 30 s (3 runs)
            bench.wait(f"{npc} in both", lambda: all(bench.actor_by_model(c, npc) for c in copies), 8 if turn else 30, copies)
        except bench.Failed:
            out.append(f"turn {turn + 1}: no {npc}: {[[n for _, n in bench.actors(c)] for c in copies]}")
            break
        if case != "none":
            for lx, ly in ((0, 1), (1, 0), (0, -1), (-1, 0), (1, 1), (1, -1), (-1, -1), (-1, 1)):
                q = t.actor_pos(friend, bench.actor_by_model(friend, npc))
                bench.debug("B", 15, q[0] - 90 * lx, q[1], q[2] + 90 * ly, fmt="<Iifff")
                time.sleep(0.4)
                friend.game.goto(q[0], q[2], 70, 1.5)
                friend.game.pad.run(["tap", "triangle", "wait", "1200"])
                friend.lines()
                if talked():
                    break
            if not talked():
                out.append(f"turn {turn + 1}: SETUP FAILURE: the Talk didn't start")
                bench.screenshot(friend.hwnd, os.path.join(OUT, f"talk_gone_{case}_{turn}_setup.png"))
                break
        time.sleep(1)
        if case == "natural":
            bench.debug("A", 15, *(float(v) for v in a.at.split(",")), fmt="<Iifff")
        else:
            act = bench.actor_by_model(host, npc)
            t.write_mem(host, act + 0xA08, struct.pack("<ff", 0.0, 0.0))
            t.write_mem(host, act + 0x9B8, struct.pack("<I", read_u(host, act + 0x9B8) | 0x10))
        end = time.time() + 12
        while time.time() < end:
            alive_or_fail_soft = [c.name for c in copies if c.crash or not c.alive()]
            for c in copies:
                c.lines()
            if alive_or_fail_soft:
                break
            time.sleep(0.2)
        open_ = hex(read_u(friend, friend.game.base + 0x2A11478, 8)) if friend.alive() else None
        for c in copies:
            if c.alive():
                bench.screenshot(c.hwnd, os.path.join(OUT, f"talk_gone_{case}_{turn}_{c.name}.png"))
        was = gone()
        for _ in range(12):
            if not friend.alive() or friend.crash:
                break
            friend.game.pad.run(["tap", "cross", "wait", "500"])
            friend.lines()
        dead = [c.name for c in copies if c.crash or not c.alive()]
        moved = 0
        if not dead:
            p0 = friend.game.sora()
            friend.game.pad.run(["stick", "0", "-1", "900", "wait", "200", "stick", "1", "0", "900", "wait", "300"])
            p1 = friend.game.sora()
            moved = round(math.hypot(p1[0] - p0[0], p1[2] - p0[2])) if p0 and p1 else -1
        out.append(f"turn {turn + 1}: talk {[l[:12] for l in talked()]}, removed while the box was open {[l[:110] for l in was]}, current event then {open_}; "
                   f"after the box: crashed {dead} {[c.crash for c in copies]}, the friend walked {moved}")
        bad |= bool(dead) or (not dead and moved < 50)
        if dead:
            break
        time.sleep(6)
        if case == "natural":
            break
    played = any("after the box" in l for l in out)
    out.append("REPRODUCED" if bad else "not reproduced" if played else "SETUP FAILURE: no turn was played")
    return not bad and played


def portal_far(copies, a, out):
    """R29: an Absent Silhouette's portal (07/0F programs 2/1/14, F_EX210 at (-50,-200,-300)): the friend examines it with the
    host --at X,Y,Z (default 611 away), then with the host 220 away. REPRODUCED = no Examine far, an Examine near."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    bench.debug("A", 12, 7, 0xF, 0, 0, 2, 1, 0x14, 0, fmt="<IiBBBBHHHH")
    bench.wait("both there", lambda: all(c.room() == (7, 0xF) and c.game.sora() for c in copies), 90, copies)
    time.sleep(10)
    got = {}
    for name, at in (("far", [float(v) for v in a.at.split(",")] if a.at else [-6.0, 0.0, 310.0]), ("near", [-1.0, -5.0, -84.0])):
        bench.debug("A", 15, *at, fmt="<Iifff")
        time.sleep(3)
        m = friend.mark()
        used = lambda: find(friend.since(m), "(type 0x1E)")
        for n in range(6):
            bench.debug("B", 15, 87.0, 0.0, -306.0, fmt="<Iifff")
            time.sleep(0.3)
            friend.game.goto(-50.0, -300.0, 90, 2.0)
            if not n:
                bench.screenshot(friend.hwnd, os.path.join(OUT, f"portal_{name}_B.png"))
            friend.game.pad.run(["tap", "triangle", "wait", "900"])
            alive_or_fail(copies)
            if used():
                break
        q, p = t.actor_pos(host, bench.actor_by_model(host, "F_EX210")), host.game.sora()
        got[name] = bool(used())
        out.append(f"the host {name}: {round(math.dist(q, p[:3]))} from the portal; the friend's Examine after {n + 1} tries: {got[name]}")
        for _ in range(4):
            friend.game.pad.run(["tap", "circle", "wait", "700"])
        time.sleep(3)
    out.append("REPRODUCED" if got["near"] and not got["far"] else "not reproduced" if got["far"] else "SETUP FAILURE: no Examine near either")
    return got["far"]  # near after a far Examine: its text box is still open, no new one


def carpet_end(copies, a, out):
    """R30: a carpet flight in 07/0E (--warp programs, default 1,A,B = the first) ends at a walk-in area: the how-to-play page
    is closed, the friend alone is put in the area, the host stays at the start. REPRODUCED = the friend's game goes on alone."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    w = [int(x, 16) for x in (a.warp or "7,E,1,A,B").split(",")]
    bench.debug("A", 12, w[0], w[1], 0, 0, *w[2:5], 0, fmt="<IiBBBBHHHH")
    bench.wait("both there", lambda: all(c.room() == (w[0], w[1]) and c.game.sora() for c in copies), 90, copies)
    time.sleep(8)
    for _ in range(4):  # the how-to-play page (cross also shoots: harmless)
        bench.both(lambda c: c.game.pad.run(["tap", "cross", "wait", "900"]), copies)
    time.sleep(3)
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"carpet_end_start_{c.name}.png"))
    box = t.walk_in_box(host)
    if not box:
        out.append("SETUP FAILURE: no walk-in area")
        return False
    out.append(f"area {box['id']} at {[round(v) for v in box['centre']]} half {[round(v) for v in box['half']]}; Soras {[[round(x) for x in c.game.sora()[:3]] for c in copies]}")
    m = {c.name: c.mark() for c in copies}
    keys = ("scene log:", "held", "let go", "our own game just set", "follow:", "walked into area", "runs: both", "mission_exit")
    new = lambda c: [l for l in c.since(m[c.name]) if any(k in l for k in keys)]
    t0, put_, prog, start, freed = time.time(), 0.0, {c.name: [] for c in copies}, None, False
    while time.time() - t0 < (35 if start is None else 75):  # put there until 25 s; the old version went on 0.3 s after the first time, twice
        alive_or_fail(copies)
        for c in copies:
            v = (c.room(), bool(c.game.sora()), read_u(c, c.game.base + 0x2A171E8) & 3)
            if not prog[c.name] or prog[c.name][-1][1] != v:
                prog[c.name].append((round(time.time() - t0, 1), v))
        if start is None and time.time() - put_ > 1.5 and time.time() - t0 < 25:
            put_ = time.time()
            bench.debug("B", 15, *box["centre"], fmt="<Iifff")
            friend.game.pad.run(["stick", "0", "1", "250", "wait", "50"])
        if start is None and find(friend.since(m["B"]), "scene log:"):
            start = time.time() - t0
            time.sleep(4)
            friend.game.pad.run(["tap", "start", "wait", "1500", "tap", "down", "wait", "400", "tap", "cross"])  # skip it
        time.sleep(0.1)
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"carpet_end_{c.name}.png"))
        out.append(f"   {c.name} (room, Sora, held) over time {prog[c.name][:16]}")
        out.extend(f"   {c.name} " + l[:215] for l in new(c)[:16])
    alone = [l for l in find(friend.since(m["B"]), "scene log:")]
    out.append(f"the friend's scenes and room changes {len(alone)}, first {start}; the host's {len(find(host.since(m['A']), 'scene log:'))}")
    out.append("REPRODUCED" if alone else "not reproduced")
    return not alone


def area_run_through(copies, a, out):
    """R31: --by's Sora runs straight through a walk-in scene's box (--warp room and programs, --pick the area's id; default
    04/0A 2/0/10, area 169) while the other stays at the entrance. REPRODUCED = its screen went black and control came back
    with no scene. Then the other walks in too: the scene must run in both."""
    load_both(copies, a.slot, a.room)
    w = [int(x, 16) for x in (a.warp or "4,A,2,0,10").split(",")]
    me, other = copies if a.by == "A" else copies[::-1]
    bench.debug("A", 12, w[0], w[1], 0, 0, *w[2:5], 0, fmt="<IiBBBBHHHH")
    bench.wait("both there", lambda: all(c.room() == (w[0], w[1]) and c.game.sora() for c in copies), 90, copies)
    time.sleep(10)
    box = t.walk_in_box(me, 3, a.pick or (169 if w[:2] == [4, 0xA] else None))
    if not box:
        out.append("SETUP FAILURE: no such area")
        return False
    x, y, z = box["centre"]
    p = me.game.sora()
    d = math.hypot(x - p[0], z - p[2]) or 1.0
    ux, uz = (x - p[0]) / d, (z - p[2]) / d
    out.append(f"area {box['id']} at {[round(v) for v in box['centre']]} half {[round(v) for v in box['half']]}; {me.name} from {[round(v) for v in p[:3]]}")
    bad = held = False
    m = {c.name: c.mark() for c in copies}
    for n in range(4):
        m[me.name] = me.mark()
        black = lambda: find(me.since(m[me.name]), "our screen goes black")
        over = lambda: find(me.since(m[me.name]), "our wait on the black screen is over without the scene")
        run = 350.0 + 60 * n
        start = [float(v) for v in a.at.split(",")] if a.at else [x - ux * run, p[1], z - uz * run]  # --at: a known spot on the way
        aim = [float(v) for v in a.walk_to.split(",")] if a.walk_to else [x + ux * 900, z + uz * 900]  # --walk-to X,Z beyond it
        bench.debug(me.name, 15, *start, fmt="<Iifff")
        time.sleep(1.5)
        me.game.goto(*aim, 60, 4.0)  # one long push: he must be at full speed (our own code lets go of his stick on the black screen)
        alive_or_fail(copies)
        if CASE == "push" and black():  # FORCED: out of the box, as a dash's speed carried him on two PCs (2026-11-29)
            q = me.game.sora()
            bench.debug(me.name, 15, q[0] - ux * 700, q[1] - 40, q[2] - uz * 700, fmt="<Iifff")
        at = [me.game.sora()]
        t0 = time.time()
        while time.time() - t0 < 5 and not over():
            time.sleep(0.1)
            alive_or_fail(copies)
        at.append(me.game.sora())
        gone = round(math.hypot(at[1][0] - at[0][0], at[1][2] - at[0][2])) if all(at) else None
        out.append(f"try {n + 1}: black {[l[:12] for l in black()]}, let go without the scene {[l[:12] + l[12:150] for l in over()]}; {gone} further")
        bench.screenshot(me.hwnd, os.path.join(OUT, f"run_through_{n}_{me.name}.png"))
        if over():
            bad = True
            break
        if black():
            held = True
            break
    if held:  # the other walks in: both must get the scene
        for _ in range(8):
            q = me.game.sora() or [x, p[1], z]  # where the first one stands: ground for sure
            bench.debug(other.name, 15, *q[:3], fmt="<Iifff")
            time.sleep(0.8)
            alive_or_fail(copies)
            if all(find(c.since(m[c.name]), "scene log: cutscene '") for c in copies):
                break
        time.sleep(3)
        ran = {c.name: bool(find(c.since(m[c.name]), "scene log: cutscene '")) for c in copies}
        out.append(f"with both inside, the scene ran: {ran}")
        bad = not all(ran.values())
    elif not bad:
        out.append("SETUP FAILURE: the screen never went black")
        return False
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


def fade_jump(copies, a, out):
    """5.57's second half (the reporters' log: 2 of 8 waits): --by's Sora stands in a walk-in scene's box, and Circle, which is also the
    jump, is pressed as the screen goes black. REPRODUCED = that press called the wait off. Later in the same wait it must still do so."""
    load_both(copies, a.slot, a.room)
    me = copies[0] if a.by == "A" else copies[1]
    bench.debug("A", 12, 4, 0xA, 0, 0, 2, 0, 0x10, 0, fmt="<IiBBBBHHHH")
    bench.wait("both there", lambda: all(c.room() == (4, 0xA) and c.game.sora() for c in copies), 90, copies)
    time.sleep(10)
    box = t.walk_in_box(me, 3, a.pick or 169)
    if not box:
        out.append("SETUP FAILURE: no such area")
        return False
    m, y = me.mark(), me.game.sora()[1]
    black = lambda: find(me.since(m), "our screen goes black")
    over = lambda: find(me.since(m), "our wait on the black screen is over without the scene")
    bench.debug(me.name, 15, box["centre"][0], y, box["centre"][2], fmt="<Iifff")
    t0 = time.time()
    while time.time() - t0 < 6 and not black():
        time.sleep(0.01)
    if not black():
        out.append("SETUP FAILURE: the screen never went black")
        return False
    me.game.pad.run(["tap", "circle", "wait", "100"])
    time.sleep(3)
    early = [l[:150] for l in over()]
    out.append(f"black {black()[0][:12]}, Circle at once: called off {early}")
    if not early:
        me.game.pad.run(["tap", "circle", "wait", "100"])
        time.sleep(2)
        out.append(f"Circle 3 s later: called off {[l[:150] for l in over()]} (it must be)")
    alive_or_fail(copies)
    out.append("REPRODUCED" if early else "not reproduced")
    return not early and bool(over())


def cycle_revive(copies, a, out):
    """R32 (F1080): the Light Cycle ride (11/02 programs 3D, save 17), nobody steers, the friend's god mode off: it goes down,
    gets up at the wall. REPRODUCED = a lethal hit within 1.5 s of getting control back."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    bench.debug("A", 12, 0x11, 2, 0, 0, 0x3D, 0x3D, 0x3D, 0, fmt="<IiBBBBHHHH")
    bench.wait("both riding", lambda: all(c.room() == (0x11, 2) and c.game.sora() for c in copies), 90, copies)
    time.sleep(8)
    for _ in range(4):  # the how-to-play page
        bench.both(lambda c: c.game.pad.run(["tap", "cross", "wait", "900"]), copies)
    m = friend.mark()
    ts = lambda l: int(l[:2]) * 3600 + int(l[3:5]) * 60 + float(l[6:12])
    back = lambda: find(friend.since(m), "downed: control is back")
    hit = lambda: find(friend.since(m), "downed: our Sora took a lethal hit")
    end = time.time() + (150 if a.seconds == 420 else a.seconds)
    while time.time() < end:
        alive_or_fail(copies)
        if len(back()) >= 2 or (back() and time.time() > end - 30):
            break
        time.sleep(0.5)
    time.sleep(4)
    pairs = [min((ts(h) - ts(b) for h in hit() if ts(h) >= ts(b)), default=None) for b in back()]
    out.extend("   " + l[:170] for l in friend.since(m) if "downed:" in l)
    out.append(f"up {len(back())} times; seconds from control to the next lethal hit {[p and round(p, 2) for p in pairs]}")
    if not back():
        out.append("SETUP FAILURE: the friend never went down and up")
        return False
    bad = any(p is not None and p < 1.5 for p in pairs)
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


OWN, OTHERS = 0x10002, 0x40010002  # team rows: our own Sora's barrier, the other player's since 1.494


def barrier_of(c, team):
    """The barrier attack in that team row (its +4), 0 = none."""
    for r in range(min(read_u(c, c.game.base + 0x2AE7650), 8)):
        row = c.game.base + 0x2AE75D0 + 16 * r
        if read_u(c, row) == team:
            p = read_u(c, row + 8, 8)
            return read_u(c, p + 4) if p else 0
    return 0


def barrier(c):
    """issue11's, for both rows: reflect_both then sees the other player's barrier too."""
    n = min(read_u(c, c.game.base + 0x2AE7650), 8)
    rows = sum(read_u(c, c.game.base + 0x2AE75D0 + 16 * r) in (OWN, OTHERS) for r in range(n))
    return barrier_of(c, OWN) or barrier_of(c, OTHERS), rows, n


def reflect_inside(copies, a, out):
    """1.494 (GOD=0, ENEMY_GOD=1): one player spams Reflect (your word 2026-12-28: L1 held, the button mashed, so the game sets the
    pace), the other stands idle among the enemies: 40 s about 60 units from the caster, 40 s about 1500 away, then the roles
    swap; last, both spam it side by side. REPRODUCED = a hit taken inside the barrier, or none taken far away while it was up."""
    host, friend = copies
    underdrome(copies, a)
    for c in copies:  # Reflect, Reflera or Reflega (177 to 179), the one in the menu, on all four shortcuts
        data = read_u(c, c.game.base + 0x2A23A80 + 0x50 * reflect_slot(c) + 0x48, 8)
        t.write_mem(c, c.game.base + t.SHORTCUTS, peek.read(c.game.h, data + 0x26, 2) * 4)

    def spam(c):  # half a second of it, on full MP
        full_mp(c)
        if sh := read_u(c, head(c) + 0x5C0, 8):
            t.write_mem(c, sh + 0x1C0, struct.pack("<f", 0.0))  # no MP charge (sora_mp)
        for _ in range(5):  # not pad.run: it lets go of L1 at its end
            c.game.pad.send(buttons("l1+circle"), ms=50)
            c.game.pad.send(buttons("l1"), ms=50)
    keeper = t.HpKeeper(copies)
    marks = {c.name: c.mark() for c in copies}
    stop, seen = threading.Event(), {c.name: [] for c in copies}  # (clock, the barrier up or 0, distance)

    def watch(c):
        while not stop.is_set():
            try:
                me, him = t.actor_pos(c, head(c)), netbench.find_copy(c.game)
                him = t.actor_pos(c, him) if him else None
                if me and him:
                    seen[c.name].append((clock(), barrier_of(c, OTHERS) or barrier_of(c, OWN), math.dist(me, him)))
            except (OSError, TypeError, struct.error):
                pass
            time.sleep(0.01)
    for c in copies:
        threading.Thread(target=watch, args=(c,), daemon=True).start()

    parts = []
    for caster, idle, both in ((host, friend, False), (friend, host, False), (host, friend, True)):
        for near_by in (True,) if both else (True, False):
            t0, begin, put, move = time.time(), clock(), 0.0, 1.2
            while time.time() - t0 < 40:
                alive_or_fail(copies)
                if time.time() - put > move:
                    put, move = time.time(), random.uniform(1.0, 2.2)
                    foe = [q for q in (t.actor_pos(idle, e) for e in enemies(idle)) if q]
                    if foe:
                        x, y, z = foe[0]
                        bench.debug(idle.name, 15, x + 90, y, z, fmt="<Iifff")
                        far = -1500.0 if x > 0 else 1500.0
                        bench.debug(caster.name, 15, *((x + 90, y, z + 60) if near_by else (far, y, 0.0)), fmt="<Iifff")
                bench.both(spam, copies if both else [caster])
            for c in copies:
                c.game.pad.send()  # L1 let go
            parts.append((caster, idle, near_by, begin, clock(), both))
            if both:
                parts.append((idle, caster, near_by, begin, clock(), both))
    stop.set()
    keeper.stop()

    bad = untested = False
    for caster, idle, near_by, lo, hi, both in parts:
        s = [x for x in seen[idle.name] if lo <= x[0] <= hi]
        fits = (lambda d: d < 100) if near_by else (lambda d: d > 300)  # the smallest barrier's radius is 110
        secs = sum(min(n[0] - p[0], 0.1) for p, n in zip(s, s[1:]) if p[1] and fits(p[2]))
        text = "applied the peer's hit to our Sora" if idle is friend else "hit compare: on our Sora"
        took = [at(l) for l in idle.since(marks[idle.name]) if lo <= at(l) <= hi and text in l]

        def covered(when):  # up and at that distance from 0.1 s before to 0.1 s after: no edge of the barrier
            w = [x for x in s if abs(x[0] - when) < 0.1]
            return bool(w) and all(x[1] and fits(x[2]) for x in w)
        up = sum(map(covered, took))
        casts = sum(n[1] != p[1] and bool(n[1]) for p, n in zip(s, s[1:]))
        share = sum(min(n[0] - p[0], 0.1) for p, n in zip(s, s[1:]) if p[1]) / max(hi - lo, 1)
        none = secs < 4 or not (near_by or took)  # near: all refused is a pass, the far part shows that they do hit
        untested |= none
        bad |= not none and (up > 0 if near_by else up == 0)
        out.append(f"{'both cast' if both else caster.name + ' casts'}, {idle.name} {'inside' if near_by else 'far away'}: {casts} barriers, one up "
                   f"{100 * share:.0f} % of the time; barrier up there {secs:.0f} s, hits taken "
                   f"{len(took)}, of them with it up {up} (expected {'0' if near_by else 'some'}){' NOT TESTED' if none else ''}")
    for c in copies:
        out.extend("   " + l[:190] for l in c.since(marks[c.name]) if "Reflect" in l and "1.494" in l or "from the other Sora's Reflect" in l)
    if untested:
        out.append("SETUP FAILURE: too little barrier time or no hits in a part")
        return False
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


# name: story flag, 'ever ours' or owned bit, its count in the bag (None = a mark item)  (save offsets; story_gifts.inc)
LOST = {"Report 11": ((0x1ED3, 0x40), (0x36C6, 0x01), None), "Wisdom Form": ((0x1E11, 0x80), (0x36C0, 0x04), None),
        "Oblivion": ((0x1ED2, 0x10), (0x3D8C, 0x08), 0x35A3), "Membership Card": ((0x1D10, 0x40), (0x3DA0, 0x08), 0x3643),
        "Baseball Charm": ((0x1D17, 0x08), (0x36C0, 0x08), None)}
VALOR = {"Star Seeker": ((0x1CE5, 0x04), (0x3DA7, 0x08), 0x367B), "Valor Form": ((0x1CE5, 0x04), (0x36C0, 0x02), None)}
STAR, FORM = 480, 26  # item ids (OpenKH, inventory.md)
VALOR_BLADE = 0x32F4  # --case valor: the form takes its second Keyblade from the bag as it's given (L2602), so the blade comes first
CURE, BONUS, PARTY = 0x3597, 0x3704, 0x3534 + 4 * 0x12  # Cure's level, the bonus bits, the last world's party


def story_gifts(copies, a, out):
    """5.56b/c. The friend's save lacks five story rewards (--case few: the first two), a level of Cure, a bonus and Riku in the
    last world, all of which the host has, and the flags of the five. Three room loads: each must come once and only once.
    --case control: nothing is taken away, so nothing may be given. REPRODUCED = one missing or given twice."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    valor = CASE == "valor"
    lost = {} if CASE == "control" else VALOR if valor else dict(list(LOST.items())[:2 if CASE == "few" else 5])
    bit = lambda c, n: sv(c, BONUS + n // 8)[0] >> n % 8 & 1
    bonus = next((n for n in (20, 25, 45, 46, 49, 56, 58) if all(bit(c, n) for c in copies)), 0)  # these give HP only
    if CASE == "roxas":  # Twilight Thorn's (33): its row names Roxas, and the HP must stay with a Client who is Sora
        bonus = 33
        put(host, BONUS + 4, bytes([sv(host, BONUS + 4)[0] | 2]))
    sheet = lambda c: read_u(c, read_u(c, c.game.base + 0x2A171C8, 8) + 0x5C0, 8)
    max_hp = lambda: read_u(friend, sheet(friend) + 4)
    hp0 = max_hp()
    for name, (flag, own, bag) in lost.items():
        for what in (flag, own):
            put(host, what[0], bytes([sv(host, what[0])[0] | what[1]]))
            clear(friend, what)
        if bag:
            put(host, bag, bytes([max(1, sv(host, bag)[0])]))
            put(friend, bag, b"\0")
    if lost:
        if not bonus or sv(friend, CURE)[0] != sv(host, CURE)[0] or not sv(host, CURE)[0]:
            out.append(f"SETUP FAILURE: bonus {bonus}, Cure host {sv(host, CURE)[0]} friend {sv(friend, CURE)[0]}: another --slot")
            return False
        put(friend, CURE, bytes([sv(friend, CURE)[0] - 1]))
        put(friend, BONUS + bonus // 8, bytes([sv(friend, BONUS + bonus // 8)[0] & ~(1 << bonus % 8)]))
        if valor:
            put(friend, VALOR_BLADE, b"\0\0")
        put(host, PARTY, bytes((0, 0x83 if valor else 3, 1, 2)))  # 0x80: an ally that can't be swapped out (L2603)
        put(friend, PARTY, bytes((0, 1, 2, 0x12)))
    before = {c.name: {k: (has(c, f), has(c, o), sv(c, b)[0] if b else "-") for k, (f, o, b) in (lost or LOST).items()} for c in copies}
    out.append(f"before (flag, ours, in the bag): {before}; bonus {bonus} taken from the friend; Cure {[sv(c, CURE)[0] for c in copies]}")
    marks = {c.name: c.mark() for c in copies}  # before the pause: the first gifts come in it
    time.sleep(30)  # the friend's party changed just now: the mod waits 25 s before it takes the host's
    ok = True
    for i, room in enumerate(((4, 9), (4, 6), (4, 9))):
        bench.warp(*room)
        bench.wait(f"both in {room}", lambda: all(c.room() == room and c.game.sora() for c in copies), 90, copies)
        for shot in range(3):
            time.sleep(8)
            bench.screenshot(friend.hwnd, os.path.join(OUT, f"story_gifts_{CASE or 'all'}_{i}_{shot}_B.png"))
        for c in copies:
            c.lines()
            if c.crash or not c.alive():
                raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
        missing = [k for k, (f, o, b) in lost.items() if not has(friend, o) or b and sv(friend, b)[0] not in ((0, 1) if valor else (1,))]
        cure = [sv(c, CURE)[0] for c in copies]
        party = [list(sv(c, PARTY, 4)) for c in copies]
        ok = not missing and cure[0] == cure[1] and bool(bit(friend, bonus)) and (not lost or party[0] == party[1])
        out.append(f"after load {i + 1} ({room[0]:02X}/{room[1]:02X}): missing or not exactly one {missing}; Cure {cure}; the bonus "
                   f"{bit(friend, bonus)}; the last world's party {party}; max HP {hp0} -> {max_hp()}")
        ok = ok and (not lost or max_hp() > hp0)
    said = find(friend.since(marks["B"]), "TODO 5.56")
    given = [m[1] for l in said if (m := re.search(r"item (0x[0-9A-F]+) of the story.*is ours", l))]
    want = len(lost) + bool(lost)
    if valor:
        blade = int.from_bytes(sv(friend, VALOR_BLADE, 2), "little")
        order = [int(g, 16) for g in given]
        out.append(f"Valor Form's own Keyblade: item 0x{blade:X} (0 = none); given in this order: {given}")
        ok = ok and blade != 0 and STAR in order and FORM in order and order.index(STAR) < order.index(FORM)
    twice = {g for g in given if given.count(g) > 1}
    out.extend("   B " + l[:190] for l in said[:14])
    out.append(f"items given {len(given)} (expected {want}), twice {twice}; bonuses given {len([l for l in said if 'story sync: bonus' in l])} "
               f"(expected {int(bool(lost))}); the host given any {len(find(host.since(marks['A']), 'TODO 5.56'))} (expected 0)")
    ok = ok and len(given) == want and not twice and len([l for l in said if "story sync: bonus" in l]) == int(bool(lost))
    out.append("REPRODUCED" if not ok else "not reproduced")
    return ok


PROP, COMMAND, RECORD = "F_EX040_SPARROW", 0x165, 8  # the Limit's own object, its menu command, Jack Sparrow's record


def sparrow_limit(copies, a, out):
    """1.501: Barbossa's room (10/0A programs 60, Jack Sparrow in the party), the --by player uses his Limit. REPRODUCED = the
    other game never has the Limit's own object, or misses one of its script effects, or still has the object 5 s after."""
    if a.slot != 59 or not any("KH2COOP_ENEMY_GOD=1" in e for e in a.env):
        out.append("SETUP FAILURE: needs --slot 59 --env KH2COOP_ENEMY_GOD=1")
        return False
    doer, watcher = (copies[1], copies[0]) if a.by == "B" else (copies[0], copies[1])
    t.load_both(copies, a.slot, a.room)
    out.append(f"Limit abilities switched on {[t.equip_limits(c, (1, 2, 3, RECORD)) for c in copies]}")
    bench.warp(0x10, 0x0A, 60)
    bench.wait("both in 10/0A", lambda: all(c.room() == (0x10, 0x0A) and c.game.sora() for c in copies), 90, copies)
    time.sleep(12)
    base = {c.name: t.script_counts(c.since(0)) for c in copies}
    m = {c.name: c.mark() for c in copies}
    if not t.open_limits(doer, COMMAND):
        bench.screenshot(doer.hwnd, os.path.join(OUT, "sparrow_limit_menu.png"))
        out.append(f"SETUP FAILURE: {doer.name}'s Limit list has no {COMMAND:#x}: {[hex(x) for x in t.menu_page(doer)[1]]}")
        return False
    doer.game.pad.run(["tap", "cross", "wait", "300"])
    t0, seen, shots, ended = time.time(), {c.name: [] for c in copies}, [2, 5, 9], None
    while time.time() - t0 < 50 and (ended is None or time.time() - ended < 5):
        for c in copies:
            c.lines()
            if c.crash or not c.alive():
                raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
            n = sum(name == PROP for _, name in bench.actors(c))
            if not seen[c.name] or seen[c.name][-1][1] != n:
                seen[c.name].append((round(time.time() - t0, 1), n))
        if shots and time.time() - t0 > shots[0]:
            for c in copies:
                bench.screenshot(c.hwnd, os.path.join(OUT, f"sparrow_limit_{a.by}_{shots[0]}s_{c.name}.png"))
            shots.pop(0)
        if ended is None and find(doer.since(m[doer.name]), "our Limit's end ran"):
            ended = time.time()
        if ended is None:
            doer.game.pad.run(["tap", "triangle", "wait", "150"])
        else:
            time.sleep(0.2)
    if not find(doer.since(m[doer.name]), "command 0x165") or not find(doer.since(m[doer.name]), "our Limit started"):
        out.append(f"SETUP FAILURE: {doer.name}'s Limit {COMMAND:#x} never started")
        return False
    for c in copies:
        out.extend(f"   {c.name} " + l[:200] for l in [l for l in c.since(m[c.name]) if "Limit's prop" in l or "TODO 1.499" in l][:12])
    time.sleep(32)  # motion mirror's totals come every 30 s
    now = {c.name: t.script_counts(c.since(0)) for c in copies}
    sent, made = now[doer.name][0] - base[doer.name][0], now[watcher.name][1] - base[watcher.name][1]
    hers = seen[watcher.name]
    had, left = any(n for _, n in hers), hers[-1][1]
    out.append(f"{PROP} in each game over time (s, how many): {seen}; the Limit ended {ended and round(ended - t0, 1)} s in")
    out.append(f"script effects sent by {doer.name} {sent}, made in {watcher.name} {made}; crashed {[c.name for c in copies if c.crash or not c.alive()]}")
    if not any(n for _, n in seen[doer.name]):
        out.append(f"SETUP FAILURE: {doer.name}'s own game never had {PROP}")
        return False
    bad = not had or bool(left) or not sent or made < sent or ended is None or any(c.crash or not c.alive() for c in copies)
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


BOSS = (0x04, 0x26)  # Marluxia's data fight, programs 0x91
word = lambda c: read_u(c, c.game.base + 0x2A171E8) & 3


def fight(copy="A"):
    bench.debug(copy, 12, *BOSS, 0, 0, 0x91, 0x91, 0x91, 0, fmt="<IiBBBBHHHH")


def walks(c):
    """How far its Sora goes in 0.9 s of stick."""
    p = f3(c, head(c) + 0x70) if head(c) else None
    c.game.pad.run(["stick", "0", "1", "900"])
    q = f3(c, head(c) + 0x70) if head(c) else None
    return round(math.hypot(q[0] - p[0], q[2] - p[2])) if p and q else None


def join_waits(copies, a, out):
    """1.493: the friend joins while the host fights Marluxia. It must stand free in its own room with the line on its screen,
    then start together with the host at: over (the mission ends, no load), continue (the host loads the fight again), leave (the
    host goes to 04/0A). late: with the host all along, but 2-3 s behind, so it comes in after the opening's start: it must be
    sent back out within 40 s. quiet: as over, and the friend's link goes silent for 4 s as it comes back (a fault of the old
    version: the host then made no copy of it). stuck (FORCED: its control is held off from the load on): it can't move in the
    fight, so it must leave by itself about 10 s after the host is free. REPRODUCED = it stands in the fight without control, or doesn't come in after the release."""
    host, friend = copies
    case = CASE or "over"
    left = []
    load_both(copies, a.slot, a.room)
    if case == "late":
        m2, mb = host.mark(), friend.mark()
        bench.debug("B", 12, 0x04, 0x0A, 0, 0, 2, 0, 0x10, 0, fmt="<IiBBBBHHHH")
        time.sleep(0.35)  # its own load has started: it can't take the host's
        fight()
    elif case == "stuck":
        m2, mb = host.mark(), friend.mark()

        def hold():
            end = time.time() + 110
            while time.time() < end and not left:
                try:
                    if friend.room() == BOSS and not word(friend) & 2:
                        t.write_mem(friend, friend.game.base + 0x2A171E8, struct.pack("<I", read_u(friend, friend.game.base + 0x2A171E8) | 2))
                except Exception:
                    pass
                time.sleep(0.005)
        fight()
        threading.Thread(target=hold, daemon=True).start()
    else:
        m = host.mark()
        bench.set_title(host.hwnd, "A host: join_waits [THE TEST CLOSES THE CLIENT ON PURPOSE, not a crash]")
        friend.proc.kill()
        bench.wait("the host sees the link lost", lambda: find(host.since(m), "link watch: connection lost"), 25, [host])
        time.sleep(2)
        bench.debug("A", 10, 3)
        bench.wait("playing on", lambda: find(host.since(m), "link watch: playing on with Donald and Goofy"), 20, [host])
        time.sleep(3)
        copies[1] = friend = bench.launch(a.run_env, names=("B",), keep_running=True)[0]
        m2 = host.mark()
        fight()
        bench.wait("the host in the fight", lambda: host.room() == BOSS and host.game.sora(), 90, copies)
        time.sleep(3)
        if a.pick == 0:  # --pick 1: it arrives while the opening still runs
            bench.wait("his opening over", lambda: word(host) == 0, 60, copies)
        mb = friend.mark()

        def load():
            try:
                scene.load_slot(friend.game, a.slot, None)
            except Exception as e:
                out.append(f"   the friend's load: {str(e)[:120]}")
        threading.Thread(target=load, daemon=True).start()
    out.append(f"case {case}, pick {a.pick}")
    waits = lambda: find(friend.since(mb), "we came too late for the host's fight" if case == "stuck" else "started without us: we wait in")
    silent = False
    t0, rows = time.time(), []
    while time.time() - t0 < 120 and not waits():
        alive_or_fail(copies)
        if case == "quiet" and not silent and find(host.since(m2), "co-op again"):
            bench.debug("B", 36, 4000)
            silent = True
            out.append(f"   the friend's link silent for 4 s from {time.time() - t0:.1f} s")
        try:
            r = (host.room(), word(host), friend.room(), word(friend))
        except Exception:
            r = None
        if not rows or rows[-1][1] != r:
            rows.append((round(time.time() - t0, 1), r))
        time.sleep(0.25)
    out.append(f"(host room, word, friend room, word) over time {rows}")
    waited = bool(waits())
    left.append(1)
    time.sleep(12)
    alive_or_fail(copies)
    outside, free = friend.room() != BOSS, word(friend) == 0
    line = find(friend.since(mb), "INFO text 16")
    out.append(f"waits {waited}, outside {outside} (0x{friend.room()[0]:02X}/0x{friend.room()[1]:02X}), free {free}, walked {walks(friend)}, its line {len(line)}")
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"join_waits_{case}_{c.name}_1.png"))
    m3 = host.mark()
    if case in ("continue", "late"):
        fight()
        goal = BOSS
    elif case == "leave":
        bench.debug("A", 12, 0x04, 0x0A, 0, 0, 2, 0, 0x10, 0, fmt="<IiBBBBHHHH")
        goal = (0x04, 0x0A)
    else:
        mission = read_u(host, host.game.base + 0x2A0FF68, 8)
        t.write_mem(host, mission + 4, struct.pack("<I", read_u(host, mission + 4) | 4))  # bit 2: ended, as a fight that leads nowhere
        goal = BOSS
    t1, together = time.time(), None
    while time.time() - t1 < 90 and not together:
        alive_or_fail(copies)
        try:
            if find(host.since(m3), "load barrier: loading world") and all(c.room() == goal and c.game.sora() and word(c) == 0 for c in copies):
                time.sleep(2)
                if all(word(c) == 0 for c in copies):
                    together = round(time.time() - t1, 1)
        except Exception:
            pass
        time.sleep(0.25)
    made = copies_made(host.since(m3))
    out.append(f"both free in 0x{goal[0]:02X}/0x{goal[1]:02X} after {together} s; walked {[walks(c) for c in copies]}; the host's copies made {len(made)}")
    for c, mm in ((host, m2), (friend, mb)):
        out.extend(f"   {c.name} " + l[:200] for l in c.since(mm) if "1.493" in l or "link watch:" in l or "load barrier: released" in l)
        bench.screenshot(c.hwnd, os.path.join(OUT, f"join_waits_{case}_{c.name}_2.png"))
    if case == "quiet" and not silent:
        out.append("NOT TESTED: the link was never silenced")
        return False
    good = waited and outside and free and bool(line) and together is not None and bool(made)
    out.append("not reproduced" if good else "REPRODUCED")
    return good


def other_version(copies, a, out):
    """1.493, a review's find 2026-12-29 (--slot 13, A:KH2COOP_GOD=0): the friend waits outside in the host's own room, in its older
    version. Both in 05/05 with 78 (Shadow Stalker); both links silent; the host continues alone and goes into 79 (Dark Thorn, the
    same room); the links come back. Then a 9999 hit on the host. REPRODUCED = the host goes down (nobody is there to help) in place of
    a Game Over, or the host's boss is made in the friend's old room."""
    host, friend = copies
    go = lambda n: bench.debug("A", 12, 0x05, 0x05, 0, 0, n, n, n, 0, fmt="<IiBBBBHHHH")
    load_both(copies, a.slot, a.room)
    go(78)
    bench.wait("Shadow Stalker's room in both", lambda: all(c.room() == (5, 5) and c.game.sora() for c in copies), 90, copies)
    time.sleep(10)
    m, mb = host.mark(), friend.mark()
    for c in "AB":
        bench.debug(c, 36, 240000)
    bench.wait("the host's 'Connection lost' screen", lambda: find(host.since(m), "opening the 'Connection lost' screen"), 40, copies)
    t0 = time.time()
    while not find(host.since(m), "link menu: Continue Alone picked") and time.time() - t0 < 20:
        host.game.pad.run(["tap", "cross", "wait", "500"])
    bench.wait("the host's room again", lambda: find(host.since(m), "playing on with Donald and Goofy") and host.game.sora(), 60, copies)
    time.sleep(8)
    go(79)
    t0 = time.time()
    while not find(host.since(m), "our room is closed to it") and time.time() - t0 < 150:
        alive_or_fail(copies)
        time.sleep(0.5)
    if not find(host.since(m), "our room is closed to it"):
        out.append(f"NOT TESTED: the host's fight never closed its room; it is in 0x{host.room()[0]:02X}/0x{host.room()[1]:02X}")
        return False
    for c in "AB":
        bench.debug(c, 36, 0)
    bench.wait("the friend waits outside", lambda: find(friend.since(mb), "started without us: we wait in"), 40, copies)
    time.sleep(15)
    alive_or_fail(copies)
    models = {c.name: sorted({n for _, n in bench.actors(c) if n.startswith("B_")}) for c in copies}
    made = [l[13:150] for l in friend.since(mb) if "spawn:" in l and "made" in l and "B_BB1" in l]
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"other_version_{c.name}.png"))
    m2 = host.mark()
    bench.debug("A", 0, 9999)
    time.sleep(8)
    down, over = find(host.since(m2), "down instead of dead"), find(host.since(m2), "game over")
    bench.screenshot(host.hwnd, os.path.join(OUT, "other_version_A_after.png"))
    out.append(f"rooms {[c.room() for c in copies]}, bosses {models}, made in the friend's {made}; the 9999 hit: down {len(down)}, "
               f"Game Over lines {[l[13:100] for l in over][:3]}, the host's HP {t.sora_hp(host)}")
    bad = bool(down) or bool(made)
    if not bad and not over and t.sora_hp(host):
        out.append("NOT TESTED: the hit didn't land")
        return False
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


def two_hosts(copies, a, out):
    """REPRODUCED = two Hosts link, or one of them isn't told on screen. The right role afterwards must link: a wrong refusal fails too."""
    host, friend = copies
    load_both(copies, a.slot, a.room)
    bench.set_title(host.hwnd, "A host: two_hosts [THE TEST CLOSES THE CLIENT ON PURPOSE, not a crash]")
    m = host.mark()
    friend.proc.kill()
    bench.wait("the host sees the link lost", lambda: find(host.since(m), "link watch: connection lost"), 25, [host])
    time.sleep(2)
    bench.debug("A", 10, 3)  # Continue Alone
    bench.wait("playing on", lambda: find(host.since(m), "link watch: playing on with Donald and Goofy"), 20, [host])
    m = host.mark()
    # --case steam: over UDP the second Host is refused at the door, so B joins as the Client and only its poses say Host
    steam = CASE == "steam"
    twin = bench.launch(a.run_env + ["B:KH2COOP_TEST_POSE_HOST=1" if steam else "B:KH2COOP_ROLE=host"], names=("B",), keep_running=True)[0]
    copies[1] = twin
    scene.load_slot(twin.game, a.slot, None)
    lines = ["scene sync: INFO line 17 shown", "scene sync: INFO line 18 shown"] if steam else ["scene sync: INFO line 19 shown"]
    end, shot, told = time.time() + 45, set(), 1 if steam else 2
    while time.time() < end and len(shot) < told:
        alive_or_fail(copies)
        for c, since in ((host, m), (twin, 0)):
            if c.name not in shot and any(find(c.since(since), l) for l in lines):
                time.sleep(1.2)
                bench.screenshot(c.hwnd, os.path.join(OUT, f"two_hosts_{c.name}.png"))
                roles.screen_grab(c.hwnd, os.path.join(OUT, f"two_hosts_{c.name}_f3.png"))
                shot.add(c.name)
        time.sleep(0.5)
    linked = ([] if steam else find(twin.since(0), "avatar link: first packet from peer")) + find(host.since(m), "link watch: the friend's game is back")
    out.append(f"two Hosts: told on screen {sorted(shot)}, linked {len(linked)}")
    out.extend(f"   {c.name} {l[:200]}" for c, s in ((host, m), (twin, 0)) for l in (find(c.since(s), "but is the") + find(c.since(s), "IGNORING the peer"))[:2])
    m = host.mark()
    twin.proc.kill()
    time.sleep(5)
    copies[1] = back = bench.launch(a.run_env, names=("B",), keep_running=True)[0]
    try:
        scene.load_slot(back.game, a.slot, None)
    except SystemExit as e:  # its room check: it may follow the host first
        out.append(f"   (the load: {e})")
    end = time.time() + 30
    while time.time() < end and not find(back.since(0), "avatar link: first packet from peer"):
        alive_or_fail(copies)
        time.sleep(0.5)
    again = bool(find(back.since(0), "avatar link: first packet from peer") and find(host.since(m), "link watch: the friend's game is back"))
    out.append(f"back as the Client: linked {again}")
    bad = bool(linked) or len(shot) < told
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad and again


def another_header(src, dst):
    """The save chunk's first 16 bytes changed (they differ between accounts, L2099), its CRC made right again."""
    d = bytearray(open(src, "rb").read())
    at = d.index(b"sqEX")
    size, = struct.unpack(">I", d[at - 4:at])
    for i in range(16):
        d[at + 4 + i] ^= 0x5A
    d[at + 4 + size:at + 8 + size] = struct.pack(">I", zlib.crc32(d[at:at + 4 + size]))
    open(dst, "wb").write(d)


def other_account(copies, a, out):
    """REPRODUCED = LOAD (CO-OP) or Play Style's Co-op refuses the file and the screen says nothing."""
    folder = os.path.join(ROOT, "build", "test_coop_saves", "motion_account")
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    good, path = os.path.join(ROOT, "build", "test_coop_saves", "A", ng.SAVE), os.path.join(folder, ng.SAVE)
    another_header(good, path)
    if CASE == "bak":
        shutil.copy(good, path[:-4] + ".bak")
    before = {f: ng.sha(os.path.join(folder, f)) for f in os.listdir(folder)}
    copies[0].proc.kill()
    time.sleep(3)
    c = copies[0] = bench.launch(a.run_env + [f"A:KH2COOP_COOP_SAVE_DIR={folder}"], names=("A",), keep_running=True)[0]
    m = c.mark()
    scene.open_save_list(c.game, coop=True)
    refused = ng.wait_log(c, m, "can't be used; nothing happens", 10)
    title = ng.wait_log(c, m, "co-op save: the title says:", 2) and ng.wait_log(c, m, "diagnostic panel: shown by itself", 2)
    roles.screen_grab(c.hwnd, os.path.join(OUT, f"other_account_{CASE}_title.png"))
    m2 = c.mark()
    ng.open_new_game(c)
    ng.choose(c, 1, 1)
    stays = ng.wait_log(c, m2, "can't be used (above); the page stays", 10)
    page = ng.wait_log(c, m2, "co-op save: the title says:", 2)
    ng.wait_page(c, 1, "Play Style after the refusal")
    bench.screenshot(c.hwnd, os.path.join(OUT, f"other_account_{CASE}_page.png"))  # its help line: look at it
    roles.screen_grab(c.hwnd, os.path.join(OUT, f"other_account_{CASE}_page_f3.png"))
    ng.back(c)
    time.sleep(2)
    hidden = bool(find(c.since(m2), "diagnostic panel: no longer shown by itself"))
    same = before == {f: ng.sha(os.path.join(folder, f)) for f in os.listdir(folder)}
    says = find(c.since(m), "co-op save: the title says:")
    out.extend("   " + l[:220] for l in says[:2])
    out.append(f"refused on LOAD (CO-OP) {refused}, on Play Style {stays}; said there {title}, {page}; hidden again {hidden}; files unchanged {same}")
    if not (refused and stays):
        out.append("SETUP FAILURE: the file wasn't refused")
        return False
    named = not says or ("KHIIFM_WW.bak" in says[-1]) == (CASE == "bak")
    bad = not (title and page)
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad and same and hidden and named


DRAWN = 0x70  # an actor's drawn place (as ship_rider reads it)


def ship_own(copies, a, out):
    """TODO 1.50: the ship fight (save 45, 12/16 programs 72), only the friend shoots: rounds of Square and Triangle.
    REPRODUCED (the fault) = the friend has no bike of its own under its Sora, or none of its bike's hits reaches the
    host's enemies. Pass = in each game both riders have a bike within 150, the friend's hits are played whole in the
    host's game, Riku is beside the host's rider and on nothing in the friend's game, the stand-in's bike plays its
    motion, no crash for a minute after it (F857 came 4.3 s in)."""
    host, friend = copies
    load_both(copies, 45, (0x12, 0x12))
    marks = {c.name: c.mark() for c in copies}
    bench.warp(0x12, 0x16, 72)
    bench.wait("both in the ship fight", lambda: all(c.room() == (0x12, 0x16) and c.game.sora() for c in copies),
               90, copies)
    time.sleep(12)  # the opening shot
    rows, t0, n = {c.name: [] for c in copies}, time.time(), 0
    while time.time() - t0 < (90 if a.seconds == 420 else a.seconds):
        keys = ["tap", "square", "wait", "200", "tap", "triangle", "wait", "200"] * 5
        friend.game.pad.run(keys)
        if time.time() - t0 > 60:  # then the host too: its shots must show in the friend's game (the review's find on 1.50a)
            host.game.pad.run(keys)
        for c in copies:
            c.lines()
            if c.crash or not c.alive():
                raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
            try:
                acts = bench.actors(c)
                sora = acts[0][0]
                other = next((x for x, m in acts if m.startswith("P_EX100_SIDECAR") and x != sora), 0)
                bikes = [f3(c, x + DRAWN) for x, m in acts if m.startswith("B_EX270_SIDECAR")]
                riku = next((x for x, m in acts if m.startswith("P_EH000_SIDECAR")), 0)
                if not other or not riku:
                    continue
                me, they, r = f3(c, sora + DRAWN), f3(c, other + DRAWN), f3(c, riku + DRAWN)
                near = lambda p: min((math.dist(p, b) for b in bikes), default=1e9)
                rows[c.name].append((len(bikes), near(me), near(they), math.dist(r, me), math.dist(r, they),
                                     read_u(c, riku + 0x6A0) != 0))
            except (OSError, struct.error, IndexError):
                pass
        if n % 5 == 0:
            for c in copies:
                bench.screenshot(c.hwnd, os.path.join(OUT, f"ship_own_{c.name}_{n // 5}.png"))
        n += 1
        if time.time() - t0 > 60 and len(find(friend.since(marks["B"]), "bike effect")) >= 20:  # the Host's shots show: the log stops at 20
            break
    med = lambda v: sorted(v)[len(v) // 2] if v else None
    ok = True
    for c in copies:
        r = rows[c.name]
        out.append(f"{c.name}: {len(r)} samples; bikes {med([x[0] for x in r])}; median gap of a bike to our own Sora "
                   f"{med([x[1] for x in r])}, to their rider {med([x[2] for x in r])}; Riku to our Sora "
                   f"{med([x[3] for x in r])}, to their rider {med([x[4] for x in r])}; Riku attached in "
                   f"{sum(x[5] for x in r)}")
        ok &= bool(r) and med([x[0] for x in r]) == 2 and med([x[1] for x in r]) < 150 and med([x[2] for x in r]) < 150
    fl, hl = friend.since(marks["B"]), host.since(marks["A"])
    own = find(fl, "object 0x841") and find(fl, "is its rider's own ride")
    off = [l for l in find(fl, "taken off our own ride") if "STILL ON" not in l]
    motion = {c.name: len(find(c.since(marks[c.name]), "the other player's bike plays motion 0")) for c in copies}
    sent = find(fl, "sent whole to the host")
    whole = [l for l in find(hl, "world: friend hit our#") if "played whole" in l]
    rest = [l for l in find(hl, "world: friend hit our#") if "played whole" not in l]
    fr = rows["B"]
    beside = bool(fr) and med([x[4] for x in fr]) < med([x[3] for x in fr]) + 300 and not any(x[5] for x in fr[1:])
    out.append(f"friend: own ride {bool(own)}, Riku taken off it {len(off)} time(s), beside the host's rider {beside}; "
               f"stand-in bikes' motion {motion}")
    out.append(f"the friend's hits sent whole {len(sent)}, played whole in the host's game {len(whole)}, other lines {len(rest)}")
    out.extend("   A " + l[:190] for l in (whole + rest)[:12])
    if not sent and own:
        out.append("SETUP: the friend's shots hit nothing (no reaction command came up, or no enemy near): not a verdict on 1.50b")
    shots = find(fl, "bike effect")
    lost = [l for l in find(fl, "(obj 0x841) not run") if "host call 1/87" in l or "host call 1/21" in l or "host call 1/22" in l]
    out.append(f"the host's shots drawn in the friend's game {len(shots)}, not drawn {len(lost)}")
    out.extend("   B " + l[:190] for l in (shots + lost)[:4])
    ok = ok and bool(shots) and not lost
    ok = ok and bool(own) and bool(off) and beside and all(motion.values()) and bool(whole)
    out.append("not reproduced" if ok else "REPRODUCED")
    return ok


SORA_FADE = 0xA08  # kActorFade: how visible an actor is, 1.0 = all of it


def refused_card(copies, a, out):
    """1.506, forced failure: story Luxord (12/0E program 58) makes a card of the friend, whose game says the card's model isn't
    loaded (B:KH2COOP_TEST_NO_FILES=1537). REPRODUCED = a crash, or its Sora still unseen in either game 4 s later."""
    if not any("B:KH2COOP_TEST_NO_FILES=1537" in e for e in a.env):
        out.append("SETUP FAILURE: needs --env B:KH2COOP_TEST_NO_FILES=1537 (without it the friend becomes a card: luxord_form --what card)")
        return False
    host, friend = copies
    marks = t.enter_boss(copies, 0x12, 0x0E, 58, "B_EX150", out)
    time.sleep(4)
    refused = lambda: find(friend.since(marks["B"]), "trap_player_capture_form(1537) not run: its model isn't loaded here")
    body = lambda: len(find(friend.all, "a capture call on our Sora")) > len(find(friend.all, "stand-in: our capture ended"))
    t0, asked = time.time(), 0.0
    while time.time() - t0 < 120 and not refused():
        for c in copies:
            c.lines()
            if c.crash or not c.alive():
                raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
        if time.time() - asked > 7 and not body():  # his own act that makes a card of the nearer Sora; not while he has a die of it
            asked = time.time()
            for c, d in ((friend, 110.0), (host, 900.0)):
                if lux := bench.actor_by_model(c, "B_EX150"):
                    p = t.actor_pos(c, lux)
                    bench.debug(c.name, 15, p[0] + d, p[1], p[2], fmt="<Iifff")
            time.sleep(0.5)
            if lux := bench.actor_by_model(host, "B_EX150"):
                kh2cmd.query(bench.COPIES["A"]["debug"], f"act {lux:x} rc_card_failure")
        time.sleep(0.2)
    if not refused():
        out.append("NOT TESTED: the friend's game never refused the card in 120 s")
        return False
    if body():
        out.append("NOT TESTED: the friend was already a die when its game refused the card, and stays one in both games")
        return False
    time.sleep(4)
    own = struct.unpack("<f", peek.read(friend.game.h, head(friend) + SORA_FADE, 4))[0]
    copy = t.seen_again(host, friend)
    for c in copies:
        c.lines()
        bench.screenshot(c.hwnd, os.path.join(OUT, f"refused_card_{c.name}.png"))
        keys = ("trap_player_c", "faded back in", "stand-in:", "exception", "CRASH")
        out.extend(f"   {c.name} " + l[:190] for l in [l for l in c.since(marks[c.name]) if any(k in l for k in keys)][:14])
    dead = [c.name for c in copies if c.crash or not c.alive()]
    out.append(f"4 s after the refusal the friend's Sora is visible {own} in its own game, {copy} in the host's; crashed {dead}")
    bad = bool(dead) or own != 1.0 or copy != 1.0
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


ts = lambda l: int(l[:2]) * 3600 + int(l[3:5]) * 60 + float(l[6:12])


def rising_dead(copies, a, out):
    """1.492 (--slot 97 --env KH2COOP_TEST_ONE_HIT=1, --seconds 120): 'apart' with Triangle mashed, then the friend's own log: each
    Rising Sun (command 300) whose knight the host's game killed while it held the friend. REPRODUCED = none of those rides got
    its follow-up (427) used after the kill. Also fails if a knight that waited never died in our game."""
    host, friend = copies
    a.triangle = True
    a.seconds = 120 if a.seconds == 420 else a.seconds
    m = friend.mark()
    t.apart(copies, a, out)
    lines = friend.since(m)
    bound, rides, follow, stuck = {}, 0, 0, 0
    for i, l in enumerate(lines):
        if b := re.search(r"host#(\d+) \S+ bound to ours#(\d+)", l):
            bound[b[1]] = b[2]
        p = re.search(r"we used command 300 of our \S+ \(bound to host#(\d+)\)", l)
        if not p or p[1] not in bound:
            continue
        ours, t0 = bound[p[1]], ts(l)
        after = [k for k in lines[i + 1:i + 6000] if ts(k) - t0 < 40]
        dead = next((k for k in after if ts(k) - t0 < 3 and re.search(rf"ours#{ours} \S+ (stays until the host|killed \(the host)", k)), None)
        if not dead:
            continue
        rides += 1
        used = [k for k in after if "we used command 427" in k and f"host#{p[1]})" in k and ts(k) > ts(dead)]
        gone = [k for k in after if re.search(rf"ours#{ours} \S+ killed", k)]
        follow += bool(used)
        stuck += not gone and ts(lines[-1]) - ts(dead) > 32
        out.append(f"   {l[:12]} host#{p[1]}: dead there {ts(dead) - t0:+.2f} s, 427 used {[round(ts(k) - t0, 2) for k in used]}, "
                   f"dead here {[round(ts(k) - t0, 2) for k in gone]}")
    out.append(f"rides whose knight the first strike killed {rides}, with the follow-up used {follow}, a knight left alive {stuck}")
    if not rides:
        out.append("NOT TESTED: no knight died under the first strike")
        return False
    out.append("REPRODUCED" if not follow or stuck else "not reproduced")
    return bool(follow) and not stuck


DISPEL, EXITS = 721, (711, 762, 763, 764)  # his RC back to the main arena; the book's own way out: Unlock, Retrieve, Liberate, Return


def book_out(copies, a, out):
    """1.502 (--slot 45): Zexion's book. --case exit (default): it opens on the friend, who turns pages until an exit command shows
    and picks it; host: the same with the host caught; down: the friend, caught, takes a 9999 hit; leave: the caught friend's
    game closes: 'Connection lost' pauses the fight, Continue Alone loads it again, and the old book must be gone; a new one that
    catches the host must end by its own page. Whoever is offered Dispel presses it (your idea 2026-12-28), and after the book the fight goes on up to 75 s for one.
    REPRODUCED = the book's look was put on the other player's menu too, the book isn't over after 25 s (exit, host: 60 s), or
    after a Dispel a game isn't back in the main arena."""
    host, friend = copies
    case = CASE or "exit"
    load_both(copies, a.slot, a.room)
    marks = {c.name: c.mark() for c in copies}
    bench.warp(0x04, 0x22, 0x98)
    bench.wait("Zexion in both", lambda: all(c.room() == (4, 0x22) and bench.actor_by_model(c, "B_EX370") for c in copies), 90, copies)
    time.sleep(6)
    caught_one, other = (host, friend) if case == "host" else (friend, host)
    keepers = [t.HpKeeper([c]) for c in copies] if case == "down" else []  # that case runs with KH2COOP_GOD=0
    t0, put, hit, live, dispels = time.time(), 0.0, None, list(copies), []  # dispels: (who, seconds, whose game is back)
    main = lambda c: bool(read_u(c, c.game.base + 0xABCBD8, 8) & 2)  # the room's piece 1: his book's world hides it (F1588)

    def dispel():
        """Presses Dispel for each player who is offered it, then waits up to 10 s for the main arena in every game."""
        for c in live:
            if t.rc_now(c) != DISPEL:
                continue
            bench.screenshot(c.hwnd, os.path.join(OUT, f"book_{case}_dispel_{c.name}.png"))
            t2 = time.time()
            c.game.pad.run(["tap", "triangle", "wait", "100"])
            while time.time() - t2 < 10 and not all(map(main, live)):
                alive_or_fail(live)
                if t.rc_now(c) == DISPEL:
                    c.game.pad.run(["tap", "triangle", "wait", "100"])
                time.sleep(0.05)
            dispels.append((c.name, round(time.time() - t2, 1), [x.name for x in live if main(x)]))
            return
    while time.time() - t0 < 330 and not hit:  # when he opens it is his own choice
        alive_or_fail(copies)
        q = t.actor_pos(caught_one, bench.actor_by_model(caught_one, "B_EX370"))
        if q and time.time() - put > 4:
            put = time.time()
            bench.debug(caught_one.name, 15, q[0] + 150.0, q[1], q[2], fmt="<Iifff")
            bench.debug(other.name, 15, q[0] - 1000.0 if q[0] > 0 else q[0] + 1000.0, q[1], q[2], fmt="<Iifff")
        caught_one.game.pad.run(["tap", "cross", "wait", "200"] * 3)
        dispel()
        hit = find(host.since(marks["A"]), "the book's hit landed on")
    if not hit or ("our Sora" in hit[-1]) != (case == "host"):
        out.append(f"NOT TESTED: his book caught {hit[-1][13:120] if hit else 'nobody'}; Dispel {dispels}")
        return False
    time.sleep(2.5)
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"book_{case}_1_{c.name}.png"))
    t1 = time.time()
    if case == "down":
        keepers[1].stop()
        time.sleep(0.3)
        bench.debug("B", 0, 9999)
    elif case == "leave":
        bench.set_title(host.hwnd, "A host: book_out [THE TEST CLOSES THE CLIENT ON PURPOSE, not a crash]")
        m = host.mark()
        friend.proc.kill()
        live[:] = [host]
        bench.wait("the host sees the link lost", lambda: find(host.since(m), "link watch: connection lost"), 25, live)
        bench.wait("the 'Connection lost' screen", lambda: find(host.since(m), "opening the 'Connection lost' screen"), 60, live)
        t2 = time.time()  # its first row by hand: the debug command counts while the screen is still up, and nothing loads then
        while not find(host.since(m), "link menu: Continue Alone picked") and time.time() - t2 < 20:
            host.game.pad.run(["tap", "cross", "wait", "500"])
        bench.wait("the fight loaded again", lambda: find(host.since(m), "link watch: playing on") and find(host.since(m), "load barrier: loading world")
                   and host.game.sora() and t.actor_pos(host, bench.actor_by_model(host, "B_EX370")), 60, live)
        marks["again"] = host.mark()
    over = lambda: find(host.since(marks["A"]), "'s book ends (1/360)")
    page_of = re.compile(r"trap_command_override_top\((\d+), (\d+), (\d+), (\d+)|offers (?:us )?commands (\d+)/(\d+)/(\d+)/(\d+)")

    seen = []

    def book_step(c):
        """One press in c's book: the exit command if the page has one, else Turn; refused while a spell holds Sora."""
        m = [x for l in c.since(marks[c.name]) if (x := page_of.search(l))]
        shown = [int(v) for v in m[-1].groups() if v] if m else []  # the page's four commands, from c's log
        if shown and shown not in seen:
            seen.append(shown)
        at_ = next((k for k, x in enumerate(shown) if x in EXITS), None)
        if at_ is None:
            c.game.pad.run(["tap", "triangle", "wait", "900"])
            return
        for _ in range(4):
            if t.menu_page(c)[2] == at_:
                break
            c.game.pad.run(["tap", "down", "wait", "200"])
        c.game.pad.run(["tap", "cross", "wait", "600"])

    def book_open():
        """The player a book holds now, from the host's log (after Continue Alone: only that new fight's books)."""
        m = [l for l in host.since(marks.get("again", marks["A"])) if "book's hit landed on" in l or "'s book ends (1/360)" in l]
        return None if not m or "book ends" in m[-1] else host if "our Sora" in m[-1] else friend
    while case != "leave" and time.time() - t1 < (60 if case in ("exit", "host") else 25) and not over():
        alive_or_fail(live)
        if case in ("exit", "host"):
            book_step(caught_one)
        time.sleep(0.1)
    took = round(time.time() - t1, 1)
    time.sleep(2)
    for c in live:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"book_{case}_2_{c.name}.png"))
    look = {c.name: [l[13:90] for l in find(c.since(marks[c.name]), "the book's look")] for c in copies}
    ended = [l[13:170] for l in find(host.since(marks["A"]), "book holds is down or gone")]
    out.append(f"caught: {hit[-1][13:110]}; over {bool(over())} after {took} s; ended by us {ended}; looks {look}")
    out.append(f"the book's pages {seen}; look at book_{case}_1_A/B.png: grey plates = the book")
    fighter, t2, put, had = caught_one if case in ("exit", "host") else host, time.time(), 0.0, len(dispels)
    while time.time() - t2 < (150 if book_open() else 75) and len(dispels) == had:  # on in his book's world, until Dispel
        alive_or_fail(live)
        if (held := book_open()) in live:  # caught once more: out by its page first
            book_step(held)
            continue
        q = t.actor_pos(fighter, bench.actor_by_model(fighter, "B_EX370"))
        if q and time.time() - put > 4:
            put = time.time()
            bench.debug(fighter.name, 15, q[0] + 150.0, q[1], q[2], fmt="<Iifff")
        fighter.game.pad.run(["tap", "cross", "wait", "200"] * 3)
        dispel()
    for k in keepers[:1]:
        k.stop()
    out.append(f"Dispel (who pressed, seconds, whose game is back in the main arena): {dispels or 'never offered'}; "
               f"now in it: {[c.name for c in live if main(c)]}")
    stuck = [d for d in dispels if len(d[2]) < (2 if case != "leave" else 1)]
    wrong = [l for l in look[other.name] if "is on" in l]
    left = look[caught_one.name] and "is on" in look[caught_one.name][-1] and case not in ("leave", "host")  # host: his own 1/360 resets it
    still = book_open()
    if case == "leave":
        out.append(f"after Continue Alone: books that caught the host {len(find(host.since(marks['again']), 'hit landed on our Sora'))}, one still open {bool(still)}")
    bad = (bool(wrong) and case != "leave") or not look[caught_one.name] or bool(left) or bool(stuck) or (
        bool(still) if case == "leave" else not over() or (case == "down" and not ended))
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


def to_gamblers(copies):
    """Both into the Mansion's 02/10 (programs 0/7/0) and on to its middle: its enemies come only once a Sora walks in (the user's
    catch, 2026-12-28). Waits for the Gambler in both games."""
    bench.debug("A", 12, 0x02, 0x10, 0, 0, 0, 7, 0, 0, fmt="<IiBBBBHHHH")
    bench.wait("both in 02/10", lambda: all(c.room() == (0x02, 0x10) and c.game.sora() for c in copies), 90, copies)
    time.sleep(3)
    for c, z in zip(copies, (-150.0, 150.0)):
        bench.debug(c.name, 15, 150.0, 0.0, z, fmt="<Iifff")
    bench.wait("the Gambler in both games", lambda: all(bench.actor_by_model(c, "M_EX950") for c in copies), 30, copies)


def die_in_form(copies, a, out):
    """Story Luxord (12/0E program 58): the --by player drives (Limit Form in save 45), then his own act makes a card of it while it
    stands near; the card ends by itself. REPRODUCED = the other game crashes, or asks for a stand-in of the form's body."""
    me, other = (copies[1], copies[0]) if a.by == "B" else (copies[0], copies[1])
    host, boss, act = copies[0], "B_EX150", "rc_card_failure"
    if CASE == "gambler":  # the reporters' own spot: the Mansion's Gamblers (02/10), farmed in Master Form
        boss, act = "M_EX950", ""
        t.load_both(copies, a.slot, a.room)
        marks = {c.name: c.mark() for c in copies}
        to_gamblers(copies)
        try:
            bench.wait("his act table", lambda: find(host.since(marks["A"]), "by M_EX950"), 40, copies)
        except bench.Failed:
            pass
        time.sleep(4)
        names = {}
        for l in host.since(marks["A"]):
            if (m := re.search(r"trap_act_table_add\([^,]+, exe\+0x([0-9A-F]+),.* by M_EX950", l)) and m[1] not in names:
                names[m[1]] = peek.read(host.game.h, host.game.base + int(m[1], 16), 40).split(b"\0")[0].decode("ascii", "replace")
        out.append(f"his acts: {list(names.values())}")
        act = "rc_dice_failure"  # his Stop Dice lost: the die, 0x602
        out.append(f"the act used: {act!r}")
    else:
        marks = t.enter_boss(copies, 0x12, 0x0E, 58, boss, out)
    time.sleep(4)

    def near(c, d):
        if lux := bench.actor_by_model(c, boss):
            p = t.actor_pos(c, lux)
            bench.debug(c.name, 15, p[0] + d, p[1], p[2], fmt="<Iifff")

    near(me, 900.0)
    form = 0
    for _ in range(4):
        if form := t.drive_form(me, [a.pick] if a.pick else [4, 1, 2, 3, 5]):
            break
        time.sleep(2)
    out.append(f"{me.name} in form {form}")
    if not form:
        out.append("SETUP FAILURE: no Drive Form")
        return False
    taken = lambda: find(me.since(marks[me.name]), "a capture call on our Sora (object")
    ended = lambda: find(me.since(marks[me.name]), "stand-in: our capture ended")
    t0, put, over, rc = time.time(), 0.0, 0.0, 0
    while time.time() - t0 < 170:  # a die lasts about 31 s
        for c in copies:
            c.lines()
        if any(c.crash or not c.alive() for c in copies) or over and time.time() - over > 6:
            break
        if ended() and not over:
            over = time.time()
        if not taken():
            sheet = read_u(me, read_u(me, me.game.base + 0x2A171C8, 8) + 0x5C0, 8)
            t.write_mem(me, sheet + 0x1B4, struct.pack("<I", read_u(me, sheet + 0x1B8)))  # the form's countdown stays full
            if time.time() - put > 6:
                put = time.time()
                near(me, 110.0)
                near(other, 900.0)
                time.sleep(0.4)
                if CASE == "gambler":  # as a player does it (the user's note): Stop Dice with Triangle beside him, then lose it
                    before = len(find(me.since(marks[me.name]), "command 312"))
                    me.game.pad.run(["tap", "triangle", "wait", "120"] * 14)
                    rc += len(find(me.since(marks[me.name]), "command 312")) > before
                if taken():
                    continue
                if lux := bench.actor_by_model(host, boss):
                    kh2cmd.query(bench.COPIES["A"]["debug"], f"act {lux:x} {act}")
        time.sleep(0.1)
    ol = other.since(marks[other.name])
    asked = [l[:160] for l in ol if "stand-in: the other player is captured as object" in l]
    out += [f"Stop Dice pressed {rc} time(s), card or die {len(taken())}, ended {len(ended())}"] + ["   " + l for l in asked + [x[:170] for x in find(ol, "stand-in: the factory made nothing") + find(ol, "neg files: MISS")]]
    if not taken() or not ended() and not any(c.crash for c in copies):
        out.append("SETUP FAILURE: never a card, or it never ended")
        return False
    die = [l for l in asked if any(f"object {x}:" in l for x in ("0x601", "0x602", "0x603"))]
    bad = any(c.crash or not c.alive() for c in copies) or len(asked) > len(die)
    out += [f"{c.name}: crash {c.crash or '-'} alive {c.alive()}" for c in copies]
    out.append("REPRODUCED" if bad else "not reproduced")
    return not bad


def die_play(copies, a, out):
    """INTERACTIVE, copy B (Roxas) is yours: --case gambler --slot 59 (the Mansion's Gamblers, every form) or --slot 45 (Luxord, Limit Form
    only). Your Drive gauge and MP stay full and a form doesn't run out. The host stands far off; with --by A it takes its form (--pick)
    and plays the Gambler's dice itself every 40 s, so you see it from the other side. Ends when you close a window, or at --seconds."""
    host, you = copies
    gambler = CASE == "gambler"
    boss = "M_EX950" if gambler else "B_EX150"
    if gambler:
        t.load_both(copies, a.slot, a.room)
        marks = {c.name: c.mark() for c in copies}
        to_gamblers(copies)
    else:
        marks = t.enter_boss(copies, 0x12, 0x0E, 58, boss, out)
    time.sleep(4)
    if a.by == "A":
        out.append(f"the host in form {t.drive_form(host, [a.pick or 4])}")
    t0, played, limit = time.time(), 0.0, 900 if a.seconds == 420 else a.seconds
    while time.time() - t0 < limit and all(c.alive() and not c.crash for c in copies):
        for c in copies:
            c.lines()
            try:
                body = read_u(c, c.game.base + 0x2A171C8, 8)
                sheet = read_u(c, body + 0x5C0, 8)
                if sheet and not bench.model_of(c, body).startswith("M_EX950"):  # a die's or card's gauge is its own timer
                    t.write_mem(c, sheet + 0x180, peek.read(c.game.h, sheet + 0x184, 4))  # MP
                    if read_u(c, c.game.base + 0x9ACDD4, 1):  # in a form: its countdown full
                        t.write_mem(c, sheet + 0x1B4, struct.pack("<I", read_u(c, sheet + 0x1B8)))
                    else:
                        t.write_mem(c, sheet + 0x1B0, bytes([100, read_u(c, sheet + 0x1B2, 1)]))
            except OSError:
                pass  # its Sora is being changed
        if a.by == "A" and time.time() - played > 40:
            played = time.time()
            if lux := bench.actor_by_model(host, boss):
                p = t.actor_pos(host, lux)
                bench.debug("A", 15, p[0] + 110.0, p[1], p[2], fmt="<Iifff")
                time.sleep(0.4)
                host.game.pad.run(["tap", "triangle", "wait", "120"] * 14)
                if gambler and (lux := bench.actor_by_model(host, boss)):
                    kh2cmd.query(bench.COPIES["A"]["debug"], f"act {lux:x} rc_dice_failure")
        time.sleep(0.25)
    for c in copies:
        ls = c.since(marks[c.name])
        out.append(f"{c.name}: crash {c.crash or '-'}, turned into a die or card {len(find(ls, 'a capture call on our Sora (object'))} time(s), "
                   f"back {len(find(ls, 'stand-in: our capture ended'))}, form bodies taken for a card "
                   f"{len(find(ls, 'stand-in: the factory made nothing'))}")
    return not any(c.crash for c in copies)


def drive_in_menu(copies, a, out):
    """Both on the save point (save 52): one opens its menu there, the other Drives into Final or Master and Reverts, the menu closes.
    PASS = no crash, and Donald and Goofy once each, in formation places 1 and 2. Before the fix: a crash at exe+0x1B424F as it closes."""
    menu, driver = (copies[1], copies[0]) if a.by == "A" else (copies[0], copies[1])
    t.load_both(copies, a.slot, a.room)
    base = menu.game.base
    slots = lambda: [read_u(menu, base + 0x2A239B0 + 8 * i, 8) for i in (0, 1)]
    is_open = lambda: read_u(menu, base + 0x7435D0, 1) != 0xFF

    def sample(secs, done=lambda: False):
        end = time.time() + secs
        while time.time() < end and not done():
            for c in copies:
                c.lines()
                if c.crash or not c.alive():
                    raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
            time.sleep(0.1)
        return done()

    m, old = menu.mark(), slots()
    menu.game.pad.run(["tap", "triangle", "wait", "2500"])
    if not is_open():  # the host arrives beside the save point: it takes the driver's place on it
        p = driver.game.sora()
        bench.debug(driver.name, 15, p[0] + 250.0, p[1], p[2], fmt="<Iifff")
        time.sleep(1)
        bench.debug(menu.name, 15, p[0], p[1], p[2], fmt="<Iifff")
        time.sleep(1.5)
        menu.game.pad.run(["tap", "triangle", "wait", "2500"])
    out.append(f"{menu.name}: menu open {is_open()}, party slots {[hex(x) for x in old]}")
    if not is_open() or not all(old):
        out.append("SETUP FAILURE: no menu, or not two companions")
        return False
    form = t.drive_form(driver, [5, 4])
    left = sample(8, lambda: len(find(menu.since(m), " leaves: the other player's")) >= 2)
    time.sleep(4)
    t.revert_to_sora(driver)
    back = sample(12, lambda: find(menu.since(m), "Drive Form let places"))
    stood = slots() == old and is_open()
    out.append(f"{driver.name} in form {form}; {menu.name}: told to leave {bool(left)}, bring-back asked {bool(back)}, still in their slots {stood}")
    if not (form and left and back and stood):
        out.append("SETUP FAILURE: not the case")
        return False
    menu.game.pad.run(["tap", "circle", "wait", "1200"] * 2)
    sample(8)
    now = slots()
    places = [read_u(menu, x + 0xE0C, 4) if x else 0 for x in now]
    names = sorted(n for _, n in bench.actors(menu) if n in ("P_EX020", "P_EX030"))
    out += [f"menu closed {not is_open()}, party slots {[hex(x) for x in now]}, places {places}, actors {names}"]
    out += ["   " + l[:150] for l in menu.since(m) if "companion sync: " in l and ("waits" in l or "waited" in l)]
    # not `now != old`: the new pair may get the old one's addresses
    ran = find(menu.since(m), "the bring-back that waited runs now")
    return not is_open() and bool(ran) and places == [1, 2] and names == ["P_EX020", "P_EX030"]


t.SCENARIOS.update({f.__name__: f for f in (wood_score, join_mid_fight, reflect_both, lone_stagger, gift_missed, summon_scene, marl_digits, zexion, chest_large, talk_gone, portal_far, carpet_end, area_run_through, cycle_revive, fade_jump, reflect_inside, story_gifts, sparrow_limit, join_waits, other_version, two_hosts, other_account, ship_own, refused_card, rising_dead, book_out, die_in_form, die_play, drive_in_menu)})
if __name__ == "__main__":
    sys.exit(t.main())
