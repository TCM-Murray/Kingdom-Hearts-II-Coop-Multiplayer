# Patch notes of the next public version

The text for the next GitHub release, kept ready to post. It is `0.1.2` for now, internal: not released yet. The notes of a released version are on its [release page](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer/releases).

**Keeping it up to date**
- A fix gets its line here when it's built, and loses it if the fix is taken out. 'New in this version' in the zip's `INSTALL.txt` (`tools/package_friend.py`) is the short form of this list.
- One line per fix, in game terms, in the present tense: **Subject:** No longer / Now ..., with the cause where it's known. 'What's new' comes first: what changes how you play together, or what the mod didn't have before. Then crashes and freezes, then the other fixes. A line stands in one place only.
- A line says only what a test has shown, for the players, bosses and Limits it covers. What's built but not seen is named in the 'Tested' paragraph.
- The hidden mark after each line says its `TODO.md` number and how it was tested: `bench` (two copies of the game on one PC) or `two PCs` with the date. The 'Tested' paragraph is written from those marks.
- On release day: fill in `{VERSION}`, `{BUILD}` and `{SHA256}`, write the 'Tested' paragraph, and post everything below the line. `{BUILD}` is the 8 characters F3 shows. README: take out the dragon line under 'What doesn't yet' (1.50) and correct 'LOAD (CO-OP) does nothing' (7.12). Once it's out, empty the list for the next version.

---

**A fix release for the Alpha:** crashes, freezes and more, most of it reported by two players who finished the whole game with the mod (#11). Both players need this version: it doesn't connect to 0.1.1.

A session on two PCs with the last test version shows these working: both starting a room or a fight together, staggers, blocking, standing inside or outside the other's Reflect, the victory camera, maps from chests, a small chest opened during the other player's large chest scene, the party window after a skipped scene, Cure's glow, Aladdin's Limit, large Gummi enemies and lasers, both ships arriving after a world, and the other ship's Dash. One missed story item came too.

Everything else was tested only with two copies of the game on one PC. A few couldn't be shown there either: shots at the dragon in the final ship fight, Riku's, Auron's and Simba's Limits, Sephiroth's fixes on other enemies, two Hosts over Steam, a boss's grab right after the Host's Limit, the other player appearing after more than a minute away (Continue Alone), LOAD (CO-OP)'s reason for a save that can't be used, and the crash log.

## What's new
- **Reflect:** Each player now has their own barrier, and standing inside the other's protects you too. Before, one player's Reflect protected both, however far apart, and a second one ended the first. <!-- 1.494, two PCs 2026-12-29 (inside and outside; two at once only on the bench), bench; GitHub issue 11 -->
- **Xaldin's Jump:** Both players can now Jump at the same time, each with their own Jumps, and both do damage. Before, one player's Jump blocked the other's, and with Jump in Attack's place the other couldn't attack either. <!-- 1.528, bench; GitHub issue 11 -->
- **Final ship fight:** The Client now rides its own bike, and its shots do damage. <!-- 1.50, bench: seen on the Heartless, not yet on the dragon; not played to the end -->
- **Catching up on the story:** The Client now gets the story's items, Drive Forms, magic, bonuses and party members it missed while it was in a menu or on an older save. They come in the next quiet room. <!-- 5.56, bench; GitHub issue 11 -->
- **Arriving in the middle of a boss fight:** The Client now waits outside, with a line on screen, and comes in at the Host's next try or once the fight is over. Before, it could stand in the fight unable to move. The same goes for a Client who comes back after the Host picked Continue Alone: the Host's fight no longer starts over. <!-- 1.493, bench; once 6.21 is in: a line for joining mid-fight when the Host waited; GitHub issue 11 -->

## Crashes and freezes
- **Large chests:** Two large chests opened at the same moment, one by each player, no longer freeze both games. <!-- 1.490, bench with two large chests; two PCs 2026-12-29 with a small chest during the other's large one; GitHub issue 11 -->
- **Gambler and Luxord:** The game no longer crashes when a die or card turns back into a player in a Drive Form. <!-- 1.506, bench; GitHub issue 11 -->
- **Donald and Goofy:** The game no longer crashes when you close a menu that was open while the other player used a Drive Form and then changed back or left the room. <!-- 1.509, bench; GitHub issue 11 -->
- **Summons:** A cutscene that starts while the other player has a summon out no longer crashes the game. <!-- 1.505, bench; GitHub issue 11 -->
- **Talking to people:** The Client's game no longer crashes when the person it talks to has already left in the Host's game. <!-- 1.504, bench; GitHub issue 11 -->
- **Sephiroth's opening RC attack:** When it hits the Client and Once More keeps them alive, they no longer stand frozen until the next hit. <!-- 1.511, bench; GitHub issue 11 -->
- **Magnet:** Pulling something that has no HP, like Sephiroth's spheres, no longer risks a crash. <!-- 1.525, bench -->

## Story
- **Blocked rooms:** Rooms the Host's story has opened, like the Old Mansion's Library, no longer stay blocked for a Client who missed the scene. <!-- 5.56, bench: the marks were read, nobody walked in; GitHub issue 11 -->
- **Cutscenes you walk into:** You can no longer run past them while the screen goes black, and a jump at that moment no longer cancels the wait. <!-- 5.57, bench; GitHub issue 11 -->
- **Carpet flights in Agrabah:** Now end only when both players have reached the end. Before, the Client could end the flight alone and was then sent back. <!-- 5.58, bench; GitHub issue 11 -->
- **Doors, fights and cups that end a Drive Form or refill HP:** Now do so for the Client too. One case is left: after a cutscene nobody skips, a Client whose game is a moment behind can still miss the refill. <!-- 1.516, bench; GitHub issue 11 -->
- **The Postern's hole to the Cavern of Remembrance:** A Client who drops in before the Host now comes back up. Before, it was stuck at the bottom. <!-- 1.523, bench; GitHub issue 11 -->
- **Skipped scenes:** When the Host skips a scene, the Client no longer misses what the next room gives, like the "joined the party" window or an item. The Host's progress was copied over too early. <!-- 1.485, two PCs 2026-12-29, bench -->

## Chests
- **Abilities in chests (randomizers):** When one player opens a chest with an ability in it, the other now learns it too. Before, they saw the "obtained" window but got a Potion. Abilities missed before this version don't come back. Playing with a randomizer isn't officially supported yet. <!-- 1.488, bench; GitHub issue 10 -->
- **Maps:** A map from the other player's chest now shows at once, not only in the next room. <!-- 1.491, two PCs 2026-12-29, bench; GitHub issue 11 -->

## Fights
- **Xaldin's Jump button:** No longer disappears after each of the Client's Jumps, so Jumps chain as they do for the Host, and a press too early costs nothing. After the last Jump, the Client can attack at once: it no longer hangs in the air for up to a second. <!-- 1.517, 1.526, bench; GitHub issue 11 -->
- **Sephiroth's opening attack and Dodge Roll:** A roll at the right moment now saves the Client too. <!-- 1.512, bench; GitHub issue 11 -->
- **Sephiroth's Meteor:** The remaining meteors now turn to the player still up when their target goes down. <!-- 1.519, bench; GitHub issue 11 -->
- **Lock-on against Sephiroth:** After he teleports, the Client no longer locks on to something below the ground. <!-- 1.521, bench; GitHub issue 11 -->
- **Sephiroth's pillars and spheres:** No longer flash in the middle of the arena on the Client's screen before they reach their place. <!-- 1.515, bench; GitHub issue 11 -->
- **Other enemies:** The fixes for Sephiroth's Meteor, lock-on, pillars and spheres are made for every enemy that does the same, but were only tried on him. <!-- 1.515, 1.519, 1.521, benched on Sephiroth only -->
- **Trinity Limit (Solo):** No longer stops after its first hit, for either player, and is now offered with no companions in the party. <!-- 1.514, bench; GitHub issue 11 -->
- **Strike Raid:** The thrown Keyblade now points the right way, on both screens. <!-- 1.513, bench; GitHub issue 11 -->
- **Cure:** The player who casts it now glows on the other screen too while Donald and Goofy are there. <!-- 1.518, two PCs 2026-12-29, bench; GitHub issue 11 -->
- **Fights that count hits:** The first Dusks, Hades in the Underworld, the undead pirates and others now count both players' hits. Before, only the Host's counted. <!-- 1.497, bench; GitHub issue 11 -->
- **Staggers:** The Client no longer staggers without losing HP. The stagger now comes together with the HP loss, a moment later on a slow connection. <!-- 1.495, two PCs 2026-12-29, bench; GitHub issue 11 -->
- **Start of a room, fight or ride:** Both players now start at about the same time. The Client used to start later on a slow connection. <!-- 1.503, two PCs 2026-12-29, bench; GitHub issue 11 -->
- **Oogie Boogie and Armored Xemnas:** Can no longer start their fight below the floor on the Client's screen, with the lock-on pointing there too. <!-- 1.530, bench with Oogie and Armored Xemnas; two PCs saw the fault, not yet the fix -->
- **Marluxia (Absent Silhouette):** His number now shows over both players and reads right from each player's side. <!-- 1.496, bench; GitHub issue 11 -->
- **Zexion's book (Absent Silhouette and Data):** Only the trapped player's menu now looks like the book, and the book ends if that player goes down. <!-- 1.502, bench on Data Zexion; a lost button press also comes back now, but no bench has lost one: a line for it once it has; GitHub issue 11 -->
- **Absent Silhouettes:** The Client can now examine the portal without the Host standing next to it. <!-- 1.508, bench; GitHub issue 11 -->
- **Rising Sun:** The Client's follow-up now works when the first strike defeats the knight. <!-- 1.492, bench; GitHub issue 11 -->
- **Limits:** Enemies no longer repeat the same movement over and over on the Client's screen while the Host uses a Limit. They stand still, as on the Host's. <!-- 1.498, bench; GitHub issue 11 -->
- **Trinity and other Limits:** The other player's Trinity, or Limit with Aladdin, Auron or Simba, no longer covers your screen with its lights. <!-- 1.499, two PCs 2026-12-29 with Aladdin's, bench with Trinity; GitHub issue 11 -->
- **Jack Sparrow's and Riku's Limits:** Now show their effects on the other player's screen too. <!-- 1.501, bench with Jack Sparrow's, both ways round; Riku's built, never run; Tron's isn't covered; GitHub issue 11 -->
- **Light Cycle:** On a slow connection, enemies now rarely shoot past the Client and jump back. Getting up at the wall no longer puts you down again at once. <!-- 1.500, 1.507, bench; GitHub issue 11 -->
- **Blocking:** The Client's blocks now show their spark in both games and push the Client back, as the Host's do. With the delay between the two games, some blocks had no spark and others no push. <!-- 1.489, two PCs 2026-12-29, bench; not tried in Drive Forms -->
- **Victory camera (not after a boss):** Now shows the same fighter first in both games: the one who landed the last hit. <!-- 1.487, two PCs 2026-12-29, bench -->
- **Barbossa:** The Client's lock-on goes back to its usual reach when the darkness around the arena ends. <!-- 1.486, bench -->
- **Genie Jafar:** The Client's lock-on now reaches as far as the Host's. <!-- 1.486, bench -->
- **Return Fire (pirates in Port Royal):** The Client no longer seems to fall on the Host's screen as it ends. <!-- 1.484, bench, with a person playing the Client -->
- **Pete in Timeless River:** The Client no longer walks around in the falling pose after he changes the scenery. <!-- 1.482, bench -->
- **Bosses that grab the Host right after the Host's Limit:** No longer turn to the other player in the middle of the grab. <!-- 1.483, bench: grabs still work; that exact moment never came up -->

## World Map and Gummi Ship
- **World Map:** After a world, both ships now arrive side by side. Before, they could come out on one spot and push each other across the map. <!-- 5.60, two PCs 2026-12-29; GitHub issue 11 -->
- **The other ship's Dash:** Now shows its light. <!-- 5.61, two PCs 2026-12-29, bench; GitHub issue 11 -->
- **Large enemies in Gummi missions:** No longer freeze and disappear for the Client while the Host still fights them. The Client's game ignored the Host's word on enemies far from the map's centre. <!-- 5.55, two PCs 2026-12-29, bench -->
- **The Host's lasers in Gummi missions:** The Client now sees all of them, not just a few. <!-- 5.55, two PCs 2026-12-29, bench: counted on the Client's screen -->

## Other
- **Two Hosts:** If the Client restarts and loads without Join Game, both games are the Host. They now stay apart, and each says so on screen. Before, over Steam, they stayed half connected. <!-- 6.20, bench without Steam; GitHub issue 11 -->
- **Coming back after Continue Alone:** The other player now appears even if they need more than a minute to get back into a room. Before, they only appeared at the next room change. <!-- 1.493, built, no bench has seen it -->
- **Co-op saves that can't be used:** LOAD (CO-OP) and NEW GAME's Play Style now say why and what to do, and name the backup if there is one. Before, nothing happened. <!-- 7.12, bench: only the Play Style page was seen on screen; GitHub issue 11 -->
- **Crash log:** Is now written in full even if the graphics driver no longer answers. <!-- built, no crash to try it on yet -->

## Known issue
- **Gummi missions:** Can still start a second or two later for the Client. Some enemies the Host destroys then stay on the Client's screen. <!-- 5.64 -->

## Update, on both PCs
1. Copy any logs you still need: a Build deletes them. Without Steam, also note your `PEER`, `LOCAL_IP` and `JOIN_CODE` lines: the update replaces them.
2. Download **`KH2-Coop.zip`** below. Don't unpack it. If your browser called it `KH2-Coop (1).zip`, rename it to `KH2-Coop.zip`, or you get the mod twice.
3. In Mods Manager, click the green **+**, then **Select and install Mod Archive or Lua Script**, pick the zip, and answer **Yes** to overwrite.
4. Without Steam, first put your three lines back into `kh2coop.ini`, in `<OpenKH folder>\mods\kh2\KH2-Coop`.
5. **Mod Loader** > **Build Only**. F3 in the game shows version `{VERSION}`, build `{BUILD}`, on both PCs.

First time here? Follow the **[full guide](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer#install-and-play)**.

This is still an **Alpha**: expect bugs and save often. Found one? Open an [issue](https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer/issues) with the room, who was the Host, and the build number. Don't post the logs zip in public: it holds both players' Steam names and IDs.

<sub>SHA-256 of KH2-Coop.zip: `{SHA256}`</sub>
