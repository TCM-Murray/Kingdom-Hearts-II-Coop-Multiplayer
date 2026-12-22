# Liveness registry: the design (TODO 8.15)

Session 97, 2026-12-06. Your picks: design first, the five weakest first; step 1's benches and step 2 (the core)
before the two-PC run of 1.367-1.370 and 1.373 (section 7). Made from one read-only research pass at commit `e4e5a98`
(four agents: actors, files, effects and weapons, room keys with the API and prior art; one skeptic over all four),
then the advisor's review (its five fixes are in). Benched: step 1 (section 2), step 2 and step 3's three consumers
(section 6). Game facts cite `VERIFIED_OFFSETS.md` (F / L); the held objects are listed in
[`LIVENESS_INVENTORY.md`](LIVENESS_INVENTORY.md). Line numbers drift: search for the name.

## 1. What the registry answers

- **"Is the object at this address still the one I took?"** Nothing else. Which object is the right one (the copy, our
  Sora, the kept Sora, a party slot) stays each file's own role check.
- **Why identity, not a safe read:** the objects we hold sit inside the exe image (F1147), so a stale pointer reads
  leftover bytes and never faults. A `__try` or `ReadAny` stops a crash on unreadable memory, never a wrong object
  (F335).
- **Why not the object row at +0x918:** the copy's row is refilled at each look change (F310, form_look's `Apply`), so
  it would refuse the copy at every Drive or Revert. Kinds whose row never changes (enemies, summons, the stand-in's
  Keyblade) may keep it as a backstop.

## 2. The model: two events, one held value, one check

1. **Load epoch** `live::RoomEpoch()`: +1 when `kInField` goes 1 to 0 (load start, Continue, reload, soft reset: F54,
   F53, F131, F130), when the room changes while in the field, and when co-op is switched on or off. Not at 0 to 1,
   which would drop what a room's first frame took. Nothing is taken while `kInField` is 0.
2. **Address events:** the actor-free hook (`exe+0x3B4E80`, the first line of form_look's `HookActorFree`) and the
   effect maker hook (`exe+0x2BD510`, world_census) store `++seq` for the address in a fixed hash map, cleared at each
   epoch. The actor factory hook (`exe+0x3DF930`, world_census's `HookFactory`) does the same as a 'made here' event
   for the actors it makes, which closes section 8's first risk for them; copy_blade's `Build` and Mickey's spawn
   don't go through it (the skeptic's lead). If it fills, a separate floor rises (every older stamp refused, one log line); the room epoch doesn't move,
   so no file runs its 'room changed' branch mid-room. Step 1's benches: no free bypassed the hook in 9 runs (F1151),
   frees came from the delete pass or copy_blade's Keyblade end, none during an update (F1152), and a same-room
   reload remade most actors at their old addresses after freeing them (F1154): the free event and the epoch both
   catch that.
3. **Held value:** `struct live::Held { std::uintptr_t at = 0, id = 0; std::uint32_t stamp = 0, epoch = 0; };` A plain
   value dropped by `= {}`: 20+ places clear their structs that way, so a slot table would leak.
4. **The check** `live::Same(h)`: `kInField != 0` (one byte), `h.epoch == RoomEpoch()`, `h.stamp >= floor`, and no
   address event at `h.at` since `h.stamp`. O(1), no list walk: fit for hot hooks (`HookEffectStart`,
   `HookPerEntityUpdate`).
   `live::Kept(h, actor)` (2026-12-22) is the question for an actor kept with its take: `Unmoved`, or, when nothing
   could be taken then, still in the actor list. Its last argument is a bit of `KH2COOP_TEST_HELD_GONE` (benches only):
   1 a script's strike, 2 / 4 a waiting capture's grabber / target, 8 the shared move, 16 the Light Cycle rider, 64 the
   crowd. That one is then refused every time, so its not-there branch runs.
5. **Takes, per kind:**
   - Actors: `live::TakeActor(a)` only if `game::kIsActorValid(a)` (a list walk, at take only). An actor seen in its
     own update hook is live, so the copy is taken where it is seen, without the walk.
   - Effects: `TakeEffect(handle)` keeps the part (+0x30) as `id`, a weak backstop behind the maker event: a new
     effect often takes a freed one's address, usually with a new part, but a looped entry remade there kept its
     part (F1155).
   - Weapons: the owner and the weapon as two `Held`s plus the slot; a use needs `owner+0xD60+8*slot == w`,
     `w+0xBF8 == owner` (F336) and `Same(w)`. Our Sora's own weapon actors passed `kIsActorValid` (F1156), and so
     did the copy's Keyblades that copy_blade and form_look build, whose frees reach our free hook (F1164), and
     the stand-in's (F1167).
   - Files: not a `Held` (a file outlives its room and moves): a `FileRef` {entry, name hash, group, size, offset}
     resolved at each use by a walk of the file list, for callers that run on events, not every frame.

## 3. Rules every caller keeps

- **Ends and unplants never wait on `kIsActorValid`.** An ended weapon fails it by design until it is freed, and a
  skipped end leaves the weapon reading let-go files (the F333 crash class). Ends (`EndBlade`, `EndSecondBlade`,
  `EndScope`, the HUD clear, `EndLimitFx`) use the weaker test: slot or owner unchanged and no free event.
- **Free callbacks never call `Same`:** they run inside the free; they compare addresses and read through `ReadAny`.
- **Where the game reads a pointer we planted** (the HUD party entry, the menu owner +0xAE0, the camera target
  `exe+0x718CB0`, the grab scope), the once-a-frame list walk stays, as an AND with `Same`.
- **The free hook's install result is checked** (step 2: `live::FreeHooked`). If it failed, nothing is taken (every
  use takes its not-there branch) and one line says so; co-op on or off already moves the epoch.
- **One writer:** the map and the counters are written in the free and maker hooks and read in hooks and OnFrame; all
  of them ran on one thread in each game of 9 bench runs (F1157), so no lock is planned.
- **Each `Same` gate names what still runs while it refuses,** and its bench checks that: the Mickey pose and downed's
  flash skip both broke there (the review of 2026-12-06). A compare through `ReadAt` against the game's own pointer of
  this frame needs no stamp; writes and pointers handed to the game do.

## 4. The five weakest: the first targets

| Held | Today | Each use checks | Not there | Absent-case bench |
|---|---|---|---|---|
| party_hud `g_thirdActor` | once a frame (`PuppetCloneActor`); nothing in the HUD hooks | `ThirdWanted` and `GaugeUpdateFor`: `Same` with the copy's stamp from puppet before any read or write; `HasStats` through `ReadAny` | the gauge hides (`ThirdWanted` 0); `GaugeUpdateFor` returns without the swap | hud / hud2 with a warp and a same-room reload; `alone` |
| form_look `g_weaponOwnMotions` (now `g_weaponOwnName`) | nothing (R11); safe only through other code | nothing held: the Keyblade's own .mset found again by name at the Revert, one of ours or one in use; a let-go copy doesn't count (your picks, section 7) | the Keyblade keeps what it plays (logged); `UsedByOthers` keeps that file while the Keyblade reads it | formlook --auto --one, and with `KH2COOP_TEST_OWN_MOTIONS_MISS=1`: the lookup misses, the file itself isn't let go |
| mickey_sync `g_loserSora` | non-zero only; `__try` around the HUD and camera sets | while our Mickey is out (HUD, camera, menu owner): `== *kKeptSora` (`exe+0x2A11268`) and `Same`, a refused stamp taken again while the game keeps it; the pose avatar_link sends (a fault-safe read): `== *kKeptSora` only; after his exit (the revive, keeping it lying): `Same` or `== *kPlayerPtr` (your pick, section 7) | the HUD, camera and menu owner stay the game's; the pose sent is the list head's once the game no longer keeps it; `MickeyRescueSora` still says our Mickey is out (hit routing); `MickeySyncFrame` stays the only 'forget', which unblocks input | mickey_coop; `--what fake` (refused through his exit); `--what faketake` (refused at the take and its first ~10 s); no room change mid-rescue (the debug warp waits while our Sora is at 0 HP) |
| downed `g_actor` | once a frame; raw +0xD60 / +0xD68 reads in `HookEffectStart` | `== *kListHead` before each Keyblade read (not `kPlayerPtr`: the copy in an enemy's update, Mickey in a rescue), and `Same` before the weapon branch's re-hide of `DownedAfterUpdate`; not before the flash skip in `HookEffectStart` (a compare; the review of 2026-12-06); the down's own steps keep their old guard (they run in our Sora's own update) | the re-hide waits (the Keyblade stays drawn), its flash is still skipped; `DownedFrame` takes the list head again and the down goes on (your pick 2026-12-06, section 7) | downed / getup with a warp and a Revert while down |
| puppet `g_clone` | `CloneAlive` for HP victims; only `!g_clone` for no-HP victims and the script hit | HP victims: `CloneAlive` and `Same`; no-HP victims and `PuppetTellScriptHit`: `Same` only (a paused copy still counts, as with `!g_clone` today); stamped where `HookPerEntityUpdate` sees it (not at `PuppetFrame`'s commit: a free can land between) | `PuppetPlayHit` false: the HP-only path; `PuppetTellScriptHit` false: its 'NOT told' line | core_hit / orbs with `alone` or a reload while claims wait |

## 5. What stays as it is

- **world_sync's enemy table:** its free callback's swap-remove, `ResetRoom` and the instance bump carry network state
  (netIds, `g_instance` in packets, F53); the registry doesn't replace them. Found in passing, not seen in a run:
  `PlayHitClaims` reads `le`, a pointer into the table, after `PuppetPlayHit` / `PlayEnemyHit`; if the hit handler frees
  the enemy, the swap-remove puts another entry there. Fixed in 9b4c34b (session 97): locals, and the entry looked
  up again after the handler; in 9 bench runs no free came inside a played hit.
- **Network room fields** (packet room keys, the load barrier's key) are not liveness keys.
- **Script-thread pointers** (reaction_sync's `g_info`, world_census's `g_curArgs`): out of scope; F1147 covers actors,
  weapons and effects, not them.
- **Gummi and World Map holders** sit at `kInField` 0, where `Same` refuses everything: out of scope, they keep their
  own rules.
- **Rescue Mickey** (F17) comes back at the same static address every rescue, outside the pool. Settled in step 4:
  mickey_sync's `g_ourMickey` takes no stamp; every use compares against it, and its one call (the leave) checks
  `*kPlayerPtr` first.

## 6. Order of work

1. **Benches before code** (a bench DLL swapped in and restored after; nothing shipped). **Done** 2026-12-06, 9 runs:
   F1151-F1157; the crowd rooms and the stand-in's Keyblade later that night (F1165-F1167, your ask):
   a. one thread-id line each in `HookActorFree`, `HookPerEntityUpdate`, the maker hook and OnFrame;
   b. free-hook coverage: actors the factory (`exe+0x3DF930`) makes against frees through `exe+0x3B4E80`, per room,
      Drive / Revert, Mickey and enemy deaths (L2265), and `kIsActorValid` on weapon actors (L2272);
   c. effect address and part reuse (L2268).
2. **The core:** `src/dll/liveness.hpp` / `.cpp` (epoch, address events, `Held`, `Same`, takes); the free hook's
   result checked; a dev switch (`kh2cmd live fake <copy|sora|address hex>`) that fakes a free event for a held
   object, so every absent branch can be benched; `game.hpp`'s `kIsActorValid` comment fixed (it cites F915 / L2089,
   Experience Boost entries; the facts are the section 1 row and L1602). No consumer yet. **Committed `f672df6`**
   (session 97, build `9a78f67da448`): `liveness_test` PASS; benches live_core and room_smoke PASS on it and on the
   build before the review's fixes (`ab6e8528b012`), saferead on that one only (the fixes don't touch the safe read).
   As built:
   the epoch rule in `Book` (tested without the game); a take refused in the frame of its address's free; `live hold`
   keeps a test value; the names `loser` and `third` come with their holders (steps 3, 4), an address covers them now;
   the weapon take and `FileRef` come with their first consumers.
3. **puppet first** (it gives the copy's stamp the others check), **then party_hud and downed,** one commit each with
   its absent-case bench; then a two-PC run. **Done: puppet `ad7f311`, party_hud `b24797c`, downed `0d0fc75` (your
   option A, section 7; build `de280e5b4df7`); the two-PC run moved after step 4 (section 7)** (session 97; each bench on its own build): puppet `ae62d37db77d`, + party_hud `19564148fd39`, + downed `7b4d1fba1a3a`. As built: `live fake <who>
   <frames>` repeats the fake each frame (1-600) and the benches' `--live-fake NAME,WHO,SECONDS,FRAMES[,EVERY]` sends
   it mid-run; every bench prints each game's `live` line at its end; the new bench `downed_live` (a down in a Drive
   Form, the Revert, then `--what warp` or `fake`). `HookFaceLookup` is left as it is: it reads the copy only after the
   game's own lookup of it in that call.
4. **mickey_sync, form_look;** then a two-PC run. **Done: form_look `8063be6`, mickey_sync `66295aa`** (session 97):
   form_look on `c5e9788d4ccd`, mickey_sync on `28083b9bf82a` and `444d122e7615` (a comment apart). As built: `live fake loser`;
   the bench windows say `[normal run]` or `[FORCED FAILURE CASE: ...]`.
5. **Merges:** the 3 private `kIsActorValid` wrappers, the 4 list walks, `HolderKeeps` / `HolderHolds`, the 12 room
   keys that guard held pointers (7 miss a same-room reload), then effects and files. **5a done `9223c43`** (session 97, your
   word: step 5 before the two-PC run): `live::ActorValid` and the new `live::ActorStaying` (also not being removed,
   `+0x9B8` bit 4) replace copy_blade's `Live` and the two `Staying` (their `__try` dropped: F1153, `ReadAny`).
   **5b done `831bf92`:** `live::Listed`, one walk of the actor list through `ReadAt` (no `+0x120` test, unlike `ActorValid`),
   for world_census, motion_mirror, world_mirror and grab_sync; stand_in keeps its object search. **5d done** (the room
   keys, your word: before the two-PC run): the 7 keys that missed a same-room reload use `live::RoomEpoch()`; a check run
   from a hook keeps the map id beside it (the epoch moves only at the next frame's start), a check in frame code uses
   the epoch alone. **Then (your picks, section 7):** `HolderKeeps` / `HolderHolds` one walk (`c73c31e`); files:
   motion_mirror's Limit holder keyed on the epoch too (`2e24145`), form_look's negative entries matched by name too
   (`7f3998d`), no new type; weapons: the bench `live_weapons` (F1164), then the copy's second Keyblade taken at its
   build and put back only while `live::Unmoved` (`4d94dc7`); the other weapon holders keep their checks (inventory).
   Effects: world_mirror's pairs take their effect and count a same-part remake, the host's call still running
   (`46b657d`); motion_mirror's holders take nothing. Step 5 is done. Then (your pick, 2026-12-07) the stand-in's
   Keyblade is taken at its make and used only while `live::Unmoved` (F1167, `1b13c7f`).

At most 3-4 areas wait for two PCs at any time (CLAUDE.md; your 12-04 rule).

## 7. Your choices (2026-12-06)

- **`g_weaponOwnMotions`:** hold nothing; find the motion file by name at the Revert (not a `FileRef`).
- **Step 1's benches:** before the two-PC run of 1.367-1.370 and 1.373, on this PC with a bench-only DLL that is
  restored after; nothing goes in the friend zip.
- **Step 2 (later that day):** before that two-PC run too, so the mod isn't held up; the 3-4 waiting areas rule stays
  as it is.
- **Downed, on a refused stamp (option A):** take our Sora again from the list head and go on with the down; only the
  Keyblade reads wait for a stamp. Ending the down there (as first built) left a Sora that was still there lying with
  nothing to get it up; downed takes its stamp once, unlike puppet and party_hud, which take one every frame.
- **Step 4 before step 3's two-PC run** (your word, the same evening): one two-PC run after step 4 covers both; the
  3-4 waiting areas rule stays as it is.
- **mickey_sync, on a refused stamp** (step 4): take our lying Sora again while the game's own pointer names it, as
  downed's option A. Built so: while our Mickey is out, the kept Sora slot; after his exit, the revive and keeping it
  lying run while the player pointer names it, since with no take possible (no free hook, a fake) the revive would
  otherwise be left out with input already unblocked (my reading of your pick; your OK, real play to judge). The pose avatar_link sends
  follows the game's pointer alone: with the stamp, a refusal sent our Mickey's pose as our Sora's (you saw the copy
  stand up beside Mickey in the bench `mickey_coop --what fake`).
- **form_look's own motions:** a let-go copy of the file doesn't count (the game can free it under a reader); the
  Keyblade then keeps what it plays, a look you saw (F1159) and kept: a miss should be rare.
- **Step 5 (evening):** before the two-PC run too, each step confirmed by code and benches here ('If anything breaks
  I'll take blame on it'); the two-PC list of section 9 grows with it.
- **The rest of step 5 (night, after the push):** go on with nine areas waiting for two PCs (the 3-4 rule stays as
  it is). Holder walks: one walk, committed. Files: fix the two gaps, no new type; the other file holders keep their
  checks and their rows say which. Weapons: a bench first, then a take for the second Keyblade only (it puts our kept
  pointer back into the copy's slot; the thrown Keyblade gets its weapon from the slot at each call).
- **Effects (night):** first 'the remake check now' (`live::TakeEffect` at each start, `live::SameEffect` beside
  today's part check). After its forced bench crashed (a refused call left our effect with no end), your pick: **count
  only** (F1155's same-part remakes: in one run entries 8 and 9, remade every 2 s, kept their part; the other matches
  weren't looked at): world_mirror's pairs count and log a remake and still run the host's call;
  motion_mirror's holders take nothing (their rows say why).

## 8. Risks still open

- A free that skips `exe+0x3B4E80`, followed by the same kind of object at that address, passes every layer: none in
  9 bench runs (F1151) nor in two crowd rooms (F1165). The crowd's own actor: the factory hook saw its address returned 26-30 times with
  no free through the hook between (F1166); in Ghidra the factory hands back the live crowd controller at each call, for both
  crowds (L2276); nothing takes one.
- The 1000 Heartless on the bench: with one-hit kills (about 3 minutes) the map peaked at 5960 (host) and 3796
  (friend) of the 6144 that raise the floor, no rise (Shan-Yu's swarm: 1540 / 1286). In one run at normal damage
  (about 9 minutes, two scripted Soras) it rose twice on the host and once on the friend (once at 6118: a full probe
  run). Every `live::Same` value was refused at once. The HUD logged the copy out of its third gauge for one frame,
  back the next (how it looks not checked). The copy is taken again from its own update at each frame's step: a use
  between a rise and that step is refused; none was logged. Downed (the party took no HP) and Mickey's weren't
  active: a down's take again is benched only with a fake free. No crash, PASS.
- Effects made by `exe+0x2BD660` / `exe+0x2BD5D0` skip the maker hook (L2213): for them the part is the only backstop,
  and it misses a looped entry remade at its own address (F1155). A remake world_mirror counts still gets the host's
  call (your pick): a stranger effect could be ended or moved by it; 0 counted in the normal `limit` and `ended_loop`
  runs (`mickey_coop` held no pair).
- A refusal is only as safe as its branch: every use in section 4 names its branch; the merges of step 5 need the same.
- Not benched in step 4: a room change mid-rescue (the debug warp waits while our Sora is at 0 HP; the winner's Mickey
  walking through a door would need `--human A`); Mickey's last-HP exit with the stamp refused (it ran once with
  the stamp held, `mickey_real`) and the Mickey-down exit at all (a last-HP rescue is on the two-PC list, section 9);
  form_look's only-a-let-go-copy case.
- From the review of 2026-12-06, low risk, kept for step 5: world_sync's claim paths (`ApplyPartClaim`, `ApplyClaims`)
  hand the copy to `kRecordAttacker` on `CloneAlive` alone, not its stamp, so a refused played hit, turned into an HP
  claim, still records the copy as the attacker; a mid-rescue refusal leaves the camera target and HUD entry 0 on the
  lying Sora the game still keeps (the menu goes back to it at the next build, faketake's log); party_hud's
  `GaugeUpdateFor` guard covers only the frame of the take-out, as before step 3.
- With `PUPPET=0` (kh2coop.ini) the free hook isn't installed (`FormLookInit` runs from `PuppetInit`): every take is
  refused, so during a down our Sora's own update still hides the Keyblade each frame, the re-hide after the
  Keyblade's own update waits (it stays drawn) and the flash skip runs on the list head (until the fix of 2026-12-06
  it waited too: the effect pool flooded, 536 KB, in `downed_live --what refused`). Benched in its
  place by `downed_live --what refused` (the stamp refused through a whole down); `PUPPET=0` itself isn't: the Revert
  while down needs puppet's command hook.
- `SameEffect` means 'not remade', not 'still playing': an effect has no end event, and an ended one keeps its part
  until its block is reused. An effect consumer needs an end event first.
- Whether `kIsActorValid` refuses an address in the same frame as its free is untested; the core refuses a take there
  until the next OnFrame's `live::Frame`, which is where step 1 checked freed addresses (F1153): no gap between them.
- **Prior art:** Volpestyle's KH2 co-op walks the active list before any read of a held actor and requires +0x918 to lie
  in the exe image (a freed clone once read 0x3F800000 there and crashed); for enemies it keys by the spawn links
  +0x9E8 / +0x9F0 (L111), which only spawned enemies have (L309).

## 9. The two-PC run: what to see

Steps 2 to 5 in one run (your word, section 7). After it I read both logs for refusals ('refused', 'liveness') and
each area's counts; you judge what shows on screen.

| Area | Commits | Bench on this PC | What to see on two PCs |
|---|---|---|---|
| core | `f672df6` | `live_core`, `room_smoke`, `saferead` | nothing of its own; no crash through room changes |
| puppet (the copy) | `ad7f311` | `core_hit --by B` (and with fakes), `alone`, Shan Yu | each game's copy shows, moves and hits, through room changes and a scene |
| party_hud | `b24797c` | `hud --by B` (and with one fake) | the partner's HUD slot slides out and back at a Drive and a Revert; its gauge moves; in the logs I count the gauge's out and back lines (a one-frame refusal takes it out and puts it back) |
| downed | `0d0fc75` | `downed_live` (refused, fake, warp), `getup`, `downed` | a down ended by the partner's revive, one by the timer: the Sora stands, moves, its Keyblade back |
| form_look | `8063be6` | `formlook --auto --one` (and with the miss switch) | the Keyblade in idle after a Revert: in the hand and still (spinning or floating = a miss, F1159) |
| mickey_sync | `66295aa` | `mickey_coop` (plain, fake, faketake), `mickey_real` | a Healing Light rescue: the loser's HUD, camera and menu on its Sora, its copy lying in the winner's game, both up; a last-HP rescue (a hit that would KO Mickey ends it, F26): the winner up with half HP, the loser stays down, then up; judge section 7's two readings in play |
| 5a: the actor check's wrappers | `9223c43` | `limit`, `companions --by A`, `blade` | a Limit with a partner, a Drive and a summon: the same companions leave and come back in both games; a Keyblade changed in the pause menu shows on the partner's copy, also during its Drives |
| 5b: the actor-list walk | `831bf92` | `limit`, `room_smoke --warp D,2,34,34,34`, `groundshaker --grab-stop 5`, `storm_rider --what rc` | the friend's enemies and objects as in the host's game, through room changes; Groundshaker's grab with the copy going along; the Limit and RC motions on the copy |
| 5d: the room keys | `6090488`, `77a7cad`, `4c04ec7`, `a7c9cb1`, `6454775`, `d9e8f07` (the heal trace), `ba68d2b` (the ride state) | `groundshaker --gs retry-mid --grab-stop 0 --seconds 150` and plain, `xend --seconds 240`, `cerberus`, `heal`, `move_turn` | Groundshaker's grab, then a Retry mid-grab: after it both Soras move and the next grab works; Final Xemnas's desperation move ends normally in both games; a Drive pressed by both at once as before (one refused when they need the same companion); in the logs, 'grab records dropped' only after a reload. Not benched, watch if it comes: a Retry or Continue during Final Xemnas's desperation move (the friend's Xemnas back on the host's brain, both Soras free), and one during Data Xigbar's sniper scope (the scope ends in the friend's game) |
| 5: holder walks | `c73c31e` | `limit`, the twin end's benches | the friend's Limit effects show and end with the Limit; an enemy effect the host ends ends in the friend's game too |
| 5: files | `2e24145`, `7f3998d` | `limit --by B --reload-mid 2` and plain, `forms`, `larxene_mem` | a reload or Continue during the other player's Limit: no crash, its effects come back with the Limit; Drives and Reverts with looks as before; in the logs no 'left alone' line |
| 5: weapons | `4d94dc7`, `1b13c7f` | `second_blade` and `--what fake`, `live_weapons`; `room_smoke --slot 17 --warp 11,2,3D,3D,3D --then-warp D,2,34,34,34` and `--what fake` | the partner in Valor (two Keyblades) through a Keyblade change and a Revert: both Keyblades in its hands; on the Light Cycle the partner's rider shows its Keyblade through its attacks; in the logs no 'not put back', no 'Keyblade ... forgotten' |
| 5: effects | `46b657d` | `limit` and with `KH2COOP_TEST_FX_MISS=1`, `ended_loop` | effects in the host's fights (Limits, bosses' loops) show and end in the friend's game as before; in the logs, 'made again at its address' near 0 in the friend's summary |
| 5: the map's floor | (no commit) | `apart --done --env KH2COOP_TEST_ONE_HIT=0` (rose 2 + 1 times; HUD out one frame) | the 1000 Heartless played to its end: both Soras, the copy and the HUD as usual (the bench logged the third gauge out for one frame: look for a blink); in both logs, 'the address map filled' and what each holder did after it; if one of you is downed in it, 'downed: our Sora taken again' (your pick 2026-12-07) |
