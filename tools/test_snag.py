"""Snag in the 1000 Heartless: does the robot that holds the Client fire its laser? (TODO 1.572; docs/BENCHES.md)

    py tools/test_snag.py snag_view

The Host stands still in 04/11, its camera turned away from the Client for half of each minute; the Client, 1,200 away, fights and
mashes Triangle (Snag, then Sparkle Ray) for --seconds (150). From outside, 60 times a second, the Host's game: every robot (M_EX770)
in a hold motion (241 to 244), its animation clock and the fields that could stop it, and how far off the Host's view it is.
PASS = at least 3 Sparkle Rays, in each the robot's laser motion (243) got past frame 13, where the laser starts, and no robot was told
to leave (+0x120 & 0x10080000, game.hpp kActorGone) while it held someone.
"""
import math, os, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import peek  # noqa: E402
import test_extra_copy as t  # noqa: E402
import test_issue11 as i11  # noqa: E402
from test_extra_copy import bench, load_both  # noqa: E402

LASER = 13  # frames into motion 243 (F1835)
GONE = 0x10080000


def view(c):
    """(eye, look) of that game's camera (game.hpp kCameraViews)."""
    b = c.game.base
    n = struct.unpack("<i", peek.read(c.game.h, b + 0xAC1838, 4))[0]
    v = peek.read(c.game.h, b + 0xAC1020 + 0x80 * (n if 0 <= n <= 9 else 0) + 0x48, 0x1C)
    return struct.unpack_from("<3f", v, 0), struct.unpack_from("<3f", v, 0x10)


def off(c, p):
    """Degrees between that game's camera and the place p."""
    eye, look = view(c)
    v, w = (look[0] - eye[0], look[2] - eye[2]), (p[0] - eye[0], p[2] - eye[2])
    return abs(math.degrees(math.atan2(v[0] * w[1] - v[1] * w[0], v[0] * w[0] + v[1] * w[1])))


def record(c, rows, stop):
    robots, asked = [], 0.0
    while not stop.is_set():
        now = time.time()
        try:
            if now - asked > 0.1:
                robots, asked = [a for a, m in bench.actors(c) if m.startswith("M_EX770")], now
            for a in robots:
                b = peek.read(c.game.h, a + 0x120, 0x8A0)
                g = lambda at, f: struct.unpack_from(f, b, at - 0x120)[0]
                if g(0x180, "<i") in (241, 242, 243, 244):
                    p = tuple(g(0x670 + 4 * i, "<f") for i in range(3))
                    rows.append((now, a, g(0x180, "<i"), g(0x19C, "<f"), g(0x1A0, "<f"), g(0x2A8, "<f"), g(0x120, "<I"), g(0x124, "<I"),
                                 g(0x18C, "<I"), g(0x9B8, "<I"), g(0x6C8, "<I"), b[0x64C - 0x120:0x65C - 0x120].hex(), round(off(c, p)), p))
        except (OSError, struct.error, TypeError):
            asked = 0.0
        time.sleep(0.012)


def snag_view(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    marks = {c.name: c.mark() for c in copies}
    bench.debug("A", 12, 4, 0x11, 0, 0, 66, 66, 66, 0, fmt="<IiBBBBHHHH")
    bench.wait("both in 04/11", lambda: all(c.room() == (4, 0x11) and c.game.sora() for c in copies), 90, copies)
    time.sleep(8)
    far, home = (1200.0, 0.0, -800.0), tuple(host.game.sora()[:3])
    slot = lambda b: ["hold", b, "35", "wait", "35"]
    fight = [s for b in ("r1", "cross", "cross", "circle", "cross", "cross") for s in slot(b + "+triangle") + slot("triangle") * 3]
    seconds = 150 if a.seconds == 420 else a.seconds
    rows, stop = [], threading.Event()
    rec = threading.Thread(target=record, args=(host, rows, stop))
    rec.start()

    def turn(away):  # the Host's camera: away from the Client's place, or at it
        for _ in range(24):
            d = off(host, far)
            if (d > 130) if away else (d < 40):
                return
            host.game.pad.run(["cam", "1", "0", "180", "wait", "60"])

    t0 = put = time.time()
    try:
        while time.time() - t0 < seconds:
            if time.time() - put >= 10 or put == t0:
                put = time.time()
                bench.debug("B", 15, *far, fmt="<Iifff")
                bench.debug("A", 15, *home, fmt="<Iifff")
            th = threading.Thread(target=client.game.pad.run, args=(fight * 2,))
            th.start()
            turn((time.time() - t0) % 60 < 30)
            th.join()
            i11.alive_or_fail(copies)
    finally:
        stop.set()
        rec.join()
    folder = os.path.join(ROOT, "build", "bench", "snag")
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, f"snag_{time.strftime('%H%M%S')}_{os.getpid()}.txt")
    with open(path, "w", encoding="utf-8") as f:
        f.writelines(repr(r) + "\n" for r in rows)
    out.append(f"{len(rows)} samples kept in {os.path.relpath(path, ROOT)}; the Client's captures {sum('capture' in l and 'M_EX770' in l for l in client.since(marks['B']))}")
    holds, last = [], {}
    for r in rows:  # one robot's laser motion, until it leaves it for half a second
        if r[2] == 243:
            if r[1] not in last or r[0] - last[r[1]][-1][0] > 0.5:
                last[r[1]] = []
                holds.append(last[r[1]])
            last[r[1]].append(r)
    good = 0
    for h in holds:
        top = max(r[3] for r in h)
        gone = sum(bool(r[6] & GONE) for r in h)
        ok = top >= LASER and not gone
        good += ok
        fields = lambda r: f"+120 {r[6]:08X} +124 {r[7]:08X} +18C {r[8]:08X} +9B8 {r[9]:08X} +6C8 {r[10]:08X} speed {r[5]:.2f} stop {r[11]}"
        out.append(f"   {time.strftime('%H:%M:%S', time.localtime(h[0][0]))} robot {h[0][1] & 0xFFFFF:05X}: laser motion {h[-1][0] - h[0][0]:.1f} s, its clock up to {top:.0f} of "
                   f"{h[0][4]:.0f}, {h[0][12]} to {h[-1][12]} degrees off the Host's view{'' if ok else f'  WRONG: told to leave in {gone} of {len(h)} samples'}")
        if not ok or good <= 2:
            out.append(f"      {fields(h[0])}\n      {fields(h[len(h) // 2])}")
    out.append(f"Sparkle Rays seen in the Host's game: {len(holds)}, with a laser {good}")
    if len(holds) < 3:
        raise bench.Failed("SETUP FAILURE: fewer than 3 Sparkle Rays")
    return good == len(holds)


t.SCENARIOS.update({"snag_view": snag_view})
if __name__ == "__main__":
    sys.exit(t.main())
