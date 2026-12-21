"""Who hosts is picked in game (TODO 7.6): one settings file for both players, checked with one or two bench copies.

Usage: py tools/test_roles.py <case> [<case> ...]
  load     [normal run] the same settings in both copies (PEER=local, no ROLE, no LISTEN in A), only B has the Host's
           IP: through LOAD (CO-OP) A is the Host, B the Client, they link; both return to the title and load again:
           the same roles, picked only once.
  new_game [normal run] the same settings through NEW GAME with Play Style Co-op in both.
  plain    [normal run] LOAD (the Steam save, read only): no role is ever picked, co-op stays off.
  plain_new [normal run] the same for NEW GAME with Single Player.
  join     [normal run] over Steam, a made-up Join Game on the title (nothing is sent): LOAD (CO-OP) makes a Client.
  join_host [normal run] the made-up Join Game comes once this copy already hosts: refused, with the INFO bar's line.
  bad_ip   [FORCED FAILURE CASE] a Host IP where nobody answers: the Client plays on alone, no crash.
  bad_text [FORCED FAILURE CASE] a Host IP that isn't an address: no link, no crash.
B's LISTEN is the one line that differs besides LOCAL_IP: two copies on one PC can't share a port.
Screenshots and verdicts: build/bench/roles/.
"""
import os
import shutil
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bench  # noqa: E402
import scene  # noqa: E402
import test_new_game as ng  # noqa: E402

OUT = os.path.join(bench.ROOT, "build", "bench", "roles")
LOCAL = ["KH2COOP_PEER=local", "A:KH2COOP_LISTEN=", "A:KH2COOP_LOCAL_IP="]
STEAM = ["KH2COOP_PEER=steam"]
SLOT = 57  # a room with no enemies
CASES = {
    "load": (("A", "B"), LOCAL + ["B:KH2COOP_LOCAL_IP=127.0.0.1"], "[normal run]", "one settings file, B has the Host's IP"),
    "new_game": (("A", "B"), LOCAL + ["B:KH2COOP_LOCAL_IP=127.0.0.1"], "[normal run]", "one settings file, B has the Host's IP"),
    "plain": (("A",), LOCAL, "[normal run]", ""),
    "plain_new": (("A",), LOCAL, "[normal run]", ""),
    "join": (("A",), STEAM + ["KH2COOP_TEST_JOIN=1"], "[normal run]", "a made-up Join Game on the title"),
    "join_host": (("A",), STEAM + ["KH2COOP_TEST_JOIN=2"], "[normal run]", "a made-up Join Game while hosting"),
    "bad_ip": (("B",), ["KH2COOP_PEER=local", "KH2COOP_LOCAL_IP=127.0.0.9"], "[FORCED FAILURE CASE]", "nobody at the Host's IP"),
    "bad_text": (("B",), ["KH2COOP_PEER=local", "KH2COOP_LOCAL_IP=not an address"], "[FORCED FAILURE CASE]", "the Host's IP is no address"),
}


def roles(c):
    c.lines()
    return [line.rsplit("role ", 1)[1].split()[0] for line in c.all if "avatar link: role HOST" in line
            or "avatar link: role FRIEND" in line]


def said(c, text, timeout=15):
    return ng.wait_log(c, 0, text, timeout)


def linked(copies):
    return all(said(c, "avatar link: first packet from peer", 20) for c in copies)


def new_game(c, checks, coop):
    mark = c.mark()
    ng.open_new_game(c)
    own = []
    ng.to_summary(c, "roles_" + c.name, own, mark, coop, 1, 0)
    ng.yes(c, own, mark, coop)
    checks += [(f"{c.name}: {name}", ok) for name, ok in own]


def run(case):
    names, extra, kind, setting = CASES[case]
    if case == "new_game":
        for n in names:
            folder = os.path.join(bench.ROOT, "build", "test_coop_saves", f"roles_{n}")
            shutil.rmtree(folder, ignore_errors=True)
            os.makedirs(folder)
            extra = extra + [f"{n}:KH2COOP_COOP_SAVE_DIR={folder}"]
    checks = []
    copies = bench.launch(extra, names=names)
    try:
        for c in copies:
            bench.set_title(c.hwnd, f"{kind} who hosts: {case} ({c.name})" + (f" [TEST SETTING: {setting}]" if setting else ""))
        c = copies[0]
        checks.append(("no role before co-op starts", not any(roles(x) for x in copies)))
        if case in ("load", "new_game"):
            if case == "load":
                bench.load_slot_both(copies, SLOT)
            else:
                for x in copies:
                    new_game(x, checks, True)
            c.game.pad.send(ms=3000)
            print("  roles:", [roles(x) for x in copies])
            checks.append(("A is the Host, B the Client", [roles(x) for x in copies] == [["HOST"], ["FRIEND"]]))
            checks.append(("the two games link", linked(copies)))
            for x in copies:  # a part whose check of the game's code failed turns itself off with one of these lines
                off = [line for line in x.since(0) if "different game build?" in line or "NOT shared" in line]
                checks.append((f"{x.name}: every part is on {off[:2] or ''}", not off))
        if case == "load":
            for x in copies:
                bench.to_title(x.name)
            c.game.pad.send(ms=8000)
            marks = [x.mark() for x in copies]
            bench.load_slot_both(copies, SLOT)
            c.game.pad.send(ms=5000)
            checks.append(("the same roles after the title, not picked again",
                           [roles(x) for x in copies] == [["HOST"], ["FRIEND"]]))
            checks.append(("both loaded again", all(ng.wait_log(x, m, "save picked through LOAD (CO-OP)", 3)
                                                    for x, m in zip(copies, marks))))
        if case == "plain":
            load_plain(c)
            checks.append(("the save came through LOAD", any(x.endswith("save picked through LOAD") for x in c.since(0))))
        if case == "plain_new":
            new_game(c, checks, False)
            c.game.pad.send(ms=5000)
        if case in ("plain", "plain_new"):
            checks.append(("no role, co-op off", not roles(c) and not any("co-op: ON" in x for x in c.all)))
        if case == "join":
            checks.append(("the made-up Join Game was taken", said(c, "a Join Game made up here", 30)))
            scene.load_slot(c.game, SLOT)
            checks.append(("this copy is the Client", roles(c) == ["FRIEND"]))
        if case == "join_host":
            scene.load_slot(c.game, SLOT)
            checks.append(("this copy is the Host", roles(c) == ["HOST"]))
            checks.append(("the made-up Join Game was refused",
                           said(c, "ignored: this PC is the host until the game is restarted", 30)))
            for i in range(6):
                bench.screenshot(c.hwnd, os.path.join(OUT, f"{case}_info{i}.png"))
                c.game.pad.send(ms=1000)
            checks.append(("still the Host", roles(c) == ["HOST"]))
        if case in ("bad_ip", "bad_text"):
            scene.load_slot(c.game, SLOT)
            c.game.pad.send(ms=20000)
            checks.append(("the player is still in the room", bool(c.game.sora())))
            checks.append(("a Client with nobody there", roles(c) == ["FRIEND"]) if case == "bad_ip" else
                          ("the bad address is logged, no role", said(c, "bad peer address", 1) and not roles(c)))
        for x in copies:
            bench.screenshot(x.hwnd, os.path.join(OUT, f"{case}_{x.name}.png"))
    except (ng.Fail, bench.Failed, SystemExit) as e:
        checks.append((f"stopped: {e}", False))
    finally:
        for x in copies:
            x.lines()
            checks.append((f"{x.name}: no crash", x.alive() and not x.crash))
        bench.close(copies)
    return checks


def load_plain(c):
    """The highlighted save of the Steam file (read only: the save guard is on)."""
    scene.open_save_list(c.game, coop=False)
    c.game.pad.run(["tap", "cross"])
    scene.wait_for(c.game, lambda: c.game.room()[:2] not in ((0x01, 0x01), (0xFF, 0xFF)) and c.game.sora(), 90, "the save")
    c.game.pad.send(ms=5000)


def main():
    cases = sys.argv[1:] or list(CASES)
    if any(k not in CASES for k in cases):
        raise SystemExit(__doc__)
    os.makedirs(OUT, exist_ok=True)
    verdicts = []
    for case in cases:
        print(f"== {CASES[case][2]} {case}")
        checks = run(case)
        for name, ok in checks:
            print(f"  {'ok  ' if ok else 'FAIL'} {name}")
        verdicts.append(f"{case}: {'PASS' if all(ok for _, ok in checks) else 'FAIL'}")
    print("\n".join(verdicts))


if __name__ == "__main__":
    main()
