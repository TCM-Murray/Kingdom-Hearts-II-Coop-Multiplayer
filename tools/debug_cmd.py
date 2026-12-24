"""Test command for a copy started with KH2COOP_DEBUG=1 (accepted from this PC only).

Usage: py tools/debug_cmd.py <copy's listen port, e.g. 27701> damage <who: 0 Sora, 1 companion 1, 2 companion 2, 3 the other player's Sora copy, 5 our stand-in Mickey (the other player's Mickey is out)> <amount>
       py tools/debug_cmd.py <port> motion <who> <motion id>
       py tools/debug_cmd.py <port> crown <who> <value hex, e.g. 9C; FFFF = the game's own pick from the Proofs>
         (crown also takes who 4 = every Sora actor of the running cutscene)
       py tools/debug_cmd.py <port> link <choice: 1 wait, 2 leave to the title screen, 3 play on with Donald and Goofy;
         the friend's 'different save' screen (story_sync.cpp): 5 Continue Playing, 6 Load>
         (the choice while the other game is gone, TODO 6.1; the on-screen menu comes later)
         (4 = test only: back to the title screen now, also while connected; the same safe path as 2)
       py tools/debug_cmd.py <port> double
         (asks the game for a reload of our room twice in one frame: the second one must be dropped, TODO 6.10)
       py tools/debug_cmd.py <port> warp <world hex> <room hex> [door hex] [map btl evt]
         (load that room once the game is safe; programs default to the save's (65535); use it on the host,
         the friend follows; TODO 2.2)
       py tools/debug_cmd.py <port> warp <room file or name, e.g. hb13 | merlin | "the underdrome">
         (the same with the save's programs, the room picked from build/catalog/rooms.json (TODO 2.3,
         `dotnet run --project tools/catalog` makes it); several matches are listed, not warped to;
         `findroom <same>` only prints the match, nothing is sent)
       py tools/debug_cmd.py <port> gym [betwixt | arena | void | ledge]
         (warp to a test room with programs 0/0/0, no enemies (VERIFIED_OFFSETS 4): betwixt = Betwixt and Between
         02/28, the default, full party; arena = the small Underdrome 06/0D, Goofy and Auron (no edge: the floor goes on);
         void = 02/00, Sora and the copy only; ledge = 04/0E, full party; host side)
       py tools/debug_cmd.py <port> spawn <object id hex, e.g. 13E = Dusk> [count 1-8]
         (loads the object's files like a spawn group, then makes it 300 in front of our Sora; on the host, the friend's
         game makes its copies through world sync; TODO 2.5)
       py tools/debug_cmd.py <port> battle <on | off>
         (holds the game's forced battle state, so Limits work with no enemies; off hands it back to the game; a room
         change ends it; each game its own, send it to both; benches only, VERIFIED_OFFSETS L132)
       py tools/debug_cmd.py <port> chest <chest bit>
         (the friend's game opens that chest through the game's own chest take: its item, its bit, and the host
         told (story_sync.cpp); the chest bits are VERIFIED_OFFSETS `save+0x23AC`; friend side)
       py tools/debug_cmd.py <port> openchest <chest bit>
         (either game: 'Open' on our chest object of that chest in this room, as a press: the opening, the item
         window and the other game told; story_sync.cpp)
       py tools/debug_cmd.py <port> teleport <x> <y> <z>
         (our Sora to that spot in this room; y grows downward, so a little above the ground is y - 30)
       py tools/debug_cmd.py <port> bosshp <hp>
         (every boss in the room (model B_...) gets that HP; host side)
       py tools/debug_cmd.py <port> cast <slot 0-5>
         (our Sora casts the spell in that spell slot, without the menu or MP; the log lists the slots)
       py tools/debug_cmd.py <port> knock <reaction> [push]
         (a hit with that reaction on our Sora, 1 damage, pushed back by that much (12 by default): the knock-back a
         debug damage doesn't give; TODO 1.263)
       py tools/debug_cmd.py <port> formlook <form or object id>
         (research, TODO 1.24: the Sora copy takes that Drive Form's model, texture and motions; 0 = back;
         above 10 an object id, e.g. 0x5A5A, the Roxas branch's look row)
       py tools/debug_cmd.py <port> lowhp <hp>
         (with god mode, hits leave our Sora at that HP instead of full, so the companions see it low;
         a 9999 hit still downs it; 0 = off; TODO 1.58 heal bench)
       py tools/debug_cmd.py <port> negfiles <form>
         (the review's 5.2.6: that form's look asked into a negative group of ours once the room's files are placed,
         within the budget; 'neg files:' log lines)
       py tools/debug_cmd.py <port> limitgap
         (the Limits' files out of the Drive area, so the game's own Limit preload lays the heap out with no load wait
         on the next frame: proof it runs (it needs a usable Limit); refused in a form, a Limit, a read or while the
         copy wears a form look; 'limit gap:' log lines)
       py tools/debug_cmd.py <port> deadowner
         (the attack guard of TODO 1.132: handle 0 and a free slot's handle skipped, a live one not, a dead one
         through the hook skipped; the result is the 'dead owner test:' log line)
       py tools/debug_cmd.py <port> endedloop
         (TODO 5.2d's guard: 0/44 and 0/85 on an effect whose part is gone, or on no record, not run (0/85: only
         the kill's stop), a playing one run; then a Potion's sparkle on our Sora through the hooked calls: run while it plays,
         skipped once stopped; the 'ended loop test:' line)
       py tools/debug_cmd.py <port> saferead
         (the safe read's proof, docs/CRASH_RISK_REVIEW.md section 4: 100 faulting reads landed as false, our own
         guard page and another thread's stack guard page put back; the result is the 'saferead test:' log lines)
God mode is a launch setting, not a command: KH2COOP_GOD=1 (hits on the party cost no HP).
The damage goes through the mod's HP hook like an enemy hit, so KOs, deaths, forwarding and the downed rule happen as in play.
"""
import socket
import struct
import sys

port, cmd = int(sys.argv[1]), sys.argv[2]
if cmd == "link":
    choice = int(sys.argv[3])
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 10, choice), ("127.0.0.1", port))
    print(f"sent: link choice {choice}")
    sys.exit(0)
GYMS = {"betwixt": (0x02, 0x28), "arena": (0x06, 0x0D), "void": (0x02, 0x00), "ledge": (0x04, 0x0E)}


def is_hex_pair(args):
    try:
        return len(args) == 2 and all(int(a, 16) >= 0 for a in args)
    except ValueError:
        return False


def find_room(text):
    """(world, room) of the one room whose file code is text, or whose English name contains it."""
    import json
    import pathlib
    path = pathlib.Path(__file__).resolve().parent.parent / "build" / "catalog" / "rooms.json"
    if not path.exists():
        sys.exit(f"no {path}: run  dotnet run --project tools/catalog  first")
    norm = lambda s: (s or "").lower().replace("´", "'")  # the game's text writes Merlin´s with an acute accent
    rooms = [r for r in json.loads(path.read_text(encoding="utf-8")) if r["has_file"]]
    for r in rooms:
        r["name"] = (r["name"] or "").replace("´", "'")
    hits = [r for r in rooms if r["code"] == norm(text)] or [r for r in rooms if norm(text) in norm(r["name"])]
    if len(hits) != 1:
        for r in hits:
            print(f"  {r['code']}  {r['world']:02X} {r['room']:02X}  {r['name']}")
        sys.exit(f"{len(hits)} rooms match '{text}': give the file code (e.g. {hits[0]['code'] if hits else 'hb13'})")
    print(f"room {hits[0]['code']}: {hits[0]['name']}")
    return hits[0]["world"], hits[0]["room"]
if cmd == "findroom":  # warp's lookup alone, nothing sent: py tools/debug_cmd.py 0 findroom underdrome
    world, room = find_room(" ".join(sys.argv[3:]))
    print(f"warp {world:02X} {room:02X}")
    sys.exit(0)
if cmd in ("warp", "gym"):
    if cmd == "gym":
        world, room = GYMS[sys.argv[3] if len(sys.argv) > 3 else "betwixt"]
        door, progs = 0, [0] * 3
    elif not is_hex_pair(sys.argv[3:5]):
        world, room = find_room(" ".join(sys.argv[3:]))
        door, progs = 0, [0xFFFF] * 3
    else:
        world, room = int(sys.argv[3], 16), int(sys.argv[4], 16)
        door = int(sys.argv[5], 16) if len(sys.argv) > 5 else 0
        progs = [int(v) for v in sys.argv[6:9]] if len(sys.argv) > 8 else [0xFFFF] * 3
    pkt = struct.pack("<IiBBBBHHHH", 0x4432484B, 12, world, room, door, 0, *progs, 0)
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(pkt, ("127.0.0.1", port))
    print(f"sent: warp to world 0x{world:02X} room 0x{room:02X} door 0x{door:02X} programs {progs}")
    sys.exit(0)
if cmd == "spawn":
    obj, count = int(sys.argv[3], 16), int(sys.argv[4]) if len(sys.argv) > 4 else 1
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 19, obj | count << 16),
                                                            ("127.0.0.1", port))
    print(f"sent: spawn object {obj:#x} x{count}")
    sys.exit(0)
if cmd == "summon":  # summon <object id hex>: build that summon by the copy (KH2COOP_SUMMON_SYNC=1); 0 removes it
    obj = int(sys.argv[3], 16)
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 27, obj), ("127.0.0.1", port))
    print(f"sent: summon {obj:#x}")
    sys.exit(0)
if cmd == "battle":
    on = sys.argv[3] == "on"
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 20, int(on)),
                                                            ("127.0.0.1", port))
    print(f"sent: battle {'on' if on else 'off'}")
    sys.exit(0)
if cmd == "chest":
    bit = int(sys.argv[3])
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 21, bit),
                                                            ("127.0.0.1", port))
    print(f"sent: open chest {bit}")
    sys.exit(0)
if cmd == "openchest":
    bit = int(sys.argv[3])
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 22, bit),
                                                            ("127.0.0.1", port))
    print(f"sent: 'Open' on our chest object of chest {bit}")
    sys.exit(0)
if cmd == "teleport":
    x, y, z = (float(v) for v in sys.argv[3:6])
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iifff", 0x4432484B, 15, x, y, z),
                                                            ("127.0.0.1", port))
    print(f"sent: teleport to ({x}, {y}, {z})")
    sys.exit(0)
if cmd == "bosshp":
    hp = int(sys.argv[3])
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 13, hp), ("127.0.0.1", port))
    print(f"sent: boss HP {hp}")
    sys.exit(0)
if cmd == "cast":
    slot = int(sys.argv[3])
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 14, slot), ("127.0.0.1", port))
    print(f"sent: cast slot {slot}")
    sys.exit(0)
if cmd == "lowhp":
    hp = int(sys.argv[3])
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 16, hp), ("127.0.0.1", port))
    print(f"sent: low-HP hold {hp}")
    sys.exit(0)
if cmd == "knock":
    amount = int(sys.argv[3]) | (int(sys.argv[4]) << 8 if len(sys.argv) > 4 else 0)
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 35, amount), ("127.0.0.1", port))
    print(f"sent: knock {amount & 0xFF}, push {amount >> 8 or 12}")
    sys.exit(0)
if cmd == "formlook":
    form = int(sys.argv[3], 0)
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 18, form), ("127.0.0.1", port))
    print(f"sent: form look {form} on the copy")
    sys.exit(0)
if cmd == "negfiles":
    form = int(sys.argv[3])
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 24, form), ("127.0.0.1", port))
    print(f"sent: negfiles {form}")
    sys.exit(0)
if cmd == "limitgap":
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 25, 0), ("127.0.0.1", port))
    print("sent: limitgap")
    sys.exit(0)
if cmd == "deadowner":
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 26, 0), ("127.0.0.1", port))
    print("sent: dead owner test")
    sys.exit(0)
if cmd == "endedloop":
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 28, 0), ("127.0.0.1", port))
    print("sent: ended loop test")
    sys.exit(0)
if cmd == "saferead":
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 23, 0), ("127.0.0.1", port))
    print("sent: saferead test")
    sys.exit(0)
if cmd == "double":
    socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, 11, 0), ("127.0.0.1", port))
    print("sent: two room requests in one frame")
    sys.exit(0)
who = int(sys.argv[3])
assert cmd in ("damage", "motion", "crown")
amount = int(sys.argv[4], 16) if cmd == "crown" else int(sys.argv[4])
# the DLL reads a negative amount as a motion id, bit 30 as a crown value
value = amount if cmd == "damage" else -(amount + 1) if cmd == "motion" else 0x40000000 | amount
socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(struct.pack("<Iii", 0x4432484B, who, value), ("127.0.0.1", port))
print(f"sent: {cmd} {amount} to {who}")
