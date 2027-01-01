"""Donald and Goofy away in both games, and something in between (TODO 1.537, 1.538; docs/BENCHES.md).

    py tools/test_form_load.py form_load --by A --slot 52

--by drives into Master, Final or Valor Form (someone leaves in both games), then the same room loads again.
The form byte is cleared in the middle of the load, as the game does after a story fight (your log of
2026-11-30: the room byte had changed 0.1 s before). PASS = 8 s into the room both games have the companions they had before the form.

    py tools/test_form_load.py summon_menu --slot 59 [--pick 2] [--env KH2COOP_ENEMY_GOD=1]

summon_menu: the Host summons away from the save point, the Client opens the Save menu, the Host's Dismiss, and the Client stays in its
menu for 20 s more. PASS = no crash or freeze, and both games have Donald and Goofy again.

    py tools/test_form_load.py summon_swap --slot 59 [--pick 2] --env KH2COOP_NET_SIM=240,0,0,256

summon_swap: Agrabah (three companions). The Client stands on a summon in its list; the Host benches somebody, and the moment its party
has changed the Client presses: the change arrives while the summon waits for the Host's answer (at most 0.5 s). PASS = that order was
really met, no crash or freeze, and after a Dismiss both games have the same party.
"""
import os, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_extra_copy as t  # noqa: E402
import test_issue11 as i11  # noqa: E402
from test_extra_copy import bench, find, load_both, read_u, write_mem  # noqa: E402

FORM, FIELD = 0x9ACDD4, 0x9BA8D0  # game::kFormByte, game::kInField


def form_load(copies, a, out):
    host = copies[0]
    doer = copies[1] if a.by == "B" else host
    load_both(copies, a.slot, a.room)
    time.sleep(4)
    room, was = host.room(), [t.party_now(c) for c in copies]
    form = t.drive_form(doer, (4, 5, 1))
    time.sleep(5)
    gone = [t.party_now(c) for c in copies]
    out.append(f"companions before {was}; {doer.name}'s form {form}, during it {gone}")
    if not form or gone[0] == was[0] or gone[1] == was[1]:
        raise bench.Failed("SETUP FAILURE: nobody left for the form")
    marks = {c.name: c.mark() for c in copies}
    bench.warp(*room)
    bench.wait("the load", lambda: not read_u(doer, doer.game.base + FIELD, 1), 20, copies)
    time.sleep(0.2)
    kept = read_u(doer, doer.game.base + FORM, 1)
    write_mem(doer, doer.game.base + FORM, b"\0")
    bench.wait("both in the room again", lambda: all(c.room() == room and read_u(c, c.game.base + FIELD, 1) for c in copies), 60, copies)
    time.sleep(8)
    i11.alive_or_fail(copies)
    now = [t.party_now(c) for c in copies]
    out.append(f"the form byte in the load {kept}, in the room {[read_u(c, c.game.base + FORM, 1) for c in copies]}; companions now {now}")
    for c in copies:
        out += [f"   {c.name} {l[:170]}" for l in find(c.since(marks[c.name]), "companion sync:") if "status" not in l][:6]
    return now == was


def summon_menu(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    time.sleep(3)
    menu = lambda c: read_u(c, c.game.base + 0x7435D0, 1)  # game::kOpenMenu, 0xFF = none
    was = [t.party_now(c) for c in copies]
    host.game.pad.run(["stick", "0", "1", "1800", "wait", "800"])
    m = client.mark()
    host.game.pad.run(t.PAGE2 + ["tap", "up", "wait", "500", "tap", "up", "wait", "500", "tap", "cross", "wait", "1500"] +
                      ["tap", "down", "wait", "300"] * a.pick + ["tap", "cross", "wait", "300"])
    bench.wait("the Host's summon", lambda: t.summon_view(host)[0] == 2, 40, copies)
    bench.wait("it in the Client's game", lambda: bool(find(client.since(m), "summon sync: built")), 20, copies)
    time.sleep(3)
    client.game.pad.run(["tap", "triangle", "wait", "2500"])
    if menu(client) == 0xFF:
        raise bench.Failed("SETUP FAILURE: the Client's Save menu didn't open")
    out.append(f"the Client's menu 0x{menu(client):02X}, the Host's 0x{menu(host):02X}, the summon {t.summon_view(host)[2]}")
    host.game.pad.run(["tap", "down", "wait", "500", "tap", "cross", "wait", "500"])  # Dismiss, as in summon()
    end = time.time() + 20
    while time.time() < end:
        i11.alive_or_fail(copies)
        time.sleep(0.5)
    out.append(f"20 s later: menu 0x{menu(client):02X}, the Host's summon state {t.summon_view(host)[0]}, the Client's slots {t.summon_view(client)[2:]}")
    if menu(client) == 0xFF:
        raise bench.Failed("SETUP FAILURE: the Client's menu closed by itself")
    for _ in range(4):
        if menu(client) != 0xFF:
            client.game.pad.run(["tap", "circle", "wait", "1200"])
    time.sleep(12)
    i11.alive_or_fail(copies)
    now = [t.party_now(c) for c in copies]
    out.append(f"companions before {was}, now {now}; menu 0x{menu(client):02X}; the Client's slots {t.summon_view(client)[2:]}")
    out += [f"   B {l[:170]}" for l in client.since(m) if "companion sync:" in l and "status" not in l or "leave began" in l][-10:]
    x = [client.game.sora()[0]]
    client.game.pad.run(["stick", "1", "0", "1000", "wait", "200"])
    x.append(client.game.sora()[0])
    out.append(f"the Client's Sora still walks: {x}")  # it wouldn't in a freeze
    i11.alive_or_fail(copies)
    return now == was and x[0] != x[1]


def summon_swap(copies, a, out):
    host, client = copies
    load_both(copies, a.slot, a.room)
    bench.debug("A", 12, 7, 0, 0, 0, 0, 0, 0, 0, fmt="<IiBBBBHHHH")  # the street, nobody to fight
    bench.wait("both in 07/00", lambda: all(c.room() == (7, 0) and c.game.sora() for c in copies), 90, copies)
    time.sleep(8)
    was = [t.party_state(c) for c in copies]
    out.append(f"before: {was}")
    if was[0] != was[1] or was[0][0][3] not in (1, 2, 3):
        raise bench.Failed("SETUP FAILURE: nobody on the bench here, or two different parties")
    m = client.mark()
    client.game.pad.run(t.PAGE2 + ["tap", "up", "wait", "500", "tap", "up", "wait", "500", "tap", "cross", "wait", "1500"] +
                        ["tap", "down", "wait", "300"] * a.pick)
    host.game.pad.run(t.PAGE2 + ["tap", "up", "wait", "500"] + ["tap", "cross", "wait", "900"] * 3 + ["tap", "cross"])
    end = time.time() + 10
    while t.party_state(host)[0] == was[0][0]:
        if time.time() > end:
            raise bench.Failed("SETUP FAILURE: the Host's party never changed")
    client.game.pad.run(["tap", "cross", "wait", "100"])
    time.sleep(20)
    i11.alive_or_fail(copies)
    told = [l for l in client.since(m) if "carried out" in l or "party swap:" in l or "sends our party away" in l]
    out += [f"   B {l[:170]}" for l in told[:8]]
    state = t.summon_view(client)[0]
    out.append(f"20 s later: the Client's summon state {state}, its slots {t.summon_view(client)[2:]}, parties {[t.party_state(c) for c in copies]}")
    if state != 2 or not any("carried out" in l for l in told):
        raise bench.Failed("SETUP FAILURE: the Client's summon didn't come out")
    client.game.pad.run(["tap", "down", "wait", "500", "tap", "cross", "wait", "500"])  # Dismiss
    time.sleep(20)
    i11.alive_or_fail(copies)
    now = [t.party_state(c) for c in copies]
    out.append(f"after the Dismiss: {now}")
    return now[0] == now[1] and now[0] != was[0] and "-" not in now[0][1]


t.SCENARIOS.update({"form_load": form_load, "summon_menu": summon_menu, "summon_swap": summon_swap})
if __name__ == "__main__":
    sys.exit(t.main())
