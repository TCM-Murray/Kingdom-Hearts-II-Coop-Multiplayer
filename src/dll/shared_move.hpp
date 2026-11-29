#pragma once
// A boss's move that both players play at once (TODO 1.20, see shared_move.cpp): Final Xemnas's desperation move.

#include <cstdint>

namespace kh2coop {

void SharedMoveInit(bool host);                   // from WorldSyncInit, once the role is known
void SharedMoveFrame();                           // from WorldSyncFrame (game thread)
void SharedMoveOnPacket(const char* buf, int n);  // a "KH2X" packet from the other PC
// Script call thunk (world_census.cpp), before the game's function; only watches.
void SharedMoveOnCall(int table, int index, const std::uint64_t* args);
void SharedMoveOnScene(const char* name);         // a cutscene starts (cutscene_twin.cpp), name as in the scene log
// Friend: this enemy, bound to the host's, runs its own brain now (its part of the shared move).
bool SharedMoveOwnBrain(std::uintptr_t actor);
// Friend: true for our Xemnas's main AI thread while it plays the move; that run is skipped (aggro.cpp's script-run
// hook). One brain kept it at its first line all fight, so with the brain on it ran the fight's opening attacks (the
// clone dance) in the move's first scene gap (F439); the move's acts and child threads run on.
bool SharedMoveHoldsThread(std::uintptr_t thread);
// Both games: the move holds our own Sora, from its act's start to its script's let-go (1/214), a room change or the
// time limit. Our Sora can't go down in it and is got up at once if it was (downed.cpp; TODO 1.320).
bool SharedMoveHoldsOurSora();
// Dev command "act <address hex> <act name>" (avatar_link.cpp, KH2COOP_DEBUG; the Cerberus and Bolt Tower benches,
// TODO 1.195, 1.197): this boss or enemy (B_ / M_ model) starts the act as its script's trap_obj_act_start (1/8) would. The caller has found it in the active actor
// list this frame (its liveness rule). Game thread. Returns the reply line.
const char* SharedMoveDebugAct(std::uintptr_t actor, const char* name);
// The same start for any live actor of the caller's (summon_sync.cpp: the summon's own "leave"); the reply line starts
// with "started" when it ran.
const char* SharedMoveStartAct(std::uintptr_t actor, const char* name);

}  // namespace kh2coop
