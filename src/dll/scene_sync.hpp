#pragma once
// Walk-in story scenes for either player (see scene_sync.cpp). On unless SCENE_SYNC=0.

#include <cstdint>

namespace kh2coop {

void SceneSyncInit(bool host);                 // from AvatarLinkInit, after WorldSyncInit (spawn sync checks bytes)
void SceneSyncOnPacket(const char* buf, int n);  // a "KH2T" packet from the peer
bool SceneSyncHudTakesBar();                   // an INFO line can go up now (F1550)
void SceneSyncOnPeerRestart();                 // the other game restarted: its go orders count from 1 again
void SceneSyncFrame();                         // from OnFrame (game thread)
// TODO 5.4: our RC of type 0x7F would run this settings entry; true = held until both players accepted it.
bool SceneSyncHoldEventRc(std::uint32_t settings);
// TODO 1.462: our menu would use this RC on the target of `info`; true = refused: it starts a challenge for both
// players (ReactionSyncStartsForBoth) and waits until both pressed it, or it runs already.
bool SceneSyncHoldStartRc(std::uint32_t cmd, std::uintptr_t info);
void SceneSyncBothStarted(std::uintptr_t on, std::uint32_t cmd);  // host: our Sora's RC reaches its script now
void SceneSyncRunSignal(std::int32_t signal, std::int32_t arg);  // friend: the host's signal, past our own hook
// TODO 1.236 step 1: +1 / -1 around our own Sora's command (puppet.cpp), for the settings call log.
void SceneSyncOwnCommand(int delta);
void SceneSyncOurTick(std::uintptr_t actor);   // from the player tick hook: runs an accepted event
std::uintptr_t SceneSyncInfoBarObject();       // the INFO bar object, 0 = none (TODO 5.2 probe)
// Whether the room's settings have an entry for this id with no group: what exe+0x3F5EF0 picks without checking
// that it found one (a mission's Retry is 0x8B, its Quit 0x8D).
bool SceneSyncHasJump(std::int32_t id);
// A settings entry of our room that hasn't run (the game sets a used one's id to -1) gives this treasure row (TODO 5.56).
bool SceneSyncRoomGives(std::uint32_t row);
bool SceneSyncMissionRunning();  // a mission (a forced or boss fight) runs: game::kMission, its flags +4 & 0x14 clear
void SceneSyncSayClientInGummi();              // INFO bar: why the Host can't land (gummi_menu.cpp)
void SceneSyncSaySettingsDiffer();             // INFO bar, once in a room: the PCs' co-op settings differ (TODO 6.2)
void SceneSyncSayJoined(bool back);            // INFO bar, once in a room: the other player joined / is back (7.1)
void SceneSyncSayRestartToJoin();  // INFO bar: Join Game used while we're the host (steam_link.cpp)
void SceneSyncSayJoinCode(bool missing);  // INFO bar: our JOIN_CODE is missing / someone used another one
void SceneSyncSaySameRole(int which);  // INFO bar, once in a room: both games are the Host, or both the Client (6.20)
void SceneSyncSayOtherVersion();  // INFO bar, once in a room: the other PC runs another build of the mod (TODO 7.8)

}  // namespace kh2coop
