"""Runs a list of benches, two pairs of game copies at a time.

Usage (from the repo root): py tools/bench_batch.py <list file> <folder with the DLLs> <folder for the outputs> [--pairs 1]
A line: <dll name without .dll> | <label> | <script and arguments> [| solo]
Lines with the same DLL run together, in the list's order, one per pair; the DLL is installed only while no copy runs (both
pairs load the one installed file). solo: that run alone (it changes files in the game folder, or somebody plays it).
The DLL that was installed before is put back at the end. Each output goes to <label>.txt; one line per finished run here. A file named stop in the outputs' folder ends the batch
after the runs in progress (delete it before the next batch).
"""
import argparse
import contextlib
import hashlib
import itertools
import launch_pair
import os
import queue
import re
import shutil
import subprocess
import sys
import threading
import time

GAME = "D:/SteamLibrary/steamapps/common/KINGDOM HEARTS openkh/"


def running():
    return "KINGDOM HEARTS" in subprocess.run(["tasklist"], capture_output=True, text=True).stdout


def places():
    """Every kh2coop.dll of this PC's install (KH2-Coop: as the zip's install names it)."""
    dirs = ("mod/kh2/dll/", "mods/kh2/KH2 Coop/", "mods/kh2/KH2-Coop/")
    return [GAME + d + "kh2coop.dll" for d in dirs if os.path.isdir(GAME + d)]


def closed():
    """Waits up to a minute for every game to close."""
    for _ in range(12):
        if not running():
            return True
        time.sleep(5)
    return False


def read(path):
    with open(path, "rb") as fh:
        return fh.read()


def keep():
    """The installed DLLs, {path: its copy in build/bench/before_batch}: a file, so a killed batch loses nothing."""
    folder = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "bench", "before_batch")
    os.makedirs(folder, exist_ok=True)
    kept = {}
    for path in places():
        if os.path.exists(path):
            kept[path] = os.path.join(folder, hashlib.sha256(read(path)).hexdigest()[:12] + ".dll")
            shutil.copyfile(path, kept[path])
    print("installed before the batch: " + (", ".join(sorted(set(kept.values()))) or "nothing"), flush=True)
    return kept


def put_back(kept):
    """The DLLs that were installed before the batch: its last group may be an old version."""
    changed = {p: k for p, k in kept.items() if not os.path.exists(p) or read(p) != read(k)}
    if changed and not closed():
        print("a game is still running", flush=True)
    for path, copy in changed.items():
        try:
            shutil.copyfile(copy, path)
            print(f"put back {os.path.basename(copy)} in {path}", flush=True)
        except OSError as e:
            print(f"NOT PUT BACK ({e}): with every game closed, copy {copy} over {path}", flush=True)


def install(dll):
    if not closed():
        print("STOP: a game is running that this batch didn't close", flush=True)
        sys.exit(2)
    for path in places():
        shutil.copyfile(dll, path)
    with open(dll, "rb") as fh:
        want = hashlib.sha256(fh.read()).hexdigest()
    with open(GAME + "mod/kh2/dll/kh2coop.dll", "rb") as fh:
        assert hashlib.sha256(fh.read()).hexdigest() == want, "the installed DLL isn't the one asked for"
    return want[:8]


def close_games(output):
    """Close the games a stopped run left open: the pids bench.py printed, and only if they are still KH2's."""
    with open(output, encoding="utf-8", errors="replace") as fh:
        pids = re.findall(r"^pid (\d+):", fh.read(), re.M)
    for pid in pids:
        with launch_pair.file_lock():
            subprocess.run(["taskkill", "/F", "/FI", f"PID eq {pid}", "/FI", "IMAGENAME eq KINGDOM HEARTS II FINAL MIX.exe"],
                           capture_output=True)


def one(label, cmd, pair, sha, out):
    if os.path.exists(os.path.join(out, "stop")):
        return print(f"{label}: not run (stop)", flush=True)
    t = time.time()
    env = dict(os.environ, PYTHONUNBUFFERED="1", KH2COOP_BENCH_PAIR=str(pair), KH2COOP_BENCH_LABEL=label)
    for _ in range(3):  # the run before may still be closing its games: then this one refuses to start
        with open(os.path.join(out, label + ".txt"), "w", encoding="utf-8") as fh:
            try:
                code = subprocess.run("py " + cmd, stdout=fh, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env,
                                      timeout=2400 if "--human" in cmd else 900).returncode
            except subprocess.TimeoutExpired:
                code = "TIMEOUT"
                close_games(os.path.join(out, label + ".txt"))  # else this pair refuses every later run
        with open(os.path.join(out, label + ".txt"), encoding="utf-8", errors="replace") as fh:
            if time.time() - t > 60 or "KH2 is already running" not in fh.read():
                break
        time.sleep(10)
    print(f"{time.strftime('%H:%M:%S')} {label}: exit {code} ({time.time() - t:.0f} s, dll {sha}, pair {pair})", flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("list"), ap.add_argument("dlls"), ap.add_argument("out")
    ap.add_argument("--pairs", type=int, default=2)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    with open(a.list, encoding="utf-8") as fh:
        rows = [[x.strip() for x in l.split(" | ")] for l in fh if l.strip() and not l.startswith("#")]
    kept = keep()
    try:
        groups(rows, a)
    finally:
        put_back(kept)


def groups(rows, a):
    for dll, group in itertools.groupby(rows, key=lambda r: r[0]):
        group = list(group)
        sha = install(os.path.join(a.dlls, dll + ".dll"))
        todo = queue.Queue()
        for r in group:
            if len(r) < 4:
                todo.put(r)

        def work(pair):
            time.sleep(25 * (pair - 1))  # the second pair starts once the first has booted
            while True:
                try:
                    _, label, cmd = todo.get_nowait()
                except queue.Empty:
                    return
                one(label, cmd, pair, sha, a.out)

        threads = [threading.Thread(target=work, args=(n + 1,)) for n in range(a.pairs)]
        for t in threads:
            t.start()
        try:
            while any(t.is_alive() for t in threads):
                time.sleep(1)  # join() alone would hold a Ctrl+C until the list is done
        except BaseException:  # Ctrl+C: no new runs, and the DLL goes back only once the ones in progress end
            print("stopping after the runs in progress", flush=True)
            with contextlib.suppress(queue.Empty):
                while True:
                    todo.get_nowait()
            for t in threads:
                t.join()
            raise
        for _, label, cmd, _ in (r for r in group if len(r) > 3):
            one(label, cmd, 1, sha, a.out)


if __name__ == "__main__":
    main()
