#include "puppet.hpp"
#include "stand_in.hpp"
#include "copy_blade.hpp"
#include "copy_sheet.hpp"
#include "form_look.hpp"
#include "summon_sync.hpp"
#include "watch.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <intrin.h>

#include "aggro.hpp"
#include "avatar_link.hpp"
#include "companion_heal.hpp"
#include "companion_sync.hpp"
#include "common.hpp"
#include "downed.hpp"
#include "game.hpp"
#include "grab_sync.hpp"
#include "limit_sync.hpp"
#include "liveness.hpp"
#include "mickey_sync.hpp"
#include "motion_mirror.hpp"
#include "spawn_step.hpp"
#include "reaction_sync.hpp"
#include "scene_sync.hpp"
#include "shared_move.hpp"
#include "menu_sora.hpp"
#include "target_row.hpp"
#include "world_census.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

// Verified (VERIFIED_OFFSETS.md).

// Leads from Volpestyle/kh2-multiplayer, verified by this slice's test.
constexpr std::uint8_t kNoCollide = 0x40;

// Functions (start bytes checked against the exe before hooking).
constexpr std::uintptr_t kPerEntityUpdate = 0x3BFD30;  // (actor)
constexpr std::uint8_t kPerEntityUpdateBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9};
constexpr std::uintptr_t kFriendAi = 0x1B0020;         // friend vtable +0x10: (typeHandler, actor)
constexpr std::uint8_t kFriendAiBytes[] = {0x48, 0x8B, 0xCA, 0xE9, 0x38, 0x36, 0x21, 0x00};
constexpr std::uintptr_t kMotionChainSet = 0x3C88C0;   // (motCtrl, motion, blend frames, start frame) -> u8 (F564)
constexpr std::uint8_t kMotionChainSetBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10};
// (motCtrl, motion) -> entry index in the actor's motion set(s) (motion * 4 + variant), -1 if it has none.
// A motion the actor lacks must never be set: SetMotion then leaves it in a T-pose (bench 2026-10-06).
constexpr std::uint8_t kFindMotionBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10};
// (motion set, entry) -> the entry's motion, 0 if the set has none: the check kFindMotion makes per candidate (L2137).
constexpr std::uintptr_t kMotionEntryData = 0x40D7A0;
constexpr std::uint8_t kMotionEntryDataBytes[] = {0x48, 0x83, 0xEC, 0x28, 0x44, 0x8B, 0xC2, 0xBA, 0xFF, 0xFF, 0xFF, 0xFF};
// Stat change funnel (lead: Volpestyle "ApplyStatDelta"): (actor, delta, stat, reactFlag) -> new value.
// Disassembly: reads actor+0x5C0 (stat channels, 12 bytes each: current, max, min); stat 0 = HP.
constexpr std::uintptr_t kApplyStatDelta = 0x3D2EB0;
constexpr std::uint8_t kApplyStatDeltaBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56};
// The player's HP change (its class's +0xE8; same arguments): the Drive and MP Rage a hit gives, then ApplyStatDelta.
constexpr std::uintptr_t kPlayerDamage = 0x3A85F0;
constexpr std::uint8_t kPlayerDamageBytes[] = {0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20};
// A landed hit's damage (Ghidra session 37, VERIFIED_OFFSETS Leads "How a landed hit becomes damage"):
// (victim, hit) applies hit+0x28 to stat hit+0x25 once, with the victim's survive rules (Second Chance, Once
// More). The hit record: +0x10 attacker handle, +0x18 flags (bit 1 applied), +0x20 attack handle, +0x25 stat,
// +0x26 reaction, +0x27 hit kind, +0x28 damage.
constexpr std::uintptr_t kApplyHit = 0x3D3BA0;
constexpr std::uint8_t kApplyHitBytes[] = {0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20};
constexpr std::uintptr_t kInReaction = 0x3D4880;       // (actor) -> in a hit reaction (Once More's test)
// The body's reaction to a hit (Ghidra session 37, VERIFIED_OFFSETS Leads "The player's hit reaction"; TODO 1.79).
constexpr std::uintptr_t kPlayerReaction = 0x3A73D0;   // player class vtable +0xC8: (class, actor, hit) -> exe+0x3D2FE0
constexpr std::uintptr_t kStatusRemap = 0x3EE9B0;      // (status, hit, actor): the reaction hit+0x26 by our states
constexpr std::uintptr_t kReactionClass = 0x3CE980;    // (reaction) -> 1, 3 (flinch), 4 (knockback), ...
constexpr std::uintptr_t kHudHurt[3] = {0x1688F0, 0x1688B0, 0x168930};  // (actor): class 3 / 4 / other, a HUD flag
constexpr std::uintptr_t kHitSpeed = 0x3CEAB0;         // (hit) -> knockback speed, from the attack object
constexpr std::uint8_t kHitSpeedBytes[] = {0x48, 0x8B, 0xC4, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00};
constexpr std::uintptr_t kHitPush = 0x3CEA00;          // (hit, float*, float*): knockback values, same
constexpr std::uint8_t kHitPushBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10};
// What a forwarded hit carries besides its damage (HitPacket.info).
constexpr std::uint32_t kHitInfoValid = 1u << 31;      // from the game's hit apply: the fields below are set
constexpr std::uint32_t kHitInfoNoSurvive = 1u << 24;  // the attack's +0x12 bit 5 (exe+0x3CEDE0)
constexpr std::uint32_t kHitInfoAttackerFlag = 1u << 25;  // the attacker's +0x6C8 bit 7 (exe+0x3CEE50)
// The hit landed on the sender's stand-in Mickey, not on its Sora copy: for the receiver's Mickey (TODO 1.116).
constexpr std::uint32_t kHitInfoOnMickey = 1u << 26;
// A script's own drain (no attack) that leaves its player alive by the HP the host knows: it stops at 1 here too (TODO 1.550).
constexpr std::uint32_t kHitInfoLeavesOne = 1u << 27;
// Party = {player, friend slot 0, friend slot 1}: exe+0x3D5C50 returns party
// member n (0 = player, else GetFriend(n-1)). GetFriend(i) = slots[i]. With the
// Sora copy in the party the slots hold {Goofy, empty}: the copy is no party
// member, which may be why enemies ignore it. Writing it into the empty slot
// crashed at once (2026-10-04): companion AI (exe+0x1B5E30) uses each friend's
// helper object at actor+0xDF8, which a Sora actor lacks. So instead GetFriend
// answers "the copy" for the empty slot to every caller outside companion AI
// and the party manager.
constexpr std::uintptr_t kGetFriend = 0x3C3270;     // (index) -> actor
constexpr std::uint8_t kGetFriendBytes[] = {0x48, 0x63, 0xC1, 0x48, 0x8D, 0x0D};
constexpr std::uint32_t kCharacterLookup = 0x3D5C98;  // exe+0x3D5C70's return from its GetFriend(1)
struct RvaRange {
    std::uint32_t lo, hi;
};
constexpr RvaRange kNoCloneCallers[] = {{0x1B0000, 0x1CE000},   // companion AI
                                        {0x3C2000, 0x3C4000}};  // party manager
// Party luck sums (TODO 1.36): enemy drops (exe+0x3DC170: Lucky Lucky +0x6C, prize factor +0x74)
// and prize amounts (exe+0x3ABA40: Jackpot +0x68) add up each party member's status block. The
// copy shares our Sora's block, so our bonuses counted twice (item drop factor 3.0 instead of 2.0,
// bench 2026-10-07). An empty member is skipped there (exe+0x3BA720 looks it up in the actor list).
// The item step's party sparkle loop (L327, return exe+0x3F6C6F): the copy there sent its sparkle to our Sora (its
// character is Sora's); HookItemApply makes the copy's own (TODO 3.7).
// The prize pickups' party loops (exe+0x3DBEA0, exe+0x3DC7C0 via exe+0x3D5C50's tail call, L174): the copy leaves orbs
// and munny for our own Sora; its player picks up their own in their game (your pick 2026-11-20, TODO 3.16; F79).
// 6/14 trap_friend_get (return exe+0x53E610, L2512): every script that asks it steers or warps a companion, and its
// warp writes past the end of a Sora's actor (L2513, TODO 1.421).
// The Limit list's and Limit Form's 'no companion is busy' checks (in exe+0x3E7E10 and exe+0x3D88E0): the other player
// held or knocked down would grey our solo Trinity and our form's Limits (TODO 1.514).
constexpr std::uint32_t kNoCloneExactCallers[] = {0x3DC208, 0x3DC2E7, 0x3ABA67, 0x3F6C6F, 0x3DBF3E,
                                                  0x3DC85E, 0x53E610, 0x3E7E57, 0x3D8977};
constexpr std::uint8_t kSetMotionBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10};

// Object table (00objentry, version 3): header {u32 version, u32 count} then
// 0x60-byte rows {u32 id, u8 type, ..., char model[32] @+8, char motionSet[32] @+0x28}.
// Verified 2026-10-04: header at exe+0x2A254D0, 1900 rows; id 92 = Donald (P_EX020, type 1 = party member).
constexpr std::uint32_t kObjRow = 0x60;
constexpr std::uint32_t kObjType = 0x04;  // u8: 0 = player class, 1 = party member

// Save data in memory starts with "KH2J". Leads disagree on where (0x9A98B0:
// Volpestyle/Archipelago; 0x9A9830: KH2 Lua library / Expert595), so check both.
constexpr std::uintptr_t kSaveCandidates[] = {game::kSave, 0x9A9830};
// World party table: save+0x3534 + 4*world = {player, active 1, active 2,
// bench}; 0x00 = the playable character, 0x01 Donald, 0x02 Goofy, 0x03 the
// world's ally (Beast, Mulan, Auron; 0x80 seen on it in some visits), 0x12
// empty. The user's saves: Beast's Castle 00 01 02 12 -> 00 03 02 01 once
// Beast joined, Olympus 00 83 01 02. An active slot = 0x00 makes the next room
// load spawn a real copy of the playable character in that member's place.
constexpr std::uintptr_t kPartyTable = 0x3534;
constexpr std::uint8_t kPartyPlayable = 0x00, kPartyDonald = 0x01, kPartyGoofy = 0x02, kPartyEmpty = 0x12;
constexpr std::uint32_t kMotionIdle = 0, kMotionFall = 4;
constexpr std::uint64_t kStaleFrames = 120;

using PFN_PerEntityUpdate = void(__fastcall*)(void* actor);
using PFN_FriendAi = void(__fastcall*)(void* typeHandler, void* actor);
using PFN_MotionChainSet = std::uint8_t(__fastcall*)(void* motCtrl, int motion, float blendFrames, float start);
using PFN_SetMotion = void(__fastcall*)(void* motCtrl, int motion, float blendFrames, float start);
using PFN_ApplyStatDelta = int(__fastcall*)(void* actor, int delta, int stat, int react);
PFN_ApplyStatDelta g_realApplyStatDelta = nullptr;
PFN_ApplyStatDelta g_realPlayerDamage = nullptr;
bool g_hostHit = false;  // friend: a hit the host's game sent is taking our Sora's HP: our own rules already ran
bool g_keepCollision = false;   // KH2COOP_PUPPET_COLLIDE=1: don't set no-collide on the puppet
// Damage forwarding (clone mode, KH2COOP_FORWARD_HITS, default on): the Sora
// copy shares our Sora's HP record, so HP loss on it is blocked here and sent
// to its owner, whose game applies it to their own Sora.
bool g_forwardHits = false;
constexpr int kMaxPendingHits = 16;
int g_pendingDamage[kMaxPendingHits], g_pendingReact[kMaxPendingHits], g_pendingInfo[kMaxPendingHits];
HitShape g_pendingShape[kMaxPendingHits];
std::uint64_t g_pendingArrived[kMaxPendingHits];  // GetTickCount64 when it came
std::uint32_t g_pendingMark[kMaxPendingHits];     // the host's mark: our last press its game ran before it (TODO 1.395)
int g_pendingCount = 0;
using PFN_ApplyHit = void(__fastcall*)(void* victim, void* hit);
PFN_ApplyHit g_realApplyHit = nullptr;
bool g_inCopyHit = false;  // inside the game's hit apply for the copy, already sent with its raw damage
bool g_hostOnlyHit = false;  // host: inside the game's apply of a hit of an attack only our game makes (PuppetHostOnlyHit)
bool g_ownMoveHit = false;  // friend: inside the game's hit apply on our Sora by our own-brain Xemnas (TODO 1.318)
std::uint32_t g_finishLogs = 0;  // friend: 'finish check' lines (HookApplyHit)
const char* ModelOf(std::uintptr_t actor);
int g_debugWho = -1, g_debugAmount = 0;  // test command (KH2COOP_DEBUG=1): damage for Sora / companion 1 / 2
std::uintptr_t g_debugDoneActors[8];      // who 4: the scene Soras already given the command
int g_debugDone = 0;
std::uint64_t g_debugSetFrame = 0;
// God mode (KH2COOP_GOD=1, automated tests only, never in the friend package; TODO 2.6): hits on the party still
// land (flinch, grabs) but cost at most 1 HP, and the HP is topped up right after.
// KH2COOP_ENEMY_GOD=1 (same rules, your idea 2026-10-13): the same for enemies (team 2), so a bench fight goes on
// as long as the test wants (the parity runs of TODO 1.55). The host applies the friend's hits the same way.
bool g_god = false, g_enemyGod = false;
// Low-HP hold (test command lowhp, automated tests only; TODO 1.58 heal bench): with god mode, a hit on our own Sora
// leaves it at this HP instead of full, so the companions see it low; a hit of 9999 or more (the benches' lethal
// hit) goes through to the downed rule, and so does every hit while it's down. 0 = off.
int g_godSoraHp = 0;
int g_statLogs = 0;
PFN_PerEntityUpdate g_realPerEntityUpdate = nullptr;
PFN_FriendAi g_realFriendAi = nullptr;
PFN_MotionChainSet g_realMotionChainSet = nullptr;
using PFN_FindMotion = int(__fastcall*)(std::uintptr_t, int);
PFN_FindMotion g_realFindMotion = nullptr;
// TODO 1.309: the variant the copy plays its motion in, the peer Sora's (F963): kept for the copy's motion controller
// (compared, never read through) and the motion we set; HookFindMotion gives it whenever the game looks that up.
std::uintptr_t g_forceCtrl = 0;
int g_forceMotion = -1, g_forceVariant = 0xFF;
// TODO 1.407: the peer's down on the copy. Their game starts its get-up past its lying part (downed.cpp, frame 119;
// its 8-frame blend first reads 0 to 8 there), so ours starts where their pose is, or catches up once when it is
// more than this far behind. The Healing Light's whole get-up sends ~0 and stays whole here.
constexpr int kMotionDownLying = 252, kMotionDownGetUp = 253;
constexpr int kMotionHalfGetUp = 254;  // the get-up after Mickey's last-HP Potion (half HP, TODO 1.460)
bool IsGetUp(int motion) { return motion == kMotionDownGetUp || motion == kMotionHalfGetUp; }
constexpr float kGetUpBehind = 30.0f, kGetUpCatchBlend = 8.0f;
int g_copyDown = -1;        // PuppetCopyDown
bool g_getUpCaught = false;  // this get-up already started where their pose was
int g_lastVariant = 0xFF;  // the variant asked with the copy's last motion set (0xFF none)
PFN_SetMotion g_setMotion = nullptr;

bool g_enabled = false;
// KH2COOP_CLONE_TARGET=1: GetFriend returns the Sora copy for the empty slot
// (see kGetFriend). KH2COOP_CLONE_TARGET_SKIP=<rva>,<rva>... lists more caller
// return addresses (hex) that must not get it, e.g. one that crashed.
bool g_cloneTarget = false;
bool g_itemTriggerHooked = false;  // the copy's item motion can't use items (HookItemTrigger): motion 9 allowed
using PFN_GetFriend = std::uintptr_t(__fastcall*)(int index);
PFN_GetFriend g_realGetFriend = nullptr;
std::uint32_t g_skipCallers[16];
int g_skipCount = 0;
struct CallerStat {
    std::uint32_t rva, gave, refused;
};
CallerStat g_callers[64];
int g_callerCount = 0;
// Target-field scan (KH2COOP_TARGET_SCAN=1): where enemies keep their target.
// v1 (exact Sora/companion pointer or handle in the first 0x1000 bytes of the
// enemy) found nothing in 13 reports. v2, every 15 frames: values pointing
// anywhere inside Sora's or the companion's first 0x1000 bytes, handles with
// bit 31 ignored, in the enemy itself (depth 0) and in up to 64 objects it
// points to (depth 1, first 0x400 bytes each).
bool g_targetScan = false;
constexpr std::uint32_t kScanBytes = 0x1000, kScanChildBytes = 0x400;
struct ScanHit {
    std::uint16_t parentOff, off;  // parentOff 0xFFFF = in the enemy itself
    std::uint8_t what;             // 0 Sora ptr, 1 companion ptr, 2 Sora handle, 3 companion handle,
                                   // 4 Sora cptr, 5 companion cptr (compressed pointer, see DecodeHandle)
    std::uint32_t count;
    std::int32_t inner;            // offset inside the target the pointer points to (pointers only)
};
ScanHit g_scan[256];
int g_scanCount = 0;
std::uint32_t g_scannedEnemies = 0;
std::uint64_t g_cloneFrame = 0;     // frame the copy was last updated by the game
std::uint16_t g_cloneRoom = 0xFFFF; // world/room it was updated in
std::uintptr_t g_save = 0;      // save data base, once found
bool g_solo = false;            // playing on without the other player (link_watch.cpp): no party change
// The copy stays out of the party table: solo_copy.cpp spawns it next to the player in every room, so Donald,
// Goofy and the world allies keep their places (the extra copy; the copy in Donald's slot was removed 2026-10-14).
std::uintptr_t g_clone = 0;     // player-class actor other than Sora seen last frame
// A copy we faded out (PuppetRemoveCopy) is gone for everyone at once, though the game updates it until the
// fade ends: aggro's player swap onto it in a Borough fight left the player pointer exe+0x2A105D0 at 0 when
// the game dropped it (crash exe+0x3C380C, bench session 27). Cleared at the next room change or load.
std::uintptr_t g_removed = 0;
std::uintptr_t g_cloneSeen = 0; // ... being collected this frame
// Their stamps (TODO 8.15): taken where the update hook sees the copy, so a free before PuppetFrame's commit refuses
// it; always written with the pointer next to them.
live::Held g_cloneHeld, g_cloneSeenHeld;
bool g_copyRefused = false;           // the last use found the copy not the one taken (logged at each change)
std::uint32_t g_copyRefusals = 0, g_copyRefusedLines = 0;
// Actors that were the player (list head) earlier in this room. A Drive Form swaps the player to
// another actor, and at its end the old form body stays in the room, still updated, until the next
// room change: it is player class and not the head, so it looked like a second copy and replaced
// the real one (two-PC test 2026-10-07 23:18, TODO 1.35). Cleared on every load.
constexpr int kMaxExPlayers = 8;
std::uintptr_t g_exPlayers[kMaxExPlayers] = {};
int g_exPlayerCount = 0;
std::uintptr_t g_lastPlayer = 0;
std::uint32_t g_otherCandidateLogs = 0, g_sceneActorLogs = 0;
std::uint32_t g_updatesThisFrame = 0;  // PerEntityUpdate calls since the last PuppetFrame
// Hold: a Sora copy left alone obeys the local controller like Sora, so when
// no peer pose applies it is frozen idle where it stands.
std::uintptr_t g_holdActor = 0;
PeerPose g_holdPose {};
PeerPose g_pose {};
std::uint64_t g_frame = 0, g_poseFrame = 0;
std::uint64_t g_letGoFrame = 0;  // when a script last let go of the copy (CopyHeldByScript)
std::uint32_t g_letGoMotion = 0;  // the other player's motion then
bool g_active = false;          // puppet driven this frame
std::uintptr_t g_actor = 0;     // actor we are driving
int g_lastMotion = -1;
bool g_settingMotion = false;   // our own SetMotion call is in progress
bool g_collisionSaved = false;
bool g_savedNoCollide = false;
std::uint32_t g_aiSkips = 0, g_transforms = 0;

bool IsPlayerClass(std::uintptr_t actor) {
    std::uintptr_t exe = ExeBase();
    auto row = *reinterpret_cast<const std::uintptr_t*>(actor + 0x918);  // -> object table row
    if (row <= exe || row >= exe + 0x3000000) return false;
    return *reinterpret_cast<const std::uint8_t*>(row + kObjType) == 0;
}

// Story cutscene actors: the scene's first SeqPlayAnimation (exe+0x2D2160) asks the actor factory
// exe+0x3DF930 for object | 0x40000000, which builds an event actor (exe+0x419230) whose class handle
// at actor+0 decodes to exe+0x752658 (the field Sora's: exe+0x750300; probe 2026-10-10). The scene's
// Sora (P_EX120, ACTOR_SORA...) and our cutscene twin are player-class objects, but never the copy:
// taken as the copy, the twin was held idle where it was made and never moved (bench 2026-10-10,
// TODO 5.12), and other scenes' actors were driven with the peer's pose.
constexpr std::uintptr_t kSceneActorClass = 0x752658;
bool IsSceneActor(std::uintptr_t actor) {
    return DecodeHandle(*reinterpret_cast<const std::uint32_t*>(actor)) == ExeBase() + kSceneActorClass;
}

// A motion's event 0x33, an engine's loop (every motion of the Light Cycle's bike has it): it reads the actor's sound
// file at +0xBB0 and writes the sound at +0xBE8. A cutscene actor ends at 0xBB0: the read faulted (F857) and the write
// went into the next one's memory. So on one it does nothing: the other player's bike has no engine sound (TODO 1.573).
constexpr std::uintptr_t kLoopSound = 0x3DB080;
constexpr std::uint8_t kLoopSoundBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57};
using PFN_LoopSound = void(__fastcall*)(std::uintptr_t actor, int slot, int sound, int bank);
PFN_LoopSound g_realLoopSound = nullptr;
void __fastcall HookLoopSound(std::uintptr_t actor, int slot, int sound, int bank) {
    if (!IsSceneActor(actor)) g_realLoopSound(actor, slot, sound, bank);
}

// Saves made while the copy took Donald's (or Goofy's) slot in the party table (the old mode) can still
// carry it. Checked every frame, so a loaded save and new worlds are caught before the next room load.
void RepairSavedCopy() {
    if (g_solo) return;
    std::uintptr_t exe = ExeBase();
    std::uint8_t world = *reinterpret_cast<const volatile std::uint8_t*>(exe + game::kNow);
    if (world >= 32) return;
    if (!g_save) {
        for (auto rva : kSaveCandidates)
            if (std::memcmp(reinterpret_cast<const void*>(exe + rva), "KH2J", 4) == 0) g_save = exe + rva;
        if (!g_save) return;
        Log("puppet: save data found at exe+0x%llX", static_cast<unsigned long long>(g_save - exe));
    }
    auto* entry = reinterpret_cast<std::uint8_t*>(g_save + kPartyTable + 4 * world);
    // A copy in the party entry came from a save made during co-op (TODO 5.19, two-PC test 2026-10-10:
    // after a restart the menu crashed at exe+0x36A4B2: the menu takes a companion entry holding Sora out
    // of bounds). Repair it: the member it replaced comes back. The saved entry shows where the replaced
    // member went: HB 00 01 02 12 patched was saved as 00 00 02 01 (Donald, left out of the active party,
    // on the bench), so the bench goes back to empty.
    if (entry[0] == kPartyPlayable && (entry[1] == kPartyPlayable) != (entry[2] == kPartyPlayable)) {
        int pos = entry[1] == kPartyPlayable ? 1 : 2;
        std::uint8_t other = entry[3 - pos], bench = entry[3];
        std::uint8_t back = other == kPartyGoofy                              ? kPartyDonald
                            : other == kPartyDonald                           ? kPartyGoofy
                            : (bench == kPartyDonald || bench == kPartyGoofy) ? bench
                                                                              : kPartyDonald;
        Log("puppet: world 0x%02X party entry %02X %02X %02X %02X has a Sora copy from a save made during co-op; "
            "repaired: active %d is %s again%s", world, entry[0], entry[1], entry[2], entry[3], pos,
            back == kPartyDonald ? "Donald" : "Goofy", bench == back ? ", off the bench" : "");
        entry[pos] = back;
        if (bench == back) entry[3] = kPartyEmpty;
    }
}

// held: a script holds the copy (CopyHeldByScript). Then the other player's Sora is grabbed too (grab_sync.cpp), and
// an attached actor's place reads (0, 0, 0): not a load. Letting go there set the copy idle, which ended the grab
// in the host's script (bench 2026-10-14 01:25:53).
bool ShouldDrive(bool held) {
    if (g_frame - g_poseFrame > kStaleFrames || !g_pose.hasActor) return false;
    // (0, 0, 0) is the peer mid-load, unless its motion is another file's (a capture, an RC): a scene's capture can put
    // it at the origin itself (a cylinder's jump draws its path from there, TODO 1.171; bench 2026-12-03)
    if (!held && !g_pose.otherBank && g_pose.pos[0] == 0.0f && g_pose.pos[1] == 0.0f && g_pose.pos[2] == 0.0f)
        return false;
    std::uintptr_t exe = ExeBase();
    std::uint8_t world = *reinterpret_cast<const volatile std::uint8_t*>(exe + game::kNow);
    std::uint8_t room = *reinterpret_cast<const volatile std::uint8_t*>(exe + game::kNow + 1);
    return world != 0xFF && world == g_pose.world && room == g_pose.room;
}

void Release() {
    if (g_actor && g_collisionSaved) {
        __try {
            auto* flags = reinterpret_cast<std::uint8_t*>(g_actor + game::kActorMotionFlags);
            *flags = static_cast<std::uint8_t>((*flags & ~kNoCollide) | (g_savedNoCollide ? kNoCollide : 0));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    g_actor = 0;
    g_lastMotion = -1;
    g_copyDown = -1;
    g_forceCtrl = 0;
    g_collisionSaved = false;
}

// The motion entry the actor's set gives `motion` now: id x 4 + the variant its stance picks (L2137); -1 none.
int MotionEntry(std::uintptr_t actor, int motion) {
    static int ok = -1;  // build check, once
    if (ok < 0)
        ok = g_realFindMotion || std::memcmp(reinterpret_cast<const void*>(ExeBase() + game::kFindMotion),
                                             kFindMotionBytes, sizeof(kFindMotionBytes)) == 0;
    if (!ok || motion < 0) return -1;
    using PFN_FindMotion = int(__fastcall*)(std::uintptr_t, int);
    return reinterpret_cast<PFN_FindMotion>(ExeBase() + game::kFindMotion)(actor + game::kActorMotCtrl, motion);
}

bool HasMotion(std::uintptr_t actor, int motion) { return MotionEntry(actor, motion) >= 0; }

// Entry i of a motion set (L2175: +4 its count, entry i at +0x10 + 16 i with a u16 type at +0 and a u32 handle at +8;
// as in any BAR, a u32 size at +0xC: a lead). Its data decoded as the game does (exe+0x4AD270 ignores bit 31).
bool SetEntry(std::uintptr_t set, int i, std::uintptr_t* data, std::uint16_t* type, std::uint32_t* size) {
    std::int32_t count = 0;
    if (!set || i < 0 || !ReadAny(set + 4, &count) || count <= 0 || count > 0x4000 || i >= count) return false;
    const std::uintptr_t e = set + 0x10 + 16 * static_cast<std::uintptr_t>(i);
    std::uint32_t h = 0;
    if (!ReadAny(e, type) || !ReadAny(e + 8, &h) || !ReadAny(e + 0xC, size)) return false;
    const std::uintptr_t base = h ? HandleBase(h) : 0;
    *data = base ? base | (h & 0x1FFFFFF) : 0;
    return true;
}

// TODO 1.309 research (KH2COOP_VARIANT_LOG=1, off by default): which variant each Sora plays. Logged when an actor's
// motion id, motion object (+0x170, the one playing: a new one at the same id = the game swapped the variant), the
// entry its stance picks now, or the stance bits (+0x120 bit 20, +0x6C8 bits 7 and 2, L2137) change; the copy also
// with the entry our set gave it (its own swaps are blocked: HookMotionChainSet).
int g_copySetEntry = -1;
bool VariantLogOn() {
    static int on = -1;
    if (on < 0) on = EnvInt("KH2COOP_VARIANT_LOG", 0) == 1;
    return on == 1;
}

void VariantTrace(std::uintptr_t copy) {
    static std::uint32_t lines = 0;
    if (!VariantLogOn() || lines >= 3000) return;
    struct Seen {
        std::int32_t motion = -2;
        std::uintptr_t object = 1;
        int entry = -2;
        std::uint32_t bits = ~0u;
    };
    static Seen seen[2];
    std::uintptr_t sora = 0;
    ReadAny(ExeBase() + game::kListHead, &sora);
    const std::uintptr_t actors[2] = {sora, copy};
    for (int k = 0; k < 2; ++k) {
        std::uintptr_t a = actors[k], object = 0;
        std::int32_t motion = -1;
        std::uint32_t f120 = 0, f6c8 = 0;
        if (!a || !ReadAny(a + 0x180, &motion) || !ReadAny(a + 0x170, &object) || !ReadAny(a + 0x120, &f120) ||
            !ReadAny(a + 0x6C8, &f6c8))
            continue;
        std::int32_t entry = -1;  // the entry the controller plays (L2138)
        ReadAny(a + game::kActorMotCtrl + 0x2C, &entry);
        const int pick = MotionEntry(a, motion);  // the copy's goes through HookFindMotion
        std::uint32_t bits = ((f120 >> 20) & 1) << 2 | ((f6c8 >> 7) & 1) << 1 | ((f6c8 >> 2) & 1);
        Seen& s = seen[k];
        if (motion == s.motion && object == s.object && entry == s.entry && bits == s.bits) continue;
        bool swapped = motion == s.motion && object != s.object;
        s = {motion, object, entry, bits};
        ++lines;
        Log("variant: %s motion %d, plays entry %d (variant %d)%s, stance %u%u%u (picks %d)%s", k ? "the copy" : "our Sora",
            motion, entry, entry >= 0 ? entry - motion * 4 : -1,
            k && g_copySetEntry >= 0 && g_copySetEntry != entry ? " but plays the entry set" : "", bits >> 2 & 1,
            bits >> 1 & 1, bits & 1, pick, swapped ? ": a new motion object at the same id (a variant swap)" : "");
    }
}

bool IsAttackMotion(int motion);  // below

// TODO 1.205: a motion the copy is to start a second time (PuppetMotionTwice), and until which frame the ask holds.
int g_twiceMotion = -1;
std::uint64_t g_twiceUntil = 0;

// The copy just went into `motion`, or is in it: its second start, if the other game asked for one.
void SecondStart(std::uintptr_t actor, int motion) {
    if (g_twiceMotion < 0) return;
    if (g_frame > g_twiceUntil) {
        g_twiceMotion = -1;
        return;
    }
    if (motion != g_twiceMotion) return;
    g_twiceMotion = -1;
    g_settingMotion = true;
    const float start = motion == g_copyDown && IsGetUp(motion) ? g_pose.motionTime : 0.0f;
    g_setMotion(reinterpret_cast<void*>(actor + game::kActorMotCtrl), motion, 0.0f, start);
    g_settingMotion = false;
    static int logs = 0;
    if (logs++ < 200) Log("puppet: motion %d started a second time (the peer's game started it twice in one frame)", motion);
}

void DriveMotion(std::uintptr_t actor) {
    // TODO 1.308: a look change waiting for its files (a Drive, a Revert): the copy's motion goes on until the new body
    // is on, then that change sets the pose's motion again (PuppetMotionAgain); the old body's set lacks the new
    // one's motions (a T-pose).
    if (FormLookPending()) return;
    // A Limit's or reaction command's motion the peer's game sent (motion_mirror.cpp) plays on while their pose
    // shows one, and a spell's cast motion while their Sora is in it; after it, the pose's motion is set again.
    if (MotionMirrorKeeps(actor, g_pose.otherBank, static_cast<int>(g_pose.motion), g_pose.motionTime)) {
        g_lastMotion = -1;
        g_copyDown = -1;
        return;
    }
    // A motion the other player's Sora went through between two of our samples (TODO 1.205): started here for this
    // frame, so what the game makes at its start is made (Strike Raid's catch, 234, between two quick throws: the
    // Keyblade's flash and the body's effect). Only attack motions and those from 200 up (as the restart rule below), and only one our set has; the
    // pose's own motion follows below in the same frame.
    static std::uint32_t skippedSeen = 0;
    if (g_pose.skippedMotion && g_pose.skippedMotion != skippedSeen) {
        const int skipped = static_cast<int>(g_pose.skippedMotion) - 1;
        if ((IsAttackMotion(skipped) || skipped >= 200) && skipped != g_lastMotion && skipped != static_cast<int>(g_pose.motion) &&
            HasMotion(actor, skipped)) {
            g_settingMotion = true;
            g_setMotion(reinterpret_cast<void*>(actor + game::kActorMotCtrl), skipped, 0.0f, 0.0f);
            g_settingMotion = false;
            static int logs = 0;
            if (logs++ < 200)
                Log("puppet: motion %d -> %d for this frame (the peer went through it between two samples), then %u",
                    g_lastMotion, skipped, g_pose.motion);
            g_lastMotion = skipped;
            SecondStart(actor, skipped);
        }
    }
    skippedSeen = g_pose.skippedMotion;
    std::uint32_t motion = g_pose.motion;
    // Sora's own motion set. 9 (item use) crashed a Sora clone in Volpestyle's tests; it only plays
    // once its item trigger is blocked on the copy (HookItemTrigger).
    bool known = motion != 9 || g_itemTriggerHooked;
    // e.g. the peer's rescue motions 252/253 when this PC's Sora motion set lacks them
    if (known && motion > 200 && !HasMotion(actor, static_cast<int>(motion))) known = false;
    // A Limit's or reaction command's motion comes from that file's set; the same id in Sora's set is
    // another motion (Bushido 252/253 = our lying / getting up), so show idle (or falling) instead, when the
    // peer's game didn't send which file it is (above).
    if (g_pose.otherBank) known = false;
    // TODO 1.484: a script let go of the copy, and the game put it in its own next motion (idle 0, or the landing 6 in the
    // air). Their game hears of it ~0.3 s later: until their motion changes, that one stays, not our idle or fall. A second
    // at most.
    if (g_pose.otherBank && g_letGoFrame && g_frame - g_letGoFrame < 60 && g_pose.motion == g_letGoMotion) {
        g_lastMotion = ReadAt<std::uintptr_t>(actor + game::kActorMotionBank) ? -1 : ReadAt<std::int32_t>(actor + game::kActorMotion);
        return;
    }
    // The other player's summon entry plays in their game, where their Sora stands in a motion ours lacks (252): the
    // copy keeps the summon call it was in (138) until the entry is over, not idle (your ask 2026-11-15).
    constexpr int kMotionSummonCall = 138;
    if (!known && g_lastMotion == kMotionSummonCall && CompanionSyncPeerSummonState() == 1) return;
    if (!known) motion = g_pose.airborne ? kMotionFall : kMotionIdle;
    // The peer's game started the same attack motion again (its time, in frames, fell back: Wisdom's 154 and the
    // forms' 183 in combos, bench 2026-11-11); the copy, set only when the id changes, played the old one on, without
    // its triggers (DECISIONS E4 d). KH2COOP_PUPPET_RESTART=1 starts it again; else only logged.
    static int restart = -1;
    if (restart < 0) restart = EnvInt("KH2COOP_PUPPET_RESTART", 0) == 1;
    static float lastTime = 0.0f;
    static int restartLogs = 0;
    float time = g_pose.motionTime, lastTimeWas = lastTime;
    // The pose is the playback sample (sender time only moves forward; a late packet never steps it back), so a fall
    // of more than a playback correction's frame or two is a restart.
    // Motions from 200 up too (TODO 1.183): Limit Form's Limit steps repeat theirs (Sonic Blade's Rave, 212, five
    // times); one that loops wraps where our copy's does, so starting it again there shows nothing. Not the lying one: it
    // loops by itself, and a new start would end the stars over a lying copy (TODO 1.95).
    bool again = static_cast<int>(motion) == g_lastMotion && motion != kMotionDownLying &&
                 (IsAttackMotion(static_cast<int>(motion)) || motion >= 200) && time + 4.0f < lastTime;
    lastTime = time;
    if (again && restartLogs < 300) {
        Log("puppet: the peer started motion %u again (time %.0f -> %.0f): %s", motion, lastTimeWas, time,
            restart ? "again here" : "not replayed");
        ++restartLogs;
    }
    // TODO 1.309: the peer's game swapped the variant at the same id (its stance ended mid-run, F963): set again.
    const int variant = motion == g_pose.motion ? g_pose.motionVariant : 0xFF;
    if (static_cast<int>(motion) == g_lastMotion && !(again && restart) && (variant == 0xFF || variant == g_lastVariant)) {
        float clock = 0.0f;
        if (IsGetUp(g_copyDown) && !g_getUpCaught && ReadAny(actor + game::kActorMotionClock, &clock) &&
            g_pose.motionTime - clock > kGetUpBehind) {
            g_getUpCaught = true;
            g_settingMotion = true;
            g_setMotion(reinterpret_cast<void*>(actor + game::kActorMotCtrl), g_copyDown, kGetUpCatchBlend, g_pose.motionTime);
            g_settingMotion = false;
            Log("puppet: the copy's get-up caught up from frame %.0f to their %.0f", clock, g_pose.motionTime);
        }
        SecondStart(actor, static_cast<int>(motion));  // the ask came after the copy went into it
        return;
    }
    // With the blend the other player's game passed for this change (TODO 1.56: with 0 every change was a hard cut,
    // seen on the copy's Keyblade); a motion started again, one put in place of theirs, or a new body's first (-1)
    // starts at once. Every change, attacks included (your pick 2026-11-27, as for companions and enemies, 1.243; it
    // was movement only, your rule of 2026-11-15, and a Drive's cut into the form's idle stuttered, TODO 1.308).
    static int useBlend = -1;  // KH2COOP_COPY_BLEND=0: every change at once, as before
    if (useBlend < 0) useBlend = EnvInt("KH2COOP_COPY_BLEND", 1) != 0;
    float blend = useBlend && !again && motion == g_pose.motion && g_lastMotion >= 0
                      ? static_cast<float>(g_pose.motionBlend)
                      : 0.0f;
    g_forceCtrl = actor + game::kActorMotCtrl, g_forceMotion = static_cast<int>(motion), g_forceVariant = variant;
    g_lastVariant = variant;
    const bool down = !g_pose.otherBank && motion == g_pose.motion &&
                      (static_cast<int>(motion) == kMotionDownLying || IsGetUp(static_cast<int>(motion)));
    const float start = down && IsGetUp(static_cast<int>(motion)) && g_pose.motionTime > kGetUpBehind
                            ? g_pose.motionTime
                            : 0.0f;
    g_settingMotion = true;
    g_setMotion(reinterpret_cast<void*>(actor + game::kActorMotCtrl), static_cast<int>(motion), blend, start);
    g_settingMotion = false;
    g_copyDown = down ? static_cast<int>(motion) : -1;
    g_getUpCaught = start > 0.0f;
    if (start > 0.0f) Log("puppet: the copy's get-up starts at their frame %.0f", start);
    if (VariantLogOn() && !ReadAny(actor + game::kActorMotCtrl + 0x2C, &g_copySetEntry)) g_copySetEntry = -1;
    Log("puppet: motion %d -> %u (peer %u, blend %.0f, variant %d)", g_lastMotion, motion, g_pose.motion, blend,
        variant == 0xFF ? -1 : variant);
    if (VariantLogOn()) Log("variant: the copy set motion %u: entry %d (variant %d)", motion, g_copySetEntry,
                            g_copySetEntry >= 0 ? g_copySetEntry - static_cast<int>(motion) * 4 : -1);
    g_lastMotion = static_cast<int>(motion);
    SecondStart(actor, static_cast<int>(motion));
}

std::uintptr_t g_eulerOn = 0;  // the copy we put in the three-angle turn mode (we clear only what we set)

void ApplyTransform(std::uintptr_t actor, const PeerPose& pose) {
    std::uintptr_t entity = actor + game::kActorEntity;
    auto* pos = reinterpret_cast<float*>(entity + game::kEntityPos);
    pos[0] = pose.pos[0];
    pos[1] = pose.pos[1];
    pos[2] = pose.pos[2];
    *reinterpret_cast<float*>(entity + game::kEntityAngle) = pose.angle;
    // The turn the matrix build reads after the updates (exe+0x3CCB90, F951, F952): the rails' three angles, tilt included,
    // as the peer's body has them, or the facing as a direction.
    auto* mode = reinterpret_cast<std::uint32_t*>(actor + game::kActorFlags);
    auto* turn = reinterpret_cast<float*>(actor + game::kActorRotVec);
    if (pose.euler) {
        if (g_eulerOn != actor) Log("puppet: the Sora copy turns by three angles, as the other player's body (the rails)");
        *mode |= game::kFlagTurnEuler;
        for (int i = 0; i < 3; ++i) turn[i] = pose.turn[i];
        g_eulerOn = actor;
    } else {
        if (g_eulerOn == actor) {
            *mode &= ~game::kFlagTurnEuler;
            turn[1] = 0.0f;  // a direction's y
            Log("puppet: the Sora copy turns by its facing again");
        }
        g_eulerOn = 0;
        *reinterpret_cast<float*>(entity + game::kEntitySin) = std::sin(pose.angle);
        *reinterpret_cast<float*>(entity + game::kEntityCos) = std::cos(pose.angle);
    }
    // Leftover movement terms would drag him back toward Sora before our next write.
    std::memset(reinterpret_cast<void*>(actor + game::kActorVelocity), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void*>(actor + game::kActorCarried), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void*>(actor + game::kActorAccel), 0, 0x18);
    if (g_keepCollision) return;
    auto* flags = reinterpret_cast<std::uint8_t*>(actor + game::kActorMotionFlags);
    if (!g_collisionSaved) {
        g_savedNoCollide = (*flags & kNoCollide) != 0;
        g_collisionSaved = true;
    }
    *flags |= kNoCollide;
}

// Removing a player-class actor (exe+0x3A8F30(actor), and the class method exe+0x3A7120(?, actor)) does the
// player's cleanup whenever the player pointer exe+0x2A105D0 is set, whoever is removed: clears that pointer,
// exe+0x718CB0 and exe+0x2A10420, and tears down +0xDC0, which every player-class actor points at the same
// global (exe+0x2A10620, set by the constructor exe+0x3A7A40). Fading out the copy in a Borough fight thus
// left our Sora without a player and crashed (exe+0x3C380C reads the pointer, bench session 27). For a copy
// we removed, the pointer is hidden during the call, so only the actor's own removal (exe+0x3D6770) runs.
constexpr std::uintptr_t kRemovePlayerA = 0x3A8F30;  // (actor)
constexpr std::uintptr_t kRemovePlayerB = 0x3A7120;  // (?, actor)
constexpr std::uint8_t kRemovePlayerBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x3D};
using PFN_RemovePlayerA = void(__fastcall*)(std::uintptr_t);
using PFN_RemovePlayerB = void(__fastcall*)(void*, std::uintptr_t);
PFN_RemovePlayerA g_realRemovePlayerA = nullptr;
PFN_RemovePlayerB g_realRemovePlayerB = nullptr;
std::uint32_t g_guardedRemovals = 0;

std::uintptr_t HidePlayerFor(std::uintptr_t actor) {
    auto* player = reinterpret_cast<std::uintptr_t*>(ExeBase() + game::kPlayerPtr);
    std::uintptr_t saved = *player;
    if (!actor || actor != g_removed || !saved || saved == actor) return 0;
    *player = 0;
    return saved;
}

void RestorePlayer(std::uintptr_t saved, std::uintptr_t actor) {
    if (!saved) return;
    auto* player = reinterpret_cast<std::uintptr_t*>(ExeBase() + game::kPlayerPtr);
    if (*player == 0) *player = saved;
    if (++g_guardedRemovals <= 10)
        Log("puppet: the Sora copy (actor exe+0x%llX) removed without the player's cleanup",
            static_cast<unsigned long long>(actor - ExeBase()));
}

void __fastcall HookRemovePlayerA(std::uintptr_t actor) {
    std::uintptr_t saved = HidePlayerFor(actor);
    g_realRemovePlayerA(actor);
    RestorePlayer(saved, actor);
}

void __fastcall HookRemovePlayerB(void* a, std::uintptr_t actor) {
    std::uintptr_t saved = HidePlayerFor(actor);
    g_realRemovePlayerB(a, actor);
    RestorePlayer(saved, actor);
}

// Freezes a Sora copy idle at the spot where the hold began.
void HoldClone(std::uintptr_t actor) {
    if (g_holdActor != actor) {
        std::uintptr_t entity = actor + game::kActorEntity;
        auto* pos = reinterpret_cast<const float*>(entity + game::kEntityPos);
        g_holdPose = PeerPose {0, 0, true, false, {pos[0], pos[1], pos[2]},
                               *reinterpret_cast<const float*>(entity + game::kEntityAngle), kMotionIdle};
        g_settingMotion = true;
        g_setMotion(reinterpret_cast<void*>(actor + game::kActorMotCtrl), static_cast<int>(kMotionIdle), 0.0f, 0.0f);
        g_settingMotion = false;
        g_holdActor = actor;
        Log("puppet: Sora copy held idle at (%.0f, %.0f, %.0f)", pos[0], pos[1], pos[2]);
    }
    ApplyTransform(actor, g_holdPose);
}


bool CopyHeldByScript(std::uintptr_t actor);  // a boss's script holds the copy (below)

// The FriendAI we skip (exe+0x3C3660) also runs the actor's timers (exe+0x3D68B0), and with them its timed effect
// (+0xD38, timer +0xD40): the sparkle an orb pick-up starts on a party member (exe+0x3D7BD0). Skipped, it never
// ended: Donald and Goofy kept sparkling in the friend's game (TODO 1.206). That one timer, as the game runs it.
// The slot is the game's own, cleared by it and by form_look.cpp when either ends the instance.
const char* WhoIs(std::uintptr_t actor);  // below
void TickTimedEffect(std::uintptr_t a) {
    __try {
        std::uintptr_t fx = *reinterpret_cast<const std::uintptr_t*>(a + 0xD38);
        if (!fx) return;
        auto* left = reinterpret_cast<float*>(a + 0xD40);
        *left -= *reinterpret_cast<const float*>(ExeBase() + game::kFrameStep);
        if (*left > 0.0f && !(*reinterpret_cast<const std::uint32_t*>(a + 0x18C) & (1u << 14))) return;
        MotionMirrorEndFx(fx);
        *reinterpret_cast<std::uintptr_t*>(a + 0xD38) = 0;
        static std::uint32_t logs = 0;
        if (logs++ < 20) Log("puppet: %s's timed effect (an orb's sparkle) ran out: ended as its own timer would", WhoIs(a));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void __fastcall HookFriendAi(void* typeHandler, void* actor) {
    auto a = reinterpret_cast<std::uintptr_t>(actor);
    if (WorldSyncSkipAi(a)) {  // a companion copying the host's (world_sync.cpp)
        TickTimedEffect(a);
        return;
    }
    if (g_active && a == g_actor) {
        ++g_aiSkips;
        TickTimedEffect(a);
        __try {
            if (!CopyHeldByScript(a)) DriveMotion(a);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("puppet: exception setting motion");
        }
        return;  // the puppet never runs its own AI
    }
    g_realFriendAi(typeHandler, actor);
}

// A boss's script holding the copy (TODO 1.62): trap_obj_hook(copy, n, boss) sets +0xD48 (Data Roxas's Keyblade
// steal: capture, hook, attach, then the reaction command while trap_obj_motion_is_capture(copy) = 1; the game clears
// +0xD48 when the hold ends, ~3.5 s). Driving the copy from the other player's pose in the meantime put it back into
// its own motion 10 frames into the grab, and the script dropped the steal before offering it (bench 2026-10-14
// 00:50:10). So while it's set the copy's motion and place are the script's: no pose, no motion, no motion block.
// Capped, in case something leaves +0xD48 set.
// 60 s: Data Xemnas's skyscraper chains two reaction commands in one hold, past the old 15 s (F365).
constexpr std::uint64_t kMaxHeldFrames = 3600;
std::uint64_t g_heldSince = 0;  // frame the hold on the copy started (0 = not held)
bool g_jumpPlaced = false;       // this hold is a jump both make and the copy took the peer's newest place (below)
std::uint32_t g_holds = 0;
std::uint32_t g_hookedPlayerLogs = 0;     // PuppetHookedPlayer lines
std::uintptr_t g_hookedPlayerThread = 0;  // the hook its last line named: compared only, never read through
// Host: the enemy's script event running now that a Sora's own motion set off, and that Sora (MotionEventOf). Only
// for the length of that call, in which the game plays that motion on that Sora: both exist.
struct MotionEvent {
    std::uintptr_t asker;  // the enemy whose script runs it, 0 = none
    std::uint32_t user;    // the Sora's handle
};
MotionEvent g_motionEvent{};

bool CopyHeldByScript(std::uintptr_t actor) {
    if (!actor || actor != g_clone) return false;
    std::uintptr_t hook = *reinterpret_cast<const volatile std::uintptr_t*>(actor + game::kActorHook);
    // Also a grab without trap_obj_hook (Data Roxas's grab with motion 256: capture, move to space, attach; his throw
    // then hits the grabbed Sora): driving the copy freed it from the grab within 0.1 s (bench 2026-10-14 01:43:43).
    const bool jump = GrabSyncJumpCaptureMovesCopy(actor);
    if (!hook && !GrabSyncCopyHeld() && !jump) {
        if (g_heldSince) Log("puppet: the script let go of the Sora copy after %.1f s: it follows the other player again",
                             (g_frame - g_heldSince) / 60.0);
        if (g_heldSince && g_jumpPlaced) GrabSyncJumpCopyLanded(actor);
        if (g_heldSince) {
            g_letGoFrame = g_frame;
            g_letGoMotion = g_pose.motion;
        }
        g_jumpPlaced = false;
        g_heldSince = 0;
        return false;
    }
    if (!g_heldSince) {
        g_heldSince = g_frame;
        ++g_holds;
        Log("puppet: a script holds the Sora copy (%s, #%u): its motion and place are the script's",
            hook ? "hook +0xD48 set" : "an enemy's grab", g_holds);
        g_jumpPlaced = false;
    }
    // A jump both make: the capture starts here as it arrives, the pose plays back later, so the copy was held where
    // the peer stood before the script's teleport, facing as then (bench 2026-12-03). Its own capture moves it from the
    // peer's newest place and facing, once those are the capture's (the teleport and the facing come before it there).
    PeerPose now{};
    if (jump && !g_jumpPlaced && AvatarLinkPeerNow(now) && now.hasActor && now.otherBank) {
        const float* was = reinterpret_cast<const float*>(actor + game::kActorEntity + game::kEntityPos);
        Log("puppet: a jump both make: the Sora copy starts from the other player's newest place (%.0f, %.0f, %.0f) "
            "%.0f deg, not (%.0f, %.0f, %.0f)", now.pos[0], now.pos[1], now.pos[2], now.angle * 57.29578f, was[0],
            was[1], was[2]);
        ApplyTransform(actor, now);
        const int ran = GrabSyncJumpCopyCalls(actor);
        Log("puppet: a jump both make: the host's fly %s, its facing %s on the Sora copy too",
            ran & 1 ? "run" : "not run", ran & 2 ? "run" : "not run");
        g_jumpPlaced = true;
    }
    if (g_frame - g_heldSince > kMaxHeldFrames) {
        if (g_frame - g_heldSince == kMaxHeldFrames + 1)
            Log("puppet: the Sora copy still held after %llu s: driven from the other player's pose again",
                static_cast<unsigned long long>(kMaxHeldFrames / 60));
        return false;
    }
    return true;
}

// Host: a script holding the copy may steer by its movement vector (the claymore's ride: 1/111, F782), which the copy's
// own update set from our stick (every player reads pad 0, L2003). It gets the friend's Sora's, set in the friend's
// game from its stick and camera, or no input (the facing, speed 0, as the game's stick at rest) while none is fresh:
// never our stick (TODO 1.264). Written before the copy's hooked step runs its thread (HookHeldStep), where the update's
// gate kept the movement (L2201): the claymore's thread reads the speed before it steers, and skips 1/111 at 0 (L2205;
// written as 1/111 was called, our stick stopped the ride, TODO 1.359).
std::uint32_t g_steerFrames = 0, g_steerIdleFrames = 0, g_steerLogs = 0;
bool g_steerTheirs = false;

void HeldSteer(std::uintptr_t copy) {
    float v[4];
    bool theirs = AvatarLinkPeerSteer(v);
    if (!theirs) {
        float facing = *reinterpret_cast<const float*>(copy + game::kActorFacing);
        v[0] = std::sin(facing), v[1] = 0.0f, v[2] = std::cos(facing), v[3] = 0.0f;
    }
    std::memcpy(reinterpret_cast<void*>(copy + game::kActorMove), v, sizeof(v));
    ++(theirs ? g_steerFrames : g_steerIdleFrames);
    if (theirs != g_steerTheirs && g_steerLogs++ < 40)
        Log("puppet: the held Sora copy now moves by %s (%.2f, %.2f, speed %.1f; %u frames by the friend's, %u with "
            "none so far)", theirs ? "the friend's stick" : "no input (none fresh from the friend)", v[0], v[2], v[3],
            g_steerFrames, g_steerIdleFrames);
    g_steerTheirs = theirs;
}

// TODO 1.246 (F1191, F1192): the copy's update sets its movement from our stick too, and the ground step plays the stop
// scuff (step 8) on each frame a walk or run (motion 1, 2) has speed 0: with our stick at rest the copy's run scuffed
// every frame. Its movement follows the motion it plays instead (your pick 2026-12-07): its own walk or run speed, else
// at rest; its facing as the direction, as the game's stick at rest. Written after the update's stick write, as
// HeldSteer's. The one scuff the runner's own game plays at its stop doesn't play on the copy.
void CopyOwnMovement(std::uintptr_t copy) {
    std::int32_t motion = -1;
    float facing = 0.0f, speed = 0.0f;
    if (!ReadAny(copy + game::kActorMotion, &motion) || !ReadAny(copy + game::kActorFacing, &facing)) return;
    if (motion == 1) ReadAny(copy + game::kActorWalkSpeed, &speed);
    if (motion == 2) ReadAny(copy + game::kActorRunSpeed, &speed);
    const float v[4] = {std::sin(facing), 0.0f, std::cos(facing), speed};
    std::memcpy(reinterpret_cast<void*>(copy + game::kActorMove), v, sizeof(v));
}

// A ride that reads its rider's stick itself (the Living Bone's Rodeo: 1/113 on the copy, F792) got our stick through
// our camera. Its answer, just made in exe+0x756B48, becomes the friend's own (made in the friend's game), or the
// stick at rest while none is fresh: never ours (TODO 1.266).
std::uint32_t g_stickFrames = 0, g_stickIdleFrames = 0, g_stickLogs = 0;
bool g_stickTheirs = false;

void HeldStick() {
    float v[4] = {};  // the stick at rest (exe+0x3A7FB0 gives all 0 for size 0)
    bool theirs = AvatarLinkPeerStick(v);
    std::memcpy(reinterpret_cast<void*>(ExeBase() + game::kGetMovementOut), v, sizeof(v));
    ++(theirs ? g_stickFrames : g_stickIdleFrames);
    if (theirs != g_stickTheirs && g_stickLogs++ < 40)
        Log("puppet: the held Sora copy's stick (1/113) is now %s (%.2f, %.2f, size %.2f; %u frames by the friend's, "
            "%u with none so far)", theirs ? "the friend's" : "at rest (none fresh from the friend)", v[0], v[2], v[3],
            g_stickFrames, g_stickIdleFrames);
    g_stickTheirs = theirs;
}

// The friend's buttons held and pressed this frame (host, set in PuppetFrame): a script running for the copy reads them
// in place of pad 0's, the host's (0/80, 0/81; the boss tornado let the friend out on the host's jump, F796).
std::uint64_t g_friendPad = 0, g_friendPressed = 0;
std::uint32_t g_padLogs = 0;
bool g_padSeen = false;

}  // namespace

void PuppetAfterGetMovement(std::uintptr_t actor) {
    // No exception guard: the game's 1/113 has just read this actor's +0xDD0, and ActorOf found it in the actor list.
    if (AvatarLinkIsHost() && actor && actor == g_clone && CopyHeldByScript(actor)) HeldStick();
}

void PuppetAfterPadRead(std::uintptr_t thread, bool pressed, int bit, std::uint64_t* answer) {
    // The script thread running now is the one hooked on the copy (trap_obj_hook stores it at +0xD48, exe+0x3D76D0).
    std::uintptr_t hook = 0;
    if (!AvatarLinkIsHost() || !g_clone || !thread || !ReadAny(g_clone + game::kActorHook, &hook) || hook != thread) return;
    std::uint64_t bits = pressed ? g_friendPressed : g_friendPad;
    std::uint32_t host = static_cast<std::uint32_t>(*answer), now = static_cast<std::uint32_t>(bits >> bit & 1);
    *answer = (*answer & 0xFFFFFFFF00000000ull) | now;  // the answer's type tag kept
    if (!g_padSeen) {
        g_padSeen = true;
        Log("puppet: a script on the Sora copy reads the buttons (0/%d, button %d): the friend's from now on",
            pressed ? 81 : 80, bit);
    }
    if (host != now && g_padLogs++ < 40)
        Log("puppet: a script on the Sora copy read button %d %s: the friend's %u, not the host's %u", bit,
            pressed ? "pressed" : "held", now, host);
}

void PuppetHookedPlayer(std::uintptr_t asker, std::uint64_t* answer) {
    // An event a Sora's own motion set off: 'the player' is that Sora, as alone. By the enemy's pick, the blast at the
    // end of one player's Jump on Xaldin was the other's, who had pressed last, and took no HP (TODO 1.528).
    if (asker && asker == g_motionEvent.asker) {
        static std::uint32_t told = 0;
        if (static_cast<std::uint32_t>(*answer) != g_motionEvent.user && told++ < 40)
            Log("puppet: %s's script, in an event %s's motion set off, asked for the player: told that one (TODO 1.528; "
                "%u so far)", ModelOf(asker), ModelOf(DecodeHandle(g_motionEvent.user)), told);
        *answer = (*answer & 0xFFFFFFFF00000000ull) | g_motionEvent.user;  // the answer's type tag kept
        return;
    }
    // Same proof as PuppetAfterPadRead: the thread running now is the copy's hook. Field objects only: bosses keep
    // aggro.cpp's player (your pick 2026-12-15).
    std::uintptr_t hook = 0;
    if (!AvatarLinkIsHost() || !g_clone || !asker || !ReadAny(g_clone + game::kActorHook, &hook) || !hook ||
        hook != WorldCensusScriptThread())
        return;
    const char* model = ModelOf(asker);
    const std::uint32_t h = HandleOf(g_clone);
    if (model[0] != 'F' || model[1] != '_' || !h || static_cast<std::uint32_t>(*answer) == h) return;
    *answer = (*answer & 0xFFFFFFFF00000000ull) | h;  // the answer's type tag kept
    if (hook != g_hookedPlayerThread && g_hookedPlayerLogs++ < 20)
        Log("puppet: %s's script hooked on the Sora copy asked for the player: told the copy, its user (TODO 1.408)",
            model);
    g_hookedPlayerThread = hook;
}

namespace {

const char* WhoIs(std::uintptr_t actor);

// Research trace (your two-PC run 2026-10-21: in Land of Dragons 08/08-08/09 the host's ground combos stopped after
// the first swing for ~2.5 min, with or without lock-on; air combos and the friend's combos were fine). Logged for our
// Sora: each motion it asks for through exe+0x3C88C0 that differs from the one it plays, while either is an attack
// (150-199), with what let it through or blocked it; each Attack press with the menu's answer (HookCmdExecute). Both
// say who "the player" (kPlayerPtr, exe+0x2A105D0) is right then: aggro.cpp makes it the copy while an enemy's script runs. KH2COOP_COMBO_TRACE=0
// turns it off.
constexpr int kAttackMotionFirst = 150, kAttackMotionLast = 199;
constexpr std::uint32_t kMaxComboLogs = 5000;
bool g_comboTrace = false;
std::uint32_t g_comboLogs = 0;

bool IsAttackMotion(int motion) { return motion >= kAttackMotionFirst && motion <= kAttackMotionLast; }

const char* PlayerNow() {
    std::uintptr_t player = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kPlayerPtr);
    return player ? WhoIs(player) : "none";
}

void ComboTraceAsk(std::uintptr_t actor, int motion, const char* blockedBy) {
    if (g_comboLogs >= kMaxComboLogs || actor != *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead)) return;
    __try {
        int now = *reinterpret_cast<const std::int32_t*>(actor + 0x180);
        if (motion == now || (!IsAttackMotion(motion) && !IsAttackMotion(now))) return;
        if (++g_comboLogs == kMaxComboLogs) Log("combo: trace full (%u lines): no more combo lines", kMaxComboLogs);
        Log("combo: our Sora asks motion %d (plays %d): %s%s; the player is %s", motion, now,
            blockedBy ? "blocked by " : "let through", blockedBy ? blockedBy : "", PlayerNow());
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Our player's last motion change as the game asked for it: the actor, the motion and its blend in frames. Compared
// with the actor and motion of the pose being sent, never used as a pointer.
std::uintptr_t g_ourBlendActor = 0;
int g_ourBlendMotion = -1;
std::uint8_t g_ourBlend = 0;

// TODO 1.309: the copy plays its motion in the peer Sora's variant (F963), not the one its own stance picks: when the
// game looks up the motion we set for the copy's controller, it gets entry motion x 4 + their variant, if the copy's
// set has that entry (the check the game itself makes, kMotionEntryData), else the game's own pick. Not for any
// other actor or motion, nor a set without variants (an entry outside motion x 4 .. + 3).
int __fastcall HookFindMotion(std::uintptr_t ctrl, int motion) {
    int entry = g_realFindMotion(ctrl, motion);
    if (ctrl != g_forceCtrl || motion != g_forceMotion || g_forceVariant > 3 || entry < motion * 4 ||
        entry >= motion * 4 + 4)
        return entry;
    const int want = motion * 4 + g_forceVariant;
    if (want == entry) return entry;
    static int ok = -1;  // build check, once
    if (ok < 0)
        ok = std::memcmp(reinterpret_cast<const void*>(ExeBase() + kMotionEntryData), kMotionEntryDataBytes,
                         sizeof(kMotionEntryDataBytes)) == 0;
    if (!ok) return entry;
    using PFN_EntryData = std::uintptr_t(__fastcall*)(std::uintptr_t, int);
    auto has = reinterpret_cast<PFN_EntryData>(ExeBase() + kMotionEntryData);
    std::uintptr_t primary = 0, secondary = 0;  // as the game's lookup: the secondary set first, then the primary
    ReadAny(ctrl, &primary);
    ReadAny(ctrl + 8, &secondary);
    std::uint8_t flags = 0;  // a set without variants answers the raw id (idle 0 looks like entry 0): no force
    if (!primary || !ReadAny(primary + 0xC, &flags) || !(flags & 1)) return entry;  // exe+0x40D7D0's test
    return (secondary && has(secondary, want)) || has(primary, want) ? want : entry;
}

std::uint8_t __fastcall HookMotionChainSet(void* motCtrl, int motion, float blendFrames, float start) {
    // The game re-sets every actor's motion each frame, restarting the clip;
    // for the puppet only our own SetMotion call may go through.
    // Also the cast motion of the other player's spell, cast on the copy (motion_mirror.cpp): the spell's script
    // checks it right away and stops if the copy isn't in it (bench 2026-10-12 22:07).
    auto actor = reinterpret_cast<std::uintptr_t>(motCtrl) - game::kActorMotCtrl;
    const char* blockedBy = nullptr;
    if (!g_settingMotion && !MotionMirrorCasting(actor) && !(g_heldSince && actor == g_clone)) {
        if ((g_active && actor == g_actor) || (!g_active && actor == g_holdActor))
            blockedBy = "the puppet";
        else if (WorldSyncBlocksMotion(actor, motion))
            blockedBy = "world sync";
        else if (DownedBlocksMotion(actor))
            blockedBy = "downed";
        else if (MickeyStandIn(actor))
            blockedBy = "Mickey's stand-in";
        else if (SummonSyncBlocksMotion(actor))
            blockedBy = "the other player's summon";
        else if (StandInBlocksMotion(actor))
            blockedBy = "the other player's map ship";
    }
    if (g_comboTrace) ComboTraceAsk(actor, motion, blockedBy);
    if (blockedBy) return 1;
    GrabSyncMotionSet(actor, motion, &blendFrames);
    // The blend the game itself passes at our own player's motion changes (TODO 1.56, F617): kept for the pose we
    // send, so the other game's copy blends as our Sora does. Logged with whether its controller and the copy's
    // may blend at all (+0x168 bit 0, L352).
    static std::uint32_t blendLogs = 0;
    bool ours = actor == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead) &&
                motion != *reinterpret_cast<const std::int32_t*>(actor + 0x180);
    if (ours) {
        g_ourBlendActor = actor, g_ourBlendMotion = motion;
        g_ourBlend = blendFrames < 0.0f ? 0 : blendFrames > 255.0f ? 255 : static_cast<std::uint8_t>(blendFrames);
    }
    if (ours && blendLogs < 400) {
        ++blendLogs;
        std::uint8_t copyFlag = 0;
        const bool copyRead = g_clone && ReadAny(g_clone + game::kActorMotCtrl + 0x168, &copyFlag);
        Log("blend log: our Sora motion %d -> %d, blend %.1f, start %.1f, blend flag %u, the copy's %d",
            *reinterpret_cast<const std::int32_t*>(actor + 0x180), motion, blendFrames, start,
            *reinterpret_cast<const std::uint8_t*>(actor + game::kActorMotCtrl + 0x168) & 1u,
            copyRead ? copyFlag & 1 : -1);
    }
    return g_realMotionChainSet(motCtrl, motion, blendFrames, start);
}

const char* WhoIs(std::uintptr_t actor) {
    std::uintptr_t exe = ExeBase();
    if (actor == *reinterpret_cast<const std::uintptr_t*>(exe + game::kListHead)) return "Sora";
    if (actor && actor == g_clone) return "Sora copy";
    if (actor == *reinterpret_cast<const std::uintptr_t*>(exe + game::kFriendSlots)) return "companion 1";
    if (actor == *reinterpret_cast<const std::uintptr_t*>(exe + game::kFriendSlots + 8)) return "companion 2";
    return "other";
}

// Healing (downed rule, user decision 2026-10-06: HP orbs do nothing while down, a Cure or an
// item gets the player up). The game applies heals through ApplyStatDelta, and the code that
// called it tells them apart (bench, return addresses on the stack): a Cure, like any heal
// "attack", comes through the hit handler exe+0x3D60C0 (returns to exe+0x3D613C), an item through
// exe+0x3C4B80 -> 0x3C0C30 (returns to exe+0x3C4C5E). HP orbs come through neither.
constexpr int kHealOther = 0, kHealCure = 1, kHealItem = 2;
constexpr std::uint32_t kCureReturn = 0x3D613C, kItemReturn = 0x3C4C5E;
// The copy isn't one of the actors a Cure heals, and an item used on it lands on our own Sora (it
// has Sora's character id). So a Cure that heals our Sora with the copy this close, and an item
// used on the copy, are sent to the other player instead. The reach is an estimate (logged).
std::uint64_t g_copyTargetFrame = 0;  // frame a menu command was executed on the copy (0 = none pending)
// shortcut: a party item landing within 10 s of a menu command on the copy is taken as aimed at it (local, no lag);
// another one used on our Sora in that time may go to the friend too. Real state: the command's target carried into
// the item use. TODO 8.11.
constexpr std::uint64_t kCopyTargetFrames = 600;  // its item lands ~1-2 s after the choice
// A Cure aimed at the copy puts it in companion 2's place in the Cure's party loop (TODO 3.17, your pick 2026-11-11;
// the loop asks for party members 0..2 only, L273).
// shortcut: the loop is the first ask for party member 2 by our Sora's script within 3 s of the command (0.4-1.0 s in
// the kept logs); a cast cut short lets the window run out. Real state: the cast's own target. TODO 8.11.
constexpr std::uint64_t kCureOnCopyFrames = 180;
constexpr std::uint32_t kCurePartyAsk = 0x42FA20;  // trap_sysobj_party's GetFriend call returns here (L273)
std::uint64_t g_cureOnCopyFrame = 0;  // frame of our Cure command on the copy (0 = none pending)
// Item use (exe+0x3F6D00, called when the item's effect lands): +4 item id (0 = done), +8 target
// actor, +0x14 target character. Item table: *(exe+0x2A25370), u32 count @+4, 0x18-byte rows from
// +8, u16 id @0, u16 power (% of max HP) @+4 (exe+0x3E39A0, 0x3C4B80). Ids 1 Potion, 2 Hi-Potion,
// 4 Elixir, 5 Mega-Potion, 7 Megalixir heal HP (5/6/7/0x83 the whole party); 3/6 are MP only.
constexpr std::uintptr_t kItemApply = 0x3F6D00;
constexpr std::uint8_t kItemApplyBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79, 0x04, 0x00, 0x48};
constexpr std::uintptr_t kItemTable = 0x2A25370;
using PFN_ItemApply = void(__fastcall*)(std::uint8_t*);
PFN_ItemApply g_realItemApply = nullptr;
constexpr int kMaxPendingHeals = 8;
int g_pendingHealPct[kMaxPendingHeals], g_pendingHealSource[kMaxPendingHeals], g_pendingHealInfo[kMaxPendingHeals];
int g_pendingHeals = 0;

bool CloneAlive();

int HealSource() {
    void* frames[12] = {};
    USHORT n = CaptureStackBackTrace(0, 12, frames, nullptr);
    std::uintptr_t exe = ExeBase();
    for (USHORT i = 0; i < n; ++i) {
        auto f = reinterpret_cast<std::uintptr_t>(frames[i]);
        if (f == exe + kCureReturn) return kHealCure;
        if (f == exe + kItemReturn) return kHealItem;
    }
    return kHealOther;
}

// The game's get-up of a KO'd party member it takes out of the room (exe+0x3C2890, exe+0x3C3600: exe+0x3C3BD0, then its
// sheet is saved). Not that call's other two callers, the get-up timer's.
bool LeaveGetUp() {
    void* frames[12] = {};
    const USHORT n = CaptureStackBackTrace(0, 12, frames, nullptr);
    for (USHORT i = 0; i < n; ++i) {
        const auto f = reinterpret_cast<std::uintptr_t>(frames[i]) - ExeBase();
        if (f == 0x3C28BB || f == 0x3C362B) return true;
    }
    return false;
}

const float* ActorPos(std::uintptr_t actor) { return reinterpret_cast<const float*>(actor + game::kActorEntity + game::kEntityPos); }

// One Cure can reach the other player twice: by distance (ForwardCure) and by the game's own party heal
// landing on the copy (ForwardCopyHeal); friend log 2026-10-06 22:19:35: "Cure, #1" 100% and "#2" 79% for
// one cast. The distance rule waits one frame and is dropped when the Cure healed the copy itself (the
// game's own amount wins).
int g_cureReachPct = 0;
std::uint64_t g_cureReachFrame = 0, g_copyCureFrame = ~0ull;

void FlushCureReach() {
    if (!g_cureReachPct || g_frame == g_cureReachFrame) return;
    AvatarLinkSendHeal(g_cureReachPct, kHealCure);
    g_cureReachPct = 0;
}

std::uintptr_t ItemRow(int item);

// How far our own Cure, Cura or Curaga heals, on the flat, by the Cure Elements we have (F1806). It was a guessed 500: the
// spell lit the other player from farther away than it healed them (issue 12, TODO 1.549).
constexpr int kCureElement = 24;
float OwnCureReach() {
    const std::uintptr_t row = ItemRow(kCureElement);
    std::uint16_t at = 0;
    std::uint8_t level = 0;
    if (!row || !ReadAny(row + 0x12, &at) || !ReadAny(ExeBase() + game::kBag + at, &level)) return kCureReach;
    return level >= 3 ? 1200.0f : level == 2 ? 600.0f : 280.0f;
}

// A Cure healed our Sora: the other player's copy in reach gets the same heal in their game.
void ForwardCure(std::uintptr_t sora, int delta) {
    __try {
        if (!g_active || !CloneAlive()) return;
        const float* a = ActorPos(sora);
        const float* b = ActorPos(g_clone);
        const float dist = std::hypot(a[0] - b[0], a[2] - b[2]);
        const float reach = CompanionHealCastsOn(sora) ? kCureReach : OwnCureReach();
        int maxHp = *reinterpret_cast<const int*>(*reinterpret_cast<const std::uintptr_t*>(sora + game::kActorStats) + 4);
        if (dist > reach) {
            Log("heal: our Cure (+%d) did not reach the other player (%.0f away, reach %.0f)", delta, dist, reach);
            return;
        }
        int pct = maxHp > 0 ? (delta * 100 + maxHp - 1) / maxHp : 100;
        if (g_copyCureFrame == g_frame) {
            Log("heal: our Cure (+%d) reaches the other player (%.0f away); already sent by its heal on the copy", delta, dist);
            return;
        }
        Log("heal: our Cure (+%d) reaches the other player (%.0f away)", delta, dist);
        g_cureReachPct = pct < 100 ? pct : 100;
        g_cureReachFrame = g_frame;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// A heal landed on the copy in our game (see HookApplyStatDelta). True = a Cure or an item, sent to the other player.
bool ForwardCopyHeal(std::uintptr_t copy, int delta, int react) {
    int source = HealSource();
    static int logged = 0;
    if (logged++ < 20) {
        void* frames[10] = {};
        USHORT n = CaptureStackBackTrace(0, 10, frames, nullptr);
        char text[200];
        int len = 0;
        std::uintptr_t exe = ExeBase();
        for (USHORT i = 0; i < n && len < 170; ++i) {
            auto f = reinterpret_cast<std::uintptr_t>(frames[i]);
            if (f > exe && f < exe + 0x3000000)
                len += sprintf_s(text + len, sizeof(text) - len, " %llX", static_cast<unsigned long long>(f - exe));
        }
        text[len] = 0;
        Log("heal: the Sora copy +%d (react %d, %s), exe callers:%s", delta, react,
            source == kHealCure ? "Cure" : source == kHealItem ? "item" : "orb or other", text);
    }
    if (source == kHealOther) return false;
    __try {
        int maxHp = *reinterpret_cast<const int*>(*reinterpret_cast<const std::uintptr_t*>(copy + game::kActorStats) + 4);
        int pct = maxHp > 0 ? (delta * 100 + maxHp - 1) / maxHp : 100;
        Log("heal: a %s on the Sora copy heals the other player%s", source == kHealCure ? "Cure" : "item",
            source == kHealCure && g_cureReachPct ? " (instead of the distance rule)" : "");
        if (source == kHealCure) {
            g_cureReachPct = 0;
            g_copyCureFrame = g_frame;
        }
        AvatarLinkSendHeal(pct < 100 ? pct : 100, source);
        CompanionHealSentToCopy();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return true;
}

// An item's row in the item table (F72), or 0.
std::uintptr_t ItemRow(int item) {
    auto table = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + kItemTable);
    if (!table) return 0;
    int count = *reinterpret_cast<const int*>(table + 4);
    for (int i = 0; i < count && i < 2048; ++i) {
        std::uintptr_t row = table + 8 + static_cast<std::uintptr_t>(i) * 0x18;
        if (*reinterpret_cast<const std::uint16_t*>(row) == item) return row;
    }
    return 0;
}

// An item's power (row +4) in % of max HP or MP, with our Sora's item bonus like 0x3F6D00.
int ItemPowerPercent(int item) {
    std::uintptr_t row = ItemRow(item);
    if (!row) return 0;
    int power = *reinterpret_cast<const std::uint16_t*>(row + 4);
    int rate = 100;
    std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
    if (sora)
        rate += *reinterpret_cast<const std::uint16_t*>(
            *reinterpret_cast<const std::uintptr_t*>(sora + game::kActorStats) + 0x1D0 + 0x54);
    int pct = (power * rate + 99) / 100;
    return pct < 100 ? pct : 100;
}

// An item's HP heal in % of max HP (0 = none) and its MP in % of max MP, by id as the game's apply (L326).
int ItemHealPercent(int item) {
    if (item == 0x83) return 100;
    return item == 1 || item == 2 || item == 4 || item == 5 || item == 7 ? ItemPowerPercent(item) : 0;
}
int ItemMpPercent(int item) {
    return item == 3 || item == 4 || item == 6 || item == 7 || item == 0x83 ? ItemPowerPercent(item) : 0;
}

// Item effects (TODO 3.7, your picks 2026-11-13): an item's sparkle shows on the Sora it was used on, in both games.
// The item step makes it right before the item use (L324), on the first party actor with the target's character: for
// the copy, our own Sora. The other game hears of it with the heal (ItemInfo in AvatarLinkSendHeal's info).
constexpr std::uint32_t kItemStepReturn = 0x3F6CDC;  // the item step's call of the item use, just after its sparkle
constexpr int kFxOnYou = 1, kFxOnMe = 2;  // the sparkle on the receiver's Sora / on the sender's (the receiver's copy)

int ItemInfo(int item, int mpPercent, int fx) { return (item & 0xFFFF) | (mpPercent & 0xFF) << 16 | fx << 24; }

int ItemEffect(int item) {  // row +6: the sparkle's id in the system holder; 0 = only the unbound use flash (L326)
    std::uintptr_t row = ItemRow(item);
    return row ? *reinterpret_cast<const std::uint16_t*>(row + 6) : 0;
}

// The item's sparkle on the actor, made as the item step makes it (L324).
bool ItemFxStart(std::uintptr_t actor, int item) { return PuppetSystemFx(actor, ItemEffect(item), 0x2712); }

// An item used on the copy: the step just made its sparkle on our Sora, the holder's newest record (L325). It is
// stopped there and made on the copy. Returns what happened, for the log.
const char* ItemFxToCopy(int item) {
    std::uintptr_t rec = 0, owner = 0, def = 0, fx = 0, part = 0, player = 0;
    std::uint16_t id = 0;
    if (!ReadAny(ExeBase() + game::kSystemFx + 0x18, &rec) || !rec || !ReadAny(rec + 0x50, &owner) ||
        !ReadAny(rec + 0x48, &def) || !def || !ReadAny(def + 2, &id) || !ReadAny(rec + 0x40, &fx))
        return "none found";
    if (owner == g_clone) return "already on the copy";  // aggro.cpp had made the copy the player
    ReadAny(ExeBase() + game::kPlayerPtr, &player);
    if (owner != player || id != ItemEffect(item)) return "the newest isn't ours (owner or id): left";
    if (fx && ReadAny(fx + 0x30, &part) && part)
        reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kStopEffect)(fx);
    return ItemFxStart(g_clone, item) ? "moved to the copy" : "stopped on our Sora, not made on the copy";
}

// The command menu's execute step exe+0x3B22D0(menu, command record, target) still knows the
// target (a 0x10-byte target info from exe+0x3BEE60: u32 actor handle @0); the item use it leads
// to only keeps the target's character id (Sora's for the copy). So a command executed on the copy
// is remembered until its item lands.
constexpr std::uintptr_t kCmdExecute = 0x3B22D0;
constexpr std::uint8_t kCmdExecuteBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10,
                                             0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xDA};
using PFN_CmdExecute = std::uint64_t(__fastcall*)(std::uintptr_t, const std::uint16_t*, std::uintptr_t);
PFN_CmdExecute g_realCmdExecute = nullptr;

std::uint64_t __fastcall HookCmdExecute(std::uintptr_t menu, const std::uint16_t* command, std::uintptr_t info) {
    // Only one companion's Limit at a time (docs/DECISIONS.md L2): while the other player's Limit runs, ours is refused
    // here, the game's own 'refused' (the menu offers it anyway when an ally stays as the other Limit's partner, bench
    // 2026-10-14). Limit Form's own (0x2C3) only while that Limit has a partner: it would send the partner away.
    // Our own Limit's follow-ups are commands of the same types: never refused while it runs.
    if (!LimitSyncTestTwo() && command && LimitSyncPeerLimit() && !LimitSyncOurLimit() &&
        (command[1] == 0x51 || (command[1] == 0x2C3 && LimitSyncPeerPartner()))) {
        Log("menu: Limit %#x refused: the other player's Limit runs (one Limit at a time)", command[0]);
        return 0;
    }
    // Our Limit waits for the host's word (about 0.1 s): alone it would run by now and take no other command.
    if (command && CompanionSyncLimitWaits()) {
        Log("menu: command %#x (type %#x) refused: our Limit waits for the host's answer", command[0], command[1]);
        return 0;
    }
    if (command && ReactionSyncKeepsPress(command[0])) return 0;
    // An RC that starts a challenge for both: refused until both players pressed it (TODO 1.462).
    if (command && info && SceneSyncHoldStartRc(command[0], info)) return 0;
    std::uint64_t result = g_realCmdExecute(menu, command, info);
    __try {
        std::uintptr_t target = info ? DecodeHandle(*reinterpret_cast<const std::uint32_t*>(info)) : 0;
        bool onCopy = target && target == g_clone;
        static int logged = 0;
        if (g_comboTrace && command && command[1] == 0x1 && g_comboLogs < kMaxComboLogs) {  // Attack (type 1)
            ++g_comboLogs;
            std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
            Log("combo: Attack press on %s -> %s, our Sora plays %d, the player is %s", target ? WhoIs(target) : "no target",
                static_cast<char>(result) ? "ok" : "refused", sora ? *reinterpret_cast<const std::int32_t*>(sora + 0x180) : -1,
                PlayerNow());
        } else if (onCopy || logged++ < 30)
            Log("menu: command %#x (type %#x) executed on %s -> %s", command[0], command[1],
                target ? WhoIs(target) : "no target", static_cast<char>(result) ? "ok" : "refused");
        g_copyTargetFrame = onCopy && static_cast<char>(result) ? g_frame : 0;
        if (command && (command[0] == 0x34 || command[0] == 0x7D || command[0] == 0x7E) && static_cast<char>(result))
            g_cureOnCopyFrame = onCopy ? g_frame : 0;  // Cure, Cura, Curaga (L323)
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return result;
}

void __fastcall HookItemApply(std::uint8_t* use) {
    // The item step's own call, its sparkle just made; not the queue's second call nor a flush (L324, L325).
    bool step = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == ExeBase() + kItemStepReturn;
    __try {
        // +8 is the user, +0x14 the target's character (0 = whole party).
        int item = *reinterpret_cast<const int*>(use + 4);
        std::uintptr_t user = *reinterpret_cast<const std::uintptr_t*>(use + 8);
        int target = *reinterpret_cast<const int*>(use + 0x14);
        bool party = item == 5 || item == 6 || item == 7 || item == 0x83;
        bool onCopy = g_copyTargetFrame && g_frame - g_copyTargetFrame < kCopyTargetFrames &&
                      user == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
        // A companion's HP item picked for the copy (companion_heal.cpp, TODO 1.58): its target character is Sora's.
        bool companionOnCopy = item && !party && CompanionHealItemForCopy(user);
        onCopy = onCopy || companionOnCopy;
        if (item)
            Log("heal: item %d lands (user %s, target character %d, chosen on the copy %s, copy %s, peer %s)", item,
                user > ExeBase() && user < ExeBase() + 0x3000000 ? WhoIs(user) : "none", target, onCopy ? "yes" : "no",
                CloneAlive() ? "alive" : "absent", g_active ? "here" : "not here");
        if (item) g_copyTargetFrame = 0;
        int hp = item ? ItemHealPercent(item) : 0, mp = item ? ItemMpPercent(item) : 0;
        if (item && g_active && CloneAlive() && (party || onCopy) && (hp > 0 || mp > 0)) {
            AvatarLinkSendHeal(hp, kHealItem, ItemInfo(item, mp, party ? kFxOnYou | kFxOnMe : kFxOnYou));
            if (!party) {
                CompanionHealSentToCopy();
                Log("heal: item %d used on the Sora copy%s: it heals the other player (%d%% HP, %d%% MP), not our Sora; "
                    "its sparkle: %s", item, companionOnCopy ? " by a companion" : "", hp, mp,
                    step ? ItemFxToCopy(item) : "none made (not the item step)");
                *reinterpret_cast<int*>(use + 4) = 0;  // what the game does once the item is applied
                return;
            }
            Log("heal: party item %d also heals the other player (%d%% HP, %d%% MP); a sparkle on the copy: %s", item, hp,
                mp, step && ItemFxStart(g_clone, item) ? "made" : "none");
        } else if (item && step && g_active && CloneAlive() && !party && !onCopy && (target == 1 || target == 0xE) &&
                   ItemEffect(item)) {
            // An item on our Sora (ours or a companion's): its sparkle on our Sora in the other game too (on its copy).
            AvatarLinkSendHeal(0, kHealItem, ItemInfo(item, 0, kFxOnMe));
            Log("heal: item %d on our Sora: its sparkle sent to the other game", item);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_realItemApply(use);
}

// HP change funnel: copy damage forwarding, world sync, the downed rule, heals. Calls through.
// God mode: a hit on a party member (team 1; with enemy god also an enemy, team 2) lands with 1 HP (so the
// reaction plays) and the HP is put back to full. Also used for the other player's forwarded hits and the
// friend's hits on the host's enemies, which don't come through the hook.
bool GodHit(void* actor, int react, int* hp, int damage) {
    auto a = reinterpret_cast<std::uintptr_t>(actor);
    if ((!g_god && !g_enemyGod) || a == 0) return false;
    __try {
        auto stats = *reinterpret_cast<std::int32_t* const*>(a + game::kActorStats);
        std::uint32_t team = *reinterpret_cast<const std::uint32_t*>(a + game::kActorTeam);
        if (!stats || !((team == 1 && g_god) || (team == 2 && g_enemyGod))) return false;
        bool held = g_godSoraHp > 0 && a == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
        if (held && (damage >= 9999 || DownedIsDown())) return false;
        g_realApplyStatDelta(actor, stats[0] > 1 ? -1 : 0, 0, react);
        stats[0] = held && g_godSoraHp < stats[1] ? g_godSoraHp : stats[1];  // channel 0: current, max
        *hp = stats[0];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Test setting (KH2COOP_TEST_ONE_HIT=1; your bench setup 2026-10-18 for the Land of Dragons swarm): any damage to an
// enemy (team 2) takes all its HP, our own hits and the friend's claims alike (PuppetApplyHit).
bool g_testOneHit = false;
std::uint32_t g_oneHits = 0;
int OneHitDamage(std::uintptr_t a, int damage) {
    if (!g_testOneHit || !a || damage <= 0) return damage;
    __try {
        auto stats = *reinterpret_cast<const std::int32_t* const*>(a + game::kActorStats);
        if (!stats || *reinterpret_cast<const std::uint32_t*>(a + game::kActorTeam) != 2 || stats[0] <= damage) return damage;
        if (g_oneHits++ < 20) Log("puppet: TEST one hit: %s %d damage -> %d (all its HP)", WhoIs(a), damage, stats[0]);
        return stats[0];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return damage;
    }
}

// Research trace (KH2COOP_TRACE_STAT2=1, TODO 4.4): the stat change has a twin, exe+0x3D2C50(self, actor, delta,
// channel, flag), slot +0xE8 of YS::BTLOBJ's function table (exe+0x5C6250), with the same body. A hit through it
// would skip HookApplyStatDelta (world sync's claim, god mode). Logs its first calls; changes nothing.
constexpr std::uintptr_t kStatDelta2 = 0x3D2C50;
constexpr std::uint8_t kStatDelta2Bytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56,
                                             0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xDA};
using PFN_StatDelta2 = int(__fastcall*)(void*, void*, int, int, char);
PFN_StatDelta2 g_realStatDelta2 = nullptr;
std::uint32_t g_statDelta2Calls = 0;

int __fastcall HookStatDelta2(void* self, void* actor, int delta, int stat, char flag) {
    if (g_statDelta2Calls++ < 60)
        Log("trace: stat change twin on %s (exe+0x%llX): %+d on channel %d, from exe+0x%llX", WhoIs(reinterpret_cast<std::uintptr_t>(actor)),
            static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(actor) - ExeBase()), delta, stat,
            static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase()));
    if (delta > 0 && (stat == 0 || stat == 32) && CompanionSyncHostOwns(reinterpret_cast<std::uintptr_t>(actor))) {
        if (HealSource() != kHealOther) CompanionSyncForwardGain(reinterpret_cast<std::uintptr_t>(actor), delta, stat, flag);
        __try {  // the host's game applies it to its companion
            auto stats = *reinterpret_cast<const std::uintptr_t*>(reinterpret_cast<std::uintptr_t>(actor) + game::kActorStats);
            return stats ? *reinterpret_cast<const int*>(stats + 12 * stat) : 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }
    return g_realStatDelta2(self, actor, delta, stat, flag);
}

int __fastcall HookApplyStatDelta(void* actor, int delta, int stat, int react) {
    if (g_hostHit) return g_realApplyStatDelta(actor, delta, stat, react);
    auto a = reinterpret_cast<std::uintptr_t>(actor);
    // The other player's spell cast on our copy (motion_mirror.cpp) is only for show: its heals and damage happen
    // in the caster's game (a Cure there reaches us through ForwardCure).
    if (stat == 0 && delta != 0 && MotionMirrorCopySpellRunning()) {
        static int logged = 0;
        if (logged++ < 10) Log("HP change from the Sora copy's spell on %s: %+d dropped (the caster's game makes it)", WhoIs(a), delta);
        __try {
            auto stats = *reinterpret_cast<const std::uintptr_t*>(a + game::kActorStats);
            return stats ? *reinterpret_cast<const int*>(stats) : 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }
    // Our copy of a host's companion: its HP and MP are the host's (companion_sync.cpp). A Cure or item from us goes
    // to the host's game; the game's own gains here are dropped (exe+0x3C0C30's +1s: bench 2026-10-21 13:14 sent them
    // too and got the host's Goofy up at once; 13:20 one got our KO'd copy up for a frame). Not the get-up as it leaves:
    // dropped, HP 0 was saved and our Donald stayed KO'd for 2 minutes after a scene (TODO 1.210).
    if (delta > 0 && (stat == 0 || stat == 32) && CompanionSyncHostOwns(a) && !LeaveGetUp()) {
        if (HealSource() != kHealOther) CompanionSyncForwardGain(a, delta, stat, react);
        __try {
            auto stats = *reinterpret_cast<const std::uintptr_t*>(a + game::kActorStats);
            return stats ? *reinterpret_cast<const int*>(stats + 12 * stat) : 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }
    if (stat == 0 && delta > 0 && a != 0 && a == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead)) {
        int source = HealSource();
        static const char* const kWhat[] = {"an HP gain (orb...)", "a Cure", "an item"};
        if (DownedInterceptHeal(a, delta, source != kHealOther, kWhat[source])) {
            __try {
                return *reinterpret_cast<const int*>(*reinterpret_cast<const std::uintptr_t*>(a + game::kActorStats));
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                return 0;
            }
        }
        static int logged = 0;
        if (logged++ < 40) Log("heal: our Sora +%d from %s", delta, kWhat[source]);
        if (source == kHealCure) ForwardCure(a, delta);
    }
    // Cure cast with the copy as its target heals the copy itself (user test 2026-10-06 22:02:40:
    // GetFriend(1) from exe+0x42FA20 handed it the copy, "Sora copy +44"; the effect shows on its
    // Keyblade). A Cure or item heal on the copy is meant for the other player: sent to them.
    // HP orbs the copy picks up stay here (each player collects their own).
    // The copy's HP block is our own Sora's (exe+0x2A23598): a heal sent to the other player doesn't heal us too
    // (TODO 1.58: a companion's Cure on the copy healed the host as well).
    if (stat == 0 && delta > 0 && a != 0 && a == g_clone && g_active && ForwardCopyHeal(a, delta, react)) {
        __try {
            auto stats = *reinterpret_cast<const std::uintptr_t*>(a + game::kActorStats);
            return stats ? *reinterpret_cast<const int*>(stats) : 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }
    if (g_forwardHits && stat == 0 && delta < 0 && a != 0 && a == g_clone) {
        int hp = -1;
        __try {
            auto stats = *reinterpret_cast<const std::uintptr_t*>(a + game::kActorStats);
            hp = stats ? *reinterpret_cast<const int*>(stats) : -1;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        // Friend side with the host's world live: our enemies are mirrors of the host's, and the
        // host's own game already applies their hits to the host (bench 2026-10-06 18:27: forwarding
        // these too hit the host twice for every attack).
        bool forward = g_active && !WorldSyncHostPresent();
        // Axel's floor takes 1 HP at a time and never the last one; one tick too many came of our late word on their HP.
        PeerPose peer;
        const bool leavesOne = WorldCensusScriptActor() && AvatarLinkPeerNow(peer) && peer.hp + delta > 0;
        if (forward && !g_inCopyHit) AvatarLinkSendHit(-delta, react, leavesOne ? static_cast<int>(kHitInfoLeavesOne) : 0, nullptr);
        Log("HP change on the Sora copy blocked: %+d (our HP stays %d)%s", delta, hp,
            g_inCopyHit ? ", its raw hit already sent"
            : forward   ? ", forwarded to its owner"
            : g_active  ? ", not forwarded (the host's game owns its hits)"
                        : ", no peer to forward to");
        return hp;  // as if the change applied with no effect
    }
    if (stat == 0 && delta < 0 && !g_ownMoveHit && WorldSyncBlocksDamage(a, -delta, react)) {
        __try {
            auto stats = *reinterpret_cast<const std::uintptr_t*>(a + game::kActorStats);
            return stats ? *reinterpret_cast<const int*>(stats) : 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }
    // A boss part's HP (channels 1 to 31 of an enemy's sheet, TODO 1.277): the host's too, by the same rules.
    if (stat > 0 && stat < 32 && delta < 0 && WorldSyncBlocksDamage(a, -delta, react, stat)) {
        __try {
            auto stats = *reinterpret_cast<const std::uintptr_t*>(a + game::kActorStats);
            return stats ? *reinterpret_cast<const int*>(stats + 12 * stat) : 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }
    if (stat == 0 && delta < 0 && MickeyStandIn(a)) {  // our Mickey only stands in for the other player's
        // Host: our enemies hit him for the friend's Mickey, so the hit goes to the friend like one on the copy (TODO
        // 1.116, F321). Friend: the host's game owns the hits, as for the copy.
        if (g_forwardHits && g_active && a == MickeyOurStandIn() && !WorldSyncHostPresent() && !g_inCopyHit) {
            AvatarLinkSendHit(-delta, react, static_cast<int>(kHitInfoOnMickey), nullptr);
            static int logged = 0;
            if (logged++ < 40) Log("HP change on our stand-in Mickey blocked: %+d, forwarded to the friend's Mickey", delta);
        }
        __try {
            auto stats = *reinterpret_cast<const std::uintptr_t*>(a + game::kActorStats);
            return stats ? *reinterpret_cast<const int*>(stats) : 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }
    if (stat == 0 && delta < 0) delta = -OneHitDamage(a, -delta);
    if (stat == 0 && delta < 0) {
        int hp = 0;
        if (GodHit(actor, react, &hp, -delta)) return hp;
    }
    if (stat == 0 && delta < 0) {
        int hp = 0;
        if (DownedInterceptDamage(a, delta, react, &hp)) return hp;
    }
    int result = g_realApplyStatDelta(actor, delta, stat, react);
    if (stat == 0 && delta != 0 && g_statLogs < 300) {
        ++g_statLogs;
        __try {
            auto stats = *reinterpret_cast<const std::uintptr_t*>(a + game::kActorStats);
            int hp = stats ? *reinterpret_cast<const int*>(stats) : -1;
            Log("HP change: %s (exe+0x%llX, team %u) %+d -> %d (react %d, from exe+0x%llX)", WhoIs(a),
                static_cast<unsigned long long>(a - ExeBase()), *reinterpret_cast<const std::uint32_t*>(a + game::kActorTeam),
                delta, hp, react,
                static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase()));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return result;
}

// TODO 1.400: the friend's game drops its own enemies' hits on our Sora (the host's count): they give no Drive and no
// MP Rage either.
int __fastcall HookPlayerDamage(void* actor, int delta, int stat, int react) {
    if (!g_hostHit && !g_ownMoveHit && stat == 0 && delta < 0 &&
        WorldSyncDropsOurHits(reinterpret_cast<std::uintptr_t>(actor)))
        return HookApplyStatDelta(actor, delta, stat, react);
    return g_realPlayerDamage(actor, delta, stat, react);
}

std::uintptr_t HandleToPtr(std::uint32_t handle) {
    return reinterpret_cast<std::uintptr_t(__fastcall*)(std::uint32_t)>(ExeBase() + game::kDecodeHandle)(handle);
}

// Reaction replay (TODO 1.79): a hit the host's game landed on the copy changed only our HP, so our Sora never
// flinched. Now the host also sends the hit's shape (HitShape). The hit waits the playback delay (our copy of the
// host's enemy reaches it then on our screen), then its damage and the game's own reaction, played with a hit record
// built from the shape, come together; unless our own game hit our Sora just before (it played a reaction itself).
// Our own game's reaction to a hit right after a replayed one is the same attack seen late: not played. It is
// stopped by marking that hit's reaction done (hit +0x18 bit 0, which exe+0x3D2FE0 checks first) once its apply ran:
// a local hit reaches exe+0x3D2FE0 without the player class's +0xC8 entry (bench, hooking that never fired).
// Since TODO 1.495 an own hit that the host's game decides plays none at all (`waits` in HookApplyHit): the rules on time
// below are for the rest (no HP, a pull, our own game's enemies).
// The knockback values come from the attack object, which only the host's game has: the two functions that read
// it answer with the host's values while we play the reaction.
using PFN_HitSpeed = float(__fastcall*)(void* hit);
using PFN_HitPush = void(__fastcall*)(void* hit, float* a, float* b);
PFN_HitSpeed g_realHitSpeed = nullptr;
PFN_HitPush g_realHitPush = nullptr;
const HitShape* g_replayShape = nullptr;  // while we play a forwarded hit's reaction
const void* g_replayHit = nullptr;
// shortcut: "the same attack" is guessed by time (300 ms, set once on the bench). The window counts to the replay's
// arrival, so network delay eats it: under lag the same attack plays twice (or a second attack is dropped). Real
// state: the hit's attacker (hit +0x10 -> WorldSyncBoundTo = the host's number), sent with the forwarded hit and
// compared. TODO 8.11; lag-sensitive, and 6.3 closed without a bench of it.
constexpr std::uint64_t kOwnHitBeforeMs = 300;  // our own hit up to this long before a replay: it played one
constexpr std::uint64_t kOwnHitAfterMs = 300;   // our own game's reaction up to this long after a replay: not played
// Our own game's hits on our Sora whose reaction played: each stands for one of the host's of its kind (TODO 1.459).
// One time for all of them kept a quick combo's later hits from playing at all: an own hit that was itself not played
// (right after a replay) still held back the host's next one.
struct OwnPlayed {
    std::uint64_t ms;  // 0 = free, or used up by a host's hit
    std::uint8_t kind;  // hit +0x27
};
OwnPlayed g_ownPlayed[8] = {};
constexpr std::uint8_t kHitFlinch = 3;  // 4 throws Sora
std::uint64_t g_lastReplayMs = 0;  // our last replayed reaction
// Once More (TODO 1.77): the game asks "in a hit reaction?" before the hit's own reaction starts. A forwarded hit is
// applied ~100 ms after it arrives, when our own game has usually hit our Sora with the same attack and started that
// reaction, so every hit looked like the middle of a combo (pair bench 2026-10-17: ~35 saves at HP 1 in 18 s). Our
// own game's hits on our Sora note the state just before them; a forwarded hit takes the oldest note of an own hit up
// to kOwnHitBeforeMs before it arrived (the same attack), else the state now (our game didn't see that hit).
struct OwnHitNote {
    std::uint64_t ms;
    bool inReaction;
};
OwnHitNote g_ownHitNotes[8];
int g_ownHitNoteCount = 0;
std::uint32_t g_onceMoreRefused = 0;
using PFN_PlayerReaction = void(__fastcall*)(void* cls, std::uintptr_t actor, void* hit);
std::uint32_t g_ownReactionsBlocked = 0;
struct PendingReaction {
    std::uint64_t arrivedMs;
    int damage;
    std::uint32_t info;
    HitShape shape;
    std::uint32_t mark;  // the hit's mark from the host (ReactionSyncOurUseWaits, TODO 1.395)
    bool answer;         // our own game's: an NPC's answer to our RC, played once its hold lets go (TODO 1.445)
};
constexpr int kMaxReactions = 8;
PendingReaction g_reactions[kMaxReactions];
int g_reactionCount = 0;
std::uint32_t g_reactionsPlayed = 0, g_reactionsOwn = 0, g_reactionsSkipped = 0;

void NoteOwnPlayed(std::uint64_t ms, std::uint8_t kind) {
    *std::min_element(std::begin(g_ownPlayed), std::end(g_ownPlayed),  // a free place, else the oldest
                      [](const OwnPlayed& a, const OwnPlayed& b) { return a.ms < b.ms; }) = {ms, kind};
}

// The oldest own hit that can be the same attack as a host's hit due at `due`, used up; 0 = our game played none. An
// own flinch never stands for a throw; an own throw also covers a flinch, not used up: played over it, it'd cut it.
std::uint64_t TakeOwnPlayed(std::uint64_t due, std::uint8_t kind) {
    OwnPlayed* best = nullptr;
    std::uint64_t covered = 0;
    for (OwnPlayed& own : g_ownPlayed) {
        if (!own.ms || own.ms + kOwnHitBeforeMs < due) continue;
        if (own.kind == kind) {
            if (!best || own.ms < best->ms) best = &own;
        } else if (kind == kHitFlinch) {
            covered = own.ms;
        }
    }
    if (!best) return covered;
    const std::uint64_t ms = best->ms;
    best->ms = 0;
    return ms;
}

float __fastcall HookHitSpeed(void* hit) {
    if (g_replayShape && hit == g_replayHit) return g_replayShape->speed;
    return g_realHitSpeed(hit);
}

void __fastcall HookHitPush(void* hit, float* a, float* b) {
    if (g_replayShape && hit == g_replayHit) {
        *a = g_replayShape->push[0];
        *b = g_replayShape->push[1];
        return;
    }
    g_realHitPush(hit, a, b);
}

// The shape of a hit that landed in our game (host, on the copy): read with the game's own functions.
void ReadHitShape(std::uintptr_t h, HitShape& out) {
    std::memcpy(out.dir, reinterpret_cast<const void*>(h), sizeof(out.dir));
    out.b24 = *reinterpret_cast<const std::uint8_t*>(h + 0x24);
    if (*reinterpret_cast<const std::uint8_t*>(h + 0x27) == 5) return;  // reads another object's handle; heals only
    auto speed = g_realHitSpeed ? g_realHitSpeed : reinterpret_cast<PFN_HitSpeed>(ExeBase() + kHitSpeed);
    auto push = g_realHitPush ? g_realHitPush : reinterpret_cast<PFN_HitPush>(ExeBase() + kHitPush);
    out.speed = speed(reinterpret_cast<void*>(h));
    push(reinterpret_cast<void*>(h), &out.push[0], &out.push[1]);
}

void QueueReaction(int damage, std::uint32_t info, const HitShape& shape, std::uint32_t mark, bool answer = false) {
    if (!(info & kHitInfoValid) || g_reactionCount >= kMaxReactions) return;
    g_reactions[g_reactionCount++] = PendingReaction {GetTickCount64(), damage, info, shape, mark, answer};
}

// The victim's states applied to a hit's reaction (hit+0x26, looked up by its kind hit+0x27), as the game's OnHit
// does (exe+0x3D60C0's first step).
void RemapHitStatus(std::uint8_t* hit, std::uintptr_t victim) {
    std::uint32_t status = (*reinterpret_cast<const std::uint32_t*>(victim + 0xD10) |
                            *reinterpret_cast<const std::uint32_t*>(victim + 0xD14)) &
                           ~*reinterpret_cast<const std::uint32_t*>(victim + 0xD18);
    reinterpret_cast<void(__fastcall*)(std::uint32_t, void*, std::uintptr_t)>(ExeBase() + kStatusRemap)(status, hit, victim);
}

// A hit record (0x40 bytes) for a hit that landed in the other game, from what that game sent, with the victim's
// states applied to its reaction as the game's OnHit does (exe+0x3D60C0's first step).
void BuildHit(std::uint8_t* hit, std::uintptr_t victim, int damage, std::uint32_t info, const HitShape& shape, bool remap = true) {
    std::memset(hit, 0, 0x40);
    std::memcpy(hit, shape.dir, sizeof(shape.dir));
    *reinterpret_cast<std::uint32_t*>(hit + 0x14) =
        reinterpret_cast<std::uint32_t(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kEncodeHandle)(victim);
    hit[0x24] = shape.b24;
    hit[0x25] = static_cast<std::uint8_t>(info & 0xFF);
    hit[0x26] = static_cast<std::uint8_t>((info >> 8) & 0xFF);
    hit[0x27] = static_cast<std::uint8_t>((info >> 16) & 0xFF);
    *reinterpret_cast<std::int32_t*>(hit + 0x28) = damage;
    if (!remap) return;  // an enemy's handler applies its states itself, after the damage (L347)
    RemapHitStatus(hit, victim);
    // A pull (L2322) keeps the attack itself at its victim's +0xCF8 and calls it each frame; ours is a stand-in, or none
    // (L2500). Its reaction is marked done, as the scripts' trap_damage_exec_reaction does: they still hear the hit.
    if (hit[0x26] == game::kReactionPull) *reinterpret_cast<std::uint32_t*>(hit + 0x18) |= 1;
}

// Plays a forwarded hit's reaction on our Sora: the steps the game's OnHit (exe+0x3D60C0) runs after the damage.
void PlayReaction(std::uintptr_t sora, const PendingReaction& r) {
    alignas(16) std::uint8_t hit[0x40];
    BuildHit(hit, sora, r.damage, r.info, r.shape);
    int cls = reinterpret_cast<int(__fastcall*)(std::uint8_t)>(ExeBase() + kReactionClass)(hit[0x26]);
    if (cls == 3 || cls == 4 || r.damage > 0)
        reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(ExeBase() + kHudHurt[cls == 3 ? 0 : cls == 4 ? 1 : 2])(sora);
    int before = *reinterpret_cast<const std::int32_t*>(sora + 0x180);
    g_replayShape = &r.shape;
    g_replayHit = hit;
    reinterpret_cast<PFN_PlayerReaction>(ExeBase() + kPlayerReaction)(nullptr, sora, hit);
    g_replayShape = nullptr;
    g_replayHit = nullptr;
    g_lastReplayMs = GetTickCount64();
    ++g_reactionsPlayed;
    Log("hit reaction: the host's hit (-%d, reaction %u, kind %u) played on our %s: motion %d -> %d", r.damage,
        hit[0x26], hit[0x27], (r.info & kHitInfoOnMickey) ? "Mickey" : "Sora", before,
        *reinterpret_cast<const std::int32_t*>(sora + 0x180));
}

// Bench only (KH2COOP_TEST_REPLAY_ALWAYS=1): the replay runs even when our own game played the hit's reaction, to
// exercise it where a forwarded hit with no local one can't be set up (Mickey, bench `mickey_hit`).
bool ReplayAlways() {
    static const bool on = EnvInt("KH2COOP_TEST_REPLAY_ALWAYS", 0) == 1;
    return on;
}

void ReactionFrame() {
    if (!g_reactionCount) return;
    int kept = 0;
    const bool always = ReplayAlways();
    for (int i = 0; i < g_reactionCount; ++i) {
        PendingReaction& r = g_reactions[i];
        if (r.answer && GrabSyncOurSoraHeld() && GetTickCount64() - r.arrivedMs < 1000) {
            g_reactions[kept++] = r;
            continue;
        }
        if (!always && !r.answer && ReactionSyncOurUseWaits(r.mark)) {
            ++g_reactionsSkipped;
            Log("hit reaction: the host's hit (-%d) not played: our RC press came before it reached us", r.damage);
            continue;
        }
        const std::uint64_t ownMs = !always && !r.answer ? TakeOwnPlayed(r.arrivedMs, static_cast<std::uint8_t>(r.info >> 16)) : 0;
        if (ownMs) {
            ++g_reactionsOwn;  // our own game hit our Sora around then and played its reaction
            Log("hit reaction: the host's hit (-%d) not played: our own game hit our Sora too (%lld ms from its due time)",
                r.damage, static_cast<long long>(ownMs) - static_cast<long long>(r.arrivedMs));
            continue;
        }
        __try {
            std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
            std::uintptr_t stats = sora ? *reinterpret_cast<const std::uintptr_t*>(sora + game::kActorStats) : 0;
            // The list head is our Mickey while he is out (TODO 1.116): his hit's reaction is his alone, and our
            // Sora's downed state isn't his.
            bool mickey = MickeyRescueSora() != 0;
            if (!stats || *reinterpret_cast<const int*>(stats) <= 0 || ((r.info & kHitInfoOnMickey) != 0) != mickey ||
                (DownedIsDown() && !mickey)) {
                ++g_reactionsSkipped;
                continue;
            }
            PlayReaction(sora, r);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_replayShape = nullptr;
            g_replayHit = nullptr;
            Log("hit reaction: exception playing the host's hit");
        }
    }
    g_reactionCount = kept;
}

// Hit comparison (TODO 1.79, "the friend's game decides the hits its Sora takes"): every hit the game applies to our
// own Sora or to the copy is logged with its attacker, so the host's hits on the copy and the friend's own hits on its
// Sora can be matched (tools/hit_compare.py). On unless KH2COOP_HIT_COMPARE=0.
bool g_hitCompare = true;
std::uint64_t g_motionCheckFrame = 0;  // log our Sora's motion at this frame (a local hit's reaction)
int g_motionAtHit = -1;

void LogHitCompare(std::uintptr_t v, std::uintptr_t h) {
    if (!g_hitCompare) return;
    __try {
        std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
        bool own = v == sora;
        if (!own && !(v && v == g_clone)) return;
        std::uintptr_t attacker = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x10));
        std::uintptr_t row = attacker ? *reinterpret_cast<const std::uintptr_t*>(attacker + 0x918) : 0;
        const char* model = row > ExeBase() && row < ExeBase() + 0x3000000 ? reinterpret_cast<const char*>(row + 8) : "?";
        int motion = *reinterpret_cast<const std::int32_t*>(v + 0x180);
        Log("hit compare: on %s: %d raw, stat %u, kind %u, reaction %u, by %.32s (exe+0x%llX), motion %d", own ? "our Sora" : "the copy",
            *reinterpret_cast<const std::int32_t*>(h + 0x28), *reinterpret_cast<const std::uint8_t*>(h + 0x25),
            *reinterpret_cast<const std::uint8_t*>(h + 0x27), *reinterpret_cast<const std::uint8_t*>(h + 0x26), model,
            static_cast<unsigned long long>(attacker ? attacker - ExeBase() : 0), motion);
        if (own) {
            g_motionCheckFrame = g_frame + 8;
            g_motionAtHit = motion;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// TODO 1.201: a hit on an object with no stat block (Mickey's House's furniture) changes no HP, so no claim carries it.
// Logged in both games (the first 400): which of the friend's hits the copy's replayed attack lands in the host's game.
std::uint32_t g_noHpHitLogs = 0;

void LogNoHpHit(std::uintptr_t v, std::uintptr_t h) {
    if (!v || g_noHpHitLogs >= 400) return;
    __try {
        if (*reinterpret_cast<const std::uintptr_t*>(v + game::kActorStats)) return;
        std::uintptr_t attacker = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x10));
        std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
        std::uint16_t inst = 0;
        std::uint16_t net = AvatarLinkIsHost() ? WorldSyncNetIdOf(v, &inst) : WorldSyncBoundTo(v, &inst);
        ++g_noHpHitLogs;
        Log("no-HP hit: on our %s (host#%u), by %s, reaction %u, kind %u, flags %X, its motion %d", ModelOf(v), net,
            attacker == sora ? "our Sora" : attacker && attacker == g_clone ? "the copy" : attacker ? ModelOf(attacker) : "?",
            *reinterpret_cast<const std::uint8_t*>(h + 0x26), *reinterpret_cast<const std::uint8_t*>(h + 0x27),
            *reinterpret_cast<const std::uint32_t*>(h + 0x18), *reinterpret_cast<const std::int32_t*>(v + 0x180));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Friend: this hit is our player's: our Sora's, or its own ride's, which the host's game never makes (the ship fight's
// bike fires the shots, TODO 1.50; a skateboard's tricks, TODO 1.578). `ride` = the bike's. Call it inside a __try.
bool OurOwnHit(std::uintptr_t h, bool* ride = nullptr) {
    const std::uintptr_t who = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x10));
    const bool own = WorldSyncOwnRide(who);
    if (ride) *ride = own;
    return own || WorldSyncOurBoard(who) || who == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
}

// Friend (TODO 1.201): our Sora's hit on an object with no stat block goes to the host as a hit claim, with the
// hit's shape (world_sync.cpp: only for one of ours bound to the host's). Also with no copy of the host here: the Toy
// Factory's shooting minigame has none, and no hit of the friend's scored there (TODO 1.331).
void ClaimNoHpHit(std::uintptr_t v, std::uintptr_t h) {
    if (!v || AvatarLinkIsHost()) return;
    __try {
        if (*reinterpret_cast<const std::uintptr_t*>(v + game::kActorStats) || (*reinterpret_cast<const std::uint32_t*>(h + 0x18) & 2)) return;
        if (!OurOwnHit(h)) return;
        // While the host's script of this very object holds our Sora, the host's game lands the copy's swing itself
        // (motion_mirror.cpp HookCanHit, TODO 1.225): a claim would count the hit twice.
        std::uint16_t inst = 0;
        if (std::uint16_t net = WorldSyncBoundTo(v, &inst); net && GrabSyncOurSoraHeldBy(net, inst)) return;
        std::uintptr_t attack = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x20));
        if (!attack || static_cast<std::uint8_t>(*reinterpret_cast<const std::uint8_t*>(attack + 4) - 5) < 2) return;  // a heal
        HitShape shape {};
        ReadHitShape(h, shape);
        std::uint32_t info = kHitInfoValid | *reinterpret_cast<const std::uint8_t*>(h + 0x25) |
                             (static_cast<std::uint32_t>(*reinterpret_cast<const std::uint8_t*>(h + 0x26)) << 8) |
                             (static_cast<std::uint32_t>(*reinterpret_cast<const std::uint8_t*>(h + 0x27)) << 16);
        WorldSyncClaimHit(v, *reinterpret_cast<const std::int32_t*>(h + 0x28), info, shape, reinterpret_cast<const std::uint8_t*>(attack));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// The class hit entries that add the attack's revenge value (attack data +0x2A, a byte) to the actor's (+0xD48, a
// float) before the common handler: two functions and four jumps to the second (L2052, L2056). Only for these classes:
// a player's +0xD48 is its hook thread.
constexpr std::uintptr_t kRevengeEntries[] = {0x3DB730, 0x3DBB90, 0x3F8CE0, 0x419930, 0x419D70, 0x41AA90};
constexpr std::uintptr_t kActorRevenge = 0xD48, kAttackRevenge = 0x2A;

bool AddsRevenge(std::uintptr_t hitEntry) {
    for (std::uintptr_t entry : kRevengeEntries)
        if (hitEntry == ExeBase() + entry) return true;
    return false;
}

// Our own REVENGE_MULT for our own Sora's hit in our own game (your word 2026-11-24, Q18: also the host's, an option
// to tinker with). The game added the attack's value at x1 in the class entry; nothing reads it before the scripts
// are told, which is after this apply (exe+0x3E86B0 between them never does, Ghidra): the difference goes in here.
// A friend's hit sent whole is scaled where the host plays it (PuppetPlayHit), not here.
// shortcut: a hit the handler drops before its apply keeps the game's x1, hook the class entries if that ever shows.
void ScaleOwnRevenge(std::uintptr_t v, std::uintptr_t h) {
    float mult = WorldSyncRevengeMult();
    if (mult == 1.0f || !v) return;
    __try {
        if (!(*reinterpret_cast<const std::uint32_t*>(h + 0x18) & 2) || !*reinterpret_cast<const std::uintptr_t*>(v + game::kActorStats)) return;
        if (HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x10)) != *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead))
            return;
        std::uintptr_t cls = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(v));
        std::uintptr_t attack = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x20));
        if (!cls || !attack || !AddsRevenge(*reinterpret_cast<const std::uintptr_t*>(*reinterpret_cast<const std::uintptr_t*>(cls) + 0xC0)))
            return;
        float game = static_cast<float>(*reinterpret_cast<const std::uint8_t*>(attack + kAttackRevenge));
        float* value = reinterpret_cast<float*>(v + kActorRevenge);
        float before = *value - game;
        float now = before + game * mult;
        *value = now > 0.0f ? now : 0.0f;
        static std::uint32_t logs = 0;
        if (logs++ < 60)
            Log("revenge: our Sora's hit on %s (attack id %u): %.2f -> %.2f (x%.2f; the game's add %.2f)", ModelOf(v),
                *reinterpret_cast<const std::uint16_t*>(attack + 2), before, *value, mult, game);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Friend (TODO 1.277, docs/HIT_TELL_PLAN.md step 2): our Sora's hit on a host enemy with HP goes to the host whole,
// with the raw damage (the host's game trims it by its own rules; one our game trims to 0 goes too, F322), and its HP
// change then sends no claim. HP claims as before: a summon's or a Limit partner's hit (the host has nobody to stand in
// as their attacker), a Limit's own attack (its attack object's effects handle, F156) and hit kind 5 (it reads the
// attack object, of which the host has only a stand-in).
bool ClaimEnemyHit(std::uintptr_t v, std::uintptr_t h) {
    if (!v || AvatarLinkIsHost()) return false;
    __try {
        if (!*reinterpret_cast<const std::uintptr_t*>(v + game::kActorStats) || (*reinterpret_cast<const std::uint32_t*>(h + 0x18) & 2)) return false;
        bool ride = false;
        if (!OurOwnHit(h, &ride) || (!g_active && !ride)) return false;  // no copy where the bike rides (TODO 1.50)
        std::uintptr_t attack = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x20));
        if (!attack || static_cast<std::uint8_t>(*reinterpret_cast<const std::uint8_t*>(attack + 4) - 5) < 2) return false;  // a heal
        if ((*reinterpret_cast<const std::uint8_t*>(attack + 0x12) & 2) || *reinterpret_cast<const std::uint8_t*>(h + 0x27) == 5)
            return false;
        HitShape shape {};
        ReadHitShape(h, shape);
        std::uint32_t info = kHitInfoValid | *reinterpret_cast<const std::uint8_t*>(h + 0x25) |
                             (static_cast<std::uint32_t>(*reinterpret_cast<const std::uint8_t*>(h + 0x26)) << 8) |
                             (static_cast<std::uint32_t>(*reinterpret_cast<const std::uint8_t*>(h + 0x27)) << 16);
        return WorldSyncClaimHit(v, *reinterpret_cast<const std::int32_t*>(h + 0x28), info, shape, reinterpret_cast<const std::uint8_t*>(attack));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// TODO 1.257 case B (your pick 'damage, no reaction'): our Sora's hit on an enemy whose script holds the friend's
// copy keeps its damage but plays no reaction. After its HP apply the hit's 'reaction done' bit is set (+0x18 bit 0:
// the flinch exe+0x3D2FE0 skips it, row 530; Data Luxord's class reaction is that flinch, L1608), and its script's
// trap_damage_is_reaction for it answers 0 (world_census.cpp asks PuppetQuietHitReaction after the call; the state
// reaction may rewrite +0x26 first, L1607). The hit record is rebuilt per victim (+0x18 is 2 right after the apply).
// Alone nobody can hit a boss that holds you: the reaction cut Data Luxord's penalty on the copy (bench 2026-11-20) and
// Axel's Clear Light before its slam, whose flash ends his fire (TODO 1.413: a hold with no hook counts too).
// TODO 1.397 (your picks 2026-12-09): the friend's hit PuppetPlayHit plays on an enemy holding our Sora is cut the same
// way: its record while it plays (world_sync.cpp PlayEnemyHit asks), compared only.
std::uintptr_t g_quietHit = 0, g_quietPlayed = 0;
std::uint64_t g_quietHitFrame = 0;
std::uint32_t g_quietHits = 0, g_quietAnswers = 0;
void QuietHeldCopyHit(std::uintptr_t v, std::uintptr_t h) {
    __try {
        const bool played = h == g_quietPlayed;
        if (!played) {
            std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
            if (!sora || HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x10)) != sora) return;
            // Held with no hook counts too (Axel's Overtaker and Clear Light never hook the copy, TODO 1.413).
            if ((GrabSyncHolding(v) != 2 && !GrabSyncCopyHeldBy(v)) || ReactionSyncBothJump(v)) return;
        }
        *reinterpret_cast<std::uint32_t*>(h + 0x18) |= 1;
        g_quietHit = h;
        g_quietHitFrame = g_frame;
        if (g_quietHits++ < 40)
            Log("held copy hit: %s on our %s while it holds %s: its damage %d kept, no reaction (no flinch, its script's "
                "is_reaction 0)", played ? "the friend's hit" : "our Sora's hit", ModelOf(v),
                played ? "our Sora" : "the copy", *reinterpret_cast<const std::int32_t*>(h + 0x28));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// A hit the host sends when it lands on the friend's Sora: not applied yet, takes HP (stat 0), no heal (attack kind 5-6).
// The friend's game asks it of its own copy of that hit (TODO 1.495).
bool HitIsSent(std::uintptr_t h) {
    const std::uintptr_t attack = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x20));
    return !(*reinterpret_cast<const std::uint32_t*>(h + 0x18) & 2) && *reinterpret_cast<const std::uint8_t*>(h + 0x25) == 0 &&
           *reinterpret_cast<const std::int32_t*>(h + 0x28) > 0 && attack &&
           static_cast<std::uint8_t>(*reinterpret_cast<const std::uint8_t*>(attack + 4) - 5) >= 2;
}

// TODO 1.75-1.77: the game's hit apply on the copy in our game (host). The copy has its own stat sheet from the
// friend's record (copy_sheet.cpp, TODO 3.16), but the game's survive rules also read states that live only in the
// friend's game (its Limit, invincibility after a hit, its reaction). The raw damage and the hit's details go to the
// friend instead, whose game runs the same rules on its own Sora (OurHitRules). The game's own apply still runs: its
// HP change on the copy is blocked.
void __fastcall HookApplyHit(void* victim, void* hit) {
    auto v = reinterpret_cast<std::uintptr_t>(victim), h = reinterpret_cast<std::uintptr_t>(hit);
    // TODO 1.394: a both-RC boss's plain strike hit flinches; first, so its log, its forward and the game read it.
    if (const std::uint8_t flinch = GrabSyncStrikeFlinch(v, h)) {
        static_cast<std::uint8_t*>(hit)[0x26] = static_cast<std::uint8_t*>(hit)[0x27] = flinch;
        RemapHitStatus(static_cast<std::uint8_t*>(hit), v);
    }
    LogHitCompare(v, h);
    ReactionSyncNoteHit(v, h);  // Data Zexion's book: its menu goes to the player it hit (TODO 1.382)
    LogNoHpHit(v, h);
    ClaimNoHpHit(v, h);
    bool own = v && v == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
    // TODO 1.168: while the host's script holds our Sora (an RC, a grab) the host's game decides its hits (1.79): our
    // game's hit by a host enemy would cut the held motion here only (Thresholder's RC, two PCs 2026-11-01 18:51:28).
    // TODO 1.318: our own Xemnas's hits in his shared desperation move are ours: the host's game never lands them on
    // the copy (F986), so they count here (g_ownMoveHit) and aren't held for the host's game.
    // TODO 1.495: our own game's hit by an enemy the host runs costs no HP, so it plays no stagger either: the host's hit
    // brings both, or neither. Not a pull: it needs the attack itself, which the host's hit can't bring.
    bool held = false, moveHit = false, answer = false, waits = false;
    if (own && !AvatarLinkIsHost()) {
        __try {
            std::uint16_t inst = 0;
            std::uintptr_t attacker = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x10));
            moveHit = SharedMoveOwnBrain(attacker);
            held = !moveHit && GrabSyncOurSoraHeld() && attacker && WorldSyncBoundTo(attacker, &inst) != 0;
            // The host sends only hits that take HP, and an NPC's answer to our RC takes none: ours plays (TODO 1.445).
            answer = ReactionSyncAnswersUs(attacker);
            waits = !held && !moveHit && !answer && attacker && WorldSyncBoundTo(attacker, &inst) != 0 &&
                    !ReactionSyncOwnBrain(attacker) && WorldSyncDropsOurHits(v) && HitIsSent(h) &&
                    *reinterpret_cast<const std::uint8_t*>(h + 0x26) != game::kReactionPull;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    // Our RC press came first (F871): this hit's reaction isn't played below, so it isn't one our game played, and the
    // host's hit after our press still plays its reaction (TODO 1.395).
    const bool pressed = own && !AvatarLinkIsHost() && !answer && ReactionSyncOurUseWaits();
    // Read before the apply: the hit that downs our Sora still throws it (TODO 1.263).
    const bool downed = own && DownedBlocksMotion(v);
    const std::uint64_t hitMs = GetTickCount64();
    // An own hit with no reaction (+0x26 is 0 after our states: Sephiroth's strike out of its RC, F1263) played none,
    // so the host's hit it meets still plays its own (TODO 1.394, your pick 2026-12-11). Nor did a touch the
    // game refuses (the same attack again, or another enemy's right after a hit, exe+0x3CF600): it records it with +0x18
    // bits 0 and 1 set, no reaction and no HP (exe+0x3D23C0; TODO 1.495).
    const bool reacts = own && h && *reinterpret_cast<const std::uint8_t*>(h + 0x26) != 0 &&
                        !(*reinterpret_cast<const std::uint32_t*>(h + 0x18) & 3);
    // Right after a replayed one it isn't played either (below), so the host's next hit still is (TODO 1.459).
    const std::uint64_t since = hitMs - g_lastReplayMs;
    const bool afterReplay = own && !AvatarLinkIsHost() && g_lastReplayMs && since < kOwnHitAfterMs;
    // One that takes no HP stands for none: the host sends only hits that do.
    if (own && !held && !waits && !pressed && !downed && !afterReplay && reacts && *reinterpret_cast<const std::int32_t*>(h + 0x28) > 0)
        NoteOwnPlayed(hitMs, *reinterpret_cast<const std::uint8_t*>(h + 0x27));
    if (own && !held && !waits && !AvatarLinkIsHost()) {
        __try {
            if (g_ownHitNoteCount == 8) {  // full: the oldest goes
                std::memmove(g_ownHitNotes, g_ownHitNotes + 1, 7 * sizeof(OwnHitNote));
                --g_ownHitNoteCount;
            }
            g_ownHitNotes[g_ownHitNoteCount++] = {
                hitMs, reinterpret_cast<bool(__fastcall*)(std::uintptr_t)>(ExeBase() + kInReaction)(v)};
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    bool send = false;
    int raw = 0;
    std::uint32_t info = 0;
    HitShape shape {};
    bool standIn = v && v == MickeyOurStandIn();  // the friend's Mickey in our game: its hits are theirs too (1.116)
    if (g_forwardHits && g_active && v && (v == g_clone || standIn) && !WorldSyncHostPresent()) {
        __try {
            std::uintptr_t attack = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x20));
            send = HitIsSent(h);
            if (send) {
                raw = *reinterpret_cast<const std::int32_t*>(h + 0x28);
                info = kHitInfoValid | *reinterpret_cast<const std::uint8_t*>(h + 0x25) |
                       (static_cast<std::uint32_t>(*reinterpret_cast<const std::uint8_t*>(h + 0x26)) << 8) |
                       (static_cast<std::uint32_t>(*reinterpret_cast<const std::uint8_t*>(h + 0x27)) << 16);
                if (*reinterpret_cast<const std::uint8_t*>(attack + 0x12) & 0x20) info |= kHitInfoNoSurvive;
                std::uintptr_t attacker = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x10));
                if (attacker && (*reinterpret_cast<const std::uint32_t*>(attacker + 0x6C8) & 0x80)) info |= kHitInfoAttackerFlag;
                if (standIn) info |= kHitInfoOnMickey;
                ReadHitShape(h, shape);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            send = false;
        }
    }
    if (send) AvatarLinkSendHit(raw, 0, static_cast<int>(info), &shape);
    // The friend's game: our Sora's hit that would take a host-run enemy to its minimum HP (TODO 1.97b; two-PC run
    // 2026-10-24, VERIFIED_OFFSETS F322: no friend hit counted on Shan-Yu at 1 HP). The game's rule (exe+0x3D3BA0) cuts
    // such a hit to leave the enemy at min + 1 unless the attack can finish (attack +0x12 bit 5) or the enemy's bits
    // allow it; a hit cut to 0 never reaches the HP change our claim is taken from. Logged, to see which it was.
    std::uint16_t boundNet = 0;
    int hpBefore = 0, hpMin = 0, finishRaw = 0;
    std::uint32_t finishBits = 0;
    bool canFinish = false;
    if (!AvatarLinkIsHost() && v && h && g_finishLogs < 300) {
        __try {
            std::uint16_t inst = 0;
            std::uintptr_t attacker = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x10));
            std::uintptr_t stats = *reinterpret_cast<const std::uintptr_t*>(v + game::kActorStats);
            if (attacker && attacker == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead) && stats &&
                *reinterpret_cast<const std::uint8_t*>(h + 0x25) == 0 && (boundNet = WorldSyncBoundTo(v, &inst)) != 0) {
                hpBefore = *reinterpret_cast<const int*>(stats);
                hpMin = *reinterpret_cast<const int*>(stats + 8);
                finishRaw = *reinterpret_cast<const std::int32_t*>(h + 0x28);
                if (hpBefore - finishRaw > hpMin) boundNet = 0;  // not a lethal hit: claimed as usual
                auto u32 = [v](std::uintptr_t off) { return *reinterpret_cast<const std::uint32_t*>(v + off); };
                finishBits = (u32(0xD10) | u32(0xD14)) & ~u32(0xD18);
                std::uintptr_t attack = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x20));
                canFinish = attack && (*reinterpret_cast<const std::uint8_t*>(attack + 0x12) & 0x20) != 0;
            } else {
                boundNet = 0;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            boundNet = 0;
        }
    }
    bool whole = ClaimEnemyHit(v, h);
    g_inCopyHit = send;
    g_ownMoveHit = moveHit;
    std::uint32_t attackHandle = 0;
    g_hostOnlyHit = AvatarLinkIsHost() && h && ReadAny(h + 0x1C, &attackHandle) && attackHandle &&
                    MotionMirrorHostOnly(DecodeHandle(attackHandle));
    MotionMirrorTraceHit(v, h, false);
    g_realApplyHit(victim, hit);
    MotionMirrorTraceHit(v, h, true);
    g_inCopyHit = false;
    g_ownMoveHit = false;
    g_hostOnlyHit = false;
    if (whole) WorldSyncClaimHitDone();
    else ScaleOwnRevenge(v, h);
    // A downed Sora takes no hit: its knock-back outlived the down, and at the landing a lion Sora (no motion for it)
    // froze until the next hit (TODO 1.263).
    static std::uint32_t downedHits = 0;
    std::uint32_t hitFlags = 0;
    if (downed && ReadAny(h + 0x18, &hitFlags) && !(hitFlags & 1)) {
        *reinterpret_cast<std::uint32_t*>(h + 0x18) = hitFlags | 1;
        if (downedHits++ < 40) Log("downed: a hit on our Sora plays no reaction");
    }
    // Research (TODO 1.413): what each hold check answers for a hit while a grab holds the copy. Capped.
    static std::uint32_t heldHitChecks = 0;
    if (v && AvatarLinkIsHost() && heldHitChecks < 20 && GrabSyncCopyHeld() && ++heldHitChecks)
        Log("held copy hit check: a hit on %s while a grab holds the copy: hooked %d, holding %d, held by it %d, "
            "captures %d", ModelOf(v), GrabSyncLastHooked(v), GrabSyncHolding(v), GrabSyncCopyHeldBy(v),
            GrabSyncCapturesCopy(v));
    // A hold with no hook too: Axel's Overtaker and Clear Light never hook the copy (TODO 1.413).
    if (v && AvatarLinkIsHost() && (h == g_quietPlayed || GrabSyncLastHooked(v) == 2 || GrabSyncCopyHeldBy(v)))
        QuietHeldCopyHit(v, h);  // TODO 1.257 case B, 1.397
    if (boundNet) {
        int hpAfter = -1;
        __try {
            hpAfter = *reinterpret_cast<const int*>(*reinterpret_cast<const std::uintptr_t*>(v + game::kActorStats));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        ++g_finishLogs;
        Log("finish check: our Sora's hit on our %s (host#%u) for %d: HP %d -> %d (min %d), the attack can finish: %s, "
            "can't-die bits %08X (bit 9 %s, bit 10 %s)%s", ModelOf(v), boundNet, finishRaw, hpBefore, hpAfter, hpMin,
            canFinish ? "yes" : "no", finishBits, finishBits & 0x200 ? "on" : "off", finishBits & 0x400 ? "on" : "off",
            hpAfter == hpBefore ? ": cut to 0, no claim" : ": claimed");
    }
    // Our own game's hit on our Sora right after we played the host's one: the same attack seen late, no second
    // reaction (see "Reaction replay").
    if (own && !AvatarLinkIsHost() && (held || waits || pressed || afterReplay)) {
        __try {
            if (!(*reinterpret_cast<const std::uint32_t*>(h + 0x18) & 1)) {
                *reinterpret_cast<std::uint32_t*>(h + 0x18) |= 1;
                ++g_ownReactionsBlocked;
                if (held && answer) {
                    HitShape knock {};
                    ReadHitShape(h, knock);
                    QueueReaction(*reinterpret_cast<const std::int32_t*>(h + 0x28),
                                  kHitInfoValid | *reinterpret_cast<const std::uint8_t*>(h + 0x25) |
                                      (static_cast<std::uint32_t>(*reinterpret_cast<const std::uint8_t*>(h + 0x26)) << 8) |
                                      (static_cast<std::uint32_t>(*reinterpret_cast<const std::uint8_t*>(h + 0x27)) << 16),
                                  knock, 0, true);
                    Log("hit reaction: %s's answer to our RC while it holds our Sora: played at its let go",
                        ModelOf(HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x10))));
                } else if (held)
                    Log("hit reaction: our own game's hit while the host's script holds our Sora: not played (the "
                        "host's game decides)");
                else if (waits) {
                    // no HP and no reaction left in it: exe+0x3D60C0 then doesn't shake our gauge either
                    *reinterpret_cast<std::uint8_t*>(h + 0x26) = 0;
                    *reinterpret_cast<std::int32_t*>(h + 0x28) = 0;
                    Log("hit reaction: our own game's hit by our %s: no stagger, it waits for the host's hit (TODO 1.495)",
                        ModelOf(HandleToPtr(*reinterpret_cast<const std::uint32_t*>(h + 0x10))));
                } else if (pressed)
                    Log("hit reaction: our own game's hit right after our RC press: not played (the press came first)");
                else
                    Log("hit reaction: our own game's reaction %llu ms after a replayed one: not played (the same "
                        "attack)", static_cast<unsigned long long>(since));
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
}

// The game's rules for a hit on our Sora (exe+0x3D60C0 and exe+0x3D3BA0, VERIFIED_OFFSETS Leads), run on a hit
// the host's game sent us (TODO 1.75-1.77): our Sora's protection (its Limit, invincibility after a hit, ...) drops
// it; Second Chance / Once More / our states keep a lethal one at 1 HP; some states make it 1 damage.
// Returns the damage left (0 = kept at 1 HP: its stagger alone; -1 = no hit at all) and what changed it in `why`.
// `reactionBefore`: our Sora was in a hit reaction just before our own game's hit of the same attack (1 / 0), or -1 = no
// such hit, ask now.
int OurHitRules(std::uintptr_t sora, int damage, std::uint32_t info, int reactionBefore, char* why, int whyLen) {
    why[0] = 0;
    auto u32 = [sora](std::uintptr_t off) { return *reinterpret_cast<const std::uint32_t*>(sora + off); };
    std::uint32_t status = (u32(0xD10) | u32(0xD14)) & ~u32(0xD18);
    // Protection (exe+0x3D60C0's first check).
    bool flags = reinterpret_cast<bool(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kProtectedFlags)(sora);
    bool b126 = (*reinterpret_cast<const std::uint8_t*>(sora + 0x126) & 1) != 0;
    bool timer = *reinterpret_cast<const float*>(sora + 0xD70) > 0.0f;
    bool b9b8 = (u32(0x9B8) & 4) != 0;
    bool game = reinterpret_cast<bool(__fastcall*)(void*, std::uintptr_t)>(ExeBase() + game::kPlayerProtected)(nullptr, sora);
    if (b9b8 || game) {
        std::snprintf(why, whyLen,
                      "our Sora is protected (%s%s%s%s%s; +0x120 %08X +0x18C %08X +0x9B8 %08X timer %.2f status %08X)",
                      b9b8 ? "+0x9B8 bit 2 " : "", flags ? "a can't-be-hit state " : "", b126 ? "+0x126 bit 0 " : "",
                      timer ? "invincibility timer " : "", !flags && !b126 && !timer && !b9b8 ? "other (event?) " : "",
                      u32(0x120), u32(0x18C), u32(0x9B8), *reinterpret_cast<const float*>(sora + 0xD70), status);
        return -1;
    }
    bool valid = (info & kHitInfoValid) != 0;
    int stat = valid ? static_cast<int>(info & 0xFF) : 0;
    int react = valid ? static_cast<int>((info >> 8) & 0xFF) : 0;
    int kind = valid ? static_cast<int>((info >> 16) & 0xFF) : -1;
    bool noSurvive = (info & kHitInfoNoSurvive) != 0, attackerFlag = (info & kHitInfoAttackerFlag) != 0;
    auto stats = *reinterpret_cast<const std::uintptr_t*>(sora + game::kActorStats);
    if (!stats) return damage;
    int cur = *reinterpret_cast<const int*>(stats), minimum = *reinterpret_cast<const int*>(stats + 8);
    // A lethal hit: the player class's survive check (exe+0x3D6670, then exe+0x3D35F0).
    if (cur - damage <= minimum) {
        const char* rule = nullptr;
        bool onceMore = (*reinterpret_cast<const std::uint8_t*>(stats + 0x1E0) & 1) != 0;
        bool inReaction = reactionBefore >= 0
                              ? reactionBefore == 1
                              : reinterpret_cast<bool(__fastcall*)(std::uintptr_t)>(ExeBase() + kInReaction)(sora);
        if (onceMore && !inReaction && reactionBefore == 0 &&
            reinterpret_cast<bool(__fastcall*)(std::uintptr_t)>(ExeBase() + kInReaction)(sora)) {
            ++g_onceMoreRefused;
            Log("Once More not used for the peer's hit (-%d, HP %d): our Sora wasn't in a hit reaction before our own "
                "game's hit of the same attack (%u so far)", damage, cur, g_onceMoreRefused);
        }
        if (*reinterpret_cast<const std::int32_t*>(stats + 0x1DC) < 0 && minimum == 0 && cur > 1)
            rule = "Second Chance";
        else if (onceMore && inReaction)
            rule = "Once More";
        else if (status & (1u << 9))
            rule = "state bit 9";
        else if ((status & (1u << 10)) && ((status & (1u << 19)) || stat == 0) && !noSurvive)
            rule = "state bit 10";
        else if (((status & (1u << 11)) || stat != 0) && !noSurvive && !attackerFlag)
            rule = "state bit 11";
        else if ((u32(0x6C8) & 0x80) && (u32(0x18C) & (1u << 14)) && react == 0)
            rule = "+0x6C8 bit 7 in a grab";
        if (rule) {
            int left = cur - minimum - 1;
            if (left < 0) left = 0;
            std::snprintf(why, whyLen, "%s: lethal %d trimmed to %d (HP %d)", rule, damage, left, cur);
            damage = left;
        }
    }
    // State bit 15: damage over 1 becomes 1 for these hit kinds (exe+0x3CEE00), not from a flagged attacker.
    bool kindOk = kind == 0 || kind == 1 || kind == 3 || kind == 4 || kind == 6 || kind == 7 || kind == 0xF || kind == 0x10;
    if (damage > 1 && (status & (1u << 15)) && kindOk && !attackerFlag) {
        std::snprintf(why, whyLen, "state bit 15: %d damage made 1", damage);
        damage = 1;
    }
    return damage;
}

CallerStat* Caller(std::uint32_t rva) {
    for (int i = 0; i < g_callerCount; ++i)
        if (g_callers[i].rva == rva) return &g_callers[i];
    if (g_callerCount == 64) return nullptr;
    g_callers[g_callerCount] = {rva, 0, 0};
    return &g_callers[g_callerCount++];
}

bool CloneAllowedFor(std::uint32_t rva) {
    for (auto r : kNoCloneCallers)
        if (rva >= r.lo && rva < r.hi) return false;
    for (auto c : kNoCloneExactCallers)
        if (rva == c) return false;
    for (int i = 0; i < g_skipCount; ++i)
        if (g_skipCallers[i] == rva) return false;
    return true;
}

// The copy is only handed out while it is alive: updated by the game in the
// last two frames, in this room, with a live handle at actor+8 (the game's
// character-id lookup exe+0x3B5B20 resolves it). During a room change the old
// copy's handle is 0 and that lookup crashed (2026-10-04, exe+0x3B5B2C).

// actor+8 is a handle (compressed pointer) to the actor's character record
// (GetCharId exe+0x3B5B20 reads its id). During a room change the copy's old
// memory is reused while we may still hold it: 15:14 crash in GetCharId
// (exe+0x3B5B2C) with actor+8 = 0x01DC649D, not a valid handle (no bit 31).
bool CloneAlive() {
    if (!g_clone || g_clone == g_removed || g_frame - g_cloneFrame > 2) return false;
    if (*reinterpret_cast<const volatile std::uint16_t*>(ExeBase() + game::kNow) != g_cloneRoom) return false;
    if (*reinterpret_cast<const volatile std::uint8_t*>(ExeBase() + game::kInField) == 0) return false;
    return DecodeHandle(*reinterpret_cast<const volatile std::uint32_t*>(g_clone + 8)) != 0 && IsPlayerClass(g_clone);
}

// The script thread and frame that last got the copy from 1/93 (PuppetPartyCopyAsked)
std::uintptr_t g_partyAskThread = 0;
std::uint64_t g_partyAskFrame = 0;

std::uintptr_t __fastcall HookGetFriend(int index) {
    std::uintptr_t friendActor = g_realGetFriend(index);
    if (index == 1 && g_cureOnCopyFrame) {  // our Cure on the copy (kCureOnCopyFrames)
        auto at = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase());
        if (g_frame - g_cureOnCopyFrame > kCureOnCopyFrames) {
            g_cureOnCopyFrame = 0;
            Log("heal: our Cure on the Sora copy never asked for party member 2 within 3 s: nothing swapped");
        } else if (at == kCurePartyAsk &&
                   WorldCensusScriptActor() == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead)) {
            g_cureOnCopyFrame = 0;
            if (friendActor && CloneAlive() && !LimitSyncAnyLimit()) {
                Log("heal: our Cure on the Sora copy: the copy in companion 2's place for it");
                return g_clone;
            }
        }
    }
    // Our Mickey is out: the game's 'which actor is Sora' lookup (exe+0x3D5C70: his Potion's sparkle) found the copy, not
    // our own lying Sora, which the game keeps then (TODO 1.378). Not in the loser's game, where Mickey is a stand-in.
    if (!friendActor && index == 1 &&
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase()) == kCharacterLookup &&
        !MickeyOurStandIn())
        if (const std::uintptr_t lying = ReadExe<std::uintptr_t>(game::kKeptSora);  // no room change clears it: only his exits
            live::ActorValid(lying) && IsPlayerClass(lying))
            return lying;
    if (friendActor || index != 1 || !CloneAlive()) return friendActor;
    // During a Limit (ours or the other player's) the copy is no party member: a Limit that sent the allies away
    // took the copy for its own (bench 2026-10-14: the host's copy in a T-pose on the friend's screen during the
    // friend's Limit 0x26C). The game gets "empty", as in a Limit without our copy (docs/DECISIONS.md L1).
    if (LimitSyncAnyLimit()) {
        static std::uint64_t loggedFrame = 0;
        if (g_frame - loggedFrame > 600) {
            loggedFrame = g_frame;
            Log("party: GetFriend(1) from exe+0x%X during a Limit: left empty (the copy is no party member then)",
                static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase()));
        }
        return friendActor;
    }
    auto rva = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase());
    bool give = CloneAllowedFor(rva);
    if (CallerStat* c = Caller(rva)) {
        if ((give ? c->gave : c->refused) == 0)
            Log("party: GetFriend(1) from exe+0x%X: %s", rva, give ? "gave it the Sora copy" : "left empty (excluded)");
        ++(give ? c->gave : c->refused);
    }
    if (give && rva == kCurePartyAsk) {
        g_partyAskThread = WorldCensusScriptThread();
        g_partyAskFrame = g_frame;
    }
    return give ? g_clone : 0;
}

void AddScanHit(std::uint16_t parentOff, std::uint16_t off, std::uint8_t what, std::int32_t inner) {
    for (int i = 0; i < g_scanCount; ++i) {
        ScanHit& h = g_scan[i];
        if (h.parentOff == parentOff && h.off == off && h.what == what && h.inner == inner) {
            ++h.count;
            return;
        }
    }
    if (g_scanCount < 256) g_scan[g_scanCount++] = {parentOff, off, what, 1, inner};
}

void ScanBlock(std::uintptr_t base, std::uint32_t bytes, std::uint16_t parentOff, std::uintptr_t sora,
               std::uintptr_t friend0, std::uint32_t soraHandle, std::uint32_t friendHandle, std::uintptr_t* children,
               int* childCount) {
    for (std::uint32_t off = 0; off < bytes; off += 4) {
        std::uint32_t v32 = *reinterpret_cast<const std::uint32_t*>(base + off) & 0x7FFFFFFF;
        if (soraHandle && v32 == soraHandle) AddScanHit(parentOff, static_cast<std::uint16_t>(off), 2, 0);
        if (friendHandle && v32 == friendHandle) AddScanHit(parentOff, static_cast<std::uint16_t>(off), 3, 0);
        if (std::uintptr_t p = DecodeHandle(*reinterpret_cast<const std::uint32_t*>(base + off))) {
            if (p >= sora && p < sora + kScanBytes)
                AddScanHit(parentOff, static_cast<std::uint16_t>(off), 4, static_cast<std::int32_t>(p - sora));
            else if (friend0 && p >= friend0 && p < friend0 + kScanBytes)
                AddScanHit(parentOff, static_cast<std::uint16_t>(off), 5, static_cast<std::int32_t>(p - friend0));
        }
        if (off % 8) continue;
        std::uintptr_t v = *reinterpret_cast<const std::uintptr_t*>(base + off);
        if (v >= sora && v < sora + kScanBytes)
            AddScanHit(parentOff, static_cast<std::uint16_t>(off), 0, static_cast<std::int32_t>(v - sora));
        else if (friend0 && v >= friend0 && v < friend0 + kScanBytes)
            AddScanHit(parentOff, static_cast<std::uint16_t>(off), 1, static_cast<std::int32_t>(v - friend0));
        else if (children && *childCount < 64 && v > 0x10000 && v < 0x7FFFFFFF0000 && (v & 7) == 0 &&
                 (v < base || v >= base + bytes))
            children[(*childCount)++] = v | (static_cast<std::uintptr_t>(off) << 48);  // remember the offset
    }
}

// True if [address, address+bytes) is committed, readable memory without a
// guard page. Reading a guard page with __try/__except would silently remove
// the guard a thread's stack needs to grow, and that thread later dies of a
// "stack overflow" (seen 2026-10-05: crash in clr.dll ~7 s after scan v2 met
// its first enemies). So arbitrary pointers are checked, never just tried.
std::uint32_t g_scanSkipped = 0;  // child pointers not read (unreadable or guard page)

void ScanEnemy(std::uintptr_t enemy) {
    std::uintptr_t exe = ExeBase();
    std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(exe + game::kListHead);
    std::uintptr_t friend0 = *reinterpret_cast<const std::uintptr_t*>(exe + game::kFriendSlots);
    if (!sora) return;
    std::uint32_t soraHandle = *reinterpret_cast<const std::uint32_t*>(sora + 8) & 0x7FFFFFFF;
    std::uint32_t friendHandle = friend0 ? *reinterpret_cast<const std::uint32_t*>(friend0 + 8) & 0x7FFFFFFF : 0;
    if (!Readable(enemy, kScanBytes)) return;
    ++g_scannedEnemies;
    std::uintptr_t children[64];
    int childCount = 0;
    ScanBlock(enemy, kScanBytes, 0xFFFF, sora, friend0, soraHandle, friendHandle, children, &childCount);
    for (int i = 0; i < childCount; ++i) {
        auto off = static_cast<std::uint16_t>(children[i] >> 48);
        std::uintptr_t child = children[i] & 0xFFFFFFFFFFFF;
        if (child >= sora && child < sora + kScanBytes) continue;
        if (!Readable(child, kScanChildBytes)) {
            ++g_scanSkipped;
            continue;
        }
        __try {
            ScanBlock(child, kScanChildBytes, off, sora, friend0, soraHandle, friendHandle, nullptr, nullptr);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
}

void LogScan() {
    Log("target scan: %u enemy scans (%u child pointers skipped as unreadable); places holding Sora / companion "
        "(count = scans where seen):", g_scannedEnemies, g_scanSkipped);
    g_scanSkipped = 0;
    static const char* kWhat[] = {"Sora ptr", "companion ptr", "Sora handle", "companion handle", "Sora cptr",
                                  "companion cptr"};
    for (int n = 0; n < 30; ++n) {
        int best = -1;
        for (int i = 0; i < g_scanCount; ++i)
            if (g_scan[i].count && (best < 0 || g_scan[i].count > g_scan[best].count)) best = i;
        if (best < 0) break;
        const ScanHit& h = g_scan[best];
        if (h.parentOff == 0xFFFF)
            Log("  enemy+0x%03X: %s (+0x%X) x%u", h.off, kWhat[h.what], h.inner, h.count);
        else
            Log("  *(enemy+0x%03X)+0x%03X: %s (+0x%X) x%u", h.parentOff, h.off, kWhat[h.what], h.inner, h.count);
        g_scan[best].count = 0;
    }
    g_scanCount = 0;
    g_scannedEnemies = 0;
}

void LogCallerStats() {
    for (int i = 0; i < g_callerCount; ++i)
        Log("  caller exe+0x%X: copy given %u, refused %u", g_callers[i].rva, g_callers[i].gave, g_callers[i].refused);
}

void LogPartyFlags() {
    std::uintptr_t exe = ExeBase();
    std::uintptr_t who[] = {*reinterpret_cast<const std::uintptr_t*>(exe + game::kListHead), g_clone,
                            *reinterpret_cast<const std::uintptr_t*>(exe + game::kFriendSlots),
                            *reinterpret_cast<const std::uintptr_t*>(exe + game::kFriendSlots + 8)};
    const char* names[] = {"Sora", "Sora copy", "companion 1", "companion 2"};
    for (int i = 0; i < 4; ++i) {
        if (!who[i]) continue;
        Log("  %s exe+0x%llX: team %u, collision flags 0x%02X", names[i],
            static_cast<unsigned long long>(who[i] - exe), *reinterpret_cast<const std::uint32_t*>(who[i] + game::kActorTeam),
            *reinterpret_cast<const std::uint8_t*>(who[i] + game::kActorMotionFlags));
    }
}

// The Sora copy is a full player actor, and every player actor's update runs the shared field
// command menu (exe+0x2A10620, each player's +0xDD0) through exe+0x3FD690 -> 0x3B2340 (input,
// cursor, timers). With the copy that ran twice per frame (logged: once in Sora's update, once in
// the copy's, same callers), so one press of down moved two places (Magic and Fusion looked
// skipped) and cross also picked the submenu's first entry (bench 2026-10-06; the game-spawned
// copy did it with our code off, and the menu's own states said all four commands were enabled).
// Only Sora's update runs it now.
constexpr std::uintptr_t kCmdMenuUpdate = 0x3FD690;
constexpr std::uint8_t kCmdMenuUpdateBytes[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0xB9, 0x38, 0x0C, 0x00};
using PFN_Void1 = void(__fastcall*)(void*);
PFN_Void1 g_realCmdMenuUpdate = nullptr;
std::uintptr_t g_updatingActor = 0;  // actor inside PerEntityUpdate right now
std::uint32_t g_menuUpdatesSkipped = 0;

bool CopyIsUpdating() {
    __try {
        std::uintptr_t a = g_updatingActor;
        return a && a != *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead) && IsPlayerClass(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void __fastcall HookCmdMenuUpdate(void* menu) {
    if (CopyIsUpdating()) {
        if (g_menuUpdatesSkipped++ == 0) Log("puppet: the Sora copy's update no longer runs the command menu");
        return;
    }
    g_realCmdMenuUpdate(menu);
    ReactionSyncAfterMenu(reinterpret_cast<std::uintptr_t>(menu));
}

// The same sharing reaches exe+0x405440 (actor, command record {u16 id, u16 type}): a player
// actor carries out a picked command (type 0x51/0x2C3 = start a Limit with the limit id at
// *(actor+0xDD0)+0xA through exe+0x3D8B40; also 4, 5, 0x48, 0x49, 0x13C, else exe+0x3A8B10).
// It ran for Sora AND the copy: one Bushido press started the Limit twice, the copy's start
// replaced Sora's in the game's current-Limit pointer (exe+0x2A24CC0, user at +0xC), so Auron
// and the copy played the Limit at the copy's spot while Sora stood in motion 252 for good
// (two-PC test 2026-10-06 22:21, bench 22:41 and 22:48: "GetFriend(1) from exe+0x3D8BFC" twice
// per press). The copy only shows the other player: it never carries out our commands.
constexpr std::uintptr_t kPlayerCommand = 0x405440;
constexpr std::uint8_t kPlayerCommandBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x48, 0x83, 0xEC, 0x30};
using PFN_PlayerCommand = void(__fastcall*)(void* actor, const std::uint16_t* command);
PFN_PlayerCommand g_realPlayerCommand = nullptr;
std::uint32_t g_playerCommandLogs = 0;
bool g_limitCommand = false;  // our Sora is carrying out a Limit command right now (world_sync.cpp)

bool IsTheCopy(std::uintptr_t a) {
    __try {
        return a && a != *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead) && IsPlayerClass(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void __fastcall HookPlayerCommand(void* actor, const std::uint16_t* command) {
    auto a = reinterpret_cast<std::uintptr_t>(actor);
    bool copy = IsTheCopy(a);
    // Talk, Examine and type 0x7F RCs: their own cap (TODO 1.236; the plain cap hid them in long runs).
    static std::uint32_t talkLogs = 0;
    bool talk = command[1] == 0x1E || command[1] == 0x1F || command[1] == 0x7F;
    if (talk ? talkLogs < 200 : g_playerCommandLogs < 30) {
        ++(talk ? talkLogs : g_playerCommandLogs);
        Log("command: %s carries out command 0x%X (type 0x%X)%s", copy ? "the Sora copy" : WhoIs(a), command[0],
            command[1], copy ? ": skipped (the copy never acts on our input)" : "");
    }
    if (copy) return;
    // An RC of type 0x7F runs the settings entry *(actor+0xDD0)+0xA (exe+0x3A8B10): held until both accept (5.4).
    if (command[1] == 0x7F &&
        SceneSyncHoldEventRc(*reinterpret_cast<const std::uint16_t*>(*reinterpret_cast<const std::uintptr_t*>(a + 0xDD0) +
                                                                     0xA)))
        return;
    // A move that needs companions: the friend's game asks the host first (TODO 1.198, 1.275).
    if (CompanionSyncHoldMove(a, command)) return;
    bool limit = command[1] == 0x51 || command[1] == 0x2C3;  // the Limit's start and follow-ups
    if (limit) g_limitCommand = true;
    ReactionSyncOurTalk(a, command[1]);  // Talk / Examine: the NPC talks in our game only (TODO 1.163)
    SceneSyncOwnCommand(1);              // a settings call inside it is logged as ours (TODO 1.236 step 1)
    g_realPlayerCommand(actor, command);
    SceneSyncOwnCommand(-1);
    g_limitCommand = false;
}

// The other consumer of the picked command: exe+0x3A89A0 (each player actor's movement update) runs the shared
// command record on that actor with exe+0x3D6FC0(actor, record) -> pointer to the command's table row or 0. Type 2
// (a spell) casts it there (exe+0x3A9DD0 -> exe+0x3C5170(actor, spell, ..), which starts the spell's script on
// the actor), type 3 (an item) puts the actor in the item motion, the rest go on to exe+0x405440. It ran for the
// copy too: each spell the host cast started on the copy as well (its first effect at the copy's Keyblade tip,
// user 2026-10-12), and the copy's spell script then waited for a cast motion it never played (8 stuck threads
// in a minute; bench session 29, 'trap_pax_start_bind(..., P_EX100 copy)' at the same frame as Sora's). On the
// copy it does nothing: 0, as when the game turns a command down.
constexpr std::uintptr_t kRunCommand = 0x3D6FC0;
constexpr std::uint8_t kRunCommandBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30};
using PFN_RunCommand = std::uintptr_t(__fastcall*)(void* actor, const std::uint16_t* record);
PFN_RunCommand g_realRunCommand = nullptr;
std::uint32_t g_copyRunsSkipped = 0;

std::uintptr_t __fastcall HookRunCommand(void* actor, const std::uint16_t* record) {
    if (IsTheCopy(reinterpret_cast<std::uintptr_t>(actor))) {
        if (record && record[0] && g_copyRunsSkipped++ < 10)
            Log("command: the Sora copy would run command 0x%X: skipped (the copy never acts on our input)", record[0]);
        return 0;
    }
    return g_realRunCommand(actor, record);
}

// exe+0x40EA20(actor): in the air, does it grab a ledge here; 1 = it hangs (action 2) now. That action's start also puts the
// camera in its ledge mode (6: one fixed point, the right stick does nothing near a wall) for any Sora, never asking whose
// camera it is. The copy, put exactly where the other player hangs, grabbed too: our camera stood still until something else
// ended the copy's hang, or another room (TODO 1.446). The copy never grabs; its hang and climb come with its pose, as before.
constexpr std::uintptr_t kLedgeCheck = 0x40EA20;
constexpr std::uint8_t kLedgeCheckBytes[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x78, 0x18, 0x55};
using PFN_LedgeCheck = std::uint64_t(__fastcall*)(std::uintptr_t actor);
PFN_LedgeCheck g_realLedgeCheck = nullptr;
std::uint64_t __fastcall HookLedgeCheck(std::uintptr_t actor) { return IsTheCopy(actor) ? 0 : g_realLedgeCheck(actor); }

// exe+0x404A40(?, actor) is a player-class per-frame method: exe+0x3A89A0(actor), then the summon/form checks:
// with a summon out (exe+0x3DE250() = state at exe+0x2A24EDC == 2) and the actor's stat +0x1B4 at 0, it asks for
// command 0x13C and starts the summon's leave (exe+0x3DE010 -> exe+0x3DE080 -> RestoreParty exe+0x400440).
// The extra copy ran it too and dismissed every summon at once: Donald and Goofy were rebuilt while the summon
// came in and the host crashed at exe+0x1B424F (their formation index +0xE0C unset; bench 2026-10-12 07:24 and
// 07:28, Chicken Little; the same summon without the copy worked). On the copy the summon part is skipped.
constexpr std::uintptr_t kPlayerTick = 0x404A40;
constexpr std::uint8_t kPlayerTickBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xCA, 0x48, 0x8B, 0xDA};
constexpr std::uintptr_t kPlayerTickBase = 0x3A89A0;  // its first call (actor)
using PFN_PlayerTick = void(__fastcall*)(void* self, void* actor);
PFN_PlayerTick g_realPlayerTick = nullptr;
std::uint32_t g_copySummonChecksSkipped = 0;

// Research (TODO 1.288): host, which of the copy's per-frame steps run while a script's hook (+0xD48) is on it.
// Steps: 0 its update (HookPerEntityUpdate), 1 the player tick (exe+0x404A40), 2 the held step (exe+0x3D7280).
std::uint32_t g_copySteps[2][3] = {};  // [hooked][step]
std::uint64_t g_copyStepsFrom = 0;
std::uint32_t g_copyStepLogs = 0;

void CountCopyStep(std::uintptr_t actor, int step) {
    if (!actor || actor != g_clone || !AvatarLinkIsHost()) return;
    std::uintptr_t hook = 0;
    ReadAny(actor + game::kActorHook, &hook);
    ++g_copySteps[hook != 0][step];
    if (step || g_copyStepLogs >= 200 || g_frame - g_copyStepsFrom < (hook ? 60u : 600u)) return;
    ++g_copyStepLogs;
    Log("puppet: the copy's steps in %llu frames (TODO 1.288): free: update %u, player tick %u, held step %u; "
        "hooked: update %u, player tick %u, held step %u",
        static_cast<unsigned long long>(g_frame - g_copyStepsFrom), g_copySteps[0][0], g_copySteps[0][1],
        g_copySteps[0][2], g_copySteps[1][0], g_copySteps[1][1], g_copySteps[1][2]);
    std::memset(g_copySteps, 0, sizeof(g_copySteps));
    g_copyStepsFrom = g_frame;
}

void __fastcall HookPlayerTick(void* self, void* actor) {
    CountCopyStep(reinterpret_cast<std::uintptr_t>(actor), 1);
    if (IsTheCopy(reinterpret_cast<std::uintptr_t>(actor)) &&
        *reinterpret_cast<const volatile std::uint32_t*>(ExeBase() + game::kSummonState) == 2) {
        if (g_copySummonChecksSkipped++ == 0)
            Log("command: a summon is out: the Sora copy doesn't run the summon checks (it would dismiss it)");
        reinterpret_cast<PFN_Void1>(ExeBase() + kPlayerTickBase)(actor);
        return;
    }
    SceneSyncOurTick(reinterpret_cast<std::uintptr_t>(actor));
    g_realPlayerTick(self, actor);
}

// TODO 1.23 Anti Form (Ghidra, session 32): the Drive command (exe+0x405440, command type 4) picks the form through
// exe+0x421D60(player, form) before switching (exe+0x40CE60; current form = save+0x3524, 6 = Anti). For Valor, Wisdom,
// Limit or Master it adds 1 Anti point (the Anti Form record's EXP field, save+0x32F4 + 5 * 0x38 + 4), takes the
// chance from the points (table exe+0x2AE5708, key 0x61) times the mission's Anti multiplier (msn byte 0x0E,
// exe+0x3A3950; 1 without a mission), or 100 when the player's stat +0x1E4 has bit 15 set, rolls 0-99, and goes Anti
// only in battle (exe+0x3ABB20 = u32 exe+0x2A11404 != 0) with a party that allows it (exe+0x400740(6) == 0); then
// -6 points, sstm's Anti Form Sub Count (Final Form: -10), floored at 0 (F1037). Logged for every Drive; KH2COOP_TEST_ANTI=1 (bench) sets that bit during the roll,
// so Anti comes whenever the game's other conditions allow it.
constexpr std::uintptr_t kFormRoll = 0x421D60;
constexpr std::uint8_t kFormRollBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10,
                                           0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20};
constexpr std::uintptr_t kAntiPoints = 0x9ACCC0;      // i32: save (exe+0x9A98B0) + 0x3410
constexpr std::uintptr_t kFormPartyCheck = 0x400740;  // int(form): 0 = the party allows it
constexpr std::uintptr_t kStatAntiFlags = 0x1E4;      // u32 in the stat block, bit 15 = Anti chance 100
using PFN_FormRoll = int(__fastcall*)(std::uintptr_t player, int form);
PFN_FormRoll g_realFormRoll = nullptr;
bool g_testAnti = false;

int __fastcall HookFormRoll(std::uintptr_t player, int form) {
    int before = -1, party = -1;
    std::uint32_t battle = 0;
    std::uint32_t* flags = nullptr;
    bool forced = false;
    int certain = -1;  // the stat's bit 15 before the roll: Anti certain (an ability such as Light & Darkness?)
    __try {
        before = *reinterpret_cast<const int*>(ExeBase() + kAntiPoints);
        battle = *reinterpret_cast<const std::uint32_t*>(ExeBase() + game::kBattle);
        party = reinterpret_cast<int(__fastcall*)(int)>(ExeBase() + kFormPartyCheck)(6);
        auto stats = *reinterpret_cast<const std::uintptr_t*>(player + game::kActorStats);
        if (stats) flags = reinterpret_cast<std::uint32_t*>(stats + kStatAntiFlags);
        if (flags) certain = (*flags & 0x8000) ? 1 : 0;
        if (g_testAnti && flags && form >= 1 && form <= 4 && !(*flags & 0x8000)) {
            *flags |= 0x8000;
            forced = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    int result = g_realFormRoll(player, form);
    int after = -1;
    __try {
        if (forced) *flags &= ~0x8000u;
        after = *reinterpret_cast<const int*>(ExeBase() + kAntiPoints);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    Log("forms: Drive into form %d -> %d%s (Anti points %d -> %d, in battle %u, party check %d, stat bit 15 (Anti "
        "certain) %d%s)", form, result, result == 6 ? " = ANTI FORM" : "", before, after, battle, party, certain,
        forced ? ", TEST: chance 100" : "");
    return result;
}

// Research log (TODO 1.90, Data Luxord turns a player into a card or a die): every form change exe+0x40CE60(actor,
// form) with its caller. It compares the form with the u8 at save+0x3524 and stores it there at the end (disassembly,
// session 38), the value trap_player_get_form reads. PuppetFrame also logs when our Sora's body, its model or that
// byte changes, in case the card or die comes another way.
constexpr std::uintptr_t kFormChange = 0x40CE60;
constexpr std::uint8_t kFormChangeBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20};
using PFN_FormChange = void(__fastcall*)(std::uintptr_t actor, int form);
PFN_FormChange g_realFormChange = nullptr;

const char* ModelOf(std::uintptr_t actor) {
    std::uintptr_t row = 0;  // ReadAny, not a try block: clr.dll's handler can die on the fault first (F335, TODO 1.414)
    return actor && ReadAny(actor + 0x918, &row) && row > ExeBase() && row < ExeBase() + 0x3000000
               ? reinterpret_cast<const char*>(row + 8) : "?";
}

void __fastcall HookFormChange(std::uintptr_t actor, int form) {
    Log("forms: form change of %s (%.32s, exe+0x%llX) to %d (form now %d), from exe+0x%llX", WhoIs(actor),
        ModelOf(actor), static_cast<unsigned long long>(actor ? actor - ExeBase() : 0), form, PuppetDriveForm(),
        static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase()));
    g_realFormChange(actor, form);
}

// The friend's game: a script thread hooked onto the host's Sora copy (TODO 1.99; your two-PC run 2026-10-21). When
// the host did Shan-Yu's clash, the friend's game had the copy held for under a frame (+0xD48 set). The game's
// held-player step exe+0x3D7280 (from the player's per-frame exe+0x404A40) ran that thread with it (exe+0x3E1C80),
// and it started the clash scene 're_b_mu100-00' with its camera in the friend's game (friend log stack 0x3E1CBE <-
// 0x3D72B1 <- 0x404A51). The host's game runs the clash; the friend's game only shows its motions on the copy
// (motion_mirror.cpp). So in the friend's game, a thread on the copy whose owner (thread +0x60) is an enemy whose
// brain the host runs (one brain, WorldSyncSkipsBrain) is ended without running, with the game's own release
// exe+0x3D6F80, as when such a thread finishes (the step then returns 1). Any other thread on the copy is logged and
// runs as before. KH2COOP_COPY_HOOK_GUARD=0 turns the ending off (the log stays).
// The same for a thread on our own Sora (TODO 1.97; two-PC run 2026-10-24, VERIFIED_OFFSETS F320): when Shan-Yu
// grabbed the host's copy of the friend, the friend's own Shan-Yu had a thread on the friend's own Sora that started the
// clash in the friend's game 17 ms before the host's grab arrived; that capture went back to the host, whose held copy
// played it as a second grab, and the host's script never offered the push (270) and let go after 30 s. The host's
// grab reaches our Sora through grab_sync.cpp, which sets no thread. KH2COOP_OWN_HOOK_GUARD=0 turns this one off.
constexpr std::uintptr_t kHeldStep = 0x3D7280;
constexpr std::uint8_t kHeldStepBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
                                           0xD9, 0x48, 0x8B, 0x89, 0x48, 0x0D, 0x00, 0x00};
using PFN_HeldStep = std::uint8_t(__fastcall*)(std::uintptr_t actor);
PFN_HeldStep g_realHeldStep = nullptr;
bool g_copyHookGuard = true, g_ownHookGuard = true;
std::uintptr_t g_copyHookSeen = 0, g_ownHookSeen = 0;  // the last thread on the copy / our Sora we logged
std::uint32_t g_copyHooksEnded = 0, g_copyHookLogs = 0;

// ---- The hit tell (TODO 1.277, docs/HIT_TELL_PLAN.md steps 0 and 1) ----
// Near its end the game's hit handler (exe+0x410D60, L347) tells the actor's scripts of the hit: the running act's
// damage callback, then event 6 of the main script. The friend's copy of a host enemy ran both on a script state
// that is not the host's: Storm Rider's spike break effect drawn again (F868), its crash act started again (F878).
// Friend: not run for such a copy (WorldSyncHostToldOfHits), whoever hit it; KH2COOP_OWN_HIT_TELL=1 = as before.
// Host: nothing changed. Both: counted.
constexpr std::uintptr_t kActScriptHit = 0x3CA470;  // (actor's action script, hit)
constexpr std::uintptr_t kScriptEvent = 0x3E1840;   // (script thread, event, tagged args, count, 0): run now
constexpr std::uint8_t kActScriptHitBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83,
                                              0xEC, 0x20, 0x48, 0x8B, 0xF9, 0x48, 0x8B, 0xDA};
constexpr std::uint8_t kScriptEventBytes[] = {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41,
                                             0x57, 0x48, 0x81, 0xEC, 0xA8, 0x00, 0x00, 0x00};
constexpr std::uintptr_t kHitTellReturn = 0x41102C;  // the hit handler's own event 6 call returns here (L2053)
using PFN_ActScriptHit = void(__fastcall*)(std::uintptr_t act, void* hit);
using PFN_ScriptEvent = std::uint64_t(__fastcall*)(std::uintptr_t script, int event, std::uint64_t* args, int count,
                                                  std::uint64_t fifth);
PFN_ActScriptHit g_realActScriptHit = nullptr;
PFN_ScriptEvent g_realScriptEvent = nullptr;
bool g_ownHitTell = false;
// Research (TODO 1.322, KH2COOP_SKIP_ENEMY_CALLBACKS, friend only, off by default): a host-run enemy's motion
// callbacks (script event 0x11, bit 1) and effect callbacks (0x10, bit 2) are not run in our game, to measure what
// the friend's game loses. Our local hits on our Sora are dropped anyway (world_sync.cpp g_ownDamageDropped).
int g_skipEnemyCallbacks = 0;
std::uint32_t g_callbacksSkipped = 0;
enum { kTellAct, kTellMain, kTellLand, kTellAttack, kTellReflect, kTellKinds };
std::uint32_t g_tells[kTellKinds] = {}, g_tellsCut = 0, g_tellLogs = 0;

// One tell to a shared actor's script: counted; true = not run here (the friend's copy the host speaks for).
bool HitTellCut(std::uintptr_t actor, int kind, bool hitHandler) {
    if (!WorldSyncShared(actor)) return false;
    ++g_tells[kind];
    bool cut = hitHandler && !g_ownHitTell && WorldSyncHostToldOfHits(actor);
    if (cut) ++g_tellsCut;
    if (kind <= kTellMain && g_tellLogs < 60) {
        ++g_tellLogs;
        Log("hit tell: %.32s (exe+0x%llX) %s: %s", ModelOf(actor), static_cast<unsigned long long>(actor - ExeBase()),
            kind == kTellAct ? "its act's damage callback" : "its main script's event 6",
            cut ? "not run, the host's script hears its hits" : "run");
    }
    return cut;
}

void __fastcall HookActScriptHit(std::uintptr_t act, void* hit) {
    std::uintptr_t actor = act - game::kActorActScript;
    if (!HitTellCut(actor, kTellAct, true)) g_realActScriptHit(act, hit);
}

// ---- A script's memory starts clean in the friend's game (TODO 1.423, F1551) ----
// The game makes a script's work memory without clearing it. A move's block is filled when the move starts, and the
// motion callbacks test it. Here the host's companions and enemies play the host's motions without the moves, so the
// block is whatever the memory held: leftovers read as 'running' and crashed Jack's 193 (his target call, 2/23).
constexpr std::uintptr_t kThreadInit = 0x3E1240;  // (thread, program, globals or 0, actor): 0 = makes the work memory
constexpr std::uint8_t kThreadInitBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74,
                                             0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x33};
using PFN_ThreadInit = std::uintptr_t(__fastcall*)(std::uintptr_t thread, std::uintptr_t program, std::uintptr_t globals,
                                                   std::uintptr_t actor);
PFN_ThreadInit g_realThreadInit = nullptr;
bool g_cleanScripts = true;  // KH2COOP_CLEAN_SCRIPTS=0: as before
std::uint32_t g_dirtyScripts = 0;

std::uintptr_t __fastcall HookThreadInit(std::uintptr_t thread, std::uintptr_t program, std::uintptr_t globals,
                                         std::uintptr_t actor) {
    std::uintptr_t made = g_realThreadInit(thread, program, globals, actor);
    WorldCensusThreadMade(thread);
    if (globals || AvatarLinkIsHost()) return made;
    const std::uintptr_t work = ReadAt<std::uintptr_t>(thread + 0x20);  // F1230; 0 = the program has none
    const std::int32_t size = ReadAt<std::int32_t>(program + 0x10) * 2;  // the size the game just allocated
    if (!work || size <= 0) return made;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(work);
    const auto used = size - std::count(bytes, bytes + size, std::uint8_t{0});
    if (used && ++g_dirtyScripts <= 20)
        Log("script memory: %.32s's started with leftovers (%lld of %d bytes): %s", actor ? ModelOf(actor) : "no actor",
            static_cast<long long>(used), size, g_cleanScripts ? "cleared" : "left (KH2COOP_CLEAN_SCRIPTS=0)");
    if (g_cleanScripts) std::memset(reinterpret_cast<void*>(work), 0, size);
    return made;
}

std::uint64_t ScriptEvent(std::uintptr_t script, int event, std::uint64_t* args, int count, std::uint64_t fifth);

// ---- A mission that counts the player's hits (TODO 1.497, F1729) ----
// The hit handler's last step tells the area's unit scripts, the mission's among them (event 6: the actor, the hit; L2045).
// The fights that end after a number of hits count one whose attacker is 'the player' (1/130 with 1/3), our Sora alone. So
// while a mission hears of a hit of the friend's, its player is that hit's attacker, the copy: both players' hits add up.
constexpr std::uintptr_t kMissionHit = 0x3F47B0;  // (actor, hit)
const std::uint8_t* g_friendHit = nullptr;  // the stand-in record of the friend's hit, while we play or tell it
bool g_missionHears = false;                // its event 6 runs in a script with no actor
std::uint32_t g_missionAsks = 0;

bool MissionHears(std::uintptr_t script, int event, const std::uint64_t* args, int count) {
    std::uintptr_t owner = 0;
    return g_friendHit && event == 6 && count == 2 && ReadAny(script + game::kThreadOwner, &owner) && !owner &&
           DecodeHandle(static_cast<std::uint32_t>(args[1])) == reinterpret_cast<std::uintptr_t>(g_friendHit);
}

// Host: an effect event (0x10) of an enemy's script that its motion, played on a Sora, set off: args[0] is the actor
// playing it, the script the motion's owner's (F1776). A Sora's own script is left out.
MotionEvent MotionEventOf(std::uintptr_t script, int event, const std::uint64_t* args, int count) {
    std::uintptr_t owner = 0;
    if (event != 0x10 || count < 1 || !script || !AvatarLinkIsHost() || !CoopActive()) return {};
    const std::uint32_t user = static_cast<std::uint32_t>(args[0]);
    const std::uintptr_t actor = DecodeHandle(user), ours = ReadExe<std::uintptr_t>(game::kListHead);
    if (!actor || (actor != ours && actor != g_clone) || !ReadAny(script + game::kThreadOwner, &owner) || !owner ||
        owner == ours || owner == g_clone)
        return {};
    return {owner, user};
}

std::uint64_t __fastcall HookScriptEvent(std::uintptr_t script, int event, std::uint64_t* args, int count,
                                        std::uint64_t fifth) {
    if (g_skipEnemyCallbacks && (event == 0x11 ? g_skipEnemyCallbacks & 1 : event == 0x10 ? g_skipEnemyCallbacks & 2 : 0)) {
        std::uintptr_t owner = 0;
        if (!AvatarLinkIsHost() && script && ReadAny(script + game::kThreadOwner, &owner) && owner && WorldSyncSkipsBrain(owner)) {
            if (++g_callbacksSkipped <= 10 || g_callbacksSkipped % 200 == 0)
                Log("callback skip (research, TODO 1.322): %.32s's %s callback not run (%u so far)", ModelOf(owner),
                    event == 0x11 ? "motion" : "effect", g_callbacksSkipped);
            return 0;
        }
    }
    WorldCensusScriptEventBegin(event);  // where a script call ran from: the census, and the host's rule B tag (TODO 1.322)
    const bool outer = g_missionHears;
    g_missionHears = MissionHears(script, event, args, count);  // off again in an event started inside it
    const MotionEvent outerMotion = g_motionEvent;
    g_motionEvent = MotionEventOf(script, event, args, count);
    std::uint64_t result = ScriptEvent(script, event, args, count, fifth);
    g_motionEvent = outerMotion;
    g_missionHears = outer;
    WorldCensusScriptEventEnd();
    return result;
}

std::uint64_t ScriptEvent(std::uintptr_t script, int event, std::uint64_t* args, int count, std::uint64_t fifth) {
    int kind = event == 6 ? kTellMain : event == 0xE ? kTellLand : event == 0xF ? kTellAttack
               : event == 0x13 ? kTellReflect : -1;
    std::uintptr_t owner = 0;
    if (kind < 0 || !script || !ReadAny(script + game::kThreadOwner, &owner) || !owner)
        return g_realScriptEvent(script, event, args, count, fifth);
    bool hitHandler = event == 6 && reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == ExeBase() + kHitTellReturn;
    return HitTellCut(owner, kind, hitHandler) ? 0 : g_realScriptEvent(script, event, args, count, fifth);
}

// Research (TODO 1.288, L2067, F895): host, a hook's thread on the copy: is the held step called, is +0x18C bit 18
// set (the game's step then skips the thread), and when does the hook clear? Marluxia's 670 thread never made a call.
std::uintptr_t g_probeThread = 0;
std::uint32_t g_probeCalls = 0, g_probeSkips = 0, g_probeLogs = 0;

// `owner` is read before the held step: the step can end the hook, and the thread's +0x60 is then no actor (L2392).
void HeldStepProbe(std::uintptr_t actor, std::uintptr_t thread, std::uintptr_t owner, std::uint32_t flags,
                   std::uint8_t result) {
    if (thread != g_probeThread) g_probeThread = thread, g_probeCalls = g_probeSkips = 0;
    ++g_probeCalls;
    if (flags >> 18 & 1) ++g_probeSkips;
    std::uintptr_t after = 0;
    ReadAny(actor + game::kActorHook, &after);
    if (g_probeLogs >= 60 || (g_probeCalls != 1 && g_probeCalls % 60 && after == thread)) return;
    ++g_probeLogs;
    Log("puppet: held step on the copy (TODO 1.288): thread %llX of %.32s, call %u, +0x18C %08X (bit 18 set on %u "
        "calls), result %u, hook after: %s", static_cast<unsigned long long>(thread), owner ? ModelOf(owner) : "?",
        g_probeCalls, flags, g_probeSkips, result, after == thread ? "same" : after ? "another" : "cleared");
}

std::uint8_t __fastcall HookHeldStep(std::uintptr_t actor) {
    bool trace = false;
    std::uintptr_t probe = 0;  // host: the hook's thread on the copy (HeldStepProbe)
    std::uintptr_t probeOwner = 0;  // read while `probe` is still the copy's hook
    std::uint32_t probeFlags = 0;
    float hostStick = 0.0f;  // the held copy's speed as our update left it (our stick, through the gate)
    __try {
        bool copy = actor && actor == g_clone;
        bool ours = actor && !copy && actor == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
        // Before any thread runs, and before the guard below can end one: the movement its script reads (TODO 1.359).
        if (ours) GrabSyncRideSteerOurs(actor);
        if (copy && AvatarLinkIsHost() && CopyHeldByScript(actor)) {
            std::uint32_t flags = 0, ko = 0;
            ReadAny(actor + game::kActorMove + 12, &hostStick);
            trace = true;
            if (ReadAny(actor + game::kActorMotionFlags, &flags) && (flags & game::kKeepsMovement) &&
                ReadAny(actor + game::kActorFlags, &ko) && !(ko & game::kFlagKo))
                HeldSteer(actor);
        } else if (copy) {
            CopyOwnMovement(actor);  // TODO 1.246
        }
        std::uintptr_t thread =
            copy || ours ? *reinterpret_cast<const volatile std::uintptr_t*>(actor + game::kActorHook) : 0;
        if (thread && copy && AvatarLinkIsHost()) {
            probe = thread;
            probeFlags = *reinterpret_cast<const std::uint32_t*>(actor + game::kActorMotionFlags);
            ReadAny(thread + game::kThreadOwner, &probeOwner);
        }
        if (thread && !AvatarLinkIsHost()) {
            std::uintptr_t owner = *reinterpret_cast<const std::uintptr_t*>(thread + game::kThreadOwner);
            bool hostRuns = owner && WorldSyncSkipsBrain(owner);
            bool end = hostRuns && (copy ? g_copyHookGuard : g_ownHookGuard);
            std::uintptr_t& seen = copy ? g_copyHookSeen : g_ownHookSeen;
            if (thread != seen && g_copyHookLogs < 100) {
                ++g_copyHookLogs;
                Log("puppet: a script thread of %.32s (exe+0x%llX) holds %s in our game: %s",
                    owner ? ModelOf(owner) : "nobody", static_cast<unsigned long long>(owner ? owner - ExeBase() : 0),
                    copy ? "the host's Sora copy" : "our own Sora",
                    end        ? "ended without running (the host's game runs that enemy and its scene)"
                    : hostRuns ? (copy ? "runs (KH2COOP_COPY_HOOK_GUARD=0)" : "runs (KH2COOP_OWN_HOOK_GUARD=0)")
                               : "runs (not an enemy the host's game runs)");
            }
            seen = thread;
            if (end) {
                ++g_copyHooksEnded;
                reinterpret_cast<PFN_Void1>(ExeBase() + game::kReleaseHook)(reinterpret_cast<void*>(actor));
                return 1;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    CountCopyStep(actor, 2);
    std::uint8_t result = g_realHeldStep(actor);
    if (probe) HeldStepProbe(actor, probe, probeOwner, probeFlags, result);
    if (trace) GrabSyncRideTrace(actor, hostStick);
    return result;
}

std::uintptr_t g_bodyWatch = 0;
const char* g_bodyWatchModel = nullptr;
int g_bodyWatchForm = -1;
std::uint32_t g_bodyWatchLogs = 0;

void WatchBody() {
    if (g_bodyWatchLogs >= 300) return;
    __try {
        std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
        const char* model = sora ? ModelOf(sora) : nullptr;
        int form = PuppetDriveForm();
        if (sora == g_bodyWatch && model == g_bodyWatchModel && form == g_bodyWatchForm) return;
        ++g_bodyWatchLogs;
        Log("forms: our Sora is now exe+0x%llX (%.32s), form %d (was exe+0x%llX, %.32s, form %d)",
            static_cast<unsigned long long>(sora ? sora - ExeBase() : 0), model ? model : "-", form,
            static_cast<unsigned long long>(g_bodyWatch ? g_bodyWatch - ExeBase() : 0),
            g_bodyWatchModel ? g_bodyWatchModel : "-", g_bodyWatchForm);
        g_bodyWatch = sora;
        g_bodyWatchModel = model;
        g_bodyWatchForm = form;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Sora's item motion (9) uses the item at one of its frame triggers: exe+0x40DD70 -> exe+0x3F6790(actor)
// reads the actor's pending item (+0xDA8 item id, +0xDAA, +0xDAC target) and builds the item-use record
// (only caller: exe+0x40DFEA). The copy only shows the other player's item use (their game applies it), so
// on the copy this does nothing, and motion 9 can play on it (it was left out because "9 crashed a Sora
// clone in Volpestyle's tests"; user 2026-10-06: the friend's item use didn't show on the copy).
constexpr std::uintptr_t kItemTrigger = 0x3F6790;
constexpr std::uint8_t kItemTriggerBytes[] = {0x40, 0x56, 0x48, 0x83, 0xEC, 0x20, 0x44, 0x0F, 0xB7, 0x81, 0xAA, 0x0D};
PFN_Void1 g_realItemTrigger = nullptr;
std::uint32_t g_copyItemTriggers = 0;

// Same for a companion the friend's game mirrors from the host (world_sync.cpp): it plays the host's motions
// with its own AI off, so its pending item is stale. User test 2026-10-06 23:15:32: the host's Auron used a
// potion, the friend's Auron played the item motion, its record named an item with no table row (exe+0x3E39A0
// -> null) and the friend's game crashed at exe+0x3F6C94. The host's game applies (and forwards) those heals.
//
// Anyone else's pending item goes through only when it has a row in the item table: the record waits 30 frames,
// then exe+0x3F6B30 reads the row (exe+0x3E39A0) unchecked (crash at exe+0x3F6C2C for one target, exe+0x3F6C94
// for the whole party; bench 2026-10-13 with KH2COOP_TEST_BAD_ITEM=1 KH2COOP_ITEM_GUARD=0). The check before it
// (exe+0x3D7E50) only takes the item from the user's item slots when actor+0xDAA != 0 and actor+0x6C8 bit 22 is
// clear. TODO 1.46 (bench 2026-10-10, session 21, the same crash): a companion world sync had just handed back to
// its own AI (0.5 s before = the record's wait), likely still in a mirrored item motion with the stale item. Same lookup as exe+0x3E39A0 (item table: see kItemTable).
bool ItemHasRow(std::uint16_t id) {
    __try {
        auto table = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + kItemTable);
        if (!table) return false;
        int count = *reinterpret_cast<const int*>(table + 4);
        for (int i = 0; i < count && i < 4096; ++i)
            if (*reinterpret_cast<const std::uint16_t*>(table + 8 + static_cast<std::uintptr_t>(i) * 0x18) == id)
                return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

std::uint32_t g_badItemTriggers = 0;
// Test settings (bench only): KH2COOP_TEST_BAD_ITEM=1 gives our Sora's next item use an item with no row, once;
// KH2COOP_ITEM_GUARD=0 lets it through (to see the crash the guard prevents).
bool g_testBadItem = false, g_itemGuard = true;
// Research setting (KH2COOP_TEST_COPY_TEAM=N, TODO 1.30 effect pool): the copy's team held at N every frame
// (0 = untouchable lead), to see whether enemy hits on it are what fills the effect pool in Final Xemnas.
int g_testCopyTeam = -1;

void __fastcall HookItemTrigger(void* actor) {
    auto a = reinterpret_cast<std::uintptr_t>(actor);
    bool copy = IsTheCopy(a);
    if (copy || WorldSyncSkipAi(a)) {
        if (g_copyItemTriggers++ < 10)
            Log("puppet: %s item motion reached its item trigger: skipped", copy ? "the Sora copy's" : "a mirrored companion's");
        return;
    }
    if (g_testBadItem && a == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead)) {
        g_testBadItem = false;
        Log("puppet: TEST: our Sora's item use gets item 0x7FFF (no row), +0xDAA 0 (no item-slot check)");
        *reinterpret_cast<std::uint16_t*>(a + 0xDA8) = 0x7FFF;
        *reinterpret_cast<std::uint16_t*>(a + 0xDAA) = 0;  // exe+0x3D7E50 lets it through without the slot check
    }
    std::uint16_t item = *reinterpret_cast<const std::uint16_t*>(a + 0xDA8);
    if (g_itemGuard && !ItemHasRow(item)) {
        if (g_badItemTriggers++ < 10)
            Log("puppet: actor exe+0x%llX (%s) reached its item trigger with item %u, which has no item table row: "
                "skipped (it would crash at exe+0x3F6C2C / 0x3F6C94)",
                static_cast<unsigned long long>(a - ExeBase()), WhoIs(a), item);
        return;
    }
    g_realItemTrigger(actor);
}

// A spell's cast motion (Blizzard 59...) has a frame trigger (type 0x11 in exe+0x40DD70) where the spell goes
// out: exe+0x40E1AF reads the actor's cast record *(actor+0xDA0) and, when set, calls exe+0x3C6150(record),
// which looks up the record's object handles (+0, +4) and uses the second one unchecked. The copy's record is
// left over (from the spells it used to start with our commands, HookRunCommand) and can name an object that's gone:
// friend crash 2026-10-07 20:53:02 at exe+0x3C6161 (lookup -1) when the host's Blizzard played on the copy.
// The real spell runs in its owner's game, so on the copy (and a companion mirroring the host's) this step
// does nothing. Anyone else's record goes through only when the handle the game uses unchecked is live.
constexpr std::uintptr_t kSpellTrigger = 0x3C6150;
constexpr std::uint8_t kSpellTriggerBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x8B, 0x49, 0x04};
PFN_Void1 g_realSpellTrigger = nullptr;
std::uint32_t g_copySpellTriggers = 0, g_badSpellRecords = 0;

// The game's handle lookup (exe+0x4AD270 -> 0x4AD3F0) ignores bit 31: 0 -> null, else base table slot.
bool GameHandleLive(std::uint32_t h) { return h && HandleBase(h); }

void __fastcall HookSpellTrigger(void* record) {
    std::uintptr_t a = g_updatingActor;
    bool copy = IsTheCopy(a);
    // The other player's spell, cast on the copy by motion_mirror.cpp: it goes out once, while its script runs.
    if (copy && MotionMirrorCastTrigger(a, reinterpret_cast<std::uintptr_t>(record))) {
        g_realSpellTrigger(record);
        return;
    }
    if (copy || WorldSyncSkipAi(a)) {
        if (g_copySpellTriggers++ < 10)
            Log("puppet: %s spell reached its cast trigger: skipped", copy ? "the Sora copy's" : "a mirrored companion's");
        return;
    }
    __try {
        std::uint32_t second = reinterpret_cast<const std::uint32_t*>(record)[1];
        if (!GameHandleLive(second)) {
            if (g_badSpellRecords++ < 10)
                Log("puppet: %s's spell record names a missing object (handle 0x%08X): cast trigger skipped",
                    WhoIs(a), second);
            return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    g_realSpellTrigger(record);
}

// Object table type (kObjType) of object `id`, or -1 if it has no row.
int ObjectType(std::uint32_t id) {
    std::uintptr_t table = ExeBase() + game::kObjTable;
    auto count = *reinterpret_cast<const std::uint32_t*>(table + 4);
    if (*reinterpret_cast<const std::uint32_t*>(table) != 3 || count > 8192) return -1;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uintptr_t row = table + 8 + i * kObjRow;
        if (*reinterpret_cast<const std::uint32_t*>(row) == id) return *reinterpret_cast<const std::uint8_t*>(row + kObjType);
    }
    return -1;
}

// exe+0x3C2FC0(object id, ...) builds an AI party member (its ctor exe+0x1B06E0 picks the AI by the member's
// kind; a player-class object has none, and the ctor then reads a null AI object at exe+0x1CCCF6). When
// Mickey's rescue ends, exe+0x400440 rebuilds the party members from the party table, where one entry was
// our playable copy (the old copy in Donald's slot): host crash 2026-10-07 21:04:32, 4 s after the Mickey revive.
// exe+0x4008B0 rebuilds one member the same way. Both handle "no actor", so from those a player-class
// object isn't built: the copy, which stays in the room through the rescue, carries on as it is.
constexpr std::uintptr_t kBuildMember = 0x3C2FC0;
constexpr std::uint8_t kBuildMemberBytes[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x55, 0x48, 0x8D, 0x68, 0xA9};
constexpr std::uint32_t kRebuildReturns[] = {0x400551, 0x40093F};  // after the calls in 0x400440, 0x4008B0
using PFN_BuildMember = std::uintptr_t(__fastcall*)(int objectId, void* where, float a, float b, float c);
PFN_BuildMember g_realBuildMember = nullptr;
std::uint32_t g_buildLogs = 0;

std::uintptr_t __fastcall HookBuildMember(int objectId, void* where, float a, float b, float c) {
    auto rva = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase());
    bool rebuild = rva == kRebuildReturns[0] || rva == kRebuildReturns[1];
    int type = -1;
    __try {
        type = ObjectType(static_cast<std::uint32_t>(objectId) & 0xFFFF);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    bool skip = rebuild && type == 0;
    if (skip || g_buildLogs < 20) {
        ++g_buildLogs;
        Log("party: build member object %d (type %d) from exe+0x%X%s", objectId & 0xFFFF, type, rva,
            skip ? ": a player-class member (our copy's party entry): not built" : "");
    }
    if (skip) return 0;
    return g_realBuildMember(objectId, where, a, b, c);
}

// Called with the current player (list head) while in a room: remembers the previous one.
void NotePlayer(std::uintptr_t sora) {
    if (sora == g_lastPlayer) return;
    if (g_lastPlayer) {
        bool known = false;
        for (int i = 0; i < g_exPlayerCount; ++i) known = known || g_exPlayers[i] == g_lastPlayer;
        if (!known && g_exPlayerCount < kMaxExPlayers) g_exPlayers[g_exPlayerCount++] = g_lastPlayer;
        static int logged = 0;
        if (logged++ < 50)
            Log("puppet: the player switched actors (exe+0x%llX -> exe+0x%llX, Drive Form or Mickey?): the old one "
                "can't be the Sora copy",
                static_cast<unsigned long long>(g_lastPlayer - ExeBase()),
                static_cast<unsigned long long>(sora - ExeBase()));
    }
    g_lastPlayer = sora;
}

bool WasPlayer(std::uintptr_t a) {
    for (int i = 0; i < g_exPlayerCount; ++i)
        if (g_exPlayers[i] == a) return true;
    return false;
}

// The game does an actor before what is attached to it and waits for that without end, so one that leaves with something still
// attached freezes the game (TODO 1.468: Mickey's rescue sent an ally away while the Blizzard Lord's ice held it). Two waits:
// - in the frame it leaves, for its pose (exe+0x3BEEC0): not for one that is leaving too, one with its own mesh, or one with
//   attach flag 1, which the game drops in its own step;
// - once it is off the actor list, for its update (exe+0x3BF5E0): for anything still on it.
// So those come off here, before their own update in this frame. One with no HP of its own (the ice) leaves too, as its script
// would end it (exe+0x42C810); an enemy or a weapon only lets go.
void FreeRidersOfGone(std::uintptr_t actor) {
    const std::uint32_t state = ReadAt<std::uint32_t>(actor + game::kActorState);
    if (!(state & game::kActorGone)) return;
    std::uintptr_t node = ReadAt<std::uintptr_t>(actor + game::kActorRiders);
    for (int i = 0; node && i < 16; ++i) {
        const std::uintptr_t rider = node - game::kRiderNode;
        std::uint32_t parent = 0, next = 0;
        if (!ReadAny(rider + game::kActorParent, &parent) || DecodeHandle(parent) != actor || !ReadAny(node + game::kRiderNext, &next))
            return;
        node = DecodeHandle(next);  // before the detach, which clears it
        const bool stays = live::ActorValid(rider);
        auto& flags = *reinterpret_cast<std::uint32_t*>(rider + game::kActorFlags);
        const bool dropped = ReadAt<std::uint16_t>(rider + game::kAttachFlags) & 1 && !(flags & game::kActorNoThink);
        if (!(state & game::kActorDeleted) && (!stays || dropped || ReadAt<std::uintptr_t>(rider + game::kActorMesh))) continue;
        const char* model = ModelOf(rider);
        const bool leaves = stays && *model != 'W' && !ReadAt<std::uintptr_t>(rider + game::kActorStats);  // W_: a weapon
        Log("puppet: %.24s left with %.24s still attached: taken off%s (TODO 1.468)", ModelOf(actor), model,
            leaves ? ", and it leaves too" : "");
        GrabSyncDetach(rider);
        if (!leaves) continue;
        *reinterpret_cast<float*>(rider + game::kActorFade) = 0.0f;
        *reinterpret_cast<float*>(rider + game::kActorFade + 4) = 0.0f;
        flags |= game::kActorLeaving;
    }
}

void __fastcall HookPerEntityUpdate(void* actor) {
    std::uintptr_t outer = g_updatingActor;
    g_updatingActor = reinterpret_cast<std::uintptr_t>(actor);
    // An enemy far from our Sora and closer to the copy sees the copy as the player (aggro.cpp, TODO 1.4).
    auto player = reinterpret_cast<std::uintptr_t*>(ExeBase() + game::kPlayerPtr);
    std::uintptr_t swapTo = AggroPlayerSwapFor(reinterpret_cast<std::uintptr_t>(actor)), swapped = 0;
    bool outerSwap = g_swapActive;
    if (swapTo) {
        swapped = *player;
        *player = swapTo;
        if (!outerSwap) g_swapFrom = swapped, g_swapThread = GetCurrentThreadId();
        g_swapActive = true;
    }
    __try {
        SpawnStepBeforeUpdate(reinterpret_cast<std::uintptr_t>(actor));
        DownedBeforeUpdate(reinterpret_cast<std::uintptr_t>(actor));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_realPerEntityUpdate(actor);
    g_swapActive = outerSwap;
    if (!outerSwap) g_swapFrom = 0;  // the kill grant hook never puts back a past frame's actor
    if (swapTo && *player == swapTo) *player = swapped;
    g_updatingActor = outer;
    auto a = reinterpret_cast<std::uintptr_t>(actor);
    CountCopyStep(a, 0);
    ++g_updatesThisFrame;
    __try {
        FreeRidersOfGone(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (g_enabled) {
        __try {
            std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
            bool inField = *reinterpret_cast<const volatile std::uint8_t*>(ExeBase() + game::kInField) != 0;
            if (inField && sora) NotePlayer(sora);
            bool candidate = a != sora && inField && IsPlayerClass(a);
            if (candidate && IsSceneActor(a)) {
                static std::uintptr_t logged[16];  // each one logged once
                bool known = false;
                for (std::uint32_t i = 0; i < g_sceneActorLogs; ++i) known = known || logged[i] == a;
                if (!known && g_sceneActorLogs < 16) {
                    logged[g_sceneActorLogs++] = a;
                    Log("puppet: actor exe+0x%llX is a cutscene actor: not the copy",
                        static_cast<unsigned long long>(a - ExeBase()));
                }
                candidate = false;
            }
            if (candidate && WasPlayer(a)) {
                static std::uintptr_t lastSkipped = 0;
                if (a != lastSkipped)
                    Log("puppet: actor exe+0x%llX was the player earlier in this room (old form body?): not the copy",
                        static_cast<unsigned long long>(a - ExeBase()));
                lastSkipped = a;
                candidate = false;
            }
            if (candidate) {
                // The copy found first stays the copy while the game still updates it; any other
                // candidate only takes over once it's gone.
                if (a != g_clone && g_clone && g_otherCandidateLogs < 10) {
                    ++g_otherCandidateLogs;
                    Log("puppet: another player-class actor exe+0x%llX ignored: the Sora copy stays exe+0x%llX",
                        static_cast<unsigned long long>(a - ExeBase()),
                        static_cast<unsigned long long>(g_clone - ExeBase()));
                }
                if (a == g_clone || !g_cloneSeen) {
                    g_cloneSeen = a;
                    g_cloneSeenHeld = live::TakeSeen(a);  // in its own update: live, no list walk
                }
                g_cloneFrame = g_frame;
                g_cloneRoom = *reinterpret_cast<const volatile std::uint16_t*>(ExeBase() + game::kNow);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    // Both players standing: no push between them. On the very same spot each game pushed its own Sora away from the other's
    // place of a moment ago, and both slid across the room (issue 12, TODO 1.559; the ships did too, F1756). After the copy's
    // own step, which clears the bit; a player who walks is pushed as before.
    if (g_active && a == g_clone && g_pose.motion == 0) {
        std::uintptr_t sora = 0;
        std::int32_t motion = -1;
        std::uint32_t flags = 0;
        if (ReadAny(ExeBase() + game::kListHead, &sora) && sora && ReadAny(sora + game::kActorMotion, &motion) && motion == 0 &&
            ReadAny(a + game::kActorFlags, &flags))
            *reinterpret_cast<std::uint32_t*>(a + game::kActorFlags) = flags | game::kFlagTeleported;
    }
    if (g_targetScan) {
        __try {
            if (g_frame % 15 == 0 && *reinterpret_cast<const std::uint32_t*>(a + game::kActorTeam) == 2) ScanEnemy(a);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    __try {
        if (WatchOnCopy() ? (g_active && a == g_actor) : *reinterpret_cast<const std::uint32_t*>(a + game::kActorTeam) == 2)
            WatchOnEnemyUpdate(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    __try {
        WorldSyncAfterUpdate(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    __try {
        DownedAfterUpdate(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    __try {
        StandInAfterUpdate(a);  // the other player's World Map ship
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    __try {
        MickeyAfterUpdate(a);
        SummonSyncAfterUpdate(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    __try {
        GrabSyncAfterUpdate(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (g_debugWho >= 0) {
        __try {
            std::uintptr_t exe = ExeBase();
            std::uintptr_t target = g_debugWho == 0   ? *reinterpret_cast<const std::uintptr_t*>(exe + game::kListHead)
                                    : g_debugWho == 3 ? g_clone
                                    : g_debugWho == 5 ? MickeyOurStandIn()
                                    : g_debugWho == 4 ? 0
                                                      : *reinterpret_cast<const std::uintptr_t*>(exe + game::kFriendSlots + 8 * (g_debugWho - 1));
            // who 4 (crown research): every Sora actor of the running cutscene (actor table *(exe+0xB653E0),
            // 0x60 rows of 40 bytes {object, id, handle}), each once, for 30 frames
            if (g_debugWho == 4 && a && IsSceneActor(a)) {
                auto rows = *reinterpret_cast<const std::uint8_t* const*>(exe + game::kSceneActors);
                for (int i = 0; rows && i < 0x60 && !target; ++i) {
                    int object = *reinterpret_cast<const std::int32_t*>(rows + 40 * i);
                    bool sora = object == 571 || object == 572 || object == 1729 || object == 1757 || object == 84 ||
                                object == 264;
                    if (sora && DecodeHandle(*reinterpret_cast<const std::uint32_t*>(rows + 40 * i + 8)) == a) target = a;
                }
                for (int i = 0; i < g_debugDone && target; ++i)
                    if (g_debugDoneActors[i] == a) target = 0;
                if (target && g_debugDone < 8) g_debugDoneActors[g_debugDone++] = a;
            }
            if (a && a == target) {
                if (g_debugAmount & 0x40000000) {
                    // crown research (TODO 3.13): value 0xFFFF = the game's own crown pick exe+0x3A9E20(actor)
                    // (Proofs owned -> A4/9A/9B/9C), else the setter it ends in, exe+0x3CD8A0(actor, value)
                    int value = g_debugAmount & 0xFFFF;
                    auto parts = *reinterpret_cast<const std::uintptr_t*>(a + 0x7B0);
                    int listed = 0;
                    for (auto p = parts ? *reinterpret_cast<const std::uintptr_t*>(parts + 0x68) : 0; p && listed < 64;
                         p = reinterpret_cast<std::uintptr_t (*)(std::uintptr_t)>(exe + 0x1C13B0)(p))
                        Log("debug: crown: %s part list #%d = %p (vtable exe+0x%llX, +0x288 %p)", WhoIs(a), listed++,
                            reinterpret_cast<void*>(p), static_cast<unsigned long long>(*reinterpret_cast<const std::uintptr_t*>(p) - exe),
                            *reinterpret_cast<void* const*>(p + 0x288));
                    if (value == 0xFFFF)
                        reinterpret_cast<void (*)(std::uintptr_t)>(exe + game::kCrownPick)(a);
                    else
                        reinterpret_cast<void (*)(std::uintptr_t, int)>(exe + game::kTexAnimSet)(a, value);
                    Log("debug: crown: %s set %s 0x%X (actor+0x7B0 = %p, %d part(s))", WhoIs(a),
                        value == 0xFFFF ? "by the game's pick, not" : "to", value, reinterpret_cast<void*>(parts), listed);
                } else if (g_debugAmount < 0) {  // motion command: amount = -(motion + 1)
                    PuppetSetMotion(a, -g_debugAmount - 1);
                    Log("debug: %s motion set to %d -> now %d", WhoIs(a), -g_debugAmount - 1,
                        *reinterpret_cast<const std::int32_t*>(a + 0x180));
                } else {
                    // Through our own hook, exactly like an enemy's hit (downed rule, copy forwarding...).
                    int hp = HookApplyStatDelta(actor, -g_debugAmount, 0, 0);
                    Log("debug: %s takes %d damage like an enemy hit -> HP %d", WhoIs(a), g_debugAmount, hp);
                }
                if (g_debugWho != 4) g_debugWho = -1;
            }
            if (g_debugWho == 4 && g_frame - g_debugSetFrame > 30) g_debugWho = -1;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_debugWho = -1;
        }
    }
    if (g_pendingCount > 0) {
        __try {
            if (a == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead)) {
                std::uint64_t now = GetTickCount64(), wait = static_cast<std::uint64_t>(AvatarLinkInterpMs());
                int kept = 0;
                bool staggers = false;  // one of these just queued a stagger: the next hit finds our Sora in it (Once More)
                for (int i = 0; i < g_pendingCount; ++i) {
                    // Not yet: our copy of the host's enemy reaches this hit on our screen after the playback delay.
                    if (now - g_pendingArrived[i] < wait) {
                        g_pendingDamage[kept] = g_pendingDamage[i];
                        g_pendingReact[kept] = g_pendingReact[i];
                        g_pendingInfo[kept] = g_pendingInfo[i];
                        g_pendingShape[kept] = g_pendingShape[i];
                        g_pendingArrived[kept] = g_pendingArrived[i];
                        g_pendingMark[kept] = g_pendingMark[i];
                        ++kept;
                        continue;
                    }
                    // Our RC press came first (F871): the host's game hit our copy before it knew of the press.
                    if (ReactionSyncOurUseWaits(g_pendingMark[i])) {
                        Log("peer's hit ignored (-%d): our RC press came before it reached us", g_pendingDamage[i]);
                        continue;
                    }
                    if (ReactionSyncOurUseWaits())
                        Log("peer's hit (-%d) kept after our RC press: the host's game ran our press #%u before it "
                            "(TODO 1.395)", g_pendingDamage[i], g_pendingMark[i]);
                    // A hit on the host's stand-in Mickey is for our Mickey, the list head while he is out (TODO 1.116);
                    // one on the copy is for our Sora. Each only reaches its own.
                    bool onMickey = (static_cast<std::uint32_t>(g_pendingInfo[i]) & kHitInfoOnMickey) != 0;
                    if (onMickey != (MickeyRescueSora() != 0)) {
                        Log("peer's hit ignored (-%d): %s", g_pendingDamage[i],
                            onMickey ? "for our Mickey, who isn't out" : "for our Sora while our Mickey is out");
                        continue;
                    }
                    if (onMickey) {
                        std::uintptr_t stats = *reinterpret_cast<const std::uintptr_t*>(a + game::kActorStats);
                        if (!stats || *reinterpret_cast<const int*>(stats) <= 0) {
                            Log("peer's hit ignored (-%d): our Mickey has no HP left", g_pendingDamage[i]);
                            continue;
                        }
                    }
                    // Sora's stat slot HP (exe+0x2A23598). A hit that arrives after he went
                    // down (two-PC test 21:41:49) would hit a Sora in his Game Over.
                    if (!onMickey && *reinterpret_cast<const volatile std::uint32_t*>(ExeBase() + game::kSoraSlot) == 0) {
                        Log("peer's hit ignored (-%d): our Sora is already down", g_pendingDamage[i]);
                        continue;
                    }
                    // Our own rules first, also in god mode (the bench sees a protected hit dropped).
                    // The note of our own game's hit of the same attack, if any (Once More, see OwnHitNote).
                    int reactionBefore = -1;
                    int keptNotes = 0;
                    for (int n = 0; n < g_ownHitNoteCount; ++n) {
                        const OwnHitNote& note = g_ownHitNotes[n];
                        if (note.ms + kOwnHitBeforeMs < g_pendingArrived[i]) continue;  // too old: another attack
                        if (reactionBefore < 0 && note.ms <= now) {
                            reactionBefore = note.inReaction ? 1 : 0;
                            continue;
                        }
                        g_ownHitNotes[keptNotes++] = note;
                    }
                    g_ownHitNoteCount = keptNotes;
                    if (reactionBefore < 0 && staggers) reactionBefore = 1;
                    char why[320];
                    int damage = OurHitRules(a, g_pendingDamage[i], static_cast<std::uint32_t>(g_pendingInfo[i]),
                                             reactionBefore, why, sizeof(why));
                    if (why[0]) Log("the peer's hit (-%d) on our Sora: %s", g_pendingDamage[i], why);
                    if (damage < 0) continue;
                    if (g_pendingInfo[i] & static_cast<int>(kHitInfoLeavesOne)) {
                        const int hpNow = static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot));
                        if (!onMickey && damage >= hpNow) damage = hpNow - 1;
                        if (damage <= 0) continue;
                    }
                    g_pendingDamage[i] = damage;
                    // Mickey flinches like Sora: the replay's reaction (exe+0x3D2FE0) is the game's general one, and a
                    // real hit on a real Mickey plays it too (his motion 12, bench `mickey_real`).
                    QueueReaction(damage, static_cast<std::uint32_t>(g_pendingInfo[i]), g_pendingShape[i],
                                  g_pendingMark[i]);
                    staggers |= (g_pendingInfo[i] & 0xFF00) != 0;
                    if (!damage) continue;  // our own game's hit no longer plays that stagger (TODO 1.495)
                    int hp = 0;
                    if (GodHit(actor, g_pendingReact[i], &hp, g_pendingDamage[i])) {
                        Log("the peer's hit (-%d) on our Sora: god mode, HP %d", g_pendingDamage[i], hp);
                        continue;
                    }
                    // The downed rule is our Sora's: Mickey's last HP is the game's own (he leaves, exe+0x416030).
                    if (!onMickey && DownedInterceptDamage(a, -g_pendingDamage[i], g_pendingReact[i], &hp)) {
                        Log("the peer's hit (-%d) on our Sora went through the downed rule -> HP %d", g_pendingDamage[i], hp);
                        continue;
                    }
                    // Through the player's own HP change, for the Drive and MP Rage a hit gives (TODO 1.400)
                    g_hostHit = !onMickey && g_realPlayerDamage;
                    hp = (g_hostHit ? g_realPlayerDamage : g_realApplyStatDelta)(actor, -g_pendingDamage[i], 0,
                                                                                 g_pendingReact[i]);
                    g_hostHit = false;
                    Log("applied the peer's hit to our %s: -%d -> HP %d", onMickey ? "Mickey" : "Sora", g_pendingDamage[i],
                        hp);
                }
                g_pendingCount = kept;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_hostHit = false;
            Log("puppet: exception applying a forwarded hit");
            g_pendingCount = 0;
        }
    }
    if (g_pendingHeals > 0) {
        __try {
            if (a == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead)) {
                for (int i = 0; i < g_pendingHeals; ++i) {
                    int hp = *reinterpret_cast<const volatile int*>(ExeBase() + game::kSoraSlot);
                    int maxHp = *reinterpret_cast<const volatile int*>(ExeBase() + game::kSoraSlot + 4);
                    const char* what =
                        g_pendingHealSource[i] == kHealCure ? "the other player's Cure" : "the other player's item";
                    int info = g_pendingHealInfo[i], item = info & 0xFFFF, mpPct = (info >> 16) & 0xFF, fx = info >> 24;
                    if (item && (fx & kFxOnMe))  // on their Sora: our copy of it (TODO 3.7)
                        Log("%s %d: its sparkle on their Sora (our copy): %s", what, item,
                            ItemFxStart(CloneAlive() ? g_clone : 0, item) ? "made" : "none");
                    if (hp <= 0) {
                        if (g_pendingHealPct[i] > 0 || mpPct > 0) Log("%s ignored: our Sora is already dead", what);
                        continue;
                    }
                    if (item && (fx & kFxOnYou))
                        Log("%s %d: its sparkle on our Sora: %s", what, item, ItemFxStart(a, item) ? "made" : "none");
                    if (mpPct > 0) {  // the game's own MP add (MP Charge holds, L326); never a revive (your pick 2026-11-13)
                        std::uintptr_t block = ExeBase() + game::kSoraSlot;
                        int mp = (*reinterpret_cast<const volatile int*>(block + 0x184) * mpPct + 99) / 100;
                        reinterpret_cast<void(__fastcall*)(std::uintptr_t, int, int)>(ExeBase() + game::kAddMp)(
                            block, mp > 0 ? mp : 1, 0);
                        Log("%s gave our Sora +%d MP -> MP %d", what, mp,
                            *reinterpret_cast<const volatile int*>(block + 0x180));
                    }
                    if (g_pendingHealPct[i] <= 0) continue;
                    int amount = (maxHp * g_pendingHealPct[i] + 99) / 100;
                    if (amount < 1) amount = 1;
                    if (DownedInterceptHeal(a, amount, true, what)) continue;
                    int after = g_realApplyStatDelta(actor, amount, 0, 0);
                    Log("%s healed our Sora: +%d -> HP %d", what, amount, after);
                }
                g_pendingHeals = 0;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("puppet: exception applying a heal from the other player");
            g_pendingHeals = 0;
        }
    }
    if (g_active && a == g_actor) {
        ++g_transforms;
        __try {
            if (!CopyHeldByScript(a)) {
                DriveMotion(a);  // clones run no friend AI, so set motion here
                VariantTrace(a);
                ApplyTransform(a, g_pose);  // after the actor's own update, so ours is final
                StandInCopyPlaced(a);  // its ride, from where it is drawn now
            } else if (GrabSyncCopyPlacesItself()) {  // held, but the friend's game places it (TODO 1.172, 1.359)
                ApplyTransform(a, g_pose);
                StandInCopyPlaced(a);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("puppet: exception writing transform");
        }
    } else if (!g_active && a == g_clone && a != 0 && a != g_removed) {
        __try {
            HoldClone(a);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("puppet: exception holding the Sora copy");
        }
    }
}

// The Sora stat sheet's Drive Form link (TODO 1.102; host crash in your two-PC run 2026-10-21, exe+0x3E84B3). The game
// keeps one stat sheet per character (exe+0x3C04E0), so the Sora copy shares our Sora's (the same +0x5C0). Each Sora
// writes its own form (+0xDE0) into it: the constructor exe+0x3A7A40 (exe+0x3C0620) and the refreshes exe+0x3A9220
// (actor) and exe+0x3A7890 (vtable: self, actor), both exe+0x3C26C0(sheet, form): +0x254 = the handle of that form's
// save record, 0 for no form. The copy is never in a form, so it cleared our Valor's link, and Valor's level-up
// (exe+0x3E8380, on a hit) wrote through the null record. Now the copy's refreshes do only their recalculation
// (exe+0x3D6850), and each frame our Sora's link is set back the game's way if it doesn't match our form (anything
// else that clears it, e.g. the copy built after a Drive). KH2COOP_SORA_SHEET_FIX=0 turns both off.
constexpr std::uintptr_t kSheetRefresh = 0x3A9220;    // (actor)
constexpr std::uint8_t kSheetRefreshBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9};
constexpr std::uintptr_t kSheetRefreshVt = 0x3A7890;  // (self, actor)
constexpr std::uint8_t kSheetRefreshVtBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
                                                 0x8A, 0xC0, 0x05, 0x00, 0x00};
constexpr std::uintptr_t kSheetRecalc = 0x3D6850;     // (actor): the refresh's recalculation of the sheet
constexpr std::uintptr_t kSheetSetForm = 0x3C26C0;    // (sheet, form): +0x254 = handle of the form's record
constexpr std::uintptr_t kSheetFormLink = 0x254;
constexpr std::uintptr_t kFormRecords = game::kSoraRecord + 0xE04;  // form 1's save record; 0x38 bytes each, forms 1-10
using PFN_SheetRefreshVt = void(__fastcall*)(std::uintptr_t self, std::uintptr_t actor);
PFN_Void1 g_realSheetRefresh = nullptr;
PFN_SheetRefreshVt g_realSheetRefreshVt = nullptr;
bool g_sheetFix = true;
std::uint32_t g_copySheetSkips = 0, g_sheetRepairs = 0;

void __fastcall HookSheetRefresh(void* actor) {
    std::uintptr_t a = reinterpret_cast<std::uintptr_t>(actor);
    if (g_sheetFix && a && a == g_clone) {
        ++g_copySheetSkips;
        reinterpret_cast<PFN_Void1>(ExeBase() + kSheetRecalc)(actor);
        return;
    }
    g_realSheetRefresh(actor);
}

void __fastcall HookSheetRefreshVt(std::uintptr_t self, std::uintptr_t actor) {
    if (g_sheetFix && actor && actor == g_clone) {
        ++g_copySheetSkips;
        reinterpret_cast<PFN_Void1>(ExeBase() + kSheetRecalc)(reinterpret_cast<void*>(actor));
        return;
    }
    g_realSheetRefreshVt(self, actor);
}

}  // namespace

void PuppetInit() {
    if (EnvInt("KH2COOP_PUPPET", 1) != 1) return;
    FormLookInit();
    CopyBladeInit();
    CopySheetInit();
    SummonSyncInit();
    bool ok = HookFunction(kPerEntityUpdate, kPerEntityUpdateBytes, sizeof(kPerEntityUpdateBytes),
                           reinterpret_cast<void*>(HookPerEntityUpdate),
                           reinterpret_cast<void**>(&g_realPerEntityUpdate), "PerEntityUpdate") &&
              HookFunction(kFriendAi, kFriendAiBytes, sizeof(kFriendAiBytes), reinterpret_cast<void*>(HookFriendAi),
                           reinterpret_cast<void**>(&g_realFriendAi), "FriendAI") &&
              HookFunction(kMotionChainSet, kMotionChainSetBytes, sizeof(kMotionChainSetBytes),
                           reinterpret_cast<void*>(HookMotionChainSet),
                           reinterpret_cast<void**>(&g_realMotionChainSet), "MotionChainSet");
    if (ok)  // TODO 1.309: the copy's motion variant (optional: without it the copy keeps its own stance's pick)
        HookFunction(game::kFindMotion, kFindMotionBytes, sizeof(kFindMotionBytes), reinterpret_cast<void*>(HookFindMotion),
                     reinterpret_cast<void**>(&g_realFindMotion), "FindMotion (the copy's motion variant)");
    if (ok)
        HookFunction(kLoopSound, kLoopSoundBytes, sizeof(kLoopSoundBytes), reinterpret_cast<void*>(HookLoopSound),
                     reinterpret_cast<void**>(&g_realLoopSound), "a motion's looping sound (none on a cutscene actor)");
    if (ok)
        HookFunction(kApplyStatDelta, kApplyStatDeltaBytes, sizeof(kApplyStatDeltaBytes),
                     reinterpret_cast<void*>(HookApplyStatDelta), reinterpret_cast<void**>(&g_realApplyStatDelta),
                     "ApplyStatDelta (HP log)");
    if (ok && g_realApplyStatDelta)
        HookFunction(kPlayerDamage, kPlayerDamageBytes, sizeof(kPlayerDamageBytes), reinterpret_cast<void*>(HookPlayerDamage),
                     reinterpret_cast<void**>(&g_realPlayerDamage), "player HP change (Drive and MP Rage from a hit)");
    if (ok && g_realApplyStatDelta)
        HookFunction(kApplyHit, kApplyHitBytes, sizeof(kApplyHitBytes), reinterpret_cast<void*>(HookApplyHit),
                     reinterpret_cast<void**>(&g_realApplyHit), "hit apply (raw hits on the copy for its owner)");
    if (ok && g_realApplyStatDelta) {
        HookFunction(kHitSpeed, kHitSpeedBytes, sizeof(kHitSpeedBytes), reinterpret_cast<void*>(HookHitSpeed),
                     reinterpret_cast<void**>(&g_realHitSpeed), "hit knockback speed (the host's for a replayed reaction)");
        HookFunction(kHitPush, kHitPushBytes, sizeof(kHitPushBytes), reinterpret_cast<void*>(HookHitPush),
                     reinterpret_cast<void**>(&g_realHitPush), "hit knockback values (same)");
    }
    g_keepCollision = EnvInt("KH2COOP_PUPPET_COLLIDE", 1) == 1;
    g_forwardHits = g_realApplyStatDelta && EnvInt("KH2COOP_FORWARD_HITS", 1) == 1;
    g_god = g_realApplyStatDelta && EnvInt("KH2COOP_GOD", 0) == 1;
    g_hitCompare = EnvInt("KH2COOP_HIT_COMPARE", 1) == 1;
    g_comboTrace = EnvInt("KH2COOP_COMBO_TRACE", 1) == 1;
    if (g_comboTrace) Log("combo trace: on: our Sora's attack motions and Attack presses are logged (up to %u lines)",
                          kMaxComboLogs);
    g_testBadItem = EnvInt("KH2COOP_TEST_BAD_ITEM", 0) == 1;
    g_testCopyTeam = EnvInt("KH2COOP_TEST_COPY_TEAM", -1);
    g_testAnti = EnvInt("KH2COOP_TEST_ANTI", 0) == 1;
    if (g_testAnti) Log("puppet: TEST setting: every Drive into Valor/Wisdom/Limit/Master rolls Anti at 100%%");
    HookFunction(kFormRoll, kFormRollBytes, sizeof(kFormRollBytes), reinterpret_cast<void*>(HookFormRoll),
                 reinterpret_cast<void**>(&g_realFormRoll), "Drive form roll (Anti Form log)");
    HookFunction(kFormChange, kFormChangeBytes, sizeof(kFormChangeBytes), reinterpret_cast<void*>(HookFormChange),
                 reinterpret_cast<void**>(&g_realFormChange), "form change (log)");
    g_copyHookGuard = EnvInt("KH2COOP_COPY_HOOK_GUARD", 1) == 1;
    g_ownHookGuard = EnvInt("KH2COOP_OWN_HOOK_GUARD", 1) == 1;
    HookFunction(kHeldStep, kHeldStepBytes, sizeof(kHeldStepBytes), reinterpret_cast<void*>(HookHeldStep),
                 reinterpret_cast<void**>(&g_realHeldStep),
                 "held player step (friend: no host enemy's scene on the copy or our Sora)");
    g_ownHitTell = EnvInt("KH2COOP_OWN_HIT_TELL", 0) == 1;
    g_skipEnemyCallbacks = EnvInt("KH2COOP_SKIP_ENEMY_CALLBACKS", 0) & 3;  // the friend's game only (below)
    HookFunction(kActScriptHit, kActScriptHitBytes, sizeof(kActScriptHitBytes), reinterpret_cast<void*>(HookActScriptHit),
                 reinterpret_cast<void**>(&g_realActScriptHit),
                 "act damage callback (friend: not on its copy of a host enemy)");
    HookFunction(kScriptEvent, kScriptEventBytes, sizeof(kScriptEventBytes), reinterpret_cast<void*>(HookScriptEvent),
                 reinterpret_cast<void**>(&g_realScriptEvent),
                 g_ownHitTell ? "script event (counted only: KH2COOP_OWN_HIT_TELL=1)"
                              : "script event (friend: no event 6 from a hit on its copy of a host enemy)");
    g_cleanScripts = EnvInt("KH2COOP_CLEAN_SCRIPTS", 1) == 1;
    HookFunction(kThreadInit, kThreadInitBytes, sizeof(kThreadInitBytes), reinterpret_cast<void*>(HookThreadInit),
                 reinterpret_cast<void**>(&g_realThreadInit), "script memory (friend: starts clean)");
    g_sheetFix = EnvInt("KH2COOP_SORA_SHEET_FIX", 1) == 1;
    if (g_sheetFix) {
        HookFunction(kSheetRefresh, kSheetRefreshBytes, sizeof(kSheetRefreshBytes),
                     reinterpret_cast<void*>(HookSheetRefresh), reinterpret_cast<void**>(&g_realSheetRefresh),
                     "Sora sheet refresh (the copy keeps out of our form link)");
        HookFunction(kSheetRefreshVt, kSheetRefreshVtBytes, sizeof(kSheetRefreshVtBytes),
                     reinterpret_cast<void*>(HookSheetRefreshVt), reinterpret_cast<void**>(&g_realSheetRefreshVt),
                     "Sora sheet refresh 2 (the copy keeps out of our form link)");
    }
    Log("puppet: Sora sheet fix %s", g_sheetFix ? "on: our Drive Form's link in the shared Sora stat sheet is kept"
                                                : "OFF (KH2COOP_SORA_SHEET_FIX=0)");
    if (g_testCopyTeam >= 0) Log("puppet: TEST setting: the Sora copy's team held at %d", g_testCopyTeam);
    if (EnvInt("KH2COOP_TRACE_STAT2", 0) == 1)
        HookFunction(kStatDelta2, kStatDelta2Bytes, sizeof(kStatDelta2Bytes), reinterpret_cast<void*>(HookStatDelta2),
                     reinterpret_cast<void**>(&g_realStatDelta2), "stat change twin (trace)");
    g_itemGuard = EnvInt("KH2COOP_ITEM_GUARD", 1) == 1;
    if (g_testBadItem || !g_itemGuard)
        Log("puppet: TEST settings: bad item %d, item guard %d", g_testBadItem ? 1 : 0, g_itemGuard ? 1 : 0);
    if (g_god) Log("puppet: GOD MODE on (KH2COOP_GOD=1, test setting): hits on the party cost no HP");
    g_enemyGod = g_realApplyStatDelta && EnvInt("KH2COOP_ENEMY_GOD", 0) == 1;
    if (g_enemyGod) Log("puppet: ENEMY GOD MODE on (KH2COOP_ENEMY_GOD=1, test setting): hits on enemies cost no HP");
    g_testOneHit = g_realApplyStatDelta && EnvInt("KH2COOP_TEST_ONE_HIT", 0) == 1;
    if (g_testOneHit) Log("puppet: TEST setting: any damage to an enemy takes all its HP (KH2COOP_TEST_ONE_HIT=1)");
    if (ok && std::memcmp(reinterpret_cast<void*>(ExeBase() + game::kSetMotion), kSetMotionBytes, sizeof(kSetMotionBytes)) == 0) {
        g_setMotion = reinterpret_cast<PFN_SetMotion>(ExeBase() + game::kSetMotion);
        g_enabled = true;
    }
    if (g_enabled && EnvInt("KH2COOP_CLONE_TARGET", 1) == 1) {
        char skip[256] = {};
        EnvStr("KH2COOP_CLONE_TARGET_SKIP", skip, sizeof(skip));
        char* next = nullptr;
        for (char* t = strtok_s(skip, ", ", &next); t && g_skipCount < 16; t = strtok_s(nullptr, ", ", &next))
            g_skipCallers[g_skipCount++] = static_cast<std::uint32_t>(std::strtoul(t, nullptr, 16));
        g_cloneTarget = HookFunction(kGetFriend, kGetFriendBytes, sizeof(kGetFriendBytes),
                                     reinterpret_cast<void*>(HookGetFriend),
                                     reinterpret_cast<void**>(&g_realGetFriend), "GetFriend (clone target)");
    }
    Log("puppet: %s", g_enabled ? "ready; mode: real Sora copy beside the party (extra copy)"
                                : "DISABLED (hook setup failed)");
    if (g_enabled && g_realApplyStatDelta)
        HookFunction(kCmdExecute, kCmdExecuteBytes, sizeof(kCmdExecuteBytes), reinterpret_cast<void*>(HookCmdExecute),
                     reinterpret_cast<void**>(&g_realCmdExecute), "command execute (target = the copy?)");
    if (g_enabled) TargetRowInit();
    if (g_enabled) MenuSoraInit();  // after TargetRowInit: the box's name
    if (g_enabled && g_realApplyStatDelta)
        HookFunction(kItemApply, kItemApplyBytes, sizeof(kItemApplyBytes), reinterpret_cast<void*>(HookItemApply),
                     reinterpret_cast<void**>(&g_realItemApply), "item use (items on the copy heal its owner)");
    if (g_enabled)
        HookFunction(kCmdMenuUpdate, kCmdMenuUpdateBytes, sizeof(kCmdMenuUpdateBytes),
                     reinterpret_cast<void*>(HookCmdMenuUpdate), reinterpret_cast<void**>(&g_realCmdMenuUpdate),
                     "command menu update (Sora's only)");
    if (g_enabled)
        HookFunction(kPlayerCommand, kPlayerCommandBytes, sizeof(kPlayerCommandBytes),
                     reinterpret_cast<void*>(HookPlayerCommand), reinterpret_cast<void**>(&g_realPlayerCommand),
                     "player command (Sora's only, e.g. Limits)");
    if (g_enabled)
        HookFunction(kRunCommand, kRunCommandBytes, sizeof(kRunCommandBytes), reinterpret_cast<void*>(HookRunCommand),
                     reinterpret_cast<void**>(&g_realRunCommand), "command record run (Sora's only, e.g. spells)");
    if (g_enabled)
        HookFunction(kLedgeCheck, kLedgeCheckBytes, sizeof(kLedgeCheckBytes), reinterpret_cast<void*>(HookLedgeCheck),
                     reinterpret_cast<void**>(&g_realLedgeCheck), "ledge grab (not by the copy: our camera went with it)");
    if (g_enabled)
        HookFunction(kPlayerTick, kPlayerTickBytes, sizeof(kPlayerTickBytes), reinterpret_cast<void*>(HookPlayerTick),
                     reinterpret_cast<void**>(&g_realPlayerTick), "player summon check (not on the copy)");
    if (g_enabled)
        g_itemTriggerHooked = HookFunction(kItemTrigger, kItemTriggerBytes, sizeof(kItemTriggerBytes),
                                           reinterpret_cast<void*>(HookItemTrigger),
                                           reinterpret_cast<void**>(&g_realItemTrigger),
                                           "item motion trigger (not on the copy)");
    if (g_enabled)
        HookFunction(kSpellTrigger, kSpellTriggerBytes, sizeof(kSpellTriggerBytes), reinterpret_cast<void*>(HookSpellTrigger),
                     reinterpret_cast<void**>(&g_realSpellTrigger), "spell cast trigger (not on the copy)");
    if (g_enabled)
        HookFunction(kBuildMember, kBuildMemberBytes, sizeof(kBuildMemberBytes), reinterpret_cast<void*>(HookBuildMember),
                     reinterpret_cast<void**>(&g_realBuildMember), "party member build (not the copy's entry)");
    if (g_enabled)
        HookFunction(kRemovePlayerA, kRemovePlayerBytes, sizeof(kRemovePlayerBytes),
                     reinterpret_cast<void*>(HookRemovePlayerA), reinterpret_cast<void**>(&g_realRemovePlayerA),
                     "player removal (not the player's cleanup for a removed copy)");
    if (g_enabled)
        HookFunction(kRemovePlayerB, kRemovePlayerBytes, sizeof(kRemovePlayerBytes),
                     reinterpret_cast<void*>(HookRemovePlayerB), reinterpret_cast<void**>(&g_realRemovePlayerB),
                     "player removal method (same)");
    g_targetScan = EnvInt("KH2COOP_TARGET_SCAN", 0) == 1;
    if (g_cloneTarget) Log("puppet: clone target experiment on (%d extra callers skipped)", g_skipCount);
}

void PuppetOnPeerHit(int damage, int react, int info, const HitShape& shape, std::uint32_t mark) {
    if (!g_forwardHits || damage <= 0) return;
    if (g_pendingCount < kMaxPendingHits) {
        g_pendingDamage[g_pendingCount] = damage;
        g_pendingReact[g_pendingCount] = react;
        g_pendingInfo[g_pendingCount] = info;
        g_pendingShape[g_pendingCount] = shape;
        g_pendingArrived[g_pendingCount] = GetTickCount64();
        g_pendingMark[g_pendingCount] = mark;
        ++g_pendingCount;
    }
}

void PuppetOnPeerHeal(int percent, int source, int info) {
    if (!g_realApplyStatDelta || (percent <= 0 && info == 0)) return;
    if (g_pendingHeals < kMaxPendingHeals) {
        g_pendingHealPct[g_pendingHeals] = percent;
        g_pendingHealSource[g_pendingHeals] = source;
        g_pendingHealInfo[g_pendingHeals] = info;
        ++g_pendingHeals;
    }
}

void PuppetOnPeerPose(const PeerPose& pose) {
    g_pose = pose;
    g_poseFrame = g_frame;
}

void PuppetDebugDamage(int who, int amount) {
    if (!g_realApplyStatDelta || who < 0 || who > 5 || amount == 0) return;
    if (who == 4 && !(amount & 0x40000000)) return;  // scene Soras: crown research only
    g_debugWho = who;
    g_debugAmount = amount;
    g_debugDone = 0;
    g_debugSetFrame = g_frame;
}

std::uintptr_t PuppetDebugSparkle() {
    std::uintptr_t player = 0, rec = 0, owner = 0, fx = 0;
    if (!ReadAny(ExeBase() + game::kPlayerPtr, &player) || !ItemFxStart(player, 1)) return 0;  // item 1: a Potion's sparkle
    if (!ReadAny(ExeBase() + game::kSystemFx + 0x18, &rec) || !rec || !ReadAny(rec + 0x50, &owner) || owner != player ||
        !ReadAny(rec + 0x40, &fx))
        return 0;  // the newest record isn't ours (L325)
    return fx;
}

void PuppetDebugLowHp(int hp) {
    g_godSoraHp = hp > 0 ? hp : 0;
    if (g_godSoraHp)
        Log("debug: low-HP hold on: god mode leaves our Sora at HP %d after a hit%s", g_godSoraHp,
            g_god ? "" : " (no effect: KH2COOP_GOD is off)");
    else
        Log("debug: low-HP hold off");
}

void PuppetDebugKnock(int amount) {  // the reaction | its push << 8 (0: 12)
    std::uintptr_t sora = 0;
    if (!ReadAny(ExeBase() + game::kListHead, &sora) || !sora || !PuppetIsFieldPlayer(sora)) return;
    const std::uint8_t attack[0x30] = {};
    const float push = amount >> 8 ? static_cast<float>(amount >> 8) : 12.0f;
    const HitShape shape {{0.0f, 0.0f, 1.0f, 1.0f}, 8.0f, {push, 12.0f}, 0};
    const std::uint32_t r = static_cast<std::uint8_t>(amount);
    Log("debug command: knock, reaction %u, push %.0f: %s", r, push,
        PuppetPlayHit(sora, 1, kHitInfoValid | r << 8 | r << 16, shape, attack) ? "played" : "refused");
}

void PuppetDebugTeleport(float x, float y, float z) {
    __try {
        std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
        if (!sora) return;
        auto* pos = reinterpret_cast<float*>(sora + game::kActorEntity + game::kEntityPos);
        Log("debug command: teleport our Sora from (%.0f, %.0f, %.0f) to (%.0f, %.0f, %.0f)", pos[0], pos[1], pos[2], x,
            y, z);
        pos[0] = x;
        pos[1] = y;
        pos[2] = z;
        std::memset(reinterpret_cast<void*>(sora + game::kActorVelocity), 0, 3 * sizeof(float));
        std::memset(reinterpret_cast<void*>(sora + game::kActorCarried), 0, 3 * sizeof(float));
        std::memset(reinterpret_cast<void*>(sora + game::kActorAccel), 0, 0x18);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

int PuppetApplyHp(std::uintptr_t actor, int delta, int react) {
    if (!g_realApplyStatDelta) return -1;
    return g_realApplyStatDelta(reinterpret_cast<void*>(actor), delta, 0, react);
}

int PuppetApplyStat(std::uintptr_t actor, int delta, int stat, int react) {
    if (!g_realApplyStatDelta) return -1;
    return g_realApplyStatDelta(reinterpret_cast<void*>(actor), delta, stat, react);
}

// A hit that landed in the friend's game, run in ours with the game's own hit handler: the victim's class vtable
// +0xC0 (class, actor, hit), for enemies and objects exe+0x410D60: the hit's sound, its attacker recorded, the
// reaction by the victim's states, the hit told to the victim's script, then the class's reaction (+0xC8). The handler
// reads the hit's attack (hit +0x1C: +0xC its owner, +0x10 the attacker), which only the friend's game has: ours is a
// stand-in, the copy's and else zero. The attack's data (hit +0x20) is the record the friend sent: a script may ask
// for its id (trap_damage_attack_param_id: the steamboat's barrels only fly back at Pete for attack 721). The
// knockback values come from the attack too: the two hooks answer with the sent ones meanwhile (as PlayReaction).
// The record is static: the script gets its handle and may read it after the call.
alignas(16) std::uint8_t g_playHit[0x40], g_playAttack[0x100], g_playAttackData[0x100];

// The copy is still the one its last update stamped (TODO 8.15, docs/LIVENESS_REGISTRY.md section 4): not freed or
// remade at its address since, the same room epoch. A paused copy keeps its stamp. Logged when the answer changes.
static bool CopyHeld(const char* use) {
    const bool ok = g_clone && g_cloneHeld.at == g_clone && live::Same(g_cloneHeld);
    if (!ok) ++g_copyRefusals;
    if (ok == g_copyRefused && g_copyRefusedLines++ < 40)
        Log(ok ? "puppet: the copy is held again (liveness): %s plays; %u uses refused so far"
               : "puppet: the copy isn't the one taken (liveness: freed, remade or another room): %s refused; %u so far",
            use, g_copyRefusals);
    g_copyRefused = !ok;
    return ok;
}

bool PuppetPlayHit(std::uintptr_t actor, int damage, std::uint32_t info, const HitShape& shape, const std::uint8_t* attackData,
                   float revengeMult, PlayedHit* out, bool quiet) {
    if (out) *out = {};
    if (!(info & kHitInfoValid)) return false;
    // No copy in the ship fight: our own bike stands in for theirs, the same object in the same role (TODO 1.50).
    const std::uintptr_t ride = g_clone ? 0 : StandInOurRide();
    std::uintptr_t attacker = g_clone;
    if (attacker) {
        if (!CopyHeld("the friend's hit")) return false;
    } else if (ride) {
        attacker = ride;
    } else if (!ReadAny(ExeBase() + game::kListHead, &attacker) || !attacker || !PuppetIsFieldPlayer(attacker)) {
        return false;  // no copy in this room (TODO 1.331): our own player stands in, never a scene's actor
    }
    bool ok = false, built = false;
    __try {
        // An enemy with HP: its handler records the attacker and its scripts may ask for it, so the copy must be alive.
        bool hp = *reinterpret_cast<const std::uintptr_t*>(actor + game::kActorStats) != 0;
        if (hp && !ride && !PuppetCloneActor()) return false;
        std::uintptr_t cls = HandleToPtr(*reinterpret_cast<const std::uint32_t*>(actor));
        std::uintptr_t fn = cls ? *reinterpret_cast<const std::uintptr_t*>(*reinterpret_cast<const std::uintptr_t*>(cls) + 0xC0) : 0;
        if (fn > ExeBase() && fn < ExeBase() + 0x700000) {  // the game's code, not a class we misread
            auto handle = reinterpret_cast<std::uint32_t(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kEncodeHandle);
            std::uint32_t copy = handle(attacker);
            BuildHit(g_playHit, actor, damage, info, shape, !hp);
            built = true;
            std::memset(g_playAttack, 0, sizeof(g_playAttack));
            std::memcpy(g_playAttackData, attackData, 0x30);
            *reinterpret_cast<std::uint32_t*>(g_playAttack + 0xC) = copy;
            *reinterpret_cast<std::uint32_t*>(g_playAttack + 0x10) = copy;
            *reinterpret_cast<std::uint32_t*>(g_playHit + 0x10) = copy;
            *reinterpret_cast<std::uint32_t*>(g_playHit + 0x1C) = handle(reinterpret_cast<std::uintptr_t>(g_playAttack));
            *reinterpret_cast<std::uint32_t*>(g_playHit + 0x20) = handle(reinterpret_cast<std::uintptr_t>(g_playAttackData));
            float pushBefore = *reinterpret_cast<const float*>(actor + 0xD30);
            // The friend's own revenge multiplier (your ruling 2026-11-24, Q18): the game adds the attack's value
            // first, before the scripts hear of the hit, so we add the scaled one there and the game adds none.
            bool revenge = hp && AddsRevenge(fn);
            float* value = revenge ? reinterpret_cast<float*>(actor + kActorRevenge) : nullptr;
            float valueBefore = value ? *value : 0.0f;
            if (value && revengeMult != 1.0f) {
                *value += static_cast<float>(g_playAttackData[kAttackRevenge]) * revengeMult;
                g_playAttackData[kAttackRevenge] = 0;
            }
            std::uint32_t told = g_tells[kTellMain];
            g_replayShape = &shape;
            g_replayHit = g_friendHit = g_playHit;
            g_quietPlayed = quiet ? reinterpret_cast<std::uintptr_t>(g_playHit) : 0;
            reinterpret_cast<PFN_PlayerReaction>(fn)(reinterpret_cast<void*>(cls), actor, g_playHit);
            ok = true;
            if (out) *out = {static_cast<int>(g_tells[kTellMain] - told), false, revenge, valueBefore, value ? *value : 0.0f};
            static std::uint32_t logs = 0;
            if (logs++ < 40)
                Log("play hit: %s's class hit handler exe+0x%llX, attack id %u, reaction %u kind %u: knockback %.2f -> %.2f, hit flags %X",
                    ModelOf(actor), static_cast<unsigned long long>(fn - ExeBase()),
                    *reinterpret_cast<const std::uint16_t*>(g_playAttackData + 2), g_playHit[0x26], g_playHit[0x27], pushBefore,
                    *reinterpret_cast<const float*>(actor + 0xD30), *reinterpret_cast<const std::uint32_t*>(g_playHit + 0x18));
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_replayShape = nullptr;
    g_replayHit = g_friendHit = nullptr;
    g_missionHears = false;
    g_quietPlayed = 0;
    // Also after a fault later in the handler: the game's hit apply marks the record once it took the HP.
    if (out) out->applied = built && (*reinterpret_cast<const std::uint32_t*>(g_playHit + 0x18) & 2) != 0;
    return ok;
}

// The stand-in record of a hit that is told, not played (the two tells below).
static void BuildToldHit(std::uintptr_t attacker, std::uintptr_t actor, int damage, int stat, const std::uint8_t* attackData,
                         const HitShape* shape, std::uint32_t info) {
    auto handle = reinterpret_cast<std::uint32_t(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kEncodeHandle);
    const std::uint32_t copy = handle(attacker);
    const HitShape none{};
    BuildHit(g_playHit, actor, damage, kHitInfoValid | (attackData ? info : static_cast<std::uint32_t>(stat)),
             shape ? *shape : none);
    std::memset(g_playAttack, 0, sizeof(g_playAttack));
    std::memset(g_playAttackData, 0, sizeof(g_playAttackData));
    if (attackData) std::memcpy(g_playAttackData, attackData, 0x30);
    *reinterpret_cast<std::uint32_t*>(g_playAttack + 0xC) = copy;
    *reinterpret_cast<std::uint32_t*>(g_playAttack + 0x10) = copy;
    *reinterpret_cast<std::uint32_t*>(g_playHit + 0x10) = copy;
    *reinterpret_cast<std::uint32_t*>(g_playHit + 0x18) |= attackData ? 2u | 4u : 2u;
    *reinterpret_cast<std::uint32_t*>(g_playHit + 0x1C) = handle(reinterpret_cast<std::uintptr_t>(g_playAttack));
    *reinterpret_cast<std::uint32_t*>(g_playHit + 0x20) = handle(reinterpret_cast<std::uintptr_t>(g_playAttackData));
}

// The end of the game's hit handler (exe+0x410D60, L347), for a hit whose damage we applied ourselves: the running
// act's damage callback (exe+0x3CA470 on the action script), then event 6 of the main script with the hit. A boss
// that checks its parts in that callback (Storm Rider: a spike at 0 is hidden, both at 0 start its crash, F863)
// never saw a part the friend's claim emptied. The hit is a stand-in as PuppetPlayHit's: the copy as its attacker,
// an empty attack record, its damage already taken (+0x18 bit 1, as exe+0x3D3BA0 marks it).

// With attackData: the hit as it landed in the friend's game (its zero-rate hit, TODO 1.417), its attack record, shape
// and info (the caller clears the reaction), marked as the game's hit builder marks a zero-rate hit (+0x18 bit 2,
// L2278), so a script that asks its element or attack (the Grim Reaper's, F1395) reads the friend's.
bool PuppetTellScriptHit(std::uintptr_t actor, int damage, int stat, const std::uint8_t* attackData, const HitShape* shape,
                         std::uint32_t info) {
    const std::uintptr_t attacker = g_clone ? g_clone : StandInOurRide();  // as PuppetPlayHit
    if (!attacker || stat < 0 || stat > 0xFF || (g_clone && !CopyHeld("the script's hit tell"))) return false;
    bool ok = false;
    __try {
        std::uintptr_t script = *reinterpret_cast<const std::uintptr_t*>(actor + game::kActorMainScript);
        if (script) {  // the game's own check: no main script, nothing told
            auto handle = reinterpret_cast<std::uint32_t(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kEncodeHandle);
            BuildToldHit(attacker, actor, damage, stat, attackData, shape, info);
            reinterpret_cast<void(__fastcall*)(std::uintptr_t, std::uint8_t*)>(ExeBase() + kActScriptHit)(
                actor + game::kActorActScript, g_playHit);
            std::uint64_t arg = 0x52444140ull << 32 | handle(reinterpret_cast<std::uintptr_t>(g_playHit));  // '@ADR'
            reinterpret_cast<void(__fastcall*)(std::uintptr_t, int, std::uint64_t*, int, int)>(ExeBase() + kScriptEvent)(
                script, 6, &arg, 1, 0);
            ok = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return ok;
}

void PuppetTellMissionHit(std::uintptr_t actor, int damage, int stat, const std::uint8_t* attackData, const HitShape* shape,
                          std::uint32_t info) {
    // The actor still in the game's list (its own script may have heard of the hit first), and a copy to be the attacker.
    if (!live::Listed(actor) || !g_clone || !CopyHeld("the mission's hit tell")) return;
    __try {
        BuildToldHit(g_clone, actor, damage, stat, attackData, shape, info);
        g_friendHit = g_playHit;
        reinterpret_cast<void(__fastcall*)(std::uintptr_t, const std::uint8_t*)>(ExeBase() + kMissionHit)(actor, g_playHit);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_friendHit = nullptr;
    g_missionHears = false;
}

void PuppetMissionPlayer(std::uint64_t* answer) {
    if (!g_missionHears) return;
    // The attacker's handle as the record has it (+0x10); the answer's type tag kept.
    *answer = (*answer & 0xFFFFFFFF00000000ull) | *reinterpret_cast<const std::uint32_t*>(g_friendHit + 0x10);
    if (++g_missionAsks <= 20 || g_missionAsks % 50 == 0)
        Log("puppet: the mission asks who the player is on the friend's hit: told the copy, its attacker (%u so far) (TODO "
            "1.497)", g_missionAsks);
}

// Our Sora's variant: the one its motion controller plays (+0x30, its entry at +0x2C; L2138), never worked out again
// from the stance, which can change in the frame of the pick. A new entry at the same id is the game swapping the
// variant (F963): the blend it applied (controller +0x48, L1564) goes with it.
std::uint8_t PuppetOurMotionVariant(std::uintptr_t actor, std::uint32_t motion) {
    static std::uintptr_t lastActor = 0;
    static std::int32_t lastEntry = -1;
    std::int32_t entry = -1, variant = -1;
    if (!ReadAny(actor + game::kActorMotCtrl + 0x2C, &entry) || !ReadAny(actor + game::kActorMotCtrl + 0x30, &variant) ||
        entry < 0 || variant < 0 || variant > 3 || entry / 4 != static_cast<std::int32_t>(motion))
        return 0xFF;
    float applied = 0.0f;
    if (actor == lastActor && lastEntry >= 0 && entry != lastEntry && lastEntry / 4 == entry / 4 &&
        ReadAny(actor + game::kActorMotCtrl + 0x48, &applied)) {
        g_ourBlendActor = actor, g_ourBlendMotion = static_cast<int>(motion);
        g_ourBlend = applied < 0.0f ? 0 : applied > 255.0f ? 255 : static_cast<std::uint8_t>(applied);
    }
    lastActor = actor, lastEntry = entry;
    return static_cast<std::uint8_t>(variant);
}

std::uint8_t PuppetOurMotionBlend(std::uintptr_t actor, std::uint32_t motion) {
    return actor == g_ourBlendActor && static_cast<int>(motion) == g_ourBlendMotion ? g_ourBlend : 0;
}

bool PuppetQuietHitReaction(std::uintptr_t hit) {
    // Kept a frame at most, compared only: the same record, still marked (the game rebuilds it per victim, bit 0 off).
    std::uint32_t flags = 0;
    if (!hit || hit != g_quietHit || g_frame - g_quietHitFrame > 1 || !ReadAny(hit + 0x18, &flags) || !(flags & 1))
        return false;
    if (g_quietAnswers++ < 40) Log("held copy hit: its script's trap_damage_is_reaction answered 0");
    return true;
}

int PuppetApplyHit(std::uintptr_t actor, int damage, int react) {
    damage = OneHitDamage(actor, damage);
    int hp = 0;
    if (GodHit(reinterpret_cast<void*>(actor), react, &hp, damage)) return hp;
    return PuppetApplyHp(actor, -damage, react);
}

bool PuppetHasMotion(std::uintptr_t actor, int motion) { return HasMotion(actor, motion); }

bool PuppetExecuteCommand(std::uintptr_t menu, std::uintptr_t row, std::uintptr_t info) {
    return g_realCmdExecute && (g_realCmdExecute(menu, reinterpret_cast<const std::uint16_t*>(row), info) & 0xFF) != 0;
}

// The capture exe+0x3C6CC0's own lookup (L2289): kFindMotion on the source's controller, then that entry in its second
// set (+0x160) or its own (+0x158). A set without +0xC bit 0 makes kFindMotion return the id unchecked, so the entry is
// asked too. The capture plays a missing one from a null entry and faults (F690).
bool PuppetCanCapture(std::uintptr_t source, int motion) {
    const int entry = MotionEntry(source, motion);
    std::uintptr_t set = 0, data = 0;
    std::uint16_t type = 0;
    std::uint32_t size = 0;
    const std::uintptr_t sets[] = {game::kActorMotCtrl + 8, game::kActorMotCtrl};
    for (std::uintptr_t at : sets)
        if (ReadAny(source + at, &set) && SetEntry(set, entry, &data, &type, &size) && data) return true;
    return false;
}

int PuppetHookedEntry(std::uintptr_t actor, int hint, std::uint16_t* type) {
    std::uintptr_t own = 0, hooked = 0;
    std::int32_t count = 0;
    *type = 0;
    if (!actor || !ReadAny(actor + game::kActorMotCtrl, &own) || !ReadAny(actor + game::kActorHookedSet, &hooked)) return -2;
    if (!hooked) return -1;
    if (!own || !ReadAny(own + 4, &count) || count <= 0 || count > 0x4000) return -2;
    auto is = [&](int i) {
        std::uintptr_t data = 0;
        std::uint32_t size = 0;
        return SetEntry(own, i, &data, type, &size) && data == hooked;
    };
    if (hint >= 0 && hint < count && is(hint)) return hint;
    for (int i = 0; i < count; ++i)
        if (is(i)) return i;
    *type = 0;
    return -2;
}

char PuppetClipSource(std::uintptr_t actor, int hookEntry) {
    std::uintptr_t own = 0, clip = 0, data = 0;
    std::int32_t entry = -1;
    std::uint16_t type = 0;
    std::uint32_t size = 0;
    if (!actor || !ReadAny(actor + game::kActorMotCtrl, &own) || !ReadAny(actor + game::kActorClip, &clip) ||
        !ReadAny(actor + game::kActorMotionEntry, &entry))
        return '?';
    if (!clip) return '0';  // no animation (L2176)
    if (hookEntry >= 0 && SetEntry(own, hookEntry, &data, &type, &size) && data && clip >= data && clip - data < size)
        return 'h';
    if (SetEntry(own, entry, &data, &type, &size) && data && clip >= data && clip - data < size) return 'o';
    return 'n';
}

float PuppetMotionLength(std::uintptr_t actor) {
    float length = -1.0f;
    return actor && ReadAny(actor + game::kActorMotionLength, &length) ? length : -1.0f;
}

// The game's current Limit: pointer at exe+0x2A24CC0, set by the Limit start (exe+0x3D8B40, store at
// exe+0x3D8BA7) and cleared to 0 when it ends (e.g. exe+0x3D8A9B); object +0xC = handle of its user.
bool PuppetLimitCommand() { return g_limitCommand; }

bool PuppetOurLimitRunning() {
    __try {
        auto lim = *reinterpret_cast<const volatile std::uintptr_t*>(ExeBase() + game::kRunningLimit);
        if (!lim) return false;
        std::uintptr_t user = DecodeHandle(*reinterpret_cast<const volatile std::uint32_t*>(lim + 0xC));
        return user && user == *reinterpret_cast<const volatile std::uintptr_t*>(ExeBase() + game::kListHead);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void PuppetSetMotion(std::uintptr_t actor, int motion, float blend, float start) {
    if (!g_setMotion) return;
    g_settingMotion = true;
    g_setMotion(reinterpret_cast<void*>(actor + game::kActorMotCtrl), motion, blend, start);
    g_settingMotion = false;
}

// Only with the effects in their field mode (F292) and the holder filled (L325); the effect pool's limits are the game's
// own, as for any item.
bool PuppetSystemFx(std::uintptr_t actor, int id, std::uint32_t order) {
    std::uint32_t mode = 0;
    std::uintptr_t holder = ExeBase() + game::kSystemFx, pax = 0;
    if (!actor || !id || !ReadAny(ExeBase() + game::kEffectMode, &mode) || mode != 1 || !ReadAny(holder, &pax) || !pax)
        return false;
    using PFN_Start = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t, std::uint32_t, std::uint32_t,
                                                  std::uint32_t, std::uintptr_t);
    return reinterpret_cast<PFN_Start>(ExeBase() + game::kHolderEffectStart)(holder, id, 1, 1, order, actor) != 0;
}

int PuppetCopyDown() { return g_copyDown; }

bool PuppetHostOnlyHit() { return g_hostOnlyHit; }

void PuppetMotionAgain() {
    g_lastMotion = -1;
}

void PuppetMotionTwice(int motion) {
    g_twiceMotion = motion;
    g_twiceUntil = g_frame + 30;  // half a second: the pose with that motion comes a playback delay after the event
}

// Our Sora's current Drive Form: save+0x3524 (0 = none, 1 = Valor; bench 2026-10-08, the save at
// exe+0x9A98B0 read 0 -> 1 in Valor -> 0 after Revert). 0 while the save isn't found yet.
int PuppetDriveForm() {
    __try {
        return g_save ? *reinterpret_cast<const volatile std::uint8_t*>(g_save + 0x3524) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Ends our Sora's Drive Form like the command menu's Revert: command type 5 through exe+0x405440
// (menu Revert logged as "command 0x5 (type 0x5)"; that branch only reads the type and calls
// exe+0x40CE60(actor, 0), the form change, then sets +0x120 |= 0x100). False without the hook.
bool PuppetRevertForm(std::uintptr_t actor) {
    if (!g_realPlayerCommand || !actor) return false;
    const std::uint16_t revert[2] = {0x5, 0x5};
    g_realPlayerCommand(reinterpret_cast<void*>(actor), revert);
    return true;
}

void PuppetCarryOut(std::uintptr_t actor, const std::uint16_t* command) {
    if (g_realPlayerCommand && actor) HookPlayerCommand(reinterpret_cast<void*>(actor), command);
}

bool PuppetSolo() { return g_solo; }
bool PuppetEnabled() { return g_enabled; }

void PuppetSetSolo(bool on) {
    if (on == g_solo) return;
    g_solo = on;
    Log(on ? "puppet: playing on without the other player: no Sora copy from the next room load"
           : "puppet: co-op again: the Sora copy comes back (from the next room load)");
}

bool PuppetRemoveCopy() {
    std::uintptr_t actor = PuppetCloneActor();
    if (!actor) return false;
    Release();
    g_removed = actor;
    g_holdActor = 0;
    __try {
        // The game's fade-out removal (VERIFIED_OFFSETS 'Removing an enemy without a death').
        auto* fade = reinterpret_cast<float*>(actor + 0xA08);
        fade[0] = 0.0f;  // faded out
        fade[1] = 0.0f;  // no fade running
        *reinterpret_cast<std::uint32_t*>(actor + 0x9B8) |= 0x10;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    Log("puppet: the Sora copy (actor exe+0x%llX) removed (fade-out route)",
        static_cast<unsigned long long>(actor - ExeBase()));
    return true;
}

// An actor's leftover movement cleared, as ApplyTransform clears the copy's each frame while it follows its player.
void PuppetClearMovement(std::uintptr_t actor) {
    if (!actor) return;
    __try {
        std::memset(reinterpret_cast<void*>(actor + game::kActorVelocity), 0, 3 * sizeof(float));
        std::memset(reinterpret_cast<void*>(actor + game::kActorCarried), 0, 3 * sizeof(float));
        std::memset(reinterpret_cast<void*>(actor + game::kActorAccel), 0, 0x18);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool PuppetPartyCopyAsked(std::uintptr_t actor) {
    return actor && actor == g_clone && g_partyAskThread && g_partyAskFrame == g_frame &&
           g_partyAskThread == WorldCensusScriptThread();
}

void PuppetPartyAskOver() { g_partyAskThread = 0; }

std::uintptr_t PuppetCloneActor() {
    return g_enabled && CloneAlive() ? g_clone : 0;
}

live::Held PuppetCloneHeld() {
    const std::uintptr_t copy = PuppetCloneActor();
    return copy && g_cloneHeld.at == copy ? g_cloneHeld : live::Held{};
}

// CloneAlive's checks without its frame stamp: the copy for an effect drawn at it while the game holds its update for a
// few frames (a clash, TODO 1.388 / 1.402); the handle and the class prove the slot still holds a player.
std::uintptr_t PuppetCopyDrawn() {
    if (!g_enabled || !g_clone || g_clone == g_removed) return 0;
    if (*reinterpret_cast<const volatile std::uint16_t*>(ExeBase() + game::kNow) != g_cloneRoom) return 0;
    if (*reinterpret_cast<const volatile std::uint8_t*>(ExeBase() + game::kInField) == 0) return 0;
    return DecodeHandle(*reinterpret_cast<const volatile std::uint32_t*>(g_clone + 8)) != 0 && IsPlayerClass(g_clone)
               ? g_clone : 0;
}

std::uintptr_t PuppetCopyPaused() {
    std::uint16_t room = 0;
    bool paused = g_enabled && g_clone && g_clone != g_removed && g_frame - g_cloneFrame > 2;
    return paused && ReadAny(ExeBase() + game::kNow, &room) && room == g_cloneRoom ? g_clone : 0;
}

std::uintptr_t PuppetDrivenActor() { return g_active ? g_actor : 0; }

const char* PuppetCopyBusy() {
    if (g_heldSince) return "held by a script";
    if (GrabSyncCopyHeld()) return "grabbed";
    if (g_pose.downed || g_pose.gettingUp) return "down";
    if (g_pose.captured) return "captured";
    if (g_pose.airborne) return "airborne";
    if (g_pose.otherBank) return "in another bank's motion";
    if (IsAttackMotion(static_cast<int>(g_pose.motion))) return "attacking";
    return nullptr;
}

bool PuppetIsFieldPlayer(std::uintptr_t actor) {
    __try {
        return IsPlayerClass(actor) && !IsSceneActor(actor);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Our Sora in a Drive Form: its stat sheet's form link must be that form's record (see HookSheetRefresh).
void KeepSoraSheetForm() {
    if (!g_sheetFix) return;
    __try {
        std::uintptr_t exe = ExeBase();
        std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(exe + game::kListHead);
        if (!sora || sora == g_clone || !PuppetIsFieldPlayer(sora)) return;
        std::uintptr_t sheet = *reinterpret_cast<const std::uintptr_t*>(sora + game::kActorStats);
        if (sheet < exe + game::kSheetPool || sheet >= exe + game::kSheetPoolEnd) return;
        std::int32_t id = *reinterpret_cast<const std::int32_t*>(sheet + game::kSheetChar);
        std::int32_t form = *reinterpret_cast<const std::int32_t*>(sora + game::kActorForm);
        if ((id != 1 && id != 0xE) || form < 1 || form > 10) return;
        std::uintptr_t want = exe + kFormRecords + static_cast<std::uintptr_t>(form - 1) * 0x38;
        std::uint32_t h = *reinterpret_cast<const std::uint32_t*>(sheet + kSheetFormLink);
        std::uintptr_t have = GameHandleLive(h) ? HandleToPtr(h) : 0;
        if (have == want) return;
        // The game's whole refresh for our Sora (the link and the sheet's recalculation), not the link alone: the copy,
        // built again at a room load as a Sora in no form, recalculated the shared sheet for itself, and our Valor had
        // base Sora's moves back: Square while running asked for motion 209, which a form's motion file lacks, and
        // left it with no motion at all (the T-pose of TODO 1.104, bench storm_rider --what tpose --run-square).
        if (g_realSheetRefresh) g_realSheetRefresh(reinterpret_cast<void*>(sora));
        h = *reinterpret_cast<const std::uint32_t*>(sheet + kSheetFormLink);
        if (!GameHandleLive(h) || HandleToPtr(h) != want)
            reinterpret_cast<void(__fastcall*)(std::uintptr_t, int)>(exe + kSheetSetForm)(sheet, form);
        if (++g_sheetRepairs <= 50)
            Log("puppet: our Sora's stat sheet linked to %s, not form %d's record: set back (the game's own call; %u so "
                "far, the copy's refreshes kept out %u)",
                have ? "another form's record" : "no form", form, g_sheetRepairs, g_copySheetSkips);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void PuppetFrame() {
    if (!g_enabled) return;
    ++g_frame;
    if (g_heldSince && PuppetCopyPaused()) ++g_heldSince;  // a pause doesn't count toward kMaxHeldFrames (TODO 1.547)
    g_motionEvent = {};  // no event runs across two frames: a fault caught above one can't leave it set
    if (g_testCopyTeam >= 0 && g_clone) {
        __try {
            *reinterpret_cast<std::uint32_t*>(g_clone + game::kActorTeam) = static_cast<std::uint32_t>(g_testCopyTeam);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    if (AvatarLinkIsHost()) {  // the friend's buttons for this frame's scripts on the copy (PuppetAfterPadRead)
        g_friendPressed = AvatarLinkTakePeerPresses();  // from the packets themselves: none made up after a gap
        if (!AvatarLinkPeerButtons(&g_friendPad)) g_friendPad = 0;
    }
    KeepSoraSheetForm();
    FlushCureReach();  // last frame's distance-rule Cure, if no heal on the copy replaced it
    ReactionFrame();
    WatchBody();
    if (g_motionCheckFrame && g_frame >= g_motionCheckFrame) {
        g_motionCheckFrame = 0;
        __try {
            std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
            if (sora)
                Log("hit compare: our Sora's motion 8 frames after its own hit: %d (was %d)",
                    *reinterpret_cast<const std::int32_t*>(sora + 0x180), g_motionAtHit);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    // A room change makes the old room's copy invalid at once, while the load may run no entity
    // updates for a while: forget it as soon as the room bytes change. Friend log 2026-10-06: after
    // each follow load the friend's game wrote the copy's pose into the old copy's memory for ~1 s
    // ("Sora copy exe+0x24FC1B0: team 4021078782, collision flags 0xFE") until the new one appeared.
    // A reload of the same room (the host's event -> boss battle, our follow of the host's room
    // programs) keeps the room bytes but rebuilds the actors too: also forget it while loading.
    bool roomChanged = *reinterpret_cast<const volatile std::uint16_t*>(ExeBase() + game::kNow) != g_cloneRoom;
    bool loading = *reinterpret_cast<const volatile std::uint8_t*>(ExeBase() + game::kInField) == 0;
    if (loading) {
        g_cloneSeen = 0;  // seen in this frame's updates, before the load began
        g_cloneSeenHeld = {};
        g_exPlayerCount = 0;  // actor memory is reused by the next room
        g_lastPlayer = 0;
    }
    if (g_clone && (roomChanged || loading)) {
        Log("puppet: Sora copy gone (actor exe+0x%llX, %s)", static_cast<unsigned long long>(g_clone - ExeBase()),
            roomChanged ? "room changed" : "room reloading");
        if (g_actor == g_clone) g_collisionSaved = false;  // nothing left to restore: no write on release
        // The next room may build our own Sora in the copy's memory: a hold left on it blocked every
        // motion of our Sora (T-pose, no control; bench session 27, reload after playing on alone).
        g_holdActor = 0;
        g_clone = 0;
        g_cloneHeld = {};
        g_heldSince = 0, g_jumpPlaced = false;  // that copy's hold: its let go never comes (code review)
    }
    if (roomChanged || loading) g_removed = 0;
    // Menus and pauses stop entity updates: no updates is not "gone".
    if (g_updatesThisFrame > 0) {
        if (g_cloneSeen != g_clone)
            Log("puppet: Sora copy %s (actor exe+0x%llX)", g_cloneSeen ? "found" : "gone",
                static_cast<unsigned long long>(g_cloneSeen ? g_cloneSeen - ExeBase() : 0));
        if (g_cloneSeen != g_clone) g_holdActor = 0;  // a hold belongs to the copy it was made on
        g_clone = g_cloneSeen;
        g_cloneHeld = g_cloneSeenHeld;
        g_cloneSeen = 0;
        g_cloneSeenHeld = {};
    }
    __try {
        RepairSavedCopy();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    bool drive = false;
    std::uintptr_t actor = 0;
    __try {
        actor = g_clone != g_removed ? g_clone : 0;
        drive = ShouldDrive(g_active && g_heldSince && actor == g_actor && g_frame - g_heldSince <= kMaxHeldFrames);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        drive = false;
        actor = 0;
    }
    g_updatesThisFrame = 0;
    drive = drive && actor != 0;
    if (drive) g_holdActor = 0;  // re-hold from the current spot when this drive ends
    if (drive && (!g_active || actor != g_actor)) {
        Release();  // new session or different actor (new room): start fresh
        g_actor = actor;
        Log("puppet: driving the Sora copy (actor exe+0x%llX)%s",
            static_cast<unsigned long long>(actor - ExeBase()), g_keepCollision ? ", collision kept" : "");
        __try {
            LogPartyFlags();  // before our first write: the game's own values
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    } else if (!drive && g_active) {
        Log("puppet: released (AI skips %u, transform writes %u)", g_aiSkips, g_transforms);
        if (g_cloneTarget) LogCallerStats();
        Release();
    }
    g_active = drive;
    // The peer's die / card, and with no copy their World Map ship (the pose when fresh and in our room).
    StandInFrame(drive ? actor : 0, drive || ShouldDrive(false) ? &g_pose : nullptr, roomChanged || loading);
    FormLookFrame(drive ? actor : 0, drive ? &g_pose : nullptr, roomChanged || loading);  // the peer's Drive Form
    if (g_frame % 300 == 0) KeepCrashLoggerFirst();
    if (g_frame % 600 == 0 && (g_tells[kTellAct] || g_tells[kTellMain]))
        Log("hit tell so far, shared actors: act callback %u, event 6 %u (of both, not run here: %u); event 0xE %u, "
            "0xF %u, 0x13 %u", g_tells[kTellAct], g_tells[kTellMain], g_tellsCut, g_tells[kTellLand],
            g_tells[kTellAttack], g_tells[kTellReflect]);
    if (g_targetScan && g_frame % 1200 == 0) LogScan();
    if (g_cloneTarget && g_frame % 1200 == 0 && g_callerCount) {
        Log("party: GetFriend(1) callers so far:");
        LogCallerStats();
    }
}

bool PuppetSkipsEnemyCallbacks() { return g_skipEnemyCallbacks == 3; }

}  // namespace kh2coop
