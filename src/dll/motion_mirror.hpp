#pragma once
// Limits and reaction commands on the other player's screen (TODO 1.31, see motion_mirror.cpp).
// KH2COOP_MIRROR_MOTIONS=0 on both PCs turns it off (the copy stands idle during them, as before).

#include <cstdint>

namespace kh2coop {

// TODO 1.205, from the script call thunk around trap_sysobj_motion_start (1/11). Before the call: true = our form
// body's own script starts a motion the body went into this very frame, so the game makes that motion's start a
// second time. After it: tell the other game, whose copy got the motion once.
bool MotionMirrorSecondStart(const std::uint64_t* args, int argc);
void MotionMirrorSendSecondStart(std::int32_t motion);
// From the effect hook: our own Light Cycle bike made this effect of its file (told to the other game, which makes
// it on its stand-in's bike: TODO 1.274).
void MotionMirrorSendPartFx(int id);

void MotionMirrorInit(bool host);                // from AvatarLinkInit, once the role is known
void MotionMirrorOnPacket(const char* buf, int n);  // a "KH2M" packet from the peer
void MotionMirrorFrame();                        // from OnFrame (game thread)
// Research (KH2COOP_HIT_FX_TRACE=1, TODO 1.304): logs a hit record on our Sora or the copy, before or after the
// game's apply; from puppet.cpp's hit apply hook.
void MotionMirrorTraceHit(std::uintptr_t victim, std::uintptr_t hit, bool applied);
// From spawn_sync.cpp's SpawnTask hook: the other player's Limit file asked into a group of ours when our game holds
// none (a watcher in a Drive Form, TODO 1.60), and the wait for it.
void MotionMirrorSpawnStep();
// Host: an attack only our game makes in the friend's name (a host enemy's script): its hits count here (TODO 1.448, 1.374).
void MotionMirrorNoteHostOnly(std::uintptr_t attack, const char* maker, int id);
bool MotionMirrorHostOnly(std::uintptr_t attack);
// The copy `actor` plays a motion from another file the peer's game sent, or the cast motion of the peer's spell we
// cast on it: true = leave its motion alone this frame. peerOtherBank / peerMotion: the peer's pose for it ("a
// motion from another file" / its motion id).
// The copy `actor` plays a motion of the other player's Limit that we gave it (its capture bit is no enemy's: grab_sync.cpp).
bool MotionMirrorInLimit(std::uintptr_t actor);
bool MotionMirrorKeeps(std::uintptr_t actor, bool peerOtherBank, int peerMotion, float peerTime = -1.0f);
// Our board (a skateboard) carries the copy now: the other player rides it, so it isn't ours to take (TODO 1.268).
bool MotionMirrorRidden(std::uintptr_t board);
// Our holder of the other player's Limit's effects while it's filled, else 0 (world_census.cpp's effect counter).
std::uintptr_t MotionMirrorLimitFx();
// Ends an effect the way a script's loop-end-and-kill does (0/85; 0/51 when it has run out: that one tests the
// particle system first, F382). False: no such call or no handle.
bool MotionMirrorEndFx(std::uintptr_t fx);
// Before the game frees file group `group`, or lays the heap out (-1 before its place pass, -2 after it, before the
// moves): if the change reaches the other player's Limit's file, our holder of its effects ends and our actors leave its
// motions while the file is still in place.
// From copy_blade.cpp's file hooks; game thread.
void MotionMirrorFileChange(int group);
// A Limit runs in either game, or an actor of ours still plays a motion from the other player's Limit file: no enemy
// file may be asked for now, its layout would move the Limit's file under them (spawn_sync.cpp LayoutHeld).
bool MotionMirrorLimitFilesInUse();
// The Limit script's effect calls (starts 2/57-59, ends 0/44, 0/51, 0/52, 0/85; KH2COOP_LIMIT_FX_SCRIPT=1) and a form
// body's (start 1/21, the same ends; KH2COOP_FORM_FX_SHOTS=1): wanted, and each one after it ran, from
// world_census.cpp's script call thunks (game thread).
bool MotionMirrorWantsTrap(int table, int index);
void MotionMirrorOnTrap(int table, int index, const std::uint64_t* args, int argc, std::uint64_t result);
// A "KH2s" packet: the other player's script effects' place and rotation (Wisdom's shots, KH2COOP_FORM_FX_SHOTS=1; the
// Limit script's effects, KH2COOP_LIMIT_FX_MOVES=1; game thread).
void MotionMirrorOnShotPacket(const char* buf, int n);
// The copy's spell script (a spell the peer cast, cast again on our copy) is running now: its HP changes are dropped.
bool MotionMirrorCopySpellRunning();
// Before a script's 2/21 trap_teamwork_alloc or 2/11 trap_attack_set_radius: one Reflect barrier per Sora (TODO 1.494)
void MotionMirrorBarrierCall(int index, std::uint64_t* args);
// After a script's 2/66 trap_attack_get_reflect_count(attack): the host's count for a Reflect (TODO 1.404)
void MotionMirrorReflectCount(std::uint32_t attack, std::uint64_t* args);
// After a script's 1/138 trap_pax_start(set, entry, ...): the other player's Cure gets its own glow (TODO 1.518).
void MotionMirrorAfterPaxStart(std::uintptr_t by, const std::uint64_t* args);
// The copy's cast trigger reached `record` (its +0xDA0): true once for the spell we cast on it, while it runs.
bool MotionMirrorCastTrigger(std::uintptr_t actor, std::uintptr_t record);
bool MotionMirrorCasting(std::uintptr_t actor);  // we're casting the peer's spell on `actor` right now
// While on, our motions aren't sent: grab_sync.cpp runs the host's grab on our Sora, and sending its grab motion back
// put the host's copy into a second grab motion, which ended the grab there (bench 2026-10-14 01:25:14).
void MotionMirrorMute(bool on);
void MotionMirrorDebugCast(int slot);  // test command: our Sora casts the spell in slot 0-5 (no MP, no menu)
void MotionMirrorDebugDeadOwner();     // test command: the dead-owner attack guard (TODO 1.132)

}  // namespace kh2coop
