"""The powers storm (docs/BENCHES.md, N2): both players use everything at random and at the same time, among Dusks that keep coming.

    py tools/test_powers.py powers_storm --slot 59 [--seconds 240] [--seed 1] [--case broken] [test_extra_copy.py's options]
--seed repeats the same draws (the games' own timing still differs); every action is listed with its clock time, as in the logs.
--case broken, once the storm is over, keeps the Host's MP and Drive gauge at 0 and holds the Client's player still from outside: the run
must then FAIL.
"""
import os, random, re, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import test_issue11 as i11  # noqa: E402  (also takes --case out of the arguments)
import test_extra_copy as t  # noqa: E402
from test_windows import FROZEN, NAMES, menu, walk  # noqa: E402
from test_extra_copy import bench, find, head, peek, read_u, write_mem  # noqa: E402

SEED = 1
if "--seed" in sys.argv:
    _i = sys.argv.index("--seed")
    SEED = int(sys.argv[_i + 1])
    del sys.argv[_i:_i + 2]
BROKEN = i11.CASE == "broken"
DUSKS = 4
# The forms a player may take beside the other's (Valor with Wisdom, Limit Form with any), as blade_drive_storm has them.
FITS = {0: (1, 2, 3, 4, 5), 1: (2, 3), 2: (1, 3), 3: (1, 2, 4, 5), 4: (3,), 5: (3,)}
WANTED = {"form": 2, "limit": 2, "summon": 1, "menu": 2}  # real ones per player in 240 s; fewer = the storm didn't happen
TOP, LIMITS, SUMMON, DISMISS = (4, 5), 0x51, 0x48, 0x13C  # commands: Drive or Revert (the first page's last), the companions' Limit, Summon, Dismiss
swing = lambda m: 150 < (m or 0) < 200  # F1786: Sora's own swings (a hit he takes, a block or a grab isn't one)

form_of = lambda c: read_u(c, c.game.base + 0x9ACDD4, 1)
summon_of = lambda c: t.summon_view(c)[0]  # 0 none, 2 from the press on, 1 its entrance, 2 out, 3 leaving (L1508)
sheet = lambda c: read_u(c, head(c) + 0x5C0, 8)


def full_gauge(c):
    write_mem(c, sheet(c) + 0x1B0, bytes([100, read_u(c, sheet(c) + 0x1B2, 1)]))


def until(cond, secs, step=0.1):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return True
        time.sleep(step)
    return bool(cond())


def turn_page(c, *want):
    """The command menu on the page with one of these commands: TOP the first (Attack to Drive), LIMITS the second (Attack, Summon, Party,
    Limit). Left backs out of an open list and turns the pages (a Limit leaves the second one up)."""
    for _ in range(6):
        cmds = set(t.menu_cmds(c)[1])
        if cmds & set(want):
            return True
        if cmds & set(TOP):  # the first page: Left is only known to turn it from Drive, its last entry (F76)
            t.cursor_to(c, lambda i, x, n: i == n - 1)
        c.game.pad.run(["tap", "left", "wait", "1000"])
    return False


class Player(threading.Thread):
    """One player's storm. Only this thread reads this game's log. Its buttons for a menu go out under keys[its name], so the other player's
    pause can't open in the middle of a pick (a stray Down and Cross there could leave the game)."""

    def __init__(self, c, other, keys, forms, stop):
        super().__init__(daemon=True)
        self.c, self.other, self.keys, self.forms, self.stop = c, other, keys, forms, stop
        self.rnd, self.log = random.Random(f"{SEED} {c.name}"), []
        self.done = dict.fromkeys((*WANTED, "revert", "dismiss", "attack"), 0)
        self.tried = dict(self.done)
        self.models, self.limiting, self.stuck, self.error = set(), False, [], None  # stuck: for good, it ends the storm
        self.refused = 0  # Dismisses in a row that its summon didn't take

    def run(self):
        while not self.stop.is_set():
            try:
                self.c.lines()
                if self.c.crash or not self.c.alive():
                    return
                self.step()
            except (OSError, struct.error, bench.Failed) as e:  # the game is gone, or an address read (written: Failed) in the middle of a change
                if not self.c.alive():
                    return
                self.log.append([t._clock(), "-", False, f"read fault {e}"])
                time.sleep(0.5)
            except Exception as e:  # noqa: BLE001 (a fault of this script: reported as one)
                self.error = f"{type(e).__name__}: {e}"
                return

    def step(self):
        c, o = self.c, self.other
        with self.keys[c.name]:  # nobody's pause: a save point's menu, or a pause that came late. No Cross may fall into it
            if menu(c) != 0xFF and not close_menu(c):
                self.log.append([t._clock(), "-", False, f"window {menu(c):#x} doesn't close"])
                time.sleep(1)
                return
        self.forms[c.name] = form_of(c)  # one may have run out
        if summon_of(c):
            kinds = ["attack", "menu", "dismiss"]
        elif form_of(c):
            kinds = ["attack", "menu", "revert"] + ["limit"] * (form_of(c) == 3)
        else:
            kinds = ["attack", "menu", "form"] + ["limit"] * (not summon_of(o))  # one summon at a time; it takes the companions
            if not summon_of(o) and self.forms[o.name] in (0, 3) and not self.busy():  # it needs both: the other's form or Limit has none
                kinds.append("summon")
        kind = self.rnd.choices(kinds, [1 / (1 + self.tried[k]) ** 2 for k in kinds])[0]  # the ones it did least come first
        self.tried[kind] += 1
        row = [t._clock(), kind, False, "cut short"]
        self.log.append(row)  # before it runs: a crash in the middle leaves it on the list
        ok, what = getattr(self, "do_" + kind)()
        self.done[kind] += bool(ok)
        if kind == "summon" and not ok:  # the other player's move took the companions first: it stays the next in line
            self.tried[kind] -= 1
        row[2:] = bool(ok), what
        time.sleep(self.rnd.uniform(0.2, 1.5))

    def do_attack(self):
        c = self.c
        foes, me = c.game.enemies(True), c.game.sora()
        with self.keys[c.name]:
            if foes and me:
                x, _, z = min(foes, key=lambda q: (q[0] - me[0]) ** 2 + (q[2] - me[2]) ** 2)
                c.game.goto(x, z, 120, 1.5)
            t.cursor_to(c, lambda i, cmd, n: i == 0)
            c.game.pad.run(["tap", "cross", "wait", "250"] * self.rnd.randint(2, 6))
        return bool(foes), f"{len(foes)} enemies"

    def do_form(self, form=0):
        c, o = self.c, self.other
        with self.keys["forms"]:  # said before the press: both could pick the same one in the wait
            theirs = self.forms[o.name] or form_of(o)
            fits = (3,) if summon_of(o) or self.busy() else FITS.get(theirs, (3,))
            fits = [f for f in fits if f != theirs]
            if not fits:
                return False, "none fits beside the other's"
            form = form or self.rnd.choice(fits)
            self.forms[c.name] = form
        write_mem(c, c.game.base + t.ANTI_POINTS, struct.pack("<i", 0))
        with self.keys[c.name]:
            got = t.drive_form(c, [form]) if turn_page(c, *TOP) else 0
        if not got and until(lambda: form_of(c), 8):  # on a slow link, or once a summon has gone, it comes later than drive_form waits
            got = form_of(c)
        self.forms[c.name] = got or form_of(c)
        return got == form, f"{t.FORM_NAMES[form]}{'' if got == form else f': form {got} taken'}"

    def do_revert(self):
        c = self.c
        with self.keys[c.name]:
            if turn_page(c, *TOP):
                t.revert_to_sora(c)
        ok = until(lambda: not form_of(c), 6)
        self.forms[c.name] = form_of(c)
        return ok, ""

    def busy(self):
        """The other player's Limit with a companion runs."""
        return self.peer.limiting

    def do_limit(self):
        c, own = self.c, form_of(self.c) == 3
        if not own and self.busy():
            return False, "the other's Limit runs"
        t.fill_mp(c)
        with self.keys[c.name]:
            if own:
                cmd = self.rnd.choice(list(t.LIMIT_SPECIALS))
                there = turn_page(c, *TOP) and t.special_cursor(c, cmd)[2]
            else:
                there = turn_page(c, LIMITS) and t.cursor_to(c, lambda i, x, n: x == LIMITS)
                if there:
                    c.game.pad.run(["tap", "cross", "wait", "800"])
                    cmds = t.menu_page(c)[1]
                    there = bool(cmds) and LIMITS not in cmds  # greyed: the list doesn't open
                    n = self.rnd.randrange(len(cmds)) if there else 0
                    there = there and t.cursor_to(c, lambda i, x, count: i == n)
                    cmd = t.menu_page(c)[3]
            m = c.mark()
            if there:
                c.game.pad.run(["tap", "cross", "wait", "300"])
            started = there and until(lambda: find(c.since(m), "our Limit started"), 3)
            if not started:
                c.game.pad.run(["tap", "circle", "wait", "400"] * 2)
                return False, "greyed" if not there else f"{cmd:#x} refused"
        self.limiting, t0 = not own, time.time()
        ended = lambda: find(c.since(m), "our Limit's end ran")
        while time.time() - t0 < 60 and not ended() and not c.crash and c.alive():
            c.game.pad.run(bench.MASH_TRIANGLE)
        self.limiting = False
        if not ended():
            self.stuck.append(f"{t._clock()} Limit {cmd:#x} never ended")
        return True, f"{t.LIMIT_SPECIALS.get(cmd, 'with a companion')} {cmd:#x}, {time.time() - t0:.0f} s"

    def do_summon(self):
        c, pick = self.c, self.rnd.randrange(4)
        full_gauge(c)
        with self.keys[c.name]:
            if not turn_page(c, SUMMON) or not t.cursor_to(c, lambda i, x, n: x == SUMMON):
                return False, "no Summon entry"
            c.game.pad.run(["tap", "cross", "wait", "1500"] + ["tap", "down", "wait", "300"] * pick + ["tap", "cross", "wait", "300"])
            if not until(lambda: summon_of(c), 6):
                c.game.pad.run(["tap", "circle", "wait", "400"] * 2)
                return False, f"entry {pick} refused"
        until(lambda: summon_of(c) != 2, 25)  # its entrance: 2 before it is only the press (and no summon is there yet)
        until(lambda: summon_of(c) != 1, 40)
        out, self.refused = summon_of(c) == 2, 0
        model = t.summon_view(c)[2][0].split(":")[0]
        self.models |= {model} - {"-", "?"}
        if summon_of(c) == 1:
            self.stuck.append(f"{t._clock()} the entrance of its summon {model} never ended")
        return out, model

    def do_dismiss(self):
        c = self.c
        if not until(lambda: summon_of(c) != 1, 20):
            return False, "its entrance never ended"
        pressed = 0
        for _ in range(4):
            if summon_of(c) != 2:
                break
            with self.keys[c.name]:  # Dismiss stands in Summon's place on the second page (F76)
                if turn_page(c, DISMISS) and t.cursor_to(c, lambda i, x, n: x == DISMISS):
                    c.game.pad.run(["tap", "cross", "wait", "3500"])
                    pressed += 1
        if summon_of(c) != 2:
            self.refused = 0
            return not summon_of(c), ""
        with self.keys[c.name]:
            far, model, plays = walk(c), t.summon_view(c)[2][0].split(":")[0], bench.motion(c, head(c))
        self.refused += 1
        if far < 10 or self.refused > 1:  # one refusal alone may be a bad moment (a hit); no step in four directions isn't
            sent = [l[:12] for l in c.all if f"limit sync: our {model} leaves" in l]  # the fault of 2026-12-30
            self.stuck.append(f"{t._clock()} its summon {model} takes no Dismiss (pressed {pressed} times), its player walks {far} (motion {plays})" +
                              (f"; the other player's Limit sent {model} away at {sent[-1]}" if sent else ""))
        return False, f"{model} stays, its player walks {far}"

    def do_menu(self):
        c = self.c
        with self.keys["A"], self.keys["B"]:  # always in this order
            if menu(c) != 0xFF:
                return False, f"a window was open ({menu(c):#x})"
            c.game.pad.run(["tap", "start", "wait", "1200"])
            opened = menu(c)
            time.sleep(self.rnd.uniform(0.5, 2.5))
            shut = close_menu(c) and until(lambda: menu(self.other) == 0xFF, 4)
        if opened != 0xFF and not shut:
            self.stuck.append(f"{t._clock()} menu {opened:#x} didn't close in both games")
        return opened != 0xFF and shut, f"{opened:#x}"


def close_menu(c):
    for key in ("start", "start", "circle", "circle"):
        if until(lambda: menu(c) == 0xFF, 0.3):
            return True
        c.game.pad.run(["tap", key, "wait", "1200"])
    return menu(c) == 0xFF


def shown(c, o):
    """The form and the summon of c's player, in its own game and as o's game shows them; the last one says they agree."""
    o.lines()
    looks = [m for m in (re.search(r"now looks like object (0x\w+) \(form (\d+),", l) for l in o.all) if m]
    form, seen, copy = form_of(c), int(looks[-1][2]) if looks else 0, t.copy_actor(o)
    body = read_u(o, copy + 0x914) if copy else 0  # the body it wears right now (its row +0x918 stays the base one), not only what the log said
    state, _, slots, _ = t.summon_view(c)
    model = slots[0].split(":")[0] if state == 2 else ""
    there = bool(model and bench.actor_by_model(o, model))
    same = form == seen and bool(copy) and (not looks or body == int(looks[-1][1], 16)) and (not model or there)
    return f"the {NAMES[c.name]}: form {form}, in the other game form {seen} (body {body:#x}); summon {model or 'none'}, in the other game {there}", same


def agreed(c, o):
    """shown(), given 5 s: a form or a summon may run out just as it's read, and the other game hears of it later."""
    until(lambda: shown(c, o)[1], 5, 0.3)
    return shown(c, o)


def powers_storm(copies, a, out):
    """Save 59, the town square with 4 Dusks (new ones as they fall): for --seconds (240) the Host and the Client each pick at random, both at
    the same time: a Drive Form, a Revert, a Limit (with a companion, or Limit Form's own), a summon, its Dismiss, the pause, attacks.
    PASS = no crash; as it stops each game shows the other player's form and summon; after a last Drive and Revert of each, both walk and
    attack, no summon is left, Donald and Goofy stand in both games, the Drive gauge works and an empty MP gauge fills again.
    A player stuck for good (a summon that takes no Dismiss, a Limit or a window that never ends) ends it early: FAIL, 'STUCK' says why."""
    secs = 240 if a.seconds == 420 else a.seconds
    print(f"seed {SEED}, {secs} s")
    out.append(f"seed {SEED}, {secs} s")
    host, client = copies
    t.fx_room(copies, a, out)
    spot = t.actor_pos(host, t.head(host))  # a place with floor, for Dusks that fall (Donald and Goofy may have beaten the first four)
    for i, c in enumerate(copies):  # by the Dusks, off the save point (Triangle opens its menu there, and it fills HP and MP)
        bench.debug(c.name, 15, spot[0] + 80.0 * i, spot[1] - 30.0, spot[2], fmt="<Iifff")
    time.sleep(2)
    stop, forms = threading.Event(), {"A": 0, "B": 0}
    keys = {k: threading.Lock() for k in ("A", "B", "forms")}
    players = [Player(host, client, keys, forms, stop), Player(client, host, keys, forms, stop)]
    players[0].peer, players[1].peer = players[1], players[0]
    for p in players:
        p.start()
    need = {k: max(1, round(n * secs / 240)) for k, n in WANTED.items()}
    few = lambda: [f"the {NAMES[p.c.name]} {k} {p.done[k]} of {n}" for p in players for k, n in need.items() if p.done[k] < n]
    end, dusks, sunk = time.time() + secs, 0, 0
    # up to half as long again when the draw hasn't given each player their share yet
    while time.time() < (end + secs / 2 if few() else end) and all(p.is_alive() and not p.stuck for p in players) and all(c.alive() for c in copies):
        time.sleep(3)
        try:
            for x, model in bench.actors(host):  # behind a wall of the square there's no floor: one there falls for ever, alive, and no new one comes
                if model.startswith("M_EX") and t.actor_pos(host, x)[1] > spot[1] + 1000:
                    write_mem(host, x + 0x670, struct.pack("<3f", spot[0], spot[1] - 100, spot[2]))
                    sunk += 1
            missing = DUSKS - len(host.game.enemies(True))
        except (OSError, bench.Failed):
            continue
        if missing > 0 and menu(host) == 0xFF:
            bench.debug("A", 19, 0x13E | missing << 16)
            dusks += missing
    stop.set()
    for p in players:
        p.join(120)
    for at, name, kind, ok, what in sorted((at, NAMES[p.c.name], kind, ok, what) for p in players for at, kind, ok, what in p.log):
        out.append(f"  {at} {name}: {kind} {what}{'' if ok else ' (not done)'}")
    for p in players:
        out.append(f"the {NAMES[p.c.name]} did {p.done}; summons {sorted(p.models)}")
    out.append(f"{dusks} more Dusks came, {sunk} times one was put back on the floor")
    i11.alive_or_fail(copies)
    if any(p.is_alive() or p.error for p in players):
        raise bench.Failed(f"SETUP FAILURE: the script stopped: {[p.error or ('still in an action' if p.is_alive() else '-') for p in players]}")
    good = True

    def check(what, right):
        nonlocal good
        good = good and bool(right)
        out.append(f"{what}: {'right' if right else 'WRONG'}")

    # quiet, with whatever each still wears or has out
    for c in copies:
        close_menu(c)
    until(lambda: all(summon_of(c) != 1 for c in copies), 20)
    time.sleep(6)
    for c, o in ((host, client), (client, host)):
        text, same = agreed(c, o)
        check("as the storm stopped, " + text, same)
    for p in players:
        if summon_of(p.c) and not p.stuck:
            p.do_dismiss()
        if form_of(p.c):
            p.do_revert()
        check(f"the {NAMES[p.c.name]} is plain again (form {form_of(p.c)}, summon {summon_of(p.c)})", not form_of(p.c) and not summon_of(p.c))
    if any(p.stuck for p in players):  # what follows could only say it again, two minutes later
        for c in copies:
            bench.screenshot(c.hwnd, os.path.join(t.OUT, f"powers_storm_{c.name}.png"))
        out.extend(f"STUCK, the {NAMES[p.c.name]}: {s}" for p in players for s in p.stuck)
        return False
    time.sleep(10)  # the companions come back
    i11.alive_or_fail(copies)
    held = threading.Event()

    def hold():  # --case broken
        while not held.wait(0.03):
            try:
                write_mem(host, sheet(host) + 0x180, bytes(4))
                write_mem(host, sheet(host) + 0x1B0, bytes(2))
                write_mem(client, client.game.base + FROZEN, struct.pack("<I", read_u(client, client.game.base + FROZEN) | 1))
            except (OSError, bench.Failed):  # a change of body in that moment, or the game is closed
                pass
    if BROKEN:
        threading.Thread(target=hold, daemon=True).start()
    try:
        # the Drive gauge: a last Drive of each, seen in the other game, and back
        for p, form in zip(players, (1, 2)):
            took = p.do_form(form)[0]
            time.sleep(4)
            mode = read_u(p.c, sheet(p.c) + 0x1AF, 1)
            text, same = agreed(p.c, p.other)
            check(f"a last Drive, {text}, gauge mode {mode} (2 = counting down)", took and same and mode == 2)
        for p in players:
            if form_of(p.c):
                p.do_revert()
        time.sleep(12)
        for c, o in ((host, client), (client, host)):
            text, same = agreed(c, o)
            check("after it, " + text, same and not form_of(c))
            full_gauge(c)
        time.sleep(2)
        models = players[0].models | players[1].models
        for c in copies:
            left = [m for m in models if bench.actor_by_model(c, m)]
            check(f"the {NAMES[c.name]}'s game: (Donald, Goofy) {t.party_now(c)}, summons left {left}", all(t.party_now(c)) and not left)
            mode, part, bars, most = read_u(c, sheet(c) + 0x1AF, 1), *peek.read(c.game.h, sheet(c) + 0x1B0, 3)
            check(f"the {NAMES[c.name]}'s Drive gauge: mode {mode} (1 = plain), {bars} of {most} bars", mode == 1 and bars == most)
            bench.debug(c.name, 31, 1)  # MP 0, to fill again by itself
        time.sleep(1)
        for c in copies:
            if read_u(c, sheet(c) + 0x180) > read_u(c, sheet(c) + 0x184) // 2:
                raise bench.Failed(f"SETUP FAILURE: the {NAMES[c.name]}'s MP was never emptied")
        t0 = time.time()
        for c in copies:
            far = walk(c)
            turn_page(c, *TOP)
            t.cursor_to(c, lambda i, cmd, n: i == 0)
            moves = []
            for _ in range(3):
                c.game.pad.run(["tap", "cross"])
                until(lambda: moves.append(bench.motion(c, head(c))) or swing(moves[-1]), 1, 0.02)
            check(f"the {NAMES[c.name]} walked {far}, attack motions {sorted({m for m in moves if swing(m)})}", far > 50 and any(map(swing, moves)))
        mp = lambda c: (read_u(c, sheet(c) + 0x180), read_u(c, sheet(c) + 0x184))
        back = until(lambda: all(mp(c)[0] == mp(c)[1] for c in copies), 75, 0.5)
        check(f"MP back {time.time() - t0:.0f} s after it was emptied: Host {mp(host)}, Client {mp(client)}", back)
    finally:
        held.set()
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(t.OUT, f"powers_storm_{c.name}.png"))
    i11.alive_or_fail(copies)
    if few() and good:  # a fault found stays the verdict: it may be why the rest never came
        out.append(f"SETUP FAILURE: too few real moves: {', '.join(few())}")
        return False
    return good


t.SCENARIOS.update({f.__name__: f for f in (powers_storm,)})
if __name__ == "__main__":
    sys.exit(t.main())
