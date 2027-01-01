#pragma once
// Reaction commands for one player at a time, with one brain (TODO 1.62, see reaction_sync.cpp).

#include <cstdint>

namespace kh2coop {

void ReactionSyncInit(bool host);                 // from WorldSyncInit, once the role is known
void ReactionSyncFrame();                         // from OnFrame while co-op is on (game thread)
void ReactionSyncAfterMenu(std::uintptr_t menu);  // from puppet.cpp, right after our command menu's update
void ReactionSyncOnPeerRestart();                 // the other game restarted: its lock-on's numbers start again
void ReactionSyncOnPacket(const char* buf, int n);  // a "KH2C" packet from the other PC
// Script call thunk (world_census.cpp), before the game's function: true = held back (offered to the friend).
bool ReactionSyncHolds(int table, int index, const std::uint64_t* args);
// Host: a hit applied to a player (HookApplyHit): Data Zexion's book's owner is the player his hit lands on (1.382).
void ReactionSyncNoteHit(std::uintptr_t victim, std::uintptr_t hit);
// Host: answers a script's lock-on target call for the friend's copy with the friend's own lock-on (TODO 1.199);
// true = answered in args[0], the game's call isn't made.
bool ReactionSyncCopyLockOn(int table, int index, std::uint64_t* args);
// Both games: the copy's own spell asking for its caster's target (2/23) gets the caster's aim, the enemy in its slot
// (TODO 1.416), or else the copy (TODO 1.365); true = answered in args[0], the game's call isn't made.
bool ReactionSyncCopySpellTarget(int table, int index, std::uint64_t* args);
// Our cast: the enemy our Sora's slot holds, by world sync's number (0 = none, itself or not an enemy both games know).
void ReactionSyncSpellAim(std::uintptr_t caster, std::uint16_t* netId, std::uint16_t* instance, std::uint32_t* point,
                          std::uint32_t* mode);
// The other player's cast, before its spell is cast on the copy: its aim, zeros included (TODO 1.416).
void ReactionSyncCopyAim(std::uint16_t netId, std::uint16_t instance, std::uint32_t point, std::uint32_t mode);
bool ReactionSyncBusy(std::uintptr_t boss);       // host: this boss offered a reaction command in the last second
// Host: whose this source's script is now, by the offers' rule: 1 our Sora, 2 the friend's copy, 0 neither.
int ReactionSyncPlayerOf(std::uintptr_t source);
// Host: whose RC this boss's script is running right now: 1 our Sora, 2 the friend's copy, 0 neither. Only the press's
// own frame (and the next) or while its script still holds that player after it, not ReactionSyncPlayerOf's 5 s.
int ReactionSyncRcUser(std::uintptr_t boss);
bool ReactionSyncUsedLately(std::uintptr_t boss, std::uint64_t frames);  // host: either player used an RC on it in that time
// Host: that player (1 our Sora, 2 the copy) pressed, in this very frame, a command on this boss that both players may
// use at once (kBothRcs): its script's capture and jump of that player now are that press's (TODO 1.338).
bool ReactionSyncBothPressNow(std::uintptr_t boss, int player);
// Host: both players are in this boss's own Jump at once (kSoraStocks: Xaldin). Each one's hits on him are then the move's own,
// as in the one-player game: they count and he reacts, though he holds the other one too (TODO 1.528).
bool ReactionSyncBothJump(std::uintptr_t boss);
// Friend: this field object, bound to the host's, runs its own brain now (our press of its reaction command).
bool ReactionSyncOwnBrain(std::uintptr_t actor);
// Friend: a counted RC (Xaldin's Jump) whose button is up but can't run now: refused in our menu, nothing sent or spent.
bool ReactionSyncKeepsPress(std::uint16_t cmd);
// Friend: we sent an RC use of ours to the host in the last 0.4 s: a hit on our Sora now came after the press, which
// in one-player play has its user already (puppet.cpp: no reaction, no HP; TODO 1.279). Not for a host hit whose
// mark (ReactionSyncHitMark) says the host had run a press of our mash before it (TODO 1.395).
bool ReactionSyncOurUseWaits(std::uint32_t mark = 0);
// Friend: this NPC's hit answers our RC on it (Beast's Castle's wardrobe, the failed Awake: TODO 1.445).
bool ReactionSyncAnswersUs(std::uintptr_t attacker);
// Host: for a hit on the friend's copy now, the number of the friend's last use our game ran before it; 0 when none,
// or while a grab or capture holds the copy (TODO 1.395).
std::uint32_t ReactionSyncHitMark();
void ReactionSyncOurTalk(std::uintptr_t sora, std::uint32_t type);  // friend: our Sora talks or examines (1.163)
// Friend: our Talk or Examine with this actor is still open: the game's task reads it to the end, so it must stay (1.504).
bool ReactionSyncTalkHolds(std::uintptr_t actor);
// Friend: the host's enemy `netId` holds our Sora, or we pressed an RC on it so lately that its answer isn't here (1.492).
bool ReactionSyncHoldsUs(std::uint16_t netId, std::uint16_t instance);
// This RC on this object starts a challenge for both players (Mushroom XIII, kBothStarts; TODO 1.462).
bool ReactionSyncStartsForBoth(std::uintptr_t on, std::uint32_t cmd);
bool ReactionSyncChallenger(std::uintptr_t actor);  // a Mushroom XIII, or one of its copies
std::uint64_t ReactionSyncBindFrames();  // host: frames until the friend's game has bound an object we list now
// Host, in our Sora's tick before the game's: our Sora uses this RC on `target` in that tick, as a press of ours would.
// false: refused, or another command is picked already.
bool ReactionSyncPress(std::uintptr_t sora, std::uint32_t cmd, std::uintptr_t target, std::uint32_t part);
void ReactionSyncOnScene(const char* name);       // a cutscene starts (cutscene_twin.cpp), name as in the scene log

}  // namespace kh2coop
