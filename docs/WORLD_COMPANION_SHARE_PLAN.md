# World companions' gear, abilities and Customize shared: plan (TODO 3.29)

Your picks are in `docs/DECISIONS.md` (row 149): the nine world companions follow Donald's and Goofy's rules in full
(rows 147, 148; `docs/GEAR_SHARE_PLAN.md`, `docs/ABILITY_SHARE_PLAN.md`), either player edits one at a time, all nine
in one build. Findings F1332-F1340; leads L2350-L2354 (Ghidra only). Lines below are `gear_share.cpp`'s unless named.

## Status (2026-12-14, session 104): done on benches
Design: four Opus research reports (packet and ownership; menus and rows; kit, AP and strip; benches and saves), the
advisor's five edits, then three Opus reviews (listing and packet; kit and AP; whether each bench proves its step),
all folded in; your two picks on it (below). Built: the fight check (32ef064, ea02549), step A1 (d44231b, 71f8f30,
8454aff; benches in MODLOG 103 part 15) and step A2 (d109100 the kit, bf359dd the listing; benched on Aladdin, MODLOG
103 part 16): the nine are listed and shared. Steps C (cec33a7, the cap's first-copy line) and B benched on all nine
(MODLOG 103 part 17). Step D's scripted strip built and benched (3922234, MODLOG 104); the real Port Royal strip
doubled the gifts once; fixed (ba1570a), and its rerun with you passed (MODLOG 104). Done on benches, closed on your
word (TODO 3.29); real play with the friend still to see it.

## Who is shared
- **Records:** 2 Donald, 3 Goofy (as today), and 5 Auron, 6 Mulan, 7 Aladdin, 8 Jack Sparrow, 9 Beast, 10 Jack
  Skellington, 11 Simba, 12 Tron, 13 Riku. Mickey (4) has no slots. `HasSlots(c)` is the one test for these eleven.
- **Which ally is here:** each game reads its own party entry for this world (`exe+0x9ACDE4` + 4 * world, slots 1-3,
  in the party or on the bench) and turns a slot into its record id as the game does (L2354): the slot's value & 0x1F,
  0x12 = none; the u16 object at `exe+0x2A25300` + 2 * value, 0 = none; `exe+0x3DFEB0(object)`, null = none; its +0x4C.
  Our own reads, each 'none' branch written and logged once, rather than calling `exe+0x3E3680`, which trusts all
  three. Read every in-play frame, never kept. Step 0 read the right ally in all nine worlds and 'none' in 04/06
  (F1341). **If a later run shows this read wrong in a world,** the fallback is a
  nine-row table of world to record (Olympus 06 Auron, Land of Dragons 08 Mulan, Agrabah 07 Aladdin, Port Royal 10
  Sparrow, Beast's Castle 05 Beast, Halloween Town 0E Jack Skellington, Pride Lands 0A Simba, Space Paranoids 11 Tron,
  The World That Never Was 12 Riku), used only while the entry holds 3.
- **A companion is shared in a frame only when both games' packets list him.** Donald and Goofy are always listed, as
  today (their records are always there). The ally is listed while he is in this game's entry. The two games disagree
  for a moment at a door (each runs its own jump, F1300) or at a story strip: then he is not shared until both list
  him again.

## State per record, kept across worlds
- Every per-companion array becomes `[12]`, indexed `c - 2` (records 2-13; 4 unused). Besides the `c == 2 || c == 3`
  tests (268, 284, 294, 1226, 1270, 1418, 1596, 1648; `companion_kit.cpp` 96), the build widens `Name` (188), the
  weapon kind (482), `g_reserveKey[2][0x54]` (161) and every two-companion loop or index (434, 653, 699, 996, 1022,
  1080, 1154, 1519, 1564, 1569, 1573, 1585, 1606, 1623-1625).
- **The per-frame counters** (hold, kick, kit kick, our and their free AP at 1606) loop over all twelve every frame,
  listed or not, so they wind down while he is away and nothing stale is sent when he is back.
- **The epochs** of all twelve are seeded from the clock at start (today only two, 1519), so a restarted host's
  differ even when its restart goes unseen (1619).
- **The resets** at a load (1572-1583) and at the other game's restart (1623) are made to cover all twelve.
- **Local tracking** (last block and epoch bump, tags, the strip snapshot) runs for each companion listed this frame
  or in the last in-play frame. **Each record's snapshot carries the frame it was taken**, and `StripSeen` acts only on
  a snapshot from the previous in-play frame (today one `g_snapOk` for both, 887, 1003): an ally's snapshot from a
  past visit can never match a later bag by chance and take an item out of it.
- **Everything that reads the other game** goes through one `PeerOf(c)` (null when the other game doesn't list him)
  in place of every `g_peer.X[i]`; the kit follow and take, free AP, the host's trim and the grant run only with it.
- **With `PeerOf(c)` null:** `OtherHas` false; the client's `MayEdit` false (its confirms on him buzz until both list
  him); `Send`'s `inStep` false; the other game's kit-off bit the last one received for him; the host's owner back to
  nobody (as at a quiet link, 1039); a client's unechoed edits lost, resynced when he's back (rule 4); `g_grantWait`
  cleared (else the 5 s grant wait at 798 would turn his kit off at the next ask). `PeerFresh()` stays the link's.
- **First appearance:** the host's first entry for an ally is that companion's first host block of the session:
  rule 4's resync, once per session (`g_syncedKnown` for him starts false, reset only at 1623). Until it the host
  refuses the client's claim (1067): one packet round.

## The packet: "KH2e" version 4
- Header as today without the `editing` byte (16 bytes); the trailing `kitOff` byte goes too. Three entries, each
  `u8 record` (0 = empty), `u8 flags` (bit 0 editing, bit 1 kit off) and today's 257-byte entry (block 36, edits, echo,
  epoch, synced 2 each, owner 1, tags 4, kit 208). Entries: Donald, Goofy, this game's ally or empty. About 793
  bytes (today 532; the receive buffers take 1400); a `static_assert` owns the exact size. Eleven fixed entries
  would be about 2850: too big.
- **Checked on arrival:** the version first, logged once when it differs (an old build's packet differs in size too;
  a peer on another build never gets this far: the link drops all its packets, 'IGNORING the peer'), then the exact
  size; each record 0, 2, 3 or 5-13, none twice. Then each entry's block and kit as today, per its record. 'Donald and
  Goofy always there' was dropped in A1: between two same builds it only caught garbage, and the unlist bench
  (`kit_share --unlist`) sends a packet without Goofy.

## Gear of a world companion
- Armor and accessories as Donald's: one set from either player's bag, slot counts the host's (fixed per companion and
  equal in both saves, F1332), item slots each game's own.
- **His weapon never changes** (one weapon each in all 196 saves, F1339; the game's menu doesn't let it change):
  `Fits` takes a block for c >= 5 only with the weapon equal to the receiver's own record's weapon, else refuses the
  block (one log line). `WriteBlock` then rewrites an equal weapon (no `AddWeaponRow`, 833). `HostWeapon` already
  passes him through (`companion_sync.cpp` 889-895).
- **Tags** in his record's +0x100..+0x104 as Donald's (zero in every save for records 4-13, F1339), kept up only
  while he is listed; **bit 0 (the weapon) masked off for c >= 5** in `WriteTags` (after a load `Flip` sets it for any
  weapon, 384, 331).
- **Slot screen rows:** `ItemSlot` (1270) counts a weapon row at row 0 of screen 2; his slot screen has it (Aladdin's
  Scimitar row, F1343).

## Kit of a world companion
- **Abilities by id and by occurrence:** Sparrow's list holds 0x195 three times in every save (F1340), and today's
  matching takes the first copy (`companion_kit.cpp` 83, 100, 133, 135) while the arrival check refuses an id twice
  (120): his kit would be refused. The n-th copy of an id in ours takes the n-th copy in theirs (as the items'
  `NthSlot`), in `Apply`, `Same`, `Has`, `SharedId`, free AP, the trim and the cap; the check drops 'an ability twice';
  the start self-check's case 0 (190, 197) becomes an occurrence case with the two lists in different orders. Donald
  and Goofy repeat none: nothing changes for them.
- **The cap in the Abilities menu** knows which copy the cursor is on: `CursorAbility` (1361) keeps the row's record
  index (`row >> 24`, today dropped; `DumpAbilityRows` 1490 logs it) through `g_capAbility` (1372), and `OverCap` (1339)
  tests that word's bit (`AbilityOn`, 1327, reads the first copy) and the n-th copy in the other game's kit. Else a
  turn-on of a second copy could pass the cap, and a turn-off of one be refused.
- **Customize:** the styled places from the game's rows (29 rows, L2350) as `kStyled[12][4]` in `companion_kit.cpp`
  (Tron's 0xD7 at place 3, Riku's at 0, 2, 3); an ability's style byte still moves only when both saves have it. Every
  ally's Customize bytes are in range in every save (F1340): the arrival check won't refuse them.
- **AP:** free AP, max AP (his own sheet by +0x260), the reserve sheet (F1326), the cap and the host's trim run per
  record. `AfterWrites` runs only for listed companions; a write in his last listed frame keeps his rebuild pending
  until he is listed again. A world companion's AP is the same at every level (F1348): the two games' free AP for him
  differ only by AP Boost (F1349), his pieces and the abilities one game has alone.
- **In a fight** (its own commit before A1, a gap for Donald too; the reason is the 3.27 plan's 'never in a fight'
  precaution for building a sheet): the sheet rebuilds at 691, 708 and 733 run only when `game::kBattle` is clear or
  the companion has a sheet of his own (`OwnSheet`); else the rebuild stays due (`g_rebuild`) and runs whole once the
  fight is over, its wait said once (`g_sheetWait`). The host's trim of the record runs meanwhile, but only with his
  free AP known: entering a room straight into a fight leaves a reserve companion's unknown until it ends (our load
  reset and `ReserveMaxAp`'s 'never in a fight', from the code). A companion in the party keeps following a write
  mid-fight, as today. **Done 2026-12-14** (32ef064, ea02549): `kit_share --fight` PASS with each game held in a
  fight in turn, the host's trim included; its forced run fails F1, F3, F4's no-sheet check and F5 (F1346).
  Only kit writes were benched in a fight: a gear write there also leaves his free AP sent unknown until the rebuild
  (`g_maxApStale`). The 'rebuilt after the fight' line also comes if he gains his own sheet while `kBattle` is still
  set: A2's benches must not read it as the fight's end.

## The story's strip of a world companion
Both games strip him at their own jump (F1338, Auron at 06/0C). Gear rule 9 is effect-based and fires for him only if
he wore a piece; then it works as for Goofy (each player's pieces back to their own bag). With no piece nothing fires,
and nothing needs to if he leaves the entry by the frame his record is stripped: the other game's old kit is then
never written back onto him (today's code would: the client's kit wait sits behind the gear's strip signal, which a
bare ally never sends). Step 0's loop, blind during the scene, never saw them apart: both had changed by its first in-play frame (F1345). If another
jump strips the record a frame or more first, the client re-equips him from the host's old kit and keeps that until he is
listed again, when the host's stripped set turns it off (Known limits). **The host first:** the host stops listing
him, the client strips later on its own and its strip wait runs out (15 s) with nothing written; the pass is each
bag holding exactly its own pieces, none twice. The debug strip (`gearstrip`) for an ally also drops him from the
entry, as the story does.

## The look
- The help line's names from one table: Donald, Goofy, Auron, Mulan, Aladdin, Jack Sparrow, Beast, Jack Skellington,
  Simba, Tron, Riku ('The Client is editing Aladdin.'). Dimming, the pick refusals and RT / LT already go by record.
- The member rows: `RecordOfRow` reads the list entry's +2 record id (L2316): 7 on Aladdin's rows of lists 1, 15 and
  25, his slot screen matching his record's counts (F1343).

## Code
- `gear_share.cpp`: the above. `companion_kit.cpp` / `.hpp`: occurrence matching, `kStyled[12][4]`, self-checks.
  `avatar_link.cpp` / `gear_share.hpp`: debug 32 `gearlock` takes any record with slots (A2); 33 `gearstrip` too, an
  ally also dropped from the entry (D).
- `game.hpp`: `exe+0x2A25300` (member objects) and `exe+0x3DFEB0` (objentry by object) new; the party entry
  `exe+0x9ACDE4` reused from `companion_sync.cpp`'s `kPartyEntry` (moving it to `game.hpp` is its own commit first).
- No new hooks. Nothing kept across frames but our own values: the ally is read again each frame;
  `docs/LIVENESS_INVENTORY.md` gear share row updated.
- Setting: `GEAR_SHARE=1` covers all eleven. Packet v4: both PCs need the new build.
- Stale DECISIONS row citations to fix with the build's commits (row 149 was inserted, later rows moved down one):
  `aggro.cpp:232` ('row 155', the mission rule is row 160) and `tools/test_extra_copy.py:10746` ('row 177').

## Steps and benches (each asked first; `tasklist` first; forced-failure runs named)
- **0. Probes, one copy, nothing shared** (a probe build, `KH2COOP_TEST_ALLY_PROBE=1`; it builds a sheet, so it
  writes): from save 57, a warp through the nine ally worlds logging each read (expect the nine ids) and 04/06 for the
  'none' branches (Donald and Goofy only); on save 20, the list entries' +2 on Aladdin's rows of lists 1, 15 and 25
  against his slot screen's counts, his slot screen rows, his Customize list as the game shows it against `kStyled`,
  the help bar's text read from memory; `RebuildSheet(7)` with him on the bench and no menu (+0x260 = 7, the pool's
  free count after); a non-zero tag byte written on record 7, saved and loaded in the sandbox. New scenario
  `ally_probe`. Then `sparrow_strip` once more, you at the pad: the frame his entry slot changes and the frame his
  equipped count drops. **Done 2026-12-13, all PASS (F1341-F1345);** the help bar's text read is left to A2's `kit_look` ('Aladdin' read from the bar).
  Only the 0x12 'none' ran; the read's other two (no object, no row) never fired: A2's forced run covers them.
- **The fight check** (its own commit): save 20 (Goofy on the bench), a fight warp (07/03 program 59); while
  `kBattle` is set, a bench write into Goofy's kit: no sheet rebuilt and the pool's free count kept until it clears,
  then one rebuild; Donald in the party follows a write mid-fight. Forced run: the DLL before the commit. Done as
  `kit_share --fight`: the Bazaar 07/01 with programs 0 and the debug battle hold instead of the fight warp (the hold
  ends in place; the save room has no party sheets, F1346).
- **A1. The restructure, Donald and Goofy only** (done on benches 2026-12-14, three commits: d44231b occurrence
  matching and the cap's copy; 71f8f30 `[12]` state and the snapshot stamps; 8454aff packet v4, `Listed` / `PeerOf`;
  `HasSlots` still 2 and 3). Regressions, unchanged: `gear_share` (normal, `--strip`, `--title`, `--friend-slot 20`,
  its forced runs), `kit_share` (with `--reserve`, `--cap`), `kit_look`, `gear_hooks`, `kit_hooks`, `shared_pause`,
  `party_menu`, `companion_weapons`; `gear_share` and `kit_share` also check records 4-13 unchanged in both games.
  New `kit_share --unlist`: Goofy unlisted in the friend's game is shared in neither direction while Donald still is,
  then followed once with no refund. Forced run: `--unlist --env B:KH2COOP_TEST_GEAR_VERSION=3` (one copy on the old
  DLL can't reach the check: the link drops every packet from another build): both log the version refusal, nothing
  shared. A packet's listing and its kits come from the same in-play snapshot:
  `Send` runs outside the `valid` block (F1345: a strip and an unlisting land on the same in-play frame).
- **A2. The allies** (done on benches 2026-12-14: d109100, bf359dd; Aladdin's AP is 20 at every level, so `--reserve`
  raises the host's AP Boost instead of lowering the friend's level, F1348): `HasSlots` widened, the weapon rule, the
  names, `kStyled`, the ally read, the debug commands.
  `--companion 7` on save 20 for `gear_share`, `kit_share` (with `--reserve`) and `kit_look`, each checking the row's
  record against `--companion` at every row it uses, each starting from a bench write that makes the two games differ:
  a host change shows in the client, a client edit lands and is echoed, the lock and the look ('Aladdin' read from the
  bar), his free AP known on the bench (`--reserve` lowers his HP and MP first, as Goofy's R1b: F1342's
  compare ran on records as saved); the tag room change inside Agrabah (07/00 and back), never out of it. The
  weapon rule: a bench write of another weapon on the host's Aladdin: one refusal line, the client's record unchanged,
  tag bit 0 clear. Forced run: the A1 build with `--companion 7` (Aladdin's checks fail, Donald's pass). Also
  `kit_share --unlist` with the host's game unlisting, once while the client holds the grant: A1's run only
  unlisted in the friend's game, and the host's side takes other branches.
- **B. Listing changes** (two copies, save 57, every world's entry holding its ally; it starts in 04/06): the client's
  piece put on its Aladdin there, before Agrabah is entered; in Agrabah the first-appearance refund, once. Then one
  copy's entry slot for Agrabah written to 0x12 for 5 s, the host's Aladdin bench-written meanwhile: the client
  unchanged, then one follow when the slot comes back. Then to Halloween Town and back: a kit write on the host's
  Aladdin while away is followed on return with no new refund; a gear write while away moves his epoch and resyncs
  once. **Done 2026-12-14** (`gear_share --companion 7 --listing`; the slot write is debug 32 0x207; MODLOG 103 part 17).
- **C. More worlds:** Mulan (save 10), Jack Skellington (57 + the Lab warp), Tron (57 + a warp, place 3): a gear change
  and an ability toggle both ways, a styled byte; Sparrow (save 31 or 32): three 0x195 copies asserted in both games,
  the 2nd or 3rd toggled with its bit unlike the others, compared by word index; then the client's 1st copy zeroed
  (lists differ) and the toggle again. Sparrow's `--cap` run proves the cap used the row's record index, not the
  first-copy fallback (`AbilityWord`): a log line or count when the fallback fires, none in the run; A1's benches
  couldn't tell them apart (Donald and Goofy repeat no id). **Done 2026-12-14** (cec33a7 the line; MODLOG 103 part 17):
  `kit_share` and `gear_share --companion N` for all nine (`--warp` to their rooms from save 57; Sparrow from 31, Mulan
  from 10), S0-S3 for Sparrow (row 6 = his word 8, F1350; no fallback line in any log). Auron in save 57 has nothing on
  (L2352), so the bench turns his styled abilities on first; Riku's Customize row 1 is his place 3 (0xBB).
- **D. The strip:** `gear_share --strip host|friend --companion 7`, both orders, once bare and once with a piece the
  other player gave; the pass per order as above. Forced run: a test delay on the debug strip's entry drop (the
  re-equip must show, then end at the rejoin, the entry put back by a bench write). Then the real Port Royal strip,
  two copies from the comparison file's save 69, you at the pad (new work: `sparrow_strip` is one copy today).
  **Scripted part done 2026-12-14** (3922234, MODLOG 104): debug 33 for an ally banks his pieces, unequips his
  abilities and drops his entry place (later places up, the bench 0x12), before the frame's listing; `+ 0x100` drops
  him 3 s late. In this scripted strip (an in-play frame right after an in-play snapshot) he isn't listed by both
  games at his strip, so each takes the other player's piece back and neither waits (Goofy's friend-first wait can't
  start for him). Aladdin both orders, with gifts and `--bare`: PASS; `--strip late
  --bare`: the friend re-equips him from the host's old kit until the rejoin (forced PASS). The real Port Royal run is
  `gear_share --demyx --companion 8 --coop --slot 69 --human A` (its setup reached the handover once, not played).
  `companion_sync`'s `FollowParty` returns when the bench is nobody, so a strip's change from bench to nobody makes
  no swap.
- Then your check at the pad.

## Known limits
- An ally the two games don't both list (a door between their jumps, a strip in one game first) isn't shared for those
  frames; nothing is written to him meanwhile, and the client's confirms on him buzz with no help line. The two saves'
  entries agreed for every ally world in all 34 host / client save pairs; a mismatch lasting over 5 s on a fresh link
  logs one line.
- If a strip changes his record a frame or more before his entry slot (never seen apart by our in-play loop at Port Royal's, F1345), the client keeps him
  re-equipped from the host's old kit until he is listed again; the host's stripped set then turns it off.
- If an ally's story strip comes after an out-of-play frame (a scene before the jump), our strip check has no
  fresh snapshot and takes nothing back: each giver's piece would be in both bags, as Goofy's `--strip load` case.
  Port Royal's did: in one two-copy run each gift ended in both bags (MODLOG 104, F1351). Your pick: fixed generally
  (ba1570a): across a jump the check counts when he left this world's party entry; Port Royal's rerun passed. Goofy's with event 412 watched rests on L2355. A save load leaving him out of the same world's party,
  bare, every piece's bag count up, would still count: the DLL has no save-load signal.
- Mulan's line says 'Mulan' where the game's menu may still say 'Ping' on the first visit.
- Whether an ally's style byte changes how he fights isn't benched: we only copy the byte the game reads.
- A failed sheet rebuild leaves his free AP unknown until a load (as for Donald today).

## Your picks on the plan (2026-12-13, DECISIONS row 149)
- **Tags in their records:** yes, as Donald's: each world companion's record gets the tag bytes (+0x100..+0x104)
  written in both saves while he is listed (unused by the game, zero in every save, F1339).
- **The first-appearance refund:** yes: the first time both games list an ally in a session (in practice, on first
  entering his world together), the host's set becomes his and the client's own pieces on him that it lacks go to the
  client's bag.

## What it costs
- `gear_share.cpp`'s arrays grow six-fold (still under 10 KB); `companion_kit.cpp` grows a little.
- Packet v4, about 793 bytes, sent on change and every second: both PCs need the new build (a new friend zip).
- Benches: `--companion` on three scenarios (`kit_share` is the big one), the new `ally_probe`, a two-copy
  `sparrow_strip`.
