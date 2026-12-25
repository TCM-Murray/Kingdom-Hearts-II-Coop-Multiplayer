"""Runs a list of benches, two pairs of game copies at a time.

Usage (from the repo root): py tools/bench_batch.py <list file> <folder with the DLLs> <folder for the outputs> [--pairs 1]
A line: <dll name without .dll> | <label> | <script and arguments> [| solo]
Lines with the same DLL run together, in the list's order, one per pair; the DLL is installed only while no copy runs (both
pairs load the one installed file). solo: that run alone (it changes files in the game folder, or somebody plays it).
Each output goes to <label>.txt; one line per finished run here. A file named stop in the outputs' folder ends the batch
after the runs in progress (delete it before the next batch).
"""
import argparse
import hashlib
import itertools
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


def install(dll):
    for _ in range(12):
        if not running():
            break
        time.sleep(5)
    else:
        print("STOP: a game is running that this batch didn't close", flush=True)
        sys.exit(2)
    for d in ("mod/kh2/dll/", "mods/kh2/KH2 Coop/", "mods/kh2/KH2-Coop/"):  # the last: as the zip's install names it
        if not os.path.isdir(GAME + d):
            continue
        shutil.copyfile(dll, GAME + d + "kh2coop.dll")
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
        subprocess.run(["taskkill", "/F", "/FI", f"PID eq {pid}", "/FI", "IMAGENAME eq KINGDOM HEARTS II FINAL MIX.exe"],
                       capture_output=True)


def one(label, cmd, pair, sha, out):
    if os.path.exists(os.path.join(out, "stop")):
        return print(f"{label}: not run (stop)", flush=True)
    t = time.time()
    env = dict(os.environ, PYTHONUNBUFFERED="1", KH2COOP_BENCH_PAIR=str(pair))
    for _ in range(3):  # the run before may still be closing its games: then this one refuses to start
        with open(os.path.join(out, label + ".txt"), "w", encoding="utf-8") as fh:
            try:
                code = subprocess.run("py " + cmd, stdout=fh, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env, timeout=900).returncode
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
        rows = [[x.strip() for x in l.split("|")] for l in fh if l.strip() and not l.startswith("#")]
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
        for t in threads:
            t.join()
        for _, label, cmd, _ in (r for r in group if len(r) > 3):
            one(label, cmd, 1, sha, a.out)


if __name__ == "__main__":
    main()
