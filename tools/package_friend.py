"""Build the mod package, the same one for both players (your pick 2026-12-23: a release, named by its version).

Usage: py tools/package_friend.py <host ip> [host port=27701]   (Radmin VPN / IP)
       py tools/package_friend.py steam [<host SteamID64>]      (Steam: Join Game, or that account directly)
Optional, to fill in the other connection too (then switching is one word, PEER=steam/local):
       --steam-id <host SteamID64>   --local-ip <host ip>[:port]

"steam" with nothing else is the release, zipped too: no address, Steam ID, join code or save in it (private_in checks).

Creates dist/kh2-coop-release-<version>/ (the version: kModVersion in src/dll/common.hpp, raised for each package) with:
  KH2 Coop/        the OpenKH mod (mod.yml + kh2coop.dll + cmd_other_sora.yml, a 03system.bin patch Mods Manager's
                   Build applies + cutscene_moves.txt + Send logs.bat, which zips that PC's newest logs onto its
                   Desktop), same build as this PC. Nothing from the game: "Prepare game files.bat" makes Roxas, the
                   motion sets and the pictures on the player's PC (prepare/, tools/make_roxas/Prepare.cs)
  kh2coop.ini      settings for either player's game (how to connect, which features are on): who hosts is picked
                   in game (TODO 7.6), so one package serves both;
                   personal settings are in kh2coop_player.ini, which the DLL writes itself
  INSTALL.txt      the players' guide: install, play, known limits (TODO 7.5)
  licenses/        the mod's license (GPL-3.0-or-later), MinHook's (BSD-2-Clause, it's inside the DLL) and those of
                   the libraries in prepare/
Both PCs must run the same kh2coop.dll: run deploy.py and this script after every change,
then copy the folder again.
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
NAME = f"kh2-coop-release-{VERSION}"
# The program that makes the files from the player's own game, and the libraries it uses (licenses in openkh_mod/licenses).
PREPARE = ("PrepareFiles.dll", "PrepareFiles.runtimeconfig.json", "OpenKh.Kh2.dll", "OpenKh.Common.dll", "OpenKh.Imaging.dll",
           "OpenKh.Ps2.dll", "Xe.BinaryMapper.dll", "YamlDotNet.dll", "SixLabors.ImageSharp.dll")
MINHOOK_LICENSE = ROOT / "build" / "_deps" / "minhook-src" / "LICENSE.txt"

INI = """; KH2 Coop settings, the same file for both players (only LOCAL_IP differs, see below). Put it next to
; "KINGDOM HEARTS II FINAL MIX.exe". Rename it (e.g. kh2coop.ini.off) to play
; normal single-player KH2 again.
; This file holds the connection and the co-op features that must be the same on
; both PCs; every update replaces it. Your own settings (how long you stay down,
; Steam achievements) are in kh2coop_player.ini in the same folder: the mod writes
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

The first Alpha: Kingdom Hearts II Final Mix's story for two players, each on their own
PC. The Host plays Sora, the Client plays Roxas, and each sees the other in the party
beside Donald and Goofy. Both players use these same files.
An Alpha is a test version: expect bugs, save often, and see "Known limits" below.

You need (both PCs)
- KINGDOM HEARTS HD 1.5+2.5 ReMIX on Steam, up to date (not the Epic version).
- OpenKH Mods Manager, set up for KH2: the game's files extracted in its setup wizard, with
  "Skip Extracting Remastered Files" NOT ticked, and Panacea installed.
- 2 GB free on the drive OpenKH is on (about 250 MB stay in use).
- The same KH2 mods as the other player, if they change rooms, scripts or enemies.
  Texture and voice mods may differ.
- Each other on your Steam friends list, or a shared Radmin VPN or local network.

Install, or update from an older version (both PCs)
1. Close the game. Delete the old "KH2 Coop" folder in <OpenKH folder>\\mods\\kh2\\, if
   there is one, and copy the new one there.
2. In that folder, double-click "Prepare game files.bat" and wait for "Done", about a minute.
   This download holds none of the game's files: Roxas, the co-op labels and two motions are
   made here, from your own copy of the game. If Windows asks first, click More info, then
   Run anyway. Do it again after each update, and after adding or removing texture mods.
3. In Mods Manager tick "KH2 Coop", move it to the TOP of the list, and click Build. A PC
   that skips the Build keeps running the old version, or no mod at all, and the two games
   don't see each other. A mod above it can hide LOAD (CO-OP) on the title screen.
   If the Build says the mod doesn't contain a file, step 2 wasn't done.
4. Copy kh2coop.ini next to "KINGDOM HEARTS II FINAL MIX.exe", over the old one (Steam >
   KH 1.5+2.5 > right click > Manage > Browse local files).
   {where}
Both PCs need the same version, and the kh2coop.ini that came with it.

Play
Always start KH2 from Steam (Play) or Mods Manager (Build & Run), never by opening
"KINGDOM HEARTS II FINAL MIX.exe" directly: the game closes right away.
1. The Host first: NEW GAME with Play Style Co-op the first time, LOAD (CO-OP) from then on,
   without joining anyone. Their game leads: rooms, enemies and the story follow their save.
2. The Client, over Steam: once the Host is in their game, start KH2. Still on the title
   screen, open the Steam overlay (Shift+Tab), click Join Game on the Host in the friends
   list (or accept their Invite to Game), then LOAD (CO-OP) or a Co-op NEW GAME.
   Over Radmin VPN or a local network: see the next part, then LOAD (CO-OP) directly.
Each player keeps their own level, items, Keyblades and abilities. A Client's save that is
behind the Host's story catches up by itself.
The roles hold until the game is closed. To swap, both close the game.
F3 shows the connection, both versions and what is missing.

Playing over Radmin VPN or a local network instead of Steam
Open kh2coop.ini with Notepad, on both PCs: PEER=local, and the same JOIN_CODE (6
characters or more, capitals count; agree on it in private). Only on the Client's PC:
LOCAL_IP = the Host's address. If Windows Firewall asks, click Allow with both Private and
Public ticked. An update replaces kh2coop.ini, so note these down.

Your saves
- LOAD (CO-OP) and a Co-op NEW GAME use the co-op save file, with the mod on. It is
  KHIIFM_WW.png in your Documents: "My Games\\KINGDOM HEARTS HD 1.5+2.5 ReMIX\\KH2 Coop".
  Its list starts empty: your normal saves aren't in it. Copy it somewhere now and then:
  that is your backup. It only works with your own Steam account.
- LOAD and a Single Player NEW GAME are plain KH2 with your normal Steam saves, the mod off.
  Co-op never writes to those.

Known limits
- Two players, no more. Steam version of the game only.
- Atlantica: each player sings their own song, and the Host's result counts for both.
- Gummi missions can be flown together, but they're rough: the other ship and some shots
  can look wrong.
- Both players can't be in the same Drive Form; at the same time only Valor with Wisdom,
  or Limit Form with any other.
- Some special parts of a few bosses (mostly the Data Organization) work for the Host
  only, or look different for the Client.
- If the camera ever stops following you, walk away or change rooms: that frees it.
- If one game closes, the other waits on "Connection lost": when that player loads
  LOAD (CO-OP) again, co-op goes on. Or pick Continue Alone.

New in this version
- The first Alpha. It doesn't link with the test versions before it: everyone needs
  this one, with the build number at the top of this file (F3 shows it in the game).
- The download holds none of the game's files any more: "Prepare game files.bat" makes them
  from your own copy (step 2 above).
- After a skipped scene the Client no longer goes back to the room before while the Host
  waits on a black screen.
- Roxas's hair, eyes and pendant no longer float in some cutscenes (this needs the Build).
- The gold crown on the Host's Sora is gone: with Roxas there, nobody needs it to tell the
  two apart. It comes back by itself where Roxas can't be shown, and the three Proofs still
  give Sora his own.
- About 50 fixes: among them Luxord's card games, Marluxia, Data Roxas, a knocked-out player
  who stayed stuck, chests that closed again, pausing or Retry in Atlantica's songs, and
  games that waited for each other for good after the connection dropped for a moment.

Your own settings (kh2coop_player.ini)
It sits next to kh2coop.ini; the mod writes it on the first start and updates never replace
it. Open it with Notepad; the other player's may differ. Delete it for the defaults.
  DOWN_SECONDS=30   seconds you stay down before getting up by yourself
  ACHIEVEMENTS=0    Steam achievements during co-op: 0 = blocked, 1 = allowed
  DEV_LOGS=1        detailed logs, needed to look into a bug: 1 = on, 0 = off (small logs)
  REVENGE_MULT=1    how much each of your hits pushes a boss to break out of a combo:
                    1 = the game's own, 1.2 = 1.2 times that, 0 = not at all
A line that isn't in your file yet can be added.

When something goes wrong
- The other player never appears: press F3 on both PCs, it names the reason. Most often: one
  PC has another version or skipped the Build, or kh2coop.ini isn't next to the game's exe.
- LOAD (CO-OP) does nothing: the co-op save file is damaged or from another Steam account.
  Put your backup in its place, or move it out of its folder to start with an empty list.
- For anything else, note the time on your PC's clock and what you saw. After playing,
  double-click "Send logs.bat" in <OpenKH folder>\\mods\\kh2\\KH2 Coop: it zips the last 12
  hours' logs onto your Desktop as kh2coop-logs-<date>.zip. Both players' logs help. They
  hold both players' Steam names and IDs: send them privately, don't post them.

To turn the mod off
Untick it in Mods Manager and click Build, or rename kh2coop.ini to kh2coop.ini.off.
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
    if not DLL.exists() or not MINHOOK_LICENSE.exists():
        raise SystemExit("build first: py tools/deploy.py")
    out = ROOT / "dist" / NAME
    if out.exists():
        shutil.rmtree(out)
    (out / "KH2 Coop").mkdir(parents=True)
    shutil.copy2(ROOT / "build" / "mod_assets" / "mod.yml", out / "KH2 Coop" / "mod.yml")  # with the label entries
    shutil.copy2(DLL, out / "KH2 Coop" / "kh2coop.dll")
    shutil.copy2(ROOT / "openkh_mod" / "cmd_other_sora.yml", out / "KH2 Coop" / "cmd_other_sora.yml")  # TODO 3.17
    shutil.copy2(ROOT / "openkh_mod" / "cutscene_moves.txt", out / "KH2 Coop" / "cutscene_moves.txt")  # TODO 5.42
    shutil.copy2(ROOT / "openkh_mod" / "Send logs.bat", out / "KH2 Coop" / "Send logs.bat")  # TODO 6.5
    # Nothing from the game is in the package (your pick 2026-12-24): "Prepare game files.bat" makes those files on each
    # player's PC from their own copy, with this program, and mod.yml names them, so a Build without them stops.
    if "roxas_objentry.yml" not in (out / "KH2 Coop" / "mod.yml").read_text(encoding="utf-8"):
        raise SystemExit("mod.yml is without Roxas: dotnet run --project tools/make_roxas, then py tools/deploy.py")
    shutil.copy2(ROOT / "openkh_mod" / "Prepare game files.bat", out / "KH2 Coop" / "Prepare game files.bat")
    (out / "KH2 Coop" / "prepare").mkdir()
    for name in PREPARE:
        shutil.copy2(ROOT / "tools/make_roxas/bin/Release/net8.0" / name, out / "KH2 Coop" / "prepare" / name)
    (out / "licenses").mkdir()
    shutil.copy2(ROOT / "LICENSE", out / "licenses" / "KH2-Coop-LICENSE.txt")
    shutil.copy2(MINHOOK_LICENSE, out / "licenses" / "MinHook-LICENSE.txt")
    for f in (ROOT / "openkh_mod" / "licenses").iterdir():
        shutil.copy2(f, out / "licenses" / f.name)
    build = hashlib.sha256(DLL.read_bytes()).hexdigest()[:12]
    (out / "kh2coop.ini").write_text(INI.format(connection=connection), encoding="utf-8")
    (out / "INSTALL.txt").write_text(INSTALL.format(where=where, build=build, version=VERSION), encoding="utf-8")
    print(f"{out}  (kh2coop.dll sha256 {build}...)")
    if not steam_id and not local_ip:
        if found := private_in(out):
            raise SystemExit(f"not zipped, private data in: {found}")
        print(shutil.make_archive(str(out), "zip", out.parent, NAME))


if __name__ == "__main__":
    main()
