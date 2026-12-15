# Kingdom Hearts II Co-op Multiplayer

Online two-player co-op for Kingdom Hearts II Final Mix (PC, Steam). Each player controls Sora in their own game, and the other player appears as a second Sora in the party alongside Donald and Goofy. The host's game owns the rooms and enemies; the second game follows it.

**Status:** Story completed, tested over Steam and Radmin VPN. Polishing bugs before starting a second run to re-verify changes.
There is no installer yet; see [Playing a session](#playing-a-session).

## What works
- Two PCs linked over Steam (Join Game or an invite) or a LAN / VPN address, with a **Connection lost** screen, Continue Alone, and rejoining. Co-op saves are kept apart from your normal saves (see [Saves](#saves)).
- Rooms, loading screens, cutscenes, and the World Map in sync.
- Shared enemies and bosses: the second game copies the host's ('one brain') and boss HP bars, missions, timers, and gauges follow the host's game.
- The other Sora has its own Party HUD with gauges (live HP and MP), a status box and model in the pause menu, with its player's own level and stats.
- The other Sora moves like the other player: the same motion blends and the same idle and run poses, and in story cutscenes holding that player's own Keyblade. Its spells, Limits and Drive Forms show with their models, motions and attack effects, and so do the world costumes (lion, retro, Halloween).
- The INFO bar says when the other player joins or comes back, and when the two PCs' shared settings differ.
- Downed state and revives, and Mickey's rescue in co-op: one roll for both players, Mickey on both screens, either player can be the one who plays him.
- Companions leave and come back on both screens for Limits, Drive Forms, and summons; their KO, HP, MP, effects, and the weapons they hold in a fight follow the host's game.
- Most RCs (reaction commands) work for both players. An RC that grabs a player is for one player at a time, and its camera shows only on that player's screen.
- HP, MP, and drive orbs drop for both players, once each, and each player picks up their own. 
- Abilities like Second Chance and Once More, including other level-up mechanics like the Drive Form level-ups.
- Donald's and Goofy's weapons, armor, and accessories are one set shared by both players: either player equips them from their own bag in the Start menu, one player at a time, and a piece taken off goes back to its owner's bag (tested with two game copies on one PC so far).
- Donald's and Goofy's equipped abilities and Customize settings are shared too: one player edits a companion at a time (the other's menu dims his name, names who is editing him and buzzes), and turning on an ability past the lower of the two games' free AP is refused (tested on two PCs).

## What doesn't yet
- Gummi Ship missions: an experimental switch is built and several missions were completed on two PCs, but not enjoyable to play with yet.
- Atlantica: its songs aren't synced yet, and a pause or Retry inside a song can split the two games and crash the host's game. The plan is in [`docs/ATLANTICA_COOP.md`](docs/ATLANTICA_COOP.md).
- Some bosses' and scenes' special parts differ on the second player's side: see [Exceptions to general rules](#exceptions-to-general-rules).
- Some particles are still missing in the second player's game (a few Limits' effects, Anti Form's own effects).
- Many more untested world events.
- Open [`TODO.md`](TODO.md) stuff.


**Progress: about 73%** of the plan in [`TODO.md`](TODO.md), counting P0 items three times, P1 twice, P2 once and a built-but-untested item as half (re-checked 2026-12-15).

| `TODO.md` items | Done | Built, not 2 PC tested | Open |
|---|---|---|---|
| P0 (blocks the start-to-finish run) | 75 | 1 | 0 |
| P1 (needed to play well) | 202 | 61 | 70 |
| P2 (polish) | 47 | 16 | 69 |

## Route checklist
✅ played in co-op on two PCs · 🟡 partly · ⬜ not tried. Rows follow one single save file.

| # | Part | First story run | Second story run |
|---|---|---|---|
| | **Start** | | |
| 1 | Twilight Town (Sora wakes) | ✅ story played | ⬜ not tried |
| 2 | Mysterious Tower (Yen Sid) | ✅ story played | ⬜ not tried |
| 3 | Hollow Bastion 1 (the Bailey) | ✅ story played | ⬜ not tried |
| | **First visits** | | |
| 4 | Land of Dragons 1 (Mulan's missions, Shan-Yu) | ✅ story played | ⬜ not tried |
| 5 | Beast's Castle 1 (Thresholder, Beast, Shadow Stalker / Dark Thorn) | ✅ story played | ⬜ not tried |
| 6 | Olympus Coliseum 1 (Cerberus, Hades escape, Pete, Hydra) | ✅ story played | ⬜ not tried |
| 7 | Disney Castle (Minnie's escort) | ✅ story played | ⬜ not tried |
| 8 | Timeless River (the Windows of Time, Pete) | ✅ story played | ⬜ not tried |
| 9 | Port Royal 1 (Barbossa) | ✅ story played | ⬜ not tried |
| 10 | Agrabah 1 (Volcanic Lord and Blizzard Lord) | ✅ story played | ⬜ not tried |
| 11 | Halloween Town 1 (Prison Keeper, Oogie Boogie) | ✅ story played | ⬜ not tried |
| 12 | Pride Lands 1 (Sora is a lion; Scar) | ✅ story played | ⬜ not tried |
| | **Twilight Town 2 to the 1000 Heartless** | | |
| 13 | Twilight Town 2 (Nobodies at the Sandlot) | ✅ story played | ⬜ not tried |
| 14 | Hollow Bastion 2 (Demyx, after Space Paranoids 1) | ✅ story played | ⬜ not tried |
| 15 | Space Paranoids 1, from Hollow Bastion 2 (the Light Cycle, Hostile Program) | ✅ story played | ⬜ not tried |
| 16 | The Battle of the 1000 Heartless | ✅ story played | ⬜ not tried |
| | **Second visits** | | |
| 17 | Land of Dragons 2 (Storm Rider) | ✅ story played | ⬜ not tried |
| 18 | Beast's Castle 2 (Xaldin) | ✅ story played | ⬜ not tried |
| 19 | Port Royal 2 (Grim Reaper) | ✅ story played | ⬜ not tried |
| 20 | Olympus Coliseum 2 (Hades) | ✅ story played | ⬜ not tried |
| 21 | Agrabah 2 (Genie Jafar) | ✅ story played | ⬜ not tried|
| 22 | Halloween Town 2 (the Experiment) | ✅ story played | ⬜ not tried|
| 23 | Pride Lands 2 (Groundshaker) | ✅ story played | ⬜ not tried|
| 24 | Space Paranoids 2 (Sark and the MCP) | ✅ story played | ⬜ not tried|
| | **The end** | | |
| 25 | Twilight Town 3 (the Mansion's Nobodies) | ✅ story played | ⬜ not tried |
| 26 | Betwixt and Between (Axel) | ✅ story played | ⬜ not tried|
| 27 | The World That Never Was (Roxas, Xigbar, Luxord, Saïx) | ✅ story played | ⬜ not tried|
| 28 | Final fights | ✅ story played; minor issues still on | ⬜ not tried|
| | **Optional** | | |
| — | Atlantica (songs) | 🟡 not synced yet (5.27, 5.28) | ⬜ not tried |
| — | World Map and Gummi Ship | 🟡 World Map works; Gummi routes remain, single player unless the test switch is on (5.2) | ⬜ not tried |
| | **Data Organization (Final Mix, optional)** | | |
| — | Data Xemnas | 🟡 played; open: a crash in the second player's game, fix built (1.113) | ⬜ not tried |
| — | Data Xigbar | ✅ played | ⬜ not tried |
| — | Data Xaldin | ✅ played | ⬜ not tried |
| — | Data Vexen | ⬜ not tried | ⬜ not tried |
| — | Data Lexaeus | 🟡 played; open: he fell off the arena once and the fight couldn't end (1.134) | ⬜ not tried |
| — | Data Zexion | ⬜ not tried; on one PC the second player's book menu doesn't work (1.382) | ⬜ not tried |
| — | Data Saïx | ✅ played | ⬜ not tried |
| — | Data Axel | ⬜ not tried | ⬜ not tried |
| — | Data Demyx | 🟡 played; Some rounds may skip previous ones | ⬜ not tried |
| — | Data Luxord | 🟡 played; open: he died early once, with no desperation move (1.92) | ⬜ not tried |
| — | Data Marluxia | ⬜ not tried; in his Absent Silhouette fight the opening counter goes to one Sora only (1.287) | ⬜ not tried |
| — | Data Larxene | ✅ played; open: her RC throws an invisible clone for the second player (1.383) | ⬜ not tried |
| — | Data Roxas | 🟡 played; open: his stolen Keyblades act for both Soras (1.374), the friend's RC prompt in the take-back (1.376), a wrong label on the friend's Attack slot (1.377); his light pillars (1.341) and the friend's grab camera (1.375) work on two PCs | ⬜ not tried |

## Saves
The title screen gets a **LOAD (CO-OP)** row under LOAD.

![The title screen with the LOAD (CO-OP) row](docs/images/title-load-coop.png)

- **LOAD (CO-OP)** loads and saves the co-op save file, `KH2 Coop saves\KHIIFM_WW.png` in the game folder (next to the game's exe), and turns co-op on. The first time, the file starts as a copy of your normal saves.
- **NEW GAME** and **LOAD** use your normal Steam saves. The mod stays off, and the game plays as plain KH2.
- Co-op saves never contain the second Sora, so they load like any other save. Playing in co-op never writes your normal saves.
- The co-op save file holds 98 saves, not 99. Saving into the last empty slot crashes the game; saving over a slot works (1.237).

## Playing a session
> **No public download yet.** KH2 Coop is in development and tested by two players, with a package the host builds. The DLL, Sora's motion files and the title textures are built on the host's PC, the last two from the game's own files, so they can't be shared here. A public release with an installer is on the list for later.

### What you need (both PCs)
- Kingdom Hearts HD 1.5+2.5 ReMIX on Steam, up to date (the Steam release; not the Epic one).
- [OpenKH](https://github.com/OpenKH/OpenKh) Mods Manager, with Panacea installed.
- The same KH2 mods as the host for anything that changes rooms or scripts. Texture and voice mods don't matter.
- A way to connect: each other on Steam's friends list, or a shared Radmin VPN network or LAN.
- The KH2 Coop package from the host: the `KH2 Coop` mod folder and, for the second player, a `kh2coop.ini`.

### For the host: building the mod
`py tools/deploy.py` builds the DLL (Visual Studio 2022 Build Tools with CMake, and Python 3) and installs it into the host's OpenKH folder, together with the motion files and title textures it makes from the game's files (extracted with OpenKH). `py tools/package_friend.py` then makes the second player's package. These tools use the developer's install folders, written at the top of `tools/deploy.py`, `tools/make_mset.py`, `tools/make_title_label.py` and `tools/launch_pair.py`: edit them for another PC.

### Install (each new build)
1. Copy the `KH2 Coop` folder into `<OpenKH folder>\mods\kh2\`. Delete the older `KH2 Coop` folder there first.
2. In Mods Manager, tick **KH2 Coop**, move it to the **top** of the list, and click **Build**. Mods above it (texture or voice mods) could cover the LOAD (CO-OP) label.
3. Second player only: copy `kh2coop.ini` next to `KINGDOM HEARTS II FINAL MIX.exe` (in Steam: right-click the game > Manage > Browse local files). It holds the connection and the shared settings.

Both PCs need the same build of the mod: builds that differ ignore each other.

### Start a session
1. **Start the game.**
   - Host: double-click `start_host.bat` in this repository. It sets the host's side (`CONNECT=steam`, or `CONNECT=local` for Radmin VPN or LAN) and the shared settings.
   - Second player: start the game from Steam (**Play**) or Mods Manager (**Build & Run**). Never open the game's .exe directly: the mod uses the game's own Steam connection, which only starts that way, and the game closes at once.
2. **Both players** pick **LOAD (CO-OP)** on the title screen and load a save (see [Saves](#saves)). Each player keeps their own Sora: level, items, Keyblades, abilities. The story follows the host's save. A second player's save that is behind is caught up by itself; one that is ahead shows a screen to pick **Continue Playing** (the host's story) or **Load**.
3. **Connect.**
   - Over Steam: the second player opens the Steam overlay (Shift+Tab), finds the host in the friends list and clicks **Join Game**, or accepts the host's **Invite to Game**. Only the first friend who joins gets in.
   - Over Radmin VPN or LAN: nothing to click. The second player's game connects to the host's address by itself. The first time, if Windows Firewall asks, click **Allow** with both Private and Public ticked (Radmin VPN counts as Public).
4. The other player's Sora appears next to yours, with its own health gauge. From here the host's game leads: rooms, enemies and cutscenes follow it.

The second player's `kh2coop.ini` holds the connection; the host's package fills it in:

```ini
PEER=steam
; the host's SteamID64 (connect straight to that account); empty = wait for Join Game/invites
STEAM_ID=<SteamID64>
; the host's Local/LAN IP (port 27701 unless written as ip:port), used with PEER=local
LOCAL_IP=<host Local IP>
LISTEN=27702
```

### If something goes wrong
- **Mods Manager says *mod.yml is missing*:** you added this repository, which isn't an installable mod yet.
- **No LOAD (CO-OP) label on the title screen:** check that Panacea is installed, that KH2 Coop is ticked and at the top of Mods Manager's list, then click **Build**.
- **The game closes right after starting:** it was started from its .exe. Start it from Steam or Mods Manager.
- **The other Sora never appears:** both PCs need the same build of the mod, and both must be in LOAD (CO-OP). Over Steam, join after loading the save. Over Radmin VPN or LAN, check `LOCAL_IP` and the firewall.
- **The INFO bar says *Settings differ between the two PCs.*** (the log: `SETTINGS DIFFER`): the second player's `kh2coop.ini` must come from the host's current package.
- **The connection drops** (a game closes or crashes, or the network goes): after 3 seconds, the other game pauses on a **Connection lost. Reconnecting...** screen. Leave it open to wait; when the other player loads LOAD (CO-OP) again, co-op resumes by itself. Or pick the choices offered.

**Achievements:** Steam achievements are blocked while co-op is on. `ACHIEVEMENTS=1` in `kh2coop_player.ini` allows them on that PC.

**After a session:** You may use the `Send logs.bat` in the mod's folder, which zips that PC's logs of the last 12 hours onto the Desktop.

## Exceptions to general rules
Places where co-op breaks one of its own general rules on purpose (the rules: [`docs/DECISIONS.md`](docs/DECISIONS.md#exceptions-to-the-general-rules)).
- Timeless River, Pete's last fight: his camera at each scenery change plays in both games, not only for the player it aims at.
- Timeless River, the scaffold: it launches whichever player rides it, and both players can Air Slash at once instead of the first press winning.
- The Land of Dragons' tornado and Twilight Town's skateboards: each runs in its rider's own game instead of the host's, and a skateboard takes one rider at a time.
- The five rooms with an enemy crowd (the Summit, the Great Maw, Pride Lands' Peak, Disney Castle's Audience Chamber, the Underdrome): the crowd ignores the room's enemy limit (up to about 60 enemies).
- Port Royal, the burning barrels: the second player's throw runs in the host's game, not in the thrower's own.
- Port Royal, the Grim Reaper's fight: a fourth medal counter shows the second player's medals below the host's.
- Christmas Town, Oogie Boogie: a belt jump no longer cancels his fall, escape, or return, which only a second player's jump can reach.
- The Land of Dragons, Storm Rider: Hang On will work for both players at once (to be made).
- Pride Lands, Groundshaker: both players will go through its opening grab together and can climb onto its back at once (to be made).
- The World That Never Was, Armored Xemnas II's buildings: the shield-breaking RC goes to the player the building carried, not the nearer one.
- Final Xemnas and Data Xemnas: he always goes for the host's Sora, not the nearer player: his grab hands the player's part to Riku, so the host plays Riku while the other player fights on.
- Final Xemnas and Data Xemnas: both players can use Reversal at once, each against the attack aimed at them.
- Final Xemnas's cylinders: both players make each cylinder's jump together, not only the one who pressed.
- Final Xemnas's desperation move: a downed player gets up at once to take part, and neither Sora can drop below 1 HP in it (Riku still can).
- Luxord, story and Data: his desperation move's arena change, with its cards and attacks, will play its camera in both games, as Pete's does (to be made).
- Xigbar, story and Data: his sniper phase (cameras, scope view and overlay) plays in both games, so both players see where he aims.
- Xaldin, story and Data: each player earns and spends their own Jumps with their own Learns (the game keeps one count, for one player); one Jump at a time.
- Twilight Town (the prologue), the Struggle weapons and the Dream Weapons: each player keeps their own pick, so the two Soras can follow different ability paths (built, not yet tried on two PCs).

## Videos
**Steam connection and gameplay** (October 11, 2026). Two PCs, host on the left, client on the right; the client joins through the Steam overlay. Combat and the downed/revive animation ([higher quality](https://www.youtube.com/watch?v=IJ1MecbHULk)).

https://github.com/user-attachments/assets/7729c35f-9265-43c8-bd39-6e0143e6bd12

**Cinematics** (October 11, 2026). A 'Twin Sora' follows Sora in every cutscene that has him; close-ups show one Sora. `CUTSCENE_TWIN=0` in `kh2coop_player.ini` turns it off.

https://github.com/user-attachments/assets/e788f2e3-3344-443e-82d8-c7cf5cf82415

**Mickey revival** (October 19, 2026). Both players roll a hidden number; if both pass the game's threshold, the higher roll plays Mickey. Mickey revives both players; if he drops to 1 HP, the partner gets up after 30 seconds or when healed. Mickey now shows in both games: [newer showcase](https://www.youtube.com/watch?v=tjANTo3i8uo).

https://github.com/user-attachments/assets/8653698c-f2cf-47c4-8a69-19c07efb3160

More on YouTube: [Twilight Town, Hollow Bastion and the Land of Dragons](https://www.youtube.com/watch?v=6iT6TXw1hiA) · [the 1000 Heartless](https://www.youtube.com/watch?v=f6fQo1BueY4) · [Data bosses](https://www.youtube.com/watch?v=IGRquHWYWyY).

## Layout
- `src/dll/`: the C++ DLL. OpenKH Panacea loads it from the OpenKH mod in `openkh_mod/`. Hooks use MinHook.
- `tools/`: Python helpers for building, launching test copies, packaging, and research.
- Settings: `kh2coop.ini` (shared, must match on both PCs; also holds the connection, `PEER`) and `kh2coop_player.ini` (personal, written by the DLL with defaults on first start; `DEV_LOGS=0` there turns the test logs off; `COPY_HUD_DRIVE=1` shows the other Sora's Drive number by its party face, a test look that is off by default).
- `start_host.bat`: starts the host's game; `CONNECT=steam` or `CONNECT=local` picks how the second player connects.
- `start_pair.bat`: two copies of the game on one PC with two controllers, for testing; its **Warp key** window picks any room or fight and the Delete key warps both games there.
- Documents: [`TODO.md`](TODO.md) (the plan and what's left), [`MODLOG.md`](MODLOG.md) (the development diary), [`VERIFIED_OFFSETS.md`](VERIFIED_OFFSETS.md) (addresses, structures and game rules found on the Steam build), [`docs/DECISIONS.md`](docs/DECISIONS.md) (the co-op rules), [`docs/CRASH_RISK_REVIEW.md`](docs/CRASH_RISK_REVIEW.md) (where the DLL can crash the game), [`docs/FILE_HEAP.md`](docs/FILE_HEAP.md) (the game's file heap), [`docs/EFFECT_SYNC_PLAN.md`](docs/EFFECT_SYNC_PLAN.md) (particles in the other game), [`docs/GUMMI_COOP.md`](docs/GUMMI_COOP.md) (flying together), [`MODDING_PLAN.md`](MODDING_PLAN.md) (the original plan).

## License
Copyright (C) 2026 TCM-Murray

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see [`LICENSE`](LICENSE) for details. SPDX: `GPL-3.0-or-later`.

Third-party code: [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause), downloaded at build time.

## Credits
- **[Volpestyle/kh2-multiplayer](https://github.com/Volpestyle/kh2-multiplayer)** (GPL-3.0-or-later): this project uses their documentation and research (pointer maps, hook points, input, enemy and save-guard notes) as leads; every address taken from it is re-checked on our build before use (`VERIFIED_OFFSETS.md`).
- **[OpenKH](https://github.com/OpenKH/OpenKh)**: Panacea loads the mod's DLL, and its documentation and file-format code (e.g., the event script layout) are used as references.
- **[Expert595/kh2-multiplayer](https://github.com/Expert595/kh2-multiplayer)** and the KH2 Lua library: a few addresses used as leads.
- **[Julumisan/kh-pc-save-transfer](https://github.com/Julumisan/kh-pc-save-transfer)** (MIT): recommended to the second player for moving the host's save between Steam accounts; not included in this repository.

Kingdom Hearts and Kingdom Hearts II are the property of Square Enix and Disney. This is an unofficial fan project, not affiliated with or endorsed by them. The repository contains no game files; you need your own copy of the game.

Developed with the help of Claude (Anthropic).
