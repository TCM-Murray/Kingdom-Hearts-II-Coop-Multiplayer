# Second story run: what to look at, world by world

For the Host and the Client. Play normally; this only lists the spots where something was fixed since the first run and
two PCs haven't confirmed it yet. Nothing here asks you to replay a part.

**When something is wrong,** write down the time on your PC's clock and what you saw, then go on. A crash, a player who
can't move, or a lost save: stop there, and both send the log.

**Numbers in brackets** are the items in `TODO.md`. (H) = the Host should try it, (C) = the Client, (both) = each once.

## Before you start
- [x] Both have `0.1.1`, build `da8dfeb8` (F3 shows both): it is the second 0.1.1 test zip, and has the first one's fixes too, so every line below
  that names a test zip is in it. For an update: the green +, overwrite: Yes, then Build. First, both send their logs if they still need them: a Build deletes them.
- [x] Both have the `0.1.2` test zip, build `4a895853` (F3 shows it; every `0.1.2` zip has the same number, so compare the build): the lines below
  that say 'the 0.1.2 test zip' need it. Both send their logs before the Build, which deletes them.
- [ ] Both have the public `0.1.2`, build `00d08a49` (F3 shows it): it has all of the test zip's fixes and 1.530. Both send their logs before the Build.
- [x] Both have the `0.1.3` test zip, build `d24abca3` (F3 shows it): the lines below that say 'the 0.1.3 test zip' need it, and it doesn't link with
  `0.1.2`. Both send their logs before the Build.
- [x] Both have the second `0.1.3` test zip, build `42dad414` (F3 shows it). Before the Build both run `Send logs.bat`; it doesn't link with `d24abca3`.
- [x] Both have the third `0.1.3` test zip, build `ce7f2e8c` (F3 shows it). Before the Build both run `Send logs.bat`; it doesn't link with `42dad414`. First thing to play: the 1000 Heartless (1.569, below).
- [ ] Both have the fifth `0.1.3` test zip, build `7b088785` (F3 shows it): the lines below that say 'the fourth' or 'the fifth 0.1.3 test zip' need it. It replaces the fourth (`183f1932`, never played). Before the Build both run the new `Send logs.bat`; it doesn't link with `ce7f2e8c` or `183f1932`. First things to look at: Goofy's shield (1.575), the Snag's laser (1.572), the Light Cycle (1.573), both of you on skateboards (1.574, 1.578).
- [ ] After playing, the new `Send logs.bat` makes a zip on the Desktop, with no Steam name or ID in it (both) (7.15, 7.14). 2026-12-31: the Host's zip came from an old copy of the file: run the one in `mods\kh2\KH2-Coop`.
- [ ] Both start the game from Steam, with no .bat, and the link comes up (both) (7.6).
- [ ] Only over Radmin: both `kh2coop.ini` have the same `JOIN_CODE`, or you never see each other (6.17).
- [x] The first LOAD (CO-OP) shows all your co-op saves: they were just moved to Documents (both) (5.45).
- [x] The Client joins with Steam's Join Game with the game open (7.6).
- [ ] The same with the Client's game closed: Steam starts it (7.6).
- [ ] A new game: NEW GAME, Co-op; the first save shows up in LOAD (CO-OP) (5.40).

## Anywhere
- [x] A puzzle piece: one of you takes it; in the other's game its crown goes too, with the message, and the journal counts it
  (both) (5.43).
- [ ] A tutorial window closes for both once both have pressed (1.427).
- [x] The Party menu: open together, the Host closes first, the Client can still close theirs (1.220).
- [ ] Both press the same Drive Form at the same moment, or one a Drive Form and the other a Limit with the same companion: only
  one gets it (1.198, 1.275).
- [ ] Change rooms in a Drive Form, then run and attack: no stiff T-pose, the attacks work (both) (1.104).
- [x] The Start menu opens for both, and who leaves first waits (1.286).
- [ ] Roxas looks right everywhere: forms, menus, costume worlds, close-ups (both) (3.30).
- [ ] Hits show their sparks on Sora and on Roxas, in both games (1.304, 1.402).
- [x] With the 0.1.2 test zip: every block by the Client shows its spark in both games and pushes them back, once (C) (1.489).
- [ ] A Living Bone's Rodeo: only the rider steers it, and the rider is seen on its back (C) (1.266, 1.254).
- [ ] A Game Over and Continue: companions there for both, no chest opened in the lost fight still open (1.391, 1.342).
- [ ] The item and Cure target list shows the other player as the fourth row (3.17).
- [ ] The World Map: a new talk with Chip and Dale shows for both (5.32).
- [ ] Both down and Mickey comes: both get up again, also after one of you restarted the game (1.433).
- [ ] Mickey comes when the second of you went down a few seconds after the first (a Cure got them up in between): no crash (both) (1.535).
- [ ] Mickey loses all his HP and leaves a Potion: the one he picked is seen getting up in both games, the other stays at
  0 HP with the KO face until picked up (both) (1.460, 1.461).
- [ ] A boss's quick combo throws both of you as far (C) (1.459).
- [x] If one of you closes the game: Continue Alone works for the other (1.434).
- [ ] The same while that other player is down (1.434).
- [ ] If the game stutters while one waits at an exit with a cutscene: nobody is left on a black screen (1.431).
- [ ] A won fight that ends in a cutscene in the same room: the fight doesn't come back (C) (5.46).
- [ ] The Host goes to the title and back: the Client gets no 'different save' screen (1.439).
- [ ] With the third 0.1.3 test zip: the same with a new staff on Donald: the Client's game doesn't crash and its room doesn't go black (1.568, 5.66).
- [ ] With the third 0.1.3 test zip: a new staff or shield given in the menu, then a Drive Form or a Limit: he comes back, no crash (both) (1.568).
- [ ] With the third 0.1.3 test zip: the last hits of the Client's Trinity draw the enemies in, in both games (C) (1.567).
- [ ] With the third 0.1.3 test zip: a world finished, the Host on the World Map first: the Client sees its completion and the talk too (C) (5.68). 2026-12-31: seen, but you arrived together; once more with the Client a few seconds late (skip the scene later).
- [ ] With the fourth 0.1.3 test zip: in the 1000 Heartless, the Client's robot always fires its laser once it's held, also when the Host looks away (C) (1.572).
- [ ] With the fourth 0.1.3 test zip: one of you in a Drive Form as the room loads again (a Retry in a cup): Donald and Goofy are back in both games (both) (1.537).
- [ ] With the fourth 0.1.3 test zip: Goofy throws his shield (his Goofy Turbo off, or just wait for it): it flies to the enemy on the Client's screen and is back in his hand after (C) (1.575).
- [ ] With the fourth 0.1.3 test zip: both knocked out within a second: Mickey comes for both, or you both get the Game Over menu (both) (1.539).
- [x] (2026-12-31: smooth) With the third 0.1.3 test zip: the 1000 Heartless, also when you both stand still for a minute: no lag, and F3's ping stays about where it always is (both) (1.569).
- [ ] The Client joins from an older save: one line says how many items it got from missed chests (C) (1.440), and no gear of
  Donald's or Goofy's is missing (1.437).
- [ ] The Client joins from an older save: the Gummi missions done since are marked as done (C) (5.47).
- [ ] A Client alone at Game Over while the Host plays: after 10 s its buttons work (C) (1.441).
- [ ] If 'Connection lost' opens: an attack press right then doesn't pick anything (6.15).
- [x] After a drop of some seconds: both go on together, nobody is left on a black screen or on the floor (1.453, 1.457).
- [ ] The camera goes on following you while the other player hangs from a ledge (1.446).
- [ ] A player who was hit while knocked out can move after getting up, also as a lion (1.263).
- [x] A mission's or minigame's Retry / Quit menu waits for both picks (1.228, 1.240).
- [ ] The other player opened a chest or broke a crate before you came in: it's open or gone for you too (5.34, 1.233).
- [ ] A Gummi mission: Retry and Start take both along, also right after a drop (1.455, 1.435).
- [ ] A Gummi mission starts for both at once behind the white light, also when one of you opens the Treasure List (Triangle) in the count-in; what one destroys is gone for the other (both) (5.64).
- [ ] A Gummi boss dies: no crash for the Host (5.2d).
- [ ] A Gummi mission with Teeny Ships on both ships: each of you sees the other's (5.2h).
- [ ] An enemy that shows up late for the Client during a Limit, a Drive Form or a summon comes in after it: no crash (C) (1.463).
- [ ] One of you takes a Drive Form, or Reverts, while the other's Limit plays: no crash (both) (1.464).
- [ ] Both in Limit Form, each using one of its Limits at the same moment: both run, and Donald and Goofy come back (both) (1.466).
- [ ] A Limit, then at once another button: the Limit still comes (C) (1.467).
- [x] With the 0.1.1 test zip: after a save on the co-op file, `KHIIFM_WW.bak` is beside it in `KH2 Coop`, and LOAD (CO-OP) shows
  the new save (both) (5.52).
- [ ] With it: the Twin Lords in Agrabah, both down while the Blizzard Lord has Donald, Goofy or Aladdin in ice: Mickey comes and
  the game goes on (both) (1.468).
- [ ] With it: the Host picks Retry in a fight while the Client's item box is up: both start again together (C) (1.469).
- [ ] With it: a fight with many enemies: the Client sees them all, no crash (C) (1.470).
- [ ] With it: the Client closes the game and comes back, then uses a Limit: the Host sees it (C) (1.471).
- [ ] With it: the Host skips a scene alone, then the Client joins: none of the Client's own scenes is skipped (C) (1.473).
- [ ] With it: the Client opens a chest, goes to the title and loads another save: no item twice, none lost (C) (1.475).
- [ ] With it: on a later visit, the Client goes into one of the Bulky Vendor's rooms in a Drive Form (Agrabah's Bazaar, the Checkpoint,
  the West Hall, the Cave of the Dead's Entrance, Candy Cane Lane): the same enemies as the Host (C) (1.465).
- [x] With the second 0.1.1 test zip: a Gummi mission, both shooting to the end: no crash (both) (5.53).
- [x] With it: Pete's last fight in Timeless River: at each scenery change both of you are moved, also a player who is down (both) (1.480).
- [x] With it: the same fight, the Client in Trinity as he is about to change the scenery: he waits if he's after the Client; if not, the
  Client moves freely after its Limit (C) (1.276, 1.481).
- [ ] With it: Data Zexion's book opens and closes: both of you are moved (both) (1.480).
- [ ] With it: after a boss has grabbed the Client once, the Client's Limit still staggers him and can finish him (C) (1.481).
- [x] With it: Phil's training, both rounds: every orb the Client takes counts, the big ones as 10 (C) (1.478).
- [ ] With it: Demyx's dancers: the Client's Wild Dance has its third attack (C) (1.479).
- [x] With the 0.1.2 test zip: a large Gummi enemy (Port Royal to Agrabah has one): it stays for both until it leaves or dies, and the
  Client sees the Host's lasers (both) (5.55).
- [x] With it: the Host skips a scene and closes the 'joined' or 'left the party' window fast: the Client gets that window too (C) (1.485).
- [x] With it: a mission or fight ends: the first victory shot shows the same fighter for both, the one with the last hit (both) (1.487).
- [ ] Only with a randomizer: one of you opens a chest with an ability in it: the other learns it too, once, and gets no Potion (both) (1.488).
- [ ] With it: Genie Jafar's darkness, or Barbossa's: the Client's lock-on goes back to its usual reach with the Host's (C) (1.486).
- [ ] With it: the Client's Return Fire on a pirate, at any later visit: no falling pose on the Host's screen as it ends (H looks) (1.484).
- [ ] With it: only if you play Pete's Timeless River fight again: the Client jumps as the scenery changes and doesn't keep falling (C) (1.482).

### From GitHub issue 11: needs the 0.1.2 test zip with these fixes
- [ ] Two large chests in one room, one each at the same moment: no freeze, both get both things (both) (1.490).
- [ ] The Client uses a summon, and the Host walks into a cutscene while it's out: no crash (both) (1.505).
- [ ] One of you keeps a menu open while the other takes a Drive Form, reverts or leaves the room: no crash as the menu closes, and one
  Donald and one Goofy (both) (1.509).
- [ ] A die or card in any Drive Form, Limit Form too (Gamblers, Luxord): no crash as it ends (both) (1.506).
- [ ] As Luxord's die, after his cards hit you: can you walk again at once, or do you stand for some seconds? (C) (1.531)
- [ ] The Client talks to somebody and keeps the text box open while the Host leaves the room: no crash (C) (1.504).
- [ ] The Client joins for the first time while the Host is in a boss fight: it waits outside with a line on screen, and comes in once the fight is over (both) (1.493).
- [ ] The Client closes its game in a boss fight, the Host picks Continue Alone, the Client comes back: the same (both) (1.493). If the Host waits instead, the Client waits outside too for now (6.21).
- [ ] The Client stays in a menu while the Host gets an item, a Drive Form or a party member: the Client gets it in the next quiet room, once (C) (5.56).
- [ ] One of you runs or jumps into a cutscene's spot: you stop there until the other comes (both) (5.57).
- [ ] Reflect: standing in the other's barrier protects you, standing far away doesn't, and two at once both last (both) (1.494).
- [x] The Client staggers only when HP goes down. Say if it feels late (C) (1.495).
- [x] A boss's first attack comes at the same time for both (both) (1.503).
- [ ] The Host's Limit: enemies stand still for the Client too, and don't jump about (C looks) (1.498). Trinity doesn't cover the other's screen (1.499).
- [ ] Only if it happens: after the Client restarts without Join Game, a line on screen says that both are the Host (both) (6.20).

### From GitHub issue 11's second list: needs the 0.1.2 test zip `4a895853`
- [x] On the World Map after a world: the two ships come out side by side and stay put (both) (5.60).
- [ ] On the World Map: look at the other ship's Dash: it shows its light (both) (5.61).
- [ ] Build `00d08a49` or later: Oogie again, or Armored Xemnas at the end: he starts in his place on the Client's screen, not below the floor (C) (1.530).
- [ ] Leave a room in a Drive Form, by a plain door and by a story door: the form and the HP are the same for both after it (both) (1.516).
- [ ] Only if you play it again, Disney Castle: the Host skips the scene that leads into the Hall of the Cornerstone: both land there, and the
  Client's HP is refilled as the Host's is (C) (1.516).
- [ ] Cast Cure with Donald and Goofy there: the one who casts glows on the other's screen (both) (1.518).
- [ ] One of you pulls something in with Magnet while the other hits it: no crash (both) (1.525).
- [ ] Limit Form's Strike Raid: the thrown Keyblade flies level on the other's screen (both) (1.513).
- [ ] Trinity alone, with Donald and Goofy down or away: its second button works, for each of you (both) (1.514).
- [ ] An RC that simply ends (a Minute Bomb's, the carousel's): the Client's player keeps looking the way it ended (C) (1.526, 1.245).
- [ ] A boss that grabs twice in one RC: the Client doesn't jerk between the two (C) (1.526).
- [ ] Only if you play them again: Xaldin's Jump, several in a row (C) (1.517), and attack right after the last one: no pause in the air (C) (1.526).
- [ ] Only if it comes up: Riku's Limit shows its effects on the other's screen (both) (1.501); the Client's shots hurt the dragon in the final ship fight (C) (1.50).
- [ ] A Dragoon or a Rapid Thruster finished with its RC by the Client: the last blast takes HP (C) (1.528).
- [ ] Only if you play him again, Xaldin: both Jump at the same moment. Nobody is stopped, and both do damage (both) (1.528).
- [ ] Sephiroth: roll out of his opening attack (C) (1.512); hits after it don't leave the Client frozen (C) (1.511); his pillars stand in the same
  place for both (1.515); with one of you down, his meteors go for the other (both) (1.519);
  R1 while he teleports: the lock-on never goes below the ground (C) (1.521).
- [ ] The Postern's hole to the Cavern: the Client who drops in first comes back to the top, and both get through once the Host drops in (both) (1.523).

### Since 0.1.2: needs the next test zip
- [ ] One of you in Limit Form, the other calls a summon: use one of that form's Limits while the summon comes in, and again later. It stays, its player can move,
  and Donald and Goofy come back when it ends (both, then swap). Also dismiss it just as that Limit ends (1.534).
- [ ] Data Roxas: his two Keyblades leave a yellow and a blue ribbon as he swings on the Client's screen too (C looks) (1.524);
  his lights on the floor go away for both at the same time (C) (1.533).
- [ ] Hades with Hercules, only if you play him again: Aura Spheres go away for both, and the Client's RC on one works (C) (1.533).
- [ ] Only if one of you has Jackpot on and the other doesn't: with it, an enemy drops about half as many prizes again, whoever fought it; without it, the usual number (both) (1.532).

### Since the `0.1.3` test zip of 2026-12-30: needs the second one, build `42dad414`
- [ ] Pride Lands, the Client low and away from the Host: Donald's Cures heal the Client, up to three in a row (both) (1.542).
- [ ] Donald casts the same spell two or three times in a row: on the Client's screen he moves for each one (C looks) (1.543).
- [ ] Cerberus's matches with two different Keyblades: each keeps their own on both screens, in every match (both) (1.544).

From issue 12, anywhere:
- [ ] A Cure from the other player that reaches you also heals you, Cura and Curaga from farther away (both) (1.549).
- [ ] Knocked out in the middle of a dash: you don't slide on, and you can walk right after getting up (both) (1.548).
- [ ] Knocked out while your MP recharges: it stands still, and goes on once you're up. An Ether from the other one still helps (both) (1.560).
- [ ] The other player attacks an enemy near a wall: they stop where they should, not past it, and don't jump back (both) (1.565).
- [ ] Storm Rider's take-off: the other player stays on its back. Armored Xemnas, the long glide: they aren't too far behind (both) (1.565).
- [ ] A boss goes back to the Host when the Host is nearer (both) (1.552). Pausing while he holds the Client doesn't let them go (C) (1.547).
- [ ] After a room change, the other player's portrait doesn't play its hurt animation; when they do get hit, their bar shows the red part (both) (3.51, 3.48).
- [ ] When the HUD slides in (after a scene as you reach a world, a Continue), the other player's portrait slides in with Donald's and Goofy's (both) (3.52).
- [ ] Both of you standing on the very same spot, still: nobody slides away (both) (1.559).
- [ ] Bosses start their lines from the first word on the Client's screen (C listens) (1.558).
- [ ] Only if the Host has to restart: once back, their Start menu pauses the Client too (6.23).
- [ ] The beam to the Simulated Twilight Town waits for both (C uses it first) (5.65).
- [ ] The Twilight Thorn: Roxas is there again after his RCs, also after a pause in the last one (both) (1.563).
- [ ] A Mushroom XIII challenge: one accepts and walks off, then the other accepts: it doesn't start until both are near it (both) (1.462).

From issue 12, only at the Data bosses or Final Xemnas:
- [ ] Final Xemnas: use a Limit during his laser dome, no crash; Session keeps its Triangle; solo Trinity as the other one's form ends starts or is refused, no freeze
  (both) (1.545, 1.555, 1.546).
- [ ] Genie Jafar, only if you go back: Roll Up right after an attack goes on to Spin Burst (C) (1.564).
- [ ] Zexion: the safe circle works for whoever is inside. Its shield rises as soon as one of you is in: come later, and you're shut out (both) (1.561). His white screen shows for the Client, Xigbar's too (C) (1.327).
- [ ] Axel: his floor leaves the Client at 1 HP, and when you both press his RC, only the first press counts; the button may show for both (C) (1.550, 1.551).
- [ ] Luxord: his arena change brings both along; the lock-on leaves cards that are gone (both) (1.554, 1.557).
- [ ] Saix's claymores show as he throws them, Xigbar's shots until they land; Vexen's circle fills his bar for either of you (C looks) (1.553, 1.556, 1.232).

## Already played in this run
No need to go back, and part of it was fixed after you passed: tick it if you remember it working, or say so if it didn't.

| Part | Look at |
|---|---|
| Prologue (Roxas) | [x] Each keeps their own weapon in the Dream Weapons (the log of 12-17). [ ] The same in the Struggle (1.410). [ ] One rides a skateboard as the other walks in: one board, not many (1.411). |
| Hollow Bastion 1 | [x] The Bailey: the gates' gauge falls only from hits (the log of 12-21) (1.405). |

## First visits
| Part | Look at |
|---|---|
| Twilight Town, if you pass by | [ ] "Help wanted!" jobs start once both have picked the same one (both) (1.429). |
| Land of Dragons 1 | [x] Shang's missions wait for both picks (both) (1.429). [x] The second morale mission ends (1.426). [x] The end of the climb waits for both, then the cutscene plays (both) (1.430). [ ] Shan-Yu's hawk carries the one it grabs (C) (1.71). |
| Beast's Castle 1 | [ ] The wardrobe: the Client's push goes on for as long as they mash (C) (1.444). [ ] The failed 'Awake' knocks them down (C) (1.445). |
| Olympus Coliseum 1 | [ ] After a skipped scene both go on to the same room, with no long black screen (both) (5.50). [ ] Skip the scene after Cerberus: both land at the Coliseum Gates at once, side by side (both) (5.51). [x] The Hydra gives Urninator after Phil One-Two (C) (1.191). |
| Disney Castle | [x] With the 0.1.1 test zip only (the Alpha crashes there): Minnie's escort to its end, both parts (C) (1.477). [ ] After its same-room cutscenes no scene plays twice (C) (5.23). [x] The Bolt Tower's catch: both can shake it off (1.197). |
| Timeless River | [x] Pete: the timer goes on after the Client's own RC (C) (1.196). [ ] Pete runs away before the curtain falls (C) (1.218). [x] The scaffold: both can Air Slash at once (1.212). |
| Port Royal 1 | [x] Throwing the burning barrels, and the camera while doing it (C) (1.225). [x] The pirate's High Counter right after Backshuffle (C) (1.293). [ ] Later visits: the undead pirates' fight counts both players' hits (both) (1.497). [ ] Jack Sparrow's Limit shows on the other screen (both) (1.501). |
| Agrabah 1 | [ ] The skateboard minigame: a board under each of you, on both screens (both) (1.574). [ ] With the fifth 0.1.3 test zip, in any room with a skateboard: one of you rides, the other takes their own board; each sees both, and the Client's tricks hurt enemies (both) (1.578). [ ] Both on a skateboard: a jump off a ramp (1.239). [ ] Reflect on the Volcano Lord's fireballs makes its burst (C) (1.404). [ ] The carpet flights: the Client can't end them alone, and the end scene waits for both (both) (5.58). |
| Halloween Town 1 | [ ] The Host uses Limit Form with Jack in the party: no crash for the Client (1.423). [x] The carousel's Spin in Christmas Town (C) (1.244). [ ] Oogie's belts: the jump lands on the next one (C) (1.248). [ ] The Toy Factory's shooting game: the Client's hits score (C) (1.331). [ ] Oogie's broken bags are gone at once (C) (1.251). |

## Twilight Town 2 to the 1000 Heartless
| Part | Look at |
|---|---|
| Hollow Bastion 2 | [ ] The 1000 Heartless: kills count for both (1.434). [ ] One waits at an event while the other walks into a scene: nobody freezes (1.270). [ ] The last cutscene plays once (5.31). |
| Space Paranoids 1 | [ ] Before you go in, ask for the outfits' test zip (branch `roxas-outfits`), for both PCs: Roxas in Sora's suit and helmet, its lines glowing, in each form and in the scenes (both) (3.46). [ ] The energy core can be found (C) (1.269). [x] Hostile Program: the Client's pickups fill the gauge (the log of 12-31) (1.272); [ ] frozen in the middle of an attack, it stops hitting (1.273). [ ] The Light Cycle: each bike moves with its own rider in a crash, a hit, an Attack and a Charge; hitting the wall doesn't push Roxas off his bike; no stutter (C) (1.573). [ ] The Light Cycle: enemies don't shoot past you and jump back, and after getting up at the wall you aren't down again at once (C) (1.500, 1.507). [ ] Each bike moves with its own rider in a crash, a hit and a Charge, on both screens, and does it still stutter (both) (1.573). |

## Second visits
| Part | Look at |
|---|---|
| Land of Dragons 2 | [ ] Storm Rider: the spikes break after the hits of both together (1.277). |
| Beast's Castle 2 | [ ] Xaldin's Jump and Learn, several times (C): no crash for the Host (1.414, 1.380). |
| Agrabah 2 | [ ] Genie Jafar's Roll Up runs to its end (C) (1.373). [ ] No lightning hits you that you can't see (C) (1.322). [ ] The carpet missions: you see each other fly, with the same enemies (both) (5.36). |
| Pride Lands 2 | [ ] Groundshaker's stomp doesn't leave the Host stuck (1.332). |
| Space Paranoids 2 | [ ] The MCP: walls there for both, no blinking, the RC's effects show (C) (1.351). |

## The end
| Part | Look at |
|---|---|
| Any Samurai | [ ] Its duel while the other player is down: they still get up afterwards (1.355). |
| The World That Never Was | [ ] Xigbar's sniper camera shows for both (1.356). [ ] Luxord's change of arena shows for both (1.317). [x] Luxord: turned into a card or die, the Client can move (1.172). [ ] Luxord: the other's hits don't free the one he holds (1.257). [ ] After his card the other player is seen again (1.173). [ ] Roxas: once one of you has his Keyblades he goes only for that one until he has them back; the Client's hurt him too (both) (1.374). [ ] The Client's Rising Sun follow-up works when the first strike defeats the knight (C) (1.492). |
| Final fights | [ ] Final Xemnas with the Host down: he stays with the Host, no crash (1.432). [ ] Escablade and Sky Scraper: the buildings are there (C) (1.368). [ ] Xemnas's drain goes on with the one he marked (1.370). [ ] After the last desperation move both can move (1.369), also when one was down as it began (1.320). [ ] The ship fight: the Client has its own bike, its shots do damage, the Host's shots show on the Client's screen, and the stages move on (both) (1.50). |

## Optional fights, only if you go there
| Part | Look at |
|---|---|
| Sephiroth | [ ] Both block his opening attack at once, with the block's motion and sparks (C) (1.387, 1.388). |
| Absent Silhouettes | [ ] The Client opens the portal without the Host beside it (C) (1.508). [ ] Marluxia's number shows over both of you and reads right on both screens (both) (1.496). [ ] Zexion's book is only on the trapped player's menu (both) (1.502). |
| Data Zexion | [ ] The book's menu works (C) (1.382). |
| Data Larxene | [ ] After her RC the clone can be seen (C) (1.383). |
| Data Luxord | [ ] His last attack stands where it should (C) (1.316). |
| Data Final Xemnas | [x] No crash for the Client (1.113). |
| Mushroom XIII, any of the 12 | [ ] One uses the RC and waits, free to move; it starts for both when the other uses it too (both). [ ] Both players' hits count, and it ends for both with the same result (both) (1.462). |
| Mushroom XIII: Vexen's, Luxord's, Larxene's, Axel's | [ ] The copies look the same on both screens. [ ] Vexen's ends when either of you is hit (C). [ ] Luxord's: no crash, and the real one is the same for both. [ ] Axel's flies up for both (C) (1.462). |
| The last Mushroom (Hollow Bastion, the Great Maw) | [ ] Each of you talks to it and gets your own proofs (both) (1.462). |

**Where the Mushrooms are:** 1 Xemnas's, The World That Never Was, Memory's Skyscraper; 2 Xigbar's, Christmas Town,
Christmas Tree Plaza; 3 Xaldin's, Beast's Castle, Bridge; 4 Vexen's, Land of Dragons, Palace Gate; 5 Lexaeus's, Agrabah,
Treasure Room; 6 Zexion's, the Underworld, Atrium; 7 Saïx's, Twilight Town, Tunnelway; 8 Axel's, Twilight Town, The Tower;
9 Demyx's, Hollow Bastion, Castle Gate; 10 Luxord's, Port Royal, Moonlight Nook; 11 Marluxia's, Timeless River, Waterway;
12 Larxene's, Twilight Town, The Old Mansion.

## Known, no need to report
- Atlantica: each of you sings your own song, and the Host's result counts for both. In Gummi missions at 120 FPS a weapon's glow can float behind your ship: the game's own, 60 FPS fixes it.
- The Client's Sora can show at the entrance for a moment before a cutscene in the same room (1.310).
