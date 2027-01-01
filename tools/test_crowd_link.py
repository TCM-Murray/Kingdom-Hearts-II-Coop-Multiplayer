"""The 1000 Heartless on a link with Steam's limit of 256 KB a second (TODO 1.569, F1833; docs/BENCHES.md).

    py tools/test_crowd_link.py crowd_link --slot 97 --seconds 60 --env KH2COOP_NET_SIM=40,10,0,256 --env KH2COOP_TEST_ONE_HIT=1      (your two PCs' link: 80 ms there and back)

Both fight in 04/11 (programs 66), RCs too, every hit kills, nobody can go down: a calmer fight stays under the limit. --stand: nobody
moves (your find, 2026-12-31: the lag comes then too, after a while). Read from both logs every 10 s: the upload's busiest second, the round trip, what
the simulated Steam dropped; from the Host's actor list: the Heartless out. PASS = with a full crowd out the round trip never stays at
400 ms or more, and the kill counts agree at the end.
"""
import os, re, statistics, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_extra_copy as t  # noqa: E402
import test_issue11 as i11  # noqa: E402
from test_extra_copy import bench, find, load_both, read_u  # noqa: E402

LINK = re.compile(r"upload at most (\d+) B/s")
TRIP = re.compile(r"avatar link: reliable: .*given up (\d+),.*round trip (\d+) ms")


SLOT = lambda b: ["hold", b, "35", "wait", "35"]
FIGHT = [x for b in ("r1", "cross", "cross", "circle", "cross", "cross") for x in SLOT(b + "+triangle") + SLOT("triangle") * 3]  # as `apart`'s


def crowd_link(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    bench.debug("A", 12, 4, 0x11, 0, 0, 66, 66, 66, 0, fmt="<IiBBBBHHHH")
    bench.wait("both in 04/11", lambda: all(c.room() == (4, 0x11) for c in copies), 90, copies)
    time.sleep(8)
    marks, foes = {c.name: c.mark() for c in copies}, []
    end = time.time() + min(a.seconds, 240)
    while time.time() < end:
        i11.alive_or_fail(copies)
        if a.stand:
            time.sleep(1)
        else:
            bench.both(lambda c: c.game.pad.run(FIGHT), copies)
        if read_u(host, host.game.base + t.CROWD_KILLS) >= 990:
            break  # the fight is over: a quiet link from here on proves nothing
        foes.append(sum(n.startswith("M_") for _, n in bench.actors(host)))
    time.sleep(1)
    kills = [read_u(c, c.game.base + t.CROWD_KILLS) for c in copies]
    ok = {"a crowd to send: 50 or more Heartless at its fullest, 25 or more most of the time": max(foes) >= 50 and statistics.median(foes) >= 25}
    out.append(f"Heartless out: median {statistics.median(foes):.0f}, most {max(foes)}; kills {kills}")
    for c in copies:
        new = c.since(marks[c.name])
        up = [int(m[1]) // 1000 for l in new if (m := LINK.search(l))]
        trip = [(int(m[2]), int(m[1])) for l in new if (m := TRIP.search(l))]
        full = [l for l in new if "waiting there)" in l]
        out.append(f"{c.name}: upload {up} KB/s; round trip {[x[0] for x in trip]} ms; given up {trip[-1][1] - trip[0][1] if trip else '-'}")
        out += ["   " + l[13:230] for l in full[-1:]]
        out += ["   " + l[:8] + l[l.index("10 s:") + 5:200] for l in new if "upload by kind" in l] * (c is host)
        ms = [x[0] for x in trip]  # one slow answer is a stutter of this PC; two in a row, 10 s apart, a queue
        ok[f"{c.name}: no lag: the round trip never 400 ms or more twice in a row"] = len(ms) >= 3 and not any(min(p) >= 400 for p in zip(ms, ms[1:]))
    ok["the kill counts agree"] = abs(kills[0] - kills[1]) <= 3  # a kill or two is on its way
    out += [f"{'ok  ' if v else 'WRONG'} {k}" for k, v in ok.items()]
    return all(ok.values())


t.SCENARIOS.update({"crowd_link": crowd_link})
if __name__ == "__main__":
    sys.exit(t.main())
