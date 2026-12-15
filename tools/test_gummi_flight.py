"""Bench for the Gummi flight in co-op (TODO 5.2, stage 1 item 5 of docs/GUMMI_COOP.md): save 96, route 0, Mission 1.

Usage: py tools/test_gummi_flight.py [main] [down] [lost]     (default: all three; each starts its own pair)

  main  ships locked at full HP. The tips window waits for both, in each order, and the two flights start together; a pause
        by either pauses both, the other's list is inert, closing reaches both; a Retry from the pause restarts both; the
        first at the results list waits; then only the Host's list responds: Retry restarts both, World Map takes both back.
  down  mortal ships (KH2COOP_GOD=0) set to HP 1 at the start, nobody steering. Both shot down: the Host picks Retry for both. Then the Host's ship is
        kept alive from outside and the Client quits through the pause: that counts as shot down, it waits on the Game
        Over list until the Host has finished, the Host's clear counts in the Client's save (its record is wiped first, in
        memory only), and the Host picks Gummi Menu for both.
  lost  the Host's game closes while the Client is held at the tips: the Client's flight starts alone.
  GUMMI_SHIP_TEST=1 runs main, down or lost with the other player's ships on, as players fly.
  shots TODO 5.2e's measuring run, you at the pad on copy A (XInput slot 0), copy B scripted: from the flight's start you
        fire for 25 s while B is idle; then you stop and B holds Cross 8 s, then Square 8 s; then both fire until the goal
        (you through the view turns). The DLL's TEMP 'gummi gun' lines (P = our guns, C = the other ship's) are read after.
  extras  TODO 5.2h: the other player's ship and the Teeny Ships they bring, as extra ships outside the two Teeny Ship
        slots (KH2COOP_GUMMI_SHIP_TEST=1). Each copy makes one per ship of the other's, each with that ship's part count
        (taken from the other copy's 'our ships sent' line); the swap runs on the flight's frame thread; each flies where
        the ship it copies flies; each copy's lock-on volley comes out of its extra ship in the other; a pause Retry and
        the flight's end free them; no crash. Screenshots in build/bench/s105_5.2h/. GUMMI_SAVES=a,b loads save a in copy A
        and b in copy B (default both 93).
  extras_alone  as lost, with the extra ships on: the one left hides the other player's ships it made (no place for them).
  extras_fail1  [FORCED FAILURE CASE] copy A only has no memory for B's ship (A:KH2COOP_GUMMI_EXTRA_FAIL=1): B's Teeny
        Ships still come in A, B's volley reaches A and shows nothing there, the flight goes on.
  extras_fail2  [FORCED FAILURE CASE] their Teeny Ships' data missing at the flight's start (=2): only their ship shows,
        and it still fires their volley.

Everything is read from the logs and memory. Exit code 0 = every check passed. The real saves are never written (bench.py).
"""
import os
import re
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bench  # noqa: E402
from bench import Failed, wait  # noqa: E402
import peek  # noqa: E402
import test_gummi_door as door  # noqa: E402
import test_gummi_menu as gummi  # noqa: E402

from test_extra_copy import write_mem  # noqa: E402
from test_gummi_door import check, in_field, screen, q, logged  # noqa: E402
from test_gummi_menu import marks, tap, until  # noqa: E402

SHIP, SHIP_HP, SHIP_MAX, SHIP_STATE = 0xAF0540, 0x578, 0x57C, 0x5D8  # -> gb::PLAYER; f32; i32; i32
STARTING, FLYING, GOAL, SHOT_DOWN = 1, 2, 3, 4
OPEN_MENU, NO_MENU, PAUSE, GAME_OVER, RESULTS = 0x7435D0, 0xFF, 0x0B, 0x0C, 0x0D
PROGRESS = 0x729740 + 0x14            # f32: the flight's rail progress
RETRY, GUMMI_MENU, WORLD_MAP = 0, 1, 2  # the items of the Game Over and results lists
PAUSE_GUMMI_MENU = 7                  # that item's place in the pause list
RECORDS, RECORD_SIZE, REC_CLEARED, REC_OPEN = 0x9B9990, 0x40, 0x1D, 0x1E  # the save's mission records; route 0 Mission 1 first
SAVE = 93  # World Map 0F/00 door 09 since the 2026-11-29 refresh of the bench saves (96 is now 0E/08); the ship flies to the key hole
FLIGHT_S, TALLY_S, OPEN_S = 260, 80, 2  # a mission to its goal; the tally until it takes a Cross; a menu's opening
START_GAP_S = 1.0                     # the most the two flights' starts may differ on one PC
LINK_GONE_S = 6                       # the mod calls the other game gone after 3 s of silence


def ship(c):
    return q(c, SHIP)


def i32(c, addr):
    return struct.unpack("<i", peek.read(c.game.h, addr, 4))[0]


def state(c):
    p = ship(c)
    return i32(c, p + SHIP_STATE) if p else 0


def menu(c):
    return peek.read(c.game.h, c.game.base + OPEN_MENU, 1)[0]


def progress(c):
    return struct.unpack("<f", peek.read(c.game.h, c.game.base + PROGRESS, 4))[0]


def row(c):
    return f"{c.name}: ship state {state(c)}, menu {menu(c):02X}, progress {progress(c):.0f}"


def press_until(c, done, what, copies, timeout=30, gap=1.0):
    """Cross on this copy until done(); the windows here ignore a press until their timers allow it."""
    end = time.time() + timeout
    while not done():
        if time.time() > end or any(x.crash for x in copies):
            raise Failed(f"copy {c.name}: Cross never reached {what} ({row(c)})")
        tap(c, "cross", gap)


def both_menu(copies, value, what, timeout=10):
    wait(what, lambda: all(menu(c) == value for c in copies), timeout, copies, step=0.1)


def scene_tips(first, second, copies):
    print(f"--- the tips: copy {first.name} presses first and waits", flush=True)
    m = marks(copies)
    press_until(first, lambda: logged(first, m[first.name], "our press at the tips is held"), "the tips' hold", copies)
    time.sleep(4)
    check(state(first) == STARTING, f"copy {first.name} is still at the tips after pressing ({row(first)})")
    press_until(second, lambda: logged(second, m[second.name], "both pressed at the tips"), "both pressed", copies)
    started, end = {}, time.time() + 20
    while len(started) < 2 and time.time() < end:
        for c in copies:
            if c.name not in started and state(c) == FLYING:
                started[c.name] = time.time()
        time.sleep(0.02)
    check(len(started) == 2, f"both flights started ({row(first)}; {row(second)})")
    if len(started) == 2:
        gap = abs(started["A"] - started["B"])
        check(gap <= START_GAP_S, f"the two flights started {gap:.2f} s apart")


def scene_pause(owner, follower, copies):
    print(f"--- copy {owner.name} pauses: both pause, only it uses the list", flush=True)
    m = marks(copies)
    tap(owner, "start", 0.5)
    both_menu(copies, PAUSE, "both paused")
    until(follower, m, "opened our combat pause to match", copies)
    check(True, "one pause paused both")
    time.sleep(OPEN_S)
    before = [progress(c) for c in copies]
    for button in ("cross", "circle", "start"):
        tap(follower, button, 1)
    check(menu(follower) == PAUSE, f"the follower's buttons don't close its pause ({row(follower)})")
    check(before == [progress(c) for c in copies], "the rail stands still in both games")
    m = marks(copies)
    tap(owner, "start", 0.5)  # Circle isn't bound in this list
    both_menu(copies, NO_MENU, "both unpaused")
    until(follower, m, "closed our combat pause to match", copies)
    check(True, "the close reached both")
    time.sleep(2)
    check(all(state(c) == FLYING for c in copies), "both fly on")


def restarted(copies, why):
    wait(why, lambda: all(state(c) == STARTING and menu(c) == NO_MENU for c in copies), 25, copies, step=0.1)
    check(True, why)


def scene_pause_retry(owner, follower, copies):
    print(f"--- copy {owner.name} picks Retry in the pause: both restart", flush=True)
    m = marks(copies)
    tap(owner, "start", 0.5)
    both_menu(copies, PAUSE, "both paused")
    time.sleep(OPEN_S)
    tap(owner, "down", 0.6)
    tap(owner, "cross", 0.3)
    until(owner, m, "our Retry from the pause", copies)
    restarted(copies, "the pause's Retry restarted both")


def pick(host, friend, copies, item):
    m = marks(copies)
    for _ in range(item):
        tap(host, "down", 0.6)
    tap(host, "cross", 0.3)
    until(host, m, f"the Host's pick is item {item}", copies)
    until(friend, m, f"the Host picked item {item}", copies)


def client_inert(friend):
    time.sleep(OPEN_S)
    before = menu(friend)
    tap(friend, "cross", 2)
    check(menu(friend) == before and ship(friend) != 0, f"the Client's list doesn't respond ({row(friend)})")


def scene_goal(first, second, copies):
    host, friend = copies
    print(f"--- the goal: copy {first.name} is first at the list and waits", flush=True)
    wait("both ships at the goal", lambda: all(state(c) == GOAL for c in copies), FLIGHT_S, copies, step=0.5)
    m = marks(copies)
    press_until(first, lambda: menu(first) == RESULTS, "the results list", copies, TALLY_S, 1.5)
    until(first, m, "held until the other player is there too", copies)
    time.sleep(OPEN_S)
    tap(first, "cross", 2)
    check(menu(first) == RESULTS and state(first) == GOAL, f"the first there can't leave its list ({row(first)})")
    press_until(second, lambda: menu(second) == RESULTS, "the results list", copies, TALLY_S, 1.5)
    until(friend, m, "waiting for the Host's pick", copies)
    client_inert(friend)
    check(all(menu(c) == RESULTS for c in copies), "both still on the results list")


def run_main(copies):
    host, friend = copies
    gummi.enter(copies)
    gummi.scene_launch(host, friend, copies)
    scene_tips(host, friend, copies)
    scene_pause(host, friend, copies)
    scene_pause(friend, host, copies)
    scene_pause_retry(friend, host, copies)
    scene_tips(friend, host, copies)
    scene_goal(friend, host, copies)
    print("--- the Host's Retry restarts both", flush=True)
    pick(host, friend, copies, RETRY)
    restarted(copies, "the Host's Retry restarted both")
    scene_tips(host, friend, copies)
    scene_goal(host, friend, copies)
    print("--- the Host's World Map takes both back", flush=True)
    pick(host, friend, copies, WORLD_MAP)
    wait("both on the World Map", lambda: all(in_field(c) and not ship(c) for c in copies), 60, copies, step=0.2)
    check(True, "the Host's World Map took both to the map")


def keep_alive(c, done, what, copies, timeout=FLIGHT_S):
    end = time.time() + timeout
    while not done():
        if time.time() > end or any(x.crash for x in copies):
            raise Failed(f"{what} never happened ({row(copies[0])}; {row(copies[1])})")
        p = ship(c)
        if p:
            write_mem(c, p + SHIP_HP, struct.pack("<f", float(i32(c, p + SHIP_MAX))))
        time.sleep(0.25)


def forget_clear(c):
    """In this bench copy's memory only: route 0 Mission 1 not cleared, Missions 1 and 2 not open."""
    base = c.game.base + RECORDS
    write_mem(c, base + REC_CLEARED, b"\0")
    for n in range(2):
        write_mem(c, base + n * RECORD_SIZE + REC_OPEN, b"\0")


def clear_counted(c):
    base = c.game.base + RECORDS
    return (peek.read(c.game.h, base + REC_CLEARED, 1)[0] == 1 and
            all(peek.read(c.game.h, base + n * RECORD_SIZE + REC_OPEN, 1)[0] == 1 for n in range(2)))


def scene_quit(quitter, other, copies):
    m = marks(copies)
    tap(quitter, "start", 0.5)
    both_menu(copies, PAUSE, "both paused")
    time.sleep(OPEN_S)
    for _ in range(PAUSE_GUMMI_MENU):
        tap(quitter, "down", 0.4)
    tap(quitter, "cross", 0.3)
    until(quitter, m, "our quit from the pause counts as shot down", copies)
    both_menu(copies, NO_MENU, "both unpaused")
    wait("the quitter's ship to go down", lambda: state(quitter) == SHOT_DOWN, 10, copies, step=0.1)
    check(True, "the quit took the ship down")
    check(state(other) == FLYING, f"the other flies on ({row(other)})")


def run_down(copies):
    host, friend = copies
    gummi.enter(copies)
    gummi.scene_launch(host, friend, copies)
    scene_tips(host, friend, copies)
    print("--- both ships down: the Host picks for both", flush=True)
    for c in copies:  # the bench saves fly a strong ship on Mission 1: HP 1, so the first hits down it (your pick 2026-12-14)
        p = ship(c)
        check(bool(p), f"copy {c.name}: a ship to weaken")
        write_mem(c, p + SHIP_HP, struct.pack("<f", 1.0))
    m = marks(copies)
    wait("both ships shot down", lambda: all(state(c) == SHOT_DOWN for c in copies), FLIGHT_S, copies, step=0.5)
    both_menu(copies, GAME_OVER, "both on the Game Over list", 20)
    until(friend, m, "waiting for the Host's pick", copies)
    client_inert(friend)
    pick(host, friend, copies, RETRY)
    restarted(copies, "the Host's Retry restarted both")
    scene_tips(friend, host, copies)
    print("--- the Client quits through the pause and waits; the Host flies on and finishes", flush=True)
    forget_clear(friend)
    check(not clear_counted(friend), "the Client's record starts wiped")
    m = marks(copies)
    scene_quit(friend, host, copies)
    keep_alive(host, lambda: menu(friend) == GAME_OVER, "the Client's Game Over list", copies)
    keep_alive(host, lambda: logged(friend, m[friend.name], "held until the other player is there too"), "the Client's hold", copies, 10)
    tap(friend, "cross", 2)
    check(menu(friend) == GAME_OVER, f"the Client waits on its list ({row(friend)})")
    keep_alive(host, lambda: state(host) == GOAL, "the Host's goal", copies)
    press_until(host, lambda: menu(host) == RESULTS, "the results list", copies, TALLY_S, 1.5)
    until(friend, m, "waiting for the Host's pick", copies)
    until(friend, m, "the other player's clear counts here", copies)
    check(clear_counted(friend), "the Host's clear counted in the Client's save")
    client_inert(friend)
    pick(host, friend, copies, GUMMI_MENU)
    wait("both on the Gummi menu", lambda: all(screen(c) == "top" for c in copies), 40, copies, step=0.2)
    check(True, "the Host's Gummi Menu took both there")


def run_lost(copies):
    host, friend = copies
    gummi.enter(copies)
    gummi.scene_launch(host, friend, copies)
    print("--- the other game closes during the tips' hold: the one left flies alone", flush=True)
    m = marks(copies)
    press_until(friend, lambda: logged(friend, m[friend.name], "our press at the tips is held"), "the tips' hold", copies)
    host.proc.kill()
    time.sleep(LINK_GONE_S)
    press_until(friend, lambda: state(friend) == FLYING, "the flight alone", [friend])
    check(True, "the hold ended and the flight started alone")


def hold(c, button, seconds):
    for _ in range(int(seconds)):
        c.game.pad.run(["hold", button, "1000"])


def run_shots(copies):
    host, friend = copies
    gummi.enter(copies)
    gummi.scene_launch(host, friend, copies)
    scene_tips(host, friend, copies)
    print("--- 0-25 s: you fire on A, B idle", flush=True)
    time.sleep(25)
    print("--- now stop firing: B holds Cross 8 s, then Square 8 s", flush=True)
    hold(friend, "cross", 8)
    hold(friend, "square", 8)
    print("--- fire freely to the goal (through the view turns); B taps Cross and Square", flush=True)
    end = time.time() + FLIGHT_S
    while state(host) != GOAL and state(friend) != GOAL and time.time() < end and not any(c.crash for c in copies):
        hold(friend, "cross", 2)
        hold(friend, "square", 2)
    check(any(state(c) == GOAL for c in copies), f"a ship reached the goal ({row(host)}; {row(friend)})")


SHOTS = os.path.join(bench.ROOT, "build", "bench", "s105_5.2h")


SAVES = dict(zip("AB", [int(x) for x in os.environ.get("GUMMI_SAVES", f"{SAVE},{SAVE}").split(",")]))  # per copy: A,B
PLAYER_TEENY, FRIEND_SLOT, OBJ_PLACE = 0x688, 0x438, 0x08  # gb::PLAYER's two Teeny Ships; gb::FRIEND's slot; a ship's place vector
TRACK_NEAR = 40.0  # an extra ship's place vector vs the ship it copies (ships nobody steers barely move on the rail's plane)


def sent(c):
    """What this copy last sent: (its ship's parts, [Teeny Ship 0's parts, 1's]; 0 = not brought)."""
    line = next((x for x in reversed(c.since(0)) if "our ships sent to the other game" in x), "")
    got = re.search(r"sum \w+, (\d+) parts; Teeny Ship 0: (\d+) parts, 1: (\d+) parts", line)
    if not got:
        raise Failed(f"copy {c.name} never sent its ships")
    return int(got[1]), [int(got[2]), int(got[3])]


def expect(c, peer, forced2=False):
    """{extra k: the part count it must have} in copy c: their ship, then each Teeny Ship they bring (none if forced2)."""
    parts, teeny = sent(peer)
    return {0: parts, **({} if forced2 else {1 + n: t for n, t in enumerate(teeny) if t})}


def extras_made(c, m, want, why, skip=()):
    """The extras this copy made since mark m, by k: their address; each with its blueprint index and its ship data's parts."""
    made = {}
    for k in sorted(want):
        if k in skip:
            continue
        line = next((x for x in c.since(m[c.name]) if f"gummi flight: extra ship {k} " in x and " made: " in x), "")
        got = re.search(r"extra ship \d+ ([0-9A-F]+) made: slot (\d+), blueprint index (\d+), (\d+) parts \(its ship data (\d+)", line)
        ok = got and int(got[3]) == 3 + k and int(got[4]) == int(got[5]) == want[k]
        check(bool(ok), f"copy {c.name} {why}, extra {k} with {want[k]} parts: {line.split('gummi flight: ')[-1] or 'no made line'}")
        if got:
            made[k] = int(got[1], 16)
    extra = [x.split("gummi flight: ")[1] for x in c.since(m[c.name]) if re.search(r"extra ship (\d+) [0-9A-F]+ made", x)
             and int(re.search(r"extra ship (\d+)", x)[1]) not in want]
    check(not extra, f"copy {c.name}: no extra ship beyond those ({extra[:2]})")
    return made


def vec(c, addr):
    return struct.unpack("<3f", peek.read(c.game.h, addr, 12))


def tracks(c, peer, made):
    """Each extra's place vector next to the one it copies in the other game: their ship, their Teeny Ship of that slot."""
    p = ship(peer)
    if not p:
        return False, "no ship there"
    theirs = {0: p}
    for i in range(2):
        t = peer.game.q(p + PLAYER_TEENY + 8 * i)  # a heap address: read as is (q() adds the exe's base)
        if t:
            theirs[1 + i32(peer, t + FRIEND_SLOT)] = t
    why = []
    for k, obj in made.items():
        if k not in theirs:
            return False, f"extra {k}: no such ship there"
        a, b = vec(c, obj + OBJ_PLACE), vec(peer, theirs[k] + OBJ_PLACE)
        far = max(abs(x - y) for x, y in zip(a, b))
        why.append(f"{k}: {far:.0f}")
        if far > TRACK_NEAR:
            return False, f"extra {k} at {a[0]:.0f} {a[1]:.0f} {a[2]:.0f}, theirs {b[0]:.0f} {b[1]:.0f} {b[2]:.0f}"
    return True, "apart " + ", ".join(why)


def check_tracks(copies, made, tag):
    time.sleep(8)
    for (c, peer), lx in (((copies), 1), (copies[::-1], -1)):
        # steer the other ship off ours first: at rest an extra on our own ship would pass too
        peer.game.pad.run(["stick", str(lx), "0", "1500"])
        time.sleep(0.5)
        moved = max(abs(x - y) for x, y in zip(vec(c, ship(c) + OBJ_PLACE), vec(peer, ship(peer) + OBJ_PLACE)))
        check(moved > 3 * TRACK_NEAR, f"copy {peer.name}'s ship steered away from copy {c.name}'s ({moved:.0f} apart)")
        ok, why = tracks(c, peer, made[c.name])
        check(ok, f"copy {c.name}: the extra ships fly where copy {peer.name}'s ships fly ({why})")
        bench.screenshot(c.hwnd, os.path.join(SHOTS, f"{tag}_{c.name}.png"))


def check_volley(shooter, watcher, copies, want=True):
    """The shooter's lock-on volley: its fire reaches the watcher as their extra ship's lasers (none when want is False)."""
    m = marks(copies)
    for _ in range(4):
        shooter.game.pad.run(["hold", "cross", "2500"])  # Cross held locks the lasers on, its release fires them (MODLOG session 63)
        time.sleep(1.5)
        if logged(shooter, m[shooter.name], "we fired on sights"):
            break
    fired = logged(shooter, m[shooter.name], "we fired on sights")
    if want:
        check(fired, f"copy {shooter.name} fired a lock-on volley")
        time.sleep(1)
        line = next((x for x in watcher.since(m[watcher.name]) if "the other player's ship fired" in x), "")
        got = re.search(r"fired (\d+) lasers", line)
        check(bool(got) and int(got[1]) > 0, f"copy {watcher.name}: their extra ship fired it ({line.split('gummi flight: ')[-1] or 'no line'})")
    else:
        check(fired, f"copy {shooter.name} fired a lock-on volley")  # else 'no lasers' proves nothing
        time.sleep(1)
        check(not logged(watcher, m[watcher.name], "the other player's ship fired"), f"copy {watcher.name}: no lasers from a ship it doesn't show")


def freed(copies, m, made, why):
    for c in copies:
        for k in made[c.name]:
            until(c, m, f"the game frees the extra ship {k} ", copies, 30)
        check(True, f"copy {c.name}: {why} freed its {len(made[c.name])} extra ships")


def one_thread(copies):
    for c in copies:
        frame = next((x for x in c.since(0) if "flight frames on thread" in x), "")
        place = next((x for x in c.since(0) if "parts placed on thread" in x), "")
        check(frame and place and frame.split()[-1] == place.split()[-1], f"copy {c.name}: the swap runs on the flight's frame thread ({frame.split()[-1:]} {place.split()[-1:]})")


def info(copies):
    for c in copies:
        lines = c.since(0)
        aimed = sum(int(x) for x in re.findall(r"aimed at the other ship (\d+) of", "\n".join(lines)))
        print(f"  (info) copy {c.name}: hit effects {sum('took a hit (effect played)' in x for x in lines)}, missiles stopped near the other ship "
              f"{sum('homing stop other' in x for x in lines)}, enemy steps aimed at the other ship {aimed}, gauge built "
              f"{any('the other player' in x and 'gauge built' in x for x in lines)}", flush=True)


def flight_start(copies):
    host, friend = copies
    os.makedirs(SHOTS, exist_ok=True)
    gummi.enter(copies)
    m = marks(copies)
    gummi.scene_launch(host, friend, copies)
    scene_tips(host, friend, copies)
    return m


def run_extras(copies):
    host, friend = copies
    m = flight_start(copies)
    want = {c.name: expect(c, peer) for c, peer in (copies, copies[::-1])}
    print(f"  (the other player's ships each copy must show, k: parts: {want})", flush=True)
    made = {c.name: extras_made(c, m, want[c.name], "made") for c in copies}
    one_thread(copies)
    check_tracks(copies, made, "extras1")
    check_volley(friend, host, copies)
    check_volley(host, friend, copies)
    m = marks(copies)
    scene_pause_retry(friend, host, copies)
    freed(copies, m, made, "the pause's Retry")
    scene_tips(host, friend, copies)
    made = {c.name: extras_made(c, m, want[c.name], "made again after the Retry") for c in copies}
    check_tracks(copies, made, "extras2")
    m = marks(copies)
    wait("both ships at the goal", lambda: all(state(c) == GOAL for c in copies), FLIGHT_S, copies, step=0.5)
    for c in copies:
        press_until(c, lambda c=c: menu(c) == RESULTS, "the results list", copies, TALLY_S, 1.5)
    pick(host, friend, copies, WORLD_MAP)
    freed(copies, m, made, "the flight's end")
    wait("both on the World Map", lambda: all(in_field(c) and not ship(c) for c in copies), 60, copies, step=0.2)
    check(True, "both back on the World Map")
    info(copies)


def run_extras_fail1(copies):
    """[FORCED FAILURE CASE] copy A only: no memory for extra ship 0 (B's ship). B still shows A's ships and fires its
    volley to A (a game that doesn't show the other ship shares nothing, as at HEAD), so A gets a volley for a ship it
    doesn't have: nothing shows, no crash."""
    host, friend = copies
    m = flight_start(copies)
    until(host, m, "[FORCED] no memory for extra ship 0", copies, 20)
    check(True, f"copy {host.name}: [FORCED FAILURE CASE] no memory for their ship")
    extras_made(host, m, expect(host, friend), "made the rest", skip=(0,))
    extras_made(friend, m, expect(friend, host), "made all, not forced")
    check_volley(friend, host, copies, want=False)
    time.sleep(5)
    check(all(state(c) == FLYING for c in copies), f"both fly on without it ({row(host)}; {row(friend)})")


def run_extras_fail2(copies):
    """[FORCED FAILURE CASE] their Teeny Ships' data never arrived: only their ship is shown, and it still shares."""
    host, friend = copies
    m = flight_start(copies)
    want = {c.name: expect(c, peer, forced2=True) for c, peer in (copies, copies[::-1])}
    for c, peer in (copies, copies[::-1]):
        for n, t in enumerate(sent(peer)[1]):
            if t:
                until(c, m, f"[FORCED] the other player's Teeny Ship {n} hasn't arrived", copies, 20)
        check(True, f"copy {c.name}: [FORCED FAILURE CASE] their Teeny Ships missing at the flight's start")
    made = {c.name: extras_made(c, m, want[c.name], "made their ship only") for c in copies}
    check_tracks(copies, made, "fail2")
    check_volley(friend, host, copies)
    check(all(state(c) == FLYING for c in copies), f"both fly on ({row(host)}; {row(friend)})")


HIDDEN_Y = 30000.0  # where an extra ship with nowhere to be goes (kHiddenY)


def run_extras_alone(copies):
    """The other game closes at the tips; the one left flies alone, and the other player's ships it made are hidden."""
    host, friend = copies
    m = marks(copies)
    run_lost(copies)
    want = expect(friend, host)  # the closed copy's log is still there to read
    made = extras_made(friend, m, want, "made before the other game closed")
    time.sleep(3)
    for k, obj in made.items():
        y = vec(friend, obj + OBJ_PLACE)[1]
        check(abs(y - HIDDEN_Y) < 1, f"copy {friend.name}: extra {k} hidden below the rail (y {y:.0f})")
    bench.screenshot(friend.hwnd, os.path.join(SHOTS, f"alone_{friend.name}.png"))


LABELS = {"extras_fail1": "[FORCED FAILURE CASE: copy A has no memory for B's ship; B's Teeny Ships still show]",
          "extras_fail2": "[FORCED FAILURE CASE: their Teeny Ships' data missing; only their ship shows]",
          "down": "[TEST SETTING: ships can be shot down, HP set to 1]"}


RUNS = {"main": (run_main, []), "down": (run_down, ["KH2COOP_GOD=0"]), "lost": (run_lost, []),
        "shots": (run_shots, ["KH2COOP_GUMMI_SHIP_TEST=1"]),
        "extras": (run_extras, ["KH2COOP_GUMMI_SHIP_TEST=1"]),
        "extras_alone": (run_extras_alone, ["KH2COOP_GUMMI_SHIP_TEST=1"]),
        "extras_fail1": (run_extras_fail1, ["KH2COOP_GUMMI_SHIP_TEST=1", "A:KH2COOP_GUMMI_EXTRA_FAIL=1"]),
        "extras_fail2": (run_extras_fail2, ["KH2COOP_GUMMI_SHIP_TEST=1", "KH2COOP_GUMMI_EXTRA_FAIL=2"])}


def main():
    for name in sys.argv[1:] or ("main", "down", "lost"):  # shots needs you at the pad
        fn, extra = RUNS[name]
        if os.environ.get("GUMMI_SHIP_TEST") == "1" and "KH2COOP_GUMMI_SHIP_TEST=1" not in extra:
            extra = extra + ["KH2COOP_GUMMI_SHIP_TEST=1"]  # as players fly: the other player's ships on
        print(f"=== {name}{' (ships on)' if 'KH2COOP_GUMMI_SHIP_TEST=1' in extra else ''}", flush=True)
        if name == "shots":
            bench.HUMAN["A"] = 0
        copies = bench.launch(extra)
        print(f"pids: host {copies[0].proc.pid}, friend {copies[1].proc.pid}", flush=True)
        for c in copies:
            bench.set_title(c.hwnd, f"{c.name}: gummi {name}  {LABELS.get(name, '[normal run]')}")
        try:
            bench.both(lambda c: bench.scene.load_slot(c.game, SAVES[c.name], gummi.MAP, "the World Map"), copies)
            fn(copies)
            for c in copies:
                check(not c.crash or not c.alive(), f"copy {c.name}: no crash")
        except Failed as e:
            check(False, str(e))
            for c in copies:
                print(row(c), *[line[:150] for line in c.lines()[-12:]], sep="\n  ", flush=True)
        finally:
            bench.close(copies)
    print("PASS" if not door.FAILS else f"FAILED, {len(door.FAILS)}: " + "; ".join(door.FAILS))
    sys.exit(1 if door.FAILS else 0)


if __name__ == "__main__":
    main()
