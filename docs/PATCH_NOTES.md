# Patch notes of the next public version

The text for the next GitHub release, kept ready to post. `0.1.2` went out on 2026-12-29, so the list below starts empty; its lines with their marks are in this file at the tag `v0.1.2`. The notes of a released version are on its [release page](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer/releases).

**Keeping it up to date**
- A fix gets its line here when it's built, and loses it if the fix is taken out. 'New in this version' in the zip's `INSTALL.txt` (`tools/package_friend.py`) is the short form of this list.
- One line per fix, in game terms, in the present tense: **Subject:** No longer / Now ..., with the cause where it's known. 'What's new' comes first: what changes how you play together, or what the mod didn't have before. Then crashes and freezes, then the other fixes. A line stands in one place only.
- A line says only what a test has shown, for the players, bosses and Limits it covers. What's built but not seen is named in the 'Tested' paragraph.
- The hidden mark after each line says its `TODO.md` number and how it was tested: `bench` (two copies of the game on one PC) or `two PCs` with the date. The 'Tested' paragraph is written from those marks.
- On release day: fill in `{VERSION}`, `{BUILD}` and `{SHA256}`, write the 'Tested' paragraph, and post everything below the line. `{BUILD}` is the 8 characters F3 shows. README: its version, and any line a fix makes untrue. Once it's out, empty the list for the next version.

---

**A fix release for the Alpha:** (what it's about). Both players need this version: it doesn't connect to 0.1.2.

(The 'Tested' paragraph: what a session on two PCs showed working; that the rest was tested only with two copies of the game on one PC; what couldn't be shown there either.)

## What's new

## Crashes and freezes
- **A summon and the other player's Limit:** A Limit used from Limit Form no longer sends the other player's summon away. Before, the summoner stayed frozen for good, or their game crashed when the summon ended. It also crashed when the Limit ended just as the summon was leaving. <!-- 1.534 bench -->
- **Mickey's rescue:** No longer crashes the game of the player he didn't come for, when one of you went down some seconds after the other. <!-- 1.535 bench -->
- **Final Xemnas's laser attack:** When it comes right after the Client's Limit, it no longer starts wrong in their game. It then came a second time, and their game crashed. <!-- 1.545 bench: the wrong start; the crash itself not seen there -->
- **Solo Trinity:** Pressed at the moment Donald and Goofy come back from the other player's Drive Form, it no longer causes an error in the game. The press is dropped, and you can use another Limit. <!-- 1.546 bench -->
- **Knocked out while dashing:** You no longer slide on along the ground, and you can walk again right after getting up. <!-- 1.548 bench -->

## Story

## Chests

## Fights
- **Jackpot and Lucky Lucky:** Now follow each player's own abilities. In the Host's game, enemies the Client fought dropped prizes by the Client's. <!-- 1.532 bench -->
- **Hades (with Hercules):** An Aura Sphere that is gone no longer stays on the Client's screen, with an RC that does nothing. This came back in 0.1.2. <!-- 1.533 bench -->
- **Data Roxas:** His two Keyblades now leave their yellow and blue ribbons on the Client's screen too, and his floor lights no longer stay there after he ends them. <!-- 1.524, 1.533 bench -->
- **Donald in Pride Lands:** His Cures now reach the other player when they need one more than the Host. Before, they went to the Host, up to three in a row. <!-- 1.542 bench -->
- **Donald and Goofy on the Client's screen:** No longer stand stiff when they do the same move twice in a row, such as two spells. <!-- 1.543 bench -->
- **Keyblades after a reload:** When the same room loads again, as between the matches at Olympus, each player keeps their own Keyblade on both screens. <!-- 1.544 bench -->
- **Pausing while a boss holds the Client:** No longer sets them free. <!-- 1.547 bench -->
- **Twilight Thorn:** Roxas no longer stays invisible, with only his Keyblade showing, when the last part of the RC is interrupted. The same goes for any boss that hides you during a grab. <!-- 1.563 bench -->
- **Cura and Curaga:** Now reach the other player from as far as they do in the game. Before, every Cure stopped short. <!-- 1.549 bench -->
- **Whom a boss goes for:** Bosses now turn back to the Host too when they're the nearer player. Before, many stayed on the Client. Final Xemnas isn't part of this. <!-- 1.552 bench: Data Saix -->
- **Final Xemnas:** Reversal no longer takes the Triangle button in the middle of your Limit. <!-- 1.555 bench: Session -->
- **Data Axel:** His burning floor stops at 1 HP for the Client too. <!-- 1.550 bench -->
- **Data Luxord:** When he changes the arena, both players are brought along. <!-- 1.554 bench -->
- **Data Saix:** The claymores he throws now show for the Client as he throws them. <!-- 1.553 bench -->
- **Data Vexen:** His circle now follows the player he goes for, so his gauge fills as it does alone. <!-- 1.232 bench -->
- **Data Xigbar and Zexion:** The white screens of their big moves now show for the Client too. <!-- 1.327 bench -->
- **Data Zexion:** The safe circle of his big move now protects either player. Before, only the one he was going for could raise the shield. It rises as soon as one of you is inside, and shuts the other one out. <!-- 1.561 bench -->
- **MP while knocked out:** Your MP no longer refills while you're down. It goes on once you're up, and an Ether from the other player still counts. <!-- 1.560 bench -->
- **The other player's fast attacks:** On your screen they no longer shoot past the spot where they really stopped, even through a wall. Data Roxas could grab them there and fall through the floor for good. <!-- 1.565 bench -->
- **Genie Jafar:** No longer lets the Client go halfway through the RC when their connection is slow. <!-- 1.564 bench -->

## World Map and Gummi Ship
- **Gummi missions:** Both flights now start at the same moment, behind the white light. Before, one of you could start seconds later (a Treasure List left open, every tip already read), and many enemies one of you destroyed stayed on the other's screen. <!-- 5.64 bench -->

## Other
- **Mushroom XIII challenges:** If you accept and then walk away, your yes no longer counts: the challenge starts only with both of you near. <!-- 1.462 bench -->
- **Send logs.bat:** Rewritten without PowerShell. Windows Defender blocked the 0.1.2 zip for a player, probably because of it. It now takes the logs of the last 24 hours, and takes out Steam names and IDs, Windows user names and IP addresses. <!-- 7.14, 7.15 this PC, real logs -->
- **The other player's portrait:** No longer plays the hurt animation when it appears after a load, and slides in with the rest of the HUD. <!-- 3.51, 3.52 bench -->
- **The Host's menus after a restart:** When the Host's game restarts and they rejoin, their Start menu pauses the Client again. <!-- 6.23 bench -->
- **Two players on one spot:** No longer push each other across the room. <!-- 1.559 bench -->

## Update, on both PCs
1. Copy any logs you still need: a Build deletes them. Without Steam, also note your `PEER`, `LOCAL_IP` and `JOIN_CODE` lines: the update replaces them.
2. Download **`KH2-Coop.zip`** below. Don't unpack it. If your browser called it `KH2-Coop (1).zip`, rename it to `KH2-Coop.zip`, or you get the mod twice.
3. In Mods Manager, click the green **+**, then **Select and install Mod Archive or Lua Script**, pick the zip, and answer **Yes** to overwrite.
4. Without Steam, first put your three lines back into `kh2coop.ini`, in `<OpenKH folder>\mods\kh2\KH2-Coop`.
5. **Mod Loader** > **Build Only**. F3 in the game shows version `{VERSION}`, build `{BUILD}`, on both PCs.

First time here? Follow the **[full guide](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer#install-and-play)**.

This is still an **Alpha**: expect bugs and save often. Found one? Open an [issue](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer/issues) with the room, who was the Host, the build number, and the zip that this version's `Send logs.bat` makes. Post only that zip, not the logs themselves: they hold both players' Steam names and IDs.

<sub>SHA-256 of KH2-Coop.zip: `{SHA256}`</sub>
