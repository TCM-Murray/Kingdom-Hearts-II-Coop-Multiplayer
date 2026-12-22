#pragma once
// The other player's Sora in story cutscenes (TODO 5.12, see cutscene_twin.cpp).
// CUTSCENE_TWIN in kh2coop_player.ini (personal, default 1) turns it off with 0.

#include <cstdint>

namespace kh2coop {

void CutsceneTwinInit();   // from OnInit, after AvatarLinkInit
void CutsceneTwinFrame();  // from OnFrame (research trace only, KH2COOP_TWIN_TRACE=1)
std::uint32_t CutsceneTwinMovesHash();  // of the cutscene_moves.txt lines in use (TODO 5.42)
bool CutsceneTwinIsTwin(int actorId);  // a scene actor id is the current scene's twin (the other player's Sora)
// A scene actor id whose body row we gave the other player's form body (TODO 5.35): a crowned body, as ACTOR_SORA.
bool CutsceneTwinPeerBody(int actorId, int object);

}  // namespace kh2coop
