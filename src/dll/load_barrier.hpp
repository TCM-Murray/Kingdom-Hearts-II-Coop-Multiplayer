#pragma once
// Load barrier (TODO 5.10): both games leave a room load's black screen together (see load_barrier.cpp).

namespace kh2coop {

void LoadBarrierInit(bool host);                 // from AvatarLinkInit, once the role is known
void LoadBarrierFrame();                         // from OnFrame (game thread)
void LoadBarrierOnPacket(const char* buf, int n);  // "KH2L" packets from the other game
// Host, TODO 1.493: a boss fight runs in our room and the friend wasn't there for its start, so it waits outside until our
// next room load, which both games start together.
// The host's: closed to the friend; its player can move in it. The friend's: it waits outside.
enum : std::uint8_t { kRoomClosed = 1, kRoomFree = 2, kWaitsOutside = 4 };
std::uint8_t LoadBarrierRoomState();  // ours, for the other game
bool LoadBarrierFriendOutside();      // host: the friend waits outside, so nothing in our room waits for it
// The load both games share for the room we're loading or in: the host's load number with the world and room
// (the friend's is the host's load it follows), 0 if this load isn't one the host announced (spawn_sync.cpp's picks).
unsigned LoadBarrierLoadKey();
bool LoadBarrierAtTitle();    // host: our game went back to its title and has picked no room since
void LoadBarrierRoomPicked();  // from story_sync.cpp's CommitLocation hook: a room load has its room

}  // namespace kh2coop
