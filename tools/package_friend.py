"""Build the mod package, the same one for both players (your pick 2026-12-23: a release, named by its version).

Usage: py tools/package_friend.py <host ip> [host port=27701]   (Radmin VPN / IP)
       py tools/package_friend.py steam [<host SteamID64>]      (Steam: Join Game, or that account directly)
Optional, to fill in the other connection too (then switching is one word, PEER=steam/local):
       --steam-id <host SteamID64>   --local-ip <host ip>[:port]

"steam" with nothing else is the release, zipped too: no address, Steam ID, join code or save in it (private_in checks).

Creates dist/KH2-Coop/ and dist/KH2-Coop.zip, which Mods Manager's green + installs as it is ("Select and install Mod
Archive"): mod.yml is at its top, and the mod is named after the file, so the name never changes (the version: kModVersion in
src/dll/common.hpp, raised for each package). A copy stays in dist/versions/<version>-<build>/. In it:
  mod.yml ...      the OpenKH mod (mod.yml + kh2coop.dll + cmd_other_sora.yml, a 03system.bin patch Mods Manager's
                   Build applies + cutscene_moves.txt + Send logs.bat, which zips that PC's newest logs onto its
                   Desktop), same build as this PC. Nothing from the game: the game's first start makes Roxas, the
                   motion sets and the pictures on the player's PC (prepare/, tools/make_roxas/Prepare.cs)
  kh2coop.ini      settings for either player's game (how to connect, which features are on), which Build puts next to
                   the DLL: who hosts is picked in game (TODO 7.6), so one package serves both;
                   personal settings are in kh2coop_player.ini, which the DLL writes itself
  INSTALL.txt      the players' guide: install, play, known limits (TODO 7.5)
  licenses/        the mod's license (GPL-3.0-or-later), MinHook's (BSD-2-Clause, it's inside the DLL) and those of
                   the libraries in prepare/
Both PCs must run the same kh2coop.dll: run deploy.py and this script after every change,
then install the zip again.
"""
import hashlib
import ipaddress
import pathlib
import re
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DLL = ROOT / "build" / "Release" / "kh2coop.dll"
VERSION = re.search(r'kModVersion\[\] = "([^"]+)"', (ROOT / "src/dll/common.hpp").read_text(encoding="utf-8"))[1]
NAME = "KH2-Coop"  # the zip, and so the mod's folder in OpenKH; no space: GitHub turns those into dots
TOOL = ROOT / "tools/make_roxas/bin/Release/net8.0"  # makes the files that hold something of the game (Prepare.cs)
MINHOOK_LICENSE = ROOT / "build" / "_deps" / "minhook-src" / "LICENSE.txt"


def stale():
    """Why build/Release's DLL may not be this source's, else None: deploy.py notes the one it built and when."""
    note = ROOT / "build" / "deployed.txt"
    if not note.exists() or note.read_text(encoding="utf-8") != hashlib.sha256(DLL.read_bytes()).hexdigest():
        return "the DLL in build/Release isn't the one deploy.py built last"
    newer = [p.name for p in [ROOT / "CMakeLists.txt", *(ROOT / "src/dll").iterdir()] if p.stat().st_mtime > note.stat().st_mtime]
    if newer:
        return "changed since: " + ", ".join(newer)
    return None if VERSION.encode() + b"\0" in DLL.read_bytes() else f"version {VERSION} isn't in the DLL"


INI = """; KH2 Coop settings, the same file for both players (only LOCAL_IP differs, see below). It comes with the
; mod, in <OpenKH folder>\\mods\\kh2\\KH2-Coop: after a change there, click Build in Mods Manager.
; This file holds the connection and the co-op features that must be the same on
; both PCs; every update replaces it. Your own settings (how long you stay down,
; Steam achievements) are in kh2coop_player.ini next to the game's exe: the mod writes
; it on the first start and updates never touch it.
[kh2coop]
{connection}; the host's Sora appears as a real Sora copy
PUPPET=1
PUPPET_COLLIDE=1
CLONE_TARGET=1
; enemies may target the host's copy; its hits come off the host's own HP
COPY_AGGRO=1
FORWARD_HITS=1
; show the other player ~50 ms late, blended smoothly (0 = snap)
INTERP_MS=50
; host-owned world: Goofy and enemies copy the host's, your hits on enemies count in the host's game
WORLD_SYNC=1
; the in-combat "PAUSE" is shared with the host (the full menu stays yours)
PAUSE_SYNC=1
; shared spawning (needs WORLD_SYNC): whoever walks into an encounter, it appears in both games
SPAWN_SYNC=1
; a lethal hit while the other player is in the room = down instead of dead; both down = Game Over
; (how long you stay down: DOWN_SECONDS in kh2coop_player.ini)
DOWNED=1
; enemies far from the host but near you treat you as the player, so they stay and fight you
; instead of vanishing and coming back (must match the host)
AI_NEAREST_PLAYER=1
; enemies the host runs can't grab you with their own script in your game (the host's grabs still show);
; 0 = off, only for a test
SCRIPT_GRAB_GUARD=1
; both games leave a room's loading screen together (the host waits for you, at most LOAD_BARRIER_MS)
LOAD_BARRIER=1
LOAD_BARRIER_MS=5000
; test: the other player's Limit effects, its motion triggers, its script's and their moves (must match the host;
; LIMIT_FX_MOVES=0 if Duck Flare's rockets stutter)
LIMIT_FX_TRIGGERS=1
LIMIT_FX_SCRIPT=1
LIMIT_FX_MOVES=1
; test: the other player's Drive Form effects: from the form's own file, the Revert burst and the form's appear
; effects, attacks started again, Wisdom's shots (must match the host)
FORM_LOOK_FX=1
FORM_LOOK_BURSTS=1
PUPPET_RESTART=1
FORM_FX_SHOTS=1
; test: the other player's summon shows in your game too, follows theirs and leaves with it (must match the host)
SUMMON_SYNC=1
; 1 (on since 2026-11-20) = a room's enemy limit (its Capacity) counts for each spawn point by itself, so a second
; group no longer waits for the first one's enemies to die; 0 = the game's own limit (must match the host)
NO_ENEMY_LIMIT=1
; test: the other player's ship in Gummi missions (must match the host)
GUMMI_SHIP_TEST=1
; test: Agrabah's carpet missions (free roam and the rails): the other player is a real Sora copy on their own
; carpet; the Light Cycle and the sidecar keep the stand-in (must match the host)
DIRECT_COPY=1
; The test logs (PARITY, FX_LOG, TRAP_LOG, ENEMY_TRACE, CLAIM_LOG, GRAB_TRACE, HEAL_TRACE, STAR_LOG, AGGRO_LOG) are
; no longer set here: they follow DEV_LOGS in kh2coop_player.ini (1 = on, the default; 0 = play mode, small logs).
"""

INSTALL = """KH2 Coop {version}: online co-op for two players (build {build})
=====================================================================

An Alpha: Kingdom Hearts II Final Mix's story for two players, each on their own
PC. The Host plays Sora, the Client plays Roxas, and each sees the other in the party
beside Donald and Goofy. Both players use these same files.
An Alpha is a test version: expect bugs, save often, and see "Known limits" below.

You need (both PCs)
- KINGDOM HEARTS HD 1.5+2.5 ReMIX on Steam, up to date (not the Epic version).
- OpenKH Mods Manager, set up for KH2: the game's files extracted in its setup wizard, with
  "Skip Extracting Remastered Files" NOT ticked, and Panacea installed.
- Free space on the drive OpenKH is on: about 45 GB if KH2's files aren't extracted yet, 2 GB
  if they are. The mod itself keeps about 250 MB.
- The same KH2 mods as the other player, if they change rooms, scripts or enemies.
  Texture and voice mods may differ.
- Each other on your Steam friends list, or a shared Radmin VPN or local network.

Install, or update from an older version (both PCs)
1. Close the game. Don't unpack the zip, and keep its name, KH2-Coop.zip: if your browser
   called it "KH2-Coop (1).zip", rename it, or you get the mod twice.
2. In Mods Manager, with Kingdom Hearts II chosen: click the green +, then "Select and install
   Mod Archive or Lua Script", and pick KH2-Coop.zip. For an update it asks whether to
   overwrite: Yes.
3. Tick "KH2 Coop", leave it at the TOP of the list, then click Build Only in the Mod
   Loader menu (just "Build" in the rest of this file). A PC that skips the
   Build keeps running the old version, or no mod at all, and the two games don't see each
   other.
There is nothing else to copy: the settings, kh2coop.ini, are in the mod.
{where}
Both PCs need the same version.

The first start
This download holds none of the game's files. The first time you start KH2 after installing
or updating, it makes them from your own copy: Roxas, the co-op labels and two motions. The
game's own INFORMATION box shows how far it is, before the opening logos, for about 20
seconds, longer on a slower PC. Then the game goes on by itself, and the next starts skip it
until you update the mod or change texture mods. If something is missing, the box says what
to do, and the confirm button closes the game.

Play
Always start KH2 from Steam (Play) or Mods Manager (Mod Loader > Run Only), never by opening
"KINGDOM HEARTS II FINAL MIX.exe" directly: the game closes right away.
1. The Host first: NEW GAME with Play Style Co-op the first time, LOAD (CO-OP) from then on,
   without joining anyone. Their game leads: rooms, enemies and the story follow their save.
2. The Client, over Steam: once the Host is in their game, start KH2. Still on the title
   screen, open the Steam overlay (Shift+Tab), click Join Game on the Host in the friends
   list (or accept their Invite to Game), then LOAD (CO-OP) or a Co-op NEW GAME.
   Over Radmin VPN or a local network: see the next part, then LOAD (CO-OP) directly.
Each player keeps their own level, items, Keyblades and abilities. A Client's save that is
behind the Host's story catches up by itself.
The roles hold until the game is closed. To swap, both close the game. Without
Steam, also swap LOCAL_IP: empty on the new Host's PC, the new Host's address on the other,
and Build on both.
F3 shows the connection, your version and build number, and what is missing.

Playing over Radmin VPN or a local network instead of Steam
Open kh2coop.ini in <OpenKH folder>\\mods\\kh2\\KH2-Coop with Notepad, on both PCs: PEER=local,
and the same JOIN_CODE (6 characters or more, capitals count; agree on it in private). Only on
the Client's PC: LOCAL_IP = the Host's address. Save it and click Build in Mods Manager. If
Windows Firewall asks, click Allow with both Private and Public ticked. An update replaces
kh2coop.ini, so note these down.

Your saves
- LOAD (CO-OP) and a Co-op NEW GAME use the co-op save file, with the mod on. It is
  KHIIFM_WW.png in your Documents: "My Games\\KINGDOM HEARTS HD 1.5+2.5 ReMIX\\KH2 Coop".
  Its list starts empty: your normal saves aren't in it. Copy it somewhere now and then:
  that is your backup. It only works with your own Steam account. KHIIFM_WW.bak beside it holds
  your saves as they were before the last time you played: if KHIIFM_WW.png is ever damaged,
  move it away and give the .bak its name.
- LOAD and a Single Player NEW GAME are plain KH2 with your normal Steam saves, the mod off.
  Co-op never writes to those.

Known limits
- Two players, no more. Steam version of the game only.
- Mods that change Sora's or the Keyblade's own moves don't work together with it: KH2 Coop
  puts its own there, wherever it is in the list.
- Atlantica: each player sings their own song, and the Host's result counts for both.
- In Gummi missions at 120 FPS, a weapon's glow can float behind your ship. The game does this
  by itself; 60 FPS in its settings fixes it.
- Both players can't be in the same Drive Form; at the same time only Valor with Wisdom,
  or Limit Form with any other.
- Some special parts of a few bosses (mostly the Data Organization) work for the Host
  only, or look different for the Client.
- If the camera ever stops following you, walk away or change rooms: that frees it.
- If one game closes, the other waits on "Connection lost": when that player loads
  LOAD (CO-OP) again, co-op goes on (in a boss fight, a Client who comes back waits outside
  until the next try or the fight's end). Over Steam, a Client who restarted the game must use
  Join Game again first, on the title screen. Or pick Continue Alone.

New in this version
- It doesn't link with 0.1.1: both players need this one, with the build number at the top of
  this file (F3 shows it in the game), and both click Build.
What's new:
- Each player has their own Reflect, and standing inside the other's protects you too. Before, one
  Reflect protected both, however far apart, and a second one ended the first.
- Xaldin: both players can Jump at the same time, each with their own Jumps.
- Final ship fight: the Client has its own bike, and its shots do damage (not yet seen on the
  dragon).
- The Client gets the story's items, Drive Forms, magic, bonuses and party members it missed (in
  a menu or on an older save) in the next quiet room.
- A Client who arrives (or comes back) in the middle of a boss fight waits outside until the next
  try or the fight's end. Before, it could stand in the fight unable to move.
Crashes and freezes that are gone:
- Two large chests opened at the same moment, one by each player.
- A die or card (Gambler, Luxord) that turns back into a player in a Drive Form.
- Closing a menu that was open while the other player used a Drive Form and changed back or left
  the room.
- A cutscene that starts while the other player has a summon out.
- The Client talking to somebody who has already left in the Host's game.
- The Client standing frozen after Sephiroth's opening attack, until something hit it.
- Magnet on something that has no HP, like Sephiroth's spheres.
Story:
- The Client no longer misses what the next room gives when the Host skips a scene, and can enter
  the rooms the Host's story has opened.
- Nobody can run or jump past a cutscene's spot while the screen goes black, and Agrabah's carpet
  flights end only when both players have reached the end.
- Doors, fights and cups that end a Drive Form or refill HP do so for the Client too (it can still
  miss the refill after a cutscene nobody skips). A Client who drops into the Postern's hole
  before the Host comes back up.
- A map from the other player's chest shows at once. With a randomizer, an ability in a chest is
  learned by both players.
Fights:
- Xaldin: the Client's Jump button no longer disappears, Jumps chain, and after the last one the
  Client can attack at once.
- Sephiroth: a Dodge Roll saves the Client from his opening attack, his Meteor turns to the player
  still up, and his pillars no longer flash in the middle of the arena. The Client no longer locks
  on to something below the ground after he teleports.
- Solo Trinity works to its end, and with no companions in the party. Strike
  Raid's Keyblade points the right way. The player who casts Cure glows on both screens.
- Fights that count hits (the first Dusks, Hades, the undead pirates) count both players' hits.
- The Client no longer staggers without losing HP, and the Client's blocks show their spark in
  both games and push the Client back.
- Rooms, fights and rides start at about the same time for both, also on a slow connection. A
  Gummi mission can still start later for the Client, and then some enemies the Host destroys
  stay on the Client's screen.
- Oogie Boogie and Armored Xemnas can no longer start below the floor on the Client's screen.
- Absent Silhouettes: the Client can examine the portal alone; Marluxia's number shows over both
  players; Zexion's book is only on the trapped player's menu.
- The Client's Rising Sun follow-up works when the first strike defeats the knight.
- Enemies stand still for the Client too during the Host's Limits, Trinity no longer covers the
  other player's screen, and Jack Sparrow's Limit shows on it (Riku's should too: not tried yet).
- Light Cycle: enemies rarely jump back on a slow connection, and getting up at the wall doesn't
  put you down again.
- The victory camera (not after a boss) first shows the same fighter in both games; the
  Client's lock-on is right against Barbossa and Genie Jafar; smaller fixes for Return Fire,
  Pete and bosses who grab.
Other:
- World Map: after a world both ships arrive side by side, and the other ship's Dash shows its
  light.
- Gummi missions: large enemies no longer disappear for the Client, and it sees all of the
  Host's lasers.
- When both games are the Host, or a co-op save can't be used, the screen says so.
- The crash log is written in full even if the graphics driver no longer answers.

Your own settings (kh2coop_player.ini)
It sits next to "KINGDOM HEARTS II FINAL MIX.exe" (Steam > KH 1.5+2.5 > right click > Manage >
Browse local files); the mod writes it on the first start and updates never replace it. Open it
with Notepad; the other player's may differ. Delete it for the defaults.
  DOWN_SECONDS=30   seconds you stay down before getting up by yourself
  ACHIEVEMENTS=0    Steam achievements during co-op: 0 = blocked, 1 = allowed
  DEV_LOGS=1        detailed logs, needed to look into a bug: 1 = on, 0 = off (small logs)
  REVENGE_MULT=1    how much each of your hits pushes a boss to break out of a combo:
                    1 = the game's own, 1.2 = 1.2 times that, 0 = not at all
A line that isn't in your file yet can be added.

When something goes wrong
- The other player never appears: press F3 on both PCs, it names the reason. Most often: one
  PC has another version or skipped the Build.
- LOAD (CO-OP) says the co-op save can't be used: it is damaged or from another Steam account.
  Put the backup it names in its place, or move the file away to start with an empty list.
- For anything else, note the time on your PC's clock and what you saw. After playing,
  double-click "Send logs.bat" in <OpenKH folder>\\mods\\kh2\\KH2-Coop: it zips the last 12
  hours' logs onto your Desktop as kh2coop-logs-<date>.zip. Both players' logs help. They
  hold both players' Steam names and IDs, your Windows user name and, without Steam, IP
  addresses: send them privately, don't post them. Zip them before the next Build, which
  deletes the logs.

To turn the mod off
Untick it in Mods Manager and click Build. To free its 250 MB too, delete
<OpenKH folder>\\mod\\kh2coop_files after that Build.
KH2 Coop is free software (GPL-3.0-or-later); the licenses are in the "licenses" folder.
Its source code: https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer
"""


def check_steam_id(steam_id):
    if steam_id and not (steam_id.isdigit() and len(steam_id) == 17):
        raise SystemExit(f"not a SteamID64 (17 digits): {steam_id!r}")
    return steam_id


def check_port(text):
    if not (text.isdigit() and 1 <= int(text) <= 65535):
        raise SystemExit(f"not a port number (1-65535): {text!r}")
    return int(text)


def check_local_ip(value, port=None):
    # Just the address: a value copied from an old PEER line ("ip:port") would add a second port
    host, _, given_port = value.partition(":")
    try:
        ipaddress.IPv4Address(host)
    except ValueError:
        raise SystemExit(f"not an IPv4 address: {value!r}")
    port = port or (check_port(given_port) if given_port else 27701)
    return host if port == 27701 else f"{host}:{port}"  # the DLL adds :27701 itself


# An address that ends in .0 is no PC's, but a .NET library's version often looks like one.
PRIVATE = re.compile(rb"7656119\d{10}|(?<![\d.])(?!127\.0\.0\.1\b|0\.0\.0\.0\b)(?:\d{1,3}\.){3}(?!0(?![\d.]))\d{1,3}(?![\d.])|JOIN_CODE=[^\r\n]*[^\s]|"
                     + re.escape(pathlib.Path.home().name.encode()), re.I)


def private_in(folder):
    """Files that must not go out: a save, or one of ours holding a Steam ID, an address, a join code or this PC's user name."""
    return [str(f.relative_to(folder)) for f in sorted(folder.rglob("*")) if f.is_file() and (
        f.name.startswith("KHIIFM_WW") or f.suffix in (".ini", ".txt", ".yml", ".bat", ".dll") and PRIVATE.search(f.read_bytes()))]


def settings(mode="steam", steam_id="", local_ip=""):
    """kh2coop.ini's text; with nothing given the release's own, every connection field empty."""
    connection = ("; how to connect: PEER=steam (through Steam) or PEER=local (Radmin VPN or a local network), the\n"
                  "; same word on both PCs. Who hosts is picked in game: over Steam, whoever uses Join Game before\n"
                  "; loading is the Client and the other one the Host; over PEER=local, the PC with the Host's IP in\n"
                  "; LOCAL_IP is the Client. It holds until the game is restarted.\n"
                  f"PEER={mode}\n"
                  "; PEER=steam: the Host's SteamID64 = always the Client, of that Steam account. Leave it empty: wait\n"
                  "; for Join Game (Steam overlay, right-click the host, Join Game) or the host's Invite to Game.\n"
                  f"STEAM_ID={steam_id}\n"
                  "; PEER=local: the Host's IP (its Radmin VPN or local network address); EMPTY on the Host's PC\n"
                  f"LOCAL_IP={local_ip}\n"
                  "; PEER=local: a code you two agree on, the SAME on both PCs, 6 characters or more (a few words are\n"
                  "; fine). Without it nobody can join; it is never sent and never in the logs.\n"
                  "JOIN_CODE=\n")
    return INI.format(connection=connection)


def mod_files(ini=None):
    """{name in the mod's folder: the file it comes from}: mod.yml, every source it names, and Send logs.bat (TODO 6.5).
    kh2coop.ini is written to build/ first: `ini`, or the release's own.
    Nothing from the game is among them (your pick 2026-12-24): the tool in prepare/ makes those on each player's PC."""
    ours = ROOT / "openkh_mod"
    named = re.findall(r"source:\n +- name: (.+)\n(?! +method)", (ours / "mod.yml").read_text(encoding="utf-8"))
    made = ROOT / "build" / "kh2coop.ini"
    made.write_text(ini or settings(), encoding="utf-8")
    files = {n: DLL if n == DLL.name else made if n == made.name else TOOL / n[8:] if n.startswith("prepare/") else ours / n for n in named}
    return {"mod.yml": ours / "mod.yml", "Send logs.bat": ours / "Send logs.bat"} | files


def main():
    args, steam_id, local_ip = [], "", ""
    it = iter(sys.argv[1:])
    for a in it:
        if a == "--steam-id":
            steam_id = check_steam_id(next(it, ""))
        elif a == "--local-ip":
            local_ip = check_local_ip(next(it, ""))
        else:
            args.append(a)
    if not args:
        raise SystemExit(__doc__)
    if args[0].lower() == "steam":
        mode = "steam"
        if len(args) > 1:
            steam_id = check_steam_id(args[1])
        where = ("It connects through Steam" + (" to the host's Steam account." if steam_id else ": Join Game on the host.")
                 + " For Radmin VPN, see below.")
    else:
        mode = "local"
        local_ip = check_local_ip(args[0], check_port(args[1]) if len(args) > 1 else None)
        where = (f"It points at the host: {local_ip}. If the host's address changes, edit the LOCAL_IP line."
                 + " To use Steam instead, see the PEER line.")
    if not DLL.exists() or not MINHOOK_LICENSE.exists():
        raise SystemExit("build first: py tools/deploy.py")
    if why := stale():
        raise SystemExit(f"build first: py tools/deploy.py ({why})")
    out = ROOT / "dist" / NAME
    if out.exists():
        shutil.rmtree(out)
    for rel, src in mod_files(settings(mode, steam_id, local_ip)).items():
        (out / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, out / rel)
    (out / "licenses").mkdir()
    shutil.copy2(ROOT / "LICENSE", out / "licenses" / "KH2-Coop-LICENSE.txt")
    shutil.copy2(MINHOOK_LICENSE, out / "licenses" / "MinHook-LICENSE.txt")
    for f in (ROOT / "openkh_mod" / "licenses").iterdir():
        shutil.copy2(f, out / "licenses" / f.name)
    build = hashlib.sha256(DLL.read_bytes()).hexdigest()[:12]
    (out / "INSTALL.txt").write_text(INSTALL.format(where=where, build=build, version=VERSION), encoding="utf-8")
    print(f"{out}  (kh2coop.dll sha256 {build}...)")
    if not steam_id and not local_ip:
        if found := private_in(out):
            raise SystemExit(f"not zipped, private data in: {found}")
        made = shutil.make_archive(str(out), "zip", out)  # the folder's own files at the top: OpenKH wants mod.yml there
        kept = ROOT / "dist" / "versions" / f"{VERSION}-{build}"
        kept.mkdir(parents=True, exist_ok=True)
        shutil.copy2(made, kept)
        print(made, kept, sep="\n")


if __name__ == "__main__":
    main()
