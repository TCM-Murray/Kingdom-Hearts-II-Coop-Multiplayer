# Liveness inventory: the game objects the DLL holds across frames

**The map of held objects, kept after TODO 8.15** (your pick, 2026-12-06): the registry (`LIVENESS_REGISTRY.md`, `live::`)
holds the shared rule, this file every holder and the check it uses. Every commit that adds or removes
a game object kept across frames adds or removes its row here (in its file's table, rule codes as in section 1), and a
commit that changes such an object's rule updates its row.

A snapshot for TODO 8.15, the liveness registry ([`CRASH_RISK_REVIEW.md`](CRASH_RISK_REVIEW.md) section 3 pattern 1
and 5.3.4; [`DEBT_REVIEW.md`](DEBT_REVIEW.md) step 3). Made 2026-12-04 (session 95) at commit `ae3c716` by a
read-only agent; every line number is from that commit. The 172 references in section 2's first column were checked
by a script against it (171 name their variable on that line, one a struct field it holds); the other line numbers
(checks, clears) only by the agent. The five weakest (section 4) were read again by hand the same day. Nothing here was run in the game. Line numbers drift: search for the name.

**Short version:** about 165 game objects (the agent's count) held across frames in about 30 files, in 145 table rows
(a row can hold several). At their weakest use, 21 rows were guarded only by `__try` and 8 by nothing at all; since 2026-12-22 three are left on
`__try` (the carpet's twin ride, whose guard waits for a carpet bench; `g_curArgs` and a debug command, both only for
logs and tests) and one on nothing (reaction_sync's `g_info`, out of scope by your pick). Actors alone have 8 different "is it still the same object" rules, and a
room change is detected through 5 different keys. The registry starts with the five weakest (your pick, 2026-12-04).

## 1. How to read the tables

All files are in `src/dll/`. **Rule codes** (the weakest use first):
- R1: the game's own check, `exe+0x3BA720` (`game::kIsActorValid`).
- R2: our own walk of a game list.
- R3: a saved handle is decoded.
- R4: the game's slot is read again and compared.
- R5: a frame or time stamp.
- R6: a saved identity (object id, row, room epoch, file place, effect part).
- R7a: cleared by the game's actor-free hook (`form_look.cpp` HookActorFree, `exe+0x3B4E80`).
- R7: cleared only by one of our own events.
- R8: only compared, never dereferenced.
- R9: fault-safe read only (`SafeRead` / `ReadAny`).
- R10: only a `__try`.
- R11: nothing.
- R12: the liveness registry's stamp (`live::Same`, `src/dll/liveness.hpp`; TODO 8.15 step 3 on).

**Try column:** Y = the weakest use is R10 (a `__try` is its only guard); none = R11 (no guard); N = a real check at
every use, or the pointer is only compared.

## 2. The held objects

**puppet.cpp**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| :233 g_clone, g_cloneHeld | actor (copy) | ptr + room + frame + stamp | R9 in the blend log (2026-12-22); R12+R10 in PuppetPlayHit and PuppetTellScriptHit (CopyHeld; HP victims also CloneAlive; with no copy in the room PuppetPlayHit takes our own field Sora from the list head, read there, TODO 1.331); otherwise R5+R6+R3 | CloneAlive :2010, through PuppetCloneActor; PuppetCopyDrawn (2026-12-10, TODO 1.388 / 1.402: motion_mirror's CopyHere, for an effect drawn at the copy during a clash's update pause) has the same checks without the frame stamp; stamped by TakeSeen in HookPerEntityUpdate; PuppetCloneHeld gives the stamp | room or load (with its stamp); refreshed from updates | N |
| :238 g_cloneSeen | actor | ptr | R8 | - | :3693; load :3671 | N |
| :237 g_removed | actor | ptr | R8+R7 | - | room or load :3685 | N |
| :256 g_actor | actor (the copy we drive) | ptr | R8+R7; R10 only with the test setting `KH2COOP_PUPPET_COLLIDE=0` | Release writes its no-collide flag back only if it was saved, which the default (1) never does | Release | N |
| :251 g_holdActor | actor | ptr | R8+R7 | - | :3681, :3691 | N |
| :246 g_lastPlayer, :244 g_exPlayers[] | actor (our old player bodies) | ptr | R8+R7 | WasPlayer :2713 | load :3672-3673 | N |
| :535 g_eulerOn | actor (copy) | ptr | R8 | - | :559 only; not at a room change | N |
| :845 g_ourBlendActor | actor (our Sora) | ptr + motion | R8 | PuppetOurMotionBlend :3415 | never | N |
| :189 g_forceCtrl | motion controller inside an actor | ptr | R8+R7 | HookFindMotion :853 | Release :340 | N |
| :1756 g_quietHit | hit record | ptr + frame | R8+R5 | PuppetQuietHitReaction :3419 | ages out | N |
| :169 g_debugDoneActors[] | scene Soras (debug command) | ptr | R8 | - | :3245 | N |
| :2395 g_copyHookSeen, g_ownHookSeen, :2520 g_bodyWatch, statics at :2750, :2761, :3399 | thread or actor (log dedupe) | ptr | R8 | - | never | N |
| :720 g_hookedPlayerThread | script thread (the copy's last hook, TODO 1.408) | ptr | R8: only compared with `copy+0xD48` read again at each ask | - | never (a reused address only skips one log line) | N |
| g_probeThread (TODO 1.288 research; 1.414, 2026-12-17) | script thread (the copy's hook) | ptr + call count | R8; its owner +0x60 read with R9 before the held step, never after it (the step can end the thread, L2392) | HeldStepProbe: compared with that frame's hook | at another thread | N |
| g_partyAskThread (2026-12-27; TODO 1.421) | script thread | ptr + frame | R8+R5: compared with the thread that runs now, only in the frame it was noted | PuppetPartyCopyAsked | PuppetPartyAskOver | N |

**Small files**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| solo_copy.cpp:100 g_seen[].group, :102 g_riderGroup | spawn group | ptr + room | R8+R6 | NoteRecord :117 | never (ring) | N |
| spawn_step.cpp:55 g_actor | actor (our Sora) | ptr | R8+R7 | SpawnStepBeforeUpdate :168 | flag off at a load :156 | N |
| new_game_menu.cpp g_pair (TODO 5.40) | two 2D sprites of ours (the summary's Play Style line), in game memory | ptr, kept for the run | R2: the game's own list check `exe+0x166E20` before each init; used only inside the NEW GAME window's hooks while it runs (g_open, its sprite block non-null); remade at each window open (their sequence points into the window's layout); the window's busy check waits for them | HookSummary, HookBusy | never freed | N |
| roxas_voice.cpp g_added (Roxas branch, R3) | sound bank 3 (the engine's; we add it, F1483) | flag only, no pointer; a body's voice object is decoded at each line, never held | R7 (our add's done callback) + R2 (the bank list walked at each room's voices) | HookRoomVoices: BankListed | the walk misses it: flag off, added again from our buffer | N |
| crown.cpp:56 g_player, g_playerWork | actor and its model work | ptr | R8+R7 | FieldFrame :158 | out of the field :161 | N |
| crown.cpp:56 g_copy, g_copyWork | actor (copy) and its model work | ptr | R8+R4 | FieldFrame :158 | :161 | N |
| crown.cpp:57 g_sceneDone[] | scene Soras | handle (compared only) | R8+R7 | SceneFrame :125 | :152 | N |
| copy_sheet.cpp:78 g_copy, :79 g_refused | actor (copy) | ptr | R8+R4 | Swap :180, Step :220 | :223 | N |
| companion_heal.cpp:65 g_items[].companion | actor | ptr + ms | R8+R5 (4 s) | CompanionHealItemForCopy :200 | on use :204 | N |
| companion_heal.cpp:71 g_seen[].companion, .action | actor / action record | ptr | R8+R4+R6 | SeenFor :86 (compared, never read) | a room change or a reload of the same room (load epoch beside the map id, step 5d) | N |
| coop_save.cpp:59 g_real | the game's save container | ptr | R4 | CoopSaveSelect :179 (reads kContainer again) | never; replaced :193 | N |
| story_sync.cpp:502 g_lostBox | chest box in the item window | ptr | R8+R7 | AskLostIcon :508 | :522 | N |
| liveness.cpp g_test, g_fakeAt | actor address (dev command 'live') | ptr (+ stamp) | R8+R12: never dereferenced (an address for the book's events and `kIsActorValid`) | Debug | a new 'live hold' / the fake's last frame | N |

**grab_sync.cpp**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| :260 g_grabber, g_grabberHeld | actor (the grabbing enemy) | ptr + stamp | R12 (`TakeActor` at the grab's start, StartGrab) + R8 (compares) | `live::Same` before Trace reads it and before the let go passes it to AggroBossActedOn; else no boss pick (logged) (2026-12-09); Model reads through ReadAt; `GrabSyncCopyHeldBy` only compares it with the actor `HookCanHit` was given (no read, 2026-12-10) | never (overwritten at the next grab) | N |
| :283 g_cameraBy, :306 g_bothBy | actor (camera owner) | ptr | R9 (log Model) + R8 + R7a | - | :3296; free hook GrabSyncOnActorFree :3776 (:3781) | N |
| :320 g_launchBy | actor | ptr + frame | R8+R5 (60 frames) | GrabSyncCopyLaunchedBy :3552 | never | N |
| :326 g_parkedPlaceBy | actor | ptr + ms | R9 (log) + R5 | QueueParkedPlace :2519 | only its flag is cleared | N |
| g_captureBank, g_captureMotion (Roxas branch, R3) | motion file a replayed grab put on our Sora (`actor+0x2B8`) | ptr + motion | R8: compared with our Sora's `+0x2B8` read again at the let go, never read through | EndStuckGrab | the next grab overwrites it; a stale one only fails the compare | N |
| :270 g_rideThread | thread (copy +0xD48) | ptr | R8+R4 | fresh read :4027 | :741, :4055 | N |
| :317 g_flashes[].by, :690 g_early[].by, :2099 g_arenaBy, :2107 g_arenaParked, :2412 g_partyWarpBy | the script actor of one call | ptr + frame | R8+R5 (at most 1 frame) | ReleaseFlashes :658, SendEarlyMotions :714, ArenaCall :2118, SendParkedArena :2152, PartyWarpPlace :2424 | next frame | N |
| :405 g_victims[].grabber, :409 g_capturedBy[] | actor | ptr | R8+R6 (load epoch and map id); GrabSyncCapturesCopy only compares `g_capturedBy[1]` with a caller's fresh boss | ClearVictimsOnRoomChange :763 | on a map change or a reload of the same room (step 5d; one log line when it drops any) | N |
| :414 g_controlOffBy | actor | ptr + tick | R8+R7 | ControlStillOff :419 (compared, never read) | :3163; ClearVictimsOnRoomChange at the next grab or aggro call after a room change or reload (lazy: compared before that) | N |
| :596 g_ourWhiteBy | actor | ptr | R8+R7 | OurWhitein :607 (compared, never read) | its whitein :603; ClearVictimsOnRoomChange, lazy as above (OurWhitein doesn't call it first) | N |
| :841 g_offCarpetCopy | actor (copy) | ptr + since | R8+R4 | KeepCopyOnCarpet :845 | same function | N |
| :874 g_jumpCopy | actor (copy) | ptr + since | R8+R4 (compared only) | KeepCopyRiding :878 (TODO 1.373) | same function | N |
| :977 g_shotBase | scene camera base matrix | ptr | R8+R4+R5 | LogShotFrame :1001 | :3979 | N |
| :1278 g_flownOn | actor (our Sora) | ptr | R8+R7 | :1869 | never (only its flag) | N |
| :1415 g_carryWait | rider actor + parent handle | ptr + handle + row | R4+R3+R6 | KeepRiderOn :1433 | same function | N |
| :357 g_attachParent, g_attachRow (TODO 1.418) | our Sora's parent at the host's attach | handle + row | R3+R6 | FollowAttached (our Sora's handle and the actor's row equal the stored ones) | kOpDetach / kOpRelease of our Sora, the next attach | N |
| :1464 g_scopeActor, g_scopeRow | actor (the game keeps it raw too) | ptr + row + load epoch | R2+R6+R7a | ScopeStillThere :1498 (`live::Listed`, `live::RoomEpoch`) | EndScope :1489, free hook | N |
| :2179 g_shotCheck | the owner by netId + the camera's base matrix ptr (log only since 2026-12-24, TODO 1.418) | netId + ptr | R6+R8+R5 (5 frames) | ShotCheckFrame: the owner found again by its number, the base only while the game's own pointer still names it | same function | N |
| :2114 g_ride | 2 actors | ptr + epoch + model + 3600 frames | R6+R8+R5 | RideEndPlace :2192 | same function | N |
| :2252 g_jump | 2 actors | ptr + epoch + 30 s | R8+R4+R6+R5 | JumpSoras :2257, JumpFollowFrame :2400 | :2380 | N |
| :2660 g_follower (.copy, .cameraBy) | copy + boss by netId | ptr + netId + epoch | R4+R6; cameraBy R8 | FollowerCopy :2670, FollowerFrame :2936 | FollowerOff :2797 (cameraBy never, :2798) | N |
| :2974 g_protected[] | 2 actors | ptr + room-load count | R6+R4+R9 | NoteProtect :2976 | same function | N |
| :3022 g_second | actor | ptr + frame | R4+R5 | CheckSecondCapture :3046 | same function | N |
| :3609 g_lead.holder | actor (boss) | ptr + epoch | R8+R6 | GrabSyncHostLeads :3612 | new epoch | N |
| :4842 g_thrownBy[5].weapon | weapon actor (the copy's thrown Keyblade; a companion's thrown weapon, one record a slot) | ptr + bone | R8+R4 (no stamp: the weapon comes from its holder's slot at each call; your pick 2026-12-06) | GrabSyncThrownWeapon :4844 | same function (its holder's catch, or no state for 0.2 s, a companion's 1 s) | N |
| g_block.by, g_block.copy (TODO 1.387, 2026-12-10) | actor (the kBothBlocks boss), actor (copy) | ptr + world sync epoch + frame | R8+R6+R5 (4 s) + R4 | InBlockWindow (the boss compared with the caller's live actor before its motion is read), BlockSoras (the copy compared with a fresh PuppetCloneActor, our Sora a fresh list-head read) | BlockFollowFrame after 4 s | N |
| g_block.capture[], g_block.push[] | the act's call arguments (the boss tagged) | values | R8 (made again only inside that boss's own run, InBlockWindow) | RepeatOnOther: the other Sora's handle decoded again | with g_block | N |
| g_strikeHit[].attack, g_strikeBy | attack, actor | ptr + frame | R8+R5 (2 frames) | only compared | overwritten | N |
| g_flagHold (TODO 1.394) | the boss and its script's flag address | ptr + address + frame | R8+R5 (same frame) + R9 | PutFlagBack: the running script's actor compared, ReadAny before the write | the boss's next trap call, or the next frame | N |
| g_combo[2] (TODO 1.394) | boss, its combo thread, our Sora or the copy | ptr + thread's +0x60 + epoch + frame | R8+R5 (kComboFrames, 2 s) + epoch | GrabSyncComboPlayer: running thread and asker compared, +0x60 read again; ComboVictim: the Sora compared with ours / PuppetCloneActor() now | its Sora's next combo capture, or dropped at a failed check | N |
| the static `touched` in GrabSyncHolds (2026-12-27; TODO 1.287) | actors (the script's, the Sora it struck) | ptr + frame | R8+R5: `who` counts only in the same frame, for the same running script, and only if it is the copy or our Sora now | the 1/209 call | at the next 1/309 | N |
| g_playerBody.from | actor (our old body as a die becomes another die or card, TODO 1.506) | ptr + frame | R8+R5 | BodyPending: only compared with the player's body; the game makes the new body before it frees the old (Ghidra) | once the state ran, or 60 frames | N |

**shared_move.cpp**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| :78 g_acts[].actor | actor (Xemnas) | ptr + frame | R9+R5 | SendStart, IsModel (`ReadAny`, 2026-12-22) | ring only | N |
| :90 g_own | actor (the friend's Xemnas) | ptr + load epoch + since + stamp | R12+R6+R5 | taken at the start; `live::Kept` each frame (gone: the move ends, he goes back to the host's brain) and in SharedMoveHoldsThread (2026-12-22) | End :228 (:235): let go and control back on (its 1/43, the frozen bits clear, or 60 held runs / 300 frames after the let-go: TODO 1.369), the load epoch (a room change or reload, step 5d), 10800 frames | N |

**world_sync.cpp**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| :363 g_enemies[].actor | actor (every bound enemy, object, NPC) | ptr + objId + serial + hp | R7a+R5+R6 | SameEnemy :401 (only when tracked again), AgeEnemies :441 (30 frames) | WorldSyncOnActorFree :2680; ResetRoom :368 (:3094) | N (the frame loops sit in one `__try` in WorldSyncFrame :3086) |
| :579 g_mirrors[] | actor (companion) | ptr + netId | R4+R8 | UpdateMirrors :599 | UpdateMirrors | N |
| :596 g_ourPartners[] | actor (Limit partner) | ptr | R4+R7 | CompanionSlot :718 | :611 | N |
| :697 g_borrows[] | actor | ptr + objId | R4+R5 | UpdateBorrows :787 | ReleaseBorrow :741 | N |
| :838 g_madeFor[], :888 g_born[] | actor | ptr + epoch or objId | R8+R6+R7a | MadeForNetId :844, MadeActor (a Mushroom's copy, by net id; TODO 1.462), BornWaits :910 | free hook :2697, :2699 | N |
| :1427 g_hitClaimFor | actor | ptr | R8+R7 | :3060 | :2482 | N |
| :1443 g_recEnemy, g_recAttacker | 2 actors | ptr | R8 / R7 | HitAttacker :1446 | :1449 | N for g_recEnemy; the attacker is read raw downstream (callers' `__try` not checked) |
| :1914 g_setTraces[] | actor + motion set + clip | ptr + objId | R8+R6 | SetTraceFor :1917 | epoch | N |
| :2004 g_debugBossDone[] | actor | ptr | R8 | - | :2033 | N |

**world_mirror.cpp**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| :346 g_queue[].actor | actor | ptr + frame | R8+R5 (6 frames) | SendQueued :609 | :620 | N |
| :368 g_hostEffects, :371 g_hostEffectParts | effect instance | handle + part | R3+R6 (no take: host side, its part decides a send; 8.15) | EffectPart :529 (used :1590) | :2155 | N |
| :471 g_effects[] (.held) | effect instance (our copy of the host's) | handle + part + stamp | R9 in the research loop (2026-12-22); otherwise R6+R3, plus R12 (`live::SameEffect`, taken after its start) that only counts a remake: the call still runs (`46b657d`, your pick) | OurEffect :1430, EndedNotFinished :554 | :1111; not at a room change | N |
| :391 g_vacuums[] | vacuum record | ptr | R2 | VacuumListed :703 | :749; also when the host's handle comes again (2026-12-23, TODO 1.443) | N |
| :456 g_attacks[].owner | actor | ptr + stamp (`held`) | R12 | taken when made; `live::Kept` before a strike is sent and before the attack is put down as its enemy's (2026-12-22); gone: the strike isn't sent, and is logged. An older entry with the same value is dropped first (the game gives a value again, F1521) | :2061; not at a room change | N |
| :488 g_groups[].ours | a plain number | script value | - (no object) | none needed: a combo group is a counter the game adds 1 to (`exe+0x3CF490`, L2457) | ring only | N |
| :781 g_pictures[] | HUD picture | handle | R6+R3+R2 | PictureAlive :808 | picture gone | N |
| :949 g_ownFx[] (.fx, .actor; .early: started before the bind; .nth: which of that entry's) | effect instance + owner actor | ptr + entry | fx R8+R6+R2+R9; actor R7 | EndOwnTwin, HideEarlyTwin (LivePart, `live::HolderHolds`), OwnFxGone | when its end is sent or run | N |
| :437 g_toggles[].actor | actor | ptr | R8 | RepeatedCall :1657 | ring | N |
| :421 g_hostStates[].key | actor offset or effect handle | u32 | R8; effect keys R3+R6 | at the state call | ring | N |
| :1855 g_hiddenChecks[] | effect instance (research) | handle + part | R3+R6+R9 | the research loop | after one check | N |
| g_digits[] | effects (a number's digit and its twin over the other Sora) + the boss actor (TODO 1.496) | handle + effect part + stamp | effects R3+R6, the twin R12+R6 (`live::TakeEffect`, `live::Unmoved`); boss R2 (`live::Listed`, `live::HolderHolds`) | DigitsFrame, each frame | EndDigitTwin: the digit ended, a room load, five numbers at once | N |
| g_hostEffectBy[] | actor a host effect is bound to (TODO 1.496) | ptr + effect id | R8 | NoteDigit | the slot's next effect | N |

**crowd_sync.cpp**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| :106 g_member[] (and g_index :109) | crowd member record | ptr + index | host R4+R7+R6; friend R8 | `g_ourRun` (2026-12-22): the running controller's member list (+0xBF8) is the one our members were numbered in, else none is touched; then g_gone, set by CrowdSyncHostMember, and the layout | rebuilt at each area setup, NumberMembers :158 | N |
| :110 g_list | crowd member list | ptr | R8 | :370 | each setup | N |

**copy_blade.cpp and form_look.cpp**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| copy_blade.cpp:87 g_copy | actor (copy) | ptr + `Held` (g_copyHeld) | registry + R1+R4 | `live::Unmoved(g_copyHeld)` in CopyBladeSpawnStep: a load of the same room gives the next copy the same address (F1802); `live::ActorValid` in Copy | in CopyBladeSpawnStep when not valid | N |
| form_look.cpp:110 g_copyWas | actor (copy) | ptr | R8+R4 | compared with PuppetCloneActor :643 (FollowMovedFiles :642) | :2108 only (room gone or a new copy) | N |
| form_look.cpp:149 g_ownBody | actor (our body, research) | ptr | R8+R4 | :2211 | never | N |
| form_look.cpp:254 g_fx (.copy, .pax, .entry) | actor + PAX + file entry | ptr + file identity | R8 / R6+R2+R9 | CopyFxLive :280 | :324, :777 | N |
| form_look.cpp:384 g_burst.copy | actor | ptr + obj + steps | R4+R5 | BurstStep :396 | at each use | N |
| form_look.cpp:123 g_ended[] | weapon actor (our ended second Keyblade) | ptr | R8+R7a+R5 | HookActorFree :185, EndedPending :167 (30 s) | :194 | N |
| form_look.cpp:141 g_secondBlade, g_secondHeld | weapon actor (copy +0xD68) | ptr + stamp | R4 (+R6); the put-back R12 (`live::Unmoved`, taken at its build; `4d94dc7`) before its block is read | EndSecondBlade :876 (reads the slot again) | :783; not at a room change | N |
| form_look.cpp:142 g_secondPending | object-table entry | ptr | R8 | :2229 | several places | N |
| form_look.cpp:139 g_wornEntry[], g_wornPlace[] | file entries / file places | ptr | R7+R8+R9 | FollowMovedFiles :642, behind the g_copyWas test | :799, :2114 | N |
| form_look.cpp:140 g_weaponOwnName | file name (the copy's Keyblade's own .mset) | name | R6: found again by name at its one use; a let-go copy doesn't count | SetWeaponMotions (LoadedEntry at the Revert; not found: the Keyblade keeps what it plays) | overwritten (KnowCopy, FormLookBladeRebuilt) | N |
| form_look.cpp:1178 g_negEntry[], g_negPlace[], g_negName[] | file entries (our negative groups) | ptr + name | R6 (group below 0 and the name we asked for: NegOurs before a write, let-go or free; `7f3998d`) + R7; FormLookAfterLayout :1882 only R9 | - | NegForget :1701; room :2294 | N |

**motion_mirror.cpp**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| :1238 g_allyThrown[5].holder | companion actor whose weapon is off its hand | ptr + its motion + time | R4 (only compared; used while it stands in a party slot, with the weapon read from it anew) | EndAllyWeapons | same function (the catch, no longer mirrored, or 1 s with no state) | N |
| :222 g_unnumbered[] .target, .source | actor | ptr + stamp each | R12 | taken when queued; `live::Kept` in SendNumbered (2026-12-22): target gone = the capture is dropped, source gone = it goes at once without a number, as when its 5 frames are over | :1246 (5 frames) | N |
| :248 g_kept[] .actor, .bank | actor + motion bank | ptr | R8+R4 | PlaysSentMotion :1489, MotionMirrorKeeps :2706; LeaveLimitMotions at every file change: listed and still on that bank | :2754 when seen again; at a room change too since 2026-12-23 (TODO 1.443); before its Limit's file goes or moves (TODO 1.464) | N |
| :248 g_kept[].ride (+ rideObj) | actor (board) | ptr + objId | R6+R2 | IsSource :1833 | :2522 (room or copy gone) | N |
| :272 g_limitFxPax, g_limitFxEntry | PAX + file entry | ptr + entry + room + load epoch | R6 (map id and load epoch; `2e24145`)+R2+R9 | LimitFxLive :1617 | EndLimitFx :1643 | N |
| :312 g_ourFx[] (.handle/.part, .record, .owner) | effect instance / record / owner actor | handle + part; ptr | R3+R6+R9 (no take, as g_theirFx); record R2; owner R5: used only by its start, sent the frame it's noted or the next | FxPart :779, PollOurFx :936, HolderKeeps :1890 (`live::HolderKeeps`) | end calls; our Limit over | N |
| :320 g_theirFx[] | effect instance, record, part | ptr | R6+R2+R9 (no take: a remake check could only count, as world_mirror's; 8.15) | LimitFxLive, HolderKeeps, FxPart | EndLimitFx :1643 | N |
| :378 g_ourShots[] | effect instance (shot) | handle + part + obj + room + time | R3+R6+R5 (no take, as g_theirFx) | FxPart on the decoded handle | timeouts | N |
| :388 g_theirShots[] (+ .copy) | effect instance; copy actor | ptr | R6+R2+R4+R5; copy R8 (no take, as g_theirFx) | ShotStill :2004 | 3 s / 10 s | N |
| :430 g_foundBars[] | file place (BAR) | ptr + hashes | R6+R9+R10 | FindBar :616 (FormLookLiveFileAt) | when the check fails | N |
| :453 g_castActor, g_castEntry | actor / spell thread record | ptr | R8 / R2+R8 | MotionMirrorCastTrigger :2796, OnMagicList :723 | never | N |
| :456 g_quietAttacks[] | attack objects | ptr | R8+R7 | HookCanHit :1414 (:1458) | constructor hook HookAttackNew :1388 (:1392) | N |
| :533 g_hostOnlyAttacks[] | attack objects (made by a host enemy's script in the friend's name) | ptr | R8+R7 | MotionMirrorHostOnly (HookCanHit, puppet.cpp HookApplyHit) | constructor hook HookAttackNew: made again at that address | N |
| :1153 namedBar, :1188 logged[] (statics) | file place | ptr | R8 (+R5) | - | never | N |
| g_reflect[].attack (2026-12-27) | attack handle | handle | R8: compared with the attack that struck | the barrier's hit | HookAttackNew, when that memory becomes an attack again | N |
| g_ourProp | actor (the object our Limit made: Jack Sparrow's bird, TODO 1.501) | ptr + objId + stamp | R12 (`live::TakeActor` at the make; `live::Kept` at each use, `live::ActorStaying` before a read) | each frame of our Limit | the Limit's end | N |
| g_theirProp | actor (that object, made here for the other player's Limit) | ptr + objId + stamp + room epoch | R12+R6 (`live::Kept`, and `live::ActorStaying` or `ActorValid` before a write) | TheirPropActor, HookMakeEffect | the Limit's end + 1 s, or another room epoch | N |
| g_ourPulls[] (2026-12-31) | attack objects (our Limit's pulls, TODO 1.567) | ptr + record id | R2: found again in the game's list of attacks each frame, never read from the kept pointer | SendPulls | the frame it isn't in the list any more | N |
| g_theirPulls[] (2026-12-31) | attack object (the friend's Limit's pull, made here) | handle + record id + time | R3+R2+R6: in the game's list, not marked over, the same id and owner field | TheirPullAttack, before each write and the free | its end, 10 s, or when the check fails | N |

**world_census.cpp**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| :820 g_owners[] .actor / .owner / .maker | made object / its maker | ptr + objId + stamp | actor R8+R6; owner R12 (`TakeSeen` at the make :837, its script running) | WorldCensusMadeBy :1431 returns the owner only while `live::Same`, else 0 (logged): the object has our Sora as its player (2026-12-09) | never (ring) | N |
| :818 g_made[] (.actor, .owner) | actor | ptr + objId | R8+R6 / owner R9 (its name in a log) | MadeFor :870 | never | N |
| :884 g_seen[] | actor | ptr + objId | R8+R6 | CensusFrame :928 | room :935 | N |
| :431 g_cbThreads[] | thread + actor | ptr + owner (+ 20 s for rule B's tag) | R8+R6(+R5) | InCallbackLineage, WorldCensusFriendRunsThis | any script thread made in the same record clears it (WorldCensusThreadMade, from HookThreadInit) | N |
| g_attackThread (2026-12-27) | script thread | ptr, only compared, never read | R8 | RefusesAttack, at each 2/10 | its count: each frame, and when any thread is made in the same record (WorldCensusThreadMade) | N |
| :1225 g_minds[] | actor + action records | ptr | R7+R9 | HealTraceFrame :1312 (reads through, every 10 s; on with DEV_LOGS) | a room change or a reload of the same room (load epoch beside the map id, step 5d) at the next think; until then HealTraceFrame skips them (their epoch is older) | N |
| :110 g_curArgs[] | script args (on the game's stack) | ptr | R10+R7 | WorldCensusLogCrashCall :1385 | depth pop :603 | Y |

**gummi_flight, gummi_menu, mission_sync, summon_sync**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| gummi_flight.cpp g_tracked[].obj | Gummi enemy | ptr + kind + age + frame | R8+R5+R6; use R5+R9 | Track; LiveEnemy: read or written only if it ran in the game's last step (TODO 5.53: 2 frames after, its memory was freed); LiveTracked and IdOf only compare the address | out of a flight | N |
| gummi_flight.cpp:441 g_volley[].enemy | Gummi enemy | ptr | R9 (dead bit) | FireVolley :856 | FireVolley; ForgetFlight :660 at a pick that ends the flight and on leaving it | N |
| gummi_flight.cpp:434 g_standLockon sights' target | Gummi enemy | ptr (held by the game's sight step) | the game's own sight step drops a gone enemy; the flight's end frees enemies without that (a Retry crashed on one, MODLOG 105), so ForgetFlight :660 zeroes the sights first | the game's sight step | ForgetFlight, HookFillBlueprints | N |
| gummi_flight.cpp:489 g_extra[] (TODO 5.2h) | Gummi ship we made | ptr | R7a-like (cleared by the game's own free of the class, HookFriendFree `exe+0x22B410`) + R8; uses gate on the dead bit through ReadAny (R9) | ExtraOf compares only; LiveExtra :498 checks the dead bit (OtherShip = extra 0); ExtraOfGun :1647 compares only; HookShotAim :1693 writes only the gun the game just handed to its aim, and lends a Teeny copy (LiveExtra) as that gun's owner for the one aim call, put back before it returns; the hooks write through the pointer the game hands them | HookFriendFree, HookFillBlueprints | N |
| gummi_flight.cpp:517 g_spawned[] (TODO 5.2f) | treasure row (pointer into the game's treasure table) | ptr | compare only; TreasureStart :2127 reads the table only while its owner `exe+0xAF5328` still holds it (L2374) | FirstSpawn :1405 compares with a row the game just returned | TreasureStart, at each flight's tips | N |
| gummi_menu.cpp:182 g_ours | menu window | ptr + marks | R1 (the game's window check) + R6 | StillOurs :268, every frame | :296, :301 | N |
| mission_sync.cpp:118 g_loggedMission, :131 g_ownedMission | mission | ptr + name | R8+R6 | LogMissionChange :377, FriendFrame :620 | never / :629 | N |
| mission_sync.cpp:235 g_extra (+ its widget and SEQD ptr) | ours, in the game's mission list; HUD widget; file data | ptr | R2 (+R7 widget; R9 SEQD) | Listed :280, RelabelExtra :254 | widget :315 | N |
| mission_sync.cpp:555 g_medalHead (with g_seen, both kinds) | actor (our player body) | ptr + its medal and present counts | R8 | MedalFrame :727 compares it with the list head read again; the medals and presents walked fresh each time (R2+R9, FloorItems :576; a present box also passes the game's own pickup check), never kept; the copy read fresh (PuppetCloneActor) | every frame, MedalFrame | N |
| summon_sync.cpp:79 g_ours (.actor, .slot) | actor (the other player's summon) / party slot | ptr + objId + load epoch; index | R8 / R6+R9; slot R4 | Live :131 (OwnLoad :124) | free hook SummonSyncOnActorFree :429 (:434); :140 | N |
| summon_sync.cpp:87 g_groupObj (with g_group, g_groupEpoch) | file group | index + objId + epoch | R6 | Build :201 | never | N |

**reaction_sync.cpp**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| :215 g_busy[] | actor (boss) | ptr + frame | R8+R5 | ReactionSyncBusy :1291 | never | N |
| :236 g_hostUsed.boss, g_friendUsed.boss | actor | ptr + frame | R9+R5 | KeepUseWhileHeld (Model through `ReadAny`, 2026-12-22); ReactionSyncHitMark only compares it (R8, `GrabSyncCapturesCopy`, TODO 1.395) | never (set :694, :1039) | N |
| :270 g_own (since 2026-12-28 only with `KH2COOP_FIELD_RC_LOCAL`; a Talk's NPC is g_talk) | actor (NPC or enemy on its own brain) | ptr | R9 (log) + R5+R6 | ReactionSyncOwnBrain :1275 | :1450 | N |
| :513 g_kept[].actor | actor (boss) | ptr + epoch | R8+R6 | :540 | never | N |
| :905 static listed | actor | ptr + frame | R8+R5 | :919 | never | N |
| :257 g_atk.attack | attack object | handle + cmd + netId | R2+R6 (only an attack still in the game's attack list counts) | AttackFor :844 | never (the next offer) | N |
| :217 g_offers[].attack | attack object | handle + cmd + owner boss netId | R2+R6 (only an attack still in the game's attack list counts) | AttackFor :844 | the offer's entry taken again (FreeOffer) | N |
| :741 g_atkWatch | attack object | handle | R8 | compared at the watch check | :791 | N |
| :254 g_info, :380 g_copyLock, :1172 g_copySelf | target info: handles in our buffers that scripts read later (g_copySelf: the copy or, since TODO 1.416, the caster's aimed enemy from world sync's live list) | handle | R11 (scripts read them later with no check of ours; rebuilt at each use) | - | never | none |
| :549 g_stock (TODO 1.393) | boss (kSoraStocks) and its team block | netId + instance + room epoch; the block is never held (TeamBlock :562 walks the team table at each use) | R6+R2 | StockOf :551, SoraStockFrame :599 (WorldSyncHostActor each frame) | SoraStockFrame: a new room epoch, or no kSoraStocks boss by that netId | N |
| g_talk.with | actor (who our player talks to, TODO 1.504) | stamp | R12 (`live::TakeActor` at the press, `live::Kept` before every use) | TalkedTo: ReactionSyncOwnBrain, ReactionSyncTalkHolds (world_sync keeps it until the Talk ends) | the Talk's end + 2 s, gone, or another room epoch | N |

**party_hud, menu_sora, target_row, watch, companion_sync, aggro**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| party_hud.cpp:233 g_thirdActor, g_copyHeld | actor (the copy in the third gauge) | ptr + stamp | R12 in the hook (ThirdWanted; HasStats through ReadAt); R4+R12 once a frame | PartyHudFrame | a refused or absent copy; HUD init | N |
| party_hud.cpp:202 g_listed | actor (the copy in the party list) | ptr | R12 in GaugeUpdateFor; HookFaceLookup reads it only after the game's own lookup of it in that call; R4+R12 once a frame | PartyHudFrame | a refused or absent copy | N |
| party_hud.cpp:234 g_thirdGiven, :203 g_lastSeen[], :242 g_netActor[] | actor | ptr | R8 | compared (:868 for g_netActor) | :686 / never / never | N |
| party_hud.cpp:219 g_faceFile, g_facePicture, g_faceAsked | file entry (face) | ptr | R8 | PartyHudFaceIn :905 | ForgetFace :221 (:932) | N |
| menu_sora.cpp:114 g_root, g_boxes | menu box set (the game's allocator) | ptr | R7a-like (the game's free calls FreeOurs :178) + R4 | SwapOut :151 | :153 | N |
| menu_sora.cpp:123 g_roomFor | menu object | ptr | R8+R4 | MakeOurModel :355, HookCreate :415 | :397 | N |
| target_row.cpp:52 g_listSeen | command table | ptr (caches the answer) | R8 | :61 (InList :58) | never | N |
| watch.cpp:33 g_enemy, :34 g_armBase | actor (research; debug registers armed on it) | ptr + frame | R8+R5 / R5 | 60 frames | :310, :312 | N |
| watch.cpp:46 g_hits[].lastOther | actor (research) | ptr | R9 | DescribeOther (`ReadAny`, 2026-12-22) | never | N |
| companion_sync.cpp:361 g_move (.actor) | our Sora; a Limit's id is compared with the menu's (F1643) | ptr + load epoch + seq + ms | R8+R4+R6+R5 | TurnFrame :376 (compared, never read) | :381; not carried out after a room change or reload (step 5d) | N |
| aggro.cpp:135 g_bossPicks[].boss | actor (boss) | ptr | R8+R5 (holdUntil only) | FindPick :366 | never (64 places, oldest overwritten): a new boss at a reused address starts with the old one's player for up to 4 s | N |
| shared_move.cpp g_hostHoldBy | actor (boss) | ptr, compared only | R8 + the room epoch and the let-go beside it | SendStart | overwritten at the next start | N |
| grab_sync.cpp whiteBy (in the 0/31, 0/32 branch) | actor (boss) | ptr, compared only | R8 | its own white-in | when that goes | N |
| world_mirror.cpp g_earlyLines[].actor | actor (boss, Client) | ptr, compared only, 3 s | R8 + the line's number | Run | when matched; 4 places, oldest overwritten | N |
| aggro.cpp KeybladeThief `toldBoss` | actor (boss, log dedupe) | ptr | R8 | KeybladeThief | when his +0x160 is 0 | N |
| aggro.cpp:395 g_marks[] (.boss, .fx, .sora) | actor (boss), effect, actor (the copy it's bound onto) | ptr + model; handle + part; ptr | boss R1+R6 (model); fx R3+R6 (its part, F268); copy R8 (compared with the copy now, or the paused copy; our Sora isn't compared: a Drive swaps its actor, F78) | LiveMark :408 (BossOnCopy, AggroBossActedOn, AggroMarkedOf; TODO 1.370) | its script's end (AggroEffectEnded :574), any failed check (that Sora down only pauses it) | N |
| aggro.cpp:343 g_rideFollows[], :612 g_madeFollows[] | actor (log dedupe) | ptr | R8 | NoteRideFollows :345, NoteMadeFollows :616 | never | N |
| aggro.cpp g_savedBy[] (one per slot of the game's target pool) | actor (the enemy that saved the target) | ptr + stamp | R12 (`live::Unmoved`, taken as it saves; TODO 1.519) | once a frame, before its target is turned to the player still up | when the check fails; overwritten at the slot's next save | N |
| aggro.cpp g_spot (.by) | actor (the boss whose safe spot shows) | ptr + stamp | R12 (`live::Unmoved`), and compared with the actor whose script calls (never read; TODO 1.561) | AggroSpotCall, at each of his script's 0/3, 1/147 and 2/67 | his 2/67, a failed check, or 120 frames after his count began (a pause doesn't count) | N |

**spawn_sync, cutscene_twin, stand_in, mickey_sync, downed**
| name | kind | holds | rule | check | cleared | Try |
|---|---|---|---|---|---|---|
| spawn_sync.cpp:618 g_bodyMade, :620 g_bodyBefore[] | actor / game globals (debug command) | ptr | R10 | DebugBody :638 | never | Y |
| spawn_sync.cpp:165 g_loggedGroups[] | spawn group | ptr | R8+R6 | FirstLogFor :367 | NewEpoch :327 (:331) | N |
| cutscene_twin.cpp:95 g_twins, :117 g_blades, :119 g_fx, g_placed, g_owns | scene actor rows / effect rows; g_owns: lines and actor ids, its file found again by path in the scene's table each time | index (+ objId) | R6+R3 | SceneActor :582, BladeNet :786, BladeFrame :806, FxReady :887, HookPaths (through the handle each frame) | next scene :407, HookStart :724 | N |
| cutscene_twin.cpp:569 g_traceAddr[] | addresses inside scene actors (research) | ptr | R7 | - | only disarmed | N |
| stand_in.cpp:84 g_body | actor (stand-in) | ptr + objId + stamp | R12+R2+R6 | taken when made; `live::Kept` once a frame in StandInFrame and before it is a script's player in StandInSharePlayer (2026-12-22; gone: the game's own answer) | Forget :215 (:488) | N |
| stand_in.cpp:89 g_part, g_partObj | actor (bike: the Light Cycle's or the ship fight's, TODO 1.50) | ptr + objId (the object it was made as) | R2+R6; R8 in StandInAfterUpdate (written only when it is the actor the game updated just now) | ShowPart, and each frame in StandInFrame (the ship fight's shown only while our own bike isn't bound, `g_partBound`) | Forget | N |
| stand_in.cpp:97 g_blade, g_bladeHeld | weapon actor | ptr + objId + stamp | R2+R6 at every use, plus R12 (`live::Unmoved`, taken at its make; BladeOurs; your pick 2026-12-07) | InList + ObjId | Forget :215 | N |
| stand_in.cpp:135 g_ourBike | actor (our bike) | ptr + objId | R9+R2+R6 | once a frame | Forget :215 | N |
| stand_in.cpp g_copyHidden | actor (copy) | ptr | R8+R7 | compared | only while a copy is driven (:436, :540) | N |
| stand_in.cpp g_dashFx | effect (the other ship's Dash light) | ptr + stamp | R12 (`live::SameEffect`, taken as it's made; TODO 5.61) | at the Dash's end, before its fade | Stop, Forget, the Dash's end | N |
| stand_in.cpp:142 g_copyRide, g_ourRide, :143 g_rideCopy | actors (ride twin, also the other player's skateboard, attached to the copy (TODO 1.574, 1.578); our ride (the ship fight's bike too, TODO 1.50); copy) | ptr (+ objId) | R10 (PlaceCopyRide, callers' `__try` in puppet.cpp) + R2+R6; the board comes off a copy that leaves in `FreeRidersOfGone` (puppet.cpp) | CopyRideFrame, once a frame | CopyRideFrame; Forget | Y |
| mickey_sync.cpp:230 g_ourMickey | actor (our Mickey) | ptr | R7+R4; every other use R8 (no stamp: a static address, F17; TODO 8.15 step 4) | MickeySyncFrame :849, OurMickeyLeaves :396 | ForgetOurMickey :368 (:399) | N |
| mickey_sync.cpp:231 g_loserSora, g_loserHeld | actor (our lying Sora) | ptr + stamp | R4+R12 at each use while our Mickey is out (HUD and camera sets, still under `__try`; menu owner); avatar_link's pose read R4 only (`*kKeptSora`, MickeyRescueSoraKept; ReadAt under `__try`); after his exit R12 or R4 (`*kPlayerPtr`) | LoserHeld at each use: a refusal takes it again while `*kKeptSora` names it | ForgetOurMickey | N |
| mickey_sync.cpp:216 g_rescueSora, :241 g_handBackSora, g_handBackMickey | actor | ptr | R7+R4 (against the list head) | MickeyRescueSora :710, MickeyHandBackSora :717 | Reset :379 (:384), also once a frame when `live::ActorValid` says our lying Sora is gone (2026-12-24) | N (avatar_link reads them raw) |
| mickey_sync.cpp:244 g_lyingSora, :212 g_gaveUpObj, :233 g_loserSpawnSora | actor / Game Over object | ptr | R8 | MickeyStandIn :750, HookUpdate :495 | Reset :379 / never | N |
| mickey_sync.cpp:203 g_starCopy | actor (the copy that has the stars on, TODO 1.95) | ptr + stamp | R12 (`live::Unmoved`) + R8 (compared with `PuppetCloneHeld()`) | StarsOnCopy, once a frame; while the copy is only paused (`PuppetCopyPaused`) it is compared, never read | StarsOnCopy when the copy is up or gone; Reset | N |
| downed.cpp:107 g_actor, g_actorHeld | actor (our Sora while down) | ptr + stamp | HookEffectStart's flash skip R4 only (a compare through ReadAt; never waits on the stamp: our Sora's own update hides the Keyblade each frame anyway); DownedAfterUpdate's weapon branch R4+R12; the down's own steps R8 (run only in our Sora's own update); R7+R4+R12 once a frame | DownedFrame, once a frame: a refusal takes it again | GoUp | N |
| downed.cpp:224 g_fx[].actor, :347 g_aiFxHandle[] | actor / effect handle (research) | ptr / handle | R8 (+R5) | FxTrace :229, AiFxFor :353 | 10 s / never | N |
| downed.cpp:138 g_copyHeld, :139 g_copyBlades[2] | actor (the Sora copy while it lies or gets up, TODO 1.407) and its two Keyblades | stamp (`PuppetCloneHeld`) / ptr | R12: taken again each frame (CopyToHold :771, `live::Same` there) and checked again before each WeaponsOut in DownedAfterUpdate; the Keyblades R8 (compared in DownedAfterUpdate and HookEffectStart; WeaponsOut reads them through the copy) | CopyToHold :771 | each frame (CopyHoldFrame :789) | N |

**Not counted**
- Set and cleared within one call: puppet.cpp:2178 `g_updatingActor` and :1460 `g_replayShape`, motion_mirror
  `g_replayTarget`, companion_heal.cpp `g_instead` (one pick), spawn_sync.cpp:203 `g_spawnGroup`, watch.cpp:25 `g_swapFrom` (set and cleared around one game call,
  puppet.cpp:2729 and aggro, with no try/finally).
- Only ids, netIds or serials: copy_blade `g_wait[]`, form_look `g_ask` / `g_wearing`, grab_sync `g_attached` /
  `g_inbox`, reaction_sync `g_offers` / `g_ourUseNet` / `g_use` / `g_peerLock` / `g_book` / `g_copyBook` (netId + room epoch) / `g_copyAim` (netId + room instance, resolved by world sync at each 2/23, TODO 1.416), world_sync `g_remote` / `g_claims`, spawn_sync `g_spawned`,
  cutscene_twin `g_peerBlade` / `g_peerBody`, solo_copy `g_rides`, scene_sync's wait and place, follow `g_trail`.
- Our own memory: fx_pool `g_buffer`, event_block `g_block` / `g_pool`, form_look `g_negBuf`, gummi_flight
  `g_standLockon` / `g_standObj`, party_hud `g_drive*`, coop_save `g_coop`.
- Exe-static data: puppet `g_save`, model-name pointers, gummi `g_scriptRandom`, watch `g_readWatch`.
- Steam or Windows objects: steam_link, kh2coop, diag_hud, crash_log, safe_read.
- No game object held: avatar_link, scene_sync, follow, game_over (reads the Game Over object again each time),
  limit_sync, peer_sora, auto_limit, pause_sync, link_menu, link_watch, load_barrier, title_menu, skip_sync,
  save_guard, gear_share (the party list, the camp screen, the records and the member list's rows read again each
  frame; it keeps only copies of the gear blocks, their tags and their bag counts, per record 2-13 across worlds (TODO 3.29 A1); this world's companion is read again from its party entry every frame (`AllyHere`, A2), never kept; each record's strip snapshot stamped with its frame and used only on the next one, so never after a frame out of play; each item row read again at use; the weapon swap rows are added only after their two
  tables are read non-null in the same call, menu open; 3.27's Abilities and Customize lists, `*(exe+0xBF00F0)` and
  `*(exe+0xBF0068)`, read again at each use and only while their screens run; step B's kits are copies of the record
  bytes, read again each frame, and companion_kit.cpp holds nothing; step C finds Donald's and Goofy's own stat sheet
  anew each frame, by the pool's free indices and his +0x260 with users above 0, and keeps only the max AP it read; with none (in reserve, F1325) a sheet is taken and given back in one call, and only its max AP is kept, with his record's first 0x54 bytes: a change of them reads it again). companion_sync reads the party slot again at each use and tests it with the game's check (`live::ActorStaying`); its only held pointers are in `g_move`.

**Pointers we plant in game objects** (the game holds them, so a registry needs these too)
- copy_sheet.cpp:208 and :210: the copy's handle in our stat sheet, and our sheet in the copy's +0x5C0.
- companion_heal.cpp:118: the copy into the companion's +0xF78.
- reaction_sync.cpp:1052: `g_info` into the copy's +0xBF8.
- party_hud.cpp:370 and :598: the copy as a party-list entry and as the gauge's actor.
- gummi_flight.cpp:656: an enemy into the sight the game reads.
- mickey_sync.cpp:587: `g_loserSora` as the command menu's owner (only while `LoserHeld`).
- stand_in.cpp:766: `g_body` as a script answer.
- form_look.cpp:867: the copy's Keyblade's own motion file, found by name (`g_weaponOwnName`), into the weapon's controller.
- mission_sync `g_extra`: in the mission's part list.
- new_game_menu `g_label`, `g_single`, `g_coop` (static, never freed): our texts' addresses in our own sprites' +0x1F8; the Play Style page's texts through the message lookup, only while the page is built.
- gear_share `g_helpText` (static, never freed): our text's address in the help bar sprite's +0x1F8, through the
  message lookup; the game's own line is put back (`kMemberHelp` on 1, `kAbilityHelp` on 15, `kCustomizeHelp` on 25)
  once the row isn't locked. The dimmed rows (1, 15, 25) are read anew each frame, only when the shared list widget's
  row count is that list's (step D).

## 3. The rules in use

**Actors: 8 rules.**
1. The game's own check `exe+0x3BA720` (`game::kIsActorValid`) in 4 files (aggro, copy_sheet, liveness, spawn_sync);
   copy_blade, companion_sync and limit_sync call `live::ActorValid`, or `live::ActorStaying` (also not being
   removed, `+0x9B8` bit 4), since step 5a; their private `Live` / `Staying` are gone. puppet.cpp (HookGetFriend, the
   Sora put aside for Mickey) and mickey_sync call it too (2026-12-24).
2. Our own walk of the actor list: `live::Listed` (liveness.cpp, through `ReadAt`) since step 5b, used by world_census,
   motion_mirror, world_mirror and grab_sync (their three private copies and WorldMirrorListed are gone);
   stand_in.cpp:173 keeps its own, which adds a search by object id.
3. The copy's rule: CloneAlive puppet.cpp:2010 (updated in the last 2 frames, same room, in the field, a valid
   handle at +8, player class), through PuppetCloneActor :3572; 18 other files call it and compare their own pointer.
4. world_sync's enemy table: cleared by the free hook, AgeEnemies :441 (30 frames), SameEnemy :401 (object id,
   serial, HP). Others reach it by netId: WorldSyncBoundActor from 6 files, WorldSyncHostActor from 3.
5. A list walk plus an object id or row: stand_in, motion_mirror IsSource :1833, grab_sync ScopeStillThere :1498,
   world_census MadeFor :870.
6. An object id plus a load epoch: summon_sync Live :131.
7. A party or player slot read again: world_sync CompanionSlot :718, companion_heal SeenFor :86, mickey_sync,
   downed, coop_save.
8. The game's actor-free hook, form_look.cpp:185 (`exe+0x3B4E80`): the only strong "cleared by an event", with 4
   users (world_sync :2680, grab_sync :3776, summon_sync :429, form_look's `g_ended`). motion_mirror (a constructor
   hook, :1388) and menu_sora (FreeOurs :178) have their own game hooks; every other "cleared by an event" is one of
   our own room tests.

**Effects: 2 rules:** a handle plus its saved part (world_mirror EffectPart :529 / LivePart :540, motion_mirror
FxPart :779); walks of holder and record lists (FormLookHolderListed form_look.cpp:2010, motion_mirror HolderKeeps
:1905, world_mirror HolderHolds :976). **Files: 1 shared rule:** FormLookLiveFileAt form_look.cpp:1992 (form_look,
motion_mirror, summon_sync).

**A room change, 5 keys:** kNow's map id (puppet :3668), kInField (puppet :3669, with the map id), WorldSyncEpoch
world_sync.cpp:2555 (grab_sync, reaction_sync, spawn_sync), summon_sync OwnLoad :124, and the load epoch
`live::RoomEpoch` (step 5d: the 7 keys that missed a reload of the same room; then motion_mirror's Limit holder, `2e24145`). Checks run from a hook keep the map id
beside the epoch (grab_sync's grab records, companion_heal, world_census's think trace); checks in frame code use the
epoch alone (grab_sync's scope, shared_move, companion_sync's held press). grab_sync's ride state (:3916) keeps no
address; it uses both too (a hook check).

**Where actors live (a design note, not checked for every kind):** our Sora, Donald and Goofy were seen inside the
exe's data section (MODLOG session 1), which `KnownArea` covers. If every actor is there, a stale actor pointer
doesn't fault: it reads whatever actor took the slot. Then the identity rules (R6) matter more than fault guards.

## 4. The five weakest: the registry's first targets

Ranked by what goes through the stale value, then its guard, then how long it stays stale. Each was read again by
hand on 2026-12-04; none has been seen to crash.
1. **party_hud.cpp:233 `g_thirdActor`.** HookListGet (:369) hands it to the game as a party-list entry; HasStats
   (:290) reads it raw, no `__try`. Checked against PuppetCloneActor only once a frame (PartyHudFrame :910).
2. **form_look.cpp:140 `g_weaponOwnMotions`.** A place in a loaded motion file, saved when a form starts (:782,
   :1943). At the Revert, SetWeaponMotions (:837, :867) writes it into the copy's Keyblade controller and starts a
   motion, with no check that the file is still there; FollowMovedFiles doesn't fix it after file moves.
3. **mickey_sync.cpp:231 `g_loserSora`.** No check of its own through the rescue: made the command menu's owner
   (:587) with only a non-zero test; given to the HUD and camera setters (:346, :358) under `__try`.
4. **downed.cpp:107 `g_actor`.** HookEffectStart reads `g_actor` + 0xD60 raw (:407-408) inside a game hook, no check,
   no `__try`; DownedFrame checks it once a frame. Open only while the weapons are held through the get-up.
5. **puppet.cpp:233 `g_clone`.** PuppetPlayHit (:3317) and PuppetTellScriptHit (:3372) encode it for the game's hit
   handler under `__try`; for a victim with no HP the only check is `!g_clone` (CloneAlive runs only when the victim
   has HP, :3312). :914 also reads it raw for a log (first 400 lines).

Runners-up (all settled since: 2026-12-09 and 2026-12-22, but the ride): crowd_sync.cpp:230-244 writes into crowd members guarded by `g_gone`, the layout and a `__try`; stand_in
PlaceCopyRide (:358) reads and writes raw, checked once a frame; world_mirror.cpp:673-679 passes a combo-group value
kept for the whole session back to the game; shared_move.cpp:296 reads `g_own` under `__try` only;
world_census.cpp:1425 handed a maker pointer that is never cleared to aggro.cpp:666 (`__try` only; checked by `live::Same` since 2026-12-09).

## 5. What could become the registry's core

- **form_look.cpp:185 HookActorFree:** on even with the form look off (:1771); the natural "forget on free" path,
  already with 4 users.
- **world_sync.cpp:363 `g_enemies`** with WorldSyncOnActorFree :2680, SameEnemy :401, WorldSyncBoundActor :2775:
  already a registry for enemies, keyed by netId. CloneAlive / PuppetCloneActor is the same for the copy.
- **One wrapper of `game::kIsActorValid`** instead of 3 private ones, and **one InList** (world_mirror.cpp:504)
  instead of 4, reading through `SafeRead` instead of `__try`. Done: `live::ActorValid` / `ActorStaying` (step 5a),
  `live::Listed` (5b; stand_in keeps its object search).
- Effects: EffectPart / LivePart and FormLookHolderListed. Files: FormLookLiveFileAt. Handles: common.hpp
  DecodeHandle / HandleBase / HandleOf (:18-33). A room epoch: WorldSyncEpoch.

## 6. Not proved

- Whether `exe+0x3BA720` is safe to call on a freed pointer.
- What the game does with a stale handle we planted.
- Whether StandInFrame runs before or after the actors' updates.
- Whether every actor free goes through `exe+0x3B4E80`.
- Whether `g_recAttacker`'s callers have a `__try`. (`g_groups` holds plain numbers: L2457.)
- Covered by search only, not read: grab_sync lines 1-145, 1050-1102 and 1118-1206; the bodies of scene_sync and
  follow.
