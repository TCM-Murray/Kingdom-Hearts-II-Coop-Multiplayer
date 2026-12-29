#pragma once
// Room following: the friend's game loads the host's room (see follow.cpp).

#include <cstdint>

namespace kh2coop {

void FollowInit(bool host);  // from AvatarLinkInit, once the role is known
// programs = the host's loaded map/btl/evt programs, state = its LoadBarrierRoomState; each newest packet
void FollowOnHostLocation(std::uint8_t world, std::uint8_t room, std::uint8_t door, const std::uint16_t programs[3],
                          bool hasActor, std::uint8_t state);
// We came too late for the host's fight and wait in another room (or another version of it) until it is over (TODO 1.493).
bool FollowWaitsOutside();
void FollowFrame();          // from OnFrame (game thread)
// Load barrier, friend side: start loading the host's new room at once (see follow.cpp).
// Skip sync: the host skipped a cutscene; our skip chain's own moves may pass the door lock for a while.
void FollowHostSkipped(bool ofHost);  // ofHost: the host's own skip has just arrived (not one of ours for it)
// Skip sync's catch-up (TODO 5.31): the host's game is known to be in another room than ours, or in ours with other
// programs.
bool FollowHostElsewhere();
// The load now starting is our scene's move into a room the host went through and has left: it is to keep our story, not
// take the host's newer one (TODO 5.51). Asked once per load. hostThere: it is the host's room, and ours stays only if the
// host's story is past the version of it we go into (TODO 1.485).
bool FollowTakeOwnStory(std::uint8_t world, std::uint8_t room, bool* hostThere);
// We went through the host's skipped scene first: it is still in that scene's room, or on its way after us (TODO 1.452).
bool FollowAheadOfHost();
// Why no room change of ours may start this frame (loading, a menu, a cutscene, another one on its way), nullptr
// when one may.
const char* FollowNotSafeNow();
// Reloads our room (same door and programs; fresh: the save's programs, as walking in again) if it can now (in the
// field, no menu or cutscene; a fight starts over); false with the reason otherwise.
bool FollowReloadRoom(const char** why, bool fresh = false);
// The host started our room over and our game hasn't loaded it again yet: its fight or song is the old try, and
// nothing it ends counts (TODO 1.214, 5.28).
bool FollowOwesReload();
// A room change was asked for (by us or, where RequestTransition is hooked, by the game) and its load hasn't
// started yet. A second request, or the soft reset, now would crash the game.
bool FollowRoomChangeStarting();
// Leaving to the title screen (link_watch.cpp): true = no room change may start (ours or the game's own).
void FollowHoldRoomChanges(bool hold);
// KH2COOP_DEBUG test (tools/debug_cmd.py double): two requests for our room in one frame.
void FollowDebugDoubleRequest();
// KH2COOP_DEBUG test (tools/debug_cmd.py warp, TODO 2.2): load this room with these programs (0xFFFF = the save's)
// once our game is safe. Meant for the host; the friend's game follows.
void FollowDebugWarp(std::uint8_t world, std::uint8_t room, std::uint8_t door, std::uint16_t map, std::uint16_t btl,
                     std::uint16_t evt, std::uint8_t kind = 0);
// kind: the host's own move's (FollowTakeAskedKind).
int FollowLoadNow(std::uint8_t world, std::uint8_t room, std::uint8_t door, const std::uint16_t programs[3], std::uint8_t kind,
                  const char** why);
// The kind of the move that asked for the load now starting (RequestTransition's 5th argument, L2192, L2565: 0 only moves, 1 and
// 2 end a Drive Form and refill, 3 refills); 0 when none asked for that room. Once per load.
std::uint8_t FollowTakeAskedKind(std::uint8_t world, std::uint8_t room);

}  // namespace kh2coop
