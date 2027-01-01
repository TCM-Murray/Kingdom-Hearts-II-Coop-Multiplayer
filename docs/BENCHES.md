# Benches by category

What we run after a change, and why. Agreed on 2026-12-30. The runs themselves are in `tools/benches.txt`, and `tools/bench_sets.py` picks and starts them. Rules for this file: game terms, no diary (that's MODLOG); a new subcategory, situation or bench gets its line here the day it's made.

## When each one runs

In layers, agreed on 2026-12-31: small and quick after each fix, wider before a zip, everything before it goes public.

| Moment | What runs | Do we wait for it? | Time, two pairs of windows |
|---|---|---|---|
| While a fix is being made | Its own bench: the old version first (it must fail), then the new one | Yes | A few minutes |
| A fix is finished | Basics + the categories of the bug it fixes | Yes | 7 to 36 min, most about 15 |
| A test zip, first part | Basics + the categories of every bug fixed in it | Yes | About 1 h 20 for the six fixes of 2026-12-31 |
| A test zip, second part | Whatever else the changed code can touch | No, overnight: a failure is told as it comes | About 2 h 20 for those same six |
| A public release | Everything, on the exact build that goes out | Yes, overnight | About 5 h 30. With every variant about 11 h, only if you ask |
| A fix made after that round | The bug's categories + what the changed code touches; everything again if it touches code nearly everything uses | Yes | Minutes to the whole round |

- **Why both ways of picking:** a bug's categories are what the fix was meant to change, so they are the likeliest to fail and go first. The changed code is what it might break by accident.
- **Your OK:** these categories run without asking, as long as the PC is free (no game of yours open, nothing demanding running). A new bench still needs your OK, except one made to reproduce a reported fault. So does an interactive one, with you at the pad.
- **Only the subcategories named run,** not the whole category.
- **When a change touches code that nearly everything uses,** a test zip's second part is the cross-section: one bench of every subcategory, 60 runs, about 1 h 10. After a public release's round it's everything again.
- **What gets in:** a bench that failed on a broken version, or with the fault forced, and passed on the fixed one ("proven"). "Standing" = never seen failing: the old regression's own runs, and seven more where little else covers that part (two Basics, three Gummi, NEW GAME, Reflect at the Twin Lords). The rest are "waiting": they run only when asked for.
- **A bench that fails once and then passes isn't a pass** until we know why it failed.
- **A PASS isn't a confirmed fix.** Two PCs still decide that.
- **Films** are for your eye and never pass or fail: they run only when asked for. The runs under Looks below do pass or fail.

## Categories and subcategories

| Category | Subcategories | Runs | Minutes |
|---|---|---|---|
| **Basics** `basics` (with every change) | link · rooms · fight · pause | 6 | 4 |
| **Enemies and hits** `enemies` | place (where they stand) · hits · lock-on · spawn (who appears and leaves) · drops | 21 | 14 |
| **RCs and grabs** `rc` | single (one player's) · shared (both can press) · grabs · rides (claymore, tornado, rodeo) · follow (chains) | 23 | 17 |
| **Special boss rules** `bosses` | cards and dice · arena changes · marks (numbers, timers, gauges) · targets (who the boss goes for) · phases and endings | 26 | 25 |
| **Limits, forms, summons, magic** `powers` | limits · forms · summons · magic | 23 | 21 |
| **Abilities** `abilities` | surviving (Second Chance, Once More, Defender, Damage Control) · moving (High Jump, Quick Run, Dodge Roll, Aerial Dodge, Glide) · attacking (Guard, attack and combo abilities) · boosts (EXP, MP, Drive, drops) · learning and equipping | 12 | 17 |
| **Going down** `down` | getting up · Mickey · Donald and Goofy · Game Over · held while down | 18 | 14 |
| **Story and rooms** `story` | scenes · doors · arriving late · catching up · talks | 27 | 21 |
| **Chests, items, menus** `items` | chests · menus · gear · pickups | 17 | 16 |
| **Cups, minigames, rides** `games` | cups · minigames · rides · songs | 15 | 11 |
| **Gummi Ship and World Map** `gummi` | menus · flight · map | 7 | 11 |
| **Connection and saves** `link` | drops and silences · roles (who is Host) · saves and NEW GAME | 9 | 23 |
| **Looks** `looks` | models · effects · sound · HUD | 12 | 9 |

`py tools/bench_sets.py show` prints the current names and numbers. The tool also names `link/lag` (a slow link): its runs belong to other subcategories. Numbers like 1.530 below are TODO items.

## Variants: the same bench, another way

A bench runs once, in its best form, with its category. Its variants run when the change is about that very thing, or when you ask for them.

| What changes | Values | When it matters most |
|---|---|---|
| Who does it | the Client, the Host | Always the first variant to add. If only one can run, the Client: most "only the Host's counts" faults show there |
| The second press | the same moment, 0.1 s later, 1 s later | Anything both can press or open |
| The connection | 200 ms (the default), ours (about 60 ms), 200 ms with lost messages | RCs, chains, dodges. Some faults only show on the fast one (Oogie below the floor, 1.530) |
| A silence at that moment | 2.6 s (short of "Connection lost"), 12 s | Anything said once: a page, a let-go, a Retry, an item |
| Can players go down | no, yes, everything has 1 HP | Bosses, minigames, endings |
| Their HP | full, exactly half, one more than half, a quarter, 1 | Experience Boost (half), Defender and Damage Control (a quarter), Once More (1) |
| Who has the ability | the Host only, the Client only | Every ability: it must work for its owner and never for the other. Both players do it in both rounds |
| The body | normal, Limit Form, Valor with Wisdom, lion or another costume | Moves, grabs, Keyblades |
| Donald and Goofy | out, there, with a world's ally | Limits, forms, summons, blocks |
| Where the two stand | together, far apart (each way round) | Bosses, lock-on, RCs |
| First or second try | first, after a Retry or Continue, after a restarted game | Bosses, cups, minigames |
| The Client's save | the same, an older one, another playthrough | Story, chests, gear, Gummi |
| Frame rate | 60, 120, one of each | Rides, chains, shots |

Not in any run yet: another frame rate, and (but for the fight starts) our own 60 ms link.

## Situations that need special attention

From about 200 past faults: where they came from, the worst first. When a change comes near one of these, its last column runs too (`+` = with the variants). The tool doesn't add these by itself: `pick powers+ --since <version>`.

| # | Situation | What a player sees | Past faults (crashes and freezes) | Run |
|---|---|---|---|---|
| 1 | One changes form, uses a Limit or summons while the other's is still going | The game closes, or Donald or Goofy stays away | 16 (12) | `powers+` |
| 2 | The link goes silent just when something is said once | One player stays on black, on the floor, or in a dead menu | 15 (7) | `link/drop+` |
| 3 | One has a window open when the other's game moves on | A freeze as it closes, or a lost item | 15 (5) | `items/chests+` `powers/forms` `story/talk` `story/catchup+` |
| 4 | A player is down at a boss's big move, or as the fight ends | The fight stops for good | 15 (5) | `down+` `bosses/phases+` `bosses/targets` |
| 5 | The other player hits or kills while an enemy holds you | You hang in the air, or its RC never ends | 25 (4) | `rc/grabs+` `rc/single+` `rc/follow` `enemies/hits` `enemies/spawn` |
| 6 | A boss's move is meant for one and lands on, or waits for, the other | The wrong player is grabbed, or he stops | 24 (4) | `bosses/targets+` `bosses/marks` |
| 7 | Both press the same thing, together or a moment apart | One gets nothing, or both games freeze | 18 (2) | `rc/shared+` `items/chests+` `rc/rides` `bosses/cards` |
| 8 | A room change, a scene or a Retry cuts a move in half | A crash into the scene, or a stiff character | 12 (3) | `story/scenes+` `powers/forms` `powers/summons+` |
| 9 | One comes late, comes back, or has an older save | Can't move, other enemies, missing items | 21 (3) | `story/arrive+` `story/catchup+` |
| 10 | Only the Client does the work | Its hits or pickups count for nothing | 15 (3) | `enemies/hits` `games/minigames` |
| 11 | The second try | Fine the first time; then something is missing | 15 (3) | `down/gameover+` `games/cups+` `games/songs` `down/mickey` `bosses/phases` |
| 12 | A fast press on a slow link | The button vanishes, or a dodge doesn't count | 15 (0) | `rc` `rc/follow+` |
| 13 | One game is a scene or a room ahead | A long black screen, a scene twice | 17 (3) | `story/scenes+` `story/doors+` |
| 14 | Something exists in one game only | You're hit by what you can't see | 15 (1) | `enemies/place+` `enemies/lockon` |
| 15 | A crowded or very long fight | Invisible enemies, hits that stop counting | 11 (4) | `enemies/spawn+` |
| 16 | The arena changes while someone is in the air, in a Limit or held | One falls for ever or stays behind | 13 (2) | `bosses/arena+` |

A fault can count in two rows. Situation 13 is well covered; the others only in part.

## Reproducing a fault

For every report, the tricky ones above all. Agreed on 2026-12-30.

1. **Place it.** From what the player saw: its category and subcategory, and its row in the situations above. `pick <subcategory>+ --waiting` lists every bench there with its variants.
2. **Play the nearest bench on the version the report is about,** with what the report says: who did it, the connection, the save, the form, Donald and Goofy, first or second try.
3. **Doesn't show? Change one thing at a time,** down the variants table. Always both players and both connections (200 ms and our own 60 ms). A fault that comes and goes gets several tries of each.
4. **Still nothing, or it shows and the cause doesn't:** add log lines to that bench, or to the mod, for what both games believe at that moment.
5. **No bench can reach it:** make a new one. For a reported fault this needs no OK of its own.
6. **Write down what was tried,** in MODLOG: each bench, each value, how many times. "Never came up" isn't "fixed", and isn't "not a fault".
7. **Once it shows,** those exact values become the fix's bench: it must fail on the old version and pass on the new one. Then it joins the list as proven.

## The twelve benches of 2026-12-30

Your OK the same night. In files of their own; the text at the top of each file says how to run it. "Proven" = passed, and failed when the fault was forced.

| # | Bench | What it plays | Situation | State |
|---|---|---|---|---|
| N1 | Silence on cue, `test_wrap.py silence` | Any bench, with the link silent for 2.6 s at a moment we choose | 2 | Proven: page, let go, Retry, chest, gear |
| N2 | Powers storm, `test_powers.py` | Both change form, use Limits, summon, revert and open menus at random for 4 minutes, among Dusks | 1 | Proven: it found both halves of 1.534. Two orders (`--seed`) in the list |
| N3 | Cut in half, `test_cut.py cut_half` | A move is one second old when the Host changes room or a scene starts | 8 | Proven with the Client's Limit, both ways; six other moves to run |
| N4 | Window open, `test_windows.py` | A shop, the Save menu, a talk or the party window is open when the other's game moves on | 3 | Proven: all four windows |
| N5 | Down at the big move, `test_boss_moves.py down_big_move` | One is knocked out just before Xaldin's, Xigbar's, Luxord's or Saix's big move | 4 | Proven with Xaldin; the other three to run |
| N6 | Boss beaten, `test_boss_end.py boss_beaten` | A story boss to his end: each scene once, the same next room, the reward once in each save | 4 | Proven with the Prison Keeper; seven bosses to run |
| N7 | Killed while it holds you, `test_boss_end.py killed_held` | The other player lands the last hit during a grab or an RC | 5 | Proven with the first of seven enemies |
| N8 | First evening, `test_first_evening.py` | NEW GAME (Co-op) up to the first save, then that save loaded in co-op and alone | saves | Proven |
| N9 | Gummi late start and boss, `test_gummi_start.py` | One mission started eight times, and the kills that don't count (5.64); a Gummi boss's death | Gummi | Late start: fails until 5.64 is fixed. Boss: proven |
| N10 | Closed in mid-move, `test_cut.py cut_closed` | A player's game closes during a move, and the other goes on alone | 1, 9 | Proven with the Client's Limit |
| N11 | Second try, `test_wrap.py again` | Any bench again after both go down and pick Continue | 11 | Proven with the hydra, Vexen and the medallion |
| N12 | Each boss move, each player, `test_boss_moves.py boss_each_move` | Every move of a boss, with one player beside him and then the other | 6 | Proven with Data Xaldin (Data Saix passes; most of his moves cover the whole arena); three bosses to run |

Three more came from the faults they and the regression found: `test_cut.py summon_limit` (1.534), `aura_spheres` (1.533) and `mickey_real --what late` (1.535), all proven on 0.1.2.

**A bench ends when its result is known, not by a clock.** A wait that proves something does NOT happen keeps its full time. Each run prints where its time went.

Smaller, later: both press at 0, 0.1 and 1 s (7); only the Client does the work, one mission at a time (10); a count of what exists in one game only (14); each summon and each spell by each player in a real fight; world allies with Master, Final and Anti Form (1.207); coming back while the other is in a scene, a cup or a flight (6.21); a cup won by both; the Prologue together; a Game Over while Donald's or Goofy's equipment is being changed; Xigbar's and Zexion's arena changes with a player in the air, in a Limit or down (16). Before a public release only: a two-hour evening at night, a 10-minute Data fight and Minnie's escort (15). Situation 12 needs no new bench: every run has the slow link now.

## Abilities: what their five benches check

One player has the abilities and the other none, then the reverse, so each run shows both that they work and that they stay their owner's.

| Bench | What it plays | It fails when |
|---|---|---|
| `abil_lives` | Second Chance: a Dusk's deadly hit at full HP, one player with it, the other without, then the reverse | the one with it goes down, or the one without stays up |
| `abil_once_more` | Once More: Sephiroth's opening combo, the RC not pressed, one player with it, the other without, then the reverse | the one with it goes down, or the one without stays up |
| `abil_damage` | Defender and Damage Control: the same Dusk hits above and at a quarter of the HP | the hits aren't lower for the one with them, or are for the other |
| `abil_moves` | High Jump, Quick Run, Aerial Dodge, Glide and Dodge Roll, each at a level of its own | the move doesn't come, or the other screen shows another one, late or in another place |
| `abil_attacks` | The 18 attack abilities one by one, the Client doing them (a variant: the Host) | the other screen doesn't show one within 0.6 s, or its hits take no HP in both games |
| `abil_boosts` | MP Rage, MP Haste, Damage Drive, Drive Boost, Draw, Jackpot, Lucky Lucky | one does nothing, or works for the other player too |

Experience Boost has its own (`exp_boost`), with both at a fifth of their HP; the variant puts both at exactly half. **No bench yet:** the combo abilities (Combo Plus, Finishing Plus, Negative Combo, Berserk Charge), Combo Boost and the other damage boosts, the Auto forms and Auto Limit, Summon Boost, Hyper Healing and the form-only ones. Donald's and Goofy's own abilities: only that a change reaches the other game.

## What a bench can't tell

How it looks or feels, two real PCs and their network, Steam, and a player's own timing. Those stay with `docs/SECOND_RUN.md`.

## The tool

- `py tools/bench_sets.py pick --since v0.1.2` lists what the changes since then call for, and which file asked for it. Add `--run` to start it (`tasklist` first; `--pairs 1` to `3`).
- `py tools/bench_sets.py pick rc story/scenes+` picks by name. `shared` is the cross-section, `all` is everything once, `all+` with every variant. `--waiting` adds the benches not trusted yet, `--films` the films.
- `py tools/bench_sets.py bugs` prints every open or built bug of TODO under its categories, and how many tests each category has. `pick --fixes 1.572,1.574` picks the round for those bugs; with `--since <version>` too, theirs play first and then what the changed code can touch.
- A new bug gets its category when it goes into TODO: its number in a `bugs` row of `tools/benches.txt` (one bug can be in two). Four categories hold bugs but have no test of their own: `looks/camera`, `setup/files`, `other/wishes`, `other/tools`; and `link/lag`, whose runs belong to others.
- `py tools/bench_sets.py check` after any change to `tools/benches.txt`, a new source file or a new bug: it names each bug with no category.
- To end a run early, make a file named `stop` in its results folder: the games in progress finish, and the installed mod is put back.
- A run that passes writes its time back into `tools/benches.txt`.
- A list with two builds in it (old and new) needs the PC to itself: the build changes only with every game closed. With one build, another pair of windows may play beside it.
- Which code calls for which subcategory is the last part of `tools/benches.txt`. A new kind of change can miss one: when a fault gets past its category, add the link. `pick --since` also lists the changed parts that asked for nothing.
