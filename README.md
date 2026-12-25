# Kingdom Hearts II Co-op Multiplayer

Online two-player co-op for Kingdom Hearts II Final Mix (PC, Steam). The host plays Sora and the second player plays Roxas, each in their own game, and each sees the other in the party alongside Donald and Goofy. The host's game owns the rooms and enemies; the second game follows it.

**Status:** Alpha release imminent. Stability fixes added.
The story, from Twilight Town to the final fight, has been beaten in co-op on two PCs; a second run now looks for what broke since. It installs through OpenKH's Mods Manager, with no public download yet: see [Playing a session](#playing-a-session).

## What works
- Two PCs linked over Steam (Join Game or an invite) or a LAN / VPN address, with a **Connection lost** screen, Continue Alone, and rejoining. Co-op saves are kept apart from your normal saves (see [Saves](#saves)).
- Rooms, loading screens, cutscenes, and the World Map in sync.
- Shared enemies and bosses: the second game copies the host's ('one brain') and boss HP bars, missions, timers, and gauges follow the host's game.
- The other player has their own Party HUD with gauges (live HP and MP), a status box and model in the pause menu, with their own level and stats.
- The other player's character moves as they do: the same motion blends and the same idle and run poses, and in story cutscenes holding that player's own Keyblade. Their spells, Limits and Drive Forms show with their models, motions and attack effects, and so do the world costumes (lion, retro, Halloween).
- The second player plays as Roxas in both games, with Sora's moves and stats: every Drive Form in its own colours, the costume worlds, Pride Lands' lion, cutscenes and close-ups, the HUD portrait and his battle voice. The host stays Sora. Roxas is built from the game's own model (no community model).
- The INFO bar says when the other player joins or comes back, when the two PCs' shared settings differ, and when the other PC has a different version of the mod.
- Downed state and revives, and Mickey's rescue in co-op: one roll for both players, Mickey on both screens, either player can be the one who plays him.
- Companions leave and come back on both screens for Limits, Drive Forms, and summons; their KO, HP, MP, effects, and the weapons they hold in a fight follow the host's game.
- Most RCs (reaction commands) work for both players. An RC that grabs a player is for one player at a time, and its camera shows only on that player's screen.
- HP, MP, and drive orbs drop for both players, once each, and each player picks up their own. 
- Opened chests and collected Puzzle Pieces count for both players, whoever got them.
- Abilities like Second Chance and Once More, including other level-up mechanics like the Drive Form level-ups.
- Donald's, Goofy's and world companions' weapons, armor, accessories, equipped abilities and customization settings are one set shared by both players: either player equips them from their own Start menu, one player at a time, and a piece taken off goes back to its owner's bag.
  
## What doesn't yet
- Gummi Ship missions: both ships fly the same mission and several were completed on two PCs, but it's still rough: the other ship and some shots can look wrong.
- Atlantica: each player sings their own song and doesn't see the other's presses; the host's result decides for both. Pauses, Retry and endings stay together (tested with two copies of the game on one PC). The plan for one shared song is in [`docs/ATLANTICA_COOP.md`](docs/ATLANTICA_COOP.md).
- Some bosses' and scenes' special parts differ on the second player's side: see [Exceptions to general rules](#exceptions-to-general-rules).
- Some particles are still missing in the second player's game (a few Limits' effects).
- Roxas: Anti Form isn't recoloured yet, and a Drive Form that a room change takes off just as a cutscene starts keeps its look until the scene ends.
- Many more untested world events.
- Open [`TODO.md`](TODO.md) stuff.


**Progress: about 84%** of the plan in [`TODO.md`](TODO.md), counting P0 items three times, P1 twice, P2 once and a built-but-untested item as half (re-checked 2026-12-24).

| `TODO.md` items | Done | Built, not 2 PC tested | Open |
|---|---|---|---|
| P0 (blocks the start-to-finish run) | 87 | 2 | 0 |
| P1 (changes what happens) | 257 | 68 | 19 |
| P2 (looks or sounds, or rare) | 99 | 33 | 53 |

## Route checklist
✅ played in co-op on two PCs · 🟡 partly · ⬜ not tried. Rows follow one single save file.

| # | Part | First story run | Second story run |
|---|---|---|---|
| | **Start** | | |
| 0 | Prologue (Roxas) | ⬜ not tried | ✅ story played |
| 1 | Twilight Town (Sora wakes) | ✅ story played | ✅ story played |
| 2 | Mysterious Tower (Yen Sid) | ✅ story played | ✅ story played |
| 3 | Hollow Bastion 1 (the Bailey) | ✅ story played | ✅ story played |
| | **First visits** | | |
| 4 | Land of Dragons 1 (Mulan's missions, Shan-Yu) | ✅ story played | ✅ story played |
| 5 | Beast's Castle 1 (Thresholder, Beast, Shadow Stalker / Dark Thorn) | ✅ story played | ✅ story played |
| 6 | Olympus Coliseum 1 (Cerberus, Hades escape, Pete, Hydra) | ✅ story played | 🟡 partly |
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
| 21 | Agrabah 2 (Genie Jafar) | ✅ story played | ⬜ not tried |
| 22 | Halloween Town 2 (the Experiment) | ✅ story played | ⬜ not tried |
| 23 | Pride Lands 2 (Groundshaker) | ✅ story played | ⬜ not tried |
| 24 | Space Paranoids 2 (Sark and the MCP) | ✅ story played | ⬜ not tried |
| | **The end** | | |
| 25 | Twilight Town 3 (the Mansion's Nobodies) | ✅ story played | ⬜ not tried |
| 26 | Betwixt and Between (Axel) | ✅ story played | ⬜ not tried |
| 27 | The World That Never Was (Roxas, Xigbar, Luxord, Saïx) | ✅ story played | ⬜ not tried |
| 28 | Final fights | ✅ story played | ⬜ not tried |
| | **Optional** | | |
| — | Atlantica (songs) | 🟡 each player sings their own (5.27) | ⬜ not tried |
| — | World Map and Gummi Ship | 🟡 World Map works; Gummi missions are flown together, still rough (5.2) | 🟡 World Map and the first missions flown together |
| | **Data Organization (Final Mix, optional)** | | |
| — | Data Xemnas | ✅ played | ⬜ not tried |
| — | Data Xigbar | ✅ played | ⬜ not tried |
| — | Data Xaldin | ✅ played | ⬜ not tried |
| — | Data Vexen | ✅ played | ⬜ not tried |
| — | Data Lexaeus | ✅ played | ⬜ not tried |
| — | Data Zexion | 🟡 played; on one PC the second player's book menu doesn't work (1.382) | ⬜ not tried |
| — | Data Saïx | ✅ played | ⬜ not tried |
| — | Data Axel | ✅ played | ⬜ not tried |
| — | Data Demyx | ✅ played | ⬜ not tried |
| — | Data Luxord | ✅ played | ⬜ not tried |
| — | Data Marluxia | 🟡 played; his Absent Silhouette fight is fixed for two players, tested on one PC only (1.287) | ⬜ not tried |
| — | Data Larxene | ✅ played | ⬜ not tried |
| — | Data Roxas | ✅ played | ⬜ not tried |

## Saves
The title screen gets a **LOAD (CO-OP)** row under LOAD.

![The title screen with the LOAD (CO-OP) row](docs/images/title-load-coop.png)

- **LOAD (CO-OP)** loads and saves the co-op save file, `KHIIFM_WW.png` in `Documents\My Games\KINGDOM HEARTS HD 1.5+2.5 ReMIX\KH2 Coop`, and turns co-op on. If the file is missing, the game makes an empty one, so the first LOAD (CO-OP) shows an empty list. Saves from an older version (`KH2 Coop saves` next to the game's exe) are moved there by themselves; the old file stays as a backup.
- **NEW GAME** first asks for a Play Style. **Single Player** uses your normal Steam saves with the mod off; **Co-op** starts a new game in the co-op save file with co-op on.
- **LOAD** uses your normal Steam saves. The mod stays off, and the game plays as plain KH2.
- Co-op saves never contain the second Sora, so they load like any other save. Playing in co-op never writes your normal saves.
- The co-op save file holds 98 saves, not 99 (99 in a new file). Once it's full, saving into an empty slot shows the game's own 'Failed to save' message; save over a slot instead.

## Playing a session
> **No public download yet.** The Alpha (`0.1.0`) is being tested by two players. Its package holds none of the game's files: Roxas's model, Sora's motion files and the co-op labels are made on each player's PC, at the game's first start, from their own copy of the game. A public release, through OpenKH's Mods Manager, comes later.

### What you need (both PCs)
- Kingdom Hearts HD 1.5+2.5 ReMIX on Steam, up to date (the Steam release; not the Epic one).
- [OpenKH](https://github.com/OpenKH/OpenKh) Mods Manager, set up for KH2: the game's files extracted in its setup wizard, with "Skip Extracting Remastered Files" not ticked, and Panacea installed. 2 GB free on that drive (about 250 MB stay in use).
- The same KH2 mods as the host for anything that changes rooms or scripts. Texture and voice mods don't matter.
- A way to connect: each other on Steam's friends list, or a shared Radmin VPN network or LAN.
- The KH2 Coop package, `KH2-Coop.zip`, the same for both players.

### For the host: building the mod
Only needed to change the mod. `dotnet run --project tools/make_roxas` (the .NET 8 SDK) makes Roxas's files on their own, for the benches that compare them. `py tools/deploy.py` builds the DLL (Visual Studio 2022 Build Tools with CMake, and Python 3) and installs it into the host's OpenKH folder, together with the files made from the game, as a player's first start makes them (`tools/make_roxas/Prepare.cs`). `py tools/package_friend.py` then makes the package, `dist/KH2-Coop.zip`, the same for both players; its `INSTALL.txt` has the mod's version (`kModVersion` in `src/dll/common.hpp`) and build. These tools use the developer's install folders, written at the top of `tools/deploy.py`, `tools/make_roxas/Program.cs` and `tools/launch_pair.py`: edit them for another PC.

### Install (each new build)
1. In Mods Manager, with Kingdom Hearts II chosen, click the green **+**, then **Select and install Mod Archive**, and pick `KH2-Coop.zip`. Don't unpack it, and keep its name: a `KH2-Coop (1).zip` installs the mod a second time. For an update it asks whether to overwrite: **Yes**.
2. Tick **KH2 Coop**, leave it at the **top** of the list, and click **Build**. A PC that skips the Build keeps running the old version, or no mod at all, and the two games don't see each other.

There is nothing else to copy: the connection and the shared settings, `kh2coop.ini`, are in the mod. Both PCs need the same build of the mod: builds that differ ignore each other.

**The first start** makes the files that hold something of the game (Roxas, the co-op labels, two motions) from your own copy: the game's own INFORMATION box shows how far it is, before the opening logos, for about 20 seconds, and then the game goes on by itself. It comes back after an update of the mod, or after a Build with other texture mods. If something is missing, the box says what to do and the game closes.

### Start a session
1. **Start the game** from Steam (**Play**) or Mods Manager (**Build & Run**). Never open the game's .exe directly: the mod uses the game's own Steam connection, which only starts that way, and the game closes at once.
2. **The host first:** pick **LOAD (CO-OP)** on the title screen and load a save, or **NEW GAME** with Play Style **Co-op** (see [Saves](#saves)). Whoever starts co-op without joining anyone is the host and plays Sora.
3. **The second player joins,** and plays Roxas:
   - Over Steam: still on the title screen, open the Steam overlay (Shift+Tab), find the host in the friends list and click **Join Game**, or accept the host's **Invite to Game**. Then pick **LOAD (CO-OP)** and load a save. Only the first friend who joins gets in.
   - Over Radmin VPN or LAN (`PEER=local`): nothing to click. The PC with the host's address in `LOCAL_IP` is the second player; the host leaves that line empty. The first time, if Windows Firewall asks, click **Allow** with both Private and Public ticked (Radmin VPN counts as Public). Both PCs need the same `JOIN_CODE` in `kh2coop.ini` (below): without it, or with another one, nobody gets in.

   Each player keeps their own progress: level, items, Keyblades, abilities. The story follows the host's save. A second player's save that is behind is caught up by itself; one that is ahead shows a screen to pick **Continue Playing** (the host's story) or **Load**.

   Who hosts holds until the game is closed. To swap roles, both close the game and start again.
4. The other player appears next to you (the host as Sora, the second player as Roxas), with their own health gauge. From here the host's game leads: rooms, enemies and cutscenes follow it.

`kh2coop.ini` holds the connection, the same on both PCs except `LOCAL_IP`. Over Steam it needs no change. It's in `<OpenKH folder>\mods\kh2\KH2-Coop`: after a change there, click **Build**. An update replaces it.

```ini
PEER=steam
; the host's SteamID64 (connect straight to that account); empty = wait for Join Game/invites
STEAM_ID=<SteamID64>
; the host's Local/LAN IP (port 27701 unless written as ip:port), used with PEER=local; empty on the host's PC
LOCAL_IP=<host Local IP>
; with PEER=local: a code you two agree on, the same on both PCs, 6 characters or more; not needed over Steam
JOIN_CODE=<your code>
```

### If something goes wrong
- **Mods Manager says *mod.yml is missing*:** this repository doesn't install by its name. Use `KH2-Coop.zip`, as in Install step 1, not GitHub's "Source code" zip.
- **No LOAD (CO-OP) label on the title screen:** check that Panacea is installed, that KH2 Coop is ticked and at the top of Mods Manager's list, then click **Build**.
- **The game closes right after starting:** it was started from its .exe. Start it from Steam or Mods Manager.
- **The game window stays black for up to a minute at start:** seen once, on the first starts right after a Mods Manager Build. Wait; the later starts were normal.
- **LOAD (CO-OP) does nothing:** the co-op save file is damaged or comes from another Steam account. Put your own backup in its place, or move it out of the `KH2 Coop` folder in Documents to start with an empty list.
- **The other player never appears:** press F3 on both PCs, it names the reason. Both need the same build of the mod (installed and **Built**) and to be in LOAD (CO-OP). Over Steam, the second player uses Join Game on the title screen, before loading: loading first makes that PC a host too. If the INFO bar says *Restart the game to join as the Client*, close the game and start again. Over Radmin VPN or LAN, check `LOCAL_IP`, the firewall, and that `JOIN_CODE` is the same on both PCs (a new package's `kh2coop.ini` has it empty).
- **The second player shows as Sora, not Roxas:** Roxas's files didn't get into the game: click **Build** again, and check that KH2's game files were extracted in Mods Manager (its setup wizard). After a Build that worked, the log's `twin list:` line has the same number twice (`66 pairs in the DLL, 66 twin rows in the table`).
- **The INFO bar says *The other PC has a different mod version.*** Put the same package on both PCs and click **Build** on both. F3 shows each one's version.
- **The INFO bar says *Settings differ between the two PCs.*** (the log: `SETTINGS DIFFER`): both `kh2coop.ini` files must come from the same package. One left next to the game's exe by a test version wins over the mod's: delete it.
- **In Gummi missions, a weapon's glow floats behind your ship:** the game itself does this at 120 FPS on fast routes, with or without the mod. Set 60 FPS in the game's settings if it bothers you.
- **The connection drops** (a game closes or crashes, or the network goes): after 3 seconds, the other game pauses on a **Connection lost. Reconnecting...** screen. Leave it open to wait; when the other player loads LOAD (CO-OP) again, co-op resumes by itself. Or pick the choices offered.

**Achievements:** Steam achievements are blocked while co-op is on. `ACHIEVEMENTS=1` in `kh2coop_player.ini` allows them on that PC.

**After a session:** You may use the `Send logs.bat` in the mod's folder, which zips that PC's logs of the last 12 hours onto the Desktop.

## Exceptions to general rules
Places where co-op breaks one of its own general rules on purpose (the rules: [`docs/DECISIONS.md`](docs/DECISIONS.md#exceptions-to-the-general-rules)).
- Timeless River, Pete's last fight: his camera at each scenery change plays in both games, not only for the player it aims at.
- Timeless River, the scaffold: it launches whichever player rides it, and both players can Air Slash at once instead of the first press winning.
- The Land of Dragons' tornado and Twilight Town's skateboards: each runs in its rider's own game instead of the host's, and a skateboard takes one rider at a time.
- Port Royal, the burning barrels: the second player's throw runs in the host's game, not in the thrower's own.
- Port Royal, the Grim Reaper: a fourth medal counter shows Roxas's medals below Sora's, in both games.
- Christmas Town, Oogie Boogie: a belt jump no longer cancels his fall, escape, or return, which only a second player's jump can reach.
- The Land of Dragons, Storm Rider: Hang On will work for both players at once (to be made; for now one player at a time).
- The Summit, the Great Maw, Pride Lands' Peak, Disney Castle's Audience Chamber and the Underdrome: their enemy crowds ignore the room's enemy limit, up to about 59 fighters (the Summit and the Great Maw tried on two PCs).
- Pride Lands, Groundshaker: both players go through its opening grab together and can climb onto its back at once.
- The World That Never Was, Armored Xemnas II's buildings: the shield-breaking RC goes to the player the building carried, not the nearer one.
- The World That Never Was, Roxas (story and Data): while one player has his Keyblades he goes only for that player, not for the nearer one, until he takes them back.
- Hollow Bastion's Dark Depths, Sephiroth's opening RC: both players can block at once, each with their own block animation; his camera pan and the block's flash play in each held player's game, as in one-player play (tested on the bench).
- Final Xemnas and Data Xemnas: he always goes for the host's Sora, not the nearer player; his grab hands the player's part to Riku, so the host plays Riku while the other player fights on.
- Final Xemnas and Data Xemnas: both players can use Reversal at once, each against the attack aimed at them.
- Final Xemnas's cylinders: both players make each cylinder's jump together, not only the one who pressed.
- Final Xemnas's desperation move: a downed player gets up at once to take part, and neither Sora can drop below 1 HP in it.
- Luxord, story and Data: his desperation move's arena change, with its cards and attacks, plays its camera in both games (built, not seen in play yet).
- Xigbar, story and Data: his sniper phase (cameras, scope view and overlay) plays in both games, so both players see where he aims.
- Xaldin, story and Data: each player earns and spends their own Jumps with their own Learns (the game keeps one count, for one player); one Jump at a time.
- Twilight Town (the prologue), the Struggle weapons and the Dream Weapons: each player keeps their own pick, so the two players can follow different ability paths (the Dream Weapons on two PCs; the Struggle weapons not tried yet).
- The Mushroom XIII challenges: they start once both players talk to the same Mushroom, with one score for both and a record in each save. The last Mushroom is each player's own (tested on the bench).

## Videos
**Steam connection and gameplay** (October 11, 2026). Two PCs, host on the left, client on the right; the client joins through the Steam overlay. Combat and the downed/revive animation ([higher quality](https://www.youtube.com/watch?v=IJ1MecbHULk)).

https://github.com/user-attachments/assets/7729c35f-9265-43c8-bd39-6e0143e6bd12

**Cinematics** (October 11, 2026). A 'Twin Sora' follows Sora in every cutscene that has him; close-ups show one Sora. Since then the twin is the other player as they look: Roxas in the host's game, Sora in the second player's. `CUTSCENE_TWIN=0` in `kh2coop_player.ini` turns it off.

https://github.com/user-attachments/assets/e788f2e3-3344-443e-82d8-c7cf5cf82415

**Mickey revival** (October 19, 2026). Both players roll a hidden number; if both pass the game's threshold, the higher roll plays Mickey. Mickey revives both players; if he drops to 1 HP, the partner gets up after 30 seconds or when healed. Mickey now shows in both games: [newer showcase](https://www.youtube.com/watch?v=tjANTo3i8uo).

https://github.com/user-attachments/assets/8653698c-f2cf-47c4-8a69-19c07efb3160

More on YouTube: [Twilight Town, Hollow Bastion and the Land of Dragons](https://www.youtube.com/watch?v=6iT6TXw1hiA) · [the 1000 Heartless](https://www.youtube.com/watch?v=f6fQo1BueY4) · [Data bosses](https://www.youtube.com/watch?v=IGRquHWYWyY).

## Layout
- `src/dll/`: the C++ DLL. OpenKH Panacea loads it from the OpenKH mod in `openkh_mod/`. Hooks use MinHook.
- `tools/`: Python helpers for building, launching test copies, packaging, and research; `tools/make_roxas/` (.NET) makes every file that holds something of the game (Roxas, the motion files, the labels) from the game's own files, on the players' PCs too. `tools/scene_editor/` (.NET) places characters by hand in cutscenes, without the game.
- Settings: `kh2coop.ini` (shared, must match on both PCs; also holds the connection, `PEER`) and `kh2coop_player.ini` (personal, written by the DLL with defaults on first start; `DEV_LOGS=0` there turns the test logs off; `COPY_HUD_DRIVE=1` shows the other Sora's Drive number by its party face, a test look that is off by default).
- `start_host.bat`: starts the host's game; `CONNECT=steam` or `CONNECT=local` picks how the second player connects.
- `start_pair.bat`: two copies of the game on one PC with two controllers, for testing; its **Warp key** window picks any room or fight and the Delete key warps both games there.
- Documents: [`TODO.md`](TODO.md) (the plan and what's left), [`docs/SECOND_RUN.md`](docs/SECOND_RUN.md) (what to look at in the second story run), [`MODLOG.md`](MODLOG.md) (the development diary), [`VERIFIED_OFFSETS.md`](VERIFIED_OFFSETS.md) (addresses, structures and game rules found on the Steam build), [`docs/DECISIONS.md`](docs/DECISIONS.md) (the co-op rules), [`docs/CRASH_RISK_REVIEW.md`](docs/CRASH_RISK_REVIEW.md) (where the DLL can crash the game), [`docs/FILE_HEAP.md`](docs/FILE_HEAP.md) (the game's file heap), [`docs/EFFECT_SYNC_PLAN.md`](docs/EFFECT_SYNC_PLAN.md) (particles in the other game), [`docs/GUMMI_COOP.md`](docs/GUMMI_COOP.md) (flying together), [`MODDING_PLAN.md`](MODDING_PLAN.md) (the original plan).

## License
Copyright (C) 2026 TCM-Murray

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see [`LICENSE`](LICENSE) for details. SPDX: `GPL-3.0-or-later`.

Third-party code: [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause), downloaded at build time. The package's `prepare` folder holds libraries of [OpenKH](https://github.com/OpenKH/OpenKh) and [ImageSharp](https://github.com/SixLabors/ImageSharp) 2.1.7 (Apache-2.0), [Xe.BinaryMapper](https://github.com/Xeeynamo/Xe.BinaryMapper) and [YamlDotNet](https://github.com/aaubry/YamlDotNet) (MIT); their licenses are in `openkh_mod/licenses`.

## Credits
- **[Volpestyle/kh2-multiplayer](https://github.com/Volpestyle/kh2-multiplayer)** (GPL-3.0-or-later): this project uses their documentation and research (pointer maps, hook points, input, enemy and save-guard notes) as leads; every address taken from it is re-checked on our build before use (`VERIFIED_OFFSETS.md`).
- **[OpenKH](https://github.com/OpenKH/OpenKh)**: Panacea loads the mod's DLL and Mods Manager installs the mod (Roxas's rows through its object-table patch); its libraries read and write the game's models and tables in `tools/make_roxas`, and its documentation and file-format code (e.g., the event script layout) are used as references.
- **[Expert595/kh2-multiplayer](https://github.com/Expert595/kh2-multiplayer)** and the KH2 Lua library: a few addresses used as leads.
- **[Julumisan/kh-pc-save-transfer](https://github.com/Julumisan/kh-pc-save-transfer)** (MIT): recommended to the second player for moving the host's save between Steam accounts; not included in this repository.

Kingdom Hearts and Kingdom Hearts II are the property of Square Enix and Disney. This is an unofficial fan project, not affiliated with or endorsed by them. The repository contains no game files; you need your own copy of the game.

Developed with the help of Claude (Anthropic).
