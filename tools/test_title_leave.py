"""The Host leaves for the title while the Client plays on (docs/BENCHES.md).

    py tools/test_title_leave.py title_staff --slot 52 [--env KH2COOP_GEAR_SHARE=0]      TODO 1.568, 5.66

title_staff: Donald gets a staff that isn't the first one, a room loads so that both hold it, then the Host goes to the title: there its
records hold the new game's staff. PASS = no crash, the Client's room doesn't load again, its Donald keeps his staff, and the Host's
save, loaded again, brings both back to one room with the same weapons. Printed too: the Host's title bytes over time.
--what reload: the Host leaves from its save's own room, so that the load after the title is of the room both had last.

    py tools/test_title_leave.py staff_mid_load --slot 52 --env KH2COOP_GEAR_SHARE=0     TODO 1.568
    py tools/test_title_leave.py staff_back --slot 52                                    TODO 1.568

staff_mid_load: the Host's Donald gets another staff while the room loads. staff_back: he gets it in the room (no menu open), then the
Client's Drive Form sends him away and he comes back. PASS = no crash, Donald and Goofy armed in both games.
(The staff is written to memory: the Host's own game has no file for it either, so it may crash as the Client's does.)
"""
import os, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import scene  # noqa: E402
import test_extra_copy as t  # noqa: E402
import test_i12_limits as i12  # noqa: E402
import test_issue11 as i11  # noqa: E402
from test_issue11b import sampler  # noqa: E402
from test_extra_copy import bench, find, load_both, read_u, write_mem  # noqa: E402

DONALD, GOOFY = t.RECORDS + 0x114, t.RECORDS + 0x228
TITLE, FIELD = (0xABAC58, 0xABAC59), 0x9BA8D0  # L2658; game::kInField

def held(c):
    """The weapon models of the two companions in c's game."""
    got = []
    for i in range(2):
        m = read_u(c, c.game.base + t.FRIEND_SLOTS + 8 * i, 8)
        w = read_u(c, m + 0xD60, 8) if m else 0
        got.append(bench.model_of(c, w) if w else "-")
    return got


def title_staff(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    first = read_u(host, host.game.base + DONALD, 2)
    staff = 148 if first != 148 else 154
    write_mem(host, host.game.base + DONALD, struct.pack("<H", staff))
    if "KH2COOP_GEAR_SHARE=0" in str(a.env):  # then only the companions' status brings it, a moment later
        time.sleep(1)
    if a.what != "reload":
        bench.warp(4, 9)
        bench.wait("both in 04/09", lambda: all(c.room() == (4, 9) and c.game.sora() for c in copies), 60, copies)
        time.sleep(8)
    was = held(client)
    if held(host) != was or "-" in was:
        out.append(f"WRONG: the companions' weapons aren't the same in both games: {held(host)} / {was}")
        return False
    out.append(f"Donald's staff: {first} in the save, {staff} set; held in both games: {was}")
    marks, t0, rows, gone, stop = {c.name: c.mark() for c in copies}, time.time(), [], 0.0, threading.Event()
    byte = lambda c, x: read_u(c, c.game.base + x, 1)
    sampler(stop, lambda: (time.time() - t0, tuple(byte(host, x) for x in TITLE) + tuple(byte(c, FIELD) for c in copies)), rows)
    bench.to_title("A")
    while time.time() - t0 < 15:
        i11.alive_or_fail(copies)
        time.sleep(0.2)
    title = read_u(host, host.game.base + DONALD, 2)
    changes = [r for i, (_, r) in enumerate(rows) if not i or r[1] != rows[i - 1][1][1]]
    for i, (sec, r) in enumerate(changes):
        if not r[-1]:
            gone += (changes[i + 1][0] if i + 1 < len(changes) else time.time() - t0) - sec
    kept = held(client)
    out.append(f"the Client was out of its room for {gone:.1f} s; its companions hold {kept}; the title's staff is {title}")
    out += ["   " + l[:190] for l in find(client.since(marks["B"]), "'s weapon ")[:4] + find(client.since(marks["B"]), "MISS:")[:2]]
    if title == staff and a.what != "reload":
        raise bench.Failed("SETUP FAILURE: the title has the same staff: nothing is tested")
    back = {c.name: c.mark() for c in copies}
    scene.load_slot(host.game, a.slot)
    bench.wait("both in one room again", lambda: host.room() == client.room() == a.room and all(c.game.sora() for c in copies), 90, copies)
    time.sleep(8)
    i11.alive_or_fail(copies)
    out.append(f"the Host's save loaded again: both in {host.room()}, weapons {held(host)} / {held(client)}")
    out += ["   " + l[:190] for l in find(host.since(back["A"]), "load barrier:")[:4]]
    stop.set()
    out.append("since the Host left: seconds, " + ", ".join(f"exe+0x{x:X}" for x in TITLE) + ", in a room: Host, Client")
    seen = [r for i, (_, r) in enumerate(rows) if not i or r[1] != rows[i - 1][1][1]]
    out += [f"   {sec:6.2f}  {r}" for sec, r in seen]
    ok = {"the Client's room stayed as the Host left": gone < 0.5, "its Donald kept his staff": kept == was,
          "the same weapons in both once the Host is back": held(host) == held(client),
          "the Host's return is a load for both": bool(find(client.since(back["B"]), "GO from the host"))}
    out += [f"{'ok  ' if v else 'WRONG'} {k}" for k, v in ok.items()]
    return all(ok.values())


def new_staff(host):
    first = read_u(host, host.game.base + DONALD, 2)
    staff = 148 if first != 148 else 154
    write_mem(host, host.game.base + DONALD, struct.pack("<H", staff))
    return first, staff


def armed(copies, was, out):
    i11.alive_or_fail(copies)
    now = [held(c) for c in copies]
    out.append(f"weapons before {was}, after {now}")
    return all("-" not in h for h in was + now)


def staff_mid_load(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    time.sleep(3)
    was, m = [held(c) for c in copies], client.mark()
    bench.warp(4, 9)
    bench.wait("the Client's load", lambda: not read_u(client, client.game.base + FIELD, 1), 20, copies)
    time.sleep(0.3)
    out.append(f"Donald's staff in the middle of the load: {new_staff(host)}, the Client still loading: "
               f"{not read_u(client, client.game.base + FIELD, 1)}")
    bench.wait("both in 04/09", lambda: all(c.room() == (4, 9) and c.game.sora() for c in copies), 60, copies)
    time.sleep(6)
    out += ["   " + l[:190] for l in find(client.since(m), "'s weapon ")[:4]]
    return armed(copies, was, out)


def staff_back(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    time.sleep(4)
    was = [held(c) for c in copies]
    out.append(f"Donald's staff in the room: {new_staff(host)}")
    time.sleep(4)
    form = t.drive_form(client, (4, 5, 2))  # Master, Final, Wisdom: Donald goes in all three
    time.sleep(5)
    gone = [t.party_now(c)[0] for c in copies]
    out.append(f"the Client's form {form}; Donald there during it: {gone}")
    if not form or any(gone):
        raise bench.Failed("SETUP FAILURE: Donald never left")
    t.revert_to_sora(client)
    bench.wait("Donald back in both", lambda: all(all(t.party_now(c)) for c in copies), 30, copies)
    time.sleep(4)
    return armed(copies, was, out)


t.SCENARIOS.update({"title_staff": title_staff, "staff_mid_load": staff_mid_load, "staff_back": staff_back})
if __name__ == "__main__":
    sys.exit(t.main())
