"""World progress shared through the story copy (story_sync.cpp), two copies on this PC, scripted.

Usage: py tools/test_world_share.py [case ...] (default: pieces other_save)
  pieces      [normal run] TODO 5.43, save 10 in Land of Dragons 08/0B (two crowns): the friend picks one up, then the
              host the other. PASS = each piece reaches the other's save and its crown there is gone within 3 s, by the
              game's own pickup (message, burst; screenshots pieces_friend, pieces_host), only that crown; neither loses
              one, and no crown stands when both come back.
  chests      [normal run] TODO 5.34, the same room: eight chests open in both saves are closed in the host's memory, as
              if the friend had opened them before the session. PASS = the host gets each item once and has them open,
              the friend gets nothing more, and all stay open in both through two room loads.
  other_save  [normal run] the friend's save made another playthrough's in memory (extra story flags, 5 pieces and
              2 chests): the 'different save' screen, then Continue Playing. PASS = none of them ever reaches the host,
              and the friend ends with the host's pieces and chests only.
  map_talk    [normal run] TODO 5.32: a World Map talk waits in the host's game only (a world flag set and queued by
              hand, as exe+0x3DF2E0 does; the friend has neither), then both go to the World Map. Prints the queue
              over time in both games. PASS = both games drain the talk and end with the same world flags.
  map_late    [normal run] TODO 5.68: the talk waits in both games, and the host's World Map has played it before the
              friend's loads (two PCs: 3 s late after a skip). Both play the map once; then the friend's world bytes are put
              back to before it, and both go there again. PASS = the friend's map plays it too, and both end the same.
  bad_queue   [FORCED FAILURE CASE] an id no table has in the host's queue at a load of a normal room, put right before
              any World Map: the friend must skip the world flags with a log line. Then a talk the friend's game queued
              itself, which the host's never gets: it must stay queued through the copy and leave on the World Map.
--control: the run of a version before the fix (its title says FORCED FAILURE CASE).
Every run uses the bench's own save copies (save guard on)."""
import os
import random
import struct
import sys
import time

import bench
import peek
from test_extra_copy import write_mem

SAVE = 0x9A98B0  # VERIFIED_OFFSETS: the save in memory
PIECES, PIECES_N = 0x24A0, 0x50
CHESTS, CHESTS_N = 0x23AC, 0x34
BAG, BAG_N = 0x3580, 0x140  # item counts, one byte each
FLAGS, QUEUE, COUNT, WORLD_END = 0x4038, 0x4058, 0x4157, 0x419C
RECORDS = 0x3FEC
WLDF = 0x2A24F48  # pointer to the world-flag table: +4 count, rows of 0x10 from +8
MAP = (0x0F, 0x00)
OUT = os.path.join(bench.ROOT, "build", "bench")
TITLES = {"pieces": "[normal run]", "chests": "[normal run]", "other_save": "[normal run]", "map_talk": "[normal run]",
          "map_late": "[normal run]", "bad_queue": "[FORCED FAILURE CASE]"}


def save(c, off, n):
    return peek.read(c.game.h, c.game.base + SAVE + off, n)


def poke(c, off, data):
    write_mem(c, c.game.base + SAVE + off, data)


def bits(b):
    return {i for i in range(len(b) * 8) if b[i // 8] >> (i % 8) & 1}


def pieces(c):
    return bits(save(c, PIECES, PIECES_N))


def chests(c):
    return bits(save(c, CHESTS, CHESTS_N))


def chest_bits(c, change):
    """Writes c's chests anew: change(set) gives the new set."""
    b = bytearray(CHESTS_N)
    for i in change(chests(c)):
        b[i // 8] |= 1 << i % 8
    poke(c, CHESTS, bytes(b))


def crowns(c):
    return [(a, struct.unpack("<3f", peek.read(c.game.h, a + 0x70, 12))) for a, n in bench.actors(c) if n.startswith("F_EX260")]


def go(copies, world, room, seconds=4):
    bench.warp(world, room)
    bench.wait(f"both in {world:02X}/{room:02X}", lambda: all(c.room() == (world, room) and c.game.sora() for c in copies),
               90, copies)
    time.sleep(seconds)


def shots(copies, name):
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"world_share_{name}_{c.name}.png"))


def soon(cond, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.1)
    return False


def take(c, copies, what):
    """c's Sora onto a crown still standing in its room; the piece it gave."""
    before = pieces(c)
    for _, at in crowns(c):
        bench.debug(c.name, 15, at[0], at[1] - 5, at[2], fmt="<Iifff")
        if soon(lambda: pieces(c) != before, 4):
            break
    new = pieces(c) - before
    print(f"  {what} picked up piece(s) {sorted(new)}", flush=True)
    if len(new) != 1:
        raise bench.Failed(f"{what} picked up no crown")
    return new


def run_pieces(copies, ok):
    host, friend = copies
    bench.load_slot_both(copies, 10, (0x08, 0x00))
    time.sleep(4)
    go(copies, 0x08, 0x0B)
    start = pieces(host)
    print(f"  crowns: host {len(crowns(host))}, friend {len(crowns(friend))}; pieces {len(start)}, {len(pieces(friend))}")
    shots(copies, "pieces_start")
    gone = lambda c, m: [l for l in c.since(m) if "is gone: the other player took it" in l]
    n, marks = len(crowns(host)), [c.mark() for c in copies]
    f = take(friend, copies, "the friend")
    ok["the friend's piece reaches the host's save"] = soon(lambda: f <= pieces(host), 3)
    ok["its crown is gone in the host's game too"] = soon(lambda: len(crowns(host)) == n - 1, 3) and len(gone(host, marks[0])) == 1
    shots([host], "pieces_friend")  # at once: the line is gone after about 1.9 s
    time.sleep(4)
    ok["the other crown still stands in both"] = len(crowns(host)) == n - 1 == len(crowns(friend))
    h = take(host, copies, "the host")
    ok["the host's piece reaches the friend's save"] = soon(lambda: h <= pieces(friend), 3)
    ok["its crown is gone in the friend's game too"] = soon(lambda: len(crowns(friend)) == n - 2, 3) and len(gone(friend, marks[1])) == 1
    shots([friend], "pieces_host")
    time.sleep(4)
    go(copies, 0x08, 0x0C)
    want = start | f | h
    ok["both have both pieces after a room load"] = pieces(host) == want and pieces(friend) == want
    go(copies, 0x08, 0x0B)
    ok["no crown stands when they come back"] = not crowns(host) and not crowns(friend)
    ok["nobody lost a piece"] = pieces(host) == want and pieces(friend) == want
    shots(copies, "pieces_end")


def run_chests(copies, ok):
    host, friend = copies
    bench.load_slot_both(copies, 10, (0x08, 0x00))
    time.sleep(4)
    go(copies, 0x08, 0x0B)
    ours = set(sorted(chests(host) & chests(friend))[:8])
    bags = {c.name: save(c, BAG, BAG_N) for c in copies}
    gain = lambda c: sum(max(0, y - x) for x, y in zip(bags[c.name], save(c, BAG, BAG_N)))
    mark = host.mark()
    chest_bits(host, lambda now: now - ours)
    ok["the host gets the friend's chests"] = soon(lambda: ours <= chests(host), 15)
    time.sleep(1)
    shots(copies, "chests")
    given = [l for l in host.since(mark) if "opened without us" in l]
    first = gain(host)
    print(f"  chests {sorted(ours)}: the host's bag gained {first}, the friend's {gain(friend)}")
    for l in given:
        print("   ", l[13:120])
    ok["with their items"] = first > 0 and first == sum("is ours" in l for l in given)
    go(copies, 0x08, 0x0C)
    ok["the friend's are still open after a room load"] = ours <= chests(friend)
    go(copies, 0x08, 0x0B, 8)
    ok["all are open in both at the end"] = ours <= chests(friend) and ours <= chests(host)
    ok["nobody got an item twice"] = gain(host) == first and gain(friend) == 0


def run_other_save(copies, ok):
    host, friend = copies
    bench.load_slot_both(copies, 10, (0x08, 0x00))
    time.sleep(4)
    go(copies, 0x08, 0x0C)
    mine = pieces(host)
    foreign = set(sorted(set(range(64, 104)) - mine)[:5])
    shut = chests(host)
    odd = set(sorted(set(range(1, CHESTS_N * 8)) - shut - chests(friend))[:2])
    b = bytearray(save(friend, PIECES, PIECES_N))
    for i in foreign:
        b[i // 8] |= 1 << i % 8
    mark = friend.mark()
    time.sleep(random.random())  # any moment of the checks' half second (a stale check let the pieces out, run 3)
    poke(friend, 0x1C90 + 0x20 * 0x11 + 0x18, b"\xff\xff\xff")  # the flags first: from here it's another playthrough
    poke(friend, PIECES, bytes(b))
    chest_bits(friend, lambda now: now | odd)
    leaked = soon(lambda: bool(pieces(host) & foreign or chests(host) & odd), 9)
    lines = friend.since(mark)
    ok["the 'different save' screen opened"] = any("another playthrough" in l for l in lines)
    ok["no piece or chest reached the host while it was open"] = not leaked
    shots(copies, "other_save")
    bench.debug("B", 10, 5)  # Continue Playing
    time.sleep(3)
    go(copies, 0x08, 0x0B)
    time.sleep(6)
    ok["the friend has the host's pieces only"] = pieces(friend) == mine
    ok["the host's pieces are as they were"] = pieces(host) == mine
    ok["the same for the chests"] = chests(friend) == shut == chests(host)


def talks(c):
    """[(flag id, World Map talk)] of the world-flag table."""
    t = struct.unpack("<Q", peek.read(c.game.h, c.game.base + WLDF, 8))[0]
    n = struct.unpack("<i", peek.read(c.game.h, t + 4, 4))[0]
    rows = [peek.read(c.game.h, t + 8 + 16 * i, 16) for i in range(n)]
    return [(r[0], struct.unpack_from("<i", r, 8)[0]) for r in rows]


def queue(c):
    n = save(c, COUNT, 1)[0]
    return list(save(c, QUEUE, n)) if n else []


def add(c, i):
    """World flag i set and queued in c's game, as exe+0x3DF2E0 does."""
    n = save(c, COUNT, 1)[0]
    poke(c, FLAGS + i // 8, bytes([save(c, FLAGS + i // 8, 1)[0] | 1 << i % 8]))
    poke(c, QUEUE + n, bytes([i]))
    poke(c, COUNT, bytes([n + 1]))


def open_map(copies, flag, name, seconds=45, who=None):
    """Both to the World Map; {copy: [(room, queue, flag set)]}, one entry per change. Over early once the talk came and left in both."""
    bench.warp(*MAP)
    seen, last, t0, shot, new = {c.name: [] for c in copies}, {}, time.time(), set(), 0.0
    while time.time() - t0 < seconds:
        t = time.time() - t0
        for c in copies:
            row = (c.room(), tuple(queue(c)), flag in bits(save(c, FLAGS, 0x20)))
            if last.get(c.name) != row:
                last[c.name], new = row, t
                seen[c.name].append(row)
                print(f"  {t:6.2f} {c.name} room {row[0][0]:02X}/{row[0][1]:02X} queue {list(row[1])} "
                      f"flag {'set' if row[2] else 'clear'}", flush=True)
            c.lines()
            if c.crash or not c.alive():
                raise bench.Failed(f"copy {c.name} crashed: {c.crash}")
        for k in (8, 12, 20):
            if t > k and k not in shot:
                shot.add(k)
                shots(copies, f"{name}_{k}")
        if t > 21 and t - new > 6 and all(last[c.name][0] == MAP and not last[c.name][1] and any(flag in r[1] for r in seen[c.name]) for c in who or copies):
            break  # after the last picture, nothing new for 6 s
        time.sleep(0.03)
    return seen


def pending(copies):
    """Save 23 in both games; (the table, a flag with a talk not played yet: Twilight Town's 502 if there)."""
    bench.load_slot_both(copies, 23, (0x0A, 0x01))
    time.sleep(4)
    have = bits(save(copies[0], FLAGS, 0x20))
    table = talks(copies[0])
    free = [(i, t) for i, t in table if t and i not in have]
    flag, talk = next(((i, t) for i, t in free if t == 502), free[0])
    print(f"  {len(table)} rows, {len(free)} with a talk not played yet; taken: flag {flag}, talk {talk}; queues before: "
          f"host {queue(copies[0])}, friend {queue(copies[1])}")
    return table, flag


def story_lines(c, mark):
    lines = [l[13:220] for l in c.since(mark) if "story sync:" in l]
    print("\n".join(f"  {c.name}: {l}" for l in lines))
    return lines


def run_map(copies, ok):
    host, friend = copies
    _, flag = pending(copies)
    mark = friend.mark()
    add(host, flag)
    time.sleep(4)
    seen = open_map(copies, flag, "map_talk")
    for c in copies:
        ok[f"{c.name}: on the World Map"] = c.room() == MAP
        ok[f"{c.name}: the talk waited, then left the queue"] = any(flag in r[1] for r in seen[c.name]) and not queue(c)
    a, b = (save(c, RECORDS, WORLD_END - RECORDS) for c in copies)
    differ = [RECORDS + i for i in range(len(a)) if a[i] != b[i] and not QUEUE <= RECORDS + i < COUNT]
    print(f"  world bytes that differ: {[hex(x) for x in differ]}")
    ok["the same world flags in both"] = not differ
    story_lines(friend, mark)


def run_late(copies, ok):
    host, friend = copies
    _, flag = pending(copies)
    for c in copies:
        add(c, flag)
    before = save(friend, RECORDS, WORLD_END - RECORDS)
    time.sleep(4)
    open_map(copies, flag, "map_late_first")
    if queue(host) or flag not in bits(save(host, FLAGS, 0x20)):
        raise bench.Failed("SETUP FAILURE: the host's World Map didn't play the talk")
    go(copies, 0x0A, 0x01)
    poke(friend, RECORDS, before)
    mark = friend.mark()
    print(f"  put back: queues host {queue(host)}, friend {queue(friend)}")
    seen = open_map(copies, flag, "map_late", who=[friend])
    rows = [r for r in seen["B"] if r[0] == MAP]
    ok["the friend's talk still waited on its World Map, and was played there"] = any(flag in r[1] for r in rows) and not queue(friend)
    a, b = (save(c, RECORDS, WORLD_END - RECORDS) for c in copies)
    differ = [RECORDS + i for i in range(len(a)) if a[i] != b[i] and not QUEUE <= RECORDS + i < COUNT]
    print(f"  world bytes that differ: {[hex(x) for x in differ]}")
    ok["the same world flags and records in both"] = not differ
    story_lines(friend, mark)


def run_bad(copies, ok):
    host, friend = copies
    table, flag = pending(copies)
    unknown = max(set(range(256)) - {i for i, _ in table})
    good, mine, mark = save(host, COUNT, 1), save(friend, FLAGS, WORLD_END - FLAGS), friend.mark()
    add(host, unknown)
    time.sleep(4)
    go(copies, 0x0A, 0x02)
    lines = story_lines(friend, mark)
    ok["the friend skipped the world flags, with a log line"] = any("isn't in our tables" in l for l in lines)
    ok["the friend's own world flags stayed"] = save(friend, FLAGS, WORLD_END - FLAGS) == mine
    poke(host, COUNT, good)  # no World Map may meet the bad id: the host's flag and queue put right
    poke(host, FLAGS + unknown // 8, bytes([save(host, FLAGS + unknown // 8, 1)[0] & ~(1 << unknown % 8)]))
    time.sleep(4)
    mark = friend.mark()
    add(friend, flag)
    seen = open_map(copies, flag, "own_talk", 25)
    ok["the friend's own waiting talk outlived the copy"] = any(
        "still waits for the World Map" in l for l in story_lines(friend, mark))
    ok["it left the queue on the World Map"] = any(flag in r[1] for r in seen["B"]) and not queue(friend)


CASES = {"pieces": run_pieces, "chests": run_chests, "other_save": run_other_save, "map_talk": run_map, "map_late": run_late,
         "bad_queue": run_bad}


def main():
    if "--control" in sys.argv:
        sys.argv.remove("--control")
        TITLES.update(dict.fromkeys(TITLES, "[FORCED FAILURE CASE] the old version:"))
    cases = sys.argv[1:] or ["pieces", "other_save"]
    if any(k not in CASES for k in cases):
        raise SystemExit(__doc__)
    os.makedirs(OUT, exist_ok=True)
    verdicts = []
    for case in cases:
        copies = bench.launch(["KH2COOP_ENEMY_GOD=1"])
        ok = {}
        for c, role in zip(copies, ("host", "friend")):
            bench.set_title(c.hwnd, f"{TITLES[case]} {case} ({role}) [TEST SETTING: nobody takes damage]")
        print(f"== {TITLES[case]} {case}", flush=True)
        try:
            CASES[case](copies, ok)
        except (bench.Failed, OSError) as e:
            ok[f"stopped: {e}"] = False
        finally:
            for c in copies:
                c.lines()
                ok[f"{c.name}: no crash"] = not c.crash and c.alive()
                print(f"  log {c.name}: {c.log}")
            notes = []
            ok["no game is frozen"] = bench.live_at_end(copies, notes, OUT)
            print("  " + "\n  ".join(notes))
            bench.close(copies)
        for k, v in ok.items():
            print(f"  {'ok  ' if v else 'FAIL'} {k}")
        verdicts.append(f"{case}: {'PASS' if all(ok.values()) else 'FAIL'}")
    print("\n".join(verdicts))
    sys.exit(0 if all(v.endswith("PASS") for v in verdicts) else 1)


if __name__ == "__main__":
    main()
