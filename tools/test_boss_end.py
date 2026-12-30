"""The benches of how a fight ends (docs/BENCHES.md, N6 and N7): each scenario's text says what it plays and what PASS means.

    py tools/test_boss_end.py boss_beaten --pick N --by A|B --env KH2COOP_AUTO_LIMIT=0 [--case broken] [test_extra_copy.py's options]
    py tools/test_boss_end.py killed_held --pick N --by A|B --env KH2COOP_AUTO_LIMIT=0 [--case broken]

--by is who lands the last hit (A the Host, B the Client). --pick, boss_beaten:
    0 Prison Keeper    1 the Experiment    2 Scar    3 Thresholder    4 Sark and the MCP    5 Saix    6 Demyx    7 Xaldin
--pick, killed_held:
    0 an Aerial Knocker (Rapid Blow)    1 a Living Bone (Rodeo)    2 a Dusk (Reversal)    3 a Dancer (Wild Dance)
    4 a Bolt Tower (its beam)    5 a Minute Bomb (its RC)    6 an Undead Pirate (Backshuffle)
Both pick their own save: --slot isn't used. AUTO_LIMIT=0: Triangle is mashed, and must not start a Limit.
"""
import collections, math, os, re, struct, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import kh2cmd  # noqa: E402
import netbench  # noqa: E402
import test_issue11 as i11  # noqa: E402  (also takes --case out of the arguments)
import test_extra_copy as t  # noqa: E402
from test_issue11b import sampler  # noqa: E402
from test_extra_copy import bench, find, head, load_both, OUT, peek, read_u, write_mem  # noqa: E402

BROKEN = i11.CASE == "broken"
NAME = {"A": "Host", "B": "Client"}
WORD, MENU, PROGRAMS = 0x2A171E8, 0x7435D0, 0x717008 + 4  # control taken away (3), the open menu, the room's three programs
FADES = (0xABB290, 0xABB3B0)  # the screen's two fades; +0x108 = 4: fully out (F21, L1537: a lead)
BLACK_MAX, FREE_MAX = 10.0, 2.0  # seconds
WORLD_MAP = (0x0F, 0x00)
SCENE = re.compile(r"scene log: cutscene '([^']+)' starts")
SKIPPED = re.compile(r"skip sync: we skipped '([^']+)'")

word = lambda c: read_u(c, c.game.base + WORD) & 3
menu = lambda c: read_u(c, c.game.base + MENU, 1)
dark = lambda c: 4 in [read_u(c, c.game.base + f + 0x108) for f in FADES]
starts = lambda c, m: [x.group(1) for l in c.since(m[c.name]) for x in [SCENE.search(l)] if x]


def setup(why):
    return bench.Failed(f"SETUP FAILURE: {why}")


def title(copies, what):
    for c in copies:
        bench.set_title(c.hwnd, f"{what} ({NAME[c.name]})" + ("  [FORCED FAILURE CASE]" if BROKEN else ""))


def after_death(c, m):
    """The scenes that game started from the boss's death on (his intro is left out)."""
    s = starts(c, m)
    return s[next((i for i, x in enumerate(s) if x.startswith("re_deadboss")), 0):]


def hitter(host, who):
    """Who landed a hit, from the attacker an enemy keeps at +0xD38 in the Host's game (F66): 'A', 'B', or None = no player."""
    return "A" if who == head(host) else "B" if who and who == netbench.find_copy(host.game) else None


attacker = lambda host, foe: bench.decode(host, read_u(host, foe + 0xD38))


def near(c, at, dist, side):
    """c's player goes beside that spot, on the side of the room's middle (dist < 0: the other side), `side` to the left of it."""
    far = math.hypot(at[0], at[2])
    x, z = (at[0] / far, at[2] / far) if far > 1 else (0.0, 1.0)
    bench.debug(c.name, 15, at[0] - x * dist - z * side, at[1] + 30.0, at[2] - z * dist + x * side, fmt="<Iifff")


def walks(c):
    """The farthest its Sora goes in 0.8 s of stick, another way if something is in front."""
    far = 0.0
    for x, y in (("0", "1"), ("0", "-1"), ("1", "0"), ("-1", "0")):
        p = t.actor_pos(c, head(c))
        c.game.pad.run(["stick", x, y, "800", "wait", "200"])
        q = t.actor_pos(c, head(c))
        far = max(far, math.hypot(q[0] - p[0], q[2] - p[2]))
        if far > 60:
            break
    return round(far)


def swings(c):
    """Attack pressed: its Sora plays an attack (motions 150 to 199)."""
    for _ in range(3):
        c.game.pad.run(["tap", "cross"])
        end = time.time() + 0.8
        while time.time() < end:
            if 150 <= (bench.motion(c, head(c)) or 0) <= 199:
                return True
            time.sleep(0.01)
    return False


# N6. What a boss leaves in Sora's save: how much of it there is. The places: F1301 (the bag), the character record's rows (section 2),
# the bag places from the item table of 03system.bin.
record = lambda at: lambda c: read_u(c, c.game.base + t.RECORDS + at, 1)
bag = lambda at: lambda c: read_u(c, c.game.base + 0x9ACE30 + at, 1)


def ability(n):
    return lambda c: sum(x & 0x7FFF == n for x in struct.unpack("<80H", peek.read(c.game.h, c.game.base + t.RECORDS + 0x54, 160)))


MAX_HP, REFLECT = ("max HP", record(5), (5, 2)), ("Reflect", bag(80), (1,))  # on Critical (the bench's saves) HP +5 is +2 (F1694)
DEAD = ("re_deadboss-0a", "re_deadboss2-0a")
Boss = collections.namedtuple("Boss", "name slot room program hit rc weak bonus gains scenes last")
# hit: whose HP is brought down; rc: where an RC is also taken; weak: small ones, one hit each; bonus: the reward's number in the game's
# bonus table (its bit at save+0x3704, F1741); last: the room it ends in. Rooms, programs, bonus and gains: the game's own room, mission
# (msn/us/*.bar) and bonus files. Models, scenes and last rooms: the kept two-PC log named. scenes: all of them, as when nobody skips; one
# Skip Scene ends the rest of its chain in that world too, as the game does (kh2coop_31440: Scar's 123 never came; 16416: the MCP's 505
# to 507). Rewards are Sora's own part only; each
# is what a later story save of the bench's has over the save used here (read from the file, 2026-12-30). SetInventory 275 and 528, in the
# Experiment's and Xaldin's room scripts, changed nothing there: not counted.
BOSSES = [
    # log kh2coop_49308
    Boss("Prison Keeper", 21, (0x0E, 0x03), 52, ("B_NM100",), (), (), 18, (("Flash Step", ability(559), (1,)),),
         DEAD + ("nm_event_119", "nm_event_120", "nm_event_121"), (0x0E, 0x02)),
    # log kh2coop_25456; his arms and head are actors of their own, with an HP each or not: unverified
    Boss("the Experiment", 36, (0x0E, 0x07), 64, ("B_NM110",), (), (), 20, (MAX_HP,),
         DEAD + ("nm_event_216", "nm_event_217"), WORLD_MAP),
    # logs kh2coop_7980, 31440; max MP +10 came as +5 between two of the bench's saves, on Critical
    Boss("Scar", 24, (0x0A, 0x0E), 55, ("B_LK110",), (), (), 29, (("max MP", record(7), (10, 5)),),
         DEAD + ("lk_event_122", "lk_event_123"), WORLD_MAP),
    # log kh2coop_10724; the Possessor (B_BB130) comes out by RC 67
    Boss("Thresholder", 11, (0x05, 0x0B), 72, ("B_BB100", "B_BB130"), (), (), 2, (("Upper Slash", ability(137), (1,)),),
         DEAD + ("bb_event_109",), (0x05, 0x0B)),
    # log kh2coop_29620, F1044; the MCP (B_TR020) took its damage only from RC 464 at a wall. unverified: that his HP can be written down
    Boss("Sark and the MCP", 38, (0x11, 0x09), 59, ("N_TR010_BTL_L", "B_TR020"), ("F_TR150",), (), 32, (MAX_HP, REFLECT),
         ("re_deadboss-1a", "re_deadboss2-0a", "tr_event_212", "hb_event_504", "hb_event_505", "hb_event_506", "hb_event_507"), WORLD_MAP),
    # log kh2coop_16444
    Boss("Saix", 43, (0x12, 0x0F), 56, ("B_EX160",), (), (), 25, (MAX_HP,),
         DEAD + ("eh_event_122a", "eh_event_506", "eh_event_122b"), (0x12, 0x0F)),
    # log kh2coop_30764; each round of his water forms has a time limit: they die in one hit here. He leads straight into the next fight
    Boss("Demyx", 26, (0x04, 0x04), 55, ("B_EX120_HB",), (), ("M_EX880",), 28,
         (("armor slots", record(0x10), (1,)), ("Blizzard", bag(21), (1,))), DEAD + ("hb_event_412",), (0x04, 0x10)),
    # log kh2coop_25776 (2)
    Boss("Xaldin", 30, (0x05, 0x0F), 82, ("B_EX130",), (), (), 4, (MAX_HP, REFLECT), DEAD + ("bb_event_215", "bb_event_216"), WORLD_MAP),
]


def skip(host):
    """The Host's Skip Scene. A scene over by then leaves a combat pause instead: closed. True = skipped."""
    m = host.mark()
    host.game.pad.run(["tap", "start", "wait", "1500"])
    if find(host.since(m), "link menu: a pause with Skip Scene"):
        host.game.pad.run(["tap", "down", "wait", "400", "tap", "cross", "wait", "400"])
        return True
    for _ in range(3):
        if menu(host) != 0x08:
            break
        host.game.pad.run(["tap", "start", "wait", "1500"])
    return False


def beat(copies, boss, last, m, limit, out):
    """The fight: both beside him, attacking and taking RCs. Each time he has lost HP to a hit, at most every 5 s, half of the rest goes,
    so every phase starts at its own HP (at 1 HP from the start he'd skip them). From a quarter of his HP on only `last` attacks: both
    together took him from there to 0 between two cuts (2026-12-30).
    Returns whether the last hit was `last`'s."""
    host, hp, foes, fighters, tops = copies[0], {}, [], copies, {}
    t0, put, cut, turn, was, hurt, low = time.time(), 0.0, time.time(), 0, {}, set(), None
    while not find(host.since(m["A"]), "scene log: cutscene 're_deadboss"):
        i11.alive_or_fail(copies)
        if time.time() - t0 > limit:
            raise setup(f"{boss.name} not beaten in {limit} s: HP {[(n, t.actor_hp(host, x)) for x, n in bench.actors(host) if n.startswith(boss.hit)]}, "
                        f"at a quarter or less {'for %.0f s' % (time.time() - low) if low else 'never'}")
        try:
            listed = bench.actors(host)
            hp = {x: t.actor_hp(host, x) or 0 for x, n in listed if n.startswith(boss.hit)}
            hp = {x: v for x, v in hp.items() if v > 0}
            tops = {x: read_u(host, read_u(host, x + 0x5C0, 8) + 4) for x in hp}
            hurt |= {x for x, v in hp.items() if v < was.get(x, 0)}
            was = hp
            for x, n in listed:
                if boss.weak and n.startswith(boss.weak) and (t.actor_hp(host, x) or 0) > 1:
                    write_mem(host, read_u(host, x + 0x5C0, 8), struct.pack("<i", 1))
            if time.time() - cut > 5 and hurt:
                cut = time.time()
                for x in hurt & set(hp):
                    sheet = read_u(host, x + 0x5C0, 8)
                    top, floor = struct.unpack("<ii", peek.read(host.game.h, sheet + 4, 8))  # his script's own floor stays
                    was[x] = max(hp[x] // 2 if hp[x] > top // 20 else 1, floor, 1)
                    write_mem(host, sheet, struct.pack("<i", was[x]))
                hurt = set()
            if hp and all(v <= max(tops[x] // 4, 1) for x, v in was.items()):
                low = low or time.time()
            elif hp:
                low = None
            fighters, foes = [last] if low else copies, list(hp) or foes
            if time.time() - put > 4:
                put, turn = time.time(), turn + 1
                goal = boss.rc if boss.rc and turn % 2 else boss.hit  # with a place for RCs: him and it in turn, from both sides
                for c in fighters:
                    goals = [t.actor_pos(c, x) for x, n in bench.actors(c) if n.startswith(goal) and (goal is boss.rc or (t.actor_hp(c, x) or 0) > 0)]
                    if goals:
                        near(c, goals[turn // 2 % len(goals)], -120.0 if boss.rc and turn % 4 > 1 else 120.0, 40.0 if c is host else -40.0)
                        if c.game.lock() != 2:
                            c.game.pad.run(["tap", "r1"])
        except (OSError, struct.error):  # an actor gone between two reads
            pass
        bench.both(lambda c: c.game.pad.run(t.MASH_X_TRIANGLE), fighters if hp else copies)
    try:
        whose = [hitter(host, attacker(host, x)) for x in foes]
    except OSError:  # his body is gone already
        whose = []
    out.append(f"{boss.name} beaten in {time.time() - t0:.0f} s; " + (f"from a quarter of his HP on ({time.time() - low:.0f} s) only the {NAME[last.name]} attacked"
               if low else "he fell from over a quarter of his HP") + f"; last hit by {[NAME.get(w, 'no player') for w in whose]}")
    return last.name in whose or bool(low) and any(whose)  # an RC's hit leaves the attacker before it there


def longest(rows):
    """The longest stretch of True in [(time, bool)], in seconds."""
    best, since = 0.0, None
    for when, on in rows:
        since = (since if since is not None else when) if on else None
        best = max(best, when - since if on else 0.0)
    return best


def boss_beaten(copies, a, out):
    """N6. A story boss (--pick) fought to his end by both players; --by lands the last hit. His HP goes down in steps, so he plays his
    phases. The Host skips each story scene after him once both games play it. PASS = his death and every scene after it play once in both
    games (or in neither: those the game passes over after a skip), both players come free in the room his story ends in, in the same
    version of it, and can walk there (on the World Map there is no walking),
    the reward is in each player's save exactly once (counted before and after), no screen stays black over 10 s, no crash.
    --case broken: the Client's save is told it had the reward already, as if its game missed it. A FAIL as meant: 'the Client got +0'."""
    host, friend = copies
    boss = BOSSES[a.pick]
    last = copies["AB".index(a.by)]
    load_both(copies, boss.slot, bench.save_rooms()[boss.slot])
    title(copies, f"boss_beaten: {boss.name}, the last hit by the {NAME[a.by]}")
    bit = (i11.BONUS + boss.bonus // 8, 1 << boss.bonus % 8)
    if any(i11.has(c, bit) for c in copies):
        raise setup(f"save {boss.slot} has {boss.name}'s reward already")
    m = {c.name: c.mark() for c in copies}
    bench.warp(*boss.room, boss.program)
    bench.wait("both in his room", lambda: all(c.room() == boss.room for c in copies), 90, copies)
    end = time.time() + 15
    while time.time() < end and not starts(host, m):
        time.sleep(0.5)
    if starts(host, m):
        time.sleep(4)  # Skip Scene is offered after frame 9
        skip(host)
    try:
        bench.wait("him in both games", lambda: all(bench.actor_by_model(c, boss.hit[0]) and not word(c) for c in copies), 60, copies)
    except bench.Failed as e:
        raise setup(str(e))
    before = {c.name: [read(c) for _, read, _ in boss.gains] for c in copies}
    if BROKEN:
        i11.put(friend, bit[0], bytes([i11.sv(friend, bit[0])[0] | bit[1]]))
    as_asked = beat(copies, boss, last, m, 240 if a.seconds == 420 else a.seconds, out)

    stop, shade = threading.Event(), {c.name: [] for c in copies}
    for c in copies:
        sampler(stop, lambda c=c: dark(c), shade[c.name], 0.05)
    t0, seen, free, skipped, ended, over = time.time(), 0, None, 0, False, []
    while time.time() - t0 < 200:
        i11.alive_or_fail(copies)
        played = [s for s in after_death(host, m) if "_event_" in s]
        if len(played) > seen:
            seen, free = len(played), None
            wait = time.time() + 15
            while time.time() < wait and played[-1] not in after_death(friend, m):
                i11.alive_or_fail(copies)
                time.sleep(0.1)
            time.sleep(4)
            skipped += skip(host)
            continue
        for c in copies:
            if menu(c) in (0x07, 0x0A):  # a window with what was given: OK, then out
                c.game.pad.run(["tap", "cross", "wait", "700", "tap", "circle", "wait", "300"])
        rooms, both = [c.room() for c in copies], set(after_death(host, m)) | set(after_death(friend, m))
        skips, over, prev = {x.group(1) for l in host.since(m["A"]) for x in [SKIPPED.search(l)] if x}, [], None
        for s in boss.scenes:
            if s in both:
                prev = s
            elif prev in skips and prev[:3] == s[:3]:  # the Host's skip passed over it; not into another world (tr 212, hb 504 plays)
                over.append(s)
        whole = rooms[0] == boss.last and set(boss.scenes) <= both | set(over)
        there = rooms[0] == rooms[1] and (rooms[0] == WORLD_MAP or all(c.game.sora() and not word(c) and menu(c) == 0xFF for c in copies))
        free = (free or time.time()) if there else None
        if free and time.time() - free > (6 if whole else 12):  # 12 s free with no new scene: what is missing won't come
            ended = True
            break
        time.sleep(0.1)
    stop.set()
    for c in copies:
        bench.screenshot(c.hwnd, os.path.join(OUT, f"boss_beaten_{a.pick}_{c.name}.png"))

    ok = True

    def say(good, text):
        nonlocal ok
        ok = ok and good
        out.append(f"{'ok' if good else 'WRONG'}: {text}")
    count = {c.name: collections.Counter(after_death(c, m)) for c in copies}
    names = list(boss.scenes) + sorted({s for n in count for s in count[n] if "_event_" in s} - set(boss.scenes))
    odd = [f"{s} (Host {count['A'][s]}, Client {count['B'][s]})" for s in names if (count["A"][s], count["B"][s]) != ((0, 0) if s in over else (1, 1))]
    say(not odd, f"{len(names)} scenes from his death on, {skipped} skipped by the Host, passed over by that skip as the game does: {over or 'none'}; "
        f"not once in each game: {odd or 'none'}")
    rooms = {c.name: "%02X/%02X" % c.room()[:2] for c in copies}
    progs = [struct.unpack("<3H", peek.read(c.game.h, c.game.base + PROGRAMS, 6)) for c in copies]
    say(ended and host.room() == friend.room() == boss.last and progs[0] == progs[1], f"{'both free' if ended else 'NOT both free'} after {time.time() - t0:.0f} s, rooms "
        f"{rooms} (expected {boss.last[0]:02X}/{boss.last[1]:02X}), versions {progs}")
    if ended and host.room() != WORLD_MAP:
        far = {NAME[c.name]: walks(c) for c in copies}
        say(min(far.values()) > 60, f"they walk {far}")
    for i, (what, read, one) in enumerate(boss.gains):
        got = [read(c) - before[c.name][i] for c in copies]
        say(got[0] == got[1] and got[0] in one, f"{what} (one reward is +{' or +'.join(map(str, one))}): the Host got +{got[0]}, the Client got +{got[1]}")
    black = {NAME[n]: round(longest(rows), 1) for n, rows in shade.items()}
    if not any(black.values()):
        out.append("SETUP FAILURE: no room change ever read as a black screen: that check tested nothing")
        return False
    say(max(black.values()) <= BLACK_MAX, f"the longest black screen {black} s (at most {BLACK_MAX:.0f})")
    if ok and not as_asked:
        out.append(f"SETUP FAILURE: all of it right, but the last hit wasn't the {NAME[a.by]}'s")
        return False
    return ok


# N7. Left out: the Samurai's and the Gambler's games (all but the two in them stand still, so nobody can hit him) and every boss (his
# death starts a scene, which takes control from both players by itself).
Holder = collections.namedtuple("Holder", "name obj model room programs door slot rc beside hits away")
# obj: made in front of the Host (0: the room has them); rc: the command that starts it (0: the enemy starts it); hits: it comes only after
# hits; away: how far the killer stays off until then. All but `slot` of 2 to 5 (59 for all) come from the scenario named.
HOLDERS = [
    Holder("an Aerial Knocker (Rapid Blow)", 0x14, "M_EX780", (0x0A, 0x05), (0, 0, 0), 0, 23, 370, 100.0, True, 2500.0),  # rapid_blow
    Holder("a Living Bone (Rodeo)", 0x0F, "M_EX670", (0x0A, 0x05), (0, 0, 0), 0, 23, 368, 150.0, False, 2500.0),  # rodeo
    Holder("a Dusk (Reversal)", 0x13E, "M_EX990", (0x06, 0x0D), (0, 0, 0), 0, 59, 69, 100.0, False, 0.0),  # rc_dusk, F436, F1190
    Holder("a Dancer (Wild Dance)", 0x4A0, "M_EX880", (0x06, 0x0D), (0, 0, 0), 0, 59, 397, 70.0, False, 0.0),  # wild_dance
    Holder("a Bolt Tower (its beam)", 0x8BE, "M_EX800", (0x06, 0x0D), (0, 0, 0), 0, 59, 0, 200.0, False, 0.0),  # bolt --where arena
    Holder("a Minute Bomb (its RC)", 0x07, "M_EX550", (0x06, 0x0D), (0, 0, 0), 0, 59, 311, 110.0, True, 0.0),  # bomb_facing
    Holder("an Undead Pirate (Backshuffle)", 0, "B_CA020", (0x10, 0x0F), (0, 0x16, 0), 1, 67, 361, 150.0, False, 0.0),  # high_counter
]
KEPT_HP = 3000


def rc_button(c):
    """Whose RC its own menu offers now: that enemy, 0 = no button (F1589)."""
    m = read_u(c, head(c) + 0xDD0, 8)
    return bench.decode(c, read_u(c, m + 0xB28)) if m and read_u(c, m + 0xB20, 8) and read_u(c, m + 0xB42, 2) else 0


def nearest(c, model, at):
    foes = [(math.dist(p, at), x) for x, n in bench.actors(c) if n.startswith(model) for p in [t.actor_pos(c, x)]]
    return min(foes)[1] if foes else 0


def killed_held(copies, a, out):
    """N7. An enemy (--pick) holds one player, in its grab or in the RC used on it, and the other player (--by) lands the hit that kills it.
    Its HP is kept full until the hold and set to 1 then, so that hit is a real one. PASS = 2 s after the enemy is gone in both games at
    most, the held player is let go, on the ground, with no RC button of that enemy left, and can walk and attack; the enemy is gone in both
    games within 15 s of its death. A round where it died before or after the hold, or by another's hit, isn't counted: four of them are a set-up fault.
    --case broken: the held player's control is held off by hand once the enemy is gone. A FAIL as meant: 'walks 0, attacks False'."""
    host, friend = copies
    e = HOLDERS[a.pick]
    killer, held = (host, friend) if a.by == "A" else (friend, host)
    load_both(copies, e.slot, bench.save_rooms()[e.slot])
    title(copies, f"killed_held: {e.name} holds the {NAME[held.name]}, the {NAME[a.by]} kills it")
    for c in copies:  # no Donald and Goofy in that world (F10): they'd make the kill
        i11.put(c, 0x3534 + 4 * e.room[0] + 1, bytes([0x12, 0x12]))
    bench.debug("A", 12, *e.room, e.door, 0, *e.programs, 0, fmt="<IiBBBBHHHH")
    bench.wait("both in the room", lambda: all(c.room() == e.room and c.game.sora() for c in copies), 90, copies)
    time.sleep(6)
    home = {c.name: t.actor_pos(c, head(c)) for c in copies}
    off = (home[killer.name][0] + e.away, *home[killer.name][1:])
    foe, state, stop = {"A": 0, "B": 0}, {"keep": False, "press": False}, threading.Event()
    foes = lambda c: [x for x, n in bench.actors(c) if n.startswith(e.model)]
    in_hold = lambda: bool(read_u(held, head(held) + 0x18C) >> 14 & 1)  # in a grab's or an RC's motion (F1674: also a Limit's)

    def keep():
        while not stop.is_set():
            try:
                for x in foes(host) if state["keep"] else []:
                    write_mem(host, read_u(host, x + 0x5C0, 8), struct.pack("<ii", KEPT_HP, KEPT_HP))
            except (OSError, bench.Failed):  # gone between two reads
                pass
            time.sleep(0.05)

    def press():
        slot = lambda b: ["hold", b, "35", "wait", "35"]
        keys = (["tap", "r1"] + slot("cross+triangle") + slot("triangle") * 3) if e.hits else bench.MASH_TRIANGLE
        while not stop.is_set():
            if state["press"]:
                held.game.pad.run(keys)
            else:
                time.sleep(0.02)

    def look():  # held, the enemy's HP, the enemy still there for the Host, for the Client, its last attacker
        here = [foe[c.name] in foes(c) for c in copies]
        return in_hold(), (t.actor_hp(host, foe["A"]) or 0) if here[0] else 0, *here, attacker(host, foe["A"]) if here[0] else 0

    threads = [threading.Thread(target=f, daemon=True) for f in (keep, press)]
    for th in threads:
        th.start()
    try:
        for n in range(1, 5):
            state["keep"] = True
            if not all(foes(c) for c in copies):
                bench.debug("A", 15, *home["A"], fmt="<Iifff")
                time.sleep(0.5)
                if e.obj:
                    bench.debug("A", 19, e.obj | 1 << 16)
                try:
                    bench.wait("the enemy in both games", lambda: all(foes(c) for c in copies), 40, copies)
                except bench.Failed as err:
                    raise setup(str(err))
                time.sleep(2)
            m, put, side, offered, t0 = host.mark(), 0.0, 0, False, time.time()
            state["press"] = e.rc != 0
            line = f"the friend used command {e.rc} of our {e.model}" if held is friend else f"our own command {e.rc} on {e.model}"
            used = lambda: in_hold() and (not e.rc or find(host.since(m), line))
            while time.time() - t0 < 50 and not used():
                i11.alive_or_fail(copies)
                time.sleep(0.01)
                try:
                    x = nearest(held, e.model, t.actor_pos(held, head(held)))
                    if not x:
                        break
                    offered = offered or rc_button(held) in foes(held)
                    if time.time() - put < 2.5 or in_hold():
                        continue
                    put, side, p = time.time(), side + 1, t.actor_pos(held, x)
                except OSError:  # gone between two reads
                    continue
                bench.debug(killer.name, 15, *off, fmt="<Iifff")
                dx, dz = ((1, 0), (0, 1), (-1, 0), (0, -1))[side % 4]
                bench.debug(held.name, 15, p[0] + dx * e.beside, p[1], p[2] + dz * e.beside, fmt="<Iifff")
                if not e.rc:  # the tower's beam, by the test command bolt uses
                    time.sleep(0.5)
                    kh2cmd.query(bench.COPIES["A"]["debug"], f"act {(foes(host) or [0])[0]:x} atk_laser")
            state["press"] = False
            if not used():
                out.append(f"round {n}: not counted: the {NAME[held.name]} was never held in {time.time() - t0:.0f} s")
                continue
            at = t.actor_pos(held, head(held))
            foe.update({c.name: nearest(c, e.model, at) for c in copies})
            if not all(foe.values()):
                out.append(f"round {n}: not counted: held, but the enemy is gone already")
                continue
            rows, done = [], threading.Event()
            sampler(done, look, rows, 0.01)
            state["keep"] = False
            time.sleep(0.1)  # the keeper's last write is over
            write_mem(host, read_u(host, foe["A"] + 0x5C0, 8), struct.pack("<i", 1))
            p, t1 = t.actor_pos(killer, foe[killer.name]), time.time()
            bench.debug(killer.name, 15, p[0] + 60.0, p[1], p[2], fmt="<Iifff")
            while time.time() - t1 < 8 and not (rows and rows[-1][1][1] <= 0):
                killer.game.pad.run(["hold", "cross", "35", "wait", "35"])
                i11.alive_or_fail(copies)
                if not in_hold():
                    break
            time.sleep(0.3)
            died = next((i for i, (_, r) in enumerate(rows) if r[1] <= 0), None)
            if not died or not any(r[0] for _, r in rows[max(0, died - 5):died]):
                done.set()
                out.append(f"round {n}: not counted: held, but the enemy {'died after the hold' if died else 'did not die' if died is None else 'was dead already'}")
                time.sleep(2)
                continue
            by = hitter(host, rows[min(died + 2, len(rows) - 1)][1][4])  # a claim writes the attacker just after the HP
            if by != killer.name:
                done.set()
                out.append(f"round {n}: not counted: its last hit was {'the ' + NAME[by] + chr(39) + 's' if by else 'no player' + chr(39) + 's'}")
                time.sleep(2)
                continue
            gone = lambda: not any(rows[-1][1][2:4])
            wait = time.time() + 15
            while time.time() < wait and not gone():
                i11.alive_or_fail(copies)
                time.sleep(0.02)
            left = [NAME[c] for c, there in zip("AB", rows[-1][1][2:4]) if there]
            if BROKEN:
                hold_off(held, 15.0)
            time.sleep(FREE_MAX)
            done.set()
            bench.screenshot(held.hwnd, os.path.join(OUT, f"killed_held_{a.pick}_{held.name}.png"))
            dead_at = rows[died][0]
            gone_at = next((w for w, r in rows[died:] if not any(r[2:4])), None)
            loose = next((w for w, r in reversed(rows) if r[0]), dead_at)  # the last moment in the hold
            still, air, button = in_hold(), read_u(held, head(held) + 0x640 + 0x104), rc_button(held) == foe[held.name]
            out.append(f"round {n}: dead with the {NAME[held.name]} held; let go {loose - dead_at:.1f} s after its death, gone in both games "
                       + (f"{gone_at - dead_at:.1f} s after it" if gone_at else f"NOT in 15 s: still there for the {' and the '.join(left)}"))
            far, hit = walks(held), swings(held)
            good = {"gone in both": bool(gone_at), "let go in time": not still and bool(gone_at) and loose - gone_at <= FREE_MAX,
                    "on the ground": not air, "no RC button of it": not button, "walks": far > 60, "attacks": hit}
            out.append(f"   the {NAME[held.name]}: in the air {bool(air)}, its RC button still there {button}, walks {far}, attacks {hit}; "
                       f"WRONG: {[k for k, v in good.items() if not v] or 'nothing'}")
            if e.rc and not offered:
                out.append("SETUP FAILURE: its RC button never showed up in memory before the hold: that check tested nothing")
                return False
            return all(good.values()) and all(c.alive() and not c.crash for c in copies)
    finally:
        stop.set()
        for th in threads:
            th.join(3)
    raise setup(f"no round where the {NAME[a.by]}'s hit killed {e.name} while it held the {NAME[held.name]}")


def hold_off(c, seconds):
    """--case broken: that player's control stays off, as if the hold had never ended."""
    def run():
        end = time.time() + seconds
        while time.time() < end and c.alive():
            write_mem(c, c.game.base + WORD, struct.pack("<I", 3))
            time.sleep(0.01)
    threading.Thread(target=run, daemon=True).start()


t.SCENARIOS.update({f.__name__: f for f in (boss_beaten, killed_held)})

if __name__ == "__main__":
    sys.exit(t.main())
