#pragma once
// Mickey's rescue in co-op (TODO 1.3, DECISIONS Q6; see mickey_sync.cpp). On unless MICKEY_SYNC=0.

#include <cstdint>

namespace kh2coop {

void MickeySyncInit(bool host);                   // from AvatarLinkInit
void MickeySyncOnPacket(const char* buf, int n);  // a "KH2Z" packet from the peer
void MickeySyncOnPeerRestart();                   // the other game restarted: its rolls count from 1 again
void MickeySyncFrame();                           // from OnFrame (game thread)
// While our Mickey is out: our own Sora (lying), for the pose we send instead of Mickey; else 0.
std::uintptr_t MickeyRescueSora();
// False while that is our lying Sora and the game no longer keeps it (exe+0x2A11268, TODO 8.15 step 4): the pose
// then comes from the list head. MickeyRescueSora alone still says whether our Mickey is out.
bool MickeyRescueSoraKept();
// Our Sora getting up after our Mickey (the player again, Mickey still the actor list's head): for the pose we send.
std::uintptr_t MickeyHandBackSora();
// The loser's own Mickey standing in for the winner's (step c): moved after each of his updates (puppet.cpp's entity
// update hook); the game's own motion changes and hits on him are dropped there.
void MickeyAfterUpdate(std::uintptr_t actor);
// Our stand-in Mickey, or our Sora kept lying after his exit until the down takes over: the game's motion changes
// and hits are dropped (puppet.cpp).
bool MickeyStandIn(std::uintptr_t actor);
// Our stand-in Mickey while he is out, else 0: the host's enemies hit him for the friend's Mickey (TODO 1.116).
std::uintptr_t MickeyOurStandIn();
// Client: the Host is in our room and its roll isn't here (yet): our Game Over waits for it a moment (downed.cpp).
bool MickeyRollComing();
// The other player's Mickey is out (we lost the roll): from their 'I won't give up' to their 'revived'.
bool MickeyTheirsOut();
// The command menu build hook (exe+0x3F29E0), installed once for Mickey's owner swap and the target row (TODO 3.17).
bool MickeyMenuBuildHook();

}  // namespace kh2coop
