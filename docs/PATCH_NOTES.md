# Patch notes of the next public version

The text for the next GitHub release, kept ready to post. It is `0.1.2` for now, internal: not released yet. The notes of a released version are on its [release page](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer/releases).

**Keeping it up to date**
- A fix gets its line here when it's built, and loses it if the fix is taken out. 'New in this version' in the zip's `INSTALL.txt` (`tools/package_friend.py`) is the short form of this list.
- One line per fix, in game terms, in the present tense: **Subject:** No longer / Now ..., with the cause where it's known. Crashes and freezes come first, under their own heading.
- The hidden mark after each line says its `TODO.md` number and how it was tested: `bench` (two copies of the game on one PC) or `two PCs` with the date. The 'Tested' paragraph is written from those marks.
- On release day: fill in `{VERSION}`, `{BUILD}` and `{SHA256}`, write the 'Tested' paragraph, and post everything below the line. Once it's out, empty the list for the next version.

---

**A fix release for the Alpha:** what two players found while playing the story. Both players need this version: it doesn't connect to 0.1.1.

These fixes were tested with two copies of the game on one PC. <!-- on release day: name the ones two players saw on two PCs -->

## Story
- **Skipped scenes:** When the Host skips a scene, the Client no longer misses what the next room gives, like the "joined the party" window or an item. The Host's progress was copied over too early. <!-- 1.485, bench -->

## Chests
- **Abilities in chests (randomizers):** When one player opens a chest with an ability in it, the other now learns it too. Before, they saw the "obtained" window but got a Potion. Abilities missed before this version don't come back. Playing with a randomizer isn't officially supported yet. <!-- 1.488, bench; GitHub issue 10 -->

## Fights
- **Blocking:** Every block by the Client now shows its spark in both games and pushes them back. With the delay between the two games, some blocks had no spark and others no push. <!-- 1.489, bench -->
- **Victory camera:** Now shows the same fighter first in both games: the one who landed the last hit. <!-- 1.487, bench -->
- **Barbossa:** The Client's lock-on goes back to its usual reach when the darkness around the arena ends. <!-- 1.486, bench -->
- **Genie Jafar:** The Client's lock-on now reaches as far as the Host's. <!-- 1.486, bench -->
- **Return Fire (pirates in Port Royal):** The Client no longer seems to fall on the Host's screen as it ends. <!-- 1.484, bench, with a person playing the Client -->
- **Pete in Timeless River:** The Client no longer walks around in the falling pose after he changes the scenery. <!-- 1.482, bench -->
- **Bosses that grab the Host right after the Host's Limit:** No longer turn to the other player in the middle of the grab. <!-- 1.483, bench: grabs still work; that exact moment never came up -->

## Gummi Ship
- **Large enemies in Gummi missions:** No longer freeze and disappear for the Client while the Host still fights them. The Client's game ignored the Host's word on enemies far from the map's centre. <!-- 5.55, bench -->
- **The Host's lasers:** The Client now sees all of them, not just a few. <!-- 5.55, bench -->

## Other
- **Crash log:** Is now written in full even if the graphics driver no longer answers. <!-- built, no crash to try it on yet -->

## Update, on both PCs
1. Copy any logs you still need: a Build deletes them. Without Steam, also note your `PEER`, `LOCAL_IP` and `JOIN_CODE` lines: the update replaces them.
2. Download **`KH2-Coop.zip`** below. Don't unpack it. If your browser called it `KH2-Coop (1).zip`, rename it to `KH2-Coop.zip`, or you get the mod twice.
3. In Mods Manager, click the green **+**, then **Select and install Mod Archive or Lua Script**, pick the zip, and answer **Yes** to overwrite.
4. Without Steam, first put your three lines back into `kh2coop.ini`, in `<OpenKH folder>\mods\kh2\KH2-Coop`.
5. **Mod Loader** > **Build Only**. F3 in the game shows version `{VERSION}`, build `{BUILD}`, on both PCs.

First time here? Follow the **[full guide](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer#install-and-play)**.

This is still an **Alpha**: expect bugs and save often. Found one? Open an [issue](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer/issues) with the room, who was the Host, and the build number. Don't post the logs zip in public: it holds both players' Steam names and IDs.

<sub>SHA-256 of KH2-Coop.zip: `{SHA256}`</sub>
