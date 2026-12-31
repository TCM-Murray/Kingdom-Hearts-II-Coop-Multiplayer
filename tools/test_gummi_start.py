"""The benches of a Gummi mission's start and end (docs/BENCHES.md, gummi/flight): each scenario's text says what it plays and what PASS means.

    py tools/test_gummi_start.py gummi_late_start --slot 93 --env KH2COOP_GUMMI_SHIP_TEST=1 [--case late]
    py tools/test_gummi_start.py gummi_boss_end --slot 93 --env KH2COOP_GUMMI_SHIP_TEST=1 [--by B]
The missions are launched and read by test_gummi_flight.py's own functions. KH2COOP_GUMMI_SHIP_TEST=1 is what players have.
Forced failures: gummi_late_start --case late; gummi_boss_end with KH2COOP_GUMMI_SHIP_TEST=0.
"""
import os, re, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_issue11 as i11  # noqa: E402  (also takes --case out of the arguments)
import test_extra_copy as t  # noqa: E402
import test_gummi_door as door  # noqa: E402
import test_gummi_flight as gf  # noqa: E402
import test_gummi_menu as gummi  # noqa: E402
from test_extra_copy import bench, load_both, read_u, write_mem  # noqa: E402

NAME = {"A": "Host", "B": "Client"}
LIST_OPEN = 0x72C751  # u8: the mission's Treasure List is open (Ghidra 2026-12-30: exe+0x238500 flips it on Triangle)
LIST_S, SILENT_MS, STROKES = 3.8, 1800, 5  # a list open past the count-in's first 2 s holds it: this gives ~1.8 s
TIPS_SEEN = 0x9BA868  # 8 bytes, the save's last: a bit for each 'Gummi Battle Tip' shown (Ghidra 2026-12-30: exe+0x2C7E20 / 0x2C7E70)
HOWS = ("together", "Client's list", "together", "Host's list") * 2  # the first four have two of each kind
NO_TIPS = ("together", "no tips, Host skips", "only the Host has a tip", "no tips, Client skips", "only the Client has a tip")
MAX_GAP_MS = 300
ROUTE, BIG_SHIP, LEFT_HP = 5, 0x835, 1000  # Mission 1's 30000 HP ship, ~155 s in; two players shot it down on 2026-12-29
KIND_HP, KIND_FLAGS = 0x450, 0x470         # i32; u32, bit 0 = going down


def setup(step, *args):
    """A step on the way to the tested moment: if it fails, the bench says nothing about the mod (a crash still does)."""
    before = len(door.FAILS)
    try:
        step(*args)
    except bench.Failed as e:
        if any(c.crash or not c.alive() for c in bench.MADE):
            raise
        raise bench.Failed(f"SETUP FAILURE: {e}")
    if len(door.FAILS) > before:
        raise bench.Failed("SETUP FAILURE: " + "; ".join(door.FAILS[before:]))


def label(copies, a, words):
    for c in copies:
        bench.set_title(c.hwnd, f"{os.environ.get('KH2COOP_BENCH_LABEL') or a.scenario} ({NAME[c.name]})  [{words}]")


def began(c, m):
    """When this game's flight began, in seconds of the day (both logs have this PC's clock), or None."""
    return next((i11.at(line) for line in c.since(m[c.name]) if "gummi flight: we are flying" in line), None)


def count_in(c, m):
    """How long this game's own count-in took: from both presses at the tips to its flight, in seconds."""
    return began(c, m) - next(i11.at(line) for line in c.since(m[c.name]) if "gummi flight: both pressed at the tips" in line)


def treasure_list(c, m, copies):
    """In its count-in this player opens the mission's Treasure List and closes it a moment later: his own count-in waits for it."""
    bench.wait("the count-in", lambda: gf.logged(c, m[c.name], "both pressed at the tips"), 5, copies, step=0.02)
    t0, at = time.time(), c.game.base + LIST_OPEN
    while not read_u(c, at, 1):
        if time.time() - t0 > 1.6:
            raise bench.Failed(f"SETUP FAILURE: Triangle didn't open the {NAME[c.name]}'s Treasure List in the count-in's first 2 s")
        gummi.tap(c, "triangle", 0.15)
    time.sleep(max(0.0, t0 + LIST_S - time.time()))
    for _ in range(5):
        if read_u(c, at, 1):
            gummi.tap(c, "triangle", 0.15)
    if read_u(c, at, 1):
        raise bench.Failed(f"SETUP FAILURE: Triangle didn't close the {NAME[c.name]}'s Treasure List again")


def no_tips_start(how, copies, m):
    """No tips window for at least one player: nothing used to hold the two starts together then."""
    c = copies[how.startswith("only the Client") or how.endswith("Client skips")]
    if how.startswith("only"):
        time.sleep(2)
        press = lambda: any(gf.logged(c, m[c.name], s) for s in ("our press at the tips is held", "both pressed at the tips"))
        gf.press_until(c, press, "a press at the tips", copies)
        return
    for _ in range(4):  # Cross skips the count-in's first 2 s when there was no tips window
        gummi.tap(c, "cross", 0.2)


def both_fly(copies, m, seconds, n):
    """Waits for both flights; a picture of the first one held behind the white light."""
    shot, end = False, time.time() + seconds
    while not all(began(c, m) for c in copies):
        if time.time() > end or any(c.crash or not c.alive() for c in copies):
            raise bench.Failed(f"both flights never began within {seconds} s ({gf.row(copies[0])}; {gf.row(copies[1])})")
        held = next((c for c in copies if gf.logged(c, m[c.name], "we are at the white light")), None)
        if held and not shot:
            shot = True
            time.sleep(0.3)
            bench.screenshot(held.hwnd, os.path.join(ROOT, "build", "bench", "extra_copy", f"gummi_white_{i11.CASE or 'list'}_{n}_{held.name}.png"))
        time.sleep(0.05)


def start(how, first, second, copies, n=0):
    """Both press Cross at the tips, `first` first. The gap between the two flights' beginning in ms, + = the Client later; each count-in."""
    m = gummi.marks(copies)
    if "tip" in how:
        no_tips_start(how, copies, m)
        both_fly(copies, m, 45, n)
        return round((began(copies[1], m) - began(copies[0], m)) * 1000), {"A": 0.0, "B": 0.0}
    gf.press_until(first, lambda: gf.logged(first, m[first.name], "our press at the tips is held"), "the tips' hold", copies)
    time.sleep(1)
    if how == "silence":
        bench.debug("A", 36, SILENT_MS)
    gf.press_until(second, lambda: gf.logged(second, m[second.name], "both pressed at the tips"), "both pressed", copies, gap=0.1)
    if how.endswith("list"):
        treasure_list(copies[how[0] == "C"], m, copies)
    both_fly(copies, m, 20, n)
    return round((began(copies[1], m) - began(copies[0], m)) * 1000), {c.name: count_in(c, m) for c in copies}


def kills(c, after):
    """This session's (kills this player made, the other's kills that counted here), from the first count logged after `after`; None before it."""
    for line in c.since(0):
        k = re.search(r"kills sent (\d+), done here (\d+), in both (\d+)", line)
        if k and i11.at(line) >= after:
            return int(k[1]), int(k[2]) + int(k[3])
    return None


def gummi_late_start(copies, a, out):
    """The same Gummi mission (the first route's Mission 1) is started eight times, by Retry in the pause; each time both players
    shoot for about 20 s. In four of the starts one player looks at the mission's Treasure List (Triangle) during the count-in, as
    anyone may: his flight then begins about 1.8 s after the other's. The table gives, for each start, how much later the Client's
    flight began and how many of each player's kills counted in the other's game.
    PASS: both flights begin within 0.3 s of each other and every kill counts in both games, in every start, and the four lists did hold a count-in. It ends after four starts if kills
    are missing by then.  --case notips: five starts, four of them with no tips left for one player or both (their save has shown every
    tip): no tips window holds those two starts together.  --case late: three starts in which the Client's game hears 1.8 s late
    that the Host is ready; it must FAIL with a gap over 1 s and Host's kills missing in the Client's game."""
    host, friend = copies
    late, notips = i11.CASE == "late", i11.CASE == "notips"
    load_both(copies, a.slot, a.room)
    label(copies, a, "FORCED FAILURE CASE: the Client's game hears 1.8 s late that the Host is ready" if late else "normal run")
    setup(gummi.enter, copies)
    setup(gummi.scene_launch, host, friend, copies)
    was, gaps, few, missed, quick, held = {"A": (0, 0), "B": (0, 0)}, [], [], [0, 0], {"A": 99.0, "B": 99.0}, []
    out.append("  start | how | Client's flight began | Host's kills, counted in the Client's game | Client's kills, counted in the Host's game")
    end, tips = time.time() + 600, {c.name: read_u(c, c.game.base + TIPS_SEEN, 8) for c in copies}
    for n, how in enumerate(("silence",) * 3 if late else NO_TIPS if notips else HOWS, 1):
        first, second = (friend, host) if late or n % 2 else (host, friend)
        if time.time() > end or n > 4 and any(missed):
            out.append(f"  stopped after {n - 1} starts: {'the kills missing are the result' if any(missed) else '10 minutes'}")
            break
        if n > 1:
            for c in copies:  # each flight uses up one tip; with none left there is no tips window and nothing holds the start
                none = how.startswith("no tips") or how.startswith("only") and NAME[c.name] not in how
                write_mem(c, c.game.base + TIPS_SEEN, b"\xff" * 8 if none else tips[c.name].to_bytes(8, "little"))
            setup(gf.scene_pause_retry, first, second, copies)
        gap, took = start(how, first, second, copies, n)
        gaps.append(gap)
        if how == "together":
            quick = {k: min(quick[k], took[k]) for k in "AB"}
        elif not late and not notips:
            held.append(("A" if how[0] == "H" else "B", took))
        for _ in range(STROKES):
            bench.both(lambda c: c.game.pad.run(gf.FIRE_TAPS), copies)
        after = i11.clock() + 2.5  # a kill waits up to 1.5 s for its enemy in the other game; the counts are logged every 5 s
        setup(bench.wait, "both games' next count of kills", lambda: all(kills(c, after) for c in copies), 15, copies)
        now = {c.name: kills(c, after) for c in copies}
        made = [now[k][0] - was[k][0] for k in "AB"]
        counted = [now[k][1] - was[k][1] for k in "BA"]
        was = now
        for i in (0, 1):
            missed[i] += max(0, made[i] - counted[i])
        if min(made) < 5:
            few.append(n)
        row = f"  {n} | {how} | {gap:+d} ms (count-ins {took['A']:.1f}, {took['B']:.1f} s) | {made[0]}, {counted[0]} | {made[1]}, {counted[1]}"
        print(row, flush=True)
        out.append(row)
    if few:
        out.append(f"SETUP FAILURE: a player shot down fewer than 5 enemies in start {few}: too few to judge")
        return False
    if late and max(gaps) < 500:
        out.append("SETUP FAILURE: the silence didn't make the Client's flight late: this version starts them together all the same")
        return False
    apart = max(map(abs, gaps))
    good = not any(missed) and apart <= MAX_GAP_MS
    out.append(f"PASS rule: both flights begin within {MAX_GAP_MS} ms: {'right' if apart <= MAX_GAP_MS else 'WRONG'} (the most: {apart} ms)")
    out.append(f"PASS rule: every kill counts in both games: {'WRONG' if any(missed) else 'right'} (missing in the Client's game: {missed[0]} of the Host's; "
               f"in the Host's game: {missed[1]} of the Client's)")
    longer = [round(took[k] - quick[k], 1) for k, took in held]
    if good and not late and not notips and (len(longer) < 4 or min(longer) < 1):  # his own count-in, not the gap: a fix may make the other wait too
        out.append(f"SETUP FAILURE: a Treasure List didn't hold its player's count-in ({longer} s longer than the quickest, wanted 1 or more in 4 starts): no late start tested")
        return False
    return good


def fly_route(route, copies):
    """Into Mission 1 of that route, through the key door under the ships (as test_gummi_flight.py's run_big_enemy)."""
    real = door.proceed

    def proceed(c, cs):
        gummi.tap(c, "triangle", 0)
        bench.wait(f"the {NAME[c.name]}'s World Menu", lambda: door.q(c, door.WORLD_MENU), 10, cs, step=0.1)
        time.sleep(0.7)
        write_mem(c, door.q(c, door.WORLD_MENU) + 0x350, struct.pack("<i", route + 1))
        gummi.tap(c, "cross", 0)

    door.proceed = proceed
    try:
        gummi.enter(copies)
    finally:
        door.proceed = real
    gummi.scene_launch(*copies, copies)
    door.check(all(gummi.u32(c, 0x9A8788) == route for c in copies), f"route {route} is flown in both games")
    gf.scene_tips(*copies, copies)


def watch(c, rows, stop):
    """Until stop: (time, HP, going down) of the big ship while this game has it."""
    while not stop.is_set():
        try:
            for e in gf.big_enemies(c):
                if e[1] == BIG_SHIP:
                    rows.append((time.time(), e[3], read_u(c, e[0] + KIND_FLAGS) & 1))
        except OSError:  # freed between the two reads, or the game closed
            pass
        time.sleep(0.05)


def shot_down(rows):
    return next((at for at, hp, down in rows if hp <= 0 or down), None)


def cleared(c):
    """The missions (route x 3 + mission - 1) this game's save has as cleared."""
    return {i for i in range(54) if read_u(c, c.game.base + gf.RECORDS + i * gf.RECORD_SIZE + gf.REC_CLEARED, 1)}


def gummi_boss_end(copies, a, out):
    """A Gummi mission with a boss, from its start to the World Map: near the end of route 5's Mission 1 comes a ship of 30000 HP.
    Only the Host shoots (--by B: only the Client); the big ship's HP is cut to 1000 so that one player's guns are enough, and a
    real shot brings it down. The mission counts as not cleared in both saves (in memory) once both fly.
    PASS: the big ship goes down in both games and leaves both within 3 s; both players get the results list; each player's save
    has this mission, and no other, newly cleared; both get back to the World Map."""
    host, friend = copies
    shooter, other = (friend, host) if a.by == "B" else (host, friend)
    mission = ROUTE * 3
    load_both(copies, a.slot, a.room)
    alone = "KH2COOP_GUMMI_SHIP_TEST=0" in a.env
    label(copies, a, ("FORCED FAILURE CASE: each game keeps its own enemies" if alone else "normal run") + "; TEST SETTING: every mission open, the big ship's HP cut")
    for c in copies:
        for i in range(54):
            write_mem(c, c.game.base + gf.RECORDS + i * gf.RECORD_SIZE + gf.REC_OPEN, b"\x01")
        write_mem(c, c.game.base + gf.RECORDS + mission * gf.RECORD_SIZE + gf.REC_CLEARED, b"\x01")  # else Start skips the mission list
    setup(fly_route, ROUTE, copies)
    for c in copies:
        write_mem(c, c.game.base + gf.RECORDS + mission * gf.RECORD_SIZE + gf.REC_CLEARED, b"\0")
    before = {c.name: cleared(c) for c in copies}
    rows, stop, t0 = {c.name: [] for c in copies}, threading.Event(), time.time()
    watchers = [threading.Thread(target=watch, args=(c, rows[c.name], stop), daemon=True) for c in copies]
    for w in watchers:
        w.start()
    try:
        while time.time() < t0 + gf.FLIGHT_S and not all(gf.state(c) == gf.GOAL for c in copies):
            if gf.state(shooter) == gf.FLYING:
                shooter.game.pad.run(["hold", "cross", "1500", "wait", "300"] + ["tap", "cross"] * 6)  # lasers, then guns
            else:
                time.sleep(0.5)
            for e in gf.big_enemies(host):  # the Client's follows the Host's
                if e[1] == BIG_SHIP and e[3] > LEFT_HP:
                    write_mem(host, e[0] + KIND_HP, struct.pack("<i", LEFT_HP))
            for c in copies:
                c.lines()
            fell = shot_down(rows[shooter.name])
            if any(c.crash or not c.alive() for c in copies) or fell and time.time() > fell + 10 and not shot_down(rows[other.name]):
                break
    finally:
        stop.set()
        for w in watchers:
            w.join(5)
    for c in copies:
        r = rows[c.name]
        fell = shot_down(r)
        out.append(f"  {NAME[c.name]}'s game: the big ship " + (f"from {r[0][0] - t0:.1f} to {r[-1][0] - t0:.1f} s of the flight, HP {r[0][1]} to {r[-1][1]}, "
                                                                f"{f'shot down at {fell - t0:.1f} s' if fell else 'NEVER shot down'}" if r else "NEVER came"))
    a_rows, b_rows = rows["A"], rows["B"]
    if any(c.crash or not c.alive() for c in copies):
        return False
    if not a_rows and not b_rows:
        out.append(f"SETUP FAILURE: the big ship never came ({gf.row(host)}; {gf.row(friend)})")
        return False
    if rows[shooter.name] and not shot_down(rows[shooter.name]):
        out.append(f"SETUP FAILURE: no shot of the {NAME[shooter.name]}'s brought the big ship down")
        return False
    if not (shot_down(a_rows) and shot_down(b_rows)):
        out.append(f"PASS rule: the big ship goes down in both games: WRONG, not in the {NAME['B' if shot_down(a_rows) else 'A']}'s game")
        return False
    apart = b_rows[-1][0] - a_rows[-1][0]
    bench.wait("both ships at the goal", lambda: all(gf.state(c) == gf.GOAL for c in copies), 30, copies, step=0.5)
    if any(cleared(c) != before[c.name] for c in copies):
        out.append("SETUP FAILURE: the mission counted as cleared before its results: the wiped mark came back")
        return False
    for c in copies:
        gf.press_until(c, lambda: gf.menu(c) == gf.RESULTS, "the results list", copies, gf.TALLY_S, 1.5)
    time.sleep(gf.OPEN_S)
    lists = [f"{gf.menu(c):02X}" for c in copies]
    gf.pick(host, friend, copies, gf.WORLD_MAP)
    bench.wait("both on the World Map", lambda: all(door.in_field(c) and not gf.ship(c) for c in copies), 60, copies, step=0.2)
    new = [sorted(cleared(c) - before[c.name]) for c in copies]
    good = abs(apart) <= 3 and lists == ["0D", "0D"] and new == [[mission], [mission]]
    out.append(f"  the big ship left the Client's game {apart:+.1f} s after the Host's; menus at the results {lists} (0D = the results list); "
               f"missions newly cleared in the Host's and the Client's save {new} ({mission} = this one); both back on the World Map")
    out.append("PASS rule: the big ship gone from both within 3 s, both results lists, this mission alone newly cleared in both saves: " + ("right" if good else "WRONG"))
    return good


t.SCENARIOS.update({f.__name__: f for f in (gummi_late_start, gummi_boss_end)})
if __name__ == "__main__":
    sys.exit(t.main())
