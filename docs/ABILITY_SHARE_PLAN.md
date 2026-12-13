# Shared Donald and Goofy abilities and Customize settings: plan (TODO 3.27)

Your picks are in `docs/DECISIONS.md` (row 148). It builds on the gear share (`docs/GEAR_SHARE_PLAN.md`,
`gear_share.cpp`): the same packet, the same one-editor lock, the same "in play" gate. Findings F1306-F1313; leads
(Ghidra only) L2336-L2345.

## Status (2026-12-13, session 103)
Design, reviewed (three Opus reviewers: protocol, menus, AP; then the advisor); every pick made. Step A done on the bench: the two hooks and the kit lock on the debug lock (c1043cb, bench `kit_hooks` aee166d: PASS, forced FAIL; F1314-F1320). Step B done on the bench (e8a567b, bench `kit_share` 08d20ba: PASS on 57, with the friend on 20 and `--kit-loop`, forced FAIL; regressions PASS; F1322, F1323). Step C done on the bench (65d2962, bench `kit_share --cap` f750d37: PASS, forced FAIL; regressions PASS; F1324); a companion in reserve counts too (18a9847, bench `kit_share --reserve` 24f21c8; F1325, F1326). Friend zip `friend-pc-597837340b50`; the two-PC check skipped (your word 2026-12-13). Step D done on the bench (b15f812, bench `kit_look` e9e6bff and 3673d7d: PASS on saves 57 and 20, forced FAIL; regressions PASS; F1328-F1331): the gear's look on 15 and 25, one help line on all three lists (your pick and OK 2026-12-13). Two-PC check passed with zip `friend-pc-b1dfd941d97a` (your word 2026-12-13): done.

## What moves (the "kit", per companion: record 2 Donald, 3 Goofy)
- **Abilities** (record +0x54, 80 u16, 0x8000 = equipped): the equipped bit of each ability **both** saves' companion
  has learned, matched by id (and by occurrence, though none repeats, F1313). An ability only one save has keeps that
  save's state. The party's **Auto Limit 0x1A1 is never shared**.
- **Customize** (+0xF4..+0xFF): +0xF4 the battle style; +0xF5..+0xFB one style byte per item id 1-7 (Often / Last hope);
  +0xFC..+0xFF one per styled action ability. Each byte's place is fixed by the item or ability id in tables in the exe
  (L2344: Donald 0xA5-0xA8 at +0xFC..+0xFF, Goofy 0x1A7, 0x1AD, 0x1A9 at +0xFC..+0xFE), so a byte means the same in
  both saves. An ability's style byte moves only when both saves have that ability.
- **Auto-Reload by item id, slot by slot in order** (+0x44 + 2i per item slot i, F1312; your pick 2026-12-13): the
  receiver's 1st slot holding an item takes the sender's 1st slot holding it, its 2nd the sender's 2nd, and so on (slots
  below the slot count +0x12 only); a slot with no match, an empty slot or one with another item keeps its own. The
  sender sends, per item slot, its item and ON / OFF. The game clears a slot's Auto-Reload when its item is replaced
  (F1316): when our own menu puts an item into a slot (screen 9), that slot takes the shared setting of its item and
  place from the other game's last kit, if it has one, and the game's clear is not an edit.
- **Not moved:** level, AP boosts (+8), item slots (+0x34), Sora's anything.

"Same kit" everywhere below means: applying the other game's kit to ours by these rules would change no byte. A plain
byte compare never matches (0x1A1 and the unshared parts differ), so it is never used.

## The lock (one editor per companion for gear, abilities and Customize together)
- "Editing" a companion now also means screens 16-19 (Abilities) or 26-33 (Customize) are on him. The member lists
  themselves (15, 25) never claim, as screen 1 never does for gear: their saved rows change when the list is left.
- **Which member, one function for every screen** (today every check reads screen 1's saved row `exe+0xBEEC32`, which
  is wrong on the new screens): 2-9 that row; 16-19 screen 15's saved row (`exe+0xBEEC30` + 30, plus its scroll at
  `exe+0xBEEC7C` + 30) minus Sora's form rows (bits 1, 2, 4, 8, 0x10, 0x20, 0x80 of the list's +0 u16, read on 16 as
  `exe+0x35EE10` does); 26-33 screen 25's saved row. Both saved rows follow RT / LT (F1314).
  `EditingNow`, the refusal hooks, the back step and the kick all use it.
- One edit counter per companion covers gear and kit. The host's owner, echo and epoch rules are the gear share's
  (rules 1-4). **New grant condition:** the host gives the client a companion only when the client's kit is the same
  kit as the host's (as it gives it only to a client synced to its epoch), so a client never edits from a set the host
  has since trimmed. **Never at the gear's cost:** a kit either side refuses turns kit sharing off for that companion
  (one log line) until the next load, and the grant falls back to the gear rule alone.
- **The epoch stays the gear's** (it guards the bag): a kit change never moves it. After every write of ours (an applied
  kit, the trim) our "last seen" kit is updated, so our own writes never count as changes. A load or `--title` is the
  in-play edge: each side takes the other's kit afresh (the client the host's; the host keeps its own).
- **The story's strip** (gear rule 9) also unequips all his abilities and empties his item slots (F1250: Goofy's
  abilities 6 -> 0 at the Demyx jump). During the client's strip wait (up to 15 s for the host's own strip) the kit
  waits with the gear, so the host's old set never re-equips him in between.
- **Each of the four gear-only checks gets its kit twin** (`gear_share.cpp`): the host applies a client edit's kit
  whatever the gear did (today's `!SameSlots` branch is gear-only); the client takes the host's kit when it is not the
  same kit (today's `Same(b, h)` skip is gear-only); a kit change while our player holds him is an edit; a kit change
  with nobody of ours on him is not one (the host's set: the client follows; the client's: the host's comes back).

## The refusals (two new hooks; buzz = the game's own refusal)
- **Abilities row check `exe+0x361620(code)`** and **Customize row check `exe+0x35C180(code)`** (L2345). Only these
  codes are ever refused: -6 (triangle's toggle on 16, F1318; the quick change on 26 / 27), -10 / -11 (RT / LT,
  stepping 15's rows with the forms or 25's party rows, wrapping, F1320) onto a member the other player has, and a
  row's confirm (code >= 0; on 16 it opens 17 + the row's category, F1318). Back (-2), -5 (square on 16: screen 2) and
  -7 always pass. False from either check refuses each of these (F1319).
- **The lock:** on 16-19 and 26-33, refused unless `MayEdit` (the host named us the editor), as the gear's confirms;
  on 15 and 25 a pick of a companion the other player has, by its row (the code; the check is the gate there, F1319).
  Built in A on the debug lock alone (`KitLocked`); B swaps in `MayEdit` / `OtherHas` with the claim widened to 16-19
  and 26-33, never before it (the client would be refused for good).
- **The cap (your pick):** turning an ability on is refused when the shared abilities' AP plus its cost would pass the
  lower of the two games' free AP. Turning one off or changing a style is never refused. On 16 the row is the cursor's
  (its +2 on, +5 cost, +3 record index from the list copy) at triangle's -6. On 17-19, the sub-choice a confirm opens
  for any row (F1315, F1318), every confirm is refused while the ability is off and its cost passes the cap (any option
  there may turn it on); with it on, none.
- **Back step and kick** (the lists `*(exe+0xBF00F0)`, `*(exe+0xBF0068)` are copies made on entry): when a kit is
  written into the member our screens show, the gear share's back step through the list input `exe+0x2F9440` (which
  the handlers of 16 and 26 / 27 call first, L2345), held until we're back on 15 / 25 (not a fixed 60 frames).

## Free AP, the cap and the host's trim (your picks: cap at the lower; the host trims, both follow)
- **Free AP** = the companion's max AP minus what his unshared equipped abilities cost in that game (0x1A1, and any
  the other save lacks), at least 0. Sent as a u16 with **0xFFFF = unknown**, stamped with the pieces he wears (weapon,
  armors, accessories; never the slot counts, which differ between saves at different story points). A value whose
  stamp doesn't match the pieces he wears in the receiver's game, or from a game not yet synced to the host's epoch,
  counts as unknown (built so in C).
- **Max AP** (sheet +0x18E): read from the companion's own sheet, the pool's in-use slot with his id (F1324; no
  rebuild: the game rebuilds it at a level-up and at the menu's close, F1291). With none (in reserve he has none
  outside the menu, F1325) a sheet is built from his record and given back (F1296, F1326), again (by the code) only when his
  record before the abilities changes, never in a fight nor with a menu open; unknown while none can be had.
  While a gear write of ours waits for its rebuild, ours is unknown (if that rebuild fails it stays so until a load).
- **One cost function** for the cap, the trim and free AP: the item row's +7, equal to the menu's cost on every
  learned ability (F1317). The list's rows of record index -1 were the worn piece's status-entry ability in the one run
  that looked (F1317), free and not in the record: never shared, never counted.
- **The cap** uses min(ours, theirs); with theirs unknown, ours alone.
- **The trim, host only:** with nobody holding the companion and the host's menu closed, if the shared abilities cost
  more than the lower **known** free AP, the host turns its last equipped **shared** abilities off (record order from
  the end; never 0x1A1 or an unshared one) until they fit, rebuilds his sheet, and the client takes that set. No trim
  on an unknown value. The client never trims: of today's `AfterWrites` it keeps the sheet rebuild and max-AP read
  after a write (its free AP must follow the host's gear), and drops the trim loop.
- A game briefly over its AP (before the host knows) is the state F1296 benched: no crash.

## Changes nobody made in a menu
A level-up, a bonus level's ability (OpenKH `Bons` can grant one; whether equipped is unknown), a reload, the story:
in the host's game the set just changes and the client follows; in the client's game a shared ability's bit comes back
to the host's, an ability the host lacks stays the client's own. When an ability becomes shared (the second save learns
it), the host's bit applies, and the trim, if needed, takes from the end, which is usually that newest one.
AUTO_LIMIT=0's clear of 0x1A1 runs at a load, outside "in play", and 0x1A1 is never shared anyway.

## The packet: "KH2e" version 3
Each companion's entry gets the kit: the 80 ability words (160 bytes), +0xF4..+0xFF (12), Auto-Reload held and ON
each item slot's item and ON / OFF (8 x 2), free AP (u16) and its stamp (2): 192 bytes each, about 510 a packet
(under the 1400 the link takes), sent on change and every second. `Block` and its tag check stay as they are (saved tags keep matching).
**Checked on arrival, kit apart from gear** (a bad kit never blocks the gear, nor the reverse): each ability word 0 or
a real ability item with at most 0x8000 set, no id twice; +0xF4 at most 5; style bytes at most 2; slot items 0 or
1-7. Only the bytes we would apply are checked. A refused kit is logged and echoed, nothing else (no epoch: there
is no bag to refund).

## Code
- `companion_kit.cpp` (new, pure where it can be): read a kit, "same kit", apply by id, check, free AP and its stamp,
  the trim's choice. Self-checks at start like `RetagSelfCheck`.
- `gear_share.cpp`: packet v3; the member function; the widened lock and edit counter; the four kit twins; the grant's
  kit condition; the two hooks; the back step's screens and its hold; `AfterWrites` split (rebuild both, trim host-only).
  Every kit write sets `g_rebuild` (the field companion's sheet follows the record, L2337).
- `game.hpp`: `exe+0xBF00F0`, `exe+0xBF0068`, `exe+0xBEEC30`, `exe+0xBEEC7C` (step A); the two checks stay in
  `gear_share.cpp` beside the gear's. Nothing kept across frames but our own values; the lists read only while their screens run
  (screen checked first); `docs/LIVENESS_INVENTORY.md` gear share row updated. Hooks 180 -> 182 (the refusals need them).
- Setting: `GEAR_SHARE=1` turns both on (one lock).

## Steps and benches (each asked first; `tasklist` first)
- **A. Hooks that only log, then the lock.** Done 2026-12-13 on the bench. The logging (`abil_probe --env
  KH2COOP_TEST_KIT_HOOKS=1`, you at the pad; F1314-F1317), then the lock on the debug lock (c1043cb) and its bench
  `kit_hooks` (aee166d: PASS 21 checks; forced run `KH2COOP_GEAR_SHARE=0` FAIL; F1318-F1320); `gear_hooks` PASS
  again on that build; square from Abilities into the gear slots names the right member (`gear_square`, F1321). Not seen yet, for B or
  C: emptying a slot with Auto-Reload ON, the styled places other than Donald's (L2344), a pick on 15 with no list
  (the list was readable there in every run), -6 in Customize (its
  button and whether the check gates it), a locked confirm on 19, 31 and 33, what 19's options do (option 0 changed
  nothing), and where -7 comes from. Jumps (`kit_jump`, F1322): square on the gear slots opens 16 and sets 15's saved row to
  that member; no button found jumps into 26-33.
- **B. The kit and the trim made host-only** (`kit_share`, two copies; the split must come with the kit: a client still
  trimming on its own would fight the host's set every frame; built and benched 2026-12-13, see Status; not run yet: the
  kit after `--title`, a reload, `--strip` or a lost link, the 5 s grant wait, the write-loop stop (`kit_share
  --kit-loop`), the kick from 17 / 32, the gates on 19, 31, 33, Customize's -6; C must also cap the kit-off log line
  apart and back out of a kit screen at a gear write, its max AP being stale): a host change shows in the client by id; a client edit
  lands and is echoed; the grant waits for the same kit; a refused kit leaves the gear sharing as it was; the lock both
  ways; an ability only one copy has (a bench write) keeps its state; 0x1A1 never moves; Auto-Reload with and without
  the item; the receiving game's sheet follows (its AP used); `--title`, a reload, `--strip` (both kits equal at the
  end) and a lost link mid-edit (`KH2COOP_NET_SIM`) end equal; no write loop (the client writes the kit at most once
  per host change); the host trims against its own free AP only. Forced-failure run: the kit off in the client.
- **C. The cap and the other game's free AP** (one copy's companion level lowered by a bench write): a toggle over the
  lower free AP buzzes in both games; a full set with the level lowered makes the host trim, both match; an unknown
  free AP (forced) trims nothing.
  With C's rebuild: `Fits` on the other game's kit runs every frame and looks each ability up through the item
  table's linear scan (`exe+0x3E39A0`); keep its answer per companion by `kit::Hash` (step B left it uncached).
- **D. The look on 15 / 25** (your gear pick of 2026-12-10: dimmed name, help line, buzz) if those lists use screen 1's
  row widget (F1292); else the buzz alone. They do (F1328); built and benched 2026-12-13, see Status; not run yet: a
  member list that scrolls (no bench save reaches one; the rows are stored by index, L2309), and 25's look under the
  real lock (`kit_share` reached 15's only).
- Regressions: `gear_share` (normal, `--over-ap`, `--title`, `--friend-slot 20`, `--strip`), `gear_hooks`,
  `shared_pause`, `party_menu`, `companion_weapons`. Then your check at the pad (the buzz, the look).

## Known limits
- A companion in reserve whose level, AP Boost or pieces change during a fight has an unknown free AP until it ends.
- A trimmed ability stays off, after a save too, until a player turns it back on (your word 2026-12-13).
- An ability one save lacks stays that save's own; its AP counts only against that game's free AP.
- If a game's own unshared abilities alone pass its max AP, its free AP is 0 and the shared set is trimmed to nothing
  until that changes (only 0x1A1 is unshared in every save pair seen, F1306).
## What it costs
- Hooks 180 -> 182; `gear_share.cpp` grows, `companion_kit.cpp` is new.
- Packet v3: both PCs need the new build (a new friend zip).
- First sync: the host's set replaces the client's shared bits and settings, as the gear does; the trim can fire then
  and is saved with the game.
