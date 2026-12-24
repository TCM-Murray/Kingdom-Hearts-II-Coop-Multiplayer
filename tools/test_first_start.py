"""The game's first start makes the mod's game files (TODO 7.9, src/dll/game_files.cpp, tools/make_roxas/Prepare.cs): one bench
copy a case, started with KH2COOP_PREPARE=1 (benches turn the check off). Reads the log, the files and the tool's window.

Usage: py tools/test_first_start.py <case> [<case> ...]
  first       [normal run] no made files anywhere: the window shows, the files are made, the title comes up in the same start.
  again       [normal run] the start after it: all in place, no tool.
  rebuilt     [normal run] the mod's folder without them, as after a Mods Manager Build: put back with no window.
  closed      [normal run] the window closed while it works: the game closes, nothing is half in place.
  missing_hd  [FORCED FAILURE CASE] an OpenKH without the HD pictures: the window says so, the game closes with it.
  no_dotnet   [FORCED FAILURE CASE] no .NET at all: Windows shows our message, the game closes with it.
  no_desktop  [FORCED FAILURE CASE] a .NET without its Desktop part: the same message.
  no_tool     [FORCED FAILURE CASE] the tool's file gone, as an antivirus can do: the same message.
The last five leave this PC without the files on purpose; every run ends by putting them back (deploy.py's way, quiet).
"""
import ctypes
import ctypes.wintypes as wt
import os
import pathlib
import shutil
import subprocess
import sys
import time

import bench
import launch_pair

MOD = pathlib.Path(launch_pair.GAME).parent / "KINGDOM HEARTS openkh" / "mod" / "kh2"
HOME, READY = MOD.parent / "kh2coop_files", MOD / "coop_prepare" / "ready.txt"
TOOL = ["dotnet", str(MOD / "coop_prepare" / "PrepareFiles.dll"), "prepare", str(MOD)]
OUT = pathlib.Path(bench.ROOT) / "build" / "bench" / "first_start"
FAKE = OUT / "openkh_without_hd"
CASES = {"first": "[normal run]", "again": "[normal run]", "rebuilt": "[normal run]", "closed": "[normal run]",
         "missing_hd": "[FORCED FAILURE CASE]", "no_dotnet": "[FORCED FAILURE CASE]",
         "no_desktop": "[FORCED FAILURE CASE]", "no_tool": "[FORCED FAILURE CASE]"}
# How the tool has to end: 2 = window closed, 1 = it said why, -1 = never started, 0x80008096 = .NET lacks a part.
ENDS = {"closed": 2, "missing_hd": 1, "no_dotnet": -1, "no_desktop": 0x80008096 - (1 << 32), "no_tool": 1}  # 1: the .NET SDK's own answer
BROKEN = {"no_dotnet": ("dll/kh2coop.dll", "\\dotnet.exe".encode("utf-16le"), "\\dotnex.exe".encode("utf-16le")),
          "no_desktop": ("coop_prepare/PrepareFiles.runtimeconfig.json", b'"Microsoft.WindowsDesktop.App",\r\n        "version": "8.0.0"',
                         b'"Microsoft.WindowsDesktop.App",\r\n        "version": "99.0.0"'),
          "no_tool": ("coop_prepare/PrepareFiles.dll", None, None)}
user32 = launch_pair.user32


def names():
    return [l.split(" ", 1)[1] for l in READY.read_text().splitlines()] if READY.exists() else []


def empty(store):
    """Takes the files out of the mod's folder, as a Build does; store: what the tool kept beside it too."""
    for n in names():
        (MOD / n).unlink(missing_ok=True)
    READY.unlink(missing_ok=True)
    if store and HOME.exists():
        shutil.rmtree(HOME)


def our_window(pid=None):
    """The visible window named KH2 Coop, of any process but pid (the game's)."""
    found = []

    def cb(hwnd, _):
        owner, text = wt.DWORD(), ctypes.create_unicode_buffer(64)
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        user32.GetWindowTextW(hwnd, text, 64)
        if text.value == "KH2 Coop" and user32.IsWindowVisible(hwnd) and owner.value != pid:
            found.append(hwnd)
        return True
    user32.EnumWindows(launch_pair.WNDENUMPROC(cb), 0)
    return found[0] if found else None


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


def to_title(proc, checks, seconds):
    """The game's own window, then the title: a picture of it for your eyes."""
    hwnd = wait(lambda: launch_pair.main_window(proc.pid) or (proc.poll() is not None and 0) or None, seconds)
    checks.append(("the game's window came up", bool(hwnd)))
    if hwnd:
        launch_pair.hide_console(proc.pid)
        launch_pair.wait_windowed(hwnd)
        launch_pair.place(hwnd, bench.MONITOR_X, bench.MONITOR_Y, bench.WIDTH, bench.HEIGHT)
        time.sleep(12)
        checks.append(("the game is still running at the title", proc.poll() is None))
    return hwnd


def run(case):
    print(f"== {CASES[case]} {case}")
    checks = []
    if case == "first" or case in ENDS:
        empty(store=True)
    if case == "rebuilt":
        empty(store=False)
    extra = []
    if case == "missing_hd":
        (FAKE / "data" / "kh2" / "obj").mkdir(parents=True, exist_ok=True)
        (FAKE / "data" / "kh2" / "obj" / "P_EX200.mset").touch()
        (FAKE / "mods-manager.yml").write_text("extractedGameDataPath:\n")
        extra = [f"KH2COOP_OPENKH={FAKE}"]
    if case in BROKEN:  # Windows sets %ProgramFiles% itself in every program, so the fault goes into our own file
        name, old, new = BROKEN[case]
        whole = (MOD / name).read_bytes()
        if old:
            assert whole.count(old) == 1
            (MOD / name).write_bytes(whole.replace(old, new))
        else:
            (MOD / name).unlink()
    began = time.time()
    # The launcher's black 'please wait' screen, as when KH2 is picked in its menu: it must not cover our windows.
    black = subprocess.Popen([os.path.join(launch_pair.GAME, "WaitTitleProject.exe")], cwd=launch_pair.GAME) if case in ("missing_hd", "no_dotnet") else None
    proc = start(extra)
    try:
        if case in ("first", "rebuilt", "again"):
            window = wait(our_window, 15 if case == "first" else 3)
            if case == "first":
                checks.append(("the tool's window showed", bool(window)))
                for at in (3, 12):  # early and half way
                    time.sleep(max(0, began + at - time.time()))
                    if (w := our_window()):
                        bench.screenshot(w, str(OUT / f"first_window_{at}s.png"))
                checks.append(("no game window while it works", launch_pair.main_window(proc.pid) is None))
            else:
                checks.append(("no window of the tool", window is None))
            hwnd = to_title(proc, checks, 180)
            if hwnd:
                bench.screenshot(hwnd, str(OUT / f"{case}_title.png"))
            checks.append(("the tool's window is gone", our_window() is None))
            log = log_of(proc.pid)
            want = "in place" if case == "again" else "all in place, the game goes on"
            checks.append((f"the log says '{want}'", any(want in l for l in log)))
            checks.append(("every listed file is there", len(names()) > 600 and all((MOD / n).exists() for n in names())))
        else:
            window = wait(our_window, 20)
            checks.append(("a window showed", bool(window)))
            if black:
                checks.append(("the launcher's wait screen is gone", black.poll() is not None))
            time.sleep(4)
            checks.append(("the game waits, with no window", proc.poll() is None and launch_pair.main_window(proc.pid) is None))
            if window:
                checks.append(("a picture of it", bench.screenshot(window, str(OUT / f"{case}_window.png")) is not False))
                user32.PostMessageW(window, 0x0010, 0, 0)  # WM_CLOSE: its X
            checks.append(("the game closed after it", wait(proc.poll, 15) is not None))
            log = log_of(proc.pid)
            checks.append((f"the tool ended with {ENDS[case]} and the game closes",
                           any(f"the tool ended with {ENDS[case]} " in l and "the game closes" in l for l in log)))
            checks.append(("no list of files in place", not READY.exists()))
            checks.append(("no files of ours in the mod's folder", not (MOD / "obj" / "P_EX100_RX.mdlx").exists()))
        for l in log:
            print("  log:", l)
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait(30)
        if black and black.poll() is None:
            black.kill()
        if case in BROKEN:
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
        r = subprocess.run([*TOOL, "quiet"], capture_output=True, text=True, errors="replace")
        print("put back:", r.returncode == 0 and len(names()), "files")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
