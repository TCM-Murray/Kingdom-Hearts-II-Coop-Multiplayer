"""Bench for the Gummi flight in co-op (TODO 5.2, stage 1 item 5 of docs/GUMMI_COOP.md): save 96, route 0, Mission 1.

Usage: py tools/test_gummi_flight.py [main] [down] [lost]     (default: all three; each starts its own pair)

  main  ships locked at full HP. The tips window waits for both, in each order, and the two flights start together; a pause
        by either pauses both (pause scenes below); a Retry from the pause restarts both; the first at the results list
        waits; then only the Host's list responds: Retry restarts both, World Map takes both back.
  pause  TODO 5.2c (your picks 2026-12-16), the flight's pause shared like the field's: a pause by either opens both; each
        player's own list works (an option row flips only their own options block); the first to leave (Start) waits, the
        game paused in both and the rail still, its options still work; the other's Start lets both go; both leaving at
        once; a Retry while the other waits restarts both.
        Then the waiting player's own Retry; a quick tap (copy B frozen under 2.5 s so its pause comes late: A's second Start
        waits 'about to pause', B's pause still opens and B's Start lets both go); B in the Advice Log (menu still 0B) while
        A waits, A's Retry restarts B only once B is back in its list.
  pause_net  as pause on the usual link simulated (KH2COOP_NET_SIM=30,20,0.3,256).
  pause_nohold  [FORCED FAILURE CASE] the pause scene with KH2COOP_TEST_NO_FLIGHT_HOLD=1: the first to leave doesn't wait.
  pause_lost  the other game closes while one waits in its pause: the one left flies on alone.
  down  mortal ships (KH2COOP_GOD=0) set to HP 1 at the start, nobody steering. Both shot down: the Host picks Retry for both. Then the Host's ship is
        kept alive from outside and the Client quits through the pause while the Host is in its own (the quit waits until
        the Host leaves it, TODO 5.2c): that counts as shot down, it waits on the Game
        Over list until the Host has finished, the Host's clear counts in the Client's save (its record is wiped first, in
        memory only), and the Host picks Gummi Menu for both.
  lost  the Host's game closes while the Client is held at the tips: the Client's flight starts alone.
  silence_retry, silence_clear, silence_launch  TODO 1.455: the link goes quiet (test command 36, both games run on) while the
        Host picks Retry on the end list / the Client clears the mission alone and both leave / the Host presses Start at
        the launch. After it: both flights start over; the clear is in the Host's save; the Client's Start goes.
  The other player's ships are on, as players fly; GUMMI_SHIP_TEST=0 runs main, down or lost without them.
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
  weapons  TODO 5.2e: copy B taps its guns ~7 s while A is idle: in A, B's ships fire only then, from their own guns, turned
        as B's own (TEMP 'gummi gun' lines: C0 in A against P in B), at power 0: B hits enemies, A sends no hits; B's Teeny
        Ships fire too, each copy along B's own Teeny Ship's shots (T<slot> in B); then B's lasers. Screenshot weapons_A.png.
  treasure  TODO 5.2f, 5.2g: both saves' treasure bits wiped in memory at the Gummi menu (one bit kept); copy B fires 20 s,
        A idle; the Host's Retry; B fires to the goal: no row taken twice; both games' 'treasure this flight' lines hold
        the same carriers' bits, the kept bit in neither; a carrier spawned before the Retry spawns again after it.
  late_hit  TODO 5.53: both fire for a minute, every enemy that leaves gets one made-up hit two frames after its last step:
        all left out, no crash. late_hit_old: [FORCED FAILURE CASE] the rule of 0.1.0, which writes them (it may crash).
  treasure_fail  [FORCED FAILURE CASE] as treasure, A firing too, and A never matches B's carriers
        (A:KH2COOP_GUMMI_TREASURE_FAIL=1): each one's kill waits, then its treasure flies to A's ship; A's own kill of such
        a carrier gives orbs; no row taken twice, the same bits in both games.
  ownship  TODO 5.48: copy A flies the ship of another save and fires for 40 s, filmed (build/bench/s105_5.2h/ownship_rate<n>.mp4).
        GUMMI_SHIP_SAVE="<co-op save file>,<slot>"; KH2COOP_FRAME_RATE=1 for 60 frames a second, 2 for 120 (guessed values:
        the overlay's FPS in the film says which it was).
  ownship_alone  the same with our ship, gun and object hooks not installed: what the game does by itself.
  repick  TODO 5.2h: copy B takes the next ship in ship selection: A's flight loads B's new ship (its sum); both ships
        downed at HP 1, the Host's Gummi Menu; B goes back to the first ship: A's flight loads it again. Screenshot
        repick_A.png.

Everything is read from the logs and memory. Exit code 0 = every check passed. The real saves are never written (bench.py).
"""
import ctypes
import os
import re
import struct
import threading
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
PAUSE_OPTION = 3                      # the pause list's first option row: left / right flips byte +0 of the options block (L2383)
OPTIONS = 0x9A8790                    # -> the flight's settings and result block (L225)
PAUSE_SHOTS = os.path.join(bench.ROOT, "build", "bench", "s108_5.2c")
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


def options(c):
    return peek.read(c.game.h, q(c, OPTIONS), 3)


def flip_option(c):
    """Down to the first option row, right (flips it), then back up to Continue."""
    for _ in range(PAUSE_OPTION):
        tap(c, "down", 0.4)
    tap(c, "right", 0.6)
    for _ in range(PAUSE_OPTION):
        tap(c, "up", 0.4)


def open_both(opener, other, copies):
    m = marks(copies)
    tap(opener, "start", 0.5)
    both_menu(copies, PAUSE, "both paused")
    until(other, m, "opened our combat pause to match", copies)
    time.sleep(OPEN_S)


def scene_pause(first, second, copies, forced=False):
    """TODO 5.2c: each uses their own list; the first to leave waits; the second's leaving lets both go."""
    print(f"--- copy {first.name} pauses, copy {second.name}'s pause opens too; each uses their own list", flush=True)
    open_both(first, second, copies)
    mine, theirs = options(second), options(first)
    flip_option(second)
    check(options(second)[0] == mine[0] ^ 1 and options(first) == theirs,
          f"copy {second.name}'s option row flipped its own options only ({options(second).hex()} was {mine.hex()}; "
          f"copy {first.name} {options(first).hex()} was {theirs.hex()})")
    flip_option(second)  # back as it was
    print(f"--- copy {first.name} leaves first: it waits, both stay paused", flush=True)
    m = marks(copies)
    tap(first, "start", 0.5)
    if forced:  # the line can't come: the menus say it
        time.sleep(2)
        check(all(menu(c) == PAUSE for c in copies), f"both still paused ({row(first)}; {row(second)})")
        return
    until(first, m, "our Continue waits: the other player is still in their pause", copies)
    before = [progress(c) for c in copies]
    time.sleep(2)
    check(all(menu(c) == PAUSE for c in copies), f"both still paused ({row(first)}; {row(second)})")
    check(before == [progress(c) for c in copies], "the rail stands still in both games")
    for c in copies:  # what each player sees while one waits (the waiting line: your look)
        bench.screenshot(c.hwnd, os.path.join(PAUSE_SHOTS, f"waits_{first.name}_{c.name}.png"))
    mine = options(first)
    flip_option(first)
    check(options(first)[0] == mine[0] ^ 1, f"copy {first.name}'s options still work while it waits")
    flip_option(first)
    tap(first, "cross", 0.5)  # Continue again: still held
    check(menu(first) == PAUSE, f"copy {first.name}'s Continue is still held ({row(first)})")
    print(f"--- copy {second.name} leaves: both fly on", flush=True)
    tap(second, "start", 0.5)
    both_menu(copies, NO_MENU, "both unpaused")
    until(first, m, "our Continue goes ahead", copies)
    check(True, f"copy {first.name} went on once copy {second.name} left")
    until(first, m, "the Continue row has its label back", copies)
    check(logged(first, m[first.name], "the Continue row reads our waiting line"), f"copy {first.name} showed the waiting line, then its label came back")
    time.sleep(2)
    check(all(state(c) == FLYING for c in copies), "both fly on")


def scene_leave_both(opener, other, copies):
    print(f"--- copy {opener.name} pauses; both press Start at once", flush=True)
    open_both(opener, other, copies)
    threads = [threading.Thread(target=tap, args=(c, "start", 0.1)) for c in copies]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    both_menu(copies, NO_MENU, "both unpaused after leaving at once")
    time.sleep(2)
    check(all(state(c) == FLYING for c in copies), "both fly on after leaving at once")


def scene_retry_waiting(waiter, retrier, copies):
    print(f"--- copy {waiter.name} waits in its pause; copy {retrier.name} picks Retry: both restart", flush=True)
    open_both(retrier, waiter, copies)
    m = marks(copies)
    tap(waiter, "start", 0.5)
    until(waiter, m, "our Continue waits", copies)
    tap(retrier, "down", 0.6)
    tap(retrier, "cross", 0.3)
    until(retrier, m, "our Retry from the pause", copies)
    restarted(copies, "a Retry while the other waited restarted both")


def scene_own_retry(waiter, other, copies):
    print(f"--- copy {waiter.name} waits in its pause, then picks Retry itself: both restart", flush=True)
    open_both(other, waiter, copies)
    m = marks(copies)
    tap(waiter, "start", 0.5)
    until(waiter, m, "our Continue waits", copies)
    tap(waiter, "down", 0.6)
    tap(waiter, "cross", 0.3)
    until(waiter, m, "our Retry from the pause", copies)
    restarted(copies, "the waiting player's own Retry restarted both")
    check(logged(waiter, m[waiter.name], "the Continue row has its label back"), f"copy {waiter.name}'s Continue label came back at its Retry")


def scene_quick_tap(opener, late, copies):
    """The other's pause comes late (its game frozen under 2.5 s): the opener's second Start waits for it all the same."""
    print(f"--- copy {opener.name} taps Start twice while copy {late.name}'s game is frozen: it waits for {late.name}'s pause", flush=True)
    k32, nt = ctypes.windll.kernel32, ctypes.windll.ntdll
    k32.OpenProcess.restype = ctypes.c_void_p
    h = k32.OpenProcess(0x0800, False, late.proc.pid)  # PROCESS_SUSPEND_RESUME
    check(bool(h), f"copy {late.name} can be frozen")
    if not h:
        return
    m = marks(copies)
    nt.NtSuspendProcess(ctypes.c_void_p(h))
    waits = "our Continue waits: the other player is about to pause"
    try:  # frozen under 2.5 s: the link calls a game gone after 3 s, which would let the opener go
        end = time.time() + 1.8
        tap(opener, "start", 0.6)
        while not logged(opener, m[opener.name], waits) and time.time() < end and menu(opener) == PAUSE:
            tap(opener, "start", 0.3)  # the list may not take a press while it opens; never one that would open it again
    finally:
        nt.NtResumeProcess(ctypes.c_void_p(h))
        k32.CloseHandle(ctypes.c_void_p(h))
    check(logged(opener, m[opener.name], waits), f"copy {opener.name}'s second Start waited for the late pause")
    until(late, m, "opened our combat pause to match", copies)
    time.sleep(1.5)
    check(all(menu(c) == PAUSE for c in copies) and not logged(opener, m[opener.name], "our Continue goes ahead"),
          f"the late pause opened and copy {opener.name} still waits ({row(opener)}; {row(late)})")
    tap(late, "start", 0.5)
    both_menu(copies, NO_MENU, "both unpaused after the late pause")
    until(opener, m, "our Continue goes ahead", copies)
    check(True, f"copy {late.name}'s Start let both go")


def scene_advice_log(reader, retrier, copies):
    print(f"--- copy {reader.name} reads the Advice Log while copy {retrier.name} waits, then picks Retry", flush=True)
    open_both(retrier, reader, copies)
    for _ in range(2):
        tap(reader, "down", 0.4)
    tap(reader, "cross", 1.5)
    check(menu(reader) == PAUSE, f"copy {reader.name}'s menu byte still reads the pause in the Advice Log ({row(reader)})")
    bench.screenshot(reader.hwnd, os.path.join(PAUSE_SHOTS, f"advice_{reader.name}.png"))
    m = marks(copies)
    tap(retrier, "start", 0.5)
    until(retrier, m, "our Continue waits: the other player is still in their pause", copies)
    tap(retrier, "down", 0.6)
    tap(retrier, "cross", 0.3)
    until(retrier, m, "our Retry from the pause", copies)
    time.sleep(2)
    check(menu(reader) == PAUSE and state(retrier) == STARTING,
          f"copy {reader.name} still reads, copy {retrier.name} at the tips ({row(reader)}; {row(retrier)})")
    tap(reader, "circle", 1)  # the Advice Log closes on cancel
    restarted(copies, f"the Retry reached copy {reader.name} once it was back in its list")


def run_pause(copies, forced=False):
    host, friend = copies
    gummi.enter(copies)
    gummi.scene_launch(host, friend, copies)
    scene_tips(host, friend, copies)
    if forced:
        check(all(logged(c, 0, "TEST (KH2COOP_TEST_NO_FLIGHT_HOLD=1)") for c in copies), "[FORCED FAILURE CASE] its setting took")
        scene_pause(host, friend, copies, forced)
        return
    scene_pause(host, friend, copies)
    scene_pause(friend, host, copies)
    scene_leave_both(host, friend, copies)
    scene_retry_waiting(host, friend, copies)
    scene_tips(host, friend, copies)
    scene_own_retry(friend, host, copies)
    scene_tips(friend, host, copies)
    scene_quick_tap(host, friend, copies)
    scene_advice_log(friend, host, copies)


def run_pause_lost(copies):
    host, friend = copies
    gummi.enter(copies)
    gummi.scene_launch(host, friend, copies)
    scene_tips(host, friend, copies)
    print("--- the Host's game closes while the Client waits in its pause: the Client flies on alone", flush=True)
    open_both(friend, host, copies)
    m = marks(copies)
    tap(friend, "start", 0.5)
    until(friend, m, "our Continue waits", copies)
    host.proc.kill()
    wait("the Client's pause to let it go", lambda: menu(friend) == NO_MENU, LINK_GONE_S + 10, [friend], step=0.2)
    until(friend, m, "our Continue goes ahead", [friend])
    time.sleep(2)
    check(state(friend) == FLYING, f"the Client flies on alone ({row(friend)})")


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
    until(quitter, m, "our quit waits: the other player is still in their pause", copies)
    time.sleep(1)
    check(state(quitter) != SHOT_DOWN and all(menu(c) == PAUSE for c in copies), f"the quit waits, both paused ({row(quitter)})")
    tap(other, "start", 0.5)
    both_menu(copies, NO_MENU, "both unpaused")
    until(quitter, m, "our quit goes ahead", copies)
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
    bench.screenshot(friend.hwnd, os.path.join(PAUSE_SHOTS, f"gameover_{friend.name}.png"))  # built from the pool after a label swap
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


def silence(copies, seconds):
    for c in copies:
        bench.debug(c.name, 36, int(seconds * 1000))
    return time.time()


def run_silence_retry(copies):
    """The Host picks Retry in the 5th second of a silence: its pick is never sent."""
    host, friend = copies
    gummi.enter(copies)
    gummi.scene_launch(host, friend, copies)
    scene_tips(host, friend, copies)
    for c in copies:
        write_mem(c, ship(c) + SHIP_HP, struct.pack("<f", 1.0))
    wait("both ships shot down", lambda: all(state(c) == SHOT_DOWN for c in copies), FLIGHT_S, copies, step=0.5)
    both_menu(copies, GAME_OVER, "both on the Game Over list", 20)
    time.sleep(OPEN_S)
    print("--- 8 s of silence; the Host picks Retry in the 5th", flush=True)
    m = marks(copies)
    at = silence(copies, 8)
    time.sleep(4.5)
    tap(host, "cross", 0.3)
    wait("the Host back at the tips", lambda: state(host) == STARTING and menu(host) == NO_MENU, 3.2, copies, step=0.05)
    check(menu(friend) == GAME_OVER, f"the Client is still on its list ({time.time() - at:.1f} s into the silence)")
    check(not logged(host, m[host.name], "the Host's pick is item"), "the Host's Retry was never sent")
    restarted(copies, "the Client's flight started over too")
    scene_tips(host, friend, copies)


def run_silence_clear(copies):
    """The Host is down and leaves its list, and the Client clears the mission, all in a silence."""
    host, friend = copies
    gummi.enter(copies)
    gummi.scene_launch(host, friend, copies)
    scene_tips(host, friend, copies)
    forget_clear(host)
    check(not clear_counted(host), "the Host's record starts wiped")
    scene_quit(host, friend, copies)
    keep_alive(friend, lambda: menu(host) == GAME_OVER, "the Host's Game Over list", copies)
    keep_alive(friend, lambda: state(friend) == GOAL, "the Client's goal", copies)
    print("--- silence from the Client's goal until both have left their lists", flush=True)
    m = marks(copies)
    silence(copies, 90)
    press_until(friend, lambda: menu(friend) == RESULTS, "the results list", copies, TALLY_S, 1.5)
    time.sleep(OPEN_S + 3)
    for c in (host, friend):
        for _ in range(WORLD_MAP):
            tap(c, "down", 0.6)
        tap(c, "cross", 0.3)
    wait("both on the World Map", lambda: all(in_field(c) and not ship(c) for c in copies), 60, copies, step=0.2)
    check(not clear_counted(host) and not logged(host, m[host.name], "the other player cleared the mission"),
          "the Host was never told of the clear")
    silence(copies, 0.1)
    wait("the clear in the Host's save", lambda: clear_counted(host), 30, copies, step=0.2)
    check(True, "the Client's clear counts in the Host's save")
    until(friend, m, "the host's save has our Gummi clear", copies)


def run_silence_launch(copies):
    """The Host presses Start in the 5th second of a silence at the launch: it flies off alone."""
    host, friend = copies
    gummi.enter(copies)
    m = marks(copies)
    tap(friend, "cross")
    gummi.said(host, m, "Client ready for the mission", copies)
    gummi.open_list(host, copies)
    m = marks(copies)
    gummi.pick(host, 1)
    gummi.both_in_ships(host, copies, m)
    gummi.to_launch(copies)
    print("--- 8 s of silence; the Host presses Start in the 5th, the Client after it", flush=True)
    m = marks(copies)
    at = silence(copies, 8)
    time.sleep(4.5)
    tap(host, "cross", 0.3)
    until(host, m, "the silence is over", copies)
    check(not logged(host, m[host.name], "our launch Start is held"), "the Host's Start went alone")
    keep = 40 - (time.time() - at)
    wait("the Host's flight at its tips", lambda: ship(host) and state(host) == STARTING, keep, copies, step=0.2)
    time.sleep(1)
    tap(friend, "cross")
    until(friend, m, "both pressed Start: the launch goes", copies)
    wait("the Client's flight at its tips", lambda: ship(friend) and state(friend) == STARTING, 60, copies, step=0.2)
    scene_tips(host, friend, copies)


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


TREASURE_BITS, TREASURE_WORDS = 0x9BA810, 18  # the save's treasure bits, set only at the results (L2371)
TAKEN_ROWS, TAKEN_COUNT = 0xAF5330, 0xAF5730  # this flight's taken treasure: row pointers, then their count (L2371)
HAD_BIT = 18 * 32 - 1  # set before the flight in both saves: it must never show as taken in it


def stamp(line):
    """A log line's time in seconds of the day (both copies log this PC's clock)."""
    h, m, sec = line[:12].split(":")
    return int(h) * 3600 + int(m) * 60 + float(sec)


LASER_KIND = "46"  # the lasers' aim lines on save 93's ships (their release at 'we fired on sights'); the rest are the guns
FIRE_TAPS = ["tap", "cross"] * 15  # ~3.75 s: each tap fires every gun once; a Cross hold runs the lock-on, no guns (session 105)


def gun_lines(c, mark, who):
    """TEMP 'gummi gun' lines since mark of P (our guns), T<slot> (our Teeny Ships') or C<k> (the other player's extra ship k), lasers left out:
    (time, flags, power, direction)."""
    out = []
    for x in c.since(mark):
        if f"kind {LASER_KIND} " in x:
            continue
        g = re.search(rf"gummi gun {who} \S+ owner \S+ kind \w+ group \d+ flags ([0-9A-F]+) power (-?\d+) view -?\d+ start \S+ \S+ \S+ dir (\S+) (\S+) (\S+)", x)
        if g:
            out.append((stamp(x), int(g[1], 16), int(g[2]), tuple(float(v) for v in g.groups()[2:5])))
    return out


def stat(c, name):
    """A count of this copy's last enemy stats line ('hits sent', 'kills sent'); None before the first."""
    line = next((x for x in reversed(c.since(0)) if "hits sent" in x), "")
    g = re.search(rf"{name} (\d+)", line)
    return int(g[1]) if g else None


def run_weapons(copies):
    host, friend = copies
    flight_start(copies)
    m = marks(copies)
    time.sleep(3)
    check(not gun_lines(host, m[host.name], "C0"), "copy A: B's ship doesn't fire while B doesn't")
    print("--- copy B taps Cross 7 s (its guns); copy A is idle", flush=True)
    m = marks(copies)
    a_hits, b_hits, b_kills = stat(host, "hits sent") or 0, stat(friend, "hits sent") or 0, stat(friend, "kills sent") or 0
    friend.game.pad.run(FIRE_TAPS)
    bench.screenshot(host.hwnd, os.path.join(SHOTS, f"weapons_{host.name}.png"))
    friend.game.pad.run(FIRE_TAPS)
    time.sleep(12)  # past the stats line (every 10 s)
    theirs, own = gun_lines(host, m[host.name], "C0"), gun_lines(friend, m[friend.name], "P")
    check(len(own) > 0, f"copy B fired ({len(own)} shots aimed)")
    check(len(theirs) > 0, f"copy A: copy B's ship fired here ({len(theirs)} shots aimed)")
    if theirs and own:
        check(theirs[-1][0] <= own[-1][0] + 0.3, f"copy A: B's ship stopped with B (last shot {theirs[-1][0] - own[-1][0]:+.2f} s after B's)")
        mine_flags = {f & 0x500 for _, f, _, _ in own}
        check({f & 0x500 for _, f, _, _ in theirs} <= mine_flags, f"copy A: its shots turned as B's own guns' (flags {sorted(mine_flags)})")
        a, b = ([sum(d[i] for _, _, _, d in xs) / len(xs) for i in range(3)] for xs in (theirs, own))
        apart = max(abs(x - y) for x, y in zip(a, b))
        check(apart < 0.1, f"copy A: they fly as copy B's own (mean direction {a[0]:.3f} {a[1]:.3f} {a[2]:.3f}, B's {b[0]:.3f} {b[1]:.3f} {b[2]:.3f})")
    teeny = gun_lines(host, m[host.name], "C1") + gun_lines(host, m[host.name], "C2")
    check(all(p == 0 for _, _, p, _ in theirs + teeny), "copy A: every shot of B's ships at power 0")
    b_after = (stat(friend, "hits sent") or 0) + (stat(friend, "kills sent") or 0)
    check(b_after > b_hits + b_kills, f"copy B hit enemies meanwhile (hits and kills sent {b_hits + b_kills}, then {b_after})")
    check((stat(host, "hits sent") or 0) == a_hits, f"copy A: no hits sent while idle ({a_hits}, then {stat(host, 'hits sent')})")
    if any(sent(friend)[1]):
        check(len(teeny) > 0, f"copy A: B's Teeny Ships fired too ({len(teeny)} shots aimed; none = their guns don't fire, or they carry none)")
        for k in (1, 2):  # extra k copies B's Teeny Ship slot k - 1
            copy, real = gun_lines(host, m[host.name], f"C{k}"), gun_lines(friend, m[friend.name], f"T{k - 1}")
            if not real:
                continue
            a, b = ([sum(d[i] for _, _, _, d in xs) / len(xs) for i in range(3)] for xs in (copy or [(0, 0, 0, (9, 9, 9))], real))
            apart = max(abs(x - y) for x, y in zip(a, b))
            check(apart < 0.1, f"copy A: B's Teeny Ship {k}'s shots fly as B's own ({len(copy)} shots, mean direction {a[0]:.3f} {a[1]:.3f} {a[2]:.3f}, "
                               f"B's {len(real)}: {b[0]:.3f} {b[1]:.3f} {b[2]:.3f})")
    check_volley(friend, host, copies)
    time.sleep(2)
    print(f"--- {hits(host)}; {hits(friend)}", flush=True)
    check(all(state(c) == FLYING for c in copies), f"both fly on ({row(host)}; {row(friend)})")


def carriers_taken(c, mark):
    """The carrier rows' bits of this copy's last 'treasure this flight' line since mark, and all its bits."""
    line = next((x for x in reversed(c.since(mark)) if "treasure this flight:" in x), "")
    if not line:
        raise Failed(f"copy {c.name} logged no 'treasure this flight' line")
    rows = [tuple(int(v, 16) if i == 1 else int(v) for i, v in enumerate(g)) for g in re.findall(r" (\d+)/([0-9A-F]+)/(\d+)", line)]
    return sorted(b for b, _, carrier in rows if carrier), sorted(b for b, _, _ in rows)


def taken_twice(c):
    """Rows in this copy's taken list more than once (the list lasts until the next flight's start)."""
    n = i32(c, c.game.base + TAKEN_COUNT)
    check(0 <= n <= 128, f"copy {c.name}: {n} treasure taken this flight")
    rows = struct.unpack(f"<{n}Q", peek.read(c.game.h, c.game.base + TAKEN_ROWS, 8 * n)) if n else ()
    return sorted({r for r in rows if rows.count(r) > 1})


def fire_until(c, done, copies, also=None):
    """c taps its guns in ~4 s strokes until done; also, if given, taps them at the same time."""
    end = time.time() + FLIGHT_S
    while not done() and time.time() < end and not any(x.crash for x in copies):
        other = threading.Thread(target=also.game.pad.run, args=(FIRE_TAPS,)) if also else None
        if other:
            other.start()
        c.game.pad.run(FIRE_TAPS)
        if other:
            other.join()


def run_treasure(copies, forced=False):
    host, friend = copies
    os.makedirs(SHOTS, exist_ok=True)
    gummi.enter(copies)
    had = bytes(4 * (TREASURE_WORDS - 1)) + struct.pack("<I", 1 << (HAD_BIT % 32))
    for c in copies:  # memory only (the real saves are never written): no treasure had yet in either save, but one bit
        write_mem(c, c.game.base + TREASURE_BITS, had)
    check(True, f"both saves' treasure bits wiped in memory, bit {HAD_BIT} kept")
    m = marks(copies)
    gummi.scene_launch(host, friend, copies)
    scene_tips(host, friend, copies)
    if forced:
        check(logged(host, 0, "their kills' treasure shared (forced failure case 1)"), "copy A: [FORCED FAILURE CASE] its setting took")  # logged at install
    print("--- copy B fires 20 s; copy A is idle; then the Host's Retry", flush=True)
    end = time.time() + 20
    fire_until(friend, lambda: time.time() > end, copies)  # A idle in both: firing, A shoots the carriers itself first
    first = [re.search(r"carrier (\d+)", x)[1] for x in host.since(m[host.name]) if "its treasure (carrier" in x]
    scene_pause_retry(host, friend, copies)
    scene_tips(friend, host, copies)
    m = marks(copies)
    print("--- copy B fires to the goal", flush=True)
    fire_until(friend, lambda: state(friend) != FLYING, copies)
    wait("both ships at the goal", lambda: all(state(c) == GOAL for c in copies), FLIGHT_S, copies, step=0.5)
    for c in copies:
        twice = taken_twice(c)
        check(not twice, f"copy {c.name}: no treasure taken twice ({[hex(r) for r in twice]})")
    scene_goal(friend, host, copies)
    pick(host, friend, copies, WORLD_MAP)
    wait("both on the World Map", lambda: all(in_field(c) and not ship(c) for c in copies), 60, copies, step=0.2)
    time.sleep(1)
    (a, a_all), (b, b_all) = carriers_taken(host, m[host.name]), carriers_taken(friend, m[friend.name])
    spawned = [x for x in host.since(m[host.name]) if "its treasure (carrier" in x]
    fallback = [x for x in host.since(m[host.name]) if "never matched here: its treasure comes to our ship" in x]
    again = {re.search(r"carrier (\d+)", x)[1] for x in spawned}
    check(len(b) > 0, f"copy B took carriers' treasure in the retried flight ({b})")
    check(a == b, f"copy A took the same carriers' treasure ({a})")
    check(HAD_BIT not in a_all + b_all, f"bit {HAD_BIT}, had before, isn't counted as taken")
    if first:
        check(bool(again & set(first)), f"copy A: a carrier spawned before the Retry spawned again after it ({sorted(first)} then {sorted(again)})")
    if forced:
        check(len(fallback) > 0, f"copy A: [FORCED FAILURE CASE] {len(fallback)} of B's carriers never matched; their treasure flew to A's ship")
        print(f"  (info) copy A: our own kills of a carrier already spawned: {sum('orbs instead' in x for x in host.since(m[host.name]))}", flush=True)
    else:
        check(len(spawned) > len(fallback), f"copy A: B's kills spawned their treasure here ({len(spawned)}, {len(fallback)} of them at the ship)")


def launch_picking(host, friend, copies, button):
    """gummi.scene_launch, with the Client moving one ship along in ship selection first."""
    real = gummi.to_launch

    def picking(cs):
        tap(friend, button, 1.0)
        real(cs)
    gummi.to_launch = picking
    try:
        gummi.scene_launch(host, friend, copies)
    finally:
        gummi.to_launch = real


def last_sum(c, text, mark=0):
    line = next((x for x in reversed(c.since(mark)) if text in x), "")
    g = re.search(r"sum ([0-9A-F]+)", line)
    return g[1] if g else None


def run_repick(copies):
    host, friend = copies
    os.makedirs(SHOTS, exist_ok=True)
    gummi.enter(copies)
    print("--- copy B takes the next ship", flush=True)
    m = marks(copies)
    launch_picking(host, friend, copies, "right")
    scene_tips(host, friend, copies)
    mine, theirs = last_sum(host, "our ships sent"), last_sum(friend, "our ships sent")
    check(theirs and theirs != mine, f"copy B flies another ship than copy A (B {theirs}, A {mine}; the same means save 93 has one ship)")
    check(last_sum(host, "loaded for this flight", m[host.name]) == theirs, "copy A's flight loaded B's new ship")
    extras_made(host, m, expect(host, friend), "made B's new ship")
    time.sleep(4)
    bench.screenshot(host.hwnd, os.path.join(SHOTS, f"repick_{host.name}.png"))
    print("--- both ships down at HP 1; the Host's Gummi Menu; copy B picks another ship", flush=True)
    for c in copies:
        p = ship(c)
        check(bool(p), f"copy {c.name}: a ship to weaken")
        write_mem(c, p + SHIP_HP, struct.pack("<f", 1.0))
    m = marks(copies)
    wait("both ships shot down", lambda: all(state(c) == SHOT_DOWN for c in copies), FLIGHT_S, copies, step=0.5)
    both_menu(copies, GAME_OVER, "both on the Game Over list", 20)
    until(friend, m, "waiting for the Host's pick", copies)
    client_inert(friend)
    pick(host, friend, copies, GUMMI_MENU)
    wait("both on the Gummi menu", lambda: all(screen(c) == "top" for c in copies), 40, copies, step=0.2)
    m = marks(copies)
    launch_picking(host, friend, copies, "left")
    scene_tips(host, friend, copies)
    again = last_sum(friend, "our ships sent")
    # the list's cursor doesn't come back where it was after a Game Over (one step left wrapped to the last ship): any other ship counts
    check(again and again != theirs, f"copy B picked another ship again ({theirs} then {again})")
    check(last_sum(host, "loaded for this flight", m[host.name]) == again, "copy A's flight loaded B's new pick")
    extras_made(host, m, expect(host, friend), "made B's ship again")


LOCKON, LOCKON_BYTES, SIGHT_BYTES = 0xB90, 0x720, 0x38  # gb::LOCKON in gb::PLAYER: 32 sights from +8, state +0x708, count +0x71C
SIGHT_PLACE, SIGHT_TARGET, SIGHT_GROUP, SIGHT_STATE = 0x08, 0x18, 0x30, 0x34
ENEMY_NEAR, ENEMY_FLAGS = 0x468, 0x358  # what the target picker sorts by (f32) and the flags whose bit 1 it needs (L2377)


def sights(c):
    """The lock-on's state and its busy sights: (index, state, target, group, place)."""
    p = ship(c)
    if not p:
        return None, ()
    raw = peek.read(c.game.h, p + LOCKON, LOCKON_BYTES)
    n = max(0, min(32, struct.unpack_from("<i", raw, 0x71C)[0]))
    busy = []
    for i in range(n):
        o = 8 + i * SIGHT_BYTES
        st = struct.unpack_from("<i", raw, o + SIGHT_STATE)[0]
        if st:
            busy.append((i, st, struct.unpack_from("<Q", raw, o + SIGHT_TARGET)[0], struct.unpack_from("<i", raw, o + SIGHT_GROUP)[0],
                         struct.unpack_from("<3f", raw, o + SIGHT_PLACE)))
    return struct.unpack_from("<i", raw, 0x708)[0], tuple(busy)


def run_lasers_start(copies):
    """Measuring run (your report 2026-12-15): what B's lock-on holds around one 100 ms Cross tap 3 s into the flight."""
    host, friend = copies
    flight_start(copies)
    seen, timeline, stop = {}, [], threading.Event()
    t0 = time.time()

    def poll():
        last = None
        while not stop.is_set():
            try:  # a sample whose read fails (a target freed meanwhile) is skipped, not the whole run
                st, busy = sights(friend)
                key = (st, tuple((i, s, t) for i, s, t, _, _ in busy))
                if key != last:
                    timeline.append((time.time(), st, busy))
                    last = key
                for _, _, t, g, place in busy:
                    if t and t not in seen:
                        near = struct.unpack("<f", peek.read(friend.game.h, t + ENEMY_NEAR, 4))[0]
                        seen[t] = (time.time(), g, place, near, i32(friend, t + ENEMY_FLAGS), vec(friend, t + OBJ_PLACE),
                                   vec(friend, ship(friend) + OBJ_PLACE))
            except Exception:
                pass
            time.sleep(0.002)
    poller = threading.Thread(target=poll)
    poller.start()
    try:
        time.sleep(3)
        tap_at = time.time()
        print(f"--- copy B taps Cross once (100 ms) at epoch {tap_at:.3f}", flush=True)
        friend.game.pad.run(["tap", "cross"])
        time.sleep(3)
    finally:
        stop.set()
        poller.join()
    for t, st, busy in timeline:
        print(f"  (info) {t - tap_at:+.3f} s lock-on state {st}: " + (", ".join(f"sight {i} state {s} target {g:X}" for i, s, g, _, _ in busy) or "no busy sight"))
    for g, (t, group, place, near, flags, own, ours) in seen.items():
        print(f"  (info) target {g:X} first held {t - tap_at:+.3f} s, group {group}, sight place {place[0]:.0f} {place[1]:.0f} {place[2]:.0f}, "
              f"+0x468 {near:.1f}, +0x358 bit 1 {flags >> 1 & 1}, its +0x08 {own[0]:.0f} {own[1]:.0f} {own[2]:.0f}, our ship's {ours[0]:.0f} {ours[1]:.0f} {ours[2]:.0f}")
    check(any(st for _, st, _ in timeline), f"copy B's lock-on was read ({len(timeline)} changes, {len(seen)} targets)")
    check(all(state(c) == FLYING for c in copies), f"both fly on ({row(host)}; {row(friend)})")


def hits(c):
    return (f"copy {c.name}: hits sent {stat(c, 'hits sent')}, the other's done here {stat(c, r'hits sent [0-9]+, done here')}, not found "
            f"{stat(c, r'done here [0-9]+, not found')} (enemy just gone {stat(c, r'[(]just gone')})")


def run_late_hit(copies, forced=False):
    m = flight_start(copies)
    print("--- both tap Cross for about a minute; every enemy that leaves gets one made-up hit two frames late", flush=True)
    end = time.time() + 60
    while time.time() < end and not any(c.crash for c in copies):
        bench.both(lambda c: c.game.pad.run(FIRE_TAPS), copies)
        for c in copies:
            c.lines()
    time.sleep(12)  # past the stats line
    for c in copies:
        late = [l for l in c.since(m[c.name]) if "gummi flight: a hit on" in l]
        written = [l for l in late if "WRITTEN" in l]
        print(f"--- {hits(c)}; late hits logged {len(late)}, written {len(written)}", flush=True)
        if late:
            print("    " + late[0][13:190], flush=True)
        if forced:
            print(f"    copy {c.name}: {'CRASHED: ' + str(c.crash)[:120] if c.crash else 'no crash'}", flush=True)
        else:
            check(bool(late) and not written, f"copy {c.name}: every late hit was left out")
    if forced:
        check(any(c.crash or any("WRITTEN" in l for l in c.since(m[c.name])) for c in copies),
              "[FORCED FAILURE CASE]: the old rule wrote a late hit into an enemy that was gone, or crashed a game")


LABELS = {**{f"big_enemy{r}": "[normal run]  [TEST SETTING: every mission opened in memory]" for r in (2, 3)},
          **{f"big_enemy{r}_old": "[FORCED FAILURE CASE: 0.1.1, big enemies may freeze and leave in the Client's game]" for r in (2, 3)},
          "late_hit": "[normal run]  [TEST SETTING: a late hit made up for every enemy that leaves]",
          "late_hit_old": "[FORCED FAILURE CASE: 0.1.0's rule, late hits are written into enemies that are gone]",
          "extras_fail1": "[FORCED FAILURE CASE: copy A has no memory for B's ship; B's Teeny Ships still show]",
          "extras_fail2": "[FORCED FAILURE CASE: their Teeny Ships' data missing; only their ship shows]",
          "down": "[TEST SETTING: ships can be shot down, HP set to 1]",
          "treasure": "[TEST SETTING: treasure bits wiped in memory]",
          "treasure_fail": "[FORCED FAILURE CASE: copy A never matches B's carriers; their treasure flies to A's ship]",
          "repick": "[TEST SETTING: ships can be shot down, HP set to 1]",
          "lasers_start": "[TEST SETTING: measuring run, B taps Cross once 3 s into the flight]",
          "pause_nohold": "[FORCED FAILURE CASE: KH2COOP_TEST_NO_FLIGHT_HOLD=1, leaving the pause never waits]",
          "pause_net": "[normal run]  [TEST SETTING: the usual link simulated, KH2COOP_NET_SIM=30,20,0.3,256]",
          "silence_retry": "[TEST SETTING: the connection goes quiet for 8 s; ships can be shot down, HP set to 1]",
          "silence_clear": "[TEST SETTING: the connection goes quiet from the Client's goal until both have left the mission]",
          "silence_launch": "[TEST SETTING: the connection goes quiet for 8 s at the launch]",
          "pause_lost": "[normal run]  [TEST SETTING: the Host's game is closed while the Client waits]"}


OWN_SHIP_SAVE = os.environ.get("GUMMI_SHIP_SAVE", "")  # "<co-op save file>,<slot>"


def run_ownship(copies, alone=False):
    """TODO 5.48: copy A flies the custom ship of another save (GUMMI_SHIP_SAVE) on route GUMMI_SHIP_ROUTE (4: the mission of
    the report) and fires for 40 s, filmed at 60 a second. Fails if another ship or route flew."""
    import coop_save_diff
    import test_extra_copy as extra
    from test_gummi_door import WORLD_MENU
    path, slot = OWN_SHIP_SAVE.rsplit(",", 1)
    rec, route = coop_save_diff.records(path)[int(slot)], int(os.environ.get("GUMMI_SHIP_ROUTE", "4"))
    ship_data = rec[0x5700:0x5F00]  # the save's custom ship, as exe+0x9A8880 holds it once picked (F1569)
    host, friend = copies
    for c in copies:  # the missions open in that save, in memory only
        extra.write_mem(c, c.game.base + 0x9A98B0 + 0x100E0, rec[0x100E0:0x10E60])
    real_proceed, real_launch = gummi.door.proceed, gummi.to_launch

    def proceed(c, cs):  # the key door under the ship, taken as route's
        c.game.pad.run(["tap", "triangle"])
        wait(f"copy {c.name}'s World Menu", lambda: gummi.door.q(c, WORLD_MENU), 10, cs, step=0.1)
        time.sleep(0.7)
        extra.write_mem(c, gummi.door.q(c, WORLD_MENU) + 0x350, struct.pack("<i", route + 1))
        c.game.pad.run(["tap", "cross"])

    def to_launch(cs):
        real_launch(cs)
        extra.write_mem(host, host.game.base + 0x9A8880, ship_data)
        time.sleep(0.5)

    gummi.door.proceed, gummi.to_launch = proceed, to_launch
    try:
        flight_start(copies)
    finally:
        gummi.door.proceed, gummi.to_launch = real_proceed, real_launch
    check(peek.read(host.game.h, host.game.base + 0x9A8880, len(ship_data)) == ship_data, "copy A flies the save's custom ship")
    check(gummi.u32(host, 0x9A8788) == route, f"route {gummi.u32(host, 0x9A8788)} is flown")
    rate = os.environ.get("KH2COOP_FRAME_RATE", "0") + ("_alone" if alone else "")
    os.makedirs(SHOTS, exist_ok=True)
    film = extra.record_window(host, os.path.join(SHOTS, f"ownship_rate{rate}.mp4"), 40, 60)
    end = time.time() + 40
    while time.time() < end and state(host) == FLYING:
        for _ in range(12):
            host.game.pad.run(["tap", "cross", "wait", "60"])
        host.game.pad.run(["tap", "square", "wait", "300"])
        host.game.pad.run(["hold", "cross", "1200", "wait", "400"])
    film.wait(60)
    check(all(c.alive() for c in copies), f"filmed at frame rate setting {rate}")


FIRST_ENEMY, NEXT_ENEMY, STRONG_HP = 0xAF7618, 0x474, 3000  # -> the enemies' list; the next one's handle; gummi_flight.cpp's kStrongHp


def big_enemies(c):
    """The enemies in this copy's list that had STRONG_HP or more: [(address, kind, age, hp, motion, along its path or None, place)]."""
    out, e = [], q(c, FIRST_ENEMY)
    while e and len(out) < 200:
        try:
            b = peek.read(c.game.h, e, 0x478)
            kind = struct.unpack("<i", peek.read(c.game.h, struct.unpack_from("<Q", b, 0x238)[0], 4))[0]
            path = struct.unpack_from("<Q", b, 0x460)[0]
            along = struct.unpack("<f", peek.read(c.game.h, path + 0x1C, 4))[0] if path else None
        except OSError:
            break
        out.append((e, kind, struct.unpack_from("<f", b, 0xB0)[0], struct.unpack_from("<i", b, 0x450)[0],
                    struct.unpack_from("<i", b, 0xD4)[0], along, struct.unpack_from("<3f", b, 8)))
        e = bench.decode(c, struct.unpack_from("<I", b, NEXT_ENEMY)[0]) if struct.unpack_from("<I", b, NEXT_ENEMY)[0] else 0
    return out


def watch_big(c, seen, stop, t0):
    """Until stop: this copy's strong enemies, {(kind, place in that kind's order): [(s, hp, motion, along)]}."""
    known, count = {}, {}
    while not stop.is_set():
        for e, kind, age, hp, motion, along, _ in big_enemies(c):
            was = known.get(e)
            if not was or was[0] != kind or age < was[1]:
                if hp < STRONG_HP:
                    continue
                was = known[e] = [kind, age, count.get(kind, 0)]
                count[kind] = was[2] + 1
            was[1] = age
            seen.setdefault((kind, was[2]), []).append((time.time() - t0, hp, motion, along))
        time.sleep(0.05)


def stuck_hits(lines):
    """Seconds in which a big enemy counted a hit on nearly every step while its HP stood still: a hit's mark that never went."""
    last, stuck = {}, 0
    for l in lines:
        g = re.search(r"gummi strong (\w+) age (\d+) motion -?\d+ hp (-?\d+) .*? hits (\d+) ", l)
        if not g:
            continue
        age, hp, hits = (int(g[i]) for i in (2, 3, 4))
        if g[1] in last:
            age0, hp0, hits0 = last[g[1]]
            stuck += 0 < age - age0 <= 90 and hp == hp0 and (hits - hits0) % 256 >= 0.7 * (age - age0)
        last[g[1]] = age, hp, hits
    return stuck


def run_big_enemy(copies, route=2, forced=False):
    """TODO 5.55: Mission 1 of a route (2, or 3 just before Halloween Town), both firing guns and lasers. Each strong
    enemy must leave both games within 1.5 s and hold the same pose (within 0.5 s) in 80 % of the samples, and 90 % of the Host's
    laser volleys must show in the Client's game."""
    host, friend = copies
    from test_gummi_door import WORLD_MENU
    for c in copies:  # every mission open, in this copy's memory only
        for i in range(54):
            write_mem(c, c.game.base + RECORDS + i * RECORD_SIZE + REC_OPEN, b"\x01")
    real_proceed = gummi.door.proceed

    def proceed(c, cs):  # the key door under the ship, taken as route's (as run_ownship)
        c.game.pad.run(["tap", "triangle"])
        wait(f"copy {c.name}'s World Menu", lambda: gummi.door.q(c, WORLD_MENU), 10, cs, step=0.1)
        time.sleep(0.7)
        write_mem(c, gummi.door.q(c, WORLD_MENU) + 0x350, struct.pack("<i", route + 1))
        c.game.pad.run(["tap", "cross"])

    gummi.door.proceed = proceed
    try:
        m = flight_start(copies)
    finally:
        gummi.door.proceed = real_proceed
    check(all(gummi.u32(c, 0x9A8788) == route for c in copies), f"route {route} is flown in both games")
    stop, t0, seen = threading.Event(), time.time(), {c.name: {} for c in copies}
    watchers = [threading.Thread(target=watch_big, args=(c, seen[c.name], stop, t0), daemon=True) for c in copies]
    for w in watchers:
        w.start()
    fire = ["hold", "cross", "1500", "wait", "300"] + ["tap", "cross"] * 6
    try:
        while time.time() < t0 + FLIGHT_S and any(state(c) == FLYING for c in copies) and not any(c.crash for c in copies):
            bench.both(lambda c: c.game.pad.run(fire), copies)
            for c in copies:
                c.lines()
    finally:
        stop.set()
        for w in watchers:
            w.join(5)
    a, b = seen["A"], seen["B"]
    bad = []
    for key in sorted(set(a) | set(b)):
        name, x, y = f"kind {key[0]:X} #{key[1]}", a.get(key), b.get(key)
        if not x or not y:
            bad.append(f"{name} only in {'the Host' if x else 'the Client'}'s game")
            continue
        poses = [(t, mo) for t, _, mo, _ in y]
        both_in = [(t, mo) for t, _, mo, _ in x if y[0][0] <= t <= y[-1][0]]
        same = sum(any(abs(t2 - t) <= 0.5 and mo2 == mo for t2, mo2 in poses) for t, mo in both_in) / max(1, len(both_in))
        apart = y[-1][0] - x[-1][0]
        print(f"  {name}: Host {x[0][0]:.1f}-{x[-1][0]:.1f} s, HP {x[0][1]} to {x[-1][1]}, along {x[-1][3]}; Client {y[0][0]:.1f}-{y[-1][0]:.1f} s, "
              f"HP {y[-1][1]}, along {y[-1][3]}; left {apart:+.1f} s apart, same pose {same:.0%}", flush=True)
        if abs(apart) > 1.5 or same < 0.8:
            bad.append(f"{name} ({apart:+.1f} s, {same:.0%})")
    fired = sum("we fired on sights" in l for l in host.since(m["A"]))
    shown = sum("the other player's ship fired" in l and " fired 0 lasers" not in l for l in friend.since(m["B"]))
    print(f"  the Host's laser volleys: {fired} fired, {shown} shown in the Client's game", flush=True)
    stuck = stuck_hits(host.since(m["A"]))
    print(f"  seconds a big enemy was 'hit' on every step with its HP standing still: {stuck}", flush=True)
    if stuck:
        bad.append(f"hits without damage for {stuck} s")
    good = bool(set(a) & set(b)) and not bad and fired >= 5 and shown >= 0.9 * fired
    if forced:  # the old version: it must show the report's fault
        check(not good, f"[FORCED FAILURE CASE]: the old version parts the games ({'; '.join(bad) or 'enemies fine'}; volleys {shown} of {fired})")
    else:
        check(good, f"{len(set(a) & set(b))} big enemies the same in both games, lasers shown ({'; '.join(bad) or 'none apart'})")


RUNS = {"main": (run_main, []), 
        **{f"big_enemy{r}{'_old' * old}": (lambda c, r=r, old=old: run_big_enemy(c, r, bool(old)), ["KH2COOP_GUMMI_SHIP_TEST=1"]) for r in (2, 3) for old in (0, 1)}, "down": (run_down, ["KH2COOP_GOD=0"]), "lost": (run_lost, []),
        "silence_retry": (run_silence_retry, ["KH2COOP_GOD=0"]), "silence_clear": (run_silence_clear, ["KH2COOP_GOD=0"]),
        "silence_launch": (run_silence_launch, []),
        "shots": (run_shots, ["KH2COOP_GUMMI_SHIP_TEST=1"]),
        "ownship": (run_ownship, ["KH2COOP_GUMMI_SHIP_TEST=1", f"KH2COOP_FRAME_RATE={os.environ.get('KH2COOP_FRAME_RATE', '0')}"]),
        "ownship_alone": (lambda c: run_ownship(c, alone=True), ["KH2COOP_GUMMI_SHIP_TEST=0", f"KH2COOP_FRAME_RATE={os.environ.get('KH2COOP_FRAME_RATE', '0')}"]),
        "extras": (run_extras, ["KH2COOP_GUMMI_SHIP_TEST=1"]),
        "extras_alone": (run_extras_alone, ["KH2COOP_GUMMI_SHIP_TEST=1"]),
        "extras_fail1": (run_extras_fail1, ["KH2COOP_GUMMI_SHIP_TEST=1", "A:KH2COOP_GUMMI_EXTRA_FAIL=1"]),
        "extras_fail2": (run_extras_fail2, ["KH2COOP_GUMMI_SHIP_TEST=1", "KH2COOP_GUMMI_EXTRA_FAIL=2"]),
        "weapons": (run_weapons, ["KH2COOP_GUMMI_SHIP_TEST=1"]),
        "treasure": (run_treasure, ["KH2COOP_GUMMI_SHIP_TEST=1"]),
        "late_hit": (run_late_hit, ["KH2COOP_GUMMI_SHIP_TEST=1", "KH2COOP_TEST_GUMMI_LATE_HIT=1"]),
        "late_hit_old": (lambda c: run_late_hit(c, forced=True), ["KH2COOP_GUMMI_SHIP_TEST=1", "KH2COOP_TEST_GUMMI_LATE_HIT=2"]),
        "treasure_fail": (lambda c: run_treasure(c, forced=True), ["KH2COOP_GUMMI_SHIP_TEST=1", "A:KH2COOP_GUMMI_TREASURE_FAIL=1"]),
        "repick": (run_repick, ["KH2COOP_GUMMI_SHIP_TEST=1", "KH2COOP_GOD=0"]),
        "lasers_start": (run_lasers_start, []),
        "pause": (run_pause, []), "pause_lost": (run_pause_lost, []), "pause_net": (run_pause, ["KH2COOP_NET_SIM=30,20,0.3,256"]),
        "pause_nohold": (lambda c: run_pause(c, forced=True), ["KH2COOP_TEST_NO_FLIGHT_HOLD=1"])}  # GUMMI_SHIP_TEST=0: each flies alone (the baseline)


def main():
    for name in sys.argv[1:] or ("main", "down", "lost"):  # shots needs you at the pad
        fn, extra = RUNS[name]
        if os.environ.get("GUMMI_SHIP_TEST", "1") == "1" and not any("KH2COOP_GUMMI_SHIP_TEST=" in e for e in extra):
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
                c.lines()
                check(name == "late_hit_old" or not c.crash, f"copy {c.name}: no crash")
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
