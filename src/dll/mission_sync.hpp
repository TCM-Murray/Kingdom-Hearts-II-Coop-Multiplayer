#pragma once
// A story fight's mission values (timer, counters, gauges) are the host's; the friend's game shows them (TODO 1.22;
// see mission_sync.cpp).

#include <cstdint>

namespace kh2coop {

void MissionSyncInit(bool host);                   // from WorldSyncInit, once the role is known
void MissionSyncFrame();                           // from WorldSyncFrame (game thread)
void MissionSyncOnPacket(const char* buf, int n);  // a "KH2N" packet from the host (friend side)
// Friend: the host's game runs the same mission in our room and its packets are fresh: its values count here.
bool MissionSyncHostOwnsHere();
// Both, from scene_sync.cpp's signal hook (exe+0x3AABE0) before the signal runs on: signal 17 is a medal pickup, the
// friend's own goes to the host's game (TODO 1.292). `from` is the call's return address less the exe's base.
void MissionSyncSignal(std::int32_t signal, std::uintptr_t from);
// Both, before a signal runs: a Mushroom XIII challenge's end (74 its timer, 75, 174) ends it in both games (TODO 1.462).
// Host: sent with the score and time it ends with. Friend: true = our own is left out, the host's comes.
bool MissionSyncEndSignal(std::int32_t signal, std::int32_t arg);
// Test (debug command drop, any thread): at our next frame in the field our Sora drops that many presents (> 0), or
// the other Sora's copy -count (< 0).
void MissionSyncDebugDrop(int count);
// Friend, from the script call thunks (world_census.cpp): true = one of our scripts' mission value calls (set / add
// count or gauge) that is left out, because the host's values count here.
bool MissionSyncHolds(int table, int index, const std::uint64_t* args);
// A mission call this module or scene_sync.cpp takes care of (values, their getters, the endings): the host's log of
// calls not sent leaves them out.
bool MissionSyncCovers(int table, int index);

}  // namespace kh2coop
