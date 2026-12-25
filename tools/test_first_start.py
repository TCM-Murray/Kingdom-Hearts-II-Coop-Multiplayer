"""The game's first start makes the mod's game files (TODO 7.9, src/dll/game_files.cpp, tools/make_roxas/Prepare.cs) behind the
game's own INFORMATION box, with nothing outside the game: one bench copy a case, started with KH2COOP_PREPARE=1 (benches turn
the check off). Reads the log, the files and the game's memory, and takes pictures for your eyes (build/bench/first_start).

Usage: py tools/test_first_start.py <case> [<case> ...]
  first       [normal run] no made files anywhere: the box counts up, then the title in the same start.
  again       [normal run] the start after it: all in place, no tool, no box.
  rebuilt     [normal run] the mod's folder without them, as after a Mods Manager Build: put back with no box.
  closed      [normal run] the game closed while the box is up: the tool stops too; the next start, at once, makes them.
  missing_hd  [FORCED FAILURE CASE] an OpenKH without the HD pictures: the box says so, confirm closes the game.
  no_dotnet   [FORCED FAILURE CASE] no .NET: the same.
  no_ini      [normal run] no valid kh2coop.ini, so co-op isn't set up: the box still has our words.
  own_ini     [normal run] no connection given by the bench: the game takes it from the kh2coop.ini a Build puts next to the DLL
              (over Steam, which has to be running), with none next to the game's exe.
  no_tool     [FORCED FAILURE CASE] the tool's file gone, as an antivirus can do: the same.
  killed      [FORCED FAILURE CASE] the tool stopped halfway: the same.
  no_box      [FORCED FAILURE CASE] the box can't be held, as on another game version: the game waits for all the files.
Every run ends by putting the files back (deploy.py's way).
"""
import ctypes
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import time

import bench
import launch_pair
import vpad
from nav import peek

MOD = pathlib.Path(launch_pair.GAME).parent / "KINGDOM HEARTS openkh" / "mod" / "kh2"
HOME, READY = MOD.parent / "kh2coop_files", MOD / "coop_prepare" / "ready.txt"
TOOL = ["dotnet", str(MOD / "coop_prepare" / "PrepareFiles.dll"), "prepare", str(MOD)]
OUT = pathlib.Path(bench.ROOT) / "build" / "bench" / "first_start"
FAKE = OUT / "openkh_without_hd"
NORMAL, FAULT = "[normal run]", "[FORCED FAILURE CASE]"
CASES = {"first": NORMAL, "no_ini": NORMAL, "own_ini": NORMAL, "again": NORMAL, "rebuilt": NORMAL, "closed": NORMAL, "missing_hd": FAULT, "no_dotnet": FAULT,
         "no_tool": FAULT, "killed": FAULT, "no_box": FAULT}
WHY = {"missing_hd": "HD pictures", "no_dotnet": "NET Desktop Runtime", "no_tool": "seems to be missing", "killed": "prepare its files"}  # in the box
BROKEN = {"no_dotnet": ("dll/kh2coop.dll", "\\dotnet.exe".encode("utf-16le"), "\\dotnex.exe".encode("utf-16le")),
          "no_tool": ("coop_prepare/PrepareFiles.dll", None, None)}
BOX_SPRITE = 0xB1D730  # the box's text sprite: there while the box is (exe+0x2B64E0 makes and frees it, F1624)
user32, kernel32 = launch_pair.user32, ctypes.WinDLL("kernel32")


def names():
    return [l.split(" ", 1)[1] for l in READY.read_text().splitlines()] if READY.exists() else []


def empty(store):
    """Takes the files out of the mod's folder, as a Build does; store: what the tool kept beside it too."""
    for n in names():
        (MOD / n).unlink(missing_ok=True)
    READY.unlink(missing_ok=True)
    if store and HOME.exists():
        shutil.rmtree(HOME)


def tool_runs():
    """Prepare.cs holds a mutex by this name as long as it runs."""
    h = kernel32.OpenMutexW(0x100000, False, "kh2coop_prepare")
    if h:
        kernel32.CloseHandle(ctypes.c_void_p(h))
    return bool(h)


def box_text(pid):
    """The words in the box, from its sprite in the game's memory, or "" with no box: the 7 bytes of its icon and colour aside;
    what isn't a letter or a digit becomes a blank. At every start the game makes the sprite for a moment, without a text."""
    h = peek.k32.OpenProcess(peek.PROCESS_VM_READ | peek.PROCESS_QUERY_INFORMATION, False, pid)
    try:
        sprite = struct.unpack("<Q", peek.read(h, peek.module_base(pid, peek.EXE) + BOX_SPRITE, 8))[0]
        text = struct.unpack("<Q", peek.read(h, sprite + 0x1F8, 8))[0] if sprite else 0
        raw = peek.read(h, text, 400) if text else b""
    except (OSError, SystemExit, struct.error, TypeError, ctypes.ArgumentError):  # not far enough yet, or gone
        return ""
    finally:
        peek.k32.CloseHandle(h)
    letters = {**{0x2E + i: chr(65 + i) for i in range(26)}, **{0x9A + i: chr(97 + i) for i in range(26)}, **{0x90 + i: str(i) for i in range(10)}}
    return " ".join("".join(letters.get(b, " ") for b in raw[7:].split(b"\0")[0]).split())


def box_up(pid):
    return box_text(pid) != ""


def wait(what, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if (got := what()) is not None:
            return got
        time.sleep(0.2)
    return None


def log_of(pid):
    f = MOD / "dll" / f"kh2coop_{pid}.log"
    return [l for l in f.read_text(encoding="utf-8", errors="replace").splitlines() if "game files:" in l] if f.exists() else []


def start(extra=()):
    c = bench.COPIES["A"]
    return launch_pair.launch("A", 0, c["debug"], c["peer"], c["vpad"], ["KH2COOP_DISPLAY_MODE=2", "KH2COOP_PREPARE=1", *extra])


def window(proc, checks, seconds):
    hwnd = wait(lambda: launch_pair.main_window(proc.pid) or (proc.poll() is not None and 0) or None, seconds)
    checks.append(("the game's window came up", bool(hwnd)))
    if hwnd:
        launch_pair.hide_console(proc.pid)
        launch_pair.wait_windowed(hwnd)
        launch_pair.place(hwnd, bench.MONITOR_X, bench.MONITOR_Y, bench.WIDTH, bench.HEIGHT)
    return hwnd


def to_title(proc, checks, case, box):
    """The game's window, the box if the case has one (pictures while it counts), then a picture of the title."""
    began = time.time()
    hwnd = window(proc, checks, 180)
    if not hwnd:
        return
    print(f"  the game's window after {time.time() - began:.1f} s")
    came = wait(lambda: box_up(proc.pid) or None, 12 if box else 6)
    checks.append(("the box came up", bool(came)) if box else ("no box", not came))
    if came:
        up, shot = time.time(), 0
        words = box_text(proc.pid)
        checks.append((f"it has our words: {words[:60]}", "Preparing KH2 Coop" in words))
        while box_up(proc.pid) and time.time() - up < 120:
            if time.time() - up > shot * 4 + 1.5:
                bench.screenshot(hwnd, str(OUT / f"{case}_box_{shot}.png"))
                shot += 1
            time.sleep(0.1)
        print(f"  the box was up for {time.time() - up:.1f} s, {shot} pictures")
        checks.append(("the box closed by itself", not box_up(proc.pid) and proc.poll() is None))
    checks.append(("every listed file is there", len(names()) > 600 and all((MOD / n).stat().st_size for n in names())))
    time.sleep(8)
    checks.append(("the game is still running at the title", proc.poll() is None))
    bench.screenshot(hwnd, str(OUT / f"{case}_title.png"))
    checks.append(("the tool has ended", not tool_runs()))


def run(case):
    print(f"== {CASES[case]} {case}")
    checks, extra, whole = [], [], None
    if case not in ("again", "own_ini"):
        empty(store=case != "rebuilt")
    if case == "missing_hd":
        (FAKE / "data" / "kh2" / "obj").mkdir(parents=True, exist_ok=True)
        (FAKE / "data" / "kh2" / "obj" / "P_EX200.mset").touch()
        (FAKE / "mods-manager.yml").write_text("extractedGameDataPath:\n")
        extra = [f"KH2COOP_OPENKH={FAKE}"]
    if case == "no_ini":
        extra = ["KH2COOP_PEER=off"]  # not an address, as with a mistyped ini: co-op isn't set up
    if case == "own_ini":
        extra = ["KH2COOP_PEER="]
    if case == "no_box":
        extra = ["KH2COOP_TEST_FAIL_HOOK=controller check"]
    if case in BROKEN:  # Windows sets %ProgramFiles% itself in every program, so the fault goes into our own file
        name, old, new = BROKEN[case]
        whole = (MOD / name).read_bytes()
        if old:
            assert whole.count(old) == 1
            (MOD / name).write_bytes(whole.replace(old, new))
        else:
            (MOD / name).unlink()
    # The launcher's black 'please wait' screen, as when KH2 is picked in its menu: the game has to end it before the box.
    black = subprocess.Popen([os.path.join(launch_pair.GAME, "WaitTitleProject.exe")], cwd=launch_pair.GAME) if case in ("first", "missing_hd") else None
    proc = start(extra)
    try:
        if case in WHY or case == "closed":
            hwnd = window(proc, checks, 60)
            checks.append(("the box came up", bool(wait(lambda: box_up(proc.pid) or None, 15))))
            if black:
                checks.append(("the launcher's wait screen is gone", black.poll() is not None))
            pad = vpad.Pad(bench.COPIES["A"]["vpad"])
            if case == "missing_hd":  # an impatient player's press, as the box opens
                pad.send(vpad.BITS["cross"], ms=100)
                pad.send(0, ms=100)
            time.sleep(4)
            if case == "killed":
                checks.append(("the tool was at work", tool_runs()))
                subprocess.run(["powershell", "-NoProfile", "-Command", f"Get-CimInstance Win32_Process -Filter \"ParentProcessId={proc.pid}"
                                " AND Name='dotnet.exe'\" | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }"], check=True)
                time.sleep(2.5)  # confirm counts from 1.5 s after the words are up
            bench.screenshot(hwnd, str(OUT / f"{case}_box.png"))
            if case == "closed":
                checks.append(("the tool was at work", tool_runs()))
                proc.kill()
                proc.wait(30)
                checks.append(("the tool stopped with the game", wait(lambda: not tool_runs() or None, 5) is not None))
                checks.append(("nothing counts as in place", not READY.exists()))
                proc = start(extra)
                to_title(proc, checks, case, box=True)
            else:
                checks.append(("the game waits with it", proc.poll() is None and box_up(proc.pid)))
                words = box_text(proc.pid)
                checks.append((f"the box says why: {words[:100]}", WHY[case] in words))
                pad.send(vpad.BITS["down"], ms=100)
                pad.send(0, ms=400)
                checks.append(("another button doesn't close it", proc.poll() is None))
                pad.send(vpad.BITS["cross"], ms=100)
                pad.send(0, ms=100)
                checks.append(("confirm closed the game", wait(proc.poll, 5) is not None))
                checks.append(("nothing counts as in place", not READY.exists()))
                checks.append(("the tool has ended", not tool_runs()))
        else:
            to_title(proc, checks, case, box=case in ("first", "no_ini"))
            if black:
                checks.append(("the launcher's wait screen is gone", black.poll() is not None))
            if case == "own_ini":
                said = (MOD / "dll" / f"kh2coop_{proc.pid}.log").read_text(encoding="utf-8", errors="replace").lower()
                checks.append(("the settings file is the mod's own", f"settings file: {MOD / 'dll' / 'kh2coop.ini'}".lower() in said))
                checks.append(("it connects through Steam", "steam link: ready as" in said))
            want = "all 670 in place" if case in ("again", "own_ini") else "all in place"
            checks.append((f"the log says '{want}'", any(want in l for l in log_of(proc.pid))))
        for l in log_of(proc.pid):
            print("  log:", l)
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait(30)
        if black and black.poll() is None:
            black.kill()
        if whole:
            (MOD / BROKEN[case][0]).write_bytes(whole)
    for what, ok in checks:
        print("  ok  " if ok else "  FAIL", what)
    return all(ok for _, ok in checks)


def main():
    cases = sys.argv[1:]
    if not cases or any(c not in CASES for c in cases):
        raise SystemExit(__doc__)
    if "KINGDOM HEARTS II" in subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout:
        raise SystemExit("KH2 is running: close it first")
    OUT.mkdir(parents=True, exist_ok=True)
    bad = []
    try:
        for c in cases:
            ok = run(c)
            print(f"{c}: {'PASS' if ok else 'FAIL'}")
            bad += [] if ok else [c]
            time.sleep(2)
    finally:
        r = subprocess.run(TOOL, capture_output=True, text=True, errors="replace")
        print("put back:", r.returncode == 0 and len(names()), "files")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
