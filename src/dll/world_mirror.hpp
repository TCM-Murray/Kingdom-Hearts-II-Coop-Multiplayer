#pragma once
// World mirror, one brain (the host's) for every enemy: TODO 1.55 step 3, with world sync. See world_mirror.cpp.

#include <cstdint>

namespace kh2coop {

void WorldMirrorInit(bool host);                          // from WorldSyncInit, once the role is known
bool WorldMirrorWants(int table, int index);              // a script call the host sends (cheap check)
bool WorldMirrorIsPrize(int table, int index);            // a script call that makes prizes
// Friend: a prize call by our bound enemy's own script, skipped (the host's prizes for it come here).
bool WorldMirrorHolds(int table, int index, const std::uint64_t* args);
// Friend, TODO 1.322 rule D: before a script call, the host-run enemy whose own effect start it is (else 0); after the
// game's call, WorldMirrorHideEffect hides the effect its handle names (the host's comes by world mirror).
std::uintptr_t WorldMirrorHidesOwnEffect(int table, int index, const std::uint64_t* args);
void WorldMirrorHideEffect(std::uintptr_t actor, std::uint64_t result);
// Both games, TODO 1.295 / 1.341: the effect maker hook's effect (its holder, PAX entry, the effect), `inCall` true
// inside a script call; kept when it is an enemy's own, for the twin end (EndOwnTwin). Game thread.
void WorldMirrorEffectMade(std::uintptr_t holder, std::int32_t entry, std::uintptr_t fx, bool inCall,
                           std::uint32_t maker);  // maker: the effect start's caller (exe offset), 0 if not read
bool WorldMirrorWantsMaker();  // friend with the twin end on: WorldMirrorEffectMade uses the maker
// The actor a script call's argument names (its own handle, or a record whose +4 is the actor's handle), if it is in
// this game's actor list, else 0. Game thread.
std::uintptr_t WorldMirrorActorArg(std::uint64_t arg);
void WorldMirrorDebugMpDrive(int who);  // test command 31: 1/353 on our Sora (1) or the copy (2), TODO 1.390
// Friend: grab sync just began the host's scope view here: run its scope states that came before (TODO 1.82 Part 2).
void WorldMirrorScopeStarted();
// Host: a script call in the set above just ran (arguments as the script passed them, result if it returns one).
// Host, TODO 1.387: a live script-made attack's owner, id and the script's pc at trap_attack_new, or false.
bool WorldMirrorScriptAttack(std::uintptr_t attack, std::uintptr_t* owner, std::int32_t* id, std::int32_t* pc);
void WorldMirrorOnTrap(int table, int index, const std::uint64_t* args, int argc, std::uint64_t result);
void WorldMirrorOnPacket(const char* buf, int n);         // a "KH2V" packet from the host (friend side)
void WorldMirrorOnStatePacket(const char* buf, int n);    // a "KH2Y" packet: the host's effect and rotation states
// The field an effect script call sets (38 trap_effect_set_pos: its place; 41 set_dir: its rotation, set_dir's
// result), 4 floats, through the game's own getter; null if none. `effect` must be a live effect.
float* WorldMirrorFxField(int index, std::uintptr_t effect);
bool WorldMirrorShipFightRuns();  // the ship fight's minigame is the current one and running (TODO 1.50)
bool WorldMirrorShipPath(float m[16]);  // its current path matrix, while it runs (L2401)
void WorldMirrorOnPeerRestart();  // its room pieces are its old run's (TODO 1.233)
void WorldMirrorFrame();                                  // from WorldSyncFrame (game thread)

}  // namespace kh2coop
