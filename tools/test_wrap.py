"""Two wrappers: they play a bench that exists already (test_extra_copy, test_issue11, test_issue11b, test_abilities) with something added.

    py tools/test_wrap.py silence --cue NAME [--quiet 2.6] [--broken] <scenario> [the scenario's own options]
    py tools/test_wrap.py silence --cue "B:a line of that log" [--nth 2] [--after 0.3] <scenario> [its options]
    py tools/test_wrap.py again <scenario> [its options]
    py tools/test_wrap.py check          (the wrapper's own rules on made-up lines; starts no game)

silence: the connection says nothing both ways for 2.6 s (short of 'Connection lost', which comes at 3 s) just as one player does
something the other must hear of. Both games play on. PASS = the bench passes as always, the thing was said inside the silence,
the other game heard it afterwards, no 'Connection lost', no crash. The thing never came, or not inside the silence = SETUP FAILURE.
With a cue of your own only the bench, 'Connection lost' and a crash count: read in the logs that something was said in the silence.
--after moves the silence (seconds after the cue's line), a ready cue's too.
--quiet 12 is past 'Connection lost': only for benches that press nothing then, the screen takes the buttons.
--broken [FORCED FAILURE CASE]: the connection never comes back: FAIL, 'Connection lost' and 'never heard'.
The ready cues, each with the bench it belongs to:
    page    morale_window                             the Host closes the tutorial's page first and waits for the Client
    letgo   cerberus --slot 14                        Cerberus lets the Client go
    retry   cup_retry                                 the Client picks Retry after a Game Over in a cup round
    chest   chest_pose --together --friend-slot 4     both open a chest at once
    gear    gear_share                                the Client changes Donald's accessory
The gear cue has its own verdict and ends there: the Host frees Donald when it hears nothing of him for 3 s, which undoes the change
the bench's later steps expect. PASS = both games agree on Donald's gear again and no piece is gone over both bags; the result says
whether the change was kept or undone. A piece more than before is allowed (gear_share.cpp: a resync can leave one twice).

again: the bench's fight is lost once first. The bench goes to its fight as always; both players are knocked out there, the Host
picks Continue, and the bench then plays the second try. PASS = the bench passes on it; nothing the first try wrote in the logs
counts. Continue may go back to the save's room and not to a fight a bench warped to (F928): the wrapper then goes in again. The players can lose HP here (KH2COOP_GOD=0; their HP is kept full in the second try) and Mickey never comes.
It fits a bench whose FIRST warp goes to the fight and whose Game Over offers Continue: by reading, hydra, cerberus, vexen_freeze,
timer_freeze, medallion, reaper_magic, barrels, marluxia, storm_rider --what rc, facedown, jafar_rc, rc_lords, and the
ones that go to Final Xemnas (xemnas, xend). It doesn't fit: cups, songs and minigames (Retry / Quit), Luxord's benches that pass
through 12/12 first (luxord_cards, luxord_mirror, card_place), the benches about being knocked out, and those that never warp.
"""
import argparse, json, os, re, struct, sys, threading, time
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_extra_copy as t  # noqa: E402
import test_issue11, test_issue11b, test_abilities  # noqa: E401, E402, F401  (each adds its scenarios to t.SCENARIOS)
from test_extra_copy import bench, find, peek, read_u  # noqa: E402

QUIET, OVER = "debug command: nothing sent for", "debug command: the silence is over"
LOST = "link watch: connection lost"
LOST_AT = 3.0  # seconds of silence (link_watch.cpp kLostMs)
IN_FIELD = 0x9BA8D0  # 0 while a room loads (F53)

# The cue: (copy, line, which one, seconds after it); then who says the thing and its line, and the line of the game that hears it.
# A message leaves in the same frame as its line, so the cue is always an earlier line; the seconds are from kept logs.
READY = {
    "page": (("A", r"waits for the game's own Capacity: a tutorial window is open here", 1, 5.2),  # said 6.1 to 6.5 s after it
             "A", r"tutorial window: our player pressed; waiting for the other player",
             r"tutorial window: our player pressed; it closes: both players pressed"),
    "letgo": (("A", r"B_HE020's place for the copy .* sent to the friend \(3 so far\)", 1, 1.3),  # 1.8 s
              "A", r"grab sync: the copy is free again .*'let go' sent to the friend",
              r"grab sync: ran the host's let go on our Sora"),
    "retry": (("B", r"game over: our player picked Quit", 1, 3.0),  # 4.2 s
              "B", r"game over: our player picked Retry", r"game over: both players picked Retry"),
    "chest": (("B", r"debug command: teleport our Sora", 1, 1.6),  # 2.1 s
              "B", r"story sync: we opened chest \d+", r"story sync: the friend opened chest \d+"),
    # No line of the Host's: it takes the change or never hears of it, and both are right (gear_end judges).
    "gear": (("B", r"gear share: the member list's pick of row 1 \(record 2\)", 1, 4.2),  # 6.1 s
             "B", r"gear share: our menu changed Donald's gear", None),
}


def first(log, pattern, start=0):
    return next((i for i in range(start, len(log)) if re.search(pattern, log[i])), None)


def clock(line):
    return int(line[:2]) * 3600 + int(line[3:5]) * 60 + float(line[6:12])


def judge(logs, ready, quiet):
    """(True, or False = the mod is wrong, or None = not the case we wanted; the lines that say why). logs: every line of each copy."""
    span, texts = {}, []
    for n, log in logs.items():
        start = first(log, QUIET)
        if start is None:
            return None, [f"SETUP FAILURE: copy {n} never went silent (a DLL without test command 36?)"]
        span[n] = start, first(log, OVER, start)
    ok = True
    if ready:
        _, who, said, heard = ready
        other = "B" if who == "A" else "A"
        start, end = span[who]
        at = first(logs[who], said, start)
        if at is None or end is not None and at > end:
            near = first(logs[who], said)
            when = "never" if near is None else f"{clock(logs[who][near]) - clock(logs[who][start]):+.2f} s from the silence's start"
            return None, [f"SETUP FAILURE: not said inside the silence but {when}: {said}"]
        texts.append(f"said {clock(logs[who][at]) - clock(logs[who][start]):.2f} s into the silence: {logs[who][at][:150]}")
        got = first(logs[other], heard, span[other][0]) if heard else None
        if not heard:
            pass
        elif got is None:
            ok = False
            texts.append(f"WRONG: the other game never heard it: {heard}")
        elif end is None or clock(logs[other][got]) < clock(logs[who][end]):
            return None, texts + [f"SETUP FAILURE: heard before the silence ended: {logs[other][got][:150]}"]
        else:
            texts.append(f"heard {clock(logs[other][got]) - clock(logs[who][end]):.2f} s after the silence: {logs[other][got][:150]}")
    for n, log in logs.items():
        i = first(log, LOST, span[n][0])
        if i is not None:
            wrong = quiet < LOST_AT
            ok = ok and not wrong
            texts.append(f"{'WRONG: ' if wrong else ''}'Connection lost' in copy {n}'s game: {log[i][:150]}")
    return ok, texts


class Enough(Exception):
    """The bench has done what this run needs of it."""


def gear_now(copies):
    """(Donald's weapon, counts and slots in each game; how many of each piece of gear both bags and the Host's Donald hold)."""
    with open(os.path.join(ROOT, "build", "catalog", "items.json"), encoding="utf-8") as fh:
        pieces = {i["id"]: i for i in json.load(fh) if i["type"] in ("Armor", "Accessory", "Staff", "Shield")}
    worn, have = {}, Counter()
    for c in copies:
        donald = peek.read(c.game.h, c.game.base + t.RECORDS + 0x114, 0x34)
        worn[c.name] = donald[:2] + donald[0x10:0x12] + donald[0x14:]
        bag = peek.read(c.game.h, c.game.base + 0x9ACE30, 0x140)
        have.update({i["name"]: bag[i["bag"]] for i in pieces.values()})
    have.update(pieces[x]["name"] for x in struct.unpack("<H2x16H", worn["A"]) if x)
    return worn, have


def gear_end(copies, before, out):
    """After the silence: the same gear on Donald in both games for 3 s on end, and no piece gone."""
    since, end = None, time.time() + 20
    while time.time() < end and not (since and time.time() - since > 3):
        test_issue11.alive_or_fail(copies)
        worn, have = gear_now(copies)
        since = (since or time.time()) if worn["A"] == worn["B"] else None
        time.sleep(0.2)
    lost, twice = dict(before[1] - have), dict(have - before[1])
    what = "" if not since else ": the Client's change was undone" if worn["A"] == before[0]["A"] else ": the Client's change was kept"
    out.append(f"{'ok' if since else 'WRONG'}: both games agree on Donald's gear {bool(since)}{what}")
    out.append(f"{'WRONG' if lost else 'ok'}: pieces gone {lost or 'none'}, more than before {twice or 'none'}")
    return bool(since) and not lost


def silence(inner, cue, ready, quiet, broken):
    def run(copies, a, out):
        name, pattern, nth, after = cue
        log = next(c.log for c in copies if c.name == name)
        stop = threading.Event()
        gear, before, ended = ready is READY["gear"], [], False

        def until_changed(real):  # the first button after the Client's change ends the bench
            def press(steps):
                if before and find(copies[1].since(0), "gear share: our menu changed Donald's gear"):
                    raise Enough
                real(steps)
            return press
        for c in copies if gear else ():
            c.game.pad.run = until_changed(c.game.pad.run)

        def watch():  # its own reading of the log: Copy.lines() would move the bench's place in it
            seen, part = 0, ""
            with open(log, encoding="utf-8", errors="replace") as fh:
                while not stop.is_set():
                    part += fh.readline()
                    if not part.endswith("\n"):
                        time.sleep(0.005)
                        continue
                    seen += bool(re.search(pattern, part))
                    part = ""
                    if seen == nth:
                        time.sleep(after)
                        if gear:
                            before.append(gear_now(copies))
                        for c in copies:
                            bench.debug(c.name, 36, 240000 if broken else round(quiet * 1000))
                        return
        out.append(f"silence of {'no end [FORCED FAILURE CASE]' if broken else f'{quiet:g} s'}, {after:g} s after line {nth} like {name}:{pattern}")
        th = threading.Thread(target=watch, daemon=True)
        th.start()
        error, ok = None, False
        try:
            ok = inner(copies, a, out)
        except Enough:
            ended = True
        except (bench.Failed, SystemExit, OSError) as e:
            error = e
        stop.set()
        came = not th.is_alive()
        if ended:
            ok = gear_end(copies, before[0], out)
        for c in copies:
            c.lines()
        if not ended:
            out.append(f"the bench's own verdict: {error or ('PASS' if ok else 'FAIL')}")
        if not ready:
            out.append("NOT CHECKED: whether anything was said in the silence (a cue of your own)")
        if not came:
            out.append("SETUP FAILURE: the cue never came")
            good = None
        else:
            good, texts = judge({c.name: c.all for c in copies}, ready, quiet)
            out.extend(texts)
        if error:
            raise error  # main() then says what each game was doing
        return bool(ok and good)
    return run


def lose_once(copies, go_in, room, out):
    """The fight entered, both knocked out (xcontinue's way), the Host's Continue, and back in the fight."""
    host, friend = copies
    begin = {c.name: c.mark() for c in copies}
    try:
        go_in()
        bench.wait("both in the fight's room", lambda: all(c.room() == room and c.game.sora() for c in copies), 90, copies)
        time.sleep(12)  # the fight's opening. shortcut: a longer scene isn't skipped, the knock-outs then go on until it's over

        def knocked_out():  # again each second: Second Chance takes a hit, a companion's Cure gets one up
            if not t.go_state(host):
                bench.debug("A", 3, 9999)  # the Client: a lethal hit on its copy, forwarded
                time.sleep(0.2)  # the DLL holds one hit at a time: a second one in the same frame replaces it (medallion, 60 of 60)
                bench.debug("A", 0, 9999)  # the Host
            return (t.go_state(host) or (0, 0))[1] == 6
        bench.wait("the Host's Game Over menu", knocked_out, 60, copies, step=1)
        time.sleep(2)  # the menu fades in
        m = host.mark()
        host.game.pad.run(["tap", "cross", "wait", "300"])  # Continue is the first row; the Client's game follows
        bench.wait("the Host's Continue", lambda: find(host.since(m), "our player chose option 2"), 10, copies, step=0.02)
    except bench.Failed as e:
        dead = any(c.crash or not c.alive() for c in copies)
        raise bench.Failed(f"{'' if dead else 'SETUP FAILURE: '}the first try: {e}; menu rows {t.menu_rows(host)}")
    cut, loading = {c.name: c.mark() for c in copies}, set()

    def left():
        loading.update(c.name for c in copies if not read_u(c, c.game.base + IN_FIELD, 1))
        return len(loading) == 2
    try:
        bench.wait("both games to load after Continue", left, 30, copies, step=0.02)
        bench.wait("both back after Continue", lambda: host.room() == friend.room() and all(
            read_u(c, c.game.base + IN_FIELD, 1) and c.game.sora() and not t.go_state(c) for c in copies), 90, copies)
    except bench.Failed as e:
        raise bench.Failed(f"WRONG: {e}; rooms {host.room()} {friend.room()}, loaded {sorted(loading)}")
    time.sleep(4)
    for c in copies:  # the same number of lines, so the bench's own places in the log still fit; a counter that starts again from the same number logs nothing new
        s = slice(begin[c.name], cut[c.name])
        c.all[s] = [l if "mission sync: counter" in l else l[:12] + " (the first try, left out)" for l in c.all[s]]
    at = host.room()
    out.append(f"first try lost; Continue went to {at[0]:02X}/{at[1]:02X}{'' if at == room else ', then into the fight again'}")
    if at != room:
        go_in()


def again(inner):
    def run(copies, a, out):
        real, second = bench.debug, []

        def debug(copy, *fields, **kw):
            if fields[0] != 12 or second:  # 12: a warp
                return real(copy, *fields, **kw)
            second.append(None)
            lose_once(copies, lambda: real(copy, *fields, **kw), tuple(fields[1:3]), out)
            second[0] = {c.name: c.mark() for c in copies}, t.HpKeeper(copies)
        bench.debug = debug  # bench.warp calls it too
        try:
            ok = inner(copies, a, out)
        finally:
            bench.debug = real
            if second and second[0]:
                second[0][1].stop()
        if not second:
            out.append("SETUP FAILURE: this bench never warps: no first try to lose")
            return False
        for c in copies:
            if downs := find(c.since(second[0][0][c.name]), "our Sora took a lethal hit"):
                out.append(f"  copy {c.name} was knocked out {len(downs)} time(s) in the second try: {downs[0][:12]}")
        return ok
    return run


def check():
    """judge() on made-up lines."""
    ready = READY["retry"]
    a = ["10:00:03.000 " + QUIET, "10:00:05.700 " + OVER, "10:00:05.900 game over: both players picked Retry: it runs"]
    b = ["10:00:00.000 game over: our player picked Quit; it runs once", "10:00:03.000 " + QUIET,
         "10:00:04.200 game over: our player picked Retry; it runs once", "10:00:05.700 " + OVER]
    lost = "10:00:06.000 " + LOST + ": nothing from the host's game for 3000 ms"
    assert judge({"A": a, "B": b}, ready, 2.6)[0] is True
    assert judge({"A": a[:2], "B": b}, ready, 2.6)[0] is False  # never heard
    assert judge({"A": a + [lost], "B": b}, ready, 2.6)[0] is False
    assert judge({"A": a + [lost], "B": b}, ready, 12)[0] is True
    assert judge({"A": a[:1], "B": b[:3] + [lost]}, ready, 2.6)[0] is False  # --broken
    assert judge({"A": a, "B": [b[0], b[2], b[1], b[3]]}, ready, 2.6)[0] is None  # said before the silence
    assert judge({"A": a, "B": b[:2] + [b[3], b[2]]}, ready, 2.6)[0] is None  # said after it
    assert judge({"A": [a[0], a[2].replace("05.9", "04.3"), a[1]], "B": b}, ready, 2.6)[0] is None  # it got through
    assert judge({"A": a[2:], "B": b}, ready, 2.6)[0] is None  # one copy never silent
    assert judge({"A": a, "B": b}, None, 2.6)[0] is True
    gear = [b[1], "10:00:04.200 gear share: our menu changed Donald's gear (edit 1)", b[3]]
    assert judge({"A": a[:2], "B": gear}, READY["gear"], 2.6)[0] is True  # what the Host heard isn't asked
    assert judge({"A": a[:2] + [lost], "B": gear}, READY["gear"], 2.6)[0] is False
    assert judge({"A": a[:2], "B": gear[::2]}, READY["gear"], 2.6)[0] is None  # never changed
    print("ok")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    how = ap.add_subparsers(dest="how", required=True)
    s, g = how.add_parser("silence"), how.add_parser("again")
    s.add_argument("--cue", required=True, help=f"{', '.join(READY)}, or COPY:REGEX")
    s.add_argument("--nth", type=int, default=1, help="COPY:REGEX only: which line like that")
    s.add_argument("--after", type=float, help="seconds after it (default: 0, or the ready cue's own)")
    s.add_argument("--quiet", type=float, default=2.6, help="seconds of silence")
    s.add_argument("--broken", action="store_true", help="FORCED FAILURE CASE: the silence never ends")
    for p in (s, g):
        p.add_argument("scenario", metavar="scenario", choices=sorted(t.SCENARIOS))
        p.add_argument("options", nargs=argparse.REMAINDER, help="the scenario's own")
    how.add_parser("check")
    a = ap.parse_args()
    if a.how == "check":
        return check()
    inner, options, label = t.SCENARIOS[a.scenario], a.options, os.environ.get("KH2COOP_BENCH_LABEL") or a.scenario
    if a.how == "silence":
        ready = READY.get(a.cue)
        if not ready and not re.match("[AB]:.", a.cue):
            ap.error(f"--cue: {', '.join(READY)}, or COPY:REGEX")
        cue = ready[0] if ready else (a.cue[0], a.cue[2:], a.nth, 0.0)
        cue = cue if a.after is None else (*cue[:3], a.after)
        t.SCENARIOS[a.scenario] = silence(inner, cue, ready, a.quiet, a.broken)
        label += " + [FORCED FAILURE CASE: silent for good]" if a.broken else f" + {a.quiet:g} s of silence"
    else:
        t.SCENARIOS[a.scenario] = again(inner)
        options = ["--env", "KH2COOP_GOD=0", "--env", "KH2COOP_TEST_MICKEY_WINNER=nobody", *options]
        label += " (second try)"
    os.environ["KH2COOP_BENCH_LABEL"] = label
    sys.argv = [sys.argv[0], a.scenario, *options]  # its own name: t.main() picks its save and settings by it
    return t.main()


if __name__ == "__main__":
    sys.exit(main())
