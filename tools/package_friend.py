"""Build the mod package, the same one for both players (your pick 2026-12-23: a release, named by its version).

Usage: py tools/package_friend.py <host ip> [host port=27701]   (Radmin VPN / IP)
       py tools/package_friend.py steam [<host SteamID64>]      (Steam: Join Game, or that account directly)
Optional, to fill in the other connection too (then switching is one word, PEER=steam/local):
       --steam-id <host SteamID64>   --local-ip <host ip>[:port]

Also copies the host's KH2 save container (read only) to host-save/, for the
friend to re-key with Julumisan/kh-pc-save-transfer (MIT; script reviewed
2026-10-05: local only, backs up their container first).

Creates dist/kh2-coop-release-<version>/ (the version: kModVersion in src/dll/common.hpp, raised for each package) with:
  KH2 Coop/        the OpenKH mod (mod.yml + kh2coop.dll + P_EX100.mset + W_EX010.mset + title label textures +
                   cmd_other_sora.yml, a 03system.bin patch Mods Manager's Build applies + Send logs.bat, which
                   zips the friend's newest logs onto its Desktop + Roxas's package when built: roxas/ and
                   roxas_objentry.yml, which Mods Manager's Build installs), same build as this PC
  kh2coop.ini      settings for either player's game (how to connect, which features are on): who hosts is picked
                   in game (TODO 7.6), so one package serves both;
                   personal settings are in kh2coop_player.ini, which the DLL writes itself
  INSTALL.txt      steps for the second PC
  licenses/        the mod's license (GPL-3.0-or-later) and MinHook's (BSD-2-Clause, it's inside the DLL)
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
MINHOOK_LICENSE = ROOT / "build" / "_deps" / "minhook-src" / "LICENSE.txt"
SAVES = pathlib.Path.home() / "Documents/My Games/KINGDOM HEARTS HD 1.5+2.5 ReMIX/Steam"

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

INSTALL = """KH2 Coop {version}: setup, the same for both players (build {build})
=====================================================================

Roxas: the joining player now plays as Roxas, in both games; the host stays Sora.
His files are in the "KH2 Coop" folder (roxas\\ and roxas_objentry.yml) and reach the
game only through Mods Manager's Build: both players click Build after copying the
folder, or that PC shows the joining player as Sora.

New in this version (2026-12-23)
- Over Radmin VPN or a local network, both of you now need the same JOIN_CODE in
  kh2coop.ini: nobody else on that network can join or take your place. Over Steam
  nothing changes.
- If the game crashes, its log says more about where. F3 shows the mod's version.
- The game no longer crashes in Halloween Town when the Host uses Limit Form with Jack
  in the party, nor when saving into a full co-op save file.
- A short stutter of one game no longer leaves the other player alone at a Game Over or
  on a black screen.
- After one of you restarts the game, Mickey's rescue ends for both again.
- Continue Alone (after 'Connection lost') works while your character is down, and in
  the battle of the 1000 Heartless.
- Joining from an older save gives you the items of the chests opened since, all at
  once with one line, and none of Donald's or Goofy's gear goes missing.
- Alone at a Game Over while the Host plays on: after 10 seconds you can choose.
- A puzzle piece one of you takes: its crown goes in the other's game too, at once, with
  the message.
- Your co-op saves move to your Documents folder by themselves at the first LOAD (CO-OP)
  (see 'The title menu' below).
- The Host going to the title screen no longer shows you 'different save'.
From the package before, in case you skipped it: Shang's missions and the "Help wanted!"
jobs wait until both have picked the same one; an exit that plays a cutscene waits for
both of you; your cutscene changes are in (cutscene_moves.txt).

The host's Sora is an extra fighter beside the party, so Donald and Goofy (or the
world's allies, like Riku at the end) stay with you.

Always start KH2 through Steam (Play) or Mods Manager (Build & Run), never by opening
"KINGDOM HEARTS II FINAL MIX.exe" directly: then the game's Steam doesn't start and
the game crashes right away.

What to check this time (together with the host)
Play normally. When something looks wrong, note the time on your PC's clock and what
you saw, and send the log after playing, as usual.
1. Shang's list and the "Help wanted!" jobs: one of you picks, the other sees "The
   other player waits to start an event.", and you go in together once both have
   picked. Try it with each of you first.
2. The end of the mountain climb: each of you first, once. The one who waits sees
   "Waiting for the other player here."; the cutscene then plays for both.
3. Puzzle pieces: one of you picks one up; the crown goes and counts in the other's too.
4. If one of you has to restart the game: does everything go on as before for both?

Who hosts (picked in game, the same files on both PCs)
- The Host: LOAD (CO-OP) or a Co-op NEW GAME, without joining anyone first. They play
  Sora, and their game leads: rooms, enemies and the story follow their save.
- The Client, over Steam: once the Host is in their game, start KH2, use Join Game on the
  Host in the Steam overlay while still on the title screen, then LOAD (CO-OP). They play
  Roxas.
- The Client, over Radmin VPN: the Host's IP in LOCAL_IP. The Host leaves LOCAL_IP empty.
  Both write the same JOIN_CODE (6 characters or more; a few words are fine).
- The role holds until the game is closed. To swap, both close the game.

Switching connection later
Open kh2coop.ini with Notepad and change PEER=steam to PEER=local (Radmin VPN) or
back, on both PCs. With PEER=local, fill in JOIN_CODE too: agree on one between you (not
in a public chat) and write it the same on both PCs, capitals included. An update
replaces kh2coop.ini, so note it down. F3 in the game shows what is missing.

The title menu: two kinds of saves
- LOAD (CO-OP): your co-op save file, the mod on, playing together with the host.
- LOAD: your normal Steam saves, the mod off: plain single-player KH2.
- NEW GAME first asks for a Play Style: Single Player (your normal Steam saves, the
  mod off) or Co-op (a new game in the co-op save file, the mod on).
The co-op save file is KHIIFM_WW.png in this folder of your Documents:
"My Games\\KINGDOM HEARTS HD 1.5+2.5 ReMIX\\KH2 Coop". If it is missing, the first
LOAD (CO-OP) or Co-op NEW GAME makes an empty one. Until this build it was in "KH2 Coop
saves" in the game folder: leave it there, the first LOAD (CO-OP) moves your saves by
itself and keeps the old file as a backup. (An older version of the mod doesn't look in
Documents: tell the host before you go back to one.) Saves made in co-op go only
there, never to your Steam save; saves made after a normal LOAD go only to your Steam
save.

Update (every new build)
Replace BOTH the "KH2 Coop" folder AND kh2coop.ini: the settings change too.
Different settings on the two PCs make the game half-synced (the logs then say
"SETTINGS DIFFER").
1. Delete the old "KH2 Coop" folder in <OpenKH folder>\\mods\\kh2\\ and copy the new
   one there. In Mods Manager keep "KH2 Coop" ticked and at the TOP of the list
   (above texture mods such as Texture HD, or the title shows their labels instead
   of LOAD (CO-OP)), then click Build (or Build & Run).
2. Copy kh2coop.ini over the old one next to "KINGDOM HEARTS II FINAL MIX.exe"
   (Steam > KH 1.5+2.5 > right click > Manage > Browse local files).
   {where}
3. Start KH2 from Steam (or Mods Manager) as usual, never the .exe directly.

First install (only once)
- You need: KINGDOM HEARTS HD 1.5+2.5 ReMIX on Steam, up to date (not the Epic
  version); OpenKH Mods Manager with Panacea installed and the same KH2 mods as the
  host (at least UncensoredPatchKH2, it changes room scripts; textures and voices
  don't matter); the host on your Steam friends list. Only for the Radmin VPN
  connection: Radmin VPN, joined to the host's Radmin network (the host gives you
  its name and password).
- Then do the update steps above. With Radmin VPN, the first time you start KH2, if
  Windows Firewall asks about it, click Allow and tick both Private and Public
  (Radmin VPN counts as a Public network).

Your own settings (kh2coop_player.ini)
It sits next to kh2coop.ini. The mod writes it with the defaults on the first
start; updates never replace it. Open it with Notepad:
  DOWN_SECONDS=30   seconds you stay down before getting up by yourself
  ACHIEVEMENTS=0    Steam achievements during co-op: 0 = blocked, 1 = allowed
  DEV_LOGS=1        the detailed test logs the host reads after a session: 1 = on,
                    0 = off (small logs). Not in your file yet? Add the line; without
                    it the logs are on. Keep it 1 for test sessions.
  REVENGE_MULT=1    how much "revenge" each of your hits adds to an enemy (the hidden
                    value that makes a boss break out of a combo), times this number:
                    1 = the game's own, 1.2 = 1.2 times each hit's value, 0 = your
                    hits add none. Not in your file yet? Add the line.
  COPY_HUD_DRIVE=0  the host's Drive gauge number by their Sora's party face (a test
                    look, custom art to come): 1 = on, 0 = off. Not in your file yet?
                    Add the line to turn it on.
These may differ from the host's. Delete the file to get the defaults back.

The host's save, for a single-player test (folder host-save, optional)
This only changes your normal Steam saves (the ones LOAD shows). Your co-op save
file is not touched.
A save copied from another PC shows as "corrupted": each save file is tied to its
Steam account. The free tool KH PC Save Transfer fixes that:
  https://github.com/Julumisan/kh-pc-save-transfer
1. First back up your own saves: copy the whole folder
     Documents\\My Games\\KINGDOM HEARTS HD 1.5+2.5 ReMIX\\
   somewhere safe. The tool REPLACES ALL your KH2 save slots with the host's
   (it also keeps its own backup, in its "backups" folder).
2. Start KH 1.5+2.5 from Steam once (to the title screen), then close it.
3. Drag host-save\\KHIIFM_WW.png onto KH_Save_Transfer.bat.
4. Start the game; if Steam reports a cloud conflict, keep the LOCAL files.
   Pick LOAD (the normal one) and load the Hollow Bastion save.
To get your own saves back: copy your backup folder back.

What the mod does on your PC
- In co-op only: sends your Sora's position, animation and HP to the host and
  receives theirs ({via}).
- To remove the mod completely: rename kh2coop.ini to kh2coop.ini.off (or untick
  the mod in Mods Manager and Build).
- KH2 Coop is free software (GPL-3.0-or-later); the licenses are in the "licenses"
  folder.

After a test, please send the host your logs
Double-click "Send logs.bat" in <OpenKH folder>\\mods\\kh2\\KH2 Coop (make a desktop
shortcut to it once: right click > Send to > Desktop). It zips the logs of the last
12 hours onto your Desktop as kh2coop-logs-<date>.zip and shows the file: send that.
By hand: the newest <OpenKH folder>\\mod\\kh2\\dll\\kh2coop_<number>.log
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
                 + " To use Radmin VPN instead, see the PEER line.")
        via = "through Steam"
    else:
        mode = "local"
        local_ip = check_local_ip(args[0], check_port(args[1]) if len(args) > 1 else None)
        where = (f"It points at the host: {local_ip}. If the host's address changes, edit the LOCAL_IP line."
                 + " To use Steam instead, see the PEER line.")
        via = "UDP port 27701"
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
    # Sora's motion set + rescue motions, built from this PC's game files (private test between owners
    # of the game; a public release must build it on the player's PC instead).
    for name in ("P_EX100.mset", "W_EX010.mset"):
        shutil.copy2(ROOT / "build" / "mod_assets" / "obj" / name, out / "KH2 Coop" / name)
    # Title LOAD (CO-OP) label textures in every language (tools/make_title_label.py, same note as above).
    shutil.copytree(ROOT / "build" / "mod_assets" / "labels" / "remastered", out / "KH2 Coop" / "remastered")
    # Roxas's package (tools/make_roxas step 6, TODO 3.30; same note as above): the files, the rows' list patch, and
    # mod.yml must list them (deploy.py adds them when the package is built).
    roxas = ROOT / "build" / "mod_assets" / "roxas_mod"
    if (roxas / "roxas_assets.yml").exists() != ("roxas_objentry.yml" in (out / "KH2 Coop" / "mod.yml").read_text(encoding="utf-8")):
        raise SystemExit("mod.yml and Roxas's package disagree: run py tools/deploy.py again")
    if (roxas / "roxas_assets.yml").exists():
        shutil.copytree(roxas / "roxas", out / "KH2 Coop" / "roxas")
        shutil.copy2(roxas / "roxas_objentry.yml", out / "KH2 Coop" / "roxas_objentry.yml")
    # one folder per Steam account (named by its Steam ID); only copy when there's exactly one
    saves = sorted(SAVES.glob("*/KHIIFM_WW.png"))
    if len(saves) == 1:
        (out / "host-save").mkdir()
        shutil.copy2(saves[0], out / "host-save" / "KHIIFM_WW.png")  # read only: never write the real save
    else:
        print(f"host save not copied: {len(saves)} KHIIFM_WW.png found under {SAVES}")
    (out / "licenses").mkdir()
    shutil.copy2(ROOT / "LICENSE", out / "licenses" / "KH2-Coop-LICENSE.txt")
    shutil.copy2(MINHOOK_LICENSE, out / "licenses" / "MinHook-LICENSE.txt")
    build = hashlib.sha256(DLL.read_bytes()).hexdigest()[:12]
    (out / "kh2coop.ini").write_text(INI.format(connection=connection), encoding="utf-8")
    (out / "INSTALL.txt").write_text(INSTALL.format(where=where, via=via, build=build, version=VERSION), encoding="utf-8")
    print(f"{out}  (kh2coop.dll sha256 {build}...)")


if __name__ == "__main__":
    main()
