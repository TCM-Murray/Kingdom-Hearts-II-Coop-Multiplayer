#pragma once
// A Limit in either game sends the allies away in both games, except its partner (docs/DECISIONS.md L1; see
// limit_sync.cpp).

#include <cstdint>

namespace kh2coop {

void LimitSyncInit(bool host);                   // from WorldSyncInit, once the role is known
void LimitSyncFrame();                           // from WorldSyncFrame (game thread)
void LimitSyncOnPacket(const char* buf, int n);  // a "KH2I" packet from the other PC
// A Limit runs in our game or the other player's (puppet.cpp: the Sora copy is no party member then).
bool LimitSyncAnyLimit();
// Our own Limit's moves run, as the other game is told: from its start to its end mark (the game's Limit pointer stays
// set about 1 s longer).
bool LimitSyncOurLimit();
void LimitSyncOnPeerRestart();  // its packets count from 1 again
// The other player's Limit runs in this room: our Limit commands are refused meanwhile (DECISIONS L2).
bool LimitSyncPeerLimit();
// That Limit, or ours, has a companion as its partner (none: one of Limit Form's own Limits).
bool LimitSyncPeerPartner();
bool LimitSyncOurPartner();
bool LimitSyncTestTwo();  // bench only (KH2COOP_TEST_TWO_LIMITS=1): nothing of ours refuses a second Limit
// The other player's Limit keeps our member with this object id away (every member but its partners).
bool LimitSyncPeerHolds(std::uint32_t objId);
// The effect holder of the Limit our Sora uses now (the running Limit object's +0x18, L97), else 0.
std::uintptr_t LimitSyncOurLimitEffects();

}  // namespace kh2coop
