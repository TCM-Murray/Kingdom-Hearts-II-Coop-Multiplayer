"""NEW GAME's Play Style page (TODO 5.40, src/dll/new_game_menu.cpp): one bench copy drives the title's NEW GAME
window with its virtual pad and checks the log, the window's memory and screenshots.

Usage: py tools/test_new_game.py <case> [<case> ...]   (each case in a fresh copy, one after another)
  coop      [normal run] an empty co-op folder. Play Style opens (screenshot), Back closes it, NEW GAME again; Co-op
            makes an empty co-op file; Back on Game Mode returns to Play Style; Co-op, Proud, OFF, the summary
            (screenshot: Play Style, Game Mode, Vibration), No returns to Play Style; to the summary again; Yes:
            co-op on, the co-op save file in use, Proud and OFF kept.
  single    [normal run] Single Player, Standard, OFF, Yes: the Steam save, co-op off, no co-op file made (OFF, not
            ON: the Play Style pick borrows Vibration's slot, so a leak would show).
  existing  [normal run] the bench's co-op file copied in first: Co-op ... Yes; the file is opened, not rewritten.
  fail      [FORCED FAILURE CASE] a co-op save file the game can't open (a folder by its name stands in for a locked
            or unreadable file): Co-op's confirm brings Play Style back; Single Player then goes on to Yes. (A damaged
            file isn't used: the game's own PNG reader froze on one, 2026-12-21.)
  damaged   [FORCED FAILURE CASE] a cut-short co-op file (43 bytes, as the run that froze the game, F1495): the guard
            refuses it before the game's open (TODO 5.41); the page stays, the file is left alone, Single Player to Yes.
  unchecked [FORCED FAILURE CASE] the co-op folder's name is one Windows refuses ('?' in it): the file can't be checked, which
            isn't 'no file yet'. Refused, no empty file started; Single Player to Yes.
  damaged_list [FORCED FAILURE CASE] the same file through LOAD (CO-OP): refused, nothing opens, and the title still
            answers the pad.
  list      [normal run] LOAD (CO-OP) on an empty co-op folder: an empty co-op file and the save list's screenshot.
  save      [normal run] a Co-op NEW GAME, save 8's progress put in its memory (a new game has
            no Save command yet), a warp onto the save point, a save through the game's own save menu, then the title and LOAD (CO-OP): the save is listed and loads back to that room with co-op on.
  full      [FORCED FAILURE CASE] a save file with no entry left (the bench's co-op file: 98 saves and its own system
            record, slot 60 empty; TODO 1.237): save 59 loaded, a save into slot 60 through the game's own save menu.
            It is refused with the game's message, no save changes, the game goes on, and a save over slot 59 works.
  backup    [normal run] TODO 5.52: the bench's co-op file, save 59 loaded and saved over on its save point: only slot 59
            changed, the file from before that save beside it as .bak, byte for byte, nothing half made left. Prints the times.
            A second launch: the new save loads, and the .bak is still that one. A third, with the save file taken out: an
            empty list, and the .bak kept under a dated name.
  cut       [FORCED FAILURE CASE] TODO 5.52: the same, the game killed while it writes. The save file is the old one, byte for
            byte. A second launch: save 59 loads and is saved over; the half-made .tmp is gone.
  moved     [normal run] the co-op saves still in the old folder (a copy of the bench's file), the new folder and its
            parent missing: LOAD (CO-OP) moves them and save 10 loads into its room; the new file and the old one's backup are
            byte for byte the old file. A second launch opens the new file and moves nothing. A third, with the new file taken
            away [FORCED FAILURE CASE]: refused, no empty list started, the backup unchanged.
  move_fail [FORCED FAILURE CASE] the same with a file where the new folder should go, so it can't be made: LOAD (CO-OP)
            opens the old folder's saves (save 10 loads), which stay as they were.
  where     [normal run] no test folder at all: the title only, nothing opened. The log names the real Documents folder; your
            real co-op file is where it was, unchanged, and nothing was made in Documents.
  reopen    [normal run] list, then a second launch: the game-made file is opened by name, unchanged.
Screenshots, a video of each case (ffmpeg, if installed: the copy's window from the title on) and the verdicts go
to build/bench/new_game/.
"""
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bench  # noqa: E402
import coop_save_diff  # noqa: E402
import launch_pair  # noqa: E402
import peek  # noqa: E402
import scene  # noqa: E402
from test_extra_copy import write_mem  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "build", "bench", "new_game")
STATE, CHOICES = 0xB1D800, 0xB1D810  # new_game_menu.cpp kState (ptr: page, step, next), kChoices (i32[2])
YES_NO = 0xB1D7E8  # ptr: the summary's Yes/No list; i16 +0 its cursor (1 Yes, where it starts; 0 No)
SAVE = "KHIIFM_WW.png"
CASES = {"coop": "[normal run]", "single": "[normal run]", "existing": "[normal run]",
         "fail": "[FORCED FAILURE CASE]", "damaged": "[FORCED FAILURE CASE]", "damaged_list": "[FORCED FAILURE CASE]",
         "unchecked": "[FORCED FAILURE CASE]", "moved": "[normal run]", "move_fail": "[FORCED FAILURE CASE]",
         "where": "[normal run]", "backup": "[normal run]", "cut": "[FORCED FAILURE CASE]",
         "list": "[normal run]", "save": "[normal run]", "full": "[FORCED FAILURE CASE]", "reopen": "[normal run]"}
DAMAGED = b"\x89PNG damaged on purpose by test_new_game.py"  # 43 bytes
BACKUP = "old saves, moved to Documents (backup).png"
REAL_OLD = os.path.join(launch_pair.GAME, "KH2 Coop saves")
REAL_NEW = os.path.join(os.path.expanduser("~"), "Documents", "My Games", "KINGDOM HEARTS HD 1.5+2.5 ReMIX", "KH2 Coop")
SETTING = {"moved": "saves in the old folder", "move_fail": "saves in the old folder, the new one can't be made",
           "save": "a later save's progress put in the new game",
           "fail": "a co-op save file that can't be opened", "damaged": "a cut-short co-op file",
           "cut": "the game is killed while it saves",
           "damaged_list": "a cut-short co-op file", "full": "a co-op save file with no room left"}


ARRIVALS = {}  # case -> (the Vibration cursor when that page came up, before any press; the last Vibration picked)


class Fail(Exception):
    pass


def exe(c, addr, fmt):
    return struct.unpack(fmt, peek.read(c.game.h, c.game.base + addr, struct.calcsize(fmt)))


def state(c):
    ptr, = exe(c, STATE, "<Q")
    return struct.unpack("<iii", peek.read(c.game.h, ptr, 12)) if ptr else None


def choices(c):
    return exe(c, CHOICES, "<ii")


def wait_page(c, page, what, timeout=20):
    """Until the window shows `page` and takes input (step 1)."""
    end = time.time() + timeout
    while time.time() < end:
        s = state(c)
        if s and s[0] == page and s[1] == 1:
            c.game.pad.send(ms=400)  # the page finishes sliding in
            return
        c.game.pad.send(ms=100)
    raise Fail(f"{what}: page {page} never took input (state {state(c)})")


def wait_log(c, mark, text, timeout=15):
    end = time.time() + timeout
    while time.time() < end:
        if any(text in line for line in c.since(mark)):
            return True
        if c.crash:
            raise Fail(f"crash: {c.crash}")
        c.game.pad.send(ms=200)
    return False


def choose(c, slot, row):
    """Moves the current page's cursor to `row` (choices[slot] follows the cursor) and confirms."""
    for _ in range(8):
        now = choices(c)[slot]
        if now == row:
            break
        c.game.pad.run(["tap", "down" if now < row else "up", "wait", "350"])
    if choices(c)[slot] != row:
        raise Fail(f"the cursor didn't reach row {row} (choices {choices(c)})")
    c.game.pad.run(["tap", "cross", "wait", "200"])


def yes_no(c):
    ptr, = exe(c, YES_NO, "<Q")
    return struct.unpack("<h", peek.read(c.game.h, ptr, 2))[0] if ptr else None


def summary_no(c):
    """Moves the summary's cursor to No (side by side with Yes: right; left as a fallback) and confirms."""
    for key in ("right", "left", "left"):
        if yes_no(c) == 0:
            break
        c.game.pad.run(["tap", key, "wait", "350"])
    if yes_no(c) != 0:
        raise Fail(f"the summary's cursor didn't reach No ({yes_no(c)})")
    c.game.pad.run(["tap", "cross", "wait", "200"])


def back(c):
    c.game.pad.run(["tap", "circle", "wait", "200"])


def shot(c, case, name):  # case: the run's tag (the case, or <case>_<step> for a case of two launches)
    path = os.path.join(OUT, f"{case}_{name}.png")
    bench.screenshot(c.hwnd, path)
    return path


def open_new_game(c):
    scene.title_menu(c.game)
    for _ in range(4):
        row, = exe(c, scene.TITLE_CURSOR, "<i")
        if row == 0:
            break
        c.game.pad.run(["tap", "up", "wait", "400"])
    c.game.pad.run(["tap", "cross"])
    wait_page(c, 1, "Play Style")


def record(case):
    """ffmpeg films the copy's window (bench.launch places copy A at MONITOR_X, MONITOR_Y); None without ffmpeg."""
    if not shutil.which("ffmpeg"):
        return None
    path = os.path.join(OUT, f"{case}.mp4")
    return subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "gdigrab", "-framerate", "30",
                             "-offset_x", str(bench.MONITOR_X), "-offset_y", str(bench.MONITOR_Y),
                             "-video_size", f"{bench.WIDTH}x{bench.HEIGHT}", "-i", "desktop", "-c:v", "libx264",
                             "-preset", "veryfast", "-crf", "26", "-pix_fmt", "yuv420p", path], stdin=subprocess.PIPE)


def stop(rec):
    if rec:
        try:
            rec.communicate(b"q", timeout=30)  # q lets ffmpeg finish the file
        except subprocess.TimeoutExpired:
            rec.kill()


def sha(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()[:16] if os.path.isfile(path) else None


def to_summary(c, case, checks, mark, coop, mode, vib, shot_name=None):
    """From Play Style to the summary: our pick, Game Mode `mode`, Vibration `vib`."""
    choose(c, 1, 1 if coop else 0)
    wait_page(c, 0, "Game Mode")
    choose(c, 0, mode)
    wait_page(c, 1, "Vibration")
    seen = ARRIVALS.setdefault(case, [])
    seen.append((choices(c)[1], seen[-1][1] if seen else None))  # first: the game's own value; later: the last pick
    choose(c, 1, vib)
    seen[-1] = (seen[-1][0], vib)
    wait_page(c, 2, "summary")
    checks.append(("the summary got our Play Style line", wait_log(c, mark, "summary: Play Style line added", 5)))
    if shot_name:
        print("  screenshot:", shot(c, case, shot_name))


def yes(c, checks, mark, coop):
    if yes_no(c) != 1:
        raise Fail(f"the summary's cursor isn't on Yes ({yes_no(c)})")
    c.game.pad.run(["tap", "cross"])
    checks.append(("the window closed with Yes", wait_log(c, mark, "the window closed: Yes, " + ("Co-op" if coop else
                                                                                               "Single Player"))))
    checks.append(("our line left the sprite list", any("our Play Style line left the sprite list" in line
                                                         for line in c.since(mark))))
    switched = wait_log(c, mark, "co-op: ON", 10)
    checks.append(("co-op " + ("on" if coop else "stays off"), switched == coop))


def save_and_load(c, case, path, checks):
    playing = lambda: exe(c, 0x9BA8D0, "<B")[0] == 1 and exe(c, 0x7435D0, "<B")[0] == 0xFF and any(
        n.startswith("P_EX") for _, n in bench.actors(c))  # the opening movie has a nameless placeholder at 0, 0, 0
    end = time.time() + 240
    while not playing():  # the opening's scenes: PAUSE, Skip Scene
        if time.time() > end:
            raise Fail(f"the opening never gave control ({c.game.where()})")
        c.game.pad.run(["tap", "start", "wait", "900", "tap", "down", "wait", "400", "tap", "cross"])
        c.game.pad.send(ms=2500)
    print("  the new game is in", c.game.where())
    print("  screenshot:", shot(c, case, "started"))
    before, room = sha(path), (0x02, 0x02)
    # A new game has no command menu yet, so no Save: bench save 8's progress (after the tutorials) goes into this
    # game's memory first. The co-op file and its save container stay the ones NEW GAME made.
    later = coop_save_diff.records(os.path.join(ROOT, "build", "test_coop_saves", "A", SAVE))[8]
    write_mem(c, c.game.base + 0x9A98B0 + 0x10, later[0x10:0x4200])
    end = time.time() + 60
    bench.warp(*room, door=0x63)  # door 0x63: a load's own, on the save point
    while time.time() < end and not (c.room() == room and playing()):
        c.game.pad.send(ms=500)
    c.game.pad.send(ms=6000)
    print("  screenshot:", shot(c, case, "on_save_point"))
    c.game.pad.run(["tap", "triangle", "wait", "2500"])
    menu, = exe(c, 0x7435D0, "<B")
    print("  warped:", c.game.where(), f"menu byte after triangle 0x{menu:02X}")
    print("  screenshot:", shot(c, case, "save_menu"))
    checks.append(("the save point's menu opened", menu == 1))
    if menu != 1:
        raise Fail(f"no save menu (menu byte 0x{menu:02X})")
    for i in range(8):  # Save, a slot, Yes, done: confirm until the file on disk changes
        if sha(path) not in (None, before):
            break
        c.game.pad.run(["tap", "cross", "wait", "3000"])
        print("  screenshot:", shot(c, case, f"save_step{i + 1}"))
    checks.append(("the co-op save file was written", sha(path) not in (None, before)))
    c.game.pad.send(ms=3000)
    bench.to_title("A")
    c.game.pad.send(ms=8000)
    scene.open_save_list(c.game, coop=True)
    slots = [(n, w, r) for n, w, r, *_ in bench.save_slots(c)]
    print("  screenshot:", shot(c, case, "list_after"), "slots", slots)
    checks.append(("LOAD (CO-OP) lists the one save", [(w, r) for _, w, r in slots] == [room]))
    mark = c.mark()
    c.game.pad.run(["tap", "cross"])
    end = time.time() + 60
    while time.time() < end and not (c.room() == room and c.game.sora()):
        c.game.pad.send(ms=500)
    c.game.pad.send(ms=3000)
    checks.append(("it loads back to its room", c.room() == room and bool(c.game.sora())))
    checks.append(("through LOAD (CO-OP)", wait_log(c, mark, "save picked through LOAD (CO-OP)", 3)))
    switches = [line for line in c.since(0) if "co-op: ON" in line or "co-op: OFF" in line]
    checks.append(("with co-op on", bool(switches) and "co-op: ON" in switches[-1]))


def save_over(c, case, path, slot, tag, done):
    """The save point's menu, Save, slot `slot`, then confirm until done(). Leaves the menus open."""
    c.game.pad.run(["tap", "triangle", "wait", "2500"])
    if exe(c, 0x7435D0, "<B")[0] != 1:
        raise Fail("the save point's menu didn't open")
    c.game.pad.run(["tap", "cross", "wait", "3500", "hold", "down", "8000", "wait", "500"]
                   + ["tap", "up", "wait", "100"] * (99 - slot) + ["wait", "500"])  # as scene.load_slot
    print("  screenshot:", shot(c, case, f"{tag}_list"))
    for i in range(6):
        if done() or c.crash:
            break
        c.game.pad.run(["tap", "cross", "wait", "1500"])
        if not c.crash:
            print("  screenshot:", shot(c, case, f"{tag}_step{i + 1}"))
            c.game.pad.run(["tap", "left", "wait", "400"])  # 'Overwrite existing file?' starts on No


def leave_menus(c):
    for _ in range(8):
        if exe(c, 0x7435D0, "<B")[0] == 0xFF:
            return True
        c.game.pad.run(["tap", "circle", "wait", "1500"])
    return exe(c, 0x7435D0, "<B")[0] == 0xFF


def full_file(c, case, path, checks):
    saves = lambda: {k: v for k, v in coop_save_diff.records(path).items() if k <= 99}
    before = saves()
    if len(before) != 98 or 60 in before:
        raise Fail(f"the co-op file isn't the full one: {len(before)} saves")
    scene.load_slot(c.game, 59, expect=(0x04, 0x06))
    c.game.pad.send(ms=4000)
    mark = c.mark()
    save_over(c, case, path, 60, "full", lambda: any("save: REFUSED" in line for line in c.since(mark)))
    if c.crash:
        raise Fail(f"the game crashed: {c.crash[:120]}")
    c.game.pad.send(ms=2500)
    print("  screenshot:", shot(c, case, "full_after"))
    checks.append(("slot 60 is refused", any("save: REFUSED" in line for line in c.since(mark))))
    checks.append(("no save in the file changed", saves() == before))
    checks.append(("the menus close", leave_menus(c)))
    c.game.pad.send(ms=1500)
    save_over(c, case, path, 59, "over", lambda: saves()[59] != before[59])
    after = saves()
    checks.append(("a save over slot 59 works", after[59] != before[59]))
    checks.append(("and only slot 59 changed", all(after.get(k) == v for k, v in before.items() if k != 59)
                   and len(after) == 98))
    print("  screenshot:", shot(c, case, "over_after"))


def beside(path, ending):
    return path[:-len(".png")] + ending


def backup(c, case, path, checks, first):
    """Save 59 loaded and saved over. `first`: the hash the .bak must have, None when this launch is killed in the write."""
    saves = lambda p: {k: v for k, v in coop_save_diff.records(p).items() if k <= 99}
    before, was, new = saves(path), sha(path), beside(path, ".tmp")
    scene.load_slot(c.game, 59, expect=(0x04, 0x06))
    checks.append(("save 59 loads", c.room() == (0x04, 0x06) and bool(c.game.sora())))
    c.game.pad.send(ms=4000)
    if first is None:
        def kill():
            while not os.path.exists(new) and c.alive():
                pass
            c.proc.kill()
        killer = threading.Thread(target=kill, daemon=True)
        killer.start()
        try:
            save_over(c, case, path, 59, "cut", lambda: not c.alive())
        except (OSError, struct.error, bench.Failed) as e:
            print("  the game is gone:", e)
        killer.join(20)
        c.proc.wait(20)
        checks.append(("killed while it wrote", os.path.exists(new)))
        checks.append(("the save file is the old one, byte for byte", sha(path) == was))
        return
    mark = c.mark()
    save_over(c, case, path, 59, "over", lambda: saves(path)[59] != before[59])
    c.game.pad.send(ms=4000)
    after, kept, said = saves(path), beside(path, ".bak"), c.since(mark)
    for line in said:
        if "co-op save:" in line or "the game wrote" in line:
            print("  log:", line[:150])
    checks.append(("only slot 59 changed", after[59] != before[59] and len(after) == len(before) and
                   all(after.get(k) == v for k, v in before.items() if k != 59)))
    checks.append(("the .bak is the file from before", os.path.exists(kept) and sha(kept) == first))
    checks.append(("nothing else is left", sorted(os.listdir(os.path.dirname(path))) == sorted([SAVE, os.path.basename(kept)])))
    checks.append(("no write fell back on the old way", any("the game wrote the CO-OP" in x for x in said) and
                   not any("couldn't be written beside" in x or "could NOT" in x for x in said)))


def after_backup(c, tag, path, checks, before):
    if tag == "backup_second":
        scene.load_slot(c.game, 59, expect=(0x04, 0x06))
        checks.append(("the new save 59 loads", c.room() == (0x04, 0x06) and bool(c.game.sora())))
        checks.append(("the .bak is still the file from before", sha(beside(path, ".bak")) == before))
        return
    mark = c.mark()
    scene.open_save_list(c.game, coop=True)
    checks.append(("an empty list starts", wait_log(c, mark, "co-op save: started an empty")))
    left = [f for f in os.listdir(os.path.dirname(path)) if f.endswith(".bak")]
    checks.append(("the .bak is kept under a dated name", len(left) == 1 and " until " in left[0] and
                   sha(os.path.join(os.path.dirname(path), left[0])) == before))
    print("  screenshot:", shot(c, tag, "list"))


def run(case, coop_dir, tag=None, before=None, old=None):
    """`case` is what this launch does; `tag` names its files; `before` the file's hash from an earlier launch."""
    tag = tag or case
    checks, mark = [], 0
    extra = [f"KH2COOP_COOP_SAVE_DIR={coop_dir}"] + ([f"KH2COOP_COOP_SAVE_OLD={old}"] if old else [])
    real = [sha(os.path.join(d, SAVE)) for d in (REAL_OLD, REAL_NEW)] if case == "where" else None
    copies = bench.launch(extra, names=("A",))
    c = copies[0]
    bench.set_title(c.hwnd, f"{CASES[case]} NEW GAME Play Style: {case}"
                    + (f" [TEST SETTING: {SETTING[case]}]" if case in SETTING else ""))
    path = os.path.join(coop_dir, SAVE)
    before = before or sha(path)
    rec = None
    try:
        checks.append(("the Play Style page is on", wait_log(c, 0, "new game: Play Style page on", 1)))
        scene.title_menu(c.game)
        rec = record(tag)
        if case in ("list", "reopen"):
            mark = c.mark()
            scene.open_save_list(c.game, coop=True)
            if case == "list":
                checks.append(("an empty co-op file was started", wait_log(c, mark, "co-op save: started an empty")))
            else:
                checks.append(("the game-made file was opened by name", wait_log(c, mark, "co-op save: opened")))
                checks.append(("the game-made file is unchanged", before is not None and sha(path) == before))
            print("  screenshot:", shot(c, tag, "save_list"))
            return checks
        if case == "where":
            line = next((x for x in c.since(0) if "LOAD (CO-OP) uses the co-op save file in" in x), "").strip()
            print("  log:", line[13:])
            checks.append(("the folder is the one in Documents", line.endswith(
                "My Games\\KINGDOM HEARTS HD 1.5+2.5 ReMIX\\KH2 Coop") and "no usable Documents" not in "".join(c.since(0))))
            checks.append(("your real files are untouched", any(real) and [sha(os.path.join(d, SAVE)) for d in (REAL_OLD, REAL_NEW)] == real))
            return checks
        if case in ("moved", "move_fail"):
            mark, first = c.mark(), tag != "moved_second"
            if tag != "moved_gone":  # a save from the list, not only the file opened
                scene.load_slot(c.game, 10, (0x08, 0x00))
                checks.append(("save 10 loads into its room, co-op on", c.room() == (0x08, 0x00)
                               and any("now use the co-op save file" in line for line in c.since(mark))))
            else:
                scene.open_save_list(c.game, coop=True)
                checks.append(("the missing file is refused", wait_log(c, mark, "no empty list is started")))
                checks.append(("nothing was made", not os.path.exists(path)))
                checks.append(("the backup is still the old one", sha(os.path.join(old, BACKUP)) == before))
                return checks
            checks.append(("the saves were opened", wait_log(c, mark, "co-op save: opened")))
            print("  screenshot:", shot(c, tag, "loaded"))
            said = "".join(c.since(mark))
            if case == "move_fail":
                checks.append(("the move failed and said so", "could NOT be moved" in said))
                checks.append(("the old file is unchanged", sha(os.path.join(old, SAVE)) == before))
                checks.append(("no backup and no new file", not os.path.exists(os.path.join(old, BACKUP)) and not os.path.exists(path)))
            else:
                checks.append(("moved now" if first else "nothing moved again", ("kept beside it as a backup" in said) == first))
                checks.append(("the new file is the old one", before is not None and sha(path) == before))
                checks.append(("the backup is the old one", sha(os.path.join(old, BACKUP)) == before))
                checks.append(("no file left under the old name or half made", os.listdir(old) == [BACKUP]
                               and os.listdir(coop_dir) == [SAVE]))
            return checks
        if case == "damaged_list":
            mark = c.mark()
            scene.open_save_list(c.game, coop=True)
            checks.append(("the guard refused the file", wait_log(c, mark, "is too small to hold a save")))
            checks.append(("LOAD (CO-OP) opened nothing", wait_log(c, mark, "can't be used; nothing happens", 3)))
            c.game.pad.run(["tap", "up", "wait", "600"])
            row, = exe(c, scene.TITLE_CURSOR, "<i")
            checks.append(("the title still answers the pad", row == 1))
            checks.append(("the file is unchanged", sha(path) == before))
            print("  screenshot:", shot(c, tag, "title_after"))
            return checks
        if case == "full":
            full_file(c, case, path, checks)
            return checks
        if tag in ("backup_second", "backup_third"):
            after_backup(c, tag, path, checks, before)
            return checks
        if case in ("backup", "cut"):
            backup(c, tag, path, checks, None if tag == "cut" else before or sha(path))
            return checks
        mark = c.mark()
        open_new_game(c)
        checks.append(("the window opens on Play Style", wait_log(c, mark, "the window opens on Play Style", 3)))
        print("  screenshot:", shot(c, tag, "play_style"))
        if case == "coop":
            back(c)  # Back on Play Style: the title, then NEW GAME once more (the window made again)
            checks.append(("Back on Play Style closes the window", wait_log(c, mark, "the window closed: back to the title")))
            mark = c.mark()
            open_new_game(c)
            c.game.pad.run(["tap", "down", "wait", "400"])
            print("  screenshot:", shot(c, case, "play_style_coop"))
            choose(c, 1, 1)
            checks.append(("Co-op started an empty co-op file", wait_log(c, mark, "co-op save: started an empty")))
            wait_page(c, 0, "Game Mode")
            print("  screenshot:", shot(c, case, "game_mode"))
            back(c)
            wait_page(c, 1, "Play Style after Back")
            checks.append(("Back on Game Mode returns to Play Style", wait_log(c, mark, "Back on Game Mode: back to Play Style", 3)))
            checks.append(("the cursor kept Co-op", choices(c)[1] == 1))
            to_summary(c, case, checks, mark, True, 2, 1, "summary")
            summary_no(c)
            wait_page(c, 1, "Play Style after No")
            checks.append(("No returns to Play Style", wait_log(c, mark, "No on the summary: back to Play Style", 3)))
            mark2 = c.mark()
            to_summary(c, case, checks, mark2, True, 2, 1)
            yes(c, checks, mark2, True)
            checks.append(("Proud and OFF kept", choices(c) == (2, 1)))
            checks.append(("the co-op save file in use", any("now use the co-op save file" in line for line in c.since(mark))))
        elif case == "save":
            to_summary(c, case, checks, mark, True, 1, 0)
            yes(c, checks, mark, True)
            save_and_load(c, case, path, checks)
        elif case in ("single", "existing"):
            coop = case == "existing"
            vib = 0 if coop else 1
            to_summary(c, case, checks, mark, coop, 1, vib, "summary")
            yes(c, checks, mark, coop)
            checks.append(("Standard and " + ("OFF" if vib else "ON") + " kept", choices(c) == (1, vib)))
            if coop:
                checks.append(("the existing co-op file was opened", any("co-op save: opened" in line for line in c.since(0))))
                checks.append(("the existing co-op file is unchanged", sha(path) == before))
            else:
                checks.append(("no co-op file made", not os.path.exists(path)))
        elif case in ("fail", "damaged", "unchecked"):
            choose(c, 1, 1)
            checks.append(("the file is refused", wait_log(c, mark, "co-op save file can't be used (above); the page stays")))
            if case == "damaged":
                checks.append(("by the guard, before the game's open", any("is too small to hold a save" in line
                                                                           for line in c.since(mark))))
            if case == "unchecked":
                checks.append(("because it can't be checked", any("can't be checked (error" in line for line in c.since(mark))))
                checks.append(("no empty file started", not any("co-op save: started an empty" in line for line in c.since(mark))))
            wait_page(c, 1, "Play Style after the refusal")
            print("  screenshot:", shot(c, case, "play_style_again"))
            checks.append(("it is still a folder", os.path.isdir(path)) if case == "fail"
                          else ("the file is unchanged", sha(path) == before))
            to_summary(c, case, checks, mark, False, 1, 0)
            yes(c, checks, mark, False)
        return checks
    except Fail as e:
        checks.append((f"stopped: {e}", False))
        return checks
    finally:
        if not c.crash and c.alive():
            print("  screenshot (end):", shot(c, tag, "end"))
        time.sleep(2)  # the video's last seconds
        stop(rec)
        c.lines()
        checks.append(("no crash", not c.crash))
        bench.close(copies)


def main():
    cases = list(CASES) if sys.argv[1:] == ["all"] else sys.argv[1:]  # no case named: the help, not an hour of games
    if not cases or any(k not in CASES for k in cases):
        raise SystemExit(__doc__)
    os.makedirs(OUT, exist_ok=True)
    verdicts = []
    for case in cases:
        coop_dir = os.path.join(ROOT, "build", "test_coop_saves", f"new_game_{case}")
        shutil.rmtree(coop_dir, ignore_errors=True)
        old = coop_dir + "_old"
        if case in ("moved", "move_fail"):
            shutil.rmtree(old, ignore_errors=True)
            os.makedirs(old)
            shutil.copy(os.path.join(ROOT, "build", "test_coop_saves", "A", SAVE), old)
            if case == "move_fail":
                with open(coop_dir, "w") as fh:
                    fh.write("a file in the folder's way")
            coop_dir = os.path.join(coop_dir, "My Games", "KH2 Coop")
        elif case == "where":
            coop_dir = ""
        elif case == "unchecked":
            coop_dir += "?"
        else:
            os.makedirs(coop_dir)
        if case in ("existing", "full", "backup", "cut"):
            shutil.copy(os.path.join(ROOT, "build", "test_coop_saves", "A", SAVE), coop_dir)
        elif case == "fail":
            os.makedirs(os.path.join(coop_dir, SAVE))
        elif case in ("damaged", "damaged_list"):
            with open(os.path.join(coop_dir, SAVE), "wb") as fh:
                fh.write(DAMAGED)
        print(f"== {CASES[case]} {case}")
        if case == "reopen":  # the first launch makes the file, the second opens it
            checks = run("list", coop_dir, "reopen_first")
            checks += run("reopen", coop_dir, "reopen_second", sha(os.path.join(coop_dir, SAVE)))
        elif case == "backup":
            was = sha(os.path.join(coop_dir, SAVE))
            checks = run(case, coop_dir)
            checks += run(case, coop_dir, "backup_second", was)
            os.remove(os.path.join(coop_dir, SAVE))
            checks += run(case, coop_dir, "backup_third", was)
        elif case == "cut":
            was = sha(os.path.join(coop_dir, SAVE))
            checks = run(case, coop_dir)
            checks += run(case, coop_dir, "cut_second", was)
        elif case in ("moved", "move_fail"):
            was = sha(os.path.join(old, SAVE))
            checks = run(case, coop_dir, None, was, old)
            if case == "moved":
                checks += run(case, coop_dir, "moved_second", was, old)
                os.remove(os.path.join(coop_dir, SAVE))
                checks += run(case, coop_dir, "moved_gone", was, old)
        else:
            checks = run(case, coop_dir)
        for name, ok in checks:
            print(f"  {'ok  ' if ok else 'FAIL'} {name}")
        verdicts.append(f"{case}: {'PASS' if all(ok for _, ok in checks) else 'FAIL'}")
    # A Play Style pick leaking into Vibration's slot: the first arrivals differ between a Single Player and a Co-op
    # case (the same settings file); a later arrival (after No) shows the Vibration picked before, as the game's own.
    firsts = {vals[0][0] for vals in ARRIVALS.values()}
    later = all(got == prev for vals in ARRIVALS.values() for (got, _), (_, prev) in zip(vals[1:], vals[:-1]))
    if len(ARRIVALS) > 1:
        verdicts.append(f"vibration on arrival: {'PASS' if len(firsts) == 1 and later else 'FAIL'} {ARRIVALS}")
    with open(os.path.join(OUT, "verdicts.txt"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(verdicts) + "\n")
    print("\n".join(verdicts))
    sys.exit(any(": FAIL" in v for v in verdicts))


if __name__ == "__main__":
    main()
