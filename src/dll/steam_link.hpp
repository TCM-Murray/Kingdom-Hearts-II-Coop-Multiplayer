#pragma once
// Steam link (TODO 6.7): the avatar link's packets over Steam instead of UDP,
// for playing with a Steam friend without Radmin VPN or IP addresses.
//
// Uses the game's own Steam session (the game's steam_api64.dll, flat API
// exports only; the game starts Steam itself): Steam networking messages,
// unreliable like our UDP, routed by Steam (Valve's relays when needed).
// The host's game shows as joinable in the Steam friends list while co-op is
// on; the friend uses Join Game (or accepts Invite to Game) from the Steam
// overlay and connects. Any Steam friend may join, the first one only (user
// picks, session 25). Settings (kh2coop.ini):
//   PEER=steam                 Join Game before co-op starts = the friend; else the host, who waits for one to join
//   PEER=steam:<SteamID64>     send to that Steam account right away (typed ID)
//                              (or PEER=steam + STEAM_ID=<SteamID64>; see PeerSetting)
//   ROLE=host / friend         a fixed role (our benches and launchers)

#include <cstdint>

namespace kh2coop {

void SteamLinkInit(std::uint64_t peer);  // from AvatarLinkInit; peer 0 = none yet
bool SteamLinkJoined();             // Join Game was used, or a Steam ID is set: this PC joins someone
void SteamLinkLockRole(bool host);  // from AvatarLinkLockRole
void SteamLinkFrame(bool coopOn);  // every frame: starts once the game's Steam is up, runs Steam's callbacks
bool SteamLinkHasPeer();
void SteamLinkSend(const void* data, int len);
// Sends Steam refused so far, and the last refusal's EResult (25 = LimitExceeded: its send queue is full, L2181).
std::uint32_t SteamLinkSendFailures(int* lastResult);
int SteamLinkReceive(char* buf, int size);  // next message from the peer, 0 when none left

}  // namespace kh2coop
