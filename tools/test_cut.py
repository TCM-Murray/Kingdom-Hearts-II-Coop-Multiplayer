"""The benches of a move cut in half (docs/BENCHES.md, N3 and N10): each scenario's text says what it plays and what PASS means.

    py tools/test_cut.py cut_half --slot 59 --pick N --by A|B --what leave|scene [--case broken] [test_extra_copy.py's options]
    py tools/test_cut.py cut_closed --slot 59 --pick N --by A|B [--case other|broken]    (other: for picks 3 to 5)
    py tools/test_cut.py summon_limit --slot 59 --by A|B [--case late|leaving]

--by is the player who does the move (A the Host, B the Client), --pick the move:
    0 a Limit (Duck Flare)    1 a summon (Stitch)    2 a Drive (into Valor)    3 Vexen's freeze    4 the Gambler's die
    5 a ride on a claymore    6 getting up from a knock-out (needs --env KH2COOP_GOD=0 --env KH2COOP_DOWN_SECONDS=8)
"""
import math, os, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import kh2cmd  # noqa: E402
import test_issue11 as i11  # noqa: E402  (also takes --case out of the arguments)
import test_extra_copy as t  # noqa: E402
from test_issue11b import sampler, warp  # noqa: E402
from test_extra_copy import bench, find, head, OUT, read_u, write_mem  # noqa: E402

BROKEN = i11.CASE == "broken"
NAME = {"A": "Host", "B": "Client"}
FORM, WORD, MENU, OWN_HP, LAST_EXIT = 0x9ACDD4, 0x2A171E8, 0x7435D0, 0x2A23598, 0x717028
MOTION, OTHERS_SET = 0x180, 0x2B8  # an actor's motion; the motion set it plays from when it isn't its own (0 = its own)
DUCK_FLARE, STITCH, VALOR = 0x158, 2, 1
DIES = (0x601, 0x602, 0x603)
AREA = (-2007.0, 0.0, 590.0)  # 04/0A programs 2/0/16: the middle of its walk-in scene (summon_scene's)


def setup(why):
    return bench.Failed(f"SETUP FAILURE: {why}")


word = lambda c: read_u(c, c.game.base + WORD) & 3
form = lambda c: read_u(c, c.game.base + FORM, 1)
motion = lambda c: read_u(c, head(c) + MOTION)


def limit_on(c):
    return bool(read_u(c, c.game.base + t.CURRENT_LIMIT, 8)) and not t.limit_end_mark(c)


def wait_on(copies, on, secs):
    """True as soon as the move goes on, False after `secs`."""
    end = time.time() + secs
    while time.time() < end:
        if on():
            return True
        i11.alive_or_fail(copies)
        time.sleep(0.01)
    return False


# The moves' places: both players there, nothing going on.

def field(copies, a, room=(4, 6)):
    """A quiet room with Donald and Goofy, every Limit equipped; for a scene, the room whose walk-in area starts one."""
    t.load_both(copies, a.slot, a.room)
    for c in copies:
        t.equip_limits(c)  # read at the room load
        write_mem(c, c.game.base + t.ANTI_POINTS, struct.pack("<i", 0))  # Valor, never Anti
    warp(copies, *((4, 0x0A, 2, 0, 0x10) if a.what == "scene" else room))
    time.sleep(6)
    bench.wait("control in both games", lambda: all(word(c) == 0 for c in copies), 60, copies)
    time.sleep(3)


def vexen(copies, a):
    t.load_both(copies, a.slot, a.room)
    warp(copies, 4, 0x20, 115, 115, 115)
    bench.wait("Vexen in both games", lambda: all(bench.actor_by_model(c, "N_CM040") for c in copies), 40, copies)


def mansion(copies, a):
    t.load_both(copies, a.slot, a.room)
    i11.to_gamblers(copies)
    time.sleep(4)


def underdrome(copies, a):
    t.load_both(copies, a.slot, a.room)
    warp(copies, 6, 0x0D, 0, 0, 0)
    time.sleep(6)


# The moves' starts: p does it, o is the other player; on() says it goes on.

def limit(copies, p, o, on):
    for c in copies:
        bench.debug(c.name, 20, 1)  # the battle state: no Limit without it
    time.sleep(2)
    t.fill_mp(p)
    if not t.open_limits(p, DUCK_FLARE):
        raise setup(f"the {NAME[p.name]}'s Limit list has no Duck Flare")
    p.game.pad.run(["hold", "cross", "60"])


def summon(copies, p, o, on):
    p.game.pad.run(t.PAGE2 + ["tap", "up", "wait", "500", "tap", "up", "wait", "500", "tap", "cross", "wait", "1500"] +
                   ["tap", "down", "wait", "300"] * STITCH + ["hold", "cross", "60"])


def drive(copies, p, o, on):
    sheet = read_u(p, head(p) + 0x5C0, 8)
    write_mem(p, sheet + 0x1B0, bytes([100, read_u(p, sheet + 0x1B2, 1)]))  # a full Drive gauge
    if t.cursor_to(p, lambda i, cmd, n: i == n - 1):
        p.game.pad.run(["tap", "cross", "wait", "800"])
        if t.cursor_to(p, lambda i, cmd, n: cmd == t.FORM_CMD[VALOR]):
            return p.game.pad.run(["hold", "cross", "60"])
    raise setup(f"the {NAME[p.name]}'s Drive list has no Valor")


def freeze(copies, p, o, on):
    """Vexen freezes the nearer player."""
    end = time.time() + 120
    while time.time() < end and not on():
        if v := bench.actor_by_model(copies[0], "N_CM040"):
            x, y, z = t.actor_pos(copies[0], v)
            bench.debug(p.name, 15, x + 120.0, y, z, fmt="<Iifff")
            bench.debug(o.name, 15, x - 1200.0 if x > 250 else x + 1200.0, y, z, fmt="<Iifff")
        wait_on(copies, on, 1.2)


def die(copies, p, o, on):
    """The Gambler's own act for a lost game makes a die of the nearer player."""
    host, end = copies[0], time.time() + 100
    while time.time() < end and not on():
        for c, away in ((p, 110.0), (o, 900.0)):
            if g := bench.actor_by_model(c, "M_EX950"):
                x, y, z = t.actor_pos(c, g)
                bench.debug(c.name, 15, x + away, y, z, fmt="<Iifff")
        time.sleep(0.4)
        if g := bench.actor_by_model(host, "M_EX950"):
            kh2cmd.query(bench.COPIES["A"]["debug"], f"act {g:x} rc_dice_failure")
        wait_on(copies, on, 6)


def ride(copies, p, o, on):
    """Saix's claymore: p put beside it, Triangle."""
    clays = lambda c: {x for x, n in bench.actors(c) if n.startswith("B_EX220")}
    bench.debug("A", 19, 0x6FA | 1 << 16)
    bench.wait("a claymore in both games", lambda: all(clays(c) for c in copies), 40, copies)
    end, put, side = time.time() + 40, 0.0, 0
    while time.time() < end and not on():
        i11.alive_or_fail(copies)
        if time.time() - put >= 1.5 and (mine := clays(p)):
            put, side = time.time(), side + 1
            x, y, z = t.actor_pos(p, min(mine))
            dx, dz = ((100.0, 0.0), (0.0, 100.0), (-100.0, 0.0), (0.0, -100.0))[side % 4]
            bench.debug(p.name, 15, x + dx, y, z + dz, fmt="<Iifff")
        p.game.pad.run(["tap", "triangle", "wait", "8"])


def get_up(copies, p, o, on):
    m = p.mark()
    write_mem(p, p.game.base + OWN_HP, struct.pack("<i", 1))  # else Second Chance takes the first hit
    try:
        t.fell(p, lambda: bench.debug("A", 3 if p is copies[1] else 0, 9999), lambda: find(p.since(m), "down instead of dead"), [])
    except RuntimeError as e:
        raise setup(f"{e} (run it with KH2COOP_GOD=0)")
    if not wait_on(copies, on, 45):
        raise setup("no get-up in 45 s")


# Each move: its name, its place, its start, whether it goes on (read in p's own game), how old it is at the cut, and whether its
# place has the walk-in scene. shortcut: a Drive's own change lasts 0.8 s (motion 52, then 53), so it is cut at 0.3 s, not at one second.
MOVES = (
    ("a Limit", field, limit, limit_on, 1.0, True),
    ("a summon", field, summon, lambda c: t.summon_view(c)[0] in (1, 2), 1.0, True),
    ("a Drive", field, drive, lambda c: form(c) > 0 and motion(c) in (52, 53), 0.3, True),
    ("Vexen's freeze", vexen, freeze, lambda c: motion(c) == 252, 1.0, False),
    ("a die", mansion, die, lambda c: t.worn(c, head(c))[0] in DIES, 1.0, False),
    ("a ride", underdrome, ride, lambda c: motion(c) == 252 and read_u(c, head(c) + OTHERS_SET, 8) > 0, 1.0, False),
    ("a get-up", lambda copies, a: field(copies, a, (4, 9)), get_up, lambda c: motion(c) == 253, 1.0, True),  # 04/06's save point refills HP
)


class Move:
    """The --pick'th move started by the --by player, watched every few ms in that player's own game."""

    def __init__(self, copies, a, out):
        if not 0 <= a.pick < len(MOVES):
            raise setup(f"--pick 0 to {len(MOVES) - 1}")
        self.name, place, start, going, self.age, self.scene_here = MOVES[a.pick]
        self.p, self.o = (copies[1], copies[0]) if a.by == "B" else copies

        def on():
            try:
                return bool(going(self.p))
            except (OSError, TypeError, ValueError, struct.error):  # no Sora this moment: between two bodies, a load
                return False

        self.rows, self.stop = [], threading.Event()
        try:
            place(copies, a)
            if on():
                raise setup(f"{self.name} seems to go on before its start")
            sampler(self.stop, on, self.rows, 0.004)
            start(copies, self.p, self.o, on)
        except bench.Failed as e:
            if "timed out" in str(e):  # a room or an enemy that never came; a crash stays the mod's
                raise setup(e) from None
            raise
        if not wait_on(copies, lambda: any(r[1] for r in self.rows), 6):
            raise setup(f"the {NAME[self.p.name]} never got into {self.name}")
        self.start = next(r[0] for r in self.rows if r[1])

    def sleep_until(self, age):
        time.sleep(max(0.0, self.start + age - i11.clock()))

    def at(self, when):
        """(its age at that moment, whether it was still going on)."""
        before = [r for r in self.rows if when - 0.5 <= r[0] <= when]  # no reading that near: not known, so not on
        return when - self.start, bool(before and before[-1][1])

    def cut(self, when, how, out):
        """Whether the cut met the move: a cut after its end tests nothing. The Limit's battle state goes off here."""
        for name in "AB":
            bench.debug(name, 20, 0)
        time.sleep(0.05)
        age, on = self.at(when)
        out.append(f"{self.name} of the {NAME[self.p.name]}: {how} at {age:.2f} s of it (wanted {self.age:.1f}), "
                   f"{'still going on' if on else 'already over'}")
        if not on:
            out.append(f"SETUP FAILURE: the cut came after the end of {self.name} (last seen at {max(r[0] for r in self.rows if r[1]) - self.start:.2f} s): nothing tested")
        return on


# What a player must find afterwards.

def crew(c):
    """The bodies of the players, companions and summon in that game's room."""
    return sorted(n for _, n in bench.actors(c) if n.startswith(("P_", "N_HB040_BTL")))


def left_on(c):
    return [w for w, on in (("a Drive Form", form(c)), ("a summon", t.summon_view(c)[0]), ("a Limit", limit_on(c)),
                            ("a boss's or ride's hold", read_u(c, head(c) + OTHERS_SET, 8))) if on]


def wrong(copies, last):
    """What isn't as it should be, in words. last: nothing of the move may be left, and Donald and Goofy are here."""
    try:
        return wrongs(copies, last)
    except (OSError, TypeError, ValueError, struct.error) as e:  # a body changing under the reads: check() looks again
        return [f"a body can't be read: {e!r}"]


def wrongs(copies, last):
    lists, bad = [crew(c) for c in copies], []
    if lists[0] != lists[-1]:
        bad.append(f"the two games show different bodies: the Host's {lists[0]}, the Client's {lists[-1]}")
    for c, names in zip(copies, lists):
        who, body = f"the {NAME[c.name]}'s game", t.worn(c, head(c))[1].removesuffix("_RX")
        soras = [n for n in names if n.startswith("P_EX100")]
        if len(soras) != len(copies):
            bad.append(f"{who} has {len(soras)} players' bodies, not {len(copies)}: {names}")
        if bool(form(c)) != (body != "P_EX100"):
            bad.append(f"{who}: Drive Form {form(c)} with the body {body or 'none'}")
        if len(copies) == 2 and (fade := t.seen_again(c, None) or 0.0) < 0.99:
            bad.append(f"{who}: the other player is faded out ({fade:.2f})")
        if last or len(copies) == 1:
            if extra := [n for n in names if n not in soras and n not in ("P_EX020", "P_EX030")]:
                bad.append(f"{who} still has {extra}")
            if on := left_on(c):
                bad.append(f"{who}: still on: {on}")
        if last and not all(t.party_now(c)):
            bad.append(f"{who}: Donald, Goofy here {t.party_now(c)}")
    return bad


def walks(c):
    """The farthest its Sora goes in 0.8 s of stick; other directions if a wall is in the way."""
    far = 0.0
    for x, y in (("0", "1"), ("0", "-1"), ("1", "0")):
        p = t.actor_pos(c, head(c))
        c.game.pad.run(["stick", x, y, "800"])
        q = t.actor_pos(c, head(c))
        far = max(far, math.hypot(q[0] - p[0], q[2] - p[2]))
        if far > 60:
            break
    return round(far)


def swings(c):
    """Attack pressed: its Sora plays an attack (motions 150 to 199)."""
    for _ in range(3):
        c.game.pad.run(["tap", "cross"])
        end = time.time() + 0.8
        while time.time() < end:
            if 150 <= motion(c) <= 199:
                return True
            time.sleep(0.01)
    return False


def check(copies, a, out, when, last=False):
    """PASS's list in every game still open: the bodies (up to 20 s for them), then the stick; alone, Attack too."""
    end = time.time() + 20
    while (bad := wrong(copies, last)) and time.time() < end:
        i11.alive_or_fail(copies)
        time.sleep(0.5)
    moved = {}
    for c in copies:
        for _ in range(3):  # alone in a boss's room he may be holding us right now
            far, hit = walks(c), len(copies) == 2 or BROKEN or swings(c)  # broken: Cross would pick Continue Alone
            if far > 60 and hit:
                break
            time.sleep(2)
        moved[NAME[c.name]] = far
        if far <= 60:
            bad.append(f"the {NAME[c.name]} can't walk ({far} in 0.8 s)")
        if not hit:
            bad.append(f"the {NAME[c.name]}'s Attack does nothing")
        bench.screenshot(c.hwnd, os.path.join(OUT, f"{a.scenario}_{a.pick}_{a.what}_{a.by}_{i11.CASE}_{'end' if last else 'cut'}_{c.name}.png"))
    out.append(f"{when}: room {copies[0].room()[0]:02X}/{copies[0].room()[1]:02X}, walked {moved}, bodies {crew(copies[0])}: "
               + ("right" if not bad else "WRONG"))
    out.extend(f"   FAIL: {b}" for b in bad)
    return not bad


def story(lines):
    """The lines where a story scene starts: a summon's own entrance ('re_n_hb040-00') and a boss's opening are cutscenes too."""
    return [l for l in find(lines, "scene log: cutscene '") if "_event_" in l[:60]]


def through(copies, m, out, goal=None, secs=150):
    """Until everybody has had control for 4 s in the same room (goal: that one). The first game skips each story scene 4 s in."""
    first, done, good, end = copies[0], 0, 0.0, time.time() + secs
    while time.time() < end:
        i11.alive_or_fail(copies)
        scenes = story(first.since(m))
        if len(scenes) > done and i11.clock() - i11.at(scenes[-1]) > 4 and word(first):
            done, pause = len(scenes), first.mark()
            first.game.pad.run(["tap", "start", "wait", "1500"])
            skip = find(first.since(pause), "link menu: a pause with Skip Scene")  # else it was over by then: the menu closed again
            first.game.pad.run(["tap", "down", "wait", "400", "tap", "cross"] if skip else ["tap", "start", "wait", "1000"])
        rooms = {c.room() for c in copies}
        fine = len(rooms) == 1 and goal in (None, *rooms) and all(
            c.game.sora() and word(c) == 0 and read_u(c, c.game.base + MENU, 1) == 0xFF for c in copies)
        good = (good or time.time()) if fine else 0.0
        if good and time.time() - good > 4:
            return True
        time.sleep(0.1)
    out.append(f"FAIL: no control in the same room{f' {goal[0]:02X}/{goal[1]:02X}' if goal else ''} within {secs} s: rooms "
               f"{[c.room() for c in copies]}, controls held {[word(c) for c in copies]}")
    return False


def next_room(c):
    return (4, 6) if c.room() == (4, 9) else (4, 9)


def asked(host, m, copies):
    """When the Host's game really asked for the room change: it holds one until it's safe."""
    done = lambda: find(host.since(m), "follow: debug warp: asked for world") + find(host.since(m), "follow: debug warp NOT done")
    bench.wait("the room change asked", done, 20, copies, step=0.02)
    if "NOT done" in done()[0]:
        raise setup(f"the Host's game never let the room change start: {done()[0][13:]}")
    return i11.at(done()[0])


def titles(copies, a, words):
    for c in copies:
        bench.set_title(c.hwnd, f"{os.environ.get('KH2COOP_BENCH_LABEL') or a.scenario} ({NAME[c.name]})  [{words}]")


def cut_half(copies, a, out):
    """N3. A player is in the middle of a move (--pick, --by) when the Host changes room (--what leave) or a scene starts (--what scene).
    The scene is the room's own walk-in one for a Limit, a summon, a Drive and a get-up; the freeze, the die and the ride exist only
    where no such scene is, so there the Host's room change leads into a scene. PASS = both arrive in the same room, both walk, both
    games show the same bodies, nobody stays faded out or in a Drive Form without its body; and after a Revert or Dismiss of what may
    go on, nothing of the move is left and Donald and Goofy are back in both games. A cut that comes after the move's end is a setup
    failure. --case broken (FORCED FAILURE): that player's controls are held off after the cut: it must FAIL with "can't walk"."""
    host, scene = copies[0], a.what == "scene"
    if BROKEN:
        titles(copies, a, "FORCED FAILURE CASE: one player's controls are held off after the cut")
    move = Move(copies, a, out)
    p, m, goal = move.p, {c.name: c.mark() for c in copies}, None
    try:
        if scene and move.scene_here:
            how = "a scene starts"
            move.sleep_until(move.age - 0.45)  # it starts about 0.45 s after both stand in its area
            began, put, end = lambda: story(p.since(m[p.name])), 0.0, time.time() + 20
            while not began():
                i11.alive_or_fail(copies)
                if time.time() > end:
                    raise setup("no scene 20 s after both were put into its area")
                if time.time() - put > 1:
                    put = time.time()
                    for c in copies:
                        bench.debug(c.name, 15, *AREA, fmt="<Iifff")
                time.sleep(0.01)
            when = i11.at(began()[0])
        else:
            if scene:
                how, goal = "the Host leaves into a scene", (6, 5)
                for c in copies:
                    write_mem(c, c.game.base + LAST_EXIT, bytes([6, 5, 0, 0]) + b"\xff" * 6)  # where that scene leads (scene_exit)
            else:
                how, goal = "the Host changes room", next_room(host)
            move.sleep_until(move.age)
            if scene:
                bench.debug("A", 12, 6, 6, 0, 0, 65, 65, 65, 0, fmt="<IiBBBBHHHH")
            else:
                bench.warp(*goal)
            when = asked(host, m["A"], copies)
        if not move.cut(when, how, out):
            return False
        arrived = through(copies, m["A"], out, goal)
        if own := find(p.since(m[p.name]), "load barrier: loading"):
            age, on = move.at(i11.at(own[0]))
            out.append(f"   the {NAME[p.name]}'s own game left the room at {age:.2f} s of it, {'still going on' if on else 'over by then'}")
        if not arrived:
            return False
    finally:
        move.stop.set()
    held = threading.Event()
    try:
        if BROKEN:
            def hold():
                while not held.is_set():
                    write_mem(p, p.game.base + WORD, struct.pack("<I", read_u(p, p.game.base + WORD) | 1))
                    time.sleep(0.01)
            threading.Thread(target=hold, daemon=True).start()
        if not check(copies, a, out, "after the cut"):
            return False
    finally:
        held.set()
    kept = form(p), t.summon_view(p)[0]
    if kept[0]:
        t.revert_form(p)
    elif kept[1]:
        p.game.pad.run(["tap", "down", "wait", "500", "tap", "cross", "wait", "500"])  # Dismiss, as summon_sync
    out.append(f"   the {NAME[p.name]} came through with Drive Form {kept[0]}, summon {kept[1]}{': ended with the menu' if any(kept) else ''}")
    time.sleep(6 if any(kept) else 0)
    if host.room() not in ((4, 9), (4, 6)):  # Donald and Goofy are sure to be there
        m2, goal = host.mark(), next_room(host)
        bench.warp(*goal)
        if not through(copies, m2, out, goal, 90):
            return False
    return check(copies, a, out, "at the end", last=True)


def cut_closed(copies, a, out):
    """N10. The game of the player in the middle of a move (--pick, --by) closes; --case other: the other player's closes, and the one
    held by the boss or turned into a die goes on. The one left picks Continue Alone with the pad. PASS = it walks and its Attack
    works, in that room and in the next one it goes to; no body, summon, Limit, form or hold of the move is left, and Donald and
    Goofy are there. --case broken (FORCED FAILURE): nobody picks Continue Alone: it must FAIL with "can't walk" and two players' bodies."""
    move = Move(copies, a, out)
    try:
        gone, left = (move.o, move.p) if i11.CASE == "other" else (move.p, move.o)
        titles([left], a, f"THE TEST CLOSES THE {NAME[gone.name].upper()}'S GAME ON PURPOSE, not a crash"
               + ("; FORCED FAILURE CASE: nobody picks Continue Alone" if BROKEN else ""))
        move.sleep_until(move.age)
        m, when = left.mark(), i11.clock()
        gone.proc.kill()
        move.stop.set()
        if not move.cut(when, f"the {NAME[gone.name]}'s game closes", out):
            return False
    finally:
        move.stop.set()
    if BROKEN:
        bench.wait("the 'Connection lost' screen", lambda: find(left.since(m), "opening the 'Connection lost' screen"), 60, [left])
        time.sleep(3)
        return check([left], a, out, "nobody picked Continue Alone")
    t.pick_alone(left, m, out)  # its own walk is only told: a boss's fight starts over here and he can hold us again
    if not find(left.since(m), "link menu: Continue Alone picked"):
        out.append("FAIL: Continue Alone can't be picked")
        return False
    if not through([left], left.mark(), out, secs=60) or not check([left], a, out, "alone in that room"):
        return False
    m, goal = left.mark(), next_room(left)
    bench.warp(*goal, copy=left.name)
    return through([left], m, out, goal, 60) and check([left], a, out, "alone in the next room", last=True)


def summon_limit(copies, a, out):
    """TODO 1.534. The --by player's Stitch is coming in (--case late: already out) when the other player, in Limit Form, uses Sonic
    Blade. That Limit sends the companions away in both games, and a summon stands in Donald's place: up to 0.1.2 Stitch went too, and
    his player stayed in the summon's pose for good. PASS = Stitch is there in both games after the Limit, his player walks, the
    Dismiss works, and Donald and Goofy are back in both games.
    --case leaving: his player dismisses him just before the Limit ends, so the companions are called back while he still stands in
    Donald's place. PASS = both back, each with a place in the formation. Up to `7fc39b94`: Goofy got none, and the game crashed."""
    p, o = (copies[1], copies[0]) if a.by == "B" else copies
    late, leaving = i11.CASE in ("late", "leaving"), i11.CASE == "leaving"
    field(copies, a)
    for c in copies:
        bench.debug(c.name, 20, 1)  # the battle state: no Limit without it
    time.sleep(2)
    if t.drive_form(o, [3]) != 3:
        raise setup(f"the {NAME[o.name]} never got into Limit Form")
    time.sleep(5)
    t.fill_mp(o)
    m, there = {c.name: c.mark() for c in copies}, lambda c: bool(bench.actor_by_model(c, "N_HB040_BTL"))
    summon(copies, p, o, None)
    try:
        bench.wait("Stitch's entrance", lambda: find(p.since(m[p.name]), "scene log: cutscene 're_n_hb040"), 30, copies)
    except bench.Failed as e:
        raise setup(e) if "timed out" in str(e) else e
    came = i11.clock()
    time.sleep(13 if late else 2)  # it lasts 10 s
    begun = lambda: find(o.since(m[o.name]), "limit sync: our Limit started")
    for _ in range(3):
        o.game.pad.run(["hold", "l1", "400", "hold", "l1+circle", "50"])
        if wait_on(copies, begun, 2):
            break
    else:
        raise setup(f"the {NAME[o.name]}'s Sonic Blade never started")
    age, posed = i11.at(begun()[0]) - came, motion(p) == 252
    end, pressed = time.time() + 40, False
    if leaving:
        p.game.pad.run(["tap", "down", "wait", "300"])  # on Dismiss
    while time.time() < end and not find(o.since(m[o.name]), "our Limit's end ran"):
        i11.alive_or_fail(copies)
        last = find(o.since(m[o.name]), "menu: command 0x2bc")  # the last blow: the Limit ends 1.5 s after it, 0.15 s later over here
        if leaving and last and not pressed:
            time.sleep(max(0.0, i11.at(last[0]) + 1.3 - i11.clock()))
            p.game.pad.run(["tap", "cross"])
            pressed = True
        o.game.pad.run(bench.MASH_TRIANGLE)
    for c in copies:
        bench.debug(c.name, 20, 0)
    out.append(f"the {NAME[o.name]}'s Limit began {age:.1f} s into Stitch's entrance, the {NAME[p.name]} {'in' if posed else 'out of'} its pose")
    if posed == late:
        raise setup("the Limit missed the moment meant")
    if leaving:
        gone = None
        while time.time() < end and gone is None:
            i11.alive_or_fail(copies)
            gone = None if t.summon_view(p)[0] else i11.clock()
            time.sleep(0.02)
        said = [i11.at(l[0]) if l else 0.0 for l in (find(p.since(m[p.name]), s) for s in ("trap_friend_start_leave(N_HB040", "the other player's Limit ended"))]
        out.append(f"dismissed at {said[0]:.2f}, the Limit's end heard at {said[1]:.2f}, he was gone at {gone or 0:.2f}")
        if not gone or not 0 < said[0] < said[1] < gone:
            raise setup("the Limit didn't end while he was leaving")
        time.sleep(4)
        i11.alive_or_fail(copies)
        slots = [read_u(p, p.game.base + 0x2A239B0 + 8 * i, 8) for i in (0, 1)]
        places = [read_u(p, s + 0xE0C, 4) if s else None for s in slots]
        out.append(f"the {NAME[p.name]}'s two companions have places {places} in the formation: {'right' if places == [1, 2] else 'WRONG'}")
        t.revert_form(o)
        time.sleep(6)
        return check(copies, a, out, "at the end", last=True) and places == [1, 2]
    wait_on(copies, lambda: motion(p) != 252, 15)
    wait_on(copies, lambda: there(o), 6)
    time.sleep(2)
    here, far = {NAME[c.name]: there(c) for c in copies}, walks(p)
    for _ in range(3):
        if not t.summon_view(p)[0]:
            break
        p.game.pad.run(["tap", "down", "wait", "500", "tap", "cross", "wait", "500"])  # Dismiss, as summon_sync
        wait_on(copies, lambda: not t.summon_view(p)[0], 5)
    left = t.summon_view(p)[0]
    good = all(here.values()) and far > 60 and not left
    out.append(f"after it: Stitch there {here}, the {NAME[p.name]} walked {far}, after the Dismiss the summon state is {left}: {'right' if good else 'WRONG'}")
    if not good:
        return False
    t.revert_form(o)
    time.sleep(6)
    return check(copies, a, out, "at the end", last=True)


t.SCENARIOS.update({"cut_half": cut_half, "cut_closed": cut_closed, "summon_limit": summon_limit})

if __name__ == "__main__":
    sys.exit(t.main())
