"""Self-test of the benches' own verdict, no game needed: a crash, a game that ended by itself, a frozen one or a missing
--need line is never a PASS.

Usage: py tools/test_bench_verdict.py   (about 15 s; exit 0 = PASS)
"""
import os
import socket
import struct
import subprocess
import sys
import tempfile
import threading

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bench  # noqa: E402
import kh2cmd  # noqa: E402
import test_extra_copy as tx  # noqa: E402


def answering(port):
    """A game that runs: answers the 'live' question."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", port))

    def run():
        while True:
            data, who = s.recvfrom(2048)
            _, seq = struct.unpack_from("<II", data)
            for text in ("epoch 1", "end 1"):
                s.sendto(struct.pack("<II", kh2cmd.MAGIC, seq) + text.encode(), who)
    threading.Thread(target=run, daemon=True).start()


def main():
    with tempfile.TemporaryDirectory() as folder:
        check(folder)
    print("PASS")


def check(folder):
    procs = [subprocess.Popen([sys.executable, "-c", "import time; time.sleep(120)"]) for _ in range(2)]
    try:
        copies = [bench.Copy(n, p, 0) for n, p in zip("AB", procs)]
        for c in copies:
            c.log = os.path.join(folder, c.name + ".log")
        bench.COPIES["A"]["debug"], bench.COPIES["B"]["debug"] = 27981, 27982  # no bench pair uses these
        answering(27981)

        def logs(a, b):
            for c, text in zip(copies, (a, b)):
                c.pos, c.all, c.crash = 0, [], None
                with open(c.log, "w", encoding="utf-8") as fh:
                    fh.write(text + "\n")
        good = "00:00:00.500 co-op: ON (a co-op save): 1 co-op hooks on\n00:00:01.000 grab sync: B_LK120 grabs"
        crash = good + f"\n00:00:02.000 {bench.CRASH} at 0x1"
        off = "00:00:00.500 co-op: OFF, the game plays as normal KH2 (a plain save)"
        logs(good, good)
        assert tx.verdict(True, copies, ["A:grabs", "B:B_LK\\d+"], [])
        assert not tx.verdict(False, copies, [], [])
        assert not tx.verdict(True, copies, ["A:never logged"], [])
        logs(good, crash)
        out = []
        assert not tx.verdict(True, copies, [], out) and "B crash" in out[0]
        logs(good, good)
        out = []
        assert bench.live_at_end(copies[:1], out, folder) and "epoch 1" in out[0]
        out = []
        assert not bench.live_at_end(copies, out, folder) and "B FROZEN" in out[-1], out
        dumped = os.path.join(folder, f"frozen_{procs[1].pid}.dmp")
        with open(dumped, "rb") as fh:
            assert fh.read(4) == b"MDMP"
        logs(good, off)
        assert bench.live_at_end(copies, [], folder)  # co-op off: a game that never answers
        logs(good, good)
        procs[1].kill(), procs[1].wait()
        assert bench.live_at_end(copies, [], folder)  # closed on purpose: not frozen
        assert tx.verdict(True, copies, [], [])
        copies[1].proc = subprocess.Popen([sys.executable, "-c", "import os; os._exit(-1073740791)"])  # 0xC0000409, an abort
        copies[1].proc.wait()
        assert not tx.verdict(True, copies, [], []) and "0xc0000409" in copies[1].crash
    finally:
        for p in procs:
            p.kill()
            p.wait()  # its log and dump can only be deleted then


if __name__ == "__main__":
    main()
