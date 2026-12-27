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
  wrong_code [FORCED FAILURE CASE] the two JOIN_CODEs differ: never linked, both play on alone, the Host is told.
  no_code  [FORCED FAILURE CASE] the Host has no JOIN_CODE: the link stays off, the Host is told.
  title_fail, title_fail2 [FORCED FAILURE CASE] one of the two title screen hooks fails, as on another game version:
           no LOAD (CO-OP) row, a plain LOAD plays as normal KH2 with co-op off (TODO 7.7).
  no_ini   [FORCED FAILURE CASE] no PEER, as without kh2coop.ini: co-op loads, F3 says why nobody can join.
  no_ini_new [FORCED FAILURE CASE] the same at the title: NEW GAME still opens on Play Style.
  old_ini  [normal run] a kh2coop.ini without PEER next to the game's exe (GitHub issue 8): the mod's own is used, NEW GAME
           opens on Play Style. The version before has co-op off and no such page.
  other_build [FORCED FAILURE CASE] a script asks to join with the right code but another version of the mod: the Host tells
           it its own version (a Client's F3 names the cause then) and lets it in nowhere; with a wrong code, no answer.
  stranger [normal run] a relay between the two games records their packets; then a stranger's address sends them again,
           asks to join with a wrong code, with the right one (the place is taken) and with junk, and the friend's own
           address sends old and changed packets, and too long ones: all refused, the friend stays. Then the friend's
           packets are held back for 16 s: the stranger can't take the place with a wrong code, nor with the held ones,
           which the Host never had; and the friend is back by itself.
  restart  [normal run] the Client's game closes and comes back, then the Host's: linked again both times, and the other game
           notices each restart (the Client's first run is too short for the old guess: TODO 1.471).
  restart_unheard [normal run] the Client's game closes and comes back, but the Host hears nothing of its first 25 s (held back
           by a relay): the Host notices the restart all the same. The version before 1.471 fails both.
  fault    [FORCED FAILURE CASE] one fault 25 times, then another one: both are in the crash log.
--control: the installed DLL is the version before the fix, so the titles say FORCED FAILURE CASE.
B's LISTEN is the one line that differs besides LOCAL_IP: two copies on one PC can't share a port.
Screenshots and verdicts: build/bench/roles/.
"""
import hashlib
import hmac
import os
import re
import select
import shutil
import socket
import struct
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bench  # noqa: E402
import kh2cmd  # noqa: E402
import launch_pair  # noqa: E402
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
    "wrong_code": (("A", "B"), LOCAL + ["B:KH2COOP_LOCAL_IP=127.0.0.1", "B:KH2COOP_JOIN_CODE=another code", "KH2COOP_DIAG_HUD=1"],
                   "[FORCED FAILURE CASE]", "the two join codes differ"),
    "no_code": (("A",), LOCAL + ["KH2COOP_JOIN_CODE=", "KH2COOP_DIAG_HUD=1"], "[FORCED FAILURE CASE]", "the Host has no join code"),
    "title_fail": (("A",), LOCAL + ["KH2COOP_TEST_FAIL_HOOK=title Theater check"], "[FORCED FAILURE CASE]", "the title row's hook fails"),
    "title_fail2": (("A",), LOCAL + ["KH2COOP_TEST_FAIL_HOOK=title menu input"], "[FORCED FAILURE CASE]", "the title menu's hook fails"),
    "no_ini": (("A",), ["KH2COOP_PEER=off", "KH2COOP_DIAG_HUD=1"], "[FORCED FAILURE CASE]", "no usable settings"),
    "no_ini_new": (("A",), ["KH2COOP_PEER=off"], "[FORCED FAILURE CASE]", "no usable settings"),
    "old_ini": (("A",), ["KH2COOP_PEER=", "KH2COOP_LISTEN="], "[normal run]", "an old kh2coop.ini next to the game"),
    "other_build": (("A",), LOCAL + ["KH2COOP_DIAG_HUD=1"], "[FORCED FAILURE CASE]", "a script asks to join with another version"),
    "stranger": (("A", "B"), LOCAL + ["B:KH2COOP_LOCAL_IP=127.0.0.1:27711", "KH2COOP_DIAG_HUD=1"], "[normal run]",
                 "a script plays a stranger who wants the friend's place"),
    "restart": (("A", "B"), LOCAL + ["B:KH2COOP_LOCAL_IP=127.0.0.1"], "[normal run]", "each game closes once and comes back"),
    "restart_unheard": (("A", "B"), LOCAL + ["B:KH2COOP_LOCAL_IP=127.0.0.1:27711"], "[normal run]",
                        "the Client restarts, its first 25 s held back"),
    "fault": (("A",), LOCAL, "[FORCED FAILURE CASE]", "faults made by a test command"),
    "bad_text": (("B",), ["KH2COOP_PEER=local", "KH2COOP_LOCAL_IP=not an address"], "[FORCED FAILURE CASE]", "the Host's IP is no address"),
}


class Relay(threading.Thread):
    """Between the two games, so it stands at the friend's address: passes every packet on and keeps a copy."""

    def __init__(self):
        super().__init__(daemon=True)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("127.0.0.1", 27711))
        self.kept = {27701: [], 27702: []}  # by the port of the game that sent them (A's, B's)
        self.held = []  # the friend's, never passed on
        self.keep = self.up = self.run_ = True

    def run(self):
        while self.run_:
            if not select.select([self.sock], [], [], 0.2)[0]:
                continue
            try:
                data, (_, port) = self.sock.recvfrom(2048)
            except ConnectionResetError:  # a game that isn't listening yet
                continue
            if port not in self.kept:
                continue
            if not self.up:
                if port == 27702:
                    self.held.append(data)
                continue
            if self.keep:
                self.kept[port].append(data)
            self.sock.sendto(data, ("127.0.0.1", 27702 if port == 27701 else 27701))


def hello(code, build, version, echo=bytes(16)):
    """A Client's Hello as link_key.hpp writes it."""
    key = hashlib.pbkdf2_hmac("sha256", code.encode(), b"kh2coop join code", 200000, 32)
    body = struct.pack("<IHIB", 0x2332484B, version, build, 0) + os.urandom(16) + echo
    return body + hmac.new(key, body, "sha256").digest()[:16]


def count(c, text):
    c.lines()
    return sum(text in line for line in c.all)


def last_number(c, before, after):
    c.lines()
    found = (re.search(re.escape(before) + r"(\d+)" + re.escape(after), line) for line in reversed(c.all))
    return next((int(m[1]) for m in found if m), 0)


def stranger(copies, relay, checks):
    a, b = copies
    pad = a.game.pad
    pad.send(ms=15000)  # a normal stretch to record
    relay.keep = False
    host, friend = list(relay.kept[27701]), list(relay.kept[27702])
    hellos = [p for p in friend if p[:4] == b"KH2#"]
    sealed = [p for p in friend if p[:4] != b"KH2#"][-3000:]
    print(f"  recorded: {len(host)} packets of the Host's, {len(friend)} of the friend's ({len(hellos)} hellos)")
    checks.append(("recorded real packets and hellos", len(sealed) > 500 and len(hellos) > 5))
    version, build = struct.unpack_from("<HI", hellos[0], 4)
    late = [last_number(c, ", late ", ",") for c in copies]
    refused = last_number(a, "avatar link: ", " packets refused")
    evil = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    evil.bind(("127.0.0.1", 0))
    evil.setblocking(False)
    to_host, to_friend = ("127.0.0.1", 27701), ("127.0.0.1", 27702)
    right = os.environ.get("KH2COOP_JOIN_CODE", "two copies here")

    def knock():
        for p in hellos[-5:] + [hello("not the code", build, version), hello(right, build, version),
                                struct.pack("<IHI", 0x4132484B, version, build) + bytes(300)]:
            evil.sendto(p, to_host)

    for i, p in enumerate(sealed):  # from the stranger's address, then from the friend's own: again, changed, reflected
        evil.sendto(p, to_host)
        relay.sock.sendto(p, to_host)
        relay.sock.sendto(p[:20] + bytes([p[20] ^ 1]) + p[21:], to_host)
        relay.sock.sendto(host[-1 - i % len(host)], to_host)
        relay.sock.sendto(host[-1 - i % len(host)], to_friend)
        if i % 100 == 0:
            knock()
        if i % 10 == 0:
            evil.sendto(bytes(3000), to_host)
        time.sleep(0.004)
    pad.send(ms=12000)  # past the next 10 s log line
    try:
        answer = evil.recv(2048)
    except (BlockingIOError, ConnectionResetError):
        answer = b""
    checks.append(("the Host answered the stranger nothing", not answer))
    checks.append(("the Host refused every one of them", last_number(a, "avatar link: ", " packets refused") - refused >= 3.9 * len(sealed)))
    checks.append(("none was taken for a late packet", [last_number(c, ", late ", ",") for c in copies] == late))
    checks.append(("the Host says the place is taken", count(a, "tried to join; refused (the friend is connected)") == 1))
    checks.append(("one session in both all along", [count(c, "a new session") for c in copies] == [1, 1]))
    in_order = last_number(b, ", received ", " in order")
    relay.up = False  # the friend goes silent; the stranger asks for its place
    for i in range(32):
        knock()
        for p in relay.held[-60:] + [p for p in relay.held if p[:4] == b"KH2#"][-5:] if i > 22 else []:
            evil.sendto(p, to_host)
        pad.send(ms=500)
    held = sum(p[:4] == b"KH2#" for p in relay.held)
    print(f"  held back: {len(relay.held)} packets of the friend's ({held} hellos)")
    checks.append(("held real packets and hellos back", len(relay.held) > 500 and held > 5))
    checks.append(("16 s of silence: the stranger without the code is refused", count(a, "tried to join; refused (its JOIN_CODE isn't ours)") == 1))
    relay.up = True
    pad.send(ms=25000)
    checks.append(("the friend is back", last_number(b, ", received ", " in order") > in_order and
                   last_number(a, "friend found at 127.0.0.1:", "") == 27711))


def other_build(c, checks):
    version = int(re.search(r"kVersion = (\d+);", open(os.path.join(bench.ROOT, "src", "dll", "avatar_link.cpp"), encoding="utf-8").read())[1])
    right = os.environ.get("KH2COOP_JOIN_CODE", "two copies here")
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    answers = {}
    for code in ("not the code", right):
        s.settimeout(1.0)
        for _ in range(5):
            s.sendto(hello(code, 0x12345678, version), ("127.0.0.1", 27701))
            try:
                answers.setdefault(code, s.recv(2048))
            except (TimeoutError, ConnectionResetError):
                pass
    checks.append(("a wrong code hears nothing", "not the code" not in answers))
    got = answers.get(right, b"")
    checks.append(("the right code hears the Host's own version", got[:4] == b"KH2#" and struct.unpack_from("<I", got, 6)[0] not in (0, 0x12345678)))
    checks.append(("nobody is let in", not count(c, "first packet from peer") and not count(c, "a new session")))


def restart(copies, checks):
    for i, who in ((1, "the Client"), (0, "the Host")):
        other = copies[1 - i]
        sessions = count(other, "a new session")
        bench.close([copies[i]])
        time.sleep(5)
        copies[i] = bench.launch(CASES["restart"][1], names=(copies[i].name,), keep_running=True)[0]
        scene.load_slot(copies[i].game, SLOT)
        checks.append((f"{who} is back: linked again", said(copies[i], "avatar link: first packet from peer", 30) and
                       count(other, "a new session") == sessions + 1))
        checks.append((f"... and {other.name} noticed the restart, once", count(other, "the other game restarted") == 1))
        copies[i].game.pad.send(ms=12000)
        checks.append((f"... and stays: {other.name} refused nothing for long",
                       last_number(other, "avatar link: ", " packets refused") < 500))


def restart_unheard(copies, relay, checks):
    host = copies[0]
    relay.keep = False
    host.game.pad.send(ms=12000)  # a first run long enough for the old guess
    bench.close([copies[1]])
    relay.up = False
    time.sleep(5)
    copies[1] = bench.launch(CASES["restart_unheard"][1], names=("B",), keep_running=True)[0]
    scene.load_slot(copies[1].game, SLOT)
    copies[1].game.pad.send(ms=25000)
    checks.append(("nothing heard of the new run so far", not count(host, "the other game restarted")))
    relay.up = True
    checks.append(("the Client is back: linked again", said(copies[1], "avatar link: first packet from peer", 30)))
    host.game.pad.send(ms=3000)
    host.lines()
    seen = [line for line in host.all if "the other game restarted" in line]
    print("  noticed:", [line[:120] for line in seen])
    checks.append(("the Host noticed the restart, once", len(seen) == 1))


def fault(c, checks):
    answer = kh2cmd.query(bench.COPIES["A"]["debug"], "fault 25", 5)
    checks.append(("the faults were made", answer == ["raised"]))
    c.game.pad.send(ms=2000)
    checks.append(("the repeated one is logged once, then 5 short lines", count(c, "CRASH (first-chance) code 0xC000001D") == 1
                   and count(c, "again at the same place: code 0xC000001D") == 5))
    checks.append(("the other one after it is logged too", count(c, "CRASH (first-chance) code 0xC0000094") == 1))
    c.game.pad.send(ms=10500)
    kh2cmd.query(bench.COPIES["A"]["debug"], "fault 3", 5)
    c.game.pad.send(ms=1000)
    checks.append(("10 s later the same place is logged again, with its count", count(c, "the same place faulted 24 more times") == 1))
    c.crash = None if c.alive() else c.crash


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
    relay = Relay() if case in ("stranger", "restart_unheard") else None
    if relay:
        relay.start()
    old_ini = os.path.join(launch_pair.GAME, "kh2coop.ini") if case == "old_ini" else None
    if old_ini:
        with open(old_ini, "x", encoding="ascii") as fh:  # "x": never over one that is there
            fh.write("[kh2coop]\nPUPPET=1\n")
    try:
        copies = bench.launch(extra, names=names)
    finally:
        if old_ini:
            os.remove(old_ini)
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
        if case.startswith("title_fail"):
            checks.append(("the row is off, co-op stays off", said(c, "LOAD (CO-OP) row OFF: a hook could not be installed; co-op stays off", 5)))
            load_plain(c)
        if case == "plain_new":
            new_game(c, checks, False)
            c.game.pad.send(ms=5000)
        if case in ("plain", "plain_new") or case.startswith("title_fail"):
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
        if case in ("stranger", "restart", "restart_unheard"):
            bench.load_slot_both(copies, SLOT)
            checks.append(("the two games link", linked(copies)))
            restart(copies, checks) if not relay else (stranger if case == "stranger" else restart_unheard)(copies, relay, checks)
        if case == "wrong_code":
            bench.load_slot_both(copies, SLOT)
            checks.append(("the Host is told", said(c, "scene sync: INFO line 14 shown", 40)))
            c.game.pad.send(ms=1500)
            bench.screenshot(c.hwnd, os.path.join(OUT, f"{case}_info.png"))
            c.game.pad.send(ms=20000)
            checks.append(("never linked", not any(count(x, "first packet from peer") + count(x, "a new session") for x in copies)))
            checks.append(("the Host logs why, once", count(c, "refused (its JOIN_CODE isn't ours)") == 1))
        if case == "no_code":
            scene.load_slot(c.game, SLOT)
            checks.append(("the link is off", said(c, "avatar link: OFF: JOIN_CODE in kh2coop.ini is empty", 5)))
            checks.append(("the Host is told", said(c, "scene sync: INFO line 13 shown", 40)))
            c.game.pad.send(ms=1500)
        if case == "no_ini":
            scene.load_slot(c.game, SLOT)
            c.game.pad.send(ms=3000)
            checks.append(("in the room, no role, nobody can join", bool(c.game.sora()) and not roles(c)))
        if case in ("no_ini_new", "old_ini"):
            if old_ini:
                checks.append(("the file next to the game is left out", said(c, "has no usable PEER line: left out", 5)))
            ng.open_new_game(c)
            checks.append(("NEW GAME opens on Play Style", True))
        if case == "other_build":
            scene.load_slot(c.game, SLOT)
            other_build(c, checks)
            checks.append(("the player is told in the INFO bar, once", said(c, "scene sync: INFO line 15 shown", 40)))
            for i in range(4):
                c.game.pad.send(ms=1200)
                bench.screenshot(c.hwnd, os.path.join(OUT, f"{case}_info{i}.png"))
            checks.append(("... and not again", count(c, "scene sync: INFO line 15 shown") == 1))
        if case == "fault":
            scene.load_slot(c.game, SLOT)
            fault(c, checks)
        if case in ("bad_ip", "bad_text"):
            scene.load_slot(c.game, SLOT)
            c.game.pad.send(ms=20000)
            checks.append(("the player is still in the room", bool(c.game.sora())))
            checks.append(("a Client with nobody there", roles(c) == ["FRIEND"]) if case == "bad_ip" else
                          ("the bad address is logged, no role", said(c, "bad peer address", 1) and not roles(c)))
        for x in copies:
            bench.screenshot(x.hwnd, os.path.join(OUT, f"{case}_{x.name}.png"))
            screen_grab(x.hwnd, os.path.join(OUT, f"{case}_{x.name}_f3.png"))
    except (ng.Fail, bench.Failed, SystemExit) as e:
        checks.append((f"stopped: {e}", False))
    finally:
        for x in copies:
            x.lines()
            checks.append((f"{x.name}: no crash", x.alive() and not x.crash))
        bench.close(copies)
        if relay:
            relay.run_ = False
    return checks


def load_plain(c):
    """The highlighted save of the Steam file (read only: the save guard is on)."""
    scene.open_save_list(c.game, coop=False)
    c.game.pad.run(["tap", "cross"])
    scene.wait_for(c.game, lambda: c.game.room()[:2] not in ((0x01, 0x01), (0xFF, 0xFF)) and c.game.sora(), 90, "the save")
    c.game.pad.send(ms=5000)


def screen_grab(hwnd, path):
    """The window as the desktop shows it: the F3 panel is a window of its own over the game's, there only while that is in front."""
    import ctypes
    from ctypes import wintypes
    from PIL import ImageGrab
    import tkinter
    user32 = ctypes.windll.user32
    ours = tkinter.Tk()  # Windows lets only the program in front hand the front over: a new window of ours gets it first
    ours.geometry("120x60+0+0")
    ours.update()
    user32.SetForegroundWindow(hwnd)
    ours.destroy()
    time.sleep(1)
    r, at = wintypes.RECT(), wintypes.POINT(0, 0)
    user32.GetClientRect(hwnd, ctypes.byref(r))
    user32.ClientToScreen(hwnd, ctypes.byref(at))
    if user32.GetForegroundWindow() == hwnd:  # never a picture of something else on the desktop
        ImageGrab.grab((at.x, at.y, at.x + r.right, at.y + r.bottom), all_screens=True).save(path)
    else:
        print(f"  (no F3 picture: the window didn't come to the front)", flush=True)


def main():
    control = "--control" in sys.argv
    cases = [x for x in sys.argv[1:] if x != "--control"]
    if not cases or any(k not in CASES for k in cases):
        raise SystemExit(__doc__)
    if control:
        for k in cases:
            CASES[k] = (*CASES[k][:2], "[FORCED FAILURE CASE: the version before the fix]", CASES[k][3])
    os.makedirs(OUT, exist_ok=True)
    verdicts = []
    for case in cases:
        print(f"== {CASES[case][2]} {case}")
        checks = run(case)
        for name, ok in checks:
            print(f"  {'ok  ' if ok else 'FAIL'} {name}")
        verdicts.append(f"{case}: {'PASS' if all(ok for _, ok in checks) else 'FAIL'}")
    print("\n".join(verdicts))
    sys.exit(any(": FAIL" in v for v in verdicts))


if __name__ == "__main__":
    main()
