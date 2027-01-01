# Kingdom Hearts II Co-op Multiplayer

Online two-player co-op for Kingdom Hearts II Final Mix (PC, Steam). The host plays Sora and the second player (the Client, in the game's own messages) plays Roxas, each in their own game, and each sees the other in the party alongside Donald and Goofy. The host's game owns the rooms and enemies; the second game follows it.

**Status: Alpha, version `0.1.2`.** Our second playthrough has reached the 1000 Heartless in Hollow Bastion. An internal `0.1.3` with 45 more fixes is being tested, and comes out once they have worked on two PCs. Expect bugs, and save often.

**[Download](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer/releases)** · [Install and play](#install-and-play) · [What doesn't work yet](#what-doesnt-yet) · [Videos](#videos)

[![Kingdom Hearts II Online Co-op, the Alpha's video](https://img.youtube.com/vi/CKF7KRGa4OE/maxresdefault.jpg)](https://www.youtube.com/watch?v=CKF7KRGa4OE)

*The Alpha's video, 1:47. It contains flashing lights.*

## What works
- Two PCs linked over Steam (Join Game or an invite) or a LAN / VPN address, with a **Connection lost** screen, Continue Alone, and rejoining. Co-op saves are kept apart from your normal saves (see [Saves](#saves)).
- Rooms, loading screens, cutscenes, and the World Map in sync.
- Shared enemies and bosses: the second game copies the host's ('one brain') and boss HP bars, missions, timers, and gauges follow the host's game.
- The other player has their own Party HUD with gauges (live HP and MP), a status box and model in the pause menu, with their own level and stats.
- The other player's character moves as they do: the same motion blends and the same idle and run poses, and in story cutscenes holding that player's own Keyblade. Their spells, Limits and Drive Forms show with their models, motions and attack effects, and so do the world costumes (lion, retro, Halloween).
- The second player plays as Roxas in both games, with Sora's moves and stats: the Drive Forms in their own colours (Limit and Anti Form keep his normal ones), the costume worlds, Pride Lands' lion (in Atlantica and on rides he still looks like Sora), cutscenes and close-ups, the HUD portrait and his battle voice. The host stays Sora. Roxas is built from the game's own model (no community model).
- The INFO bar says when the other player joins or comes back, when the two PCs' shared settings differ, and when the other PC has a different version of the mod.
- Downed state and revives, and Mickey's rescue in co-op: one roll for both players, Mickey on both screens, either player can be the one who plays him.
- Companions leave and come back on both screens for Limits, Drive Forms, and summons; their KO, HP, MP, effects, and the weapons they hold in a fight follow the host's game.
- Most RCs (reaction commands) work for both players. An RC that grabs a player is for one player at a time, and its camera shows only on that player's screen.
- HP, MP, and drive orbs drop for both players, once each, and each player picks up their own. 
- Opened chests and collected Puzzle Pieces count for both players, whoever got them.
- Abilities like Second Chance and Once More, including other level-up mechanics like the Drive Form level-ups.
- Donald's, Goofy's and world companions' weapons, armor, accessories, equipped abilities and customization settings are one set shared by both players: either player equips them from their own Start menu, one player at a time, and a piece taken off goes to the bag of whoever takes it off.
- Gummi Ship missions: Separate ships with their respective Teeny Ships, and rewards are also shared. Score remains individual.
  
## What doesn't yet
- Atlantica: each player sings their own song and doesn't see the other's presses; the host's result decides for both. Pauses, Retry and endings stay together (tested with two copies of the game on one PC). The plan for one shared song is in [`docs/ATLANTICA_COOP.md`](docs/ATLANTICA_COOP.md).
- On rides the second player still looks like Sora, in both games: Agrabah's carpet (the Genie Jafar fight too), the Light Cycle, the last ship fight before Final Xemnas, and "A Windsday Tale" in the 100 Acre Wood. Planned for after the Alpha.
- That last ship fight is little tested for the second player. It now has its own bike and its shots hurt the Heartless there, but nobody has yet seen them hurt the dragon, or played the fight to its end that way.
- A Gummi mission can start a second or two later for the second player; some enemies the host destroys then stay on their screen.
- Both players can't be in the same Drive Form, and only some go together: Valor with Wisdom, or Limit Form with any other. The game refuses the rest on purpose.
- Some special parts of a few bosses, mostly the Data Organization, work for the host only or look different for the second player.
- Some particles are still missing in the second player's game, like a few Limits' effects.
- Many more untested world events.
- Open [`TODO.md`](TODO.md) stuff.

## Install and play
In this part, the **Host** is the player whose game leads, as Sora; the **Client** joins them, as Roxas.

### What you need (both PCs)
- Kingdom Hearts HD 1.5+2.5 ReMIX on Steam, up to date (not the Epic version).
- [OpenKH](https://github.com/OpenKH/OpenKh/releases) Mods Manager, set up for KH2 on PC (Steam) as in [its guide](https://github.com/OpenKH/OpenKh/blob/master/docs/tool/GUI.ModsManager/index.md): the game's files extracted in its setup wizard, with "Skip Extracting Remastered Files" **not** ticked, and Panacea installed.
- Free space on the drive OpenKH is on: about 45 GB if KH2's files aren't extracted yet, 2 GB if they are. The mod itself keeps about 250 MB.
- The same KH2 mods as the other player, if they change rooms, scripts or enemies. Texture and voice mods may differ. Mods that change Sora's or the Keyblade's own moves don't work with this one: it puts its own there.
- Each other on your Steam friends list, or a shared Radmin VPN or local network.

### Install or update (both PCs)
1. Download `KH2-Coop.zip` from the [releases page](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer/releases). Don't unpack it. If your browser called it `KH2-Coop (1).zip`, rename it to `KH2-Coop.zip`, or you get the mod twice.
2. In Mods Manager, with Kingdom Hearts II chosen, click the green **+**, then **Select and install Mod Archive or Lua Script**, and pick the zip. For an update it asks whether to overwrite: **Yes** (without Steam, note your `PEER`, `LOCAL_IP` and `JOIN_CODE` lines first: it replaces them).
3. Tick **KH2 Coop**, leave it at the **top** of the list, then open the **Mod Loader** menu and click **Build Only** (just **Build** in the rest of this page).

Both PCs need the same version, and both have to click Build: otherwise the two games don't connect.

**The first start takes a little longer.** The download holds none of the game's files, so the mod makes the ones it needs (Roxas, the co-op labels, two motions) from your own copy. A box before the opening logos shows how far it is, for about 20 seconds. It comes back after an update, or after a change of texture mods. If something is missing, the box says what to do.

### Play together
Over Radmin VPN or a local network, do [this part](#without-steam-radmin-vpn-or-a-local-network) first; it replaces step 3.

1. **Both:** start KH2 from Steam (**Play**) or from Mods Manager (**Mod Loader** > **Run Only**), never by opening the game's .exe.
2. **Host:** pick **LOAD (CO-OP)** and load a save, or **NEW GAME** with Play Style **Co-op** the first time.
3. **Client:** once the Host is in their game, and still on the title screen, open the Steam overlay (Shift+Tab), find the Host in the friends list and click **Join Game** (or accept their **Invite to Game**). Then pick **LOAD (CO-OP)** or a Co-op **NEW GAME**.
4. You appear next to each other. From here the Host's game leads: rooms, enemies and cutscenes follow it.

- **Progress:** each player keeps their own level, items, Keyblades and abilities. The story follows the Host's save: a Client's save that is behind catches up by itself, and one that is ahead shows a choice between **Continue Playing** (the Host's story replaces yours, so save in another slot to keep your old one) and **Load** (pick another save).
- **Swapping roles:** who hosts holds until the game is closed. To swap, both close the game and start again. Without Steam, also swap `LOCAL_IP`: empty on the new Host's PC, the new Host's address on the other, and **Build** on both.
- **F3** shows the connection, your version and build number, and what is missing. It calls the Client FRIEND.
- **Your own settings** (seconds you stay down, Steam achievements, logs) are in `kh2coop_player.ini`, next to the game's .exe; updates never touch it. Steam achievements are blocked in co-op unless you set `ACHIEVEMENTS=1` there.

### Without Steam: Radmin VPN or a local network
Both open `kh2coop.ini` in `<OpenKH folder>\mods\kh2\KH2-Coop` with Notepad, change these lines, and click **Build** in Mods Manager:

```ini
PEER=local
; only on the Client's PC: the Host's address. Empty on the Host's PC
LOCAL_IP=<Host's IP>
; the same on both PCs: a code you two agree on in private, 6 characters or more
JOIN_CODE=<your code>
```

There is no Join Game here: once the Host is in their game, the Client picks **LOAD (CO-OP)**, or **NEW GAME** with Play Style **Co-op** the first time. If Windows Firewall asks, click **Allow** with both Private and Public ticked. An update replaces `kh2coop.ini`, so note these lines down.

### If something goes wrong
- **Mods Manager says *mod.yml is missing*:** this repository doesn't install by its name yet (planned). Use `KH2-Coop.zip`, as in [Install](#install-or-update-both-pcs), not GitHub's "Source code" zip.
- **No LOAD (CO-OP) label on the title screen:** check that Panacea is installed, that KH2 Coop is ticked and at the top of Mods Manager's list, then click **Build**.
- **The game closes right after starting:** it was started from its .exe. Start it from Steam or Mods Manager.
- **LOAD (CO-OP) says the co-op save can't be used:** the file is damaged or comes from another Steam account. Put the backup it names, or your own, in its place, or move it out of the `KH2 Coop` folder in Documents to start with an empty list.
- **The other player never appears:** press F3 on both PCs, it names the reason. Most often one PC has another version or skipped the **Build**. Over Steam, the Client uses Join Game on the title screen, before loading a save: loading first makes that PC a Host too. If the INFO bar says *Restart the game to join as the Client*, close the game and start again. Over Radmin VPN or a local network, check `LOCAL_IP`, the firewall, and that `JOIN_CODE` is the same on both PCs (an update leaves it empty).
- **The Client shows as Sora, not Roxas:** Roxas's files didn't get into the game. Click **Build** again, and check that KH2's game files were extracted in Mods Manager's setup wizard.
- **The INFO bar says *The other PC has a different mod version.*** Install the same `KH2-Coop.zip` on both PCs and click **Build** on both. F3 then shows both build numbers.
- **The INFO bar says *Settings differ between the two PCs.*** Install the same `KH2-Coop.zip` on both PCs. If there is a `kh2coop.ini` next to the game's .exe, delete it: it wins over the mod's own.
- **In Gummi missions, a weapon's glow floats behind your ship:** the game itself does this at 120 FPS on fast routes, with or without the mod. Set 60 FPS in the game's settings if it bothers you.
- **The connection drops** (a game closes or crashes, or the network goes): after 3 seconds, the other game pauses on a **Connection lost. Reconnecting...** screen. Leave it open to wait: once the other player is back through LOAD (CO-OP), co-op resumes by itself (in a boss fight, a Client who comes back waits outside until the next try or the end of the fight). **Over Steam, a Client who restarted the game must use Join Game again first,** on the title screen. Or pick one of the choices offered.

### Reporting a problem
Open an [issue](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer/issues): what happened, in which room, whether it was the Host or the Client, and the build number F3 shows. `Send logs.bat`, in `<OpenKH folder>\mods\kh2\KH2-Coop`, zips the last 12 hours' logs onto your Desktop. Run it before the next Build, which deletes them. **Don't post that zip in public:** it holds both players' Steam names and IDs, your Windows user name and, without Steam, IP addresses. Say in the issue that you have it, and you'll be told how to send it privately.

## Saves
The title screen gets a **LOAD (CO-OP)** row under LOAD.

![The title screen with the LOAD (CO-OP) row](docs/images/title-load-coop.png)

- **LOAD (CO-OP)** loads and saves the co-op save file, `KHIIFM_WW.png` in `Documents\My Games\KINGDOM HEARTS HD 1.5+2.5 ReMIX\KH2 Coop`, and turns co-op on. If the file is missing, the game makes an empty one, so the first LOAD (CO-OP) shows an empty list. From version 0.1.1 on, the saves as they were before you last started the game and saved stay beside it as `KHIIFM_WW.bak`; to go back to them, close the game, delete the `.png` and give the `.bak` its name. Still copy the file somewhere else now and then. Saves from an older version (`KH2 Coop saves` next to the game's exe) are moved there by themselves; the old file stays as a backup.
- **NEW GAME** first asks for a Play Style. **Single Player** uses your normal Steam saves with the mod off; **Co-op** starts a new game in the co-op save file with co-op on.
- **LOAD** uses your normal Steam saves. The mod stays off, and the game plays as plain KH2, except that LOAD (CO-OP) takes THEATER's place on the title screen. To use Theater, untick KH2 Coop in Mods Manager and Build.
- Co-op saves never contain the second Sora, so they load like any other save. Playing in co-op never writes your normal saves.
- The co-op save file holds 99 saves. Once it's full, saving into an empty slot shows the game's own 'Failed to save' message; save over a slot instead.

## Progress
**Progress: about 80%** of the plan in [`TODO.md`](TODO.md), counting P0 items three times, P1 twice, P2 once and a built-but-untested item as half (re-checked 2026-12-31).

| `TODO.md` items | Done | Built, not 2 PC tested | Open |
|---|---|---|---|
| P0 (blocks the start-to-finish run) | 90 | 16 | 0 |
| P1 (changes what happens) | 278 | 119 | 18 |
| P2 (looks or sounds, or rare) | 110 | 66 | 74 |

### Route checklist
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
| 6 | Olympus Coliseum 1 (Cerberus, Hades escape, Pete, Hydra) | ✅ story played | ✅ story played |
| 7 | Disney Castle (Minnie's escort) | ✅ story played | ✅ story played |
| 8 | Timeless River (the Windows of Time, Pete) | ✅ story played | ✅ story played |
| 9 | Port Royal 1 (Barbossa) | ✅ story played | ✅ story played |
| 10 | Agrabah 1 (Volcanic Lord and Blizzard Lord) | ✅ story played | ✅ story played |
| 11 | Halloween Town 1 (Prison Keeper, Oogie Boogie) | ✅ story played | ✅ story played |
| 12 | Pride Lands 1 (Sora is a lion; Scar) | ✅ story played | ✅ story played |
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
| — | World Map and Gummi Ship | 🟡 World Map works; Gummi missions flown together, but rough | ✅ Gummi Ship Missions work, but one can start late for the Client (5.64). |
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

## Videos
**Steam connection and gameplay** (October 11, 2026). Two PCs, host on the left, client on the right; the client joins through the Steam overlay. Combat and the downed/revive animation ([higher quality](https://www.youtube.com/watch?v=IJ1MecbHULk)).

https://github.com/user-attachments/assets/7729c35f-9265-43c8-bd39-6e0143e6bd12

**Cinematics** (October 11, 2026). A 'Twin Sora' follows Sora in every cutscene that has him; close-ups show one Sora. Since then the twin is the other player as they look: Roxas in the host's game, Sora in the second player's. `CUTSCENE_TWIN=0` in `kh2coop_player.ini` turns it off.

https://github.com/user-attachments/assets/e788f2e3-3344-443e-82d8-c7cf5cf82415

**Mickey revival** (October 19, 2026). Both players roll a hidden number; if both pass the game's threshold, the higher roll plays Mickey. Mickey revives both players; if he drops to 1 HP, the partner gets up after 30 seconds or when healed. Mickey now shows in both games: [newer showcase](https://www.youtube.com/watch?v=tjANTo3i8uo).

https://github.com/user-attachments/assets/8653698c-f2cf-47c4-8a69-19c07efb3160

More on YouTube: [Twilight Town, Hollow Bastion and the Land of Dragons](https://www.youtube.com/watch?v=6iT6TXw1hiA) · [the 1000 Heartless](https://www.youtube.com/watch?v=f6fQo1BueY4) · [Data bosses](https://www.youtube.com/watch?v=IGRquHWYWyY).

## For developers
- `src/dll/`: the C++ DLL. OpenKH Panacea loads it from the OpenKH mod in `openkh_mod/`. Hooks use MinHook.
- `tools/`: Python helpers for building, launching test copies, packaging, and research; `tools/make_roxas/` (.NET) makes every file that holds something of the game (Roxas, the motion files, the labels) from the game's own files, on the players' PCs too. `tools/scene_editor/` (.NET) places characters by hand in cutscenes, without the game.
- Settings: `kh2coop.ini` (shared, must match on both PCs; also holds the connection, `PEER`) and `kh2coop_player.ini` (personal, written by the DLL with defaults on first start; `DEV_LOGS=0` there turns the test logs off; `COPY_HUD_DRIVE=1` shows the other Sora's Drive number by its party face, a test look that is off by default).
- `start_host.bat`: starts the host's game; `CONNECT=steam` or `CONNECT=local` picks how the second player connects.
- `start_pair.bat`: two copies of the game on one PC with two controllers, for testing; its **Warp key** window picks any room or fight and the Delete key warps both games there.
- Documents: [`TODO.md`](TODO.md) (the plan and what's left), [`docs/SECOND_RUN.md`](docs/SECOND_RUN.md) (what to look at in the second story run), [`MODLOG.md`](MODLOG.md) (the development diary), [`VERIFIED_OFFSETS.md`](VERIFIED_OFFSETS.md) (addresses, structures and game rules found on the Steam build), [`docs/DECISIONS.md`](docs/DECISIONS.md) (the co-op rules), [`docs/CRASH_RISK_REVIEW.md`](docs/CRASH_RISK_REVIEW.md) (where the DLL can crash the game), [`docs/FILE_HEAP.md`](docs/FILE_HEAP.md) (the game's file heap), [`docs/EFFECT_SYNC_PLAN.md`](docs/EFFECT_SYNC_PLAN.md) (particles in the other game), [`docs/GUMMI_COOP.md`](docs/GUMMI_COOP.md) (flying together), [`MODDING_PLAN.md`](MODDING_PLAN.md) (the original plan).

### Building the mod
Only needed to change it. `dotnet run --project tools/make_roxas` (the .NET 8 SDK) makes Roxas's files on their own, for the benches that compare them. `py tools/deploy.py` builds the DLL (Visual Studio 2022 Build Tools with CMake, and Python 3) and installs it into the host's OpenKH folder, together with the files made from the game, as a player's first start makes them (`tools/make_roxas/Prepare.cs`). `py tools/package_friend.py` then makes the package, `dist/KH2-Coop.zip`, the same for both players; its `INSTALL.txt` has the mod's version (`kModVersion` in `src/dll/common.hpp`) and build. These tools use the developer's install folders, written at the top of `tools/deploy.py`, `tools/make_roxas/Program.cs` and `tools/launch_pair.py`: edit them for another PC.

## License
Copyright (C) 2026 TCM-Murray

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see [`LICENSE`](LICENSE) for details. SPDX: `GPL-3.0-or-later`.

Third-party code: [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause), downloaded at build time. The package's `prepare` folder holds libraries of [OpenKH](https://github.com/OpenKH/OpenKh) and [ImageSharp](https://github.com/SixLabors/ImageSharp) 2.1.7 (Apache-2.0), [Xe.BinaryMapper](https://github.com/Xeeynamo/Xe.BinaryMapper) and [YamlDotNet](https://github.com/aaubry/YamlDotNet) (MIT); their licenses are in `openkh_mod/licenses`.

## Credits
- **[Volpestyle/kh2-multiplayer](https://github.com/Volpestyle/kh2-multiplayer)** (GPL-3.0-or-later): this project uses their documentation and research (pointer maps, hook points, input, enemy and save-guard notes) as leads; every address taken from it is re-checked on our build before use (`VERIFIED_OFFSETS.md`).
- **[OpenKH](https://github.com/OpenKH/OpenKh)**: Panacea loads the mod's DLL and Mods Manager installs the mod (Roxas's rows through its object-table patch); its libraries read and write the game's models and tables in `tools/make_roxas`, and its documentation and file-format code (e.g., the event script layout) are used as references.
- **[Expert595/kh2-multiplayer](https://github.com/Expert595/kh2-multiplayer)** and the KH2 Lua library: a few addresses used as leads.
- **[Julumisan/kh-pc-save-transfer](https://github.com/Julumisan/kh-pc-save-transfer)** (MIT): recommended to the second player for moving the host's save between Steam accounts; not included in this repository.
- **[A collection of save points for the PC version](https://www.reddit.com/r/KingdomHearts/comments/plwisw/ive_created_a_collection_of_save_points_pc/)**, shared on r/KingdomHearts: our test benches start from some of its saves; none are included in this repository.

Kingdom Hearts and Kingdom Hearts II are the property of Square Enix and Disney. This is an unofficial fan project, not affiliated with or endorsed by them. The repository contains no game files; you need your own copy of the game.

Developed with the help of Claude (Anthropic).
