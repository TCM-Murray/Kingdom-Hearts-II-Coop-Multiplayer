"""Launch two KH2 copies for the one-PC test and place them side by side.

Usage: py tools/launch_pair.py [--pad-a 0] [--pad-b 2] [--monitor-x 0] [--monitor-y 0] [--width 1280] [--height 760]
                               [--vpad-a PORT] [--vpad-b PORT] [--single]

--vpad-a/--vpad-b: that copy ignores real pads and takes a scripted pad from
tools/vpad.py on that UDP port (works with no KH2 window focused).
--single: launch copy A only (no peer link).
--only-b: launch copy B only (e.g. to restart the friend side while A keeps running).
--host-auto: copy A runs like the real host (KH2COOP_PEER=auto: it learns copy B's
address from B's first packet), copy B like the friend's PC (sends to A).
--steam: copy A is the host over Steam (KH2COOP_PEER=steam, ROLE=host): a Steam friend
joins it with Join Game (TODO 6.7). --steam-peer <SteamID64>: send to that account
instead of waiting. A Steam link can't reach copy B on the same PC (one Steam account).
Any other KH2COOP_* variable set in the calling environment is passed through
(e.g. KH2COOP_NET_SIM=40,20,2 for the Wi-Fi simulator).
--env-a KEY=VALUE / --env-b KEY=VALUE (repeatable): settings for one copy only.

Copy A (left half) only reads XInput slot --pad-a, copy B (right half) only
--pad-b; both keep reading their pad while unfocused (see src/dll/kh2coop.cpp).
Each copy streams its Sora to the other over UDP on 127.0.0.1 (A: 27701,
B: 27702; see src/dll/avatar_link.hpp).
With SAVE_GUARD=1 (the default here; start_host.bat sets 0) game saves go to a sandbox and
LOAD (CO-OP) uses build/test_coop_saves/<copy>/ instead of the real co-op save file.
Steam must be running. Placement needs the game in windowed mode: set
KH2COOP_DISPLAY_MODE=2 (the save guard then serves the game a windowed copy of its
settings file; the guard keeps the game's own settings changes out of the real file).
"""
import contextlib
import argparse
import ctypes
import ctypes.wintypes as wt
import os
import subprocess
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = r"D:\SteamLibrary\steamapps\common\KINGDOM HEARTS -HD 1.5+2.5 ReMIX-"
EXE = "KINGDOM HEARTS II FINAL MIX.exe"

user32 = ctypes.WinDLL("user32", use_last_error=True)
user32.SetProcessDPIAware()
WNDENUMPROC = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)


def main_window(pid):
    found = []

    def cb(hwnd, _):
        owner = wt.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(hwnd, cls, 64)
        # Panacea's console (show_console=true) and our F3 panel belong to the game process too: skip them
        if (owner.value == pid and user32.IsWindowVisible(hwnd) and not user32.GetWindow(hwnd, 4)  # GW_OWNER
                and cls.value not in ("ConsoleWindowClass", "kh2coop_diag_panel")):
            found.append(hwnd)
            return False
        return True

    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return found[0] if found else None


def hide_console(pid):
    """Hides a bench copy's loader console (showConsole in mods-manager.yml; your own game keeps it). It takes focus as
    it opens: a click there froze a copy ('Select' title) and a Ctrl+C ended one (session 97). True if one was hidden."""
    hidden = []

    def cb(hwnd, _):
        owner = wt.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        cls = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(hwnd, cls, 64)
        if owner.value == pid and cls.value == "ConsoleWindowClass" and user32.IsWindowVisible(hwnd):
            user32.ShowWindow(hwnd, 0)  # SW_HIDE
            hidden.append(hwnd)
        return True

    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return bool(hidden)


@contextlib.contextmanager
def file_lock():
    """Hold this around closing a game by force. The game's file lock is a semaphore with a name, "CFileMan" (exe+0x107180), so all
    open copies share it, and Windows doesn't give it back for a game that dies while it reads a file: the others then froze at
    their next file until none was open (2026-12-25, 2026-12-29). Not had after 5 s: such a dead game has it, and the end frees it."""
    k = ctypes.WinDLL("kernel32")
    k.OpenSemaphoreW.restype, k.OpenSemaphoreW.argtypes = wt.HANDLE, [wt.DWORD, wt.BOOL, wt.LPCWSTR]
    k.WaitForSingleObject.argtypes, k.CloseHandle.argtypes = [wt.HANDLE, wt.DWORD], [wt.HANDLE]
    k.ReleaseSemaphore.argtypes = [wt.HANDLE, wt.LONG, ctypes.c_void_p]
    h = k.OpenSemaphoreW(0x100002, False, "CFileMan")  # SYNCHRONIZE | SEMAPHORE_MODIFY_STATE; none = no game open
    if h and k.WaitForSingleObject(h, 5000):
        print("the games' shared file lock was left taken by a closed game: freed")
    try:
        yield
    finally:
        if h:
            k.ReleaseSemaphore(h, 1, None)  # a count of 1 is its most: one too many does nothing
            k.CloseHandle(h)


class GameProcess(subprocess.Popen):
    def kill(self):
        with file_lock():
            super().kill()
            try:
                self.wait(30)
            except subprocess.TimeoutExpired:
                pass


def launch(name, pad, listen, peer, vpad=0, extra=(), pair=True):
    env = dict(os.environ, SteamAppId="2552430", SteamGameId="2552430",
               KH2COOP_PAD=str(pad), KH2COOP_BACKGROUND="1",
               KH2COOP_LISTEN=str(listen), KH2COOP_PEER=peer,
               KH2COOP_PUPPET=os.environ.get("KH2COOP_PUPPET", "1"),
               KH2COOP_PUPPET_COLLIDE=os.environ.get("KH2COOP_PUPPET_COLLIDE", "1"),
               KH2COOP_XINPUT_ONLY=os.environ.get("KH2COOP_XINPUT_ONLY", "0"),
               KH2COOP_SAVE_GUARD=os.environ.get("KH2COOP_SAVE_GUARD", "1"),
               KH2COOP_CLONE_TARGET=os.environ.get("KH2COOP_CLONE_TARGET", "1"),
               KH2COOP_VPAD=str(vpad))
    if pair:  # two copies on this PC share a join code; your own game as the Host (--single) uses kh2coop.ini's
        env.setdefault("KH2COOP_JOIN_CODE", "two copies here")
    env.update(kv.split("=", 1) for kv in extra)
    # Tests (SAVE_GUARD=1) never touch the real co-op save file: each copy gets its own under build/.
    if env["KH2COOP_SAVE_GUARD"] == "1" and "KH2COOP_COOP_SAVE_DIR" not in env:
        env["KH2COOP_COOP_SAVE_DIR"] = os.path.join(ROOT, "build", "test_coop_saves", name)
    made = os.path.join(os.path.dirname(GAME), "KINGDOM HEARTS openkh", "mod", "kh2", "coop_prepare", "ready.txt")
    if env.get("KH2COOP_PREPARE") == "0" and not os.path.exists(made):  # the game itself won't make them: no Roxas, no labels
        raise SystemExit("mod/kh2 has no files made from the game (a Mods Manager Build empties it): run py tools/deploy.py")
    return GameProcess([os.path.join(GAME, EXE)], cwd=GAME, env=env)


def wait_window(proc, timeout=60):
    end = time.time() + timeout
    while time.time() < end:
        if proc.poll() is not None:
            raise SystemExit(f"pid {proc.pid} exited (code {proc.returncode})")
        if hide_console(proc.pid):
            print(f"pid {proc.pid}: the loader's console hidden")
        hwnd = main_window(proc.pid)
        if hwnd:
            return hwnd
        time.sleep(0.1)
    raise SystemExit(f"pid {proc.pid}: no window after {timeout}s")


def wait_windowed(hwnd, timeout=15):
    """The game reads its display mode a few seconds after its window appears and then resizes and moves
    itself; wait until the window has a title bar (windowed) and kept its size for 1 s."""
    user32.GetWindowLongW.restype = ctypes.c_long
    end = time.time() + timeout
    last, since = None, time.time()
    while time.time() < end:
        r = wt.RECT()
        user32.GetWindowRect(hwnd, ctypes.byref(r))
        style = user32.GetWindowLongW(hwnd, -16) & 0xFFFFFFFF  # GWL_STYLE
        now = (r.left, r.top, r.right, r.bottom, style)
        if now != last:
            last, since = now, time.time()
        elif style & 0x00C00000 == 0x00C00000 and time.time() - since >= 1.0:  # WS_CAPTION
            return True
        time.sleep(0.2)
    return False


def place(hwnd, x, y, w, h):
    SWP_NOZORDER, SWP_SHOWWINDOW = 0x0004, 0x0040
    user32.ShowWindow(hwnd, 9)  # SW_RESTORE
    user32.SetWindowPos(hwnd, None, x, y, w, h, SWP_NOZORDER | SWP_SHOWWINDOW)


def whole_screen(hwnd, x, y):
    """No border, over the whole of the monitor whose corner is x, y."""
    user32.MonitorFromPoint.restype, user32.MonitorFromPoint.argtypes = wt.HMONITOR, [wt.POINT, wt.DWORD]
    user32.GetMonitorInfoW.argtypes = [wt.HMONITOR, ctypes.c_void_p]
    info = (wt.DWORD * 10)(40)  # MONITORINFO: size, the monitor's rectangle, its work area, flags
    user32.GetMonitorInfoW(user32.MonitorFromPoint(wt.POINT(x, y), 2), info)
    left, top, right, bottom = (ctypes.c_int(v).value for v in info[1:5])
    user32.SetWindowLongW(hwnd, -16, ctypes.c_long(0x90000000).value)  # GWL_STYLE: WS_POPUP | WS_VISIBLE
    user32.SetWindowPos(hwnd, None, left, top, right - left, bottom - top, 0x0060)  # SWP_FRAMECHANGED | SWP_SHOWWINDOW


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pad-a", type=int, default=0)
    ap.add_argument("--pad-b", type=int, default=2)
    ap.add_argument("--monitor-x", type=int, default=0)
    ap.add_argument("--monitor-y", type=int, default=0)
    ap.add_argument("--vpad-a", type=int, default=0)
    ap.add_argument("--vpad-b", type=int, default=0)
    ap.add_argument("--single", action="store_true")
    ap.add_argument("--only-b", action="store_true")
    ap.add_argument("--host-auto", action="store_true")
    ap.add_argument("--steam", action="store_true")
    ap.add_argument("--steam-peer", default="")
    ap.add_argument("--env-a", action="append", default=[])
    ap.add_argument("--env-b", action="append", default=[])
    ap.add_argument("--width", type=int, default=1280)
    ap.add_argument("--height", type=int, default=760)
    a = ap.parse_args()

    copies = []
    # A listens on 27701 and sends to B on 27702, and vice versa.
    plan = [("A", a.pad_a, a.vpad_a, a.monitor_x, 27701, 27702),
            ("B", a.pad_b, a.vpad_b, a.monitor_x + a.width, 27702, 27701)]
    for name, pad, vpad, x, listen, peer in plan[:1] if a.single else plan[1:] if a.only_b else plan:
        peer_addr = "auto" if (a.host_auto and name == "A") else f"127.0.0.1:{peer}"
        extra = a.env_a if name == "A" else a.env_b
        if (a.steam or a.steam_peer) and name == "A":
            peer_addr = f"steam:{a.steam_peer}" if a.steam_peer else "steam"
            extra = ["KH2COOP_ROLE=host"] + extra
        proc = launch(name, pad, listen, peer_addr, vpad, extra, pair=not a.single)
        hwnd = wait_window(proc)
        if not wait_windowed(hwnd):
            print(f"copy {name}: still full screen after 15 s (KH2COOP_DISPLAY_MODE=2 starts it windowed)")
        place(hwnd, x, a.monitor_y, a.width, a.height)
        copies.append((name, proc.pid, pad))
        source = f"virtual pad port {vpad}" if vpad else f"XInput slot {pad}"
        print(f"copy {name}: pid {proc.pid}, {source}, placed at x={x} y={a.monitor_y}")
        time.sleep(5)
    # Re-place every copy in case a window moved while the next one started.
    for (name, pid, _), x in zip(copies, [p[3] for p in (plan[:1] if a.single else plan[1:] if a.only_b else plan)]):
        hwnd = main_window(pid)
        if hwnd:
            place(hwnd, x, a.monitor_y, a.width, a.height)


if __name__ == "__main__":
    main()
