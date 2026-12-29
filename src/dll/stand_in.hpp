#pragma once
// The other player's die or card on their copy (TODO 1.90 step 3), and their ship on the World Map (TODO 5.25).

#include <cstdint>

#include "puppet.hpp"

namespace kh2coop {

// From PuppetFrame (game thread): the copy we drive (0 none), the peer's last pose (null when stale or elsewhere),
// and whether the room changed or is loading (its actors are gone then).
void StandInFrame(std::uintptr_t copy, const PeerPose* pose, bool roomGone);
// TODO 1.312: our ride relative to our Sora for the pose (PeerPose's ride fields): false when we ride none.
bool StandInOurRidePose(float rel[12], float turn[3], bool* euler, std::int32_t* motion);
// From spawn_sync.cpp's SpawnTask hook: makes the body asked for, with the game's actor factory.
void StandInSpawnStep();
// From puppet.cpp's per-actor update hook, after the actor's own update: places the World Map ship and plays its motion.
void StandInAfterUpdate(std::uintptr_t actor);
// puppet.cpp, after it placed the copy this frame: the copy's ride under it (a ride body's copy, TODO 5.36).
void StandInCopyPlaced(std::uintptr_t copy);
// From puppet.cpp's motion hook: true for the game's own motion sets on the World Map ship while we drive it.
bool StandInBlocksMotion(std::uintptr_t actor);
// From the script call thunk, after the game's own trap_sysobj_player (1/3) asked by `asker`'s script: `answer`
// (args[0]) becomes the other player's Light Cycle for the enemies that ride with it (TODO 1.274).
void StandInSharePlayer(std::uintptr_t asker, std::uint64_t* answer);
// From the effect hook: an effect was made from manager `mgr`, entry `entry` of its file. If that is our own Light
// Cycle bike's while the other player's stand-in is shown here: the effect's id in the bike's file (what the game's
// effect start takes; the other game starts the same id on its stand-in's bike), else -1.
int StandInOurBikeEffect(std::uintptr_t mgr, int entry);
// The other player's bike made this effect of its file: the same one on their stand-in's bike (motion mirror).
void StandInPartEffect(int entry);
// From grab_sync.cpp: a boss's trap_player_capture_form (1/242) is running on our own player (the die / a card).
void StandInOurCapture();
// From grab_sync.cpp (TODO 1.506): a boss's change of this Sora was refused after its script faded him out: fades him
// back in once he is fully out. True once done (or tried); false while there is nothing to do.
bool StandInFadeBack(std::uintptr_t sora, const char* who);
// For our pose packet: our player is captured right now (from that call until its body is back to the one before).
bool StandInWeAreCaptured();
// Host: the other player's last pose says a boss's capture has them in another body (the die / a card): their own
// game moves that body, the copy follows it (grab_sync.cpp, TODO 1.172).
bool StandInPeerCaptureForm();
// Our own body's object where the room makes no copy of either player and both ride the same thing (the World Map's
// ship, the Light Cycle: F843), else 0. Both games follow the same rule there, so the other game has no copy of us.
std::uint32_t StandInOurRideBody();

}  // namespace kh2coop
