"""N8 of docs/BENCHES.md, 'first evening': a new co-op game started together, saved, and loaded again another day.

    py tools/test_first_evening.py first_evening [--case broken] [test_extra_copy.py's options]
Both games save into this bench's own folders, build/test_coop_saves/[pairN/]first_evening_A and _B, emptied at the start:
never the other benches' saves, never the player's. A game whose log names another folder ends the run before a save is opened.
--case broken (FORCED FAILURE): while both games are closed the Client's save file is replaced by the Host's, as if both had
saved into one. The Client then comes back with the Host's level, munny and items: the run must FAIL on that line.
"""
import math, os, re, shutil, struct, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_issue11 as i11  # noqa: E402  (also takes --case out of the arguments)
import coop_save_diff  # noqa: E402
import test_extra_copy as t  # noqa: E402
import test_new_game as ng  # noqa: E402
import test_roles as roles  # noqa: E402
import test_world_share as ws  # noqa: E402
from test_extra_copy import bench, find, head, OUT, read_u, write_mem  # noqa: E402

BROKEN = i11.CASE == "broken"
SAVES = os.path.join(ROOT, "build", "test_coop_saves")
WHO, ROLE = {"A": "Host", "B": "Client"}, {"A": ["HOST"], "B": ["FRIEND"]}
FIRST, SPOT = (0x02, 0x07), (0x02, 0x02)  # where a new game first gives control; the Usual Spot, with its save point
POINT, ASIDE = (213.0, -30.0, -200.0), (-200.0, -30.0, 0.0)  # in the Usual Spot: on the save point, off it
SKIP = ["tap", "start", "wait", "1500", "tap", "down", "wait", "400", "tap", "cross"]  # PAUSE, Skip Scene
SORA = 0x24F0  # his record in a save
OWN = ((0x2440, 0x2444), (SORA, SORA + 0x114), (0x3580, 0x36C0), (0x36E0, 0x36E4))  # munny, his record, the bag, EXP


def folder(name):
    base = os.path.join(SAVES, f"pair{bench.PAIR}") if bench.PAIR > 1 else SAVES
    return os.path.join(base, f"first_evening_{name}")


bench.pair_saves = folder  # every game this file starts, the first two too, saves there and not into the benches' A and B
ng.Fail = bench.Failed  # t.main() reports only this one; test_new_game's own would end in a traceback


def path(c):
    return os.path.join(folder(c.name), ng.SAVE)


def saves(c):
    return {slot: r for slot, r in coop_save_diff.records(path(c)).items() if slot <= 99}


def facts(r):
    """What a save has to keep, from a save's bytes or the game's memory (the same layout). HP and play time go on, so not those."""
    u = lambda at: struct.unpack_from("<I", r, at)[0]
    return {"level": r[SORA + 0xF], "EXP": u(0x36E0), "munny": u(0x2440), "bag": r[0x3580:0x36C0],
            "gear and abilities": r[SORA:SORA + 4] + r[SORA + 8:SORA + 0xF] + r[SORA + 0x10:SORA + 0xF4],
            "companions": r[0x353C:0x3540], "story": r[0x1C90:0x1EF0], "chests": r[0x23AC:0x23E0]}


def memory(c):
    return facts(ws.save(c, 0, 0x4200))


def differs(was, now):
    return [f"{k} {was[k]} -> {now[k]}" if isinstance(was[k], int) else
            f"{k} ({sum(x != y for x, y in zip(was[k], now[k]))} bytes)" for k in was if was[k] != now[k]]


def menu(c):
    return read_u(c, c.game.base + 0x7435D0, 1)


def playing(c):
    try:
        return (read_u(c, c.game.base + 0x9BA8D0, 1) == 1 and menu(c) == 0xFF
                and any(n.startswith("P_EX") for _, n in bench.actors(c)))
    except (OSError, struct.error):  # a room going away as it's read
        return False


def blame(copies, e):
    """A step the script couldn't take is a set-up fault, unless a game crashed or closed on the way."""
    for c in copies:
        c.lines()
    return e if any(c.crash or not c.alive() for c in copies) else bench.Failed(f"SETUP FAILURE: {e}")


def begin(copies, what):
    """Names the windows and stops the run unless each game saves into this bench's own folder."""
    forced = "  [FORCED FAILURE CASE: the Client's save file replaced by the Host's]" if BROKEN else ""
    for c in copies:
        bench.set_title(c.hwnd, f"first_evening ({WHO[c.name]}): {what}{forced}")
        if not ng.wait_log(c, 0, f"LOAD (CO-OP) uses the co-op save file in {folder(c.name)}", 5):
            raise bench.Failed(f"SETUP FAILURE: the {WHO[c.name]}'s game doesn't save into {folder(c.name)}")


def walk(c, other, say):
    """c runs for 0.9 s, another way if something is in front; the other's game must show it where it stopped."""
    for x, y in (("0", "1"), ("0", "-1"), ("1", "0"), ("-1", "0")) * 2:
        start = i11.f3(c, head(c) + i11.DRAWN)
        c.game.pad.run(["stick", x, y, "900", "wait", "300"])
        here = i11.f3(c, head(c) + i11.DRAWN)
        far = math.dist(start, here)
        if far > 100:
            break
    if not other:
        say(far > 100, f"the {WHO[c.name]} can walk ({far:.0f})")
        return
    time.sleep(1.5)
    seen = t.sora_copy_at(other)
    off = round(math.dist(here, seen)) if seen else None
    say(far > 100 and off is not None and off < 150, f"the {WHO[c.name]} can walk ({far:.0f}); the {WHO[other.name]}'s game shows him "
        + ("nowhere" if off is None else f"{off} from there"))


def opening(copies, say):
    """The new game's first scenes, skipped by the Host as two players would, until both can play."""
    host, client = copies
    t0, free = time.time(), {}
    while len(free) < 2 and time.time() - t0 < (free["A"] + 60 if "A" in free else 180):
        i11.alive_or_fail(copies)
        for c in copies:
            if c.name not in free and c.room() == FIRST and playing(c):
                free[c.name] = time.time() - t0
        if menu(host) == 0x0A:  # Start came a moment after the scene: out of the menu, in both games
            bench.both(ng.leave_menus, copies)
        elif "A" not in free:
            host.game.pad.run(SKIP)
        time.sleep(2)
    if "A" not in free:
        raise bench.Failed(f"SETUP FAILURE: the Host never got past the first scenes ({host.game.where()})")
    scenes = {WHO[c.name]: [m[1] for l in c.since(0) if (m := re.search(r"scene log: cutscene '(\w+)'", l))] for c in copies}
    say(len(free) == 2, f"both in the first room after {[round(v) for v in free.values()]} s (the Client in {client.game.where()[:24]}); scenes {scenes}")
    return len(free) == 2


def save(c, other):
    """The save point's menu, Save, the first place in the list, out again. True if the menus closed."""
    def opened():
        c.game.pad.run(["tap", "triangle", "wait", "2500"])
        return menu(c) == 1
    if not opened():  # not on the point, or the other is in the way
        bench.debug(other.name, 15, *ASIDE, fmt="<Iifff")
        time.sleep(1)  # until the other's copy has left the point here too: it pushes this one off
        bench.debug(c.name, 15, *POINT, fmt="<Iifff")
        time.sleep(2)
        if not opened():
            bench.screenshot(c.hwnd, os.path.join(OUT, f"first_evening_no_menu_{c.name}.png"))
            raise bench.Failed(f"SETUP FAILURE: the save point's menu didn't open for the {WHO[c.name]} ({c.game.where()})")
    before = ng.sha(path(c))
    for _ in range(8):  # as test_new_game's save case: confirm until the file on the disk changes
        if ng.sha(path(c)) != before:
            break
        c.game.pad.run(["tap", "cross", "wait", "3000"])
    time.sleep(3)
    return ng.leave_menus(c)


def load(copies, was, kept, say):
    """The one save through LOAD (CO-OP) in every game open; everything as it was when it was saved."""
    try:
        bench.load_slot_both(copies, 1, SPOT)
    except bench.Failed as e:
        if "timed out waiting for 02/02" not in str(e):
            raise blame(copies, e)
        i11.alive_or_fail(copies)
        say(False, f"the save doesn't load: {e}")
        return False
    time.sleep(8)  # the link, the story copy and the shared gear settle
    i11.alive_or_fail(copies)
    for c in copies:
        now = memory(c)
        wrong = differs(was[c.name], now)
        say(c.room() == SPOT and not wrong, f"the {WHO[c.name]} is back in {c.room()[0]:02X}/{c.room()[1]:02X}, level {now['level']}, {now['munny']} munny"
            + (f"; NOT as saved: {', '.join(wrong)}" if wrong else ", all as saved"))
        say(ng.sha(path(c)) == kept[c.name], f"the {WHO[c.name]}'s save file is the one it wrote")
        on = [l for l in c.since(0) if "co-op: ON" in l or "co-op: OFF" in l]
        say(bool(on) and "co-op: ON" in on[-1] and roles.roles(c) == ROLE[c.name], f"the {WHO[c.name]}: co-op on, role {roles.roles(c)}")
    return True


def first_evening(copies, a, out):
    """Two players' first evening. Both pick NEW GAME, Co-op, at the same time; the Host skips the opening scenes and both run
    about in the first street. The Prologue is too long for a bench, and a new game can't save yet: both are given the progress
    of a later save (the Client its own level, munny, items and abilities) and go to the Usual Spot. There each saves at the save
    point, still connected. Then both games are closed and started again, and the save is loaded by both, and once more by the
    Host alone. PASS = the two games link and stay together with nobody's help, each file has the one save with what that player
    had, and each time it loads everything is as it was saved, co-op is on and everybody can walk."""
    host, client = copies
    good = []

    def say(ok, text):
        good.append(bool(ok))
        out.append(f"{'ok   ' if ok else 'WRONG'} {text}")

    begin(copies, "a new game together")
    for c in copies:
        shutil.rmtree(folder(c.name), ignore_errors=True)
        os.makedirs(folder(c.name), exist_ok=True)
        if os.listdir(folder(c.name)):
            raise bench.Failed(f"SETUP FAILURE: {folder(c.name)} can't be emptied")
    pages = []
    try:
        bench.both(lambda c: roles.new_game(c, pages, True), copies)
    except bench.Failed as e:
        raise blame(copies, e)
    say(all(ok for _, ok in pages), f"NEW GAME, Co-op in both {[name for name, ok in pages if not ok] or ''}")
    say(all(find(c.since(0), "co-op save: started an empty") for c in copies), "each starts with an empty co-op save file of its own")
    linked = roles.linked(copies)
    say(linked and [roles.roles(c) for c in copies] == [ROLE["A"], ROLE["B"]], f"linked {linked}, roles {[roles.roles(c) for c in copies]}")
    if not linked or not opening(copies, say):
        return False
    # The room begins with a how-to window (the menu byte stays 0xFF): both games stand still until both players have closed it
    reading = lambda: [WHO[c.name] for c in copies if read_u(c, c.game.base + t.TUTORIAL_OPEN, 1)]
    t0 = time.time()
    while len(reading()) < 2 and time.time() - t0 < 5:
        time.sleep(0.2)
    opened, t0 = reading(), time.time()
    while reading() and time.time() - t0 < 20:
        i11.alive_or_fail(copies)
        bench.both(lambda c: c.game.pad.run(["tap", "cross", "wait", "800"]), copies)
    say(len(opened) == 2 and not reading(), f"the first how-to window opened for {opened}, still open for {reading() or 'nobody'}")
    for c, other in ((host, client), (client, host)):
        walk(c, other, say)

    later = coop_save_diff.records(os.path.join(SAVES, "A", ng.SAVE))
    progress = {"A": later[8], "B": bytearray(later[8])}  # after the Prologue; save 9 is some hours on
    for start, end in OWN:
        progress["B"][start:end] = later[9][start:end]
    for c in copies:  # both at once: one alone would be 'another playthrough' to the other
        write_mem(c, c.game.base + ws.SAVE + 0x10, bytes(progress[c.name][0x10:0x4200]))
    bench.warp(*SPOT, door=0x63)  # a load's own door: onto the save point
    try:
        bench.wait("the Host in the Usual Spot", lambda: host.room() == SPOT and playing(host), 60, copies)
    except bench.Failed as e:
        raise blame(copies, e)
    bench.wait("the Client to follow into the Usual Spot", lambda: client.room() == SPOT and playing(client), 60, copies)
    time.sleep(6)
    was = {}
    for c, other in ((host, client), (client, host)):
        who = WHO[c.name]
        was[c.name] = memory(c)
        lost = [d for d in differs(facts(bytes(progress[c.name])), was[c.name]) if d.startswith(("level", "EXP", "munny"))]
        if lost:
            raise bench.Failed(f"SETUP FAILURE: the {who} doesn't have the progress it was given: {lost}")
        m, others = c.mark(), ng.sha(path(other))
        closed = save(c, other)
        new, lines = saves(c), c.since(m)
        wrote, steam = len(find(lines, "save: the game wrote the CO-OP save file")), len(find(lines, "save: the game wrote the Steam save"))
        say(list(new) == [1] and wrote and not steam, f"the {who} saved while connected: saves in its file {list(new)} (the file written {wrote} times, the Steam save {steam})")
        say(closed and ng.sha(path(other)) == others, f"its menus closed {closed}, the {WHO[other.name]}'s file untouched")
        if list(new) != [1]:
            return False
        wrong = differs(was[c.name], facts(new[1]))
        say(tuple(new[1][0xC:0xE]) == SPOT and not wrong, f"it holds the {who}'s own level {was[c.name]['level']}, {was[c.name]['munny']} munny, items and story"
            + (f"; NOT: {', '.join(wrong)}" if wrong else ""))
    kept = {c.name: ng.sha(path(c)) for c in copies}

    for names, what in (("A", "B"), "the next day, both"), (("A",), "the next day, the Host alone"):
        out.append(what)
        bench.close(copies)
        if BROKEN and len(names) == 2:
            shutil.copyfile(path(host), path(client))
        time.sleep(3)
        copies[:] = bench.launch(a.run_env, names=names, keep_running=True)  # ours are closed; another pair may be starting its own
        begin(copies, what)
        loaded = load(copies, was, kept, say)
        if BROKEN:  # the Client's line has said it; the Host alone would add nothing
            break
        if not loaded:
            continue
        if len(copies) == 2:
            say(roles.linked(copies), "linked again")
            say(not find(copies[1].since(0), "or another playthrough"), "the Client isn't told that its save is a different one")
            walk(copies[0], copies[1], say)
            walk(copies[1], copies[0], say)
        else:
            there = {n for _, n in bench.actors(copies[0])} & {"P_EX020", "P_EX030"}
            say(len(there) == 2 and not find(copies[0].since(0), "avatar link: first packet from peer"), f"nobody joined; Donald and Goofy there: {sorted(there)}")
            walk(copies[0], None, say)
        i11.alive_or_fail(copies)
    return all(good)


t.SCENARIOS.update({f.__name__: f for f in (first_evening,)})
if __name__ == "__main__":
    sys.exit(t.main())
