"""Films scenes for the release video: a script plays Sora (copy A, the Host), you play Roxas (copy B) with your pad.

Usage: py tools/film_play.py <scene>[,<scene>...] [--seconds 75] [--auto] [--pad 0]
       py tools/film_play.py all | list
       py tools/film_play.py --check        (the target pick's self-check, no game)

One launch, save 59, then a warp per scene. Sora follows Roxas (your idea 2026-12-26): he runs after him, fights only the
enemies near him and leaves a fight when Roxas does. He locks on, attacks on the ground and in the air, presses reaction
commands and casts Thunder (MP refilled), alone until the scene's time is up. --auto: nobody at the pad, the same script plays Roxas too (a dry run). Each window is recorded
by itself at 1080p60, no sound: build/video/play/<scene>_<A|B>_<time>.mp4. God mode, as every bench.
"""
import argparse
import math
import os
import random
import struct
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bench  # noqa: E402
import launch_pair  # noqa: E402
import peek  # noqa: E402
import test_extra_copy as x  # noqa: E402
from nav import LIST_HEAD  # noqa: E402
from vpad import buttons  # noqa: E402

OUT = os.path.join(bench.ROOT, "build", "video", "play")
SAVE = 59
# scene: (what it is, world, room, (map, battle, event) programs, how Sora plays it)
SCENES = {
    "christmas": ("Christmas Town, both in costume", 0x0E, 0x06, (1, 11, 0), "fight"),
    "halloween": ("Halloween Town, both in costume", 0x0E, 0x00, (2, 11, 0), "fight"),
    "tron": ("Space Paranoids, both in costume", 0x11, 0x01, (5, 10, 0), "fight"),
    "forms": ("Hollow Bastion: Sora in Valor, you take Wisdom", 0x04, 0x09, (0, 11, 0), "forms"),
    "data_roxas": ("Data Roxas against Sora and Roxas", 0x12, 0x15, (99, 99, 99), "fight"),
    "data_axel": ("Data Axel", 0x02, 0x14, (213, 213, 213), "fight"),
    "crowd": ("1000 Heartless", 0x04, 0x11, (66, 66, 66), "fight"),
    "revive": ("1000 Heartless: you are knocked out every 20 s, Sora revives you", 0x04, 0x11, (66, 66, 66), "revive"),
    "carpet": ("Genie Jafar, each on a carpet", 0x07, 0x05, (62, 62, 62), "ride"),
    "cycles": ("Light Cycles", 0x11, 0x02, (0x3D, 0x3D, 0x3D), "cycles"),
}
# The rooms' own enemies come where a player walks and stay away once beaten: these are made in front of Sora (object
# id, how many) whenever fewer than 3 are left near him.
WAVES = {"christmas": ((0x6F1, 3), (0x4C4, 4), (0x723, 3)),   # Toy Soldier, Shadow, Trick Ghost
         "halloween": ((0x77, 4), (0x4C4, 5), (0x723, 3)),    # Wight Knight, Shadow, Trick Ghost
         "tron": ((0x72F, 4), (0x737, 3), (0x73C, 3)),        # Soldier, Surveillance Robot, Emerald Blues
         "forms": ((0x12D, 4), (0x12E, 6), (0x13E, 4))}       # Soldier, Shadow, Dusk
SHORTCUTS = {"circle": x.THUNDERS, "triangle": x.CURES}  # what Sora casts, by the shortcut's button
FACES = ("circle", "triangle", "square", "cross")        # the save's order
COMBO = ["tap", "cross", "wait", "150"]


LEASH = 650   # an enemy farther than this from the other player is left alone; so is a fight, once he is this far away
BESIDE = 260  # how close he comes when he only follows


def flat(p, q):
    return math.hypot(p[0] - q[0], p[2] - q[2])


def target(me, mate, foes):
    """The enemy to fight: the nearest to Sora among those near the other player; None = follow him."""
    foes = [f for f in foes if abs(f[1] - me[1]) < 1500]  # the mod parks an enemy the Host doesn't have far below the room
    if not mate:
        return min(foes, key=lambda f: flat(me, f), default=None)
    if flat(me, mate) > 1.5 * LEASH:
        return None
    return min((f for f in foes if flat(mate, f) < LEASH), key=lambda f: flat(me, f), default=None)


def sheet(c):
    """The player's stat sheet (0 without a Sora)."""
    head = c.game.q(c.game.base + LIST_HEAD)
    return c.game.q(head + 0x5C0) if head else 0


def said(c, mark, words):
    return any(words in l for l in c.since(mark))


def knock_out(host, friend):
    """A lethal hit on Roxas through the Host's game, at 1 HP so his Second Chance can't save him (it trims a hit only
    above 1 HP; with god mode he was back at full HP for each one). The log mark, None if he stayed up."""
    mark = friend.mark()
    bench.debug("B", 16, 1)  # hits leave him at 1 HP instead of full
    for _ in range(6):
        bench.debug("A", 3, 9999)
        time.sleep(1)
        if said(friend, mark, "down instead of dead"):
            break
    bench.debug("B", 16, 0)
    return mark if said(friend, mark, "down instead of dead") else None


def refill(c, drive=False):
    """MP full with no MP charge (thunder_aim's way); drive: the Drive gauge too."""
    s = sheet(c)
    if not s:
        return
    x.write_mem(c, s + 0x180, struct.pack("<I", x.read_u(c, s + 0x184)))
    x.write_mem(c, s + 0x1C0, struct.pack("<f", 0.0))
    if drive and not x.read_u(c, c.game.base + 0x9ACDD4, 1):
        x.write_mem(c, s + 0x1B0, bytes([100, x.read_u(c, s + 0x1B2, 1)]))


def set_shortcuts(c):
    """Thunder and Cure on the shortcuts, in memory (the bench's saves are never written). Returns the buttons set."""
    at = c.game.base + x.SHORTCUTS
    cuts, spells, done = list(struct.unpack("<4H", peek.read(c.game.h, at, 8))), [], []
    for i in range(6):
        data = x.read_u(c, c.game.base + 0x2A23A80 + 0x50 * i + 0x48, 8)
        spells.append(x.read_u(c, data + 0x26, 2) if data else 0)
    for face, family in SHORTCUTS.items():
        have = next((s for s in spells if s in family), 0)
        if have:
            cuts[FACES.index(face)] = have
            done.append(face)
    x.write_mem(c, at, struct.pack("<4H", *cuts))
    return done


class Player:
    """The scripted player: `step` is one move of the fight (0.3 to 2 s)."""

    def __init__(self, c, mate, seed):
        self.c, self.mate, self.rnd = c, mate, random.Random(seed)
        self.cast_at = time.time() + 5
        self.count = {"follows": 0, "runs": 0, "locks": 0, "combos": 0, "air": 0, "thunder": 0, "cure": 0}

    def cast(self, face):
        refill(self.c)
        self.c.game.pad.run(["hold", "l1", "350", "tap", "l1+" + face, "150", "wait", "900"])

    def follow(self, seconds=1.5, hop=False):
        """Runs after the other player without a pause in the stick, jumping when he is higher up (hop: all the way)."""
        g, end = self.c.game, time.time() + seconds
        while time.time() < end:
            me, mate = g.sora(), self.mate.game.sora()
            if not me or not mate or flat(me, mate) < BESIDE:
                break
            self.count["follows"] += 1
            jump = me[1] - mate[1] > 120 or hop and time.time() % 0.8 < 0.4
            g.push(math.atan2(mate[2] - me[2], mate[0] - me[0]), buttons=buttons("circle") if jump else 0)
        g.pad.send(ms=50)

    def step(self):
        g = self.c.game
        me, mate = g.sora(), self.mate.game.sora()
        if not me:
            return time.sleep(0.2)
        foe = target(me, mate, g.enemies(alive=True))
        if not foe:
            if g.lock() == 2:  # a lock-on left on would keep the camera on that enemy
                g.pad.run(["tap", "r1", "wait", "50"])
            return self.follow()
        away = math.hypot(foe[0] - me[0], foe[2] - me[2])
        if away > 260:
            self.count["runs"] += 1
            g.goto(foe[0], foe[2], 180, 1.2)
            if away > 700:
                return None
        if g.lock() != 2:
            self.count["locks"] += 1
            g.pad.run(["tap", "r1", "wait", "100"])
        if time.time() >= self.cast_at and away < 900:
            self.cast_at = time.time() + self.rnd.uniform(6, 10)
            self.count["thunder"] += 1
            return self.cast("circle")
        if self.rnd.random() < 0.3 or me[1] - foe[1] > 150:  # y grows downward: the enemy is above
            self.count["air"] += 1
            return g.pad.run(["tap", "circle", "wait", "150"] + COMBO * 3)
        self.count["combos"] += 1
        g.pad.run(COMBO * 4 + bench.MASH_TRIANGLE)

    def ride(self):
        """On a carpet: locked on to the boss, up to him with the stick held, attacking."""
        g = self.c.game
        me, foe = g.sora(), min(g.enemies(alive=True), key=lambda f: flat(self.c.game.sora() or f, f), default=None)
        if not me or not foe:
            return time.sleep(0.2)
        if g.lock() != 2:
            self.count["locks"] += 1
            g.pad.run(["tap", "r1", "wait", "100"])
        way = math.atan2(foe[2] - me[2], foe[0] - me[0])
        self.count["combos"] += 1
        for k in range(8):
            g.push(way, ms=120, buttons=buttons("cross") if k % 2 else 0)
        g.pad.run(bench.MASH_TRIANGLE)

    def revive(self, mark):
        """Runs to the knocked-out player and casts Cure on them until they are up (20 s at most)."""
        g, end, up = self.c.game, time.time() + 20, "getting up now with HP"
        while time.time() < end and not said(self.mate, mark, up):
            at = self.mate.game.sora()
            if not at or not g.sora():
                time.sleep(0.2)
                continue
            if g.lock() == 2:  # Cure goes to the ones beside Sora, not to a target
                g.pad.run(["tap", "r1", "wait", "100"])
            if flat(g.sora() or at, at) > 300:  # over the crowd's heads: on foot it kept him away for 20 s
                self.follow(1.0, hop=True)
            else:
                self.count["cure"] += 1
                self.cast("triangle")
                time.sleep(0.8)
        return said(self.mate, mark, up)


def big_window(c, left, top):
    """The game's picture at 1920x1080 (the window's border comes on top)."""
    import ctypes.wintypes as wt
    from ctypes import byref
    w, h = 1920, 1080
    for _ in range(3):
        launch_pair.place(c.hwnd, left, top, w, h)
        time.sleep(0.5)
        r = wt.RECT()
        bench.user32.GetClientRect(c.hwnd, byref(r))
        if (r.right, r.bottom) == (1920, 1080):
            return True
        w, h = w + 1920 - r.right, h + 1080 - r.bottom
    return False


def record(c, path):
    """ffmpeg's capture of this window alone (nothing of the desktop, also while it is covered)."""
    return subprocess.Popen(
        ["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i",
         f"gfxcapture=hwnd={c.hwnd}:max_framerate=60:capture_cursor=0,hwdownload,format=bgra", "-fps_mode", "cfr", "-r", "60",
         "-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2,format=nv12", "-c:v", "h264_amf", "-quality", "quality", "-rc", "cqp",
         "-qp_i", "16", "-qp_p", "18", path], stdin=subprocess.PIPE)


def stop(rec):
    if rec.poll() is None:
        try:
            rec.communicate(b"q", timeout=30)
        except subprocess.TimeoutExpired:
            rec.kill()


def load_room(copies, name, world, room, programs):
    bench.debug("A", 12, world, room, 0, 0, *programs, 0, fmt="<IiBBBBHHHH")
    time.sleep(3)
    bench.wait(f"both in {world:02X}/{room:02X}", lambda: all(c.room() == (world, room) and c.game.sora() for c in copies),
               90, copies)
    time.sleep(4)
    for obj, _ in WAVES.get(name, ()):  # each kind once, now: files asked in mid-fight move a Limit's (a crash, F1637)
        bench.debug("A", 19, obj | 1 << 16)
        time.sleep(1.5)
    for c in copies:
        refill(c, drive=True)


def play(name, copies, seconds, auto):
    """One scene: the warp, then Sora plays until the time is up or the game leaves the room."""
    what, world, room, programs, how = SCENES[name]
    host, friend = copies
    films = {c.name: os.path.join(OUT, f"{name}_{c.name}_{time.strftime('%H%M%S')}.mp4") for c in copies}
    recs = [record(c, films[c.name]) for c in copies]
    lines, mark0 = [], host.mark()
    try:
        load_room(copies, name, world, room, programs)
        print(f"{name}: {what}. Yours: Roxas ({seconds} s)", flush=True)
        bots = [Player(host, friend, 1)] + ([Player(friend, host, 2)] if auto else [])
        if how == "forms":
            form = x.drive_form(host, [1])
            lines.append(f"Sora's Drive gave form {form} (1 = Valor)")
            if auto:
                lines.append(f"Roxas's Drive gave form {x.drive_form(friend, [2])} (2 = Wisdom)")
        end, down_at, ups, wave_at, waves = time.time() + seconds, time.time() + 15, [], 0, 0
        while time.time() < end and all(c.room() == (world, room) for c in copies):
            for c in copies:
                c.lines()
                if c.crash or not c.alive():
                    raise bench.Failed(f"copy {c.name} {'crashed' if c.crash else 'closed'}: {c.crash or ''}")
            if how == "cycles":  # one Cross closes the how-to screen; L1 held takes the turns
                bench.both(lambda c: c.game.pad.run(["hold", "l1", "900", "hold", "l1+cross", "100"]), [b.c for b in bots])
                continue
            if how == "revive" and time.time() >= down_at:
                mark = knock_out(host, friend)
                time.sleep(1.5)  # Roxas lies there before Sora comes
                ups.append("not knocked out" if mark is None else "revived" if bots[0].revive(mark) else "NOT revived")
                down_at = time.time() + 20
            if how == "forms":
                refill(friend, drive=True)
            if name in WAVES:
                me, foes = host.game.sora(), host.game.enemies(alive=True)
                if me and time.time() > wave_at and sum(flat(me, f) < 1200 for f in foes) < 3:
                    obj, n = WAVES[name][waves % len(WAVES[name])]
                    bench.debug("A", 19, obj | n << 16)
                    wave_at, waves = time.time() + 5, waves + 1
            try:
                move = Player.ride if how == "ride" else Player.step
                bench.both(lambda c: move(next(b for b in bots if b.c is c)), [b.c for b in bots])
            except bench.Failed as e:  # an actor freed while it was read: the next step reads again
                lines.append(f"a step dropped: {e}")
        lines.append(f"{'the time was up' if time.time() >= end else 'the game left the room'} after "
                     f"{seconds - max(0, end - time.time()):.0f} s; " + "; ".join(f"{b.c.name} {b.count}" for b in bots))
        if name in WAVES:
            lines.append(f"waves: {waves}, made {sum('spawn test: ' in l and ': made at' in l for l in host.since(mark0))}")
        if ups:
            lines.append(f"knock-outs: {ups}")
    finally:
        for r in recs:
            stop(r)
        for c in copies:
            size = os.path.getsize(films[c.name]) / 1e6 if os.path.exists(films[c.name]) else 0
            lines.append(f"film {films[c.name]} ({size:.0f} MB)")
        print("\n".join(f"  {l}" for l in lines), flush=True)
    return True


def check():
    me, mate = (0, 0, 0), (900, 0, 0)
    assert target(me, mate, []) is None
    assert target(me, None, [(300, 0, 0), (-200, 0, 0)]) == (-200, 0, 0)   # alone: the nearest
    assert target(me, mate, [(500, 0, 0), (-200, 0, 0)]) == (500, 0, 0)    # the near one is out of Roxas's reach
    assert target(me, mate, [(-200, 0, 0)]) is None                        # only that one: follow Roxas
    assert target(me, mate, [(500, 4900, 0)]) is None                      # parked far below
    assert target((-2000, 0, 0), mate, [(900, 0, 0)]) is None              # Roxas has run off: after him first
    print("check ok")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("scenes", nargs="?", default="list")
    ap.add_argument("--seconds", type=int, default=75)
    ap.add_argument("--auto", action="store_true")
    ap.add_argument("--pad", type=int, default=0)  # your controller's XInput slot
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    if a.check:
        return check()
    if a.scenes == "list":
        return print("\n".join(f"{k:11} {v[0]}" for k, v in SCENES.items()))
    names = list(SCENES) if a.scenes == "all" else a.scenes.split(",")
    unknown = [n for n in names if n not in SCENES]
    if unknown:
        raise SystemExit(f"no scene {unknown}: {', '.join(SCENES)}")
    os.makedirs(OUT, exist_ok=True)
    if not x.look_installed():
        raise SystemExit("Roxas's files aren't in mod/kh2: run py tools/deploy.py first")
    if not a.auto:
        bench.HUMAN["B"] = a.pad
    copies = bench.launch(["KH2COOP_PARITY=0"])
    try:
        for c, spot, role in zip(copies, ((624, 300), (0, 0)), ("Sora, played by the script", "YOURS: Roxas" if not a.auto else "Roxas, played by the script")):
            sized = not bench.FULL and big_window(c, *spot)
            bench.set_title(c.hwnd, f"{c.name}: {role}  [TEST SETTING: the party takes no HP, simulated lag]")
            print(f"{c.name}: picture {'the whole screen' if bench.FULL else '1920x1080' if sized else 'NOT 1920x1080'}", flush=True)
        bench.user32.SetForegroundWindow(copies[1].hwnd)
        x.load_both(copies, SAVE, bench.save_rooms()[SAVE])
        print(f"Sora's shortcuts set: {set_shortcuts(copies[0])}" + (f", Roxas's {set_shortcuts(copies[1])}" if a.auto else ""), flush=True)
        for n in names:
            play(n, copies, a.seconds, a.auto)
    except (bench.Failed, OSError) as e:  # OSError: a game closed while it was read
        print(f"STOPPED: {e}; crashes: {[c.crash for c in copies]}")
        return 1
    finally:
        bench.close(copies)
    return 0


if __name__ == "__main__":
    sys.exit(main())
