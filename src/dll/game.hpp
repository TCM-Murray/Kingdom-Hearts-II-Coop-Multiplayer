#pragma once
// Game addresses, declared once (docs/DEBT_REVIEW.md step 2.1), each with its VERIFIED_OFFSETS name. Others move
// here as their files get touched.

#include <cstdint>

namespace kh2coop::game {

// The exe's code, .text: from kTextStart; its last page ends at kTextEnd, where .nep starts (PE headers, F1145).
constexpr std::uintptr_t kTextStart = 0x1000;
constexpr std::uintptr_t kTextEnd = 0x579000;

// An effect holder (an actor's +0x80, a Limit's +0x18, one of ours): 0x30 bytes, +0 its PAX (L97, L259, L283).
constexpr std::uintptr_t kHolderZero = 0x2C4050;   // (holder): zeroes it, all but its list link +0x28
constexpr std::uintptr_t kHolderFill = 0x2C6320;   // (holder, pax, 0): fills it, links it at the list's tail unchecked
constexpr std::uintptr_t kHolderKill = 0x2C6490;   // (holder): kills each of its effects, frees their records
constexpr std::uintptr_t kHolderEnd = 0x2C40C0;    // (holder): if listed: kills, unlinks, +0 = 0
constexpr std::uintptr_t kEffectStart = 0x3B6670;  // (actor, effect id, u8, u32, attach): one of actor+0x80's effects
constexpr std::uintptr_t kEffectStartPlain = 0x3B6630;  // (actor, effect id, a, b): one of actor+0x80's, no owner (1/21, F496)
constexpr std::uintptr_t kFxPlace = 0x3B50F0;  // (actor, attach code, out matrix) -> float: where an effect goes (L298)
constexpr std::uintptr_t kWeaponFxPlace = 0x3D7600;  // (actor, slot, out): kFxPlace on actor+0xD60 + 8 x slot, unchecked (L298)
constexpr std::uintptr_t kStopEffect = 0x2BE8A0;  // (effect instance): hard stop (+0xC |= 0x10001, its particle system
                                                  // +0x30 deleted, its sound ended; L13)
constexpr std::uintptr_t kFadeEffect = 0x2BE8E0;  // (effect instance): its particle system (+0x30) stops making new ones
                                                  // (+0x91 = 1), the rest fade out; no null check
constexpr std::uintptr_t kEffectMode = 0xB63628;  // u32: the effect system's mode, 1 in the field (F292, L37)
constexpr std::uintptr_t kEffectCallback = 0x40DD70;     // an actor's motion-trigger effect callback: its body runs to
constexpr std::uintptr_t kEffectCallbackEnd = 0x40E42A;  // here (Ghidra); its calls make an enemy's trigger effects (F1070)
constexpr std::uintptr_t kHolderEffectStart = 0x2C6B30;  // (holder, effect id, a, b, c, owner) -> effect; *holder unchecked (L325)
constexpr std::uintptr_t kFrameStep = 0x717480;  // f32: the step the game's timers count down by each frame (exe+0x3D68B0)
constexpr std::uintptr_t kSystemFx = 0x2AE7508;  // the holder of 00effect.bar's effects: the item sparkles (L324, L325)

// The file list.
constexpr std::uintptr_t kAskFile = 0x39DF10;   // (path, group, u16 kind, size; 0 = the file's own): one file asked into a
                                                // group, as the Limit preload asks a Limit's BAR with (path, 5000, 7) (L307)
constexpr std::uintptr_t kFileSize = 0x3A09B0;  // (path) -> s64: the file's size, 0 if it isn't there (L2417)
// u32: the player file area's size (groups 0x8FC-0x95F), set per world from the member table memt (L2415, F1452)
constexpr std::uintptr_t kPlayerAreaSize = 0x29FB430;
constexpr std::uintptr_t kFindOrAdd = 0x39E000;  // (name, group, size; 0 = the file's own): a file's entry, listed or new (L138)
constexpr std::uintptr_t kLanguage = 0x8EC5D0;  // the language folder's name as the Limit paths use it (L307)
constexpr std::uintptr_t kResHead = 0x29F33C8;   // the file list's head; next = kDecodeHandle(entry +0x70)
constexpr std::uintptr_t kFilePass = 0x39D460;   // (task or 0): lays the queued files out in the heap, starts their reads
constexpr std::uintptr_t kLoaderBusy2 = 0x1DC340;  // () -> non-zero: busy (exe+0x39E340's second check)
constexpr std::uintptr_t kHeapEnd = 0x749740;    // u64: the file heap's end; negative groups are placed from it down

// The Limit table (limt, 00battle.bin): ptr; count at +4, 0x40-byte rows from +8: u8 characters at +1..+3 (1 Sora,
// 2 Donald, 3 Goofy, others a world ally), u16 command at +0x28, u16 ability at +0x2A, u8 world at +0x2C.
constexpr std::uintptr_t kLimtTable = 0x2AE5690;

// The party and summons.
constexpr std::uintptr_t kFriendSlots = 0x2A239B0;  // u64[2]: the party members' actors (a summon takes one, F629)
constexpr std::uintptr_t kSummonSlots = 0x2A24EE8;  // u64[2]: the summon's actors (F629, L1506)
constexpr std::uintptr_t kSummonState = 0x2A24EDC;  // u32: 1 through the entry, 2 a summon is out (F629, L1508)
constexpr std::uintptr_t kPartyBrain = 0x1B15F0;    // (actor): a party-class actor's think and scripts (L1515)
constexpr std::uintptr_t kThink = 0x1B53B0;         // a companion's think (actor+0xE00, run by kPartyBrain)
constexpr std::uintptr_t kLeave = 0x400990;         // (member, float fade): it leaves; for a Limit, onto the bring-back list
constexpr std::uintptr_t kBringBack = 0x400440;     // (): builds everyone on the bring-back list again
constexpr std::uintptr_t kRunningLimit = 0x2A24CC0;  // the running Limit's object, 0 none (+0x18 its effect holder)

// Battle voices (Roxas's, TODO 3.30: F1483-F1485, L2422-L2428).
constexpr std::uintptr_t kRoomVoices = 0x3CDD60;   // (task): each room's voice load, one bank per party slot (L2423)
constexpr std::uintptr_t kVoiceMoment = 0x3CDB60;  // (character, moment, other, &priority) -> line or -1: the vtbl pick (L2425)
constexpr std::uintptr_t kMomentVoiceA = 0x3D5180;  // (?, body, moment, priority): kVoiceMoment, then kBodyVoice
constexpr std::uintptr_t kMomentVoiceB = 0x3D69B0;  // (body, moment, priority): the same
constexpr std::uintptr_t kBodyVoice = 0x3DAD90;    // (body, line, priority): queues a line on the body's voice object (L2424)
constexpr std::uintptr_t kBodyVoiceObject = 0xBB4;  // body: u32 handle of its voice object (+0x20 its bank, L2424)
constexpr std::uintptr_t kReadFile = 0x3A0B30;     // (path, buffer, done(data, size, arg), arg): a read, done on completion
constexpr std::uintptr_t kAddVoiceBank = 0x1DF0E0;  // (bank, data, size, done(arg), arg): queues a voice bank's register (L2426)
constexpr std::uintptr_t kVoiceLanguage = 0x716750;  // s32: battle voices from voice/jp when 0 or 7, else voice/us (L2422)
constexpr std::uintptr_t kSoundBanks = 0x713450;    // the sound banks' list head: +8 next, +0x48 number, +0x4C kind (-1 voice)
constexpr std::uintptr_t kVoiceSlots = 0x2A244A8;  // 3 party voice slots, 12 bytes: flags (bit 0 used), character, voice number; slot n = bank n (L2423)
constexpr std::uintptr_t kVoiceChannels = 0xAD93B0;  // the voices playing: next = handle at +0x20; +0x10 line, +0x18 bank (s64), +0x35 type 5 (F1484)

// An actor's motion: +0x180 the motion it plays, +0x2B8 the other file's motion set it plays from (a capture source,
// 0 = its own). A motion set: +4 s32 its entry count, entry n at +0x10 + 16 n with its handle at +8 (F726, L1593).
constexpr std::uintptr_t kActorMotion = 0x180, kActorMotionBank = 0x2B8;
constexpr std::uintptr_t kActorMotionBlend = 0x1A0;  // f32: the length of the blend into this motion while it runs, else 0
constexpr std::uintptr_t kActorMotionClock = 0x19C;  // f32: frames since the motion started (its start frame, F1303); trap_obj_motion_get_time
// The motion controller at actor+0x158 (L2174): +0x160 the hooked set (1/75 trap_obj_motion_hook, F1028), +0x170 the
// motion playing (0 = none: the rest pose, F873), +0x184 its entry (id x 4 + variant), +0x198 a lead: its length.
constexpr std::uintptr_t kActorHookedSet = 0x160, kActorClip = 0x170, kActorMotionEntry = 0x184;
constexpr std::uintptr_t kActorMotionLength = 0x198;
// An actor's place (its entity's position, f32 x, y, z); while attached (1/18) its offset from the parent's bone (F610).
constexpr std::uintptr_t kActorPlace = 0x670;
// An actor's own effect holder (inline, 0x30 bytes; its PAX at +0, its newest effect record at +0x18; F313, F479).
constexpr std::uintptr_t kHolderAt = 0x80;
// An actor's stop set (u16 mask of stop reasons): a stop-all puts its reason there and its end clears it; while set the
// actor's motion holds (F823; a player's Sora too, F981).
constexpr std::uintptr_t kActorStopSet = 0x64C;
// (actor, reason, float frames; 0 = until its end call): adds a stop to that set, which then holds up to 4 records of
// {s32 reason, f32 frames left} at +4 (exe+0x40A920). None free: it writes through null (Ghidra), so check first.
constexpr std::uintptr_t kAddStop = 0x3B6730;
// The handle of the actor this one is attached to, 0 when free (F243).
constexpr std::uintptr_t kActorParent = 0x6A0;
// What is attached to an actor: ptr to the first one's node (its actor+0x7B0; the next one's handle at node+0x104), kept by the
// game's attach and detach (exe+0x3D9FE0, exe+0x3DA250).
constexpr std::uintptr_t kActorRiders = 0x8B8, kRiderNode = 0x7B0, kRiderNext = 0x104;
constexpr std::uintptr_t kAttachFlags = 0x6A6;  // u16 on an attached actor (F243); bit 0: dropped unless its parent carries (F735)
// u32 an actor's state bits; kActorGone in it: it has left (bit 28) or is off the list after this update (kActorDeleted): the
// game's own test, exe+0x3BAA80.
constexpr std::uintptr_t kActorState = 0x120;
constexpr std::uint32_t kActorGone = 0x10080000, kActorDeleted = 0x80000;
constexpr std::uintptr_t kActorMesh = 0x9C0;  // ptr an actor's own collision mesh, 0 for most
// An actor's weapon actors, u64[2] (Final Xemnas hooks Riku's W_EH000 too, F1030).
constexpr std::uintptr_t kActorWeapons = 0xD60;
// An actor's scripts: its action script (the act table's, +0x390) and its main thread (OBJ_MAIN, +0x5B0: F82).
constexpr std::uintptr_t kActorActScript = 0x390, kActorMainScript = 0x5B0;
// (actor + 0x158, motion id, float blend frames, float start frame): plays the actor's own motion; looks it up only when
// the controller's file (+0x158 +0) is set (F564).
constexpr std::uintptr_t kSetMotion = 0x3C86A0;
constexpr std::uintptr_t kNextMotion = 0x3C8310;  // (actor + 0x158, motion id, float blend, float start, 0): the one that follows (L2595)
constexpr std::uintptr_t kSetDir = 0x3B6420;      // (actor, float[4]): turns it to that direction (F1125)
constexpr std::uintptr_t kHitback = 0x3D4960;     // (actor, float[4], float power): trap_obj_hitback (1/146, exe+0x42B720)
constexpr std::uintptr_t kActorStar = 0xD70;      // f32: frames left in which nothing hits it (F973)
constexpr std::uintptr_t kCapture = 0x3C6CC0;  // (grabber + 0x158, actor, motion, float blend) -> int
// (actor + 0x158, motion id) -> its entry (id x 4 + variant) in the secondary, then the primary motion set; -1 if it
// has none. A motion the actor lacks must never be set: SetMotion then leaves it in a T-pose (F242).
constexpr std::uintptr_t kFindMotion = 0x3C7C50;
// An actor's collision data (a pointer): +0 s32 its row count, +4 its default group mask, rows from +0x40 of 0x14
// bytes: +0 u8 group, +2 u16 command, +4 u8 kind (5 an RC, 14 an RC whose command is actor+0xCF0) (F727, L1581).
constexpr std::uintptr_t kActorCollision = 0xAB8;
// An actor's script collision-group bits, 1 << group: on (1/52), off (1/53); 1/54 clears both (F725, L1575).
constexpr std::uintptr_t kActorGroupsOn = 0x5A8, kActorGroupsOff = 0x5AC;
// A player's movement vector, set from the stick in its update (exe+0x3A8FA0, Ghidra): +0x10 the world direction
// (x, 0, z) through our camera, +0x1C the speed; the stick at rest: the facing +0x7A8 as the direction, speed 0. A
// script's ride steers by it (the claymore's 1/111, F782).
constexpr std::uintptr_t kActorMove = 0x10, kActorFacing = 0x7A8;
// The speeds the stick write picks from (f32): walk below the stick's threshold, run above (L2006).
constexpr std::uintptr_t kActorWalkSpeed = 0x128, kActorRunSpeed = 0x12C;
// 1/111 trap_obj_set_movement's body (exe+0x42FDA0 -> here; F786): (actor, float vec[4], float speed) copies vec to
// +0x10, normalizes x/y/z and sets +0x1C = speed; the next frame's stick write replaces both (L2201).
constexpr std::uintptr_t kSetMovement = 0x3B9DA0;
constexpr std::uint8_t kSetMovementBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xF9};
// 1/73 trap_obj_hover's body (exe+0x42D010 -> here; L2204): (actor, float vec[4], float factor): +0x20 from vec,
// +0x108 = factor, move mode 6 (it eases the velocity toward the movement, L2202).
constexpr std::uintptr_t kHover = 0x422950;
constexpr std::uint8_t kHoverBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x70, 0x0F, 0x29, 0x74, 0x24, 0x60, 0x48, 0x8B, 0xD9};
// 1/58 trap_obj_fly's body (exe+0x42EEC0 -> here; TODO 1.171): as kHover's, with move mode 5 (no gravity or floor
// until trap_obj_idle's action 0). Same prologue bytes as kHover's.
constexpr std::uintptr_t kFly = 0x421CE0;
constexpr std::uintptr_t kPlace = 0x3B64D0;  // (actor, float[4]): trap_obj_set_pos (1/148, exe+0x42B800)
constexpr std::uintptr_t kSetFacing = 0x3B6560;  // (actor, float radians): trap_obj_set_rot; the angle is at +0x68C
// 1/217 trap_obj_set_pos_trans's body (exe+0x42B900 -> here; TODO 1.171): (actor, float vec[4]) stops its action,
// sets the place (+0x670, w 1), rebuilds its matrix (exe+0x3CCB90) and sets +0x9B8 bit 0x1000: a teleport.
constexpr std::uintptr_t kSetPosTrans = 0x3B6510;
constexpr std::uint8_t kSetPosTransBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83,
                                              0xEC, 0x20, 0x48, 0x8B, 0xDA, 0x48, 0x8B, 0xF9};
constexpr std::uint8_t kFlyBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x70, 0x0F,
                                      0x29, 0x74, 0x24, 0x60, 0x48, 0x8B, 0xD9};
// A player's flags at +0x18C (rebuilt from its motion's triggers each update, L2200): the stick's movement survives
// the update's gate only with Grounded / Air / Blend-to-idle (0x1C) or Allow movement (bit 31) (L2201); a KO
// (kActorFlags bit 2, below) skips the stick write and the gate both. Bit 6: no actor or terrain collision; bit 14: a
// grab motion.
constexpr std::uintptr_t kActorMotionFlags = 0x18C;
constexpr std::uint32_t kKeepsMovement = 0x1Cu | 0x80000000u, kFlagKo = 0x4;
// A player's velocity latch (L2202): f32 +0xBA8 counts down by the frame time; below 0 the move mode turns the movement
// into the velocity +0xB98 (3 f32).
constexpr std::uintptr_t kActorVelocity = 0xB98, kActorLatch = 0xBA8;
// 1/113 trap_player_get_movement(rider) (exe+0x42FE30, Ghidra): exe+0x3AA4C0(actor, out) turns the stick of the
// actor's command menu (+0xDD0, its +0xB50) through our camera (x, 0, z, the stick's size; all 0 at rest), copied
// into exe+0x756B48, whose handle the script gets. The Living Bone's Rodeo steers by it (F792, L49).
constexpr std::uintptr_t kActorMenu = 0xDD0, kGetMovement = 0x3AA4C0, kGetMovementOut = 0x756B48;
// Pad 0's record, the local player's (exe+0x39B780(p) = it + p*0x68): +0 u64 the buttons held, +8 those pressed this
// frame. 0/80 trap_pad_is_button(n) tests bit n of +0, 0/81 trap_pad_is_trigger(n) of +8 (Ghidra, L49, F796).
constexpr std::uintptr_t kPad0 = 0xBF31A0;
// The per-enemy RC list's checks (exe+0x407DE0, L1605), both read only: (actor) true = left out of the list;
// (actor, command, group) true = that command of that collision group is on (Rodeo only while the Living Bone idles, F748).
constexpr std::uintptr_t kRcListSkips = 0x3BA4C0, kRcCommandOn = 0x3BA600;
// Script team blocks (trap_teamwork_alloc, 2/21): rows of 16 bytes {s32 id, +8 the block}, at most 8, and their count;
// the room's teardown exe+0x39C830 frees them all (F721, L1577).
constexpr std::uintptr_t kTeamRows = 0x2AE75D0, kTeamCount = 0x2AE7650;

// An actor's drawn matrix, f32[16], place in row 3: the body is drawn from it (F561). The player matrix build
// exe+0x3CCB90 makes it again after the actors' updates (F951). In facing mode row 2 is (-sin, 0, -cos) of the facing,
// the back (F152).
constexpr std::uintptr_t kActorDrawn = 0x808;
// u32 an actor's flag word (bit 2 KO, bit 4 removal).
// Bit 3 (kFlagTurnEuler): its turn at kActorRotVec is three angles x, y, z, tilt included (the carpet rails); clear, a
// facing direction (sin, 0, cos) crossed with up (F952).
constexpr std::uintptr_t kActorFlags = 0x9B8, kActorRotVec = 0x680;
constexpr std::uintptr_t kActorFade = 0xA08;  // f32 how visible (0 to 1), then its speed; not the hidden bit (F81)
constexpr std::uint32_t kActorNoThink = 0x80;  // in kActorFlags (bit 7): its class's own step is skipped (exe+0x3BFDAA)
constexpr std::uint32_t kActorLeaving = 0x10;  // in kActorFlags (bit 4): it goes once its fade (+0xA08) is 0 (trap_obj_leave)
constexpr std::uintptr_t kReleaseHook = 0x3D6F80;  // (actor): ends the script thread holding it (+0xD48) and clears it
constexpr std::uint32_t kFlagTurnEuler = 0x8;
constexpr std::uint32_t kFlagTeleported = 0x1000;  // in kActorFlags (bit 12): no push between it and other actors (exe+0x3BA970);
                                                   // its own movement step ends it (exe+0x3B9073)

// The object table.
constexpr std::uintptr_t kObjectEntry = 0x3DFEB0;  // (object id) -> its 0x60-byte row (+0x54 u8 its Capacity weight), 0 = none
// (object id, its row or 0) -> every file of the object is loaded (a scene object: id | 0x40000000, its .mdlx only)
constexpr std::uintptr_t kObjectLoaded = 0x3E6100;
// (object id, group or -1 = by its type, kind): queues a spawn entry's files (a summon's preload, spawn_sync)
constexpr std::uintptr_t kObjectPreload = 0x3E0460;
constexpr std::uint8_t kObjectPreloadBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74,
                                                0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20};
// Its header (00objentry): u32 version, u32 count, then the 0x60-byte rows, the model name at +8.
constexpr std::uintptr_t kObjTable = 0x2A254D0;
constexpr std::uintptr_t kFactory = 0x3DF930;      // (object id, float pos[4], yaw) -> a new actor, or 0
constexpr std::uintptr_t kBudgetUsed = 0x2A0F830;  // f32: the factory's used budget
constexpr std::uintptr_t kAlloc = 0x152430;        // (size) -> the game's actor memory
constexpr std::uintptr_t kGroupTrigger = 0x3FE320;  // (group, box) -> bool

// Drive Forms and Sora's bodies (F173, F591, F962).
constexpr std::uintptr_t kFormByte = 0x9ACDD4;     // u8 our Sora's Drive Form, 0 none (stays 0 for the die / card)
constexpr std::uintptr_t kFormObject = 0x405190;   // (form) -> u16 object id of that form's body, from kPartyTable
// exe+0x3E2E40(): a fixed record filled per world (costume worlds: their own bodies): +0x10 u16 object per place.
constexpr std::uintptr_t kPartyTable = 0x2A252F0;
constexpr std::uintptr_t kNewWeapon = 0x3EF750;   // (mem, weapon entry, owner, weapon kind, slot, group)
constexpr std::uintptr_t kMotionSync = 0x3C8440;  // (controller, owner+0x188), as exe+0x3D7C70 does
constexpr std::uintptr_t kCrownPick = 0x3A9E20;   // (actor): Proofs owned -> its crown pattern, then kTexAnimSet (F121)
constexpr std::uintptr_t kTexAnimSet = 0x3CD8A0;  // (actor, pattern): a texture animation pattern on that actor (1/85)

// The save in memory.
// u8 world, room, door, pad, then u16 map, btl, evt programs; world 0xFF = the title, no save loaded.
constexpr std::uintptr_t kNow = 0x717008;
// Where the last exit our own player walked into leads, the same 10 bytes: a settings entry's kind 3 move goes there (L1553).
constexpr std::uintptr_t kMoveBack = 0x717028;
constexpr std::uintptr_t kSave = 0x9A98B0;        // the save in memory, starts with "KH2J" (F60)
constexpr std::uintptr_t kSoraRecord = 0x9ABDA0;   // Sora's 0x114-byte character record (save+0x24F0, L121)
constexpr std::uintptr_t kPartyEntry = 0x3E2E20;   // (world, -1 = this one) -> u8[4] party places & 0x1F, [3] the bench
// The room's member objects: a u16 object id per party place value (exe+0x3E2E50 reads it; L2354).
// Where the Bulky Vendor is, u8[5] for 05/08, 08/02, 06/07, 07/01, 0E/06: 0 not visited, 1 visited, 2 it is here, and then that
// room's script loads its enemies instead of the ordinary ones (L2553).
constexpr std::uintptr_t kVendorRooms = 0x2A25378;
constexpr std::uintptr_t kCharObjects = 0x2A25300;

// Stats.
constexpr std::uintptr_t kSoraSlot = 0x2A23598;  // u32 HP (0 = Game Over), u32 max HP; Donald's slot 0x278 below, Goofy's below it
// (actor): the game's Sora revive, movement back on. Not hooked: downed.cpp checks its bytes.
constexpr std::uintptr_t kSoraRevive = 0x3AA8D0;
// A stat sheet's Drive gauge (L2187, F355): u8 +0x1AF mode (0 none, 1 the gauge, 2 a form's time, 3 a summon's, 4 not
// known), +0x1B0 fill 0-100, +0x1B1 bars, +0x1B2 most bars, +0x1B3 the time's bars, f32 +0x1B4 time left, +0x1B8 its total.
constexpr std::uintptr_t kSheetDrive = 0x1AF;
constexpr int kSheetDriveBytes = 13;
constexpr std::uintptr_t kItemRecord = 0x3E39A0;  // (item) -> its row in 03system's item table, 0 = no such item (F71)
constexpr std::uintptr_t kBag = 0x9ACE30;  // u8 per item: its count in the bag, at the u16 of its row's +0x12
constexpr std::uintptr_t kItemTake = 0x3C4A40;  // (item, n): its bag count down by n, never below 0 (L2304); no row check
constexpr std::uintptr_t kWeaponObject = 0x3E0CC0;  // (body entry, slot) -> the weapon object our save gives it, 0 none (L2065)
constexpr std::uintptr_t kAddMp = 0x3C0CD0;  // (stat block, mp, flag): an item's MP, with the MP Charge rule (L326)

// Story cutscenes (F97, L304, L305).
constexpr std::uintptr_t kSceneActors = 0xB653E0;   // -> 0x60 rows of 40 bytes {s32 object, s32 actor id, u32 handle, ...}
constexpr std::uintptr_t kSceneEffects = 0xB653C8;  // -> 0x80 rows of 0x50 bytes {+0 pax, +4 effect id, +0x4C s16 tied actor row}
constexpr std::uintptr_t kSceneState = 0xB65210;  // u32: 3 a story cutscene plays (its pause is menu 0x08 too), 4 it ends (skipped or done)
constexpr std::uintptr_t kSongFlag = 0xB64FA5;  // u8: the running scene is one of Atlantica's songs (cleared as any scene starts or ends)
constexpr std::uintptr_t kSceneFrame = 0xB64F98;  // s32: the scene's frame (exe+0x2C87F0 waits for it)
constexpr std::uintptr_t kFindSceneActor = 0x2CB300;  // (actor id) -> int[10] {object, id, handle, ...} or 0

// The player's lock-on object: every player-class actor's +0xDC8 points at it (the constructor exe+0x3A7A40), the
// friend's copy's too; +4 its target info {u32 actor handle, u32 part, u32 handle, s32 -1} (F596).
constexpr std::uintptr_t kPlayerLockOn = 0x2A11208;
// u64 actor: the last gimmick, which an event with object id 0x6BE LAST_GIMMICK films (a mission's success pan); set
// by trap_signal_call's signal 8 / 0x82 to the object of its serial (F959).
constexpr std::uintptr_t kLastGimmick = 0x2A11270;

// Frozen entity groups (u32): 0 = none, 3 during a cutscene (event); an Examine task sets bit 0, a script's
// control_off bits 0 and 1 (L1554).
constexpr std::uintptr_t kFrozenGroups = 0x2A171E8;
// *: the command menu's drawing (dk::COMMAND_DRAW), 0 = none now. The task that puts the menu's own pictures back
// (1/360, exe+0x15DB50) writes to it with no check (Ghidra).
constexpr std::uintptr_t kCommandDraw = 0xABC508;
// u64: the actor list's head: the player body (our Sora, a Drive Form's actor, Mickey in his rescue, the World Map's
// ship); next = the handle at +0xA90 (F17, F78, F99).
constexpr std::uintptr_t kListHead = 0x2A171C8;
constexpr std::uintptr_t kDeleteListHead = 0x2A171D8;  // actors off the list, freed by the next delete pass (F1638); same link
constexpr std::uintptr_t kKeptSora = 0x2A11268;  // the Sora put aside while Mickey is the player, else 0
constexpr std::uintptr_t kNextActor = 0xA90;  // u32 on an actor: the next one's handle
// An actor's leftover movement terms: 3 f32 added to its place each frame, and 0x18 bytes of acceleration, whose first
// 3 f32 are a one-frame displacement the move clears.
constexpr std::uintptr_t kActorCarried = 0x690, kActorAccel = 0xA48;
constexpr std::uintptr_t kObjRow = 0x918;      // ptr on an actor: its object table row (u32 object id, u8 type at +4, model name at +8)
constexpr std::uintptr_t kSetObjId = 0x914;  // u32: the object an actor wears now (its resource set's); a form look changes it
constexpr std::uintptr_t kActorHook = 0xD48;  // on a player: the script thread holding it, or 0 (trap_obj_hook, 1/112)
constexpr std::uintptr_t kActorTarget = 0xBF8;  // an actor's target, laid out as a target info: handle, u32 part, handle, mode (F416)
constexpr std::uintptr_t kActorMotCtrl = 0x158;  // an actor's motion controller (inside it): +0 its own motion file (a BAR), +0x10 the actor
constexpr std::uintptr_t kActorUnitArgs = 0x9F4;  // s32[]: trap_obj_unit_arg(i) (1/39), set by 1/218 before its first update
constexpr std::uintptr_t kActorTeam = 0x4DC;  // u32 on an actor: 0 untouchable (a lead), 1 party, 2 enemies
constexpr std::uintptr_t kActorFlags6C8 = 0x6C8;  // u32 on an actor: bit 7 a Sora (F915), bit 14 an HP gain revives
constexpr std::uintptr_t kActorFlags124 = 0x124;  // u32 on an actor; on a weapon 0x400 set = put away
constexpr std::uintptr_t kThreadOwner = 0x60;  // ptr on a script thread: the actor it runs for
constexpr std::uintptr_t kActorForm = 0xDE0;  // u32 on a player: its Drive Form, 0 none
constexpr std::uintptr_t kEntityAirborne = 0x104;  // u32 on an entity: 1 while in the air
constexpr std::uintptr_t kActorSpawnRecord = 0x9F0;  // ptr on an actor: its 0x40-byte spawn record, u16 serial at +0x1E
constexpr std::uintptr_t kCompanionNeedsHelp = 0xF78, kCompanionAction = 0xEE8;  // on Donald's or Goofy's actor
// On a stat sheet: MP and its max (F38), its character id, how many use it, a handle to its owner.
constexpr std::uintptr_t kSheetMpLeft = 0x1BC;  // f32: what is left of the MP recharge, MP is full again at 0 (F1259)
constexpr std::uintptr_t kSheetMp = 0x180, kSheetMaxMp = 0x184, kSheetChar = 0x260, kSheetUsers = 0x264, kSheetOwner = 0x268;
constexpr std::uintptr_t kActorEntity = 0x640;  // an actor's entity (its transform)
constexpr std::uintptr_t kEntityPos = 0x30;     // f32 x, y, z, w on an entity: the actor's place
constexpr std::uintptr_t kEntitySin = 0x40, kEntityCos = 0x48, kEntityAngle = 0x4C;  // f32 on an entity: its facing, radians
// ptr on an actor: its stat sheet, {current, max, min} i32 a stat, HP the first, MP at +0x180 (F38).
constexpr std::uintptr_t kActorStats = 0x5C0;
// The sheet's other fields: u8 element rates from +0x1A8, one per element (an attack record's u8 at +9), and
// rate 6 at +0x1AE. The hit builder exe+0x3CE740 gives a hit no damage and no reaction when its element's rate
// times rate 6 is 0 (L2278; Data Roxas's special sets rate 6 to 0, F1182).
constexpr std::uintptr_t kSheetElementRates = 0x1A8, kSheetRate6 = 0x1AE, kAttackElement = 9;
// An attack (exe+0x3CFF40's hit pass, L2327): +0x30 its record (OpenKH Atkp); the record's u8 +0xA its reaction on an
// enemy, 5 the pull (L2322: exe+0x40FBF0 keeps the attack at enemy+0xCF8 and moves the enemy toward it each frame).
constexpr std::uintptr_t kAttackData = 0x30, kAttackReaction = 0xA;
constexpr std::uintptr_t kAttackList = 0x2A24B40;  // the first attack; the next one's handle at +0xC4 (exe+0x3CFE90)
constexpr std::uintptr_t kAttackNext = 0xC4;
constexpr std::uint8_t kReactionPull = 5;
// u64: "the player", GetPartyMember(0): our Sora, or the copy while aggro.cpp runs an enemy's script near it; Mickey while
// he is out (F17).
constexpr std::uintptr_t kPlayerPtr = 0x2A105D0;
// (object) -> its handle, taking a slot of the 64-slot base table for a new 32 MB area (L1986).
constexpr std::uintptr_t kEncodeHandle = 0x4AD240;
constexpr std::uintptr_t kDecodeHandle = 0x4AD270;  // (u32 handle) -> its object, 0 for handle 0
constexpr std::uintptr_t kBaseTable = 0x2B0D720;  // u64[64]: the handles' 32 MB bases (bits 25-30 pick one), -1 = free
// (actor) -> bool: in the actor list (from kListHead) and not going; any address is safe to pass (section 1's row,
// F1153: false the frame after a free). Not going = +0x120 & 0x10080000 clear: Ghidra only (L1602).
constexpr std::uintptr_t kIsActorValid = 0x3BA720;
constexpr std::uintptr_t kPlayerProtected = 0x3A7360;  // (class, actor) -> protected, for classes no Sora has (F1738)
constexpr std::uintptr_t kPartyProtected = 0x3A8EC0;   // (actor) -> protected: what every Sora's class asks (F1738)
constexpr std::uintptr_t kActorProtected = 0x3D65A0;   // (actor) -> protected by its own states, Reflect left out (L2569)
constexpr std::uintptr_t kProtectedFlags = 0x3D3570;   // (actor) -> one of its "can't be hit" states (F284)
// (enemy, attacker): enemy+0xD38 = the attacker's handle; enemy+0xD40 = the attacker if valid and team 1.
constexpr std::uintptr_t kRecordAttacker = 0x411300;
// u8: 0 while a room loads and in Gummi mode, 1 in the field and on the World Map.
constexpr std::uintptr_t kInField = 0x9BA8D0;
constexpr std::uintptr_t kToTitle = 0xABAC59;  // u8, 1 while the game resets to its title; a room load leaves it 0 (F1829)
// u32 the battle state: 0 calm, 1 while enemies are around, 2 forced (exe+0x3AB690). Non-zero: Limits and Anti Form
// can run, and an attack's command is offered only with its entry's flag 0x10 (exe+0x3ABB20).
constexpr std::uintptr_t kBattle = 0x2A11404;
constexpr std::uintptr_t kRandom = 0x783CA0;  // u32: the game's random number, x 0x10DCD per draw (F404)
// The script thread running now (exe+0x3E1C80), else 0; +0x60 its actor.
constexpr std::uintptr_t kScriptThread = 0x2A250B0;

// Screen fades. An object's +0x108 is its state (4 = fully out), +0x100 white (L1537).
constexpr std::uintptr_t kScreenFade = 0xABB3B0;  // the fade room changes and scenes use (what exe+0x156DC0() returns)
constexpr std::uintptr_t kFadeIn = 0x156C90;      // (fade, frames, white)
constexpr std::uintptr_t kFadeOut = 0x156CE0;     // (fade, frames, white)

// The chest item window (`dk::TREASURE_INFO`, a pointer): +0x20 state (1 idle), +0x30 / +0x34 its 8-box queue's write
// / read index, the boxes from +0x40 (F711).
constexpr std::uintptr_t kTreasureInfo = 0xABC3C0;
// Its one icon slot: a box shows only once the slot holds its own icon, and each icon load frees the one in it (F709,
// F710).
constexpr std::uintptr_t kIconState = 0x2A11880;  // u32: 0 ready, 1 loading, 2 a box holds it
constexpr std::uintptr_t kIconLoaded = 0x74ACF0;  // s32: the icon in the slot, -1 none
constexpr std::uintptr_t kEventTreasureBox = 0xABC3B8;  // the event treasure window's box while it lives, else 0 (L1557)

// Menus.
constexpr std::uint8_t kWorldMap = 0x0F;        // the World Map's world id (F138); Gummi mode keeps it (F399's row)
constexpr std::uintptr_t kOpenMenu = 0x7435D0;  // u8: 0xFF no menu open, 0x0A the full menu, 0x08 the combat pause
constexpr std::uintptr_t kTutorialOpen = 0x2A16328;  // u8: a tutorial window is open (the Morale one's; L2037)
constexpr std::uint8_t kMenuHowTo = 0x0E;       // kOpenMenu: a minigame's how-to screen (the Light Cycle's, F850)
// The open pause-type menu (menu 8: the combat pause, Game Over). Its confirm handler exe+0x31DD70 runs the row's
// kind: 3 / 4 a mission's Retry / Quit, any it doesn't know the menu's own callback (L1522).
constexpr std::uintptr_t kMenuCursor = 0xBEF528;    // -> s16 +0 row, +0x12 scroll, +0x16 row count
constexpr std::uintptr_t kMenuRowKinds = 0xBEF538;  // -> 9 x s16: each row's kind, -1 = no row
constexpr std::uintptr_t kMissionMenuChoice = 0x3A3DD0;  // (kind 3 Retry / 4 Quit): ends the mission, asks for its room
// The menu system (TODO 1.286, F936-F940): exe+0x2E4950(kind, arg) opens a kind's row of exe+0x5BA170 (kind 0 the
// Start menu: its row's task 0 runs as task 8; kind 8 the pause, task 0x32), or queues its task while a menu is busy;
// the Start watcher calls (0, -1). exe+0x151770(task) sets the open task when none is busy, else the queued one.
constexpr std::uintptr_t kMenuOpenKind = 0x2E4950;  // (kind, arg)
constexpr std::uintptr_t kMenuSetTask = 0x151770;   // (task)
constexpr std::uintptr_t kStartMenuArg = 0x742DA4;  // s32: kind 0's arg (row +0x18); the opener writes -1 as 1
constexpr std::uintptr_t kMenuTask = 0x900724;      // s32: the open menu task, -1 none
constexpr std::uintptr_t kMenuQueued = 0x716B48;    // s32: the task the menu end opens next, -1 none
constexpr std::uintptr_t kFieldScene = 0x716884;    // u32: the field's scene state, 1 running, 2 suspended (L2117)
constexpr std::uintptr_t kMenuScene = 0x716A54;     // u32: the menu's scene state, 3 while it closes (L2119)
constexpr std::uintptr_t kMenuDone = 0xBEE658;      // u8: the menu input's done flag (L2119)
constexpr std::uintptr_t kPartyList = 0xBEEC28;     // ptr: the Start menu's party list (F799)
// The Start menu's camp screens (F1276, F1281, F1287, F1289; L2300-L2314), read only while kPartyList is set.
constexpr std::uintptr_t kCampScreen = 0xBEE64C;  // s32: 0 top, 1 member list, 2 a member's slots, 4 a pick list's dialog, 5-9 its pick lists, 15 / 16 Abilities
constexpr std::uintptr_t kCampPhase = 0xBEE650;   // s32: the screen's phase, 1 running (L2314)
constexpr std::uintptr_t kCampMember = 0xBEEC32;  // s16: the member being equipped, a kPartyList index
constexpr std::uintptr_t kCampList = 0xBEECD8;    // ptr: the camp list widget, +0x28 its row items (F1281, F1292)
constexpr std::uintptr_t kHelpBar = 0xBEE860;     // ptr: the camp help bar's sprite, +0x1F8 its text (L2312)
constexpr std::uintptr_t kHelpText = 0x2FA1D0;    // (message id, 1): the help bar's text (L2312)
constexpr std::uintptr_t kMemberHelp = 0x3508C0;  // (): screen 1's own help text for the cursor's row (L2312)
constexpr std::uintptr_t kAbilityHelp = 0x363770;  // (): screen 15's (and 16's) own help text for the cursor's row (L2348)
constexpr std::uintptr_t kCustomizeHelp = 0x35DAC0;  // (1): screen 25's (and 26-33's) own help text (L2348)
constexpr std::uintptr_t kCampCursors = 0xBEEC30;  // s16 per camp screen n at +2n: its saved row (F1309); kCampMember is screen 1's
constexpr std::uintptr_t kCampScrolls = 0xBEEC7C;  // s16 per camp screen n at +2n: its saved scroll (L2343)
constexpr std::uintptr_t kAbilityList = 0xBF00F0;  // ptr: the Abilities screens' list, a copy made on entry (F1308)
constexpr std::uintptr_t kCustomizeList = 0xBF0068;  // ptr: Customize's list, a copy made on entry (F1310, F1312)
// The weapon-model swaps a camp menu makes at its close (L2010): both tables live only while the menu is open.
constexpr std::uintptr_t kWeaponSwaps = 0xBF0E10;     // ptr: 8 pending rows {id, kind, item}
constexpr std::uintptr_t kWeaponSnapshot = 0xBF0E18;  // ptr: the records' weapons at the menu's open
constexpr std::uintptr_t kWeaponSwapAdd = 0x36AFA0;   // (id, kind 0 weapon, item, 0): a pending row, unchecked
constexpr std::uintptr_t kMenuBusy = 0x9006B0;      // u8 (exe+0x1515C0): the menu input does nothing while set
constexpr std::uintptr_t kSavePicked = 0xBEDF60;    // u8: the save list picked a save (exe+0x2E78D0)
// What else the Start watcher reads before the Start menu (L2114, L2126; TODO 1.286's follow): with a pause list up
// (slots 1-5 used, kTitleVariant bit 25, or kForcePauseList() true) its Start opens that list instead.
constexpr std::uintptr_t kPauseSlots = 0x2A114A0;    // 6 x 0x40; slots 1-5 checked, first u16 non-zero = used (L2115)
constexpr std::uintptr_t kTitleVariant = 0x749804;   // u32 flags; bit 25: the watcher's list 6 (title_menu.cpp)
constexpr std::uintptr_t kForcePauseList = 0x3ABBB0;  // () -> bool: player state that gets the fight list (L2126)
constexpr std::uintptr_t kMenuRemap = 0x749830;      // u32: bit 2 turns menu kinds 0 and 8 into 0xF (L2122)
constexpr std::uintptr_t kReaderBusy = 0x2A0D628;    // u64: the file reader's work, non-zero while busy (form_look.cpp, link_menu.cpp)
constexpr std::uintptr_t kLoadTask = 0x9BA928;       // the load task a room request makes (follow.cpp)
constexpr std::uintptr_t kSoundPause = 0xAD803C;     // u32: the sound's pause depth (push exe+0x2EB810, pop exe+0x2EB790; L2117)

// Stat sheets, one per character in a pool (L1977). The acquire finds or makes a member's and rebuilds it from his
// record, current HP and MP kept; the release writes it back and drops the user (L2337).
constexpr std::uintptr_t kSheetAcquire = 0x3C04C0;    // (record id) -> sheet
constexpr std::uintptr_t kSheetRelease = 0x3C07E0;    // (sheet): commit, users--, below 1 back to the pool (L1977)
constexpr std::uintptr_t kSheetsFree = 0x2A23950;  // i32: free stat sheets of the pool's 80; exe+0x3C0280 takes one
                                                   // with no check for none left (F652), the acquire too when none is his
constexpr std::uintptr_t kSheetPool = 0x2A17290, kSheetPoolEnd = 0x2A23810;  // 80 sheets of 0x278 bytes (F308); the
                                                                             // free indices (i32) start at the end

// The HUD.
constexpr std::uintptr_t kHudSystem = 0xABCD20;  // -> the current HUD layer: +8 first 2D element (elements: +8 next handle)
constexpr std::uintptr_t kHudMenuLayer = 0xABCDF0;  // the menus' own HUD layer; current until a frame after one closes (L2479)
constexpr std::uintptr_t kHudParty = 0xABCFE8;   // u64[3] actors: the player, friend gauge 0, friend gauge 1
constexpr std::uintptr_t kHudSet = 0x168850;     // (i, actor): kHudParty's entry i, and its changed bit
constexpr std::uintptr_t kInfoBar = 0x17B710;    // (text): the top-left INFORMATION bar (L194)

// 2D sprites (dk::Sprite, 0x220 bytes; L2441, Ghidra only). Init lists a sprite in the current 2D list; one whose
// parent left the list kills itself. Re-initing a sprite that is still listed breaks the list.
constexpr std::uintptr_t kSpriteSetPos = 0x16B2A0;  // (sprite, x, y): its place in its parent (+0x1C8)
constexpr std::uintptr_t kSpriteInit = 0x300620;    // (sprite, priority, 0, 0, layout, group, next group, message, 0, 0)
constexpr std::uintptr_t kSpriteShow = 0x166BA0;    // (sprite): clears its flag 0x10
constexpr std::uintptr_t kSpritePlay = 0x1672C0;    // (sprite): clears its flag 0x8
constexpr std::uintptr_t kSpriteAttach = 0x300BD0;  // (child, parent): child+0x1E0 = parent, nothing else
constexpr std::uintptr_t kSpriteListed = 0x166E20;  // (sprite) -> u8: still in the current 2D list (pointers only)
constexpr std::uintptr_t kSpriteSeqNew = 0x191D50;  // (sprite + 0x20): its YI::SEQUENCE's constructor
constexpr std::uintptr_t kSpriteSeqStep = 0x192DE0; // (sprite + 0x20) -> i32: its layout group's line step
constexpr std::uintptr_t kSpriteSeqX = 0x192E40;    // (sprite + 0x20) -> i32: its group's text x
constexpr std::uintptr_t kSpriteSeqY = 0x192E60;    // (sprite + 0x20) -> i32: its group's text y
constexpr std::uintptr_t kSpriteVtable = 0x5B1A70;         // dk::Sprite
constexpr std::uintptr_t kSpriteMessageVtable = 0x5B1AA0;  // dk::SpriteMessage: +0x1F8 its text; vtable +0x20 kills it
constexpr std::uintptr_t kSpriteSize = 0x220;

// The game's heap.
constexpr std::uintptr_t kNew = 0x439064;  // (size) -> memory: the game's operator new (F116)
constexpr std::uintptr_t kMessage = 0x3AD9A0;    // (message id) -> its text, or 0
// dk::Layout's vtable: a trap_obj_show_picture (1/285) picture, +0x18 its task (task +0x18 its layer, +0x20 back to it).
// Ghidra only (L2160).
constexpr std::uintptr_t kLayoutVtable = 0x5B1DF0;

// The camera: s32 mode at its struct's +0x48 (7 = a script's scope view, F34); begin_scope (1/281) keeps its actor
// as a raw pointer, read every frame unchecked while the mode is 7. Ghidra only (L2162).
constexpr std::uintptr_t kCameraMode = 0x718CA8;
constexpr std::uintptr_t kScopeActor = 0xABE5D0;
// u64: the actor the camera follows; exe+0x164C60(actor, mode) sets it and restarts the follow (F34).
constexpr std::uintptr_t kCameraTarget = 0x718CB0;
// The drawn view: records of 0x80 bytes (eye +0x48, look-at +0x58, roll +0x78), the one in use at s32 index
// kCameraViewIndex. The field camera (exe+0x165700) and a scene shot (exe+0x1780D0) both write it through
// exe+0x19CE40(1); kViewMode (s32) is 1 while a shot drives it. Ghidra only (L2394).
constexpr std::uintptr_t kCameraViews = 0xAC1020;
constexpr std::uintptr_t kCameraViewIndex = 0xAC1838;
constexpr std::uintptr_t kViewMode = 0xAC1528;
// u64: the event (scene) playing now (L65); its anchor link at +0x50 (s32 mode) and +0x58 (actor), its base matrix at
// +0x60. Ghidra only (L2395).
constexpr std::uintptr_t kCurrentEvent = 0x2A11478;

// The scripts' target pool: 144 slots of 0x14 bytes, right after it the free list (144 x s32 slot numbers), then the
// list's count. trap_target_dup (1/131, exe+0x3BDA80) pops a slot and trap_target_free (1/132, exe+0x3BDBA0)
// pushes one; neither checks anything (F649).
constexpr std::uintptr_t kTargetPool = 0x2A163F0;
constexpr std::uintptr_t kTargetFreeList = 0x2A16F30;
constexpr std::uintptr_t kTargetFreeCount = 0x2A17170;  // s32
constexpr int kTargetSlots = 144, kTargetSize = 0x14;
constexpr std::uintptr_t kTargetInit = 0x3BDA50;  // (target info): empties it
constexpr std::uintptr_t kTargetSet = 0x3BEE60;   // (target info, actor, mode 0)

// Missions.
constexpr std::uintptr_t kMissionLock = 0x2A10500;  // u32: trap_mission_lock (4/54) sets bit 0; any bit = all can't-be-hit (F504)
constexpr std::uintptr_t kMissionCount = 0x3FB2B0;  // (amount, counter): adds to the mission's counter
constexpr std::uintptr_t kMission = 0x2A0FF68;      // the mission object, 0 none; its +4 bits 0x14 set once it ended
constexpr std::uintptr_t kGameOver = 0x2AE8050;     // the Game Over object while its screen is up, else 0

// The crowd (the 1000 Heartless), per area 0x20 bytes: its place at +0, s32 members at +0x10, flags at +0x1C (bit 0
// on, bit 2 used up; L168).
constexpr std::uintptr_t kCrowdAreas = 0x2AF8410;
constexpr std::uintptr_t kCrowdAreaCount = 0x2AF8AA0;  // s32

// The current minigame, a Ti::MiniGame (0 none; L2387). In the ship fight (12/16) a Ti::MG_EHSidecar: +0x54 set while
// it runs, +0x120 its path's state (0 still, 1 forward, 2 back); 5/32 writes its request with no check (L2224, L2388).
constexpr std::uintptr_t kMiniGame = 0x2B59840;
constexpr std::uintptr_t kSidecarVtable = 0x603F78;  // Ti::MG_EHSidecar's vtable

}  // namespace kh2coop::game
