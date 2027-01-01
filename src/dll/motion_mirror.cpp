// Limits and reaction commands on the other player's screen (TODO 1.31; world mirror step 4,
// docs/WORLD_MIRROR_RESEARCH.md). KH2COOP_MIRROR_MOTIONS=0 turns it off (both PCs: feature handshake).
//
// A Limit or a reaction command plays a motion from another file than the actor's own motion set
// (VERIFIED_OFFSETS rows 'Limit motions' and 'Reaction-command motions'). The pose packet only says "a motion
// from another file" (kOtherBank), so the copy stood idle through them. Both games hold those files at the same
// address, so the game that plays one says which file and which motion, and the other game plays the same on its
// copy, with the game's own call:
//   exe+0x3C63E0(owner, bar, paxSlot, target, motion, blend, users): a Limit's motion (its only caller is
//     trap_limit_motion_start). Sent: the Limit's BAR (and its PAX, for later: see g_noEffects) as exe offsets, and
//     what the BAR holds (BarPrint). A Limit's file isn't always at the same address in both games (two-PC run
//     2026-10-14: Trinity's sat at another one in each game, every motion skipped): then the receiver looks for a
//     BAR with the same contents in its own game (FindBar).
//   exe+0x3C6CC0(source+0x158, target, motion, blend): the target plays motion `motion` of the source actor's
//     file, e.g. trap_obj_motion_capture(chandelier, Sora, 252) for a reaction command. Sent: who the source is: the
//     actor at the same address, and world sync's host number for it. Actors a script makes during a fight sit at
//     other addresses in each game (the Twin Lords' ice block that freezes an ally: 450 captures not played in the
//     logs to 2026-10-15), so the receiver takes our copy world sync paired with the host's actor first. Also one
//     that runs its own brain for a shared move (Final Xemnas's Reflect on the copy, TODO 1.176): the call writes
//     only to its target (L41, L48); 1.111's late move came from aggro's target swap (F438), not from these.
// Each player sends its own Sora's; the host also sends its companions' (the friend's companions mirror them), and
// the friend its Limit partner's during its own Limit (the host's companion with that id plays it, world_sync.cpp
// TODO 1.57). The receiver plays one only from a file its game has loaded and in place, and holds its own Limit preload
// while the other player's Limit runs and our actors play its motions, as the game holds it for its own (TODO 1.119).
// The receiver plays it when its playback of the sender's poses reaches that moment, and the copy keeps it while
// the sender's pose says "from another file" (puppet.cpp DriveMotion, world_sync.cpp ApplyMirror).
// Such motions have attack triggers (exe+0x3D25D0 makes the attack). The sender's game already makes those attacks
// and deals their damage; on the friend, damage to a bound enemy goes to the host as a claim, so the copy's attacks
// would count twice. And a Limit's attack takes the running Limit's effects (exe+0x3D8A40), which the receiver's
// game hasn't: 0, and its hit crashed in exe+0x3D1B40 (bench 2026-10-12 21:08). So a copy playing a sent motion
// makes no attacks.
//
// Spells (user's pick 2026-10-12: cast it on the clone): a spell's particles, projectiles and sounds come from its
// script, which the game runs on the caster (VERIFIED_OFFSETS rows 'A spell's particles' and lead 'Casting a
// spell'). The caster's game sends the spell id (exe+0x3C5170(actor, spell, air) on its Sora); the other game casts
// the same spell on its copy with that call, when the playback of the caster's poses reaches it. The copy then plays
// the cast motion, and its cast trigger (puppet.cpp HookSpellTrigger) lets the spell go once. The caster's game deals
// the spell's damage and heals, so in the other game the copy's spell changes nothing: the attacks its script makes
// hit nothing (exe+0x3D2060, 'can this attack hit that actor', says no) and its HP changes are dropped (puppet.cpp
// HookApplyStatDelta asks MotionMirrorCopySpellRunning).

#include "motion_mirror.hpp"

#include <windows.h>

#include <intrin.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "avatar_link.hpp"
#include "common.hpp"
#include "form_look.hpp"
#include "game.hpp"
#include "grab_sync.hpp"
#include "limit_sync.hpp"
#include "mickey_sync.hpp"
#include "liveness.hpp"
#include "puppet.hpp"
#include "reaction_sync.hpp"
#include "shared_move.hpp"
#include "spawn_sync.hpp"
#include "stand_in.hpp"
#include "reliable.hpp"
#include "world_census.hpp"
#include "world_mirror.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uint32_t kMagic = 0x4D32484B;  // "KH2M"
constexpr std::uint16_t kVersion = 15;  // v15: a Limit's pull (TODO 1.567); v14: a Limit's own prop (TODO 1.501); v13: the friend sends its own Sora's clash sparks too (TODO 1.489); v12: a Reflect's block count (kHitBlocks, TODO 1.404); v11: a spell's aim (TODO 1.416); v10: a clash spark (kHitClash, TODO 1.388), hits on the host's Sora (kHitOnHost, TODO 1.402); v9: a Limit script effect's start carries its rotation; v8: a spell's caster form; v7: a form body's script effects (Wisdom's shots), rot; v6: the Limit script's effects; v5: the Limit's hit effects; v4: companions' hit effects; v3: a capture's source by world sync's number; v2: the Limit file's contents
constexpr std::uintptr_t kFileMotion = 0x3C63E0;
constexpr std::uint8_t kFileMotionBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48,
                                             0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x56,
                                             0x48, 0x83, 0xEC, 0x30, 0x33, 0xDB, 0x49, 0x8B, 0xF9};
constexpr std::uint8_t kCaptureBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48,
                                          0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x56,
                                          0x48, 0x83, 0xEC, 0x40, 0x33, 0xED, 0x0F, 0x29, 0x74, 0x24};
constexpr std::uintptr_t kMotionAttack = 0x3D25D0;  // (attack set: u32 owner handle at +0, ...)
constexpr std::uint8_t kMotionAttackBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18,
                                               0x48, 0x89, 0x74, 0x24, 0x20, 0x89, 0x54, 0x24, 0x10, 0x57};
constexpr std::uintptr_t kCast = 0x3C5170;  // (actor, spell id, u8 in the air) -> its magic list entry or 0
constexpr std::uint8_t kCastBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57};
// A landed hit's effect (L165; its only callers are the attack-hit code exe+0x3D1B40 / 0x3D1960): (the attacker's
// effect instance, a 64-bit mask, place, a, b, c) -> the effect or 0. exe+0x2C6730 picks the instance's first entry
// whose u64 at +8 has all the mask's bits (none: 0).
constexpr std::uintptr_t kHitEffect = 0x3F6410;
constexpr std::uint8_t kHitEffectBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57,
                                            0x48, 0x83, 0xEC, 0x30};
constexpr std::uintptr_t kCastSpell = 0x3A9DD0;  // (actor, spell id): the command's cast (also sets +0xDA0); debug only
constexpr std::uintptr_t kAttackNew = 0x3CF830;  // YS::ATTACK constructor (self, owner, ...) -> self
constexpr std::uint8_t kAttackNewBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10,
                                            0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
constexpr std::uintptr_t kCanHit = 0x3D2060;  // (attack, actor) -> can it hit that actor
constexpr std::uint8_t kCanHitBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xFA};
constexpr std::uintptr_t kSpellSlots = 0x2A23A80;  // 6 x 0x50: +8 script, +0x18 effects, +0x48 data (+0x26 spell id)
constexpr std::uintptr_t kMagicList = 0x2A23A70;   // first entry of the spells' threads {thread, actor, f32, next}
constexpr std::uintptr_t kCastEntry = 0xDA0;
// shortcut: a played motion is kept 500 ms ('young') before the sender's pose shows it; a pose later than that under
// lag drops it. Real state: the sender's motion at the event's playback time. TODO 8.11; 6.3.
constexpr std::uint32_t kKeepMs = 500;      // how long a played motion waits for the sender's pose to show it
// An event waits at most this long for the playback to reach it; the sender gives it up as long after it first went.
constexpr std::uint32_t kLateMs = 1000;

// Returns the new capture id, which trap_limit_motion_start (2/47) hands to the Limit script.
using PFN_FileMotion = int(__fastcall*)(void* owner, std::uintptr_t bar, void* paxSlot, std::uintptr_t target,
                                        int motion, float blend, int* users);
using PFN_Capture = int(__fastcall*)(std::uintptr_t* motionSet, std::uintptr_t target, int motion, float blend);
PFN_FileMotion g_realFileMotion = nullptr;
PFN_Capture g_realCapture = nullptr;
using PFN_MotionAttack = void(__fastcall*)(std::uint32_t* set, int a, int b, std::uintptr_t c, int d);
PFN_MotionAttack g_realMotionAttack = nullptr;
using PFN_Cast = std::uintptr_t(__fastcall*)(std::uintptr_t actor, std::uint32_t spell, std::uint8_t air);
PFN_Cast g_realCast = nullptr;
using PFN_HitEffect = std::uintptr_t(__fastcall*)(std::uintptr_t inst, std::uint64_t mask, const float* place,
                                                  std::uint32_t a, std::uint32_t b, std::uint32_t c);
PFN_HitEffect g_realHitEffect = nullptr;
// A landed hit's effects (F1194): (the attack's holder record, victim, hit record, shape, the mask's low bits). Makes the
// attacker's effect (kHitEffect, from its holder) and, when the attack data's +0x24 is set, the victim's own.
constexpr std::uintptr_t kHitEffects = 0x3D1B40;
constexpr std::uint8_t kHitEffectsBytes[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10};
using PFN_HitEffects = void(__fastcall*)(std::uintptr_t holder, std::uintptr_t victim, std::uintptr_t hit,
                                         std::uintptr_t shape, std::uint64_t low);
PFN_HitEffects g_realHitEffects = nullptr;
bool g_hitsOn = false;
std::uint32_t g_hitsSent = 0, g_hitsPlayed = 0, g_hitsDropped = 0;
using PFN_AttackNew = std::uintptr_t(__fastcall*)(std::uintptr_t self, std::uintptr_t owner, std::uintptr_t a3,
                                                  std::uint32_t a4, std::uint32_t a5, std::int32_t a6, std::uint32_t a7);
PFN_AttackNew g_realAttackNew = nullptr;
using PFN_CanHit = std::uint64_t(__fastcall*)(std::uintptr_t attack, std::uintptr_t actor);
PFN_CanHit g_realCanHit = nullptr;
// The game's Limit preload (L155, F356): each frame while no Limit runs in this game, when a usable Limit's files are
// out, it drops the Drive area from 5000, asks the usable Limits' files again and lays the heap out with no load wait,
// so the Limit files move. The game's own Limit holds it (exe+0x3D8830); the other player's Limit didn't (TODO 1.119).
constexpr std::uintptr_t kLimitPreload = 0x3E7650;
constexpr std::uint8_t kLimitPreloadBytes[] = {0x40, 0x55, 0x56, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x30};
using PFN_LimitPreload = void(__fastcall*)();
PFN_LimitPreload g_realLimitPreload = nullptr;
const char* g_preloadWhy = nullptr;  // why our Limit preload waits now, null: it runs
std::uint64_t g_preloadSince = 0;
std::uint32_t g_preloadHolds = 0;
// The game's 'this Limit is usable now' check on a limt row (L299): the player's +0x6CB bit 0, the row's world, each
// partner here, and the row's ability (+0x2A; 0 = none to check) equipped on its first character. The menu, the Limit
// start and the preload all ask it.
constexpr std::uintptr_t kLimitUsable = 0x3E81A0;
constexpr std::uint8_t kLimitUsableBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57};
using PFN_LimitUsable = std::uint64_t(__fastcall*)(std::uintptr_t row);
PFN_LimitUsable g_realLimitUsable = nullptr;
bool g_preloading = false;        // inside the game's Limit preload: HookLimitUsable leaves the ability out
std::uint32_t g_preloadTook = 0;  // limt ids (row +0, under 32) already logged as taken without their ability

enum : std::uint8_t { kKindFile = 1, kKindCapture = 2, kKindSpell = 3, kKindHit = 4, kKindLimitFx = 5, kKindFormFx = 6,
                      kKindAgain = 7,    // the doer's body started `motion` twice in one frame (TODO 1.205)
                      kKindFileName = 8,    // the name of the doer's Limit file, ahead of its motions (TODO 1.60)
                      kKindLimitProp = 10,  // the doer's Limit's own prop: its state now (TODO 1.501, OurProp below)
                      kKindPull = 11 };     // the friend's Limit's pull: source its attack's id, hitA its number, hitB 1 = over,
                                            // place, rot[0..1] its two radii (TODO 1.567)
// Who an actor is, in terms both games share: the sender's Sora (the receiver's copy of it), one of the host's
// companions (the friend's mirrored one with that object id), or the actor at the same exe offset (actors from a
// room load have the same address in both games, VERIFIED_OFFSETS), or the sender's Limit's own prop (ours made for it).
enum : std::uint8_t { kRoleNone, kRoleSora, kRoleCompanion, kRoleSameAddress, kRoleProp };

#pragma pack(push, 1)
struct Event {
    std::uint32_t id;
    std::uint32_t senderMs;  // the sender's clock when it played it
    std::uint16_t room;      // the sender's world and room (game::kNow)
    std::uint8_t kind, targetRole, sourceRole;
    std::uint8_t form;                // kKindSpell: the caster's form for the spell's variant, 0 = none
    std::uint32_t targetObj;          // the target's object id
    std::uint32_t source, sourceObj;  // kKindCapture: the source (exe offset for kRoleSameAddress) and its object id;
                                      // kKindSpell: source = in the air (the cast's flag); its aim (TODO 1.416):
                                      // sourceNet / sourceInstance the enemy by world sync's number, hitA its part,
                                      // hitB the caster's slot mode
    std::int32_t motion;              // kKindSpell: the spell id; kHitClash: the motion that Sora blocked with
    float blend;
    std::uint32_t file, fileCount;  // the motion file (exe offset; for a capture only logged) and its entry count
    std::uint32_t pax;              // kKindFile: its effects (PAX) as an exe offset (not played yet)
    std::uint32_t fileHash, namesHash;  // kKindFile: what the file holds (BarPrint), to find it in the other game
    std::uint16_t sourceNet, sourceInstance;  // kKindCapture: world sync's host number for the source and the host's
                                              // room instance (0 = not an enemy world sync pairs)
    float place[4];                           // kKindHit: where the hit's effect goes (source = 0 the companion,
    std::uint32_t hitA, hitB, hitC;           // 1-2 its weapon) and its three values (kHitClash: hitC = 1 a guard, not a swing),
    std::uint64_t hitMask;                    // and which effect: the instance's first entry with all these bits
    float rot[4];                             // kKindFormFx's and kKindLimitFx's start: the effect's rotation (kKindFormFx: motion = its 4th number);
                                              // kHitClash: the other attack's place from that Sora
    // kKindLimitProp: target = who it is on; source its number, sourceObj its object; hitA its bone (low half) and
    // attach flags as the game keeps them; hitB kProp...; motion, blend its motion and that motion's time; let go of:
    // place, and rot[0] its facing
};
struct Packet {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint8_t count;
};
#pragma pack(pop)
constexpr int kPerPacket = 10;
static_assert(sizeof(Packet) + kPerPacket * sizeof(Event) <= reliable::kMaxPayload, "a packet is one reliable message");

bool g_on = false, g_host = false;
bool g_replaying = false;  // our own call for the peer's motion is running: not ours to send
bool g_muted = false;  // another module replays the peer's game on our Sora (MotionMirrorMute): not ours to send
std::uintptr_t g_replayTarget = 0;  // its target: attacks its first frame makes come during the call

// Sender: each event goes once, on the reliable channel's motion stream, so the other game plays them in our order
// (a motion chain on one copy); the frame's new events share one message, a burst a few (TODO 1.188).
struct Queued {
    Event e;
    int sent;
};
constexpr int kSendRing = 128;    // a Limit's burst waits here (Duck Flare starts 21 rockets in one frame, F510)
constexpr int kSendPerFrame = 4;  // messages a frame: far from the reliable window's 128 in flight (a full one = link gone)
Queued g_queue[kSendRing];
int g_queueNext = 0;
std::uint32_t g_nextId = 1;
std::uint32_t g_sent = 0, g_notSentLogs = 0;
// Captures whose source was our paired copy; frames one waited.
std::uint32_t g_sourcePaired = 0, g_sourceWaits = 0;
// Sender: a capture whose source world sync hasn't numbered yet. A script that makes an actor often has it capture
// in its first update (the Twin Lords' ice block: made at frame 5607, freezes Aladdin at 5608), and world sync numbers
// it right after that update (WorldSyncAfterUpdate): so it waits a few frames for the number, then goes with its time.
constexpr int kNumberFrames = 5;
struct Unnumbered {
    Event e;
    std::uintptr_t target, source;
    std::uint8_t role;
    std::uint32_t at;  // when it was played (our clock)
    int frames;
    live::Held targetHeld, sourceHeld;
};
Unnumbered g_unnumbered[8];
std::uint32_t g_numberedLate = 0, g_neverNumbered = 0, g_numberSourceGone = 0, g_numberTargetGone = 0;

// Receiver.
struct Pending {
    Event e;
    std::uint64_t arrived;
    bool modeHeld = false;  // counted once as held for the field's effect mode (TODO 1.403)
};
constexpr int kWaitMax = 128;  // a Limit's burst waits for its time here (16 dropped Duck Flare's, TODO 1.188)
Pending g_pending[kWaitMax];
int g_pendingCount = 0;
struct Kept {  // a copy playing a motion the peer sent, until the peer's pose leaves it
    std::uintptr_t actor, bank;
    int motion;
    std::uint64_t tick;
    bool spell;  // a spell's cast motion (bank 0): kept while the peer's motion is the same. Setting it again
                 // restarts it, which ends the effects the spell started on it, and the spell's script then used
                 // a freed effect (friend crash exe+0x2C2830, rcx 0xEFACCAFE..., bench 2026-10-12 22:10:59)
    bool limit;  // a Limit's motion: our Limit preload waits while the actor plays it (HookLimitPreload)
    // A capture by a ride each game runs for its own player (world_sync.cpp's carriers, the skateboard; TODO 1.200):
    // our own board, whose motion set has the rider's moves, and its object id. Checked with IsSource before each use (in
    // the actor list, the same object, its motion set its own), so a board the game freed or reused is let be.
    std::uintptr_t ride;
    std::uint32_t rideObj;
    float rideTime;  // the rider's place in its motion at our last look: a fall back = the same trick started again
};
Kept g_kept[4];
std::uint32_t g_played = 0, g_skipped = 0, g_playLogs = 0, g_skipLogs = 0, g_attacksDropped = 0;
std::uint64_t g_statsTick = 0;
std::uint32_t g_statsSeen = 0;
// Lost to a full list (TODO 1.188): unsent events written over; waiting ones dropped (by DropOrder: motions, effect
// end calls, effect starts and hits); live effects' slots written over (ours as the doer, theirs as the receiver).
std::uint32_t g_sendOverwritten = 0, g_waitDrops[3] = {}, g_ourFxOverwritten = 0, g_theirFxOverwritten = 0, g_lostSeen = 0;
// The Limit's effects: the game passes the Limit object's PAX instance (limit +0x18: PAX, its entries, then the
// effects it made; filled by exe+0x2C6320, which also links it into a game list by handle), and the motion's
// triggers start effects from it (exe+0x40DD70 -> exe+0x2C6B30). Our copy has no Limit object: pointing the game at
// the PAX alone crashed there (bench 2026-10-12 21:04, exe+0x2C6B60 read a null entry list). An empty instance makes
// the triggers start nothing (exe+0x40DD70 checks its PAX for 0): the copy moves without the Limit's sparkles.
std::uint64_t g_noEffects[8] = {};
// The other player's Limit's effects in our game (TODO 1.31, EFFECT_SYNC_PLAN 7, F470): a whole holder of our own,
// filled from our copy of the Limit's PAX as the game fills its Limit's (exe+0x3D96D0, L258). The Limit's landed hits
// are made from it at the sender's place (kHitLimit), and with KH2COOP_LIMIT_FX_TRIGGERS=1 the replayed motion's
// triggers too (L257: they send key 0x10 to the actor's own script, not read yet, so off by default). Static memory:
// motion states keep the pointer raw (L257), so it is never freed; it costs one handle-table slot (L259).
// Kept rule (LimitFxLive): its +0 is still the PAX we filled it with, the game still lists it, that PAX's file is the
// same live entry, and the room is the same. It is ended (its effects killed, unlinked) while the file is in place:
// before a group free or layout that could free or move the file (copy_blade.cpp calls MotionMirrorFileChange), when
// our Limit preload may run again, and on a room change.
constexpr std::uint32_t kHitLimit = 3;            // a kKindHit's source: the Limit's own holder
alignas(16) std::uint8_t g_limitFx[0x30] = {};
std::uintptr_t g_limitFxPax = 0, g_limitFxEntry = 0;  // what it was filled with, and the file entry holding that
std::uint16_t g_limitFxRoom = 0;
std::uint32_t g_limitFxEpoch = 0;  // the load it was filled in: a reload of the same room ends it too (8.15)
bool g_limitFxHits = false, g_limitFxTriggers = false, g_limitFxScript = false;
std::uint32_t g_limitHitsSent = 0, g_limitHitsPlayed = 0, g_limitHitsSkipped = 0, g_limitFxFills = 0;
// The Limit script's own effects (L260, KH2COOP_LIMIT_FX_SCRIPT=1): its three start calls (2/57 plain, 2/58 at a
// place, 2/59 bound) all make them from the running Limit's holder through exe+0x3D9B60(limit, id, a, owner), then
// the script places them (trap_effect_set_pos, mostly in the same frame) and ends them (kill, fadeout, loop end, loop
// end + kill). The doer's game numbers each start, sends it at the end of its frame with the effect's place and its
// owner, then each end call on it; the other game makes it from its holder with the same call (our holder - 0x18 as
// the 'Limit': the call only adds 0x18) and runs the end calls on it by number, as world mirror does (E2 a).
// Kept rules: doer: the script's handle, while the effect keeps the part it had at its start (another part = the
// handle went to a new effect). Receiver: the effect's record is still on our holder with the same effect, and the
// effect keeps its part (or, for a kill, ran out by itself: the kill finishes it, world_mirror.cpp EndedNotFinished).
// Their moves after the start (TODO 1.189, DECISIONS E5, KH2COOP_LIMIT_FX_MOVES=1): the start carries the rotation too,
// and while an effect lives the doer polls its place and rotation each frame and sends them as latest-value states for
// 3 frames after each change ("KH2s" list 1, as Wisdom's shots), read only while it keeps its start's part. Not sent: an
// effect whose record the game re-places itself every frame (record +0x70 bit 1, or bits 0 and 4 = 1 and 0: the bound
// 2/59 ones, F521, L303), which the other game re-places on its own owner. The receiver writes a state while the effect
// is still the one it made (the rule above), never an older one than the last it wrote (packets come out of order).
// shortcut: scale (0/39), colour (0/67) and pause (0/66) aren't sent: no Limit was seen using them (F519); add a field
// once one does (pause as an end-call event, never a vector call).
constexpr std::uintptr_t kLimitEffectStart = 0x3D9B60;  // (limit, id, a, owner): exe+0x2C6B30(limit + 0x18, id, a, 1, 30000, owner)
constexpr std::uint64_t kTagAddr = 0x52444140ull << 32;  // a script value's tag for an address ("@ADR")
constexpr std::uintptr_t kFxFlags = 0xC, kFxPart = 0x30;   // effect: +0xC bit 16 = killed, +0x30 its part (+0: place)
constexpr std::uint32_t kFxKilled = 0x10000;
struct OurFx {  // doer: an effect our Limit's script started
    std::uint32_t handle, n, id, a;
    std::uintptr_t part, owner;
    std::uint8_t start, role;  // the start call (57 / 58 / 59), the owner's role
    bool sent;
    // Its moves (KH2COOP_LIMIT_FX_MOVES): its record on our Limit's holder (0: not found), whether the last poll found
    // it there and its flags, the place and rotation last polled, the frames they changed, and the frames its latest
    // state still goes (3 after each change).
    std::uintptr_t record;
    bool listed;
    std::uint32_t flags, changed;
    float place[4], rot[4], before[4], beforeRot[4];  // the last polled, and the one before it (the trace)
    std::uint8_t sendsLeft;
    std::uint32_t b;  // start kShotStartBound: the call's 4th number
};
constexpr int kFxRing = 128;  // live effects of one Limit (Duck Flare: 295 starts, dozens alive at once)
OurFx g_ourFx[kFxRing] = {};
std::uint32_t g_ourFxNext = 0, g_ourFxCount = 0;  // the next slot; the last number given
struct TheirFx {  // receiver: an effect we made for the other player's Limit
    std::uint32_t n;
    std::uintptr_t fx, record, part;
    float from[3];          // where it was made (the bench's trace)
    std::uint32_t lastMs;   // the doer's time of its newest place written here (its start's, then its states')
    std::uintptr_t holder;  // the prop's own (kShotStartBound), 0: our holder of that Limit
};
TheirFx g_theirFx[kFxRing] = {};
int g_theirFxNext = 0;
// A Limit's own prop (TODO 1.501: Jack Sparrow's F_EX040_SPARROW, Riku's P_EH010): the Limit's script makes it (1/0),
// puts it on Sora or lets it go, plays its motions and binds effects to it (2/59, or 1/87 from its own). The doer looks
// at it each frame and sends what changed; the watcher makes its own from the object's files in a negative group of ours
// (form_look.cpp), which no drop of the game's takes, and puts it in the same state. Only one with no script of its own,
// so nothing thinks on ours, and its motions' attacks aren't made (HookMotionAttack): the doer's game deals the damage.
// Tron's P_TR010 has a script, no model and is never put on Sora: nothing to see, not sent.
// Kept rule, both sides: live::Kept with its take. The watcher's goes with the doer's, else at that Limit's end; a load
// takes it with the room.
// shortcut: one prop at a time (each Limit has one); a list by number once a Limit makes two.
enum : std::uint32_t { kPropGone = 1, kPropHidden = 2, kPropMotion = 4 };  // Event::hitB; kPropMotion: start it (again)
constexpr std::uint8_t kPropType = 9;  // both props' object type (battle NPC, L177)
struct OurProp {  // doer
    std::uintptr_t actor;
    live::Held held;
    std::uint32_t n, obj;
    bool sent;
    Event last;  // the state sent last
    float time;  // its motion's time at the last look: a fall back = started again
    int frames;  // since the last one sent
};
OurProp g_ourProp = {};
struct TheirProp {  // watcher
    std::uint32_t n, obj;  // the doer's number and object, 0: none
    std::uint64_t since;
    std::uint32_t epoch;
    std::uintptr_t actor;  // 0: its files are on their way, or `failed`
    live::Held held;
    Event want;            // its state in the doer's game
    bool dirty, motion;    // `want` isn't on ours yet; its motion starts then
    bool failed, leaving;
};
TheirProp g_theirProp = {};
struct {
    std::uint32_t obj, epoch;
    int group;
} g_propFiles = {};  // kept for the room: the Limit's next use has them
std::uint32_t g_propLogs = 0;
std::uint32_t g_propCount = GetTickCount();  // our numbers: never those of the game before a restart
std::uint32_t g_propOver = 0;                // watcher: the number that ended last; a later word about it is void
constexpr std::uint64_t kPropWaitMs = 1000;  // how long that Limit's effects wait for ours to be made
std::uint32_t g_scriptFxSent = 0, g_scriptFxEnds = 0, g_scriptFxMade = 0, g_scriptFxSkipped = 0, g_scriptFxEndsRun = 0,
              g_scriptFxEndsGone = 0;
bool g_limitFxMoves = false, g_movesTrace = false;  // KH2COOP_LIMIT_FX_MOVES; its per-effect lines (KH2COOP_DEBUG)
struct MovesStats {  // per Limit: ours as the doer, and the other player's as the receiver
    bool ran;
    std::uint32_t effects, changed, gamePlaced, sent, held, mostInFrame, traced;
};
MovesStats g_moves = {};
struct TheirMoves {
    std::uint32_t applied, noEffect, stale;
};
TheirMoves g_theirMoves = {};
std::uint32_t g_holderWalkMax = 0, g_theirTraced = 0, g_statesBad = 0;
// Wisdom's shots, its body's own script effects (F496, F497; DECISIONS E4 c; KH2COOP_FORM_FX_SHOTS=1): the doer's game
// numbers each effect its Wisdom body's script starts (1/21), sends it at the end of its frame with the effect's place
// and rotation, then each end call on it (as the Limit script's), and while it lives its place and rotation each frame
// as a latest-value state ("KH2s", unreliable: a lost one is made up by the next). The other game makes it on the
// copy's own holder, which form_look.cpp keeps filled from the same body's file, and runs the ends on it; its landed
// hits too (kHitForm; the other forms' hit sparks the copy makes itself, bench fx_sync1).
// Kept rules: doer: the script's handle, while its effect keeps the part it had at its start (none: it ran out, kept
// for its kill). Receiver: a shot is only touched while the copy is the same live actor, its holder still holds the PAX
// the shot was made from, the shot's record is still on that holder with the same effect, and the effect keeps its
// part (ShotStill); while the copy is paused (a menu) its ends wait on the shot and its 3 s don't run.
// Limit Form's body too (TODO 1.183, your pick 2026-11-15): its four Limits run from its own script, with volleys of
// 17-25 starts by 1/21 in one frame (F499), hence the 64 slots.
// Its starts at a place (1/22, exe+0x3B66C0) go as 1/21's, the place sent with them; its starts bound to the body
// (1/87, exe+0x3B6670 with no attach) are made bound on the copy and get no states: the game places them.
constexpr std::uint32_t kShotStart = 121;          // a kKindFormFx's source for a start (1/21); else the end call's index
constexpr std::uint32_t kShotStartBound = 187;     // ... for a start bound to the body (1/87)
constexpr std::uint32_t kShotStartWeapon = 249;    // ... for one of the body's effects bound to its weapon (1/149)
constexpr std::uint32_t kHitWeapon = 5;            // a kKindHit's source: our thrown weapon's own holder (TODO 1.205)
// A kKindHit's sources 6 to 8: the friend's own Sora's landed hit, made from its body (6) or one of its two weapons
// (TODO 1.277 step 3). The copy's swing lands none on the host's enemies now, so the hits' effects come by their cause
// (E1): the friend's game sends each one its Sora makes, the host's makes it from the copy, and what the copy's own
// swing would still make there is dropped. KH2COOP_SORA_HIT_FX=0: off (both PCs).
// The host's Sora sends only its swings' map contacts (kMapContact, exe+0x3D1960; TODO 1.305): its recoil reaches the
// friend's copy before that copy's own swing touches the wall, so no spark was made there.
constexpr std::uint64_t kMapContact = 0x102;  // hit masks 2 and 0x100: a swing touched the map, no actor
constexpr std::uint32_t kHitSora = 6;
bool g_soraHitFx = false;
// A kKindHit's sources 9 and 10 (TODO 1.304, your pick 2026-12-07 'Host's only'): the enemies' hits on the friend's
// Sora land in the host's game, on the copy; the friend's game lands few of them (the Twin Lords' fireballs there hit
// nothing). So their effects are the host's, as the companions' (E2b): the host sends each effect made for a hit on the
// copy, from the attacker's holder (9, named by its object) or the victim's own (10), its place as an offset from the
// copy, and the friend makes it at its own Sora; the friend's game drops its own for a hit the host owns
// (WorldSyncHostOwnsOurHits), not one by a boss running its own brain here (Final Xemnas's move, TODO 1.318). Heals
// (attack kinds 5-6) stay as they were. KH2COOP_HITS_ON_US_FX=0: off (both PCs).
constexpr std::uint32_t kHitOnUs = 9, kHitOnUsOwn = 10;
// A kKindHit's source 11 (TODO 1.388, your OK 2026-12-09 'a sender like 1.304's'): a clash spark between a Sora's attack
// and a host enemy's (Sephiroth's block, a deflected swing; F1231). The host's game draws them for both Soras, the
// friend's only for attacks it also has, e.g. not a script's 1354 (F1229), and both draw a deflected swing (F1232). So
// they're the host's: it sends each one, hitA = its entry, hitB = 1 on the copy (made at the friend's own Sora) or 0 on
// our Sora (made at the friend's copy of it), place = from that Sora; the friend's game drops its own on that copy with an
// enemy it doesn't run. On the friend's Sora both games' count: ShownAlready. KH2COOP_CLASH_FX=0: off (both PCs).
constexpr std::uint32_t kHitClash = 11;
// Sources 12 and 13 (TODO 1.402, your pick 2026-12-10 'General, host's only'): 9 and 10 for the host's own Sora. Its
// hits land in the host's game (a script's attack like Sephiroth's combo 1354 only there, F1229); the host sends each
// effect made for one, the friend makes it at its copy of the host's Sora and drops its own for a hit on that copy by an
// enemy the host runs. KH2COOP_HOST_HITS_FX=0: off (both PCs); KH2COOP_HOST_HIT_LOG=1: a line per event.
constexpr std::uint32_t kHitOnHost = 12, kHitOnHostOwn = 13;
// The host's count of what a Sora's Reflect has blocked so far (TODO 1.404): hitA the count, hitB 1 = the friend's Sora
// (the copy in the host's game), 0 = the host's; hitC the cast, by its caster's event id. Host projectiles have no attack
// in the friend's game, so its own barrier counted 0 there and the script made no burst.
constexpr std::uint32_t kHitBlocks = 14;
struct Reflect {  // the barrier of one Sora's last cast here: [0] our own, [1] the copy's
    std::uint32_t cast, tied, attack, count;  // the newest cast; the one `attack` (its barrier's handle) belongs to
    std::uint64_t readAt;                     // the script's last look at the count
    float radius;                             // its barrier's (TODO 1.494)
};
Reflect g_reflect[2];
struct BlockCount {
    std::uint32_t cast, count, epoch;  // the room load it came in
    bool copy;
};
BlockCount g_blockCounts[8];  // friend: from the host; a cast on the copy waits for its moment, so its count can be first
int g_blockCountNext = 0;
std::uint32_t g_blocksSent = 0, g_blocksUsed = 0, g_blocksLate = 0;
bool g_testNoBlocks = false;  // KH2COOP_TEST_NO_BLOCKS=1 (bench only): the host's counts are left out, the old way
bool g_hostHitFx = false, g_hostHitLog = false;
int g_testHostHitMiss = 0;  // KH2COOP_TEST_HOST_HIT_MISS=1 (bench, friend): as if no copy of the host's Sora were here
// TODO 1.403: a motion started while another scene owns the effects (mode 3: the save menu, world_mirror.cpp's note) fires
// its triggers' effects as that scene's and faults (L2294). Its replay waits for mode 1 up to kLateMs, then is skipped.
int g_testMotionModeMiss = 0;  // KH2COOP_TEST_MOTION_MODE_MISS=1 (bench): as if the effects were never in mode 1
std::uint32_t g_motionModeHeld = 0, g_motionModeSkipped = 0;
std::uint32_t g_hostHitSent = 0, g_hostHitPlayed = 0, g_hostHitDropped = 0, g_hostHitLogged = 0;
// Your word 2026-12-10, 'the host sends everything': what the host saw and didn't send, what the friend couldn't make.
std::uint32_t g_hostHitSeen = 0, g_hostHitNoFx = 0, g_hostHitCompanion = 0, g_hostHitNoHolder = 0;  // host
std::uint32_t g_hostHitKept = 0, g_hostHitKeptMode = 0, g_hostHitSkips = 0;  // friend: its own kept (runs the attacker / no field mode)
constexpr std::uintptr_t kHitFxRing = 0x3D9BE0;  // (effect): into the game's ring of 8 hit effects, which ends the 9th
bool g_clashFx = false;
int g_testClashMiss = 0;  // KH2COOP_TEST_CLASH_MISS=1 (bench, friend): every spark finds no effect set (its skip)
std::uint32_t g_clashSent = 0, g_clashPlayed = 0, g_clashDropped = 0, g_clashTwice = 0, g_clashFxLogged = 0;
bool g_onUsFx = false;
std::uintptr_t g_hitVictim = 0;  // inside exe+0x3D1B40: the copy, Mickey or our Sora (host); our Sora or the copy (friend)

// Friend: our copy of the host's Sora, also while the game holds its update for a few frames (at a clash the 1.388
// sparks on it were all skipped in the Large Body bench, MODLOG session 100): PuppetCopyDrawn's checks.
std::uintptr_t CopyHere() { return PuppetCopyDrawn(); }
std::uint32_t g_onUsSent = 0, g_onUsPlayed = 0, g_onUsDropped = 0, g_onUsNoHolder = 0, g_onUsLogged = 0;
std::uint32_t g_soraHitsSent = 0, g_soraHitsPlayed = 0, g_copyHitFxDropped = 0, g_soraHitsLogged = 0;
constexpr std::uint32_t kHitForm = 4;              // a kKindHit's source: our Wisdom body's own holder
constexpr int kWisdomForm = 2, kLimitForm = 3;   // form numbers (F311)
// A form body whose own script fires shots: this world's Wisdom or Limit Form body, from the world's form record (each
// costume world has its own bodies, F591, F1146; the base ones' ids alone sent nothing there, TODO 1.205).
bool LimitBody(std::uint32_t obj) { return FormLookFormOf(obj) == kLimitForm; }
bool ShotBody(std::uint32_t obj) {
    int form = FormLookFormOf(obj);
    return form == kWisdomForm || form == kLimitForm;
}
constexpr std::uint32_t kShotMagic = 0x7332484B;   // "KH2s": script effects' place and rotation (shots, Limit effects)
constexpr std::uint16_t kShotVersion = 2;          // v2: the list byte (the Limit script's effects, TODO 1.189)
constexpr std::uint64_t kShotTimeoutMs = 3000;     // a shot flies 33 frames at most (F497): one still here lost its end
bool g_formShots = false;
struct OurShot {  // doer
    std::uint32_t handle, n, id, a, b, obj;
    std::uintptr_t part;
    float place[4], rot[4];  // as last sent
    std::uint8_t sendsLeft;  // frames its latest state still goes (3 after each change)
    bool sent;
    std::uint16_t room;
    std::uint64_t at;  // its start (our clock)
    std::uint8_t bind;  // 0: placed by our states; 1: on the body (1/87); 2: on the body's weapon (1/149)
};
OurShot g_ourShots[64] = {};
std::uint32_t g_shotCount = 0;
struct TheirShot {  // receiver
    std::uint32_t n, obj;  // its number, the doer's form body object
    std::uintptr_t fx, record, part, copy, pax;
    std::uint64_t at;
    std::uint16_t room;
    std::uint32_t due, dueB, dueC;  // an end call that came while our copy was paused, run once it isn't
    std::uint32_t lastMs;           // the doer's time of its newest place written here
};
TheirShot g_theirShots[64] = {};
#pragma pack(push, 1)
struct ShotPacket {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build, senderMs;
    std::uint16_t room;
    std::uint8_t list;  // whose numbers: kListShots (OurShot's) or kListLimitFx (OurFx's)
    std::uint8_t count;
};
struct ShotEntry {
    std::uint32_t n;
    float place[4], rot[4];
};
#pragma pack(pop)
enum : std::uint8_t { kListShots = 0, kListLimitFx = 1, kListWeapon = 2, kListAllyWeapon = 3 };  // 2: our thrown Keyblade (entry 1); 3: a companion's thrown weapon
std::uint64_t g_weaponAt = 0;  // watcher: when the other player's thrown Keyblade's last state was applied
std::uint32_t g_weaponSent = 0, g_weaponApplied = 0;
constexpr int kStatesPerPacket = 32;
// 1,200 bytes at most, under a VPN's MTU (no IP fragments, world_sync.cpp kMaxPartBytes).
static_assert(sizeof(ShotPacket) + kStatesPerPacket * sizeof(ShotEntry) <= 1200, "a states packet fits the MTU");
constexpr int kStatePacketsPerFrame = 2;  // all lists together (Duck Flare: 21 states in a frame at most, F510)
constexpr int kStateRing = 1024;          // receiver: about 46 frames of Duck Flare's states
struct ShotState {  // receiver: an entry waiting for the doer's time our copy is shown at
    std::uint32_t senderMs;
    std::uint64_t arrived;
    std::uint16_t room;
    std::uint8_t list;
    ShotEntry e;
};
ShotState g_shotStates[kStateRing];
int g_shotHead = 0, g_shotTail = 0;
std::uint32_t g_shotsSent = 0, g_shotEndsSent = 0, g_shotStatesSent = 0, g_shotsDropped = 0, g_formHitsSent = 0,
              g_shotsMade = 0, g_shotsSkipped = 0, g_shotEndsRun = 0, g_shotEndsGone = 0, g_shotStatesApplied = 0,
              g_shotStatesNoShot = 0, g_shotTimeouts = 0, g_formHitsPlayed = 0, g_formHitsSkipped = 0, g_shotEndsHeld = 0,
              g_shotStatesStale = 0;
// Limit files found by their contents at another address than the sender's (FindBar), and recent misses.
struct FoundBar {
    std::uint32_t fileHash, namesHash;
    std::uintptr_t bar;     // 0 = not found
    std::uint64_t tick;     // when it was looked for (a miss is looked for again after 5 s)
};
FoundBar g_foundBars[8] = {};
int g_foundNext = 0;
// The other player's Limit files by name (TODO 1.60, F515: a game in a Drive Form holds no Limit file, and showed
// nothing of the other player's Limit). The doer sends its file's path ahead of the Limit's motions; when our game has
// no loaded file with those contents, it asks the game's loader for that path into a group of ours (form_look.cpp's
// negative groups, kept for the room), holds the events meanwhile, and plays them from our copy once it is in.
// Nothing of the game's is kept: the file is found again by its contents among our group's loaded files.
enum : std::uint8_t { kFileKnown = 0, kFileWanted, kFileAsked, kFileLoaded, kFileFailed };
struct TheirFile {
    bool used;
    std::uint8_t state;
    std::uint16_t room;     // where it was wanted (our groups go with the room)
    std::uint32_t fileHash, namesHash;
    int group;              // ours, once asked
    std::uint64_t since;    // when it was wanted
    char path[56];          // as the doer's game names it
};
TheirFile g_theirFiles[4] = {};
int g_theirFileNext = 0;
bool g_fileOnDemand = true;                    // KH2COOP_LIMIT_FILE_ON_DEMAND=0: off (the watcher shows nothing, as before)
constexpr std::uint64_t kFileWaitMs = 3000;    // events wait this long for it at most
std::uint32_t g_filesAsked = 0, g_filesLoaded = 0, g_filesFailed = 0;
// Spells cast on our copy: its newest one (the cast trigger lets it go once), and the attacks its script made.
std::uintptr_t g_castActor = 0, g_castEntry = 0;
std::uint32_t g_castSpell = 0;
bool g_castTriggered = false;
bool g_casting = false;  // inside our cast call: its cast motion may go through the puppet's motion block
std::uintptr_t g_quietAttacks[32] = {};
std::uint32_t g_copyPulls = 0;  // TODO 1.363: the friend's pulls let through on our enemies
bool g_testPullRemovesCopy = false, g_pullRemovedCopy = false;  // KH2COOP_TEST_PULL_REMOVES_COPY=1 (bench only)
int g_quietNext = 0;
std::uintptr_t g_hostOnlyAttacks[64] = {};  // MotionMirrorNoteHostOnly; an entry goes when its memory is made an attack again
int g_hostOnlyNext = 0;
std::uint32_t g_spellsSent = 0, g_spellsCast = 0, g_quietMade = 0, g_quietHits = 0, g_castTriggers = 0;
std::uint32_t g_limitlessHits = 0;  // hits stopped: a Limit's attack with no Limit running here (TODO 1.118)
std::uint32_t g_carrierHits = 0;    // hits stopped: a ride (world_sync.cpp's carriers) taking the copy (TODO 1.126)
std::uint64_t g_holdingHitLog = 0;  // tick of the last 'holds our Sora: no hit' line: one a second (TODO 1.257)
int g_debugCast = -1;  // test command: our Sora casts the spell of this slot (0-5) next frame

std::uint16_t Room() { return ReadAt<std::uint16_t>(ExeBase() + game::kNow); }

std::uint32_t ExeOffset(std::uintptr_t p) {
    std::uintptr_t exe = ExeBase();
    return p > exe && p < exe + 0x3000000 ? static_cast<std::uint32_t>(p - exe) : 0;
}

std::uint32_t ObjId(std::uintptr_t a) {
    __try {
        std::uintptr_t row = ReadAt<std::uintptr_t>(a + game::kObjRow);
        return ExeOffset(row) ? ReadAt<std::uint32_t>(row) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

const char* Model(std::uintptr_t a) {
    __try {
        std::uintptr_t row = a ? ReadAt<std::uintptr_t>(a + game::kObjRow) : 0;
        return ExeOffset(row) ? reinterpret_cast<const char*>(row + 8) : "?";
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return "?";
    }
}

// The entry count of the BAR at p (the motion files and the Limit file are BARs); 0 if p isn't one.
std::uint32_t BarCount(std::uintptr_t p) {
    if (!ExeOffset(p) && !FormLookLiveFileAt(p)) return 0;  // or in a file of ours below the exe (TODO 1.60)
    __try {
        return std::memcmp(reinterpret_cast<const void*>(p), "BAR", 3) == 0 ? ReadAt<std::uint32_t>(p + 4) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// What a BAR holds, the same in both games: its entry count and each 16-byte entry (from +0x10: u16 type, u16, char
// name[4], u32 where its data is, u32 size) without the data's place, which the game rewrites in a file in use.
// `names` leaves out the sizes too (a fallback, in case a size also changes in use).
struct BarPrint {
    std::uint32_t full, names;
};

bool PrintBar(std::uintptr_t bar, std::uint32_t count, BarPrint& out) {
    if (!count || count > 4096) return false;
    __try {
        std::uint32_t full = 2166136261u ^ count, names = full;
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto* entry = reinterpret_cast<const std::uint8_t*>(bar + 0x10 + 0x10 * i);
            for (int k = 0; k < 16; ++k) {
                if (k >= 8 && k < 12) continue;
                full = (full ^ entry[k]) * 16777619u;
                if (k < 8) names = (names ^ entry[k]) * 16777619u;
            }
        }
        out = {full, names};
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Readable(const MEMORY_BASIC_INFORMATION& mi) {
    constexpr DWORD kRead = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                            PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return mi.State == MEM_COMMIT && (mi.Protect & kRead) && !(mi.Protect & (PAGE_GUARD | PAGE_NOACCESS));
}

// The BARs in [from, to) (16-byte steps) with this many entries and these contents, in a file the game has loaded and
// in place: the first full match, else the only one whose names match. Counts the name matches in `namesHits`, and in
// `stale` the matches no loaded file holds (a copy left behind by a move or a let-go file).
std::uintptr_t ScanBars(std::uintptr_t from, std::uintptr_t to, std::uint32_t count, std::uint32_t fileHash,
                        std::uint32_t namesHash, std::uintptr_t& namesOnly, int& namesHits, int& stale) {
    __try {
        for (std::uintptr_t q = (from + 15) & ~std::uintptr_t(15); q + 16 <= to; q += 16) {
            if ((*reinterpret_cast<const std::uint32_t*>(q) & 0xFFFFFF) != 0x524142 ||  // "BAR"
                *reinterpret_cast<const std::uint32_t*>(q + 4) != count)
                continue;
            BarPrint p;
            if (!PrintBar(q, count, p) || (p.full != fileHash && p.names != namesHash)) continue;
            if (!FormLookLiveFileAt(q)) {
                ++stale;
                continue;
            }
            if (p.full == fileHash) return q;
            namesOnly = q;
            ++namesHits;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}

// One BAR, for the log: where, how many entries, its prints and its first entries' names.
void LogBar(const char* what, std::uintptr_t bar, std::uint32_t count) {
    BarPrint p{};
    char names[48] = {};
    __try {
        PrintBar(bar, count, p);
        for (std::uint32_t i = 0, n = 0; i < count && i < 4; ++i)
            n += std::snprintf(names + n, sizeof(names) - n, "%s%.4s", i ? " " : "",
                               reinterpret_cast<const char*>(bar + 0x10 + 0x10 * i + 4));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    Log("motion mirror: %s exe+0x%X: %u entries, contents %08X, names %08X, first entries %s", what, ExeOffset(bar), count,
        p.full, p.names, names);
}

// Research, after a miss: the BARs in the exe's memory with about as many entries (motion files have 200-400).
void LogBarsLike(std::uint32_t count) {
    std::uintptr_t exe = ExeBase(), end = exe + 0x3000000;
    int logged = 0;
    for (std::uintptr_t p = exe; p < end && logged < 16;) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(reinterpret_cast<const void*>(p), &mi, sizeof(mi))) break;
        std::uintptr_t regionEnd = reinterpret_cast<std::uintptr_t>(mi.BaseAddress) + mi.RegionSize;
        if (regionEnd > end) regionEnd = end;
        if (Readable(mi)) {
            __try {
                for (std::uintptr_t q = (p + 15) & ~std::uintptr_t(15); q + 16 <= regionEnd && logged < 16; q += 16) {
                    if ((*reinterpret_cast<const std::uint32_t*>(q) & 0xFFFFFF) != 0x524142) continue;
                    std::uint32_t c = *reinterpret_cast<const std::uint32_t*>(q + 4);
                    if (c + 20 < count || c > count + 20) continue;
                    LogBar("  a BAR like it:", q, c);
                    ++logged;
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
        }
        p = regionEnd;
    }
    if (!logged) Log("motion mirror:   no BAR with %u +/- 20 entries in the exe's memory", count);
}

// Receiver: a BAR in our game with the sender's Limit file's contents (it holds the party's Limit files from the room
// load, VERIFIED_OFFSETS 'Limit motions'), in a file the game has loaded and in place, or 0. The exe's memory (where
// those files are, e.g. exe+0x1A42AD0) is scanned once per file; the result is kept while that file stays live.
std::uintptr_t FindBar(std::uint32_t count, std::uint32_t fileHash, std::uint32_t namesHash, std::uint32_t theirs) {
    std::uint64_t now = GetTickCount64();
    for (FoundBar& f : g_foundBars) {
        if (f.fileHash != fileHash || f.namesHash != namesHash || !f.tick) continue;
        BarPrint p;
        if (f.bar && FormLookLiveFileAt(f.bar) && BarCount(f.bar) == count && PrintBar(f.bar, count, p) &&
            p.names == namesHash)
            return f.bar;
        if (!f.bar && now - f.tick < 5000) return 0;
        f = {};  // moved or gone: look again
    }
    std::uintptr_t exe = ExeBase(), end = exe + 0x3000000, found = 0, namesOnly = 0;
    int namesHits = 0, stale = 0;
    for (std::uintptr_t p = exe; p < end && !found;) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(reinterpret_cast<const void*>(p), &mi, sizeof(mi))) break;
        std::uintptr_t regionEnd = reinterpret_cast<std::uintptr_t>(mi.BaseAddress) + mi.RegionSize;
        if (regionEnd > end) regionEnd = end;
        if (Readable(mi)) found = ScanBars(p, regionEnd, count, fileHash, namesHash, namesOnly, namesHits, stale);
        p = regionEnd;
    }
    // Our own load of it (TODO 1.60): among the loaded files of the group we asked it into.
    bool ours = false;
    for (const TheirFile& t : g_theirFiles) {
        if (found || !t.used || t.state != kFileLoaded || t.fileHash != fileHash || t.namesHash != namesHash) continue;
        std::uintptr_t from = 0;
        std::uint64_t size = 0;
        for (int i = 0; !found && FormLookCopyFileSpan(t.group, i, &from, &size); ++i)
            found = ScanBars(from, from + size, count, fileHash, namesHash, namesOnly, namesHits, stale);
        ours = found != 0;
    }
    if (!found && namesHits == 1) found = namesOnly;
    // A miss with a left-behind copy isn't kept: the live file may be read in or placed a moment later.
    if (found || !stale) g_foundBars[g_foundNext++ % 8] = {fileHash, namesHash, found, now};
    const char* who = g_host ? "friend" : "host";
    if (found) {
        Log("motion mirror: the %s's Limit file (exe+0x%X there, %u entries) is at %s%llX in our game (found by its "
            "contents%s%s)", who, theirs, count, ExeOffset(found) ? "exe+0x" : "0x",
            static_cast<unsigned long long>(ExeOffset(found) ? ExeOffset(found) : found),
            found == namesOnly ? ", names only" : "", ours ? "; our own load of it" : "");
    } else {
        Log("motion mirror: the %s's Limit file (exe+0x%X there, %u entries, contents %08X, names %08X): no loaded file "
            "with the same contents in our game%s; %d left-behind copies no loaded file holds (moved or let go)", who,
            theirs, count, fileHash, namesHash, namesHits > 1 ? " (several with the same names)" : "", stale);
        if (!stale) LogBarsLike(count);
    }
    return found;
}

std::uintptr_t ReadPtr(std::uintptr_t p) {
    __try {
        return ReadAt<std::uintptr_t>(p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool IsPax(std::uintptr_t p) {
    if (!ExeOffset(p) && !FormLookLiveFileAt(p)) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(p), "PAX_", 4) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::uintptr_t ScriptActor() {
    __try {
        std::uintptr_t thread = ReadAt<std::uintptr_t>(ExeBase() + game::kScriptThread);
        return thread ? ReadAt<std::uintptr_t>(thread + 0x60) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The copy's spell script is running now (the copy runs no other script: puppet.cpp HookRunCommand).
bool CopySpellRunning() {
    std::uintptr_t copy = PuppetCloneActor();
    return copy && ScriptActor() == copy;
}

// The spell slot (0-5) that holds `spell` in our game, or -1.
int SpellSlot(std::uint32_t spell) {
    __try {
        for (int i = 0; i < 6; ++i) {
            std::uintptr_t data = ReadAt<std::uintptr_t>(ExeBase() + kSpellSlots + 0x50 * i + 0x48);
            std::uint16_t id = 0;
            if (data && !ReadAny(data + 0x26, &id)) return -1;
            if (data && id == spell) return i;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return -1;
}

void LogSpellSlots() {
    char text[160] = {};
    int n = 0;
    __try {
        for (int i = 0; i < 6; ++i) {
            std::uintptr_t data = ReadAt<std::uintptr_t>(ExeBase() + kSpellSlots + 0x50 * i + 0x48);
            n += std::snprintf(text + n, sizeof(text) - n, " %d:0x%X", i, data ? ReadAt<std::uint16_t>(data + 0x26) : 0);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    Log("motion mirror: our spell slots (slot:spell id, 0 = empty):%s", n ? text : " unreadable");
}

// `entry` is still on the spells' thread list (it's freed when its script ends). Links are handles (+0xC).
bool OnMagicList(std::uintptr_t entry, bool log = false) {
    int n = 0;
    std::uint32_t last = 0;
    bool found = false;
    __try {
        std::uintptr_t e = ReadAt<std::uintptr_t>(ExeBase() + kMagicList);
        for (; e && n < 128; ++n) {
            if (e == entry) {
                found = true;
                break;
            }
            last = ReadAt<std::uint32_t>(e + 0xC);
            e = DecodeHandle(last);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (log)
        Log("motion mirror: spells' thread list: %d entries before %s (last link 0x%08X), head exe+0x%X, tail exe+0x%X",
            n, found ? "ours" : "its end", last, ExeOffset(ReadPtr(ExeBase() + kMagicList)),
            ExeOffset(ReadPtr(ExeBase() + kMagicList + 8)));
    return found;
}

// ---- Sender ----

std::uint8_t RoleOf(std::uintptr_t a, std::uint32_t& where) {
    where = 0;
    if (!a) return kRoleNone;
    if (a == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) return kRoleSora;
    if (a == PuppetCloneActor() || a == PuppetDrivenActor()) return kRoleNone;  // our copy of the peer
    if (g_host || PuppetOurLimitRunning() || PuppetLimitCommand())  // the friend: its own Limit's partner
        for (int slot = 0; slot < 2; ++slot)
            if (a == ReadAt<std::uintptr_t>(ExeBase() + game::kFriendSlots + 8 * slot)) return kRoleCompanion;
    if (!live::Listed(a)) return kRoleNone;
    where = static_cast<std::uint32_t>(a - ExeBase());
    return kRoleSameAddress;
}

void NotSent(const char* what, std::uintptr_t target, int motion, const char* why) {
    if (g_notSentLogs++ < 20) Log("motion mirror: %s motion %d on %s not sent: %s", what, motion, Model(target), why);
}

void Queue(Event& e, std::uintptr_t target, std::uint8_t role, std::uint32_t at = 0) {
    e.id = g_nextId++;
    e.senderMs = at ? at : AvatarLinkNowMs();
    e.room = Room();
    e.targetRole = role;
    e.targetObj = target ? ObjId(target) : 0;  // a Limit script effect with no owner
    Queued& q = g_queue[g_queueNext++ % kSendRing];
    if (q.e.id && !q.sent) ++g_sendOverwritten;
    q.e = e;
    q.sent = 0;
    ++g_sent;
}

// An effect's part while it isn't killed, else 0.
std::uintptr_t FxPart(std::uintptr_t fx) {
    std::uint32_t flags = 0;
    std::uintptr_t part = 0;
    return fx && ReadAny(fx + kFxFlags, &flags) && !(flags & kFxKilled) && ReadAny(fx + kFxPart, &part) ? part : 0;
}

bool EndsScriptFx(std::uint32_t index) { return index == 51 || index == 85; }  // kill, loop end + kill
// A kKindLimitFx that starts one: 2/57 to 2/59, or 1/87 on the Limit's prop.
bool StartsScriptFx(std::uint32_t index) { return (index >= 57 && index <= 59) || index == kShotStartBound; }

bool HolderKeeps(std::uintptr_t record, std::uintptr_t fx, std::uintptr_t holder = 0);

// The latest-value states ("KH2s") going this frame, one list's entries 32 a packet. At most kStatePacketsPerFrame
// packets a frame for both lists together: an entry with no room left isn't sent and goes next frame (its sender keeps
// its sendsLeft).
int g_statePacketsLeft = 0;  // set each frame (MotionMirrorFrame)
struct StateOut {
    std::uint8_t list;
    int n;
    char buf[sizeof(ShotPacket) + kStatesPerPacket * sizeof(ShotEntry)];
};

void StateFlush(StateOut& o) {
    if (!o.n) return;
    ShotPacket p{kShotMagic, kShotVersion, AvatarLinkBuild(), AvatarLinkNowMs(), Room(), o.list,
                 static_cast<std::uint8_t>(o.n)};
    std::memcpy(o.buf, &p, sizeof(p));
    AvatarLinkSendRaw(o.buf, static_cast<int>(sizeof(ShotPacket) + o.n * sizeof(ShotEntry)));
    o.n = 0;
}

// false: no room for it this frame.
bool StateAdd(StateOut& o, std::uint32_t n, const float* place, const float* rot) {
    if (o.n == kStatesPerPacket) StateFlush(o);
    if (!o.n) {
        if (!g_statePacketsLeft) return false;
        --g_statePacketsLeft;
    }
    ShotEntry e{n};
    std::memcpy(e.place, place, sizeof(e.place));
    std::memcpy(e.rot, rot, sizeof(e.rot));
    std::memcpy(o.buf + sizeof(ShotPacket) + o.n++ * sizeof(ShotEntry), &e, sizeof(e));
    return true;
}

// A peer's place or rotation we may write: finite, and not absurdly far (the game's setters zero NaNs for a reason).
// Only x, y, z: the 4th float isn't one (an effect's start sets only those three, exe+0x2C6B30) and was always copied.
bool Sane(const float* v) {
    for (int i = 0; i < 3; ++i)
        if (!(v[i] >= -100000.0f && v[i] <= 100000.0f)) return false;
    return true;
}

// Doer: a start our Limit's script made, with where the effect is now (its start call or the set_pos after it) and
// which way it points (a set_dir in the same frame: Duck Flare's, F522).
void SendScriptFxStart(OurFx& f) {
    f.sent = true;
    std::uintptr_t fx = DecodeHandle(f.handle);
    float* place = FxPart(fx) == f.part ? WorldMirrorFxField(38, fx) : nullptr;
    float* rot = place ? WorldMirrorFxField(41, fx) : nullptr;
    if (!rot) return;  // gone already: nothing to show
    std::memcpy(f.place, place, sizeof(f.place));  // the polls' baseline
    std::memcpy(f.rot, rot, sizeof(f.rot));
    Event e{};
    std::memcpy(e.place, place, sizeof(e.place));
    std::memcpy(e.rot, rot, sizeof(e.rot));
    e.kind = kKindLimitFx;
    e.source = f.start;
    e.hitA = f.n, e.hitB = f.id, e.hitC = f.a;
    e.motion = static_cast<std::int32_t>(f.b);
    Queue(e, f.owner, f.role);
    ++g_scriptFxSent;
}

std::uintptr_t OurBody();

// Doer, each frame (and before a new one is taken): our Limit's prop against what we sent last.
void SendLimitProp() {
    OurProp& p = g_ourProp;
    if (!p.actor) return;
    Event e{};
    e.kind = kKindLimitProp;
    e.source = p.n;
    e.sourceObj = p.obj;
    std::uint32_t on = 0, where = 0;
    std::uintptr_t script = 0;
    if (!LimitSyncOurLimitEffects() || !live::Kept(p.held, p.actor) || !live::ActorStaying(p.actor) ||
        !ReadAny(p.actor + game::kActorMainScript, &script) || script) {
        e.hitB = kPropGone;
        if (p.sent) Queue(e, 0, kRoleNone);
        p = {};
        return;
    }
    if (!ReadAny(p.actor + game::kActorParent, &on)) return;
    const std::uintptr_t parent = on ? DecodeHandle(on) : 0;
    const std::uint8_t role = RoleOf(parent, where);
    // Ours to show once the script puts it on our Sora or partner; never on someone the other game can't name.
    if (parent ? role != kRoleSora && role != kRoleCompanion : !p.sent) return;
    float fade[2] = {1.0f, 0.0f}, time = 0.0f;
    ReadAny(p.actor + game::kActorFade, &fade[0]);
    ReadAny(p.actor + game::kActorFade + 4, &fade[1]);
    std::int32_t playing = 0;
    ReadAny(p.actor + game::kActorMotion, &playing);
    ReadAny(p.actor + game::kActorMotionClock, &time);
    e.motion = playing;
    bool moved = false;
    if (parent) {
        ReadAny(p.actor + game::kActorParent + 4, &where);  // `where` isn't used for these two roles
        e.hitA = where;
    } else {
        float at = 0.0f;
        for (int i = 0; i < 3; ++i) {
            if (ReadAny(p.actor + game::kActorPlace + 4 * i, &at)) e.place[i] = at;
            moved = moved || std::fabs(e.place[i] - p.last.place[i]) > 10.0f;
        }
        if (ReadAny(p.actor + game::kActorEntity + game::kEntityAngle, &at)) e.rot[0] = at;
    }
    if (fade[1] < 0.0f || (fade[0] <= 0.0f && fade[1] <= 0.0f)) e.hitB |= kPropHidden;
    const bool motion = !p.sent || e.motion != p.last.motion || time + 4.0f < p.time;
    p.time = time;
    ++p.frames;
    if (!motion && role == p.last.targetRole && e.hitA == p.last.hitA && !((e.hitB ^ p.last.hitB) & kPropHidden) &&
        !(moved && p.frames >= 6))
        return;
    if (motion) e.hitB |= kPropMotion;
    e.blend = time;
    if (!p.sent && g_propLogs++ < 60)
        Log("motion mirror: our Limit's prop %s goes to the other game (#%u, TODO 1.501)", Model(p.actor), p.n);
    Queue(e, parent, role);
    p.last = e;
    p.sent = true;
    p.frames = 0;
}

// Doer: a script made an actor (1/0). Our Limit's prop if that Limit's script did, or one it hooked on our Sora.
void OnLimitActor(std::uintptr_t a) {
    const std::uintptr_t by = ScriptActor();
    std::uintptr_t row = 0;
    std::uint8_t type = 0;
    if (!a || !LimitSyncOurLimitEffects() || (by && by != OurBody()) || !ReadAny(a + game::kObjRow, &row) || !row ||
        !ReadAny(row + 4, &type) || type != kPropType)
        return;
    SendLimitProp();  // the one before may be on its way out: its end goes first
    if (g_ourProp.actor) return;
    g_ourProp = {a, live::TakeActor(a), ++g_propCount, ObjId(a)};
}

// One of our Limit's effects at its end (end 0: our Limit is over; 1: its slot written over), counted into the
// Limit's summary; with KH2COOP_DEBUG the first 40 of a Limit logged (the bench's moves_check).
void TraceOurFx(const OurFx& f, std::uint32_t end) {
    if (!g_limitFxMoves || !f.sent) return;
    ++g_moves.effects;
    if (!g_movesTrace || g_moves.traced++ >= 40) return;
    char why[24] = "our Limit is over";
    if (end) std::snprintf(why, sizeof(why), end == 1 ? "its slot written over" : "end 0/%u", end);
    // The watcher plays an end before the states due in the same frame: its copy may show the value before the last.
    Log("motion mirror: our Limit script effect #%u (2/%u entry %u, record flags 0x%X%s) %s: changed %u frames; last at "
        "(%.1f, %.1f, %.1f) turned (%.3f, %.3f), before at (%.1f, %.1f, %.1f) turned (%.3f, %.3f)",
        f.n, f.start, f.id, f.flags, f.listed ? "" : ", not on the holder", why, f.changed, f.place[0], f.place[1],
        f.place[2], f.rot[0], f.rot[1], f.before[0], f.before[1], f.before[2], f.beforeRot[0], f.beforeRot[1]);
}

// Doer, from world_census.cpp's script call thunks (after the call): our Limit script's effect starts and the end
// calls on those effects.
void OnLimitTrap(int table, int index, const std::uint64_t* args, int argc, std::uint64_t result) {
    if (table == 1 && index == 0) return OnLimitActor(DecodeHandle(static_cast<std::uint32_t>(result)));
    if (table != 0) {
        const bool onProp = table == 1;  // 1/87 (actor, id, a, b): from the actor's own effects, bound to it
        std::uintptr_t ours = LimitSyncOurLimitEffects();
        std::uint32_t h = static_cast<std::uint32_t>(result);
        if (!ours || argc < (onProp ? 4 : 3) || (onProp && !g_ourProp.actor) ||
            (!onProp && DecodeHandle(static_cast<std::uint32_t>(args[0])) + 0x18 != ours))
            return;
        std::uintptr_t part = FxPart(DecodeHandle(h)), owner = 0;
        if (!part) return;
        std::uint8_t role = kRoleNone;
        if (index == 59 || onProp) {  // bound to an object whose +4 is its actor's handle
            std::uintptr_t obj = DecodeHandle(static_cast<std::uint32_t>(args[onProp ? 0 : 2]));
            std::uint32_t ah = 0;
            owner = obj && ReadAny(obj + 4, &ah) ? DecodeHandle(ah) : 0;
            std::uint32_t where;
            const bool prop = owner && owner == g_ourProp.actor && live::Kept(g_ourProp.held, owner);
            role = prop ? kRoleProp : RoleOf(owner, where);
            if (onProp ? !prop : !prop && role != kRoleSora && role != kRoleCompanion)
                return;  // an owner the other game can't name
        }
        OurFx* f = nullptr;  // the slot with this handle (its old effect is gone), else an empty one, else the next
        for (OurFx& o : g_ourFx)
            if (o.handle == h) f = &o;
        for (int k = 0; k < kFxRing && !f; ++k)  // TODO 1.190: never write over a live one while one is empty
            if (!g_ourFx[k].handle) f = &g_ourFx[k];
        if (!f) {
            f = &g_ourFx[g_ourFxNext++ % kFxRing];
            if (f->handle && FxPart(DecodeHandle(f->handle)) == f->part) {  // alive: its end won't go
                ++g_ourFxOverwritten;
                TraceOurFx(*f, 1);
            }
        }
        *f = {h, ++g_ourFxCount, static_cast<std::uint32_t>(args[1]),
              static_cast<std::uint32_t>(args[index == 57 || onProp ? 2 : 3]), part, owner,
              static_cast<std::uint8_t>(onProp ? kShotStartBound : index), role, false};
        if (onProp) {
            f->b = static_cast<std::uint32_t>(args[3]);
            return;
        }
        std::uintptr_t record = 0;  // the newest record on our holder: this start's, if it holds this effect
        if (g_limitFxMoves && ReadAny(ours + 0x18, &record) && HolderKeeps(record, DecodeHandle(h), ours))
            f->record = record, f->listed = ReadAny(record + 0x70, &f->flags);
        return;
    }
    std::uint32_t h = static_cast<std::uint32_t>(args[0]);
    OurFx* f = nullptr;
    for (OurFx& o : g_ourFx)
        if (h && o.handle == h) f = &o;
    if (!f) return;
    std::uintptr_t part = FxPart(DecodeHandle(h));
    if (part && part != f->part) {  // the handle went to a new effect
        *f = {};
        return;
    }
    if (!f->sent) {
        if (EndsScriptFx(index)) {  // started and ended in one frame: nothing to show
            *f = {};
            return;
        }
        SendScriptFxStart(*f);
    }
    Event e{};
    e.kind = kKindLimitFx;
    e.source = static_cast<std::uint32_t>(index);
    e.hitA = f->n;
    e.hitB = argc > 1 ? static_cast<std::uint32_t>(args[1]) : 0;  // fadeout's two numbers
    e.hitC = argc > 2 ? static_cast<std::uint32_t>(args[2]) : 0;
    Queue(e, 0, kRoleNone);
    ++g_scriptFxEnds;
    if (!EndsScriptFx(index)) return;
    TraceOurFx(*f, index);
    *f = {};
}

// Doer, each frame: one of our Limit's sent effects, its place and rotation against the last polled; a change goes
// as a state for 3 frames. Read only while the effect keeps its start's part (never a field through a null part) and
// its flags only while its record is on our holder with it. An effect the game re-places itself is counted, not sent.
void PollOurFx(OurFx& f, std::uintptr_t ours, StateOut& out, int& added) {
    std::uintptr_t fx = DecodeHandle(f.handle);
    if (!fx || FxPart(fx) != f.part) return;  // ran out, or the handle went to a new effect
    std::uint32_t flags = 0;
    f.listed = f.record && HolderKeeps(f.record, fx, ours) && ReadAny(f.record + 0x70, &flags);
    if (f.listed) f.flags = flags;
    bool gamePlaced = f.listed && ((flags & 2) || (flags & 0x11) == 1);  // F521, L303
    float* place = WorldMirrorFxField(38, fx);
    float* rot = place ? WorldMirrorFxField(41, fx) : nullptr;
    if (!rot) return;
    if (std::memcmp(place, f.place, sizeof(f.place)) || std::memcmp(rot, f.rot, sizeof(f.rot))) {
        std::memcpy(f.before, f.place, sizeof(f.before));
        std::memcpy(f.beforeRot, f.rot, sizeof(f.beforeRot));
        std::memcpy(f.place, place, sizeof(f.place));
        std::memcpy(f.rot, rot, sizeof(f.rot));
        ++f.changed, ++g_moves.changed;
        if (gamePlaced) ++g_moves.gamePlaced;
        else f.sendsLeft = 3;
    }
    if (!f.sendsLeft) return;
    if (!StateAdd(out, f.n, f.place, f.rot)) {
        ++g_moves.held;
        return;
    }
    --f.sendsLeft;
    ++g_moves.sent, ++added;
}

// Doer, each frame: the starts of this frame go (their set_pos ran by now), then the moves of those sent (from a
// slot that turns each frame, so a frame out of room sends others next); our Limit over: forget them, and its summary.
void SendScriptFx() {
    std::uintptr_t ours = LimitSyncOurLimitEffects();
    StateOut out{kListLimitFx, 0};
    static int first = 0;
    first = (first + 37) % kFxRing;
    int added = 0;
    for (int k = 0; k < kFxRing; ++k) {
        OurFx& f = g_ourFx[(first + k) % kFxRing];
        if (!f.handle) continue;
        if (!ours) {
            TraceOurFx(f, 0);
            f = {};
        } else if (!f.sent) {
            SendScriptFxStart(f);
        } else if (g_limitFxMoves && f.start != kShotStartBound) {  // on the prop: the game places it, in both games
            PollOurFx(f, ours, out, added);
        }
    }
    StateFlush(out);
    if (!g_limitFxMoves) return;
    if (ours) {
        g_moves.ran = true;
        g_moves.mostInFrame = (std::max)(g_moves.mostInFrame, static_cast<std::uint32_t>(added));
        return;
    }
    if (!g_moves.ran) return;
    const MovesStats& m = g_moves;
    Log("motion mirror: our Limit's script effects moved: %u effects, frames changed %u (on effects the game re-places "
        "itself, not sent: %u), states sent %u (most %u in one frame, held a frame for room %u); deepest holder walk %u",
        m.effects, m.changed, m.gamePlaced, m.sent, m.mostInFrame, m.held, g_holderWalkMax);
    g_moves = {};
}

constexpr std::uint32_t kWeaponEuler = 0x80000000;  // kListWeapon's number: its turn is three angles, tilt included

// Doer, each frame: our Keyblade off our body while our Limit runs (Strike Raid's throw: the form's script detaches
// it and moves it itself, F614): its place and facing go as a latest-value state; the watcher's copy's Keyblade
// follows and goes back to the hand when the states stop (TODO 1.205).
void SendThrownWeapon() {
    std::uintptr_t body = OurBody(), weapon = 0;
    float v[8];
    std::int32_t motion = 0;
    bool euler = false;
    if (!body || !LimitSyncOurLimitEffects() || !ReadAny(body + game::kActorWeapons, &weapon) || !weapon ||
        !GrabSyncWeaponThrown(weapon, body, v, &motion, &euler))
        return;
    StateOut out{kListWeapon, 0};
    // the entry's number: its motion + 1 (0 is no entry)
    if (StateAdd(out, (static_cast<std::uint32_t>(motion < 0 ? 0 : motion) + 1) | (euler ? kWeaponEuler : 0), v, v + 4)) ++g_weaponSent;
    StateFlush(out);
}

// A companion's weapon off its hand (Goofy's shield throw, whose script takes it off, flies it and puts it back; TODO 1.575).
// The friend's companions run no script: theirs flies here, while their holder plays the host's holder's motion. The
// entry's number: the weapon's motion + 1 (0 none), the holder's motion, the party slot, the weapon slot, the turn's kind.
constexpr std::uint32_t kAllyHolder = 12, kAllySlot = 24, kAllyWeapon = 25, kAllyMark = 1u << 30;  // (the mark: never 0)
constexpr std::int32_t kAllyMotions = 0xFFF;  // each motion's 12 bits
constexpr int kAllyRepeat = 6;                // frames between two states of one that hangs still
struct AllySent {
    std::uint32_t n;
    float v[8];
    int still;
};
AllySent g_allySent[kThrowers] = {};
struct AllyThrown {  // friend: ours, off its hand
    std::uintptr_t holder;  // only compared, and used while it's in a party slot
    std::int32_t motion;
    std::uint64_t at;
};
AllyThrown g_allyThrown[kThrowers] = {};

// An actor's motion from its own set; false while a Limit or a grab plays it one of another file.
bool OwnMotion(std::uintptr_t actor, std::int32_t* motion) {
    std::uintptr_t bank = 0;
    return ReadAny(actor + game::kActorMotionBank, &bank) && !bank && ReadAny(actor + game::kActorMotion, motion);
}

// Host, each frame.
void SendAllyWeapons() {
    if (!g_host) return;
    StateOut out{kListAllyWeapon, 0};
    for (int i = 0; i < kThrowers - 1; ++i) {
        const int slot = i / 2, w = i % 2;
        AllySent& s = g_allySent[i + 1];
        std::uintptr_t ally = 0, weapon = 0;
        std::int32_t motion = 0, holds = 0;
        float v[8];
        bool euler = false;
        if (!ReadAny(ExeBase() + game::kFriendSlots + 8 * slot, &ally) || !ally || WorldSyncSkipAi(ally) || !OwnMotion(ally, &holds) ||
            !ReadAny(ally + game::kActorWeapons + 8 * w, &weapon) || !weapon || !OwnMotion(weapon, &motion) || holds < 0 ||
            holds > kAllyMotions || motion >= kAllyMotions || !GrabSyncWeaponThrown(weapon, ally, v, &motion, &euler)) {
            s = {};
            continue;
        }
        const std::uint32_t n = kAllyMark | (euler ? kWeaponEuler : 0) | static_cast<std::uint32_t>(motion < 0 ? 0 : motion + 1) |
                                static_cast<std::uint32_t>(holds) << kAllyHolder | static_cast<std::uint32_t>(slot) << kAllySlot |
                                static_cast<std::uint32_t>(w) << kAllyWeapon;
        if (s.n == n && !std::memcmp(s.v, v, sizeof(v)) && ++s.still < kAllyRepeat) continue;
        if (!StateAdd(out, n, v, v + 4)) continue;  // no room this frame: the next one's
        s.n = n;
        std::memcpy(s.v, v, sizeof(v));
        s.still = 0;
    }
    StateFlush(out);
}

// Friend: one state, at its time.
void ApplyAllyWeapon(const ShotState& p, std::uint64_t now) {
    const int slot = p.e.n >> kAllySlot & 1, w = p.e.n >> kAllyWeapon & 1, who = 1 + 2 * slot + w;
    const std::int32_t motion = static_cast<std::int32_t>(p.e.n & kAllyMotions) - 1;
    const std::int32_t holds = static_cast<std::int32_t>(p.e.n >> kAllyHolder & kAllyMotions);
    std::uintptr_t ally = p.room == Room() ? WorldSyncMirrorOfSlot(slot) : 0, weapon = 0;
    std::int32_t ours = 0;
    // Another motion here: not thrown yet, or caught already (a late state never takes it off again).
    if (!ally || !OwnMotion(ally, &ours) || ours != holds || !ReadAny(ally + game::kActorWeapons + 8 * w, &weapon) || !weapon ||
        (motion >= 0 && !PuppetHasMotion(weapon, motion)))
        return;
    GrabSyncThrownWeapon(weapon, ally, p.e.place, p.e.rot, motion, (p.e.n & kWeaponEuler) != 0, who);
    g_allyThrown[who] = {ally, holds, now};
}

// Friend, after the states: back in the hand once its holder leaves the throw's motion (the catch), no longer copies the
// host's, or no state came for a second (one that hangs still sends few: at 0.2 s a lost packet put it back). A holder
// that left the party took its weapon along: nothing to put back.
void EndAllyWeapons(std::uint64_t now) {
    for (int who = 1; who < kThrowers; ++who) {
        AllyThrown& t = g_allyThrown[who];
        if (!t.holder) continue;
        std::int32_t ours = 0;
        if (now - t.at <= 1000 && WorldSyncMirrorOfSlot((who - 1) / 2) == t.holder && OwnMotion(t.holder, &ours) && ours == t.motion) continue;
        std::uintptr_t weapon = 0;
        for (int slot = 0; slot < 2; ++slot) {
            std::uintptr_t member = 0;
            if (ReadAny(ExeBase() + game::kFriendSlots + 8 * slot, &member) && member == t.holder &&
                ReadAny(member + game::kActorWeapons + 8 * ((who - 1) % 2), &weapon) && weapon)
                GrabSyncThrownWeapon(weapon, member, nullptr, nullptr, -1, false, who);
        }
        t = {};
    }
}

// Our player's body (the form body while in a form: the list's first actor).
std::uintptr_t OurBody() {
    std::uintptr_t body = 0;
    return ReadAny(ExeBase() + game::kListHead, &body) ? body : 0;
}

// Doer: a shot's start, with where its effect is now and which way it points.
void SendShotStart(OurShot& s, std::uintptr_t body) {
    s.sent = true;
    std::uintptr_t fx = DecodeHandle(s.handle);
    float* place = FxPart(fx) == s.part ? WorldMirrorFxField(38, fx) : nullptr;
    float* rot = place ? WorldMirrorFxField(41, fx) : nullptr;
    if (!place || !rot) return;  // gone already: nothing to show
    Event e{};
    std::memcpy(e.place, place, sizeof(e.place));
    std::memcpy(e.rot, rot, sizeof(e.rot));
    std::memcpy(s.place, place, sizeof(s.place));
    std::memcpy(s.rot, rot, sizeof(s.rot));
    e.kind = kKindFormFx;
    e.source = s.bind == 2 ? kShotStartWeapon : s.bind == 1 ? kShotStartBound : kShotStart;
    e.hitA = s.n, e.hitB = s.id, e.hitC = s.a;
    e.motion = static_cast<std::int32_t>(s.b);
    Queue(e, body, kRoleSora);  // targetObj: the body, whose file the other game's copy must make it from
    ++g_shotsSent;
}

// Doer, from world_census.cpp's script call thunks (after the call): an effect our form body's own script started
// (1/21), or an end call on one of those.
void OnFormTrap(int table, int index, const std::uint64_t* args, int argc, std::uint64_t result) {
    std::uintptr_t body = OurBody();
    if (!body) return;
    if (table == 1) {
        std::uint32_t obj = ObjId(body);
        if (argc < 4 || ScriptActor() != body || !ShotBody(obj)) return;
        bool placed = index == 22, bound = index == 87, onWeapon = index == 149;
        if (placed || bound || onWeapon) {  // Limit Form's only (Wisdom's shots are 1/21), and on the body itself
            std::uintptr_t arg = DecodeHandle(static_cast<std::uint32_t>(args[0]));
            std::uint32_t ah = 0;
            if (!LimitBody(obj) || (!bound && argc < 5) || !arg || !ReadAny(arg + 4, &ah) || DecodeHandle(ah) != body)
                return;
            std::uintptr_t weapon = 0;  // 1/149 (actor, id, other, a, b): only onto our own Keyblade
            arg = onWeapon ? DecodeHandle(static_cast<std::uint32_t>(args[2])) : 0;
            if (onWeapon && (!arg || !ReadAny(arg + 4, &ah) || !ReadAny(body + game::kActorWeapons, &weapon) || !weapon ||
                             DecodeHandle(ah) != weapon))
                return;
        }
        std::uint32_t h = static_cast<std::uint32_t>(result);
        std::uintptr_t part = FxPart(DecodeHandle(h));
        if (!part) return;
        OurShot* s = nullptr;  // the slot with this handle (its old effect is gone), else a free one
        for (OurShot& o : g_ourShots)
            if (o.handle == h) s = &o;
        for (OurShot& o : g_ourShots)
            if (!s && !o.handle) s = &o;
        if (!s) {
            ++g_shotsDropped;  // 64 at once: never seen (Wisdom's live one frame, F497; Limit Form's volleys are 25)
            return;
        }
        bool five = placed || onWeapon;  // their a and b come after the place or the other actor
        *s = {h, ++g_shotCount, static_cast<std::uint32_t>(args[1]), static_cast<std::uint32_t>(args[five ? 3 : 2]),
              static_cast<std::uint32_t>(args[five ? 4 : 3]), obj, part, {}, {}, 0, false, Room(), GetTickCount64(),
              static_cast<std::uint8_t>(onWeapon ? 2 : bound ? 1 : 0)};
        return;
    }
    std::uint32_t h = static_cast<std::uint32_t>(args[0]);
    OurShot* s = nullptr;
    for (OurShot& o : g_ourShots)
        if (h && o.handle == h) s = &o;
    if (!s) return;
    std::uintptr_t part = FxPart(DecodeHandle(h));
    if ((part && part != s->part) || ObjId(body) != s->obj) {  // the handle went to a new effect, or our body changed
        *s = {};
        return;
    }
    if (!s->sent) {
        if (EndsScriptFx(index)) {  // started and ended in one frame: nothing to show
            *s = {};
            return;
        }
        SendShotStart(*s, body);
    }
    Event e{};
    e.kind = kKindFormFx;
    e.source = static_cast<std::uint32_t>(index);
    e.hitA = s->n;
    e.hitB = argc > 1 ? static_cast<std::uint32_t>(args[1]) : 0;  // fadeout's two numbers
    e.hitC = argc > 2 ? static_cast<std::uint32_t>(args[2]) : 0;
    Queue(e, body, kRoleSora);
    ++g_shotEndsSent;
    if (EndsScriptFx(index)) *s = {};
}

// Doer, each frame: this frame's starts go (their place is set by now), then each live shot's place and rotation as a
// state for 3 frames after each change. Our body changed (a Revert), another room, the handle on another effect, or
// one that ran out with no kill for 3 s: forgotten. One that ran out waits for its script's kill (it finishes ours).
void SendFormShots() {
    std::uintptr_t body = OurBody();
    std::uint32_t obj = body ? ObjId(body) : 0;
    std::uint64_t now = GetTickCount64();
    StateOut out{kListShots, 0};
    for (OurShot& s : g_ourShots) {
        if (!s.handle) continue;
        std::uintptr_t fx = DecodeHandle(s.handle), part = FxPart(fx);
        if (obj != s.obj || Room() != s.room || !fx || (part && part != s.part) ||
            (!part && now - s.at >= kShotTimeoutMs)) {
            s = {};
            continue;
        }
        if (!part) continue;  // ran out by itself: kept until its kill
        if (!s.sent) {
            SendShotStart(s, body);
            continue;
        }
        if (s.bind) continue;  // the game places it in each game
        float* place = WorldMirrorFxField(38, fx);
        float* rot = place ? WorldMirrorFxField(41, fx) : nullptr;
        if (!rot) continue;
        if (std::memcmp(place, s.place, sizeof(s.place)) || std::memcmp(rot, s.rot, sizeof(s.rot))) {
            std::memcpy(s.place, place, sizeof(s.place));
            std::memcpy(s.rot, rot, sizeof(s.rot));
            s.sendsLeft = 3;
        }
        if (!s.sendsLeft || !StateAdd(out, s.n, s.place, s.rot)) continue;  // no room: next frame
        --s.sendsLeft;
        ++g_shotStatesSent;
    }
    StateFlush(out);
}

// The name's place in an event: from `place` to the end of `rot` (packed, one after the other).
constexpr std::size_t kNameAt = offsetof(Event, place);
constexpr std::size_t kNameBytes = offsetof(Event, rot) + sizeof(Event::rot) - offsetof(Event, place);
static_assert(kNameBytes >= 48 && kNameBytes <= sizeof(TheirFile::path), "a Limit file's path fits");

// Doer: our Limit file's name, ahead of the first motion from it and again every few seconds (the watcher may have
// come into the room since).
void SendFileName(std::uintptr_t bar, const Event& motion, std::uintptr_t target, std::uint8_t role) {
    static std::uintptr_t namedBar = 0;
    static std::uint16_t namedRoom = 0;
    static std::uint64_t namedAt = 0;
    std::uint64_t now = GetTickCount64();
    if (bar == namedBar && Room() == namedRoom && now - namedAt < 3000) return;
    const char* name = FormLookFileHolding(bar);
    std::size_t len = name ? strnlen(name, kNameBytes) : 0;
    if (len < 8 || len >= kNameBytes || std::strncmp(name, "limit/", 6) != 0) return;  // not a Limit file by its name
    namedBar = bar, namedRoom = Room(), namedAt = now;
    Event e{};
    e.kind = kKindFileName;
    e.fileCount = motion.fileCount;
    e.fileHash = motion.fileHash;
    e.namesHash = motion.namesHash;
    std::memcpy(reinterpret_cast<char*>(&e) + kNameAt, name, len);
    Queue(e, target, role);
}

void OnFileMotion(std::uintptr_t bar, void* paxSlot, std::uintptr_t target, int motion, float blend) {
    std::uint32_t where;
    std::uint8_t role = RoleOf(target, where);
    if (role != kRoleSora && role != kRoleCompanion) return;  // others' motions aren't sent (yet)
    std::uintptr_t pax = paxSlot ? ReadPtr(reinterpret_cast<std::uintptr_t>(paxSlot)) : 0;
    Event e{};
    e.kind = kKindFile;
    e.motion = motion;
    e.blend = blend;
    e.file = ExeOffset(bar);
    e.fileCount = BarCount(bar);
    e.pax = IsPax(pax) ? ExeOffset(pax) : 0;
    if (!e.fileCount) return NotSent("Limit", target, motion, "its file isn't a BAR in the game's memory");
    BarPrint print;
    if (!PrintBar(bar, e.fileCount, print)) return NotSent("Limit", target, motion, "its file's entries can't be read");
    e.fileHash = print.full;
    e.namesHash = print.names;
    static std::uintptr_t logged[8];  // each of our Limit files once, for comparing with the other game's log
    bool seen = false;
    for (std::uintptr_t b : logged) seen = seen || b == bar;
    static int next = 0;
    if (!seen) {
        logged[next++ % 8] = bar;
        LogBar("our Limit file", bar, e.fileCount);
    }
    // No PAX found is no reason to drop it: the receiver plays it with its own empty effect instance (g_noEffects).
    // Bench 2026-10-14: the friend's Limit 0x26C in Agrabah had none, nothing was sent and its copy stood idle.
    if (!g_host && role == kRoleCompanion) WorldSyncOurLimitPartner(target);
    SendFileName(bar, e, target, role);
    Queue(e, target, role);
}

void OnCapture(std::uintptr_t* motionSet, std::uintptr_t target, int motion, float blend) {
    std::uint32_t where;
    std::uint8_t role = RoleOf(target, where);
    if (role != kRoleSora && role != kRoleCompanion) return;
    std::uintptr_t source = motionSet[2];  // +0x10: the actor
    Event e{};
    e.kind = kKindCapture;
    e.motion = motion;
    e.blend = blend;
    e.sourceRole = RoleOf(source, e.source);
    e.sourceObj = ObjId(source);
    // The host's number for it: the host's own, or the one our copy is paired with.
    e.sourceNet = g_host ? WorldSyncNetIdOf(source, &e.sourceInstance) : WorldSyncBoundTo(source, &e.sourceInstance);
    e.file = ExeOffset(motionSet[0]);
    e.fileCount = BarCount(motionSet[0]);
    if (!e.fileCount) return NotSent("captured", target, motion, "its source's file isn't a BAR");
    if (!e.sourceNet) {
        for (Unnumbered& u : g_unnumbered)
            if (!u.source) {
                u = {e, target, source, role, AvatarLinkNowMs(), 0, live::TakeActor(target), live::TakeActor(source)};
                return;
            }
    }
    if (e.sourceRole == kRoleNone && !e.sourceNet)
        return NotSent("captured", target, motion, "its source isn't an actor the peer has");
    Queue(e, target, role);
}

// Each frame: the captures waiting for their source's number go once it has one, or after kNumberFrames as they are.
// A source freed meanwhile gets none (its address could name another actor): its capture goes now, as it is.
void SendNumbered() {
    for (Unnumbered& u : g_unnumbered) {
        if (!u.source) continue;
        if (!live::Kept(u.targetHeld, u.target, live::kTestCaptureTarget)) {  // nobody left to show it on
            if (g_numberTargetGone++ < 10) Log("motion mirror: captured motion %d not sent: its Sora or companion is gone", u.e.motion);
            u.source = 0;
            continue;
        }
        const bool here = live::Kept(u.sourceHeld, u.source, live::kTestCaptureSource);
        if (!here && g_numberSourceGone++ < 10)
            Log("motion mirror: captured motion %d on %s: its source is gone before it had a number", u.e.motion, Model(u.target));
        u.e.sourceNet = !here  ? 0
                        : g_host ? WorldSyncNetIdOf(u.source, &u.e.sourceInstance)
                                 : WorldSyncBoundTo(u.source, &u.e.sourceInstance);
        if (here && !u.e.sourceNet && ++u.frames < kNumberFrames) continue;
        if (u.e.sourceNet)
            ++g_numberedLate;
        else
            ++g_neverNumbered;
        if (u.e.sourceRole == kRoleNone && !u.e.sourceNet)
            NotSent("captured", u.target, u.e.motion, "its source isn't an actor the peer has");
        else
            Queue(u.e, u.target, u.role, u.at);
        u.source = 0;
    }
}

int __fastcall HookFileMotion(void* owner, std::uintptr_t bar, void* paxSlot, std::uintptr_t target, int motion,
                              float blend, int* users) {
    int id = g_realFileMotion(owner, bar, paxSlot, target, motion, blend, users);
    if (!g_on || g_replaying || g_muted) return id;
    __try {
        OnFileMotion(bar, paxSlot, target, motion, blend);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return id;
}

int __fastcall HookCapture(std::uintptr_t* motionSet, std::uintptr_t target, int motion, float blend) {
    int id = g_realCapture(motionSet, target, motion, blend);
    if (!g_on || g_replaying || g_muted) return id;
    __try {
        OnCapture(motionSet, target, motion, blend);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return id;
}

std::uintptr_t __fastcall HookCast(std::uintptr_t actor, std::uint32_t spell, std::uint8_t air) {
    std::uintptr_t entry = g_realCast(actor, spell, air);
    if (!g_on || g_replaying || g_muted || !entry) return entry;
    __try {
        if (actor == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) {
            Event e{};
            e.kind = kKindSpell;
            e.motion = static_cast<std::int32_t>(spell & 0xFFFF);
            e.source = air;
            std::uint32_t flags = 0, form = 0;  // what the cast just read for the variant (exe+0x3C5170, F513)
            if (ReadAny(actor + game::kActorFlags6C8, &flags) && (flags & 0x80) && ReadAny(actor + game::kActorForm, &form))
                e.form = static_cast<std::uint8_t>(form);
            std::uint16_t aimNet = 0, aimInstance = 0;  // TODO 1.416 (locals: Event is packed)
            std::uint32_t aimPoint = 0, aimMode = 0;
            ReactionSyncSpellAim(actor, &aimNet, &aimInstance, &aimPoint, &aimMode);
            e.sourceNet = aimNet, e.sourceInstance = aimInstance, e.hitA = aimPoint, e.hitB = aimMode;
            Queue(e, actor, kRoleSora);
            g_reflect[0].cast = e.id;
            ++g_spellsSent;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return entry;
}

// Whose effect instance a hit's effect comes from: one of our party members (slot 0-1) itself (part 0) or one of its
// two weapons (1, 2: Goofy's shield). 0 = none of theirs.
std::uintptr_t CompanionOf(std::uintptr_t inst, std::uint32_t& part) {
    for (int slot = 0; slot < 2; ++slot) {
        std::uintptr_t c = ReadAt<std::uintptr_t>(ExeBase() + game::kFriendSlots + 8 * slot);
        if (!c) continue;
        part = 0;
        if (inst == c + 0x80) return c;
        for (std::uint32_t w = 0; w < 2; ++w) {
            std::uintptr_t weapon = ReadAt<std::uintptr_t>(c + game::kActorWeapons + 8 * w);
            part = w + 1;
            if (weapon && inst == weapon + 0x80) return c;
        }
    }
    return 0;
}

// Which of a body's effect instances this is: 1 its own, 2 and 3 its weapons'; 0 = none of its.
std::uint32_t BodyPart(std::uintptr_t body, std::uintptr_t inst) {
    if (!body || !inst) return 0;
    if (inst == body + 0x80) return 1;
    for (std::uint32_t w = 0; w < 2; ++w) {
        std::uintptr_t weapon = 0;
        if (ReadAny(body + game::kActorWeapons + 8 * w, &weapon) && weapon && inst == weapon + 0x80) return w + 2;
    }
    return 0;
}

// Research, log only, off by default. KH2COOP_HIT_FX_TRACE=1 (TODO 1.304): every hit effect made (exe+0x3F6410) and
// each hit record on our Sora or the copy, whose +0x30 names the effect exe+0x3D1B40 made for it (L2150).
// KH2COOP_STEP_TRACE=1 (TODO 1.246): each step sound call (exe+0x3B4FC0, L1570) and every sound played at a Sora.
// The step sound's hook is always on: the copy never plays the stop scuff (TODO 1.424).
constexpr std::uintptr_t kStepSound = 0x3B4FC0;  // (actor, step id): a frame trigger 2's footstep
constexpr std::uint8_t kStepSoundBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56};
constexpr std::uintptr_t kPlaySound = 0x1DE150;  // (row * 1000 + entry, place): a sound at a place
constexpr std::uint8_t kPlaySoundBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
using PFN_StepSound = void(__fastcall*)(std::uintptr_t actor, std::uint32_t step);
using PFN_PlaySound = std::uint32_t(__fastcall*)(std::int32_t id, const float* place);
PFN_StepSound g_realStepSound = nullptr;
PFN_PlaySound g_realPlaySound = nullptr;
bool g_hitFxTrace = false, g_stepTrace = false, g_inHitFxTrace = false;
std::uint32_t g_hitFxLogs = 0, g_stepLogs = 0, g_soundLogs = 0;

const char* TraceWho(std::uintptr_t a) {
    std::uintptr_t sora = OurBody(), copy = PuppetCloneActor();
    return !a ? "no actor" : a == sora ? "our Sora" : a == copy ? "the copy" : Model(a);
}

// The actor whose own effect holder (+0x80) is `inst`, else 0.
std::uintptr_t HolderActor(std::uintptr_t inst) {
    std::uintptr_t c = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    for (int n = 0; c && n < 512; ++n, c = DecodeHandle(ReadAt<std::uint32_t>(c + game::kNextActor)))
        if (c + 0x80 == inst) return c;
    return 0;
}

float TraceGap(std::uintptr_t a, const float* place) {
    if (!a || !place) return -1.0f;
    const float* at = reinterpret_cast<const float*>(a + 0x40) + 12;  // where it's drawn
    float dx = at[0] - place[0], dy = at[1] - place[1], dz = at[2] - place[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

void TraceHitEffect(std::uintptr_t inst, std::uint64_t mask, const float* place, std::uint32_t a, std::uint32_t b,
                    std::uint32_t c, std::uintptr_t fx, std::uintptr_t from) {
    if (g_hitFxLogs >= 4000) return;
    __try {
        float ours = TraceGap(OurBody(), place), copy = TraceGap(PuppetCloneActor(), place);
        if (!((ours >= 0.0f && ours <= 300.0f) || (copy >= 0.0f && copy <= 300.0f))) return;  // only at a Sora
        ++g_hitFxLogs;
        std::uintptr_t holder = HolderActor(inst);
        Log("hit fx trace: from exe+0x%X, the holder of %s, mask %llX, %u %u %u -> fx %llX; %.0f from our Sora, %.0f "
            "from the copy", ExeOffset(from), TraceWho(holder), static_cast<unsigned long long>(mask), a, b, c,
            static_cast<unsigned long long>(fx), ours, copy);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("hit fx trace: exception");
    }
}

void __fastcall HookStepSound(std::uintptr_t actor, std::uint32_t step) {
    // The stop scuff (F1191): the game plays it on each frame a walk or run has speed 0. The copy's motion comes from the
    // other game and its speed doesn't: in a Talk (its held step is skipped, F1577) its run scuffed on every frame (1.424).
    if (step == 8 && actor && actor == PuppetCloneActor()) return;
    if (g_stepTrace && g_stepLogs < 4000) {
        ++g_stepLogs;
        __try {
            Log("step trace: %s, step %u, motion %d, turn %u, speed %.1f, from exe+0x%X", TraceWho(actor), step,
                ReadAt<std::int32_t>(actor + 0x180), ReadAt<std::uint8_t>(actor + 0x9BC) & 3,
                ReadAt<float>(actor + game::kActorMove + 12),
                ExeOffset(reinterpret_cast<std::uintptr_t>(_ReturnAddress())));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    g_realStepSound(actor, step);
}

std::uint32_t __fastcall HookPlaySound(std::int32_t id, const float* place) {
    std::uintptr_t p = reinterpret_cast<std::uintptr_t>(place), sora = OurBody(), copy = PuppetCloneActor();
    std::uintptr_t who = sora && p - sora < 0x1000 ? sora : copy && p - copy < 0x1000 ? copy : 0;
    if (who && g_soundLogs < 4000) {
        ++g_soundLogs;
        Log("sound trace: %d at %s +0x%X, from exe+0x%X", id, TraceWho(who), static_cast<unsigned>(p - who),
            ExeOffset(reinterpret_cast<std::uintptr_t>(_ReturnAddress())));
    }
    return g_realPlaySound(id, place);
}

void TraceHitRecord(std::uintptr_t victim, std::uintptr_t hit, bool applied) {
    if (!g_hitFxTrace || g_hitFxLogs >= 4000 || !victim || !hit) return;
    std::uintptr_t sora = OurBody(), copy = PuppetCloneActor();
    if (victim != sora && victim != copy) return;
    ++g_hitFxLogs;
    __try {
        std::uintptr_t data = DecodeHandle(ReadAt<std::uint32_t>(hit + 0x20));  // the attack's data (exe+0x3D1B40)
        unsigned e0B = data ? ReadAt<std::uint8_t>(data + 0xB) : 0, e2D = data ? ReadAt<std::uint8_t>(data + 0x2D) : 0,
                 e24 = data ? ReadAt<std::uint8_t>(data + 0x24) : 0;
        Log("hit fx trace: hit record on %s by %s, its +0x30 %llX (%s the game's apply), attack data entries +0xB %u, "
            "+0x2D %u, +0x24 %u, flags %X", TraceWho(victim), TraceWho(DecodeHandle(ReadAt<std::uint32_t>(hit + 0x10))),
            static_cast<unsigned long long>(ReadAt<std::uintptr_t>(hit + 0x30)), applied ? "after" : "before", e0B, e2D,
            e24, ReadAt<std::uint32_t>(hit + 0x18));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("hit fx trace: exception reading a hit record");
    }
}

bool EffectsInField();

// TODO 1.304: which hit the effects made in this call are for (g_hitVictim, see kHitOnUs).
void __fastcall HookHitEffects(std::uintptr_t holder, std::uintptr_t victim, std::uintptr_t hit, std::uintptr_t shape,
                               std::uint64_t low) {
    std::uintptr_t was = g_hitVictim;
    g_hitVictim = 0;
    if (g_on && victim && hit) {
        std::uintptr_t attack = DecodeHandle(ReadAt<std::uint32_t>(hit + 0x20));
        bool heal = !attack || static_cast<std::uint8_t>(ReadAt<std::uint8_t>(attack + 4) - 5) < 2;
        std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
        if (heal) {
        } else if (g_host) {  // the copy, or the friend's Mickey: the hits forwarded to the friend (puppet.cpp, 1.116)
            if (victim == PuppetCloneActor() || victim == MickeyOurStandIn()) g_hitVictim = victim;
            else if (g_hostHitFx && victim == sora && DecodeHandle(ReadAt<std::uint32_t>(hit + 0x10)) != sora) {
                g_hitVictim = victim;  // TODO 1.402: our own Sora's
                ++g_hostHitSeen;
            }
        } else if (victim == sora && WorldSyncHostOwnsOurHits()) {
            std::uintptr_t attacker = DecodeHandle(ReadAt<std::uint32_t>(hit + 0x10));
            if (attacker != sora && !SharedMoveOwnBrain(attacker)) g_hitVictim = victim;
        } else if (g_hostHitFx && victim != sora && victim == CopyHere() &&
                   WorldSyncSkipsBrain(DecodeHandle(ReadAt<std::uint32_t>(hit + 0x10)))) {
            g_hitVictim = victim;  // TODO 1.402: a hit on our copy of the host's Sora by an enemy the host runs
        } else if (g_hostHitFx && victim != sora && victim == CopyHere()) {
            // one our game runs (a shared move, its own brain): the host sends its effect too, so both show
            std::uintptr_t by = DecodeHandle(ReadAt<std::uint32_t>(hit + 0x10));
            if (g_hostHitKept++ < 20)
                Log("motion mirror: a hit on our copy of the host's Sora by %s, which our game runs: its own effect kept "
                    "(the host's comes too, TODO 1.402; %u so far)", by ? Model(by) : "?", g_hostHitKept);
        }
    }
    g_realHitEffects(holder, victim, hit, shape, low);
    g_hitVictim = was;
}

// The companions' hits land only in the host's game (the friend's don't think), so their hit effects are the host's
// (DECISIONS E2b, TODO 1.128): the host sends each; the friend draws none of its mirrored companions' own (some of
// Goofy's motion hits land there too: they would double) and plays the host's (PlayHit).
std::uintptr_t __fastcall HookHitEffect(std::uintptr_t inst, std::uint64_t mask, const float* place, std::uint32_t a,
                                        std::uint32_t b, std::uint32_t c) {
    if (g_hitFxTrace && !g_inHitFxTrace) {
        g_inHitFxTrace = true;
        std::uintptr_t fx = HookHitEffect(inst, mask, place, a, b, c);
        g_inHitFxTrace = false;
        TraceHitEffect(inst, mask, place, a, b, c, fx, reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
        return fx;
    }
    if (!g_on || g_replaying) return g_realHitEffect(inst, mask, place, a, b, c);
    std::uint32_t part = 0;
    std::uintptr_t companion = 0;
    __try {
        companion = CompanionOf(inst, part);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (!g_host && companion && WorldSyncSkipAi(companion)) {
        ++g_hitsDropped;
        return 0;
    }
    if (!g_host && g_hitVictim && g_hitVictim != OurBody() && !EffectsInField()) {
        // the host's can't be made here now (PlayHitOnUs's field mode check): ours stays, or neither would show
        if (g_hostHitKeptMode++ < 10)
            Log("motion mirror: our own hit effect on our copy of the host's Sora kept: the effects aren't in their "
                "field mode, so the host's would be skipped (TODO 1.402; %u so far)", g_hostHitKeptMode);
        return g_realHitEffect(inst, mask, place, a, b, c);
    }
    if (!g_host && g_hitVictim) {  // a hit the host owns, on our Sora (kHitOnUs) or our copy of its (kHitOnHost)
        const bool copy = g_hitVictim != OurBody();
        if (g_hitFxTrace || (copy && g_hostHitLog))
            Log("motion mirror: our own hit effect on %s (mask 0x%llX) dropped%s", copy ? "our copy of the host's Sora" : "our Sora",
                mask, copy ? ": the host's game sends it (TODO 1.402)" : "");
        ++(copy ? g_hostHitDropped : g_onUsDropped);
        return 0;
    }
    bool soraFx = g_soraHitFx && !companion && WorldSyncPlaysFriendHits();
    const bool wall = (mask & kMapContact) != 0;
    // The friend's game sends its Sora's (kHitSora); not the copy's own effect for a hit on it (kHitOnUsOwn).
    if (soraFx && (g_host || wall) && !g_hitVictim && BodyPart(g_host ? PuppetCloneActor() : CopyHere(), inst)) {
        ++g_copyHitFxDropped;
        return 0;
    }
    std::uintptr_t fx = g_realHitEffect(inst, mask, place, a, b, c);
    if (g_host && g_hitVictim && g_hitVictim == OurBody() && (companion || !fx || !place)) {
        ++(companion ? g_hostHitCompanion : g_hostHitNoFx);  // TODO 1.402: not sent
        if (g_hostHitLog)
            Log("motion mirror: a hit on our Sora: its effect (mask 0x%llX) not sent: %s",
                static_cast<unsigned long long>(mask), companion ? "made from a companion's holder" : "the game made none");
    }
    if (g_host && g_hitVictim && !companion && fx && place) {  // a hit on the copy: the friend makes it at its Sora
        const bool onHost = g_hitVictim == OurBody();  // TODO 1.402: on our own Sora, made at the friend's copy of it
        std::uintptr_t from = inst == g_hitVictim + 0x80 ? g_hitVictim : HolderActor(inst);
        if (!from) {
            ++(onHost ? g_hostHitNoHolder : g_onUsNoHolder);
            if (onHost && g_hostHitNoHolder <= 10)
                Log("motion mirror: a hit on our Sora: its effect (mask 0x%llX) not sent: no actor holds its effect set",
                    static_cast<unsigned long long>(mask));
            return fx;
        }
        Event e{};
        e.kind = kKindHit;
        e.source = onHost ? (from == g_hitVictim ? kHitOnHostOwn : kHitOnHost) : from == g_hitVictim ? kHitOnUsOwn : kHitOnUs;
        e.sourceObj = ObjId(from);
        e.hitMask = mask;
        const float* at = reinterpret_cast<const float*>(g_hitVictim + 0x40) + 12;  // where the victim is drawn
        for (int i = 0; i < 3; ++i) e.place[i] = place[i] - at[i];
        e.place[3] = place[3];
        e.hitA = a, e.hitB = b, e.hitC = c;
        Queue(e, 0, kRoleNone);
        if (onHost) {
            if (g_hostHitSent++ < 5 || g_hostHitLog)
                Log("motion mirror: a hit on our Sora #%u: its effect from %s (mask 0x%llX) sent to the friend's copy of it",
                    g_hostHitSent, Model(from), static_cast<unsigned long long>(mask));
        } else if (g_onUsSent++ < 5 || g_hitFxTrace) {
            Log("motion mirror: a hit on the copy: its effect from %s (mask 0x%llX) sent to the friend's Sora",
                Model(from), static_cast<unsigned long long>(mask));
        }
        return fx;
    }
    // Our Limit's landed hits are made from its own holder, which only our game has (F470): sent the same way, made
    // from the other game's holder of that Limit (LimitFxFor).
    bool limit = g_limitFxHits && !companion && inst && inst == LimitSyncOurLimitEffects();
    // Our Wisdom body's landed hits (its shots', F497): made from its own holder, which the copy has only from us.
    std::uintptr_t body = g_formShots && !companion && !limit && inst ? OurBody() : 0;
    bool shot = body && inst == body + 0x80 && ShotBody(ObjId(body));
    // Our thrown weapon's landed hits (Strike Raid): the copy's stays where we move it and swings nothing.
    std::uintptr_t weapon = 0;
    float where[8];
    bool thrown = body && !shot && ReadAny(body + game::kActorWeapons, &weapon) && weapon && inst == weapon + 0x80 &&
                  GrabSyncWeaponThrown(weapon, body, where);
    // Our own Sora's (friend; the host only map contacts): not a Wisdom shot's, which only its own holder makes
    // (kHitForm, F497).
    std::uintptr_t ours = soraFx && (!g_host || wall) && !limit && !shot && !thrown ? OurBody() : 0;
    std::uint32_t own = ours && !(inst == ours + 0x80 && ShotBody(ObjId(ours))) ? BodyPart(ours, inst) : 0;
    if (own && fx && place) {
        Event e{};
        e.kind = kKindHit;
        e.source = kHitSora + own - 1;
        e.hitMask = mask;
        std::memcpy(e.place, place, sizeof(e.place));
        e.hitA = a, e.hitB = b, e.hitC = c;
        Queue(e, ours, kRoleSora);
        ++g_soraHitsSent;
        return fx;
    }
    if (((g_host && companion) || limit || shot || thrown) && fx && place) {
        Event e{};
        e.kind = kKindHit;
        e.source = limit ? kHitLimit : shot ? kHitForm : thrown ? kHitWeapon : part;
        e.hitMask = mask;
        std::memcpy(e.place, place, sizeof(e.place));
        e.hitA = a, e.hitB = b, e.hitC = c;
        if (shot || thrown) {
            Queue(e, body, kRoleSora);
            ++g_formHitsSent;
        } else if (limit) {
            Queue(e, ReadAt<std::uintptr_t>(ExeBase() + game::kListHead), kRoleSora);
            ++g_limitHitsSent;
        } else {
            Queue(e, companion, kRoleCompanion);
            ++g_hitsSent;
        }
    }
    return fx;
}

// Attacks made by the copy's spell script hit nothing in our game (the caster's game deals that damage).
std::uintptr_t __fastcall HookAttackNew(std::uintptr_t self, std::uintptr_t owner, std::uintptr_t a3, std::uint32_t a4,
                                        std::uint32_t a5, std::int32_t a6, std::uint32_t a7) {
    std::uintptr_t r = g_realAttackNew(self, owner, a3, a4, a5, a6, a7);
    if (!g_on) return r;
    for (std::uintptr_t& q : g_quietAttacks)
        if (q == self) q = 0;  // the memory of an earlier one
    for (std::uintptr_t& q : g_hostOnlyAttacks)
        if (q == self) q = 0;
    if (self && CopySpellRunning()) {
        g_quietAttacks[g_quietNext++ % 32] = self;
        ++g_quietMade;
    }
    for (Reflect& q : g_reflect)  // TODO 1.404
        if (q.attack && DecodeHandle(q.attack) == self) q.attack = 0;
    return r;
}

// A Limit's attack (its data's +0x12 bit 1) takes the running Limit's effects as its +0x28 handle (exe+0x3CF830 from
// exe+0x3D8A40); made where no Limit runs, that handle is 0 and the game's hit faults on it (exe+0x3D1C99, F156): the
// copy playing the peer's Limit Form Limits from its own bank (TODO 1.118). The hit pass asks us first, so such an
// attack hits nothing; the Limit's own game deals its damage.
// TODO 1.388 research, log only (KH2COOP_CLASH_LOG=1, both games): the clash spark exe+0x3D0F00(record A, effect set,
// entry, record B) (L2284; exe+0x3D61D0 calls it with the set exe+0x3F6590() = exe+0x2AE7508). A record's +0 is its
// attack (+8 bit 0x80: already sparked, +0x10 its owner's handle, L101), +0xC its radius, +0x20 its place; the game
// draws the spark at A + (B - A) normalised * A's radius unless either attack already sparked. Counts the drawn ones by
// who was in them, to pick who sends which (advisor 2026-12-10).
constexpr std::uintptr_t kClashSpark = 0x3D0F00;
constexpr std::uint8_t kClashSparkBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18,
                                             0x48, 0x89, 0x7C, 0x24, 0x20, 0x55};
using PFN_ClashSpark = void(__fastcall*)(std::uintptr_t a, std::uintptr_t set, std::uint32_t entry, std::uintptr_t b);
PFN_ClashSpark g_realClashSpark = nullptr;
bool g_clashLog = false;
std::uint32_t g_clashDrawn[3] = {}, g_clashSkipped = 0, g_clashLogged = 0, g_clashLines = 0;  // [our Sora, copy, neither]

// A clash record's attack owner (0 if unreadable), its attack's flags in *flags and its place in place[3].
std::uintptr_t ClashSide(std::uintptr_t record, std::uint32_t* flags, float* place) {
    std::uintptr_t attack = 0;
    std::uint32_t handle = 0;
    for (int i = 0; i < 3; ++i) ReadAny(record + 0x20 + 4 * i, &place[i]);
    if (!ReadAny(record, &attack) || !attack || !ReadAny(attack + 8, flags) || !ReadAny(attack + 0x10, &handle)) return 0;
    return handle ? DecodeHandle(handle) : 0;
}

// A clash record's attack: what it does to one it meets (data +0x13): 0 a swing, 1 a guard, 2 a shield; 2 if unreadable.
std::uint8_t AttackKind(std::uintptr_t record) {
    std::uintptr_t attack = 0, data = 0;
    std::uint8_t kind = 2;
    return ReadAny(record, &attack) && attack && ReadAny(attack + 0x30, &data) && data && ReadAny(data + 0x13, &kind) ? kind : 2;
}

// The game's own end of exe+0x3D0F00 without its effect: each attack (but a kind-2 one) counts as sparked.
void MarkSparked(std::uintptr_t record) {
    if (AttackKind(record) != 2) *reinterpret_cast<volatile std::uint32_t*>(ReadAt<std::uintptr_t>(record) + 8) |= 0x80;
}

// TODO 1.489: the friend's Sora blocks in the friend's game, and the lag can keep the host's from seeing it. So on that
// Sora each game shows the clash it sees at once and tells the other (a script's attack is only in the host's).
// A block (entry 11, 12): no new one within kOneBlockMs of the last, whichever game saw it: the recoil lets Sora act from
// its frame 40 and a guard blocks from its frame 6 (F1712), so a combo's next strikes belong to the same block.
// A bounced swing (13): the one that comes second within kSameClashMs is the same clash. shortcut: matched by time, by
// the attack if a spark is ever missed for it; a block whose attack has a clash effect of its own (exe+0x3D10C0, no enemy
// known) isn't told.
constexpr std::uint32_t kBounceSpark = 13;
constexpr std::int32_t kBlockRecoil = 42;
constexpr std::uint64_t kOneBlockMs = 700, kSameClashMs = 800;  // up to ~0.4 s apart in the kept logs (60 ms ping)
std::uint64_t g_blockAt = 0;  // the friend's Sora's last block shown here
std::uint64_t g_toldAt = 0;   // the last one that only the other game had seen
std::uint32_t g_clashRecoils = 0;
struct ShownSpark {
    std::uint64_t at;
    bool theirs;  // the other game's, made here
};
ShownSpark g_shownSparks[8] = {};  // bounced swings
int g_shownNext = 0;

bool ShownAlready(bool theirs, std::uint32_t entry) {
    const std::uint64_t now = GetTickCount64();
    if (entry != kBounceSpark) {
        if (now - g_blockAt >= kOneBlockMs) return false;
        ++g_clashTwice;
        return true;
    }
    for (ShownSpark& s : g_shownSparks) {
        if (!s.at || s.theirs == theirs || now - s.at > kSameClashMs) continue;
        s.at = 0;  // one for one
        ++g_clashTwice;
        return true;
    }
    return false;
}

void NoteShown(bool theirs, std::uint32_t entry) {
    if (entry != kBounceSpark) g_blockAt = GetTickCount64();
    else g_shownSparks[g_shownNext++ % 8] = {GetTickCount64(), theirs};
}

void __fastcall HookClashSpark(std::uintptr_t a, std::uintptr_t set, std::uint32_t entry, std::uintptr_t b) {
    std::uint32_t fa = 0x80, fb = 0x80;
    float pa[3] = {}, pb[3] = {}, radius = 0;
    const std::uintptr_t oa = ClashSide(a, &fa, pa), ob = ClashSide(b, &fb, pb);
    std::uintptr_t sora = 0;
    ReadAny(ExeBase() + game::kListHead, &sora);
    const std::uintptr_t copy = PuppetCloneActor();
    const bool drawn = !(fa & 0x80) && !(fb & 0x80);
    const int who = sora && (oa == sora || ob == sora) ? 0 : copy && (oa == copy || ob == copy) ? 1 : 2;
    ReadAny(a + 0xC, &radius);
    const float d[3] = {pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), k = len > 0.001f ? radius / len : 0;
    const float place[3] = {pa[0] + d[0] * k, pa[1] + d[1] * k, pa[2] + d[2] * k};  // as the game places it
    if (g_clashLog) {
        if (!drawn) ++g_clashSkipped;
        else ++g_clashDrawn[who];
        if (drawn && g_clashLines++ < 60) {
            auto name = [&](std::uintptr_t o) { return !o ? "none" : o == sora ? "our Sora" : o == copy ? "the copy" : Model(o); };
            Log("motion mirror: clash spark (TODO 1.388 log): entry %u, %s's attack - %s's, at (%.0f, %.0f, %.0f)", entry,
                name(oa), name(ob), place[0], place[1], place[2]);
        }
    }
    const std::uintptr_t mine = who == 0 ? sora : who == 1 ? copy : 0;  // the Sora in it
    const std::uintptr_t other = mine ? (oa == mine ? ob : oa) : 0;
    if (g_clashFx && drawn && mine && other && other != sora && other != copy &&
        (g_host || who == 0 ? WorldSyncShared(other) : WorldSyncSkipsBrain(other))) {
        const bool friends = g_host ? who == 1 : who == 0;  // the friend's Sora
        // The recoil is itself a shield (entry 13, L2596): the strike the other game saw blocked still meets it here, as
        // nothing in this game has marked it as sparked.
        const bool sameStrike = friends && entry == kBounceSpark && GetTickCount64() - g_toldAt < 300;
        const bool twice = sameStrike || (friends && ShownAlready(false, entry));
        if (twice || (!g_host && !friends)) {
            MarkSparked(a);
            MarkSparked(b);
            if (!twice) ++g_clashDropped;
            if (g_clashTwice + g_clashDropped <= 5 || g_clashLog)
                Log("motion mirror: our own clash spark (entry %u) on %s with our %s not drawn: %s", entry,
                    who ? "the copy" : "our Sora", Model(other), twice ? "shown already" : "the host's game sends it");
            return;
        }
        if (friends) NoteShown(false, entry);
        Event e{};
        e.kind = kKindHit;
        e.source = kHitClash;
        e.hitA = entry;
        e.hitB = who;
        const float* at = reinterpret_cast<const float*>(mine + 0x40) + 12;  // where that Sora is drawn
        for (int i = 0; i < 3; ++i) e.place[i] = place[i] - at[i], e.rot[i] = (oa == mine ? pb : pa)[i] - at[i];
        e.motion = ReadAt<std::int32_t>(mine + game::kActorMotion);
        e.hitC = AttackKind(oa == mine ? a : b) == 1;
        Queue(e, 0, kRoleNone);
        if (g_clashSent++ < 5 || g_clashLog)
            Log("motion mirror: clash spark #%u (entry %u) on %s with our %s: drawn and sent", g_clashSent, entry,
                who ? "the copy" : "our Sora", Model(other));
    }
    g_realClashSpark(a, set, entry, b);
}

bool LimitlessLimitAttack(std::uintptr_t attack) {
    __try {
        std::uintptr_t data = ReadAt<std::uintptr_t>(attack + 0x30);
        return data && (ReadAt<std::uint8_t>(data + 0x12) & 2) && ReadAt<std::uint32_t>(attack + 0x28) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A pull (its record's reaction 5, L2322) the copy makes: its own attack (Magnet Burst) or its spell's (g_quietAttacks:
// Magnet's). Its record's id in *id.
bool CopyPull(std::uintptr_t attack, std::uint16_t* id) {
    std::uintptr_t data = 0;
    std::uint32_t owner = 0;
    std::uint8_t reaction = 0;
    if (!ReadAny(attack + game::kAttackData, &data) || !data || !ReadAny(data + game::kAttackReaction, &reaction) ||
        reaction != game::kReactionPull || !ReadAny(data + 2, id))
        return false;
    const std::uintptr_t copy = PuppetCloneActor();
    if (copy && ReadAny(attack + 0x10, &owner) && owner && DecodeHandle(owner) == copy) return true;
    for (std::uintptr_t q : g_quietAttacks)
        if (q == attack) return true;
    return false;
}

std::uint64_t __fastcall HookCanHit(std::uintptr_t attack, std::uintptr_t actor) {
    if (g_on && GrabSyncSparesSora(attack, actor)) return 0;  // TODO 1.387: Sephiroth's 1354 only meets the block
    if (g_on && attack && LimitlessLimitAttack(attack)) {
        if (g_limitlessHits++ < 10)
            Log("motion mirror: %s's Limit attack would hit %s with no Limit running here: no hit",
                Model(DecodeHandle(ReadAt<std::uint32_t>(attack + 0x10))), Model(actor));
        return 0;
    }
    // A ride (TODO 1.126, world_sync.cpp's carriers): our game's tornado never takes the copy; the other player's own
    // game gives it its ride. Here, both games.
    if (g_on && attack && actor && actor == PuppetCloneActor()) {
        std::uintptr_t owner = DecodeHandle(ReadAt<std::uint32_t>(attack + 0x10));
        if (owner && WorldSyncCarrier(owner)) {
            if (g_realCanHit(attack, actor) && g_carrierHits++ < 10)
                Log("motion mirror: our %s would take the copy: no hit (the other player's own game runs its ride)",
                    Model(owner));
            return 0;
        }
    }
    // TODO 1.257 (your pick 2026-11-19 'damage, no reaction', F749): while an enemy's script holds our Sora, the copy's
    // swing on it lands no hit here. Alone nobody can hit an enemy that holds you, and Data Luxord's hit act replaced his
    // card penalty on our Sora (Game Over). The friend's claims still take its HP (world_sync.cpp: not to 0 then).
    if (g_on && g_host && attack && actor) {
        std::uintptr_t copy = PuppetCloneActor();
        if (copy && DecodeHandle(ReadAt<std::uint32_t>(attack + 0x10)) == copy && GrabSyncHolding(actor) == 1 &&
            !ReactionSyncBothJump(actor)) {  // held too, the friend's game claims nothing: its Jump would do no damage
            if (GetTickCount64() - g_holdingHitLog >= 1000 && (g_holdingHitLog = GetTickCount64()))
                Log("motion mirror: the copy's swing on our %s while it holds our Sora: no hit (no reaction; the "
                    "friend's claim takes its HP)", Model(actor));
            return 0;
        }
    }
    // TODO 1.363 (your pick 2026-12-10, F1254): the friend's pull (Magnet Burst, Magnet's spells) lands on a host enemy
    // with HP as it would on ours: the pull is that enemy's own reaction, and only the game that runs the enemy can play
    // it (the friend's is blocked by world sync). Its damage still comes by the friend's claims alone: world_sync.cpp
    // drops what the copy's hits take here.
    std::uint16_t pullId = 0;
    if (g_on && g_host && attack && actor && WorldSyncHitsByClaim(actor) == 2 && CopyPull(attack, &pullId)) {
        const std::uint64_t lands = g_realCanHit(attack, actor);
        static std::uint16_t lastId = 0;  // each attack id logged at least once (Magnet Burst's 1900, Magnega's)
        if (lands && (g_copyPulls++ < 10 || (pullId != lastId && g_copyPulls < 100)) && (lastId = pullId))
            Log("motion mirror: the friend's pull (attack %u) lands on our %s (TODO 1.363; %u so far)", pullId,
                Model(actor), g_copyPulls);
        if (lands && g_testPullRemovesCopy && !g_pullRemovedCopy) {  // forced-failure bench: the copy gone mid-pull
            g_pullRemovedCopy = true;
            Log("motion mirror: TEST (KH2COOP_TEST_PULL_REMOVES_COPY): the copy removed as its pull lands");
            PuppetRemoveCopy();
        }
        return lands;
    }
    // TODO 1.201: the copy's replayed swing against a host object with no stat block: the friend's game sends the
    // hits its Sora landed (world_sync.cpp's hit claims), so here it lands none; both would count a hit twice.
    // TODO 1.277 step 2: the same for an enemy with HP (your pick 2026-11-24): the friend's game sends each hit its
    // Sora landed whole, and the host's game runs it once (world_sync.cpp PlayEnemyHit).
    if (int byClaim = g_on && g_host && attack && actor ? WorldSyncHitsByClaim(actor) : 0) {
        std::uintptr_t copy = PuppetCloneActor();
        // Not while that object's own script holds the copy: the swing is part of its scene, which our game decides
        // (Port Royal's barrel is thrown by the hit of the motion it captured the copy into, TODO 1.225); the
        // friend's game sends no claim for it then (puppet.cpp ClaimNoHpHit). An enemy with HP: not while any script
        // holds the copy, as the friend's game claims nothing then (TODO 1.84).
        // TODO 1.244: a capture with no hook counts too (the carousel's Spin, F714): the friend's game claims nothing
        // while it holds its Sora (GrabSyncOurSoraHeldBy), and with the hook alone neither game landed its 964.
        bool hooked = byClaim == 1 && GrabSyncCopyHookedBy(actor);
        bool here = byClaim == 2 ? GrabSyncCopyHeld() : hooked || GrabSyncCopyHeldBy(actor);
        // Whose attack it is: +0xC. A team 1 attack (an enemy's shot sent back) has the player of the moment at +0x10
        // instead, so the copy's bounced shots hit Xigbar here and by the friend's claim too (TODO 1.449).
        bool swing = copy && DecodeHandle(ReadAt<std::uint32_t>(attack + 0xC)) == copy;
        if (swing && !here && !MotionMirrorHostOnly(attack)) return 0;
        static std::uint32_t heldLogs = 0;
        if (swing && byClaim == 1 && !hooked && heldLogs < 20 && ++heldLogs)  // a check only: does the game take it
            Log("motion mirror: the copy's swing on our %s, which holds the copy with no hook: %s (TODO 1.244)",
                Model(actor), g_realCanHit(attack, actor) ? "it lands here" : "the game's own check refuses it");
    }
    if (g_on && attack)
        for (std::uintptr_t q : g_quietAttacks)
            if (q == attack) {
                if (g_realCanHit(attack, actor) && g_quietHits++ < 10)  // a check only: to count what it stops
                    Log("motion mirror: the copy's spell attack would hit %s: no hit (the caster's game deals it)",
                        Model(actor));
                return 0;
            }
    return g_realCanHit(attack, actor);
}

void SendQueued() {
    for (int m = 0; m < kSendPerFrame; ++m) {
        char buf[sizeof(Packet) + kPerPacket * sizeof(Event)];
        Packet p{kMagic, kVersion, AvatarLinkBuild(), 0};
        int n = 0;
        for (int i = 0; i < kSendRing && n < kPerPacket; ++i) {  // oldest first
            Queued& q = g_queue[(g_queueNext + i) % kSendRing];
            if (!q.e.id || q.sent) continue;
            std::memcpy(buf + sizeof(Packet) + n * sizeof(Event), &q.e, sizeof(Event));
            q.sent = 1;
            ++n;
        }
        if (!n) return;
        p.count = static_cast<std::uint8_t>(n);
        std::memcpy(buf, &p, sizeof(p));
        AvatarLinkSendReliable(buf, static_cast<int>(sizeof(Packet) + n * sizeof(Event)), kLateMs, kStreamMotion);
    }
}

// ---- Receiver ----

bool PlaysSentMotion(std::uintptr_t actor) {
    for (const Kept& k : g_kept)
        if (k.actor && k.actor == actor && ReadPtr(actor + game::kActorMotionBank) == k.bank) return true;
    return false;
}

// Our actor for the other player's Limit's prop, while it is still that one and stays (TODO 1.501), else 0.
std::uintptr_t TheirPropActor() {
    const TheirProp& p = g_theirProp;
    return p.actor && !p.leaving && live::Kept(p.held, p.actor) && live::ActorStaying(p.actor) ? p.actor : 0;
}

// The game's attack maker writes decode(owner)+0xCF0 unchecked (TODO 1.132, L114): an owner that no longer decodes
// (its handle's base slot empty, as the game's decode exe+0x4AD3F0 reads it) crashed the friend's game at
// exe+0x3D26A5 while a Drive or a Game Over sent a companion away. Such an attack can't be made: skip it.
std::uint32_t g_deadOwnerSkips = 0;

bool OwnerGone(std::uint32_t h) { return !h || !HandleBase(h); }

void __fastcall HookMotionAttack(std::uint32_t* set, int a, int b, std::uintptr_t c, int d) {
    std::uint32_t h = set ? *set : 0;
    if (OwnerGone(h)) {
        if (g_deadOwnerSkips++ < 10) {
            std::uintptr_t actor = reinterpret_cast<std::uintptr_t>(set) - 0xC10;  // the set is actor+0xC10 (L114)
            Log("motion mirror: an attack whose owner is gone (handle %08X) not made: actor %s%s, from exe+0x%llX "
                "(%u so far)",
                h, live::Listed(actor) ? Model(actor) : "?", actor == PuppetDrivenActor() ? " (the Sora copy)" : "",
                static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase()),
                g_deadOwnerSkips);
        }
        return;
    }
    std::uintptr_t owner = g_on ? DecodeHandle(h) : 0;
    if (owner && (owner == g_replayTarget || PlaysSentMotion(owner) ||
                  (owner == g_theirProp.actor && live::Kept(g_theirProp.held, owner)))) {
        if (g_attacksDropped++ < 10)
            Log("motion mirror: no attack for our %s's sent motion (the sender's game makes it)", Model(owner));
        return;
    }
    g_realMotionAttack(set, a, b, c, d);
}

std::uintptr_t Resolve(std::uint8_t role, std::uint32_t where, std::uint32_t obj) {
    switch (role) {
        case kRoleSora:
            return PuppetDrivenActor();
        case kRoleCompanion:
            return WorldSyncMirroredCompanion(obj);
        case kRoleSameAddress: {
            std::uintptr_t a = ExeBase() + where;
            return live::Listed(a) && ObjId(a) == obj ? a : 0;
        }
        case kRoleProp:
            return g_theirProp.obj == obj ? TheirPropActor() : 0;
    }
    return 0;
}

const char* Whose(std::uint8_t role) {
    return role == kRoleSora ? "copy of their Sora"
           : role == kRoleCompanion ? (g_host ? "companion (the friend's Limit partner)" : "mirrored companion")
                                    : "actor";
}

void Skip(const Event& e, const char* why) {
    ++g_skipped;
    if (g_skipLogs++ < 30)
        Log("motion mirror: the %s's %s %d not played: %s", g_host ? "friend" : "host",
            e.kind == kKindFile      ? "Limit motion"
            : e.kind == kKindCapture ? "captured motion"
            : e.kind == kKindSpell   ? "spell"
            : e.kind == kKindHit     ? "hit effect"
            : e.kind == kKindLimitFx ? "Limit effect, call"
            : e.kind == kKindLimitProp ? "Limit's prop, number"
            : e.kind == kKindPull    ? "Limit's pull, attack"
                                     : "form effect, call",
            e.kind >= kKindHit ? static_cast<int>(e.source) : e.motion, why);
}

// KH2COOP_TEST_MOTION_MISS=N (bench only): every Nth capture replay asks for motion 0x3FFF, which no set has, so the
// missing-motion branch runs (PuppetCanCapture refuses it; nothing is played instead).
int TestMotion(int motion) {
    static const int every = EnvInt("KH2COOP_TEST_MOTION_MISS", 0);
    static int n = 0;
    if (every <= 0) return motion;
    if (n == 0) Log("motion mirror: TEST (KH2COOP_TEST_MOTION_MISS=%d): every %d-th capture replay asks for motion 0x3FFF", every, every);
    return ++n % every == 0 ? 0x3FFF : motion;
}

// What a full waiting list drops first: a hit or an effect's start (one effect missing), then an effect's end call
// (its effect would stay), a motion or a spell last.
int DropOrder(const Event& e) {
    if (e.kind == kKindHit) return 2;
    if (e.kind == kKindPull) return e.hitB ? 1 : 2;
    if (e.kind == kKindLimitFx) return StartsScriptFx(e.source) ? 2 : 1;
    if (e.kind == kKindFormFx) return e.source == kShotStart ? 2 : 1;
    return 0;
}

// The game's own call, as the peer's game made it (bar set: a Limit's motion with its effects from `slot`, else a
// capture from source).
bool Call(const Event& e, std::uintptr_t target, std::uintptr_t bar, std::uintptr_t source, void* slot) {
    bool ok = true;
    g_replaying = true;
    g_replayTarget = target;
    __try {
        if (bar)
            g_realFileMotion(nullptr, bar, slot, target, e.motion, e.blend, nullptr);
        else
            g_realCapture(reinterpret_cast<std::uintptr_t*>(source + game::kActorMotCtrl), target, e.motion, e.blend);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    g_replaying = false;
    g_replayTarget = 0;
    return ok;
}

bool IsSource(std::uintptr_t a, std::uint32_t obj);  // below
std::uint32_t g_rideLogs = 0, g_rideEndLogs = 0;

// A kept ride ends (see Kept::ride): stand_in.cpp hides the copy's board.
void EndRide(const Kept& k) {
    if (k.ride && g_rideEndLogs++ < 40) Log("motion mirror: the other player's ride ended");
}

void Keep(std::uintptr_t actor, std::uintptr_t bank, int motion, bool spell, bool limit, std::uintptr_t ride = 0) {
    Kept* k = nullptr;  // this actor's entry, else a free one, else the oldest
    for (Kept& c : g_kept)
        if (c.actor == actor) k = &c;
    for (Kept& c : g_kept)
        if (!k && !c.actor) k = &c;
    if (!k) {
        k = &g_kept[0];
        for (Kept& c : g_kept)
            if (c.tick < k->tick) k = &c;
    }
    if (k->ride && (k->actor != actor || k->ride != ride)) EndRide(*k);  // another motion took its place
    *k = {actor, bank, motion, GetTickCount64(), spell, limit, ride, ride ? ObjId(ride) : 0};
}

std::uintptr_t LimitFxHolder() { return reinterpret_cast<std::uintptr_t>(g_limitFx); }

bool LimitFxLive() {
    std::uintptr_t h = LimitFxHolder(), pax = 0;
    return g_limitFxPax && ReadAny(h, &pax) && pax == g_limitFxPax && Room() == g_limitFxRoom && live::RoomEpoch() == g_limitFxEpoch &&
           FormLookHolderListed(h) && FormLookLiveFileAt(pax) == g_limitFxEntry;
}

// KH2COOP_DEBUG: where our copy of the other player's Limit script effect is at an end call on it (end 0: our holder
// for that Limit ends), against where it was made: the first 80 lines of a Limit, for the bench's moves_check. Fields
// read only through its checked part.
void TraceTheirFx(const TheirFx& t, std::uint32_t end) {
    if (!g_movesTrace || !t.n || t.holder || g_theirTraced >= 80) return;
    ++g_theirTraced;
    bool same = LimitFxLive() && HolderKeeps(t.record, t.fx) && FxPart(t.fx) == t.part;
    float* place = same ? WorldMirrorFxField(38, t.fx) : nullptr;
    float* rot = place ? WorldMirrorFxField(41, t.fx) : nullptr;
    if (rot)
        Log("motion mirror: the other player's Limit script effect #%u end 0/%u: made at (%.1f, %.1f, %.1f), now at "
            "(%.1f, %.1f, %.1f) turned (%.3f, %.3f)",
            t.n, end, t.from[0], t.from[1], t.from[2], place[0], place[1], place[2], rot[0], rot[1]);
    else
        Log("motion mirror: the other player's Limit script effect #%u end 0/%u: made at (%.1f, %.1f, %.1f), ran out "
            "or gone", t.n, end, t.from[0], t.from[1], t.from[2]);
}

// Ends our holder while its file is still in place: its effects killed (the kill reads the file, L259), unlinked,
// zeroed. One the game let go of already (a map teardown) is only zeroed: its records went with the map.
void EndLimitFx(const char* why) {
    if (!g_limitFxPax) return;
    std::uintptr_t h = LimitFxHolder(), at = 0, next = 0;
    std::uint64_t size = 0;
    bool listed = FormLookHolderListed(h);
    // Its data still where the PAX is: +0x60 (+0x58 before any layout; a pending move's data stays at +0x60).
    bool inPlace = ReadAny(g_limitFxEntry + 0x60, &at) && ReadAny(g_limitFxEntry + 0x58, &next) &&
                   ReadAny(g_limitFxEntry + 0x50, &size) && (at ? at : next) <= g_limitFxPax &&
                   g_limitFxPax < (at ? at : next) + size;
    for (const TheirFx& t : g_theirFx) TraceTheirFx(t, 0);
    FormLookHolderEnd(h);
    for (TheirFx& t : g_theirFx) t = {};  // their effects went with it
    g_theirTraced = 0;
    if (g_theirMoves.applied || g_theirMoves.noEffect || g_theirMoves.stale)
        Log("motion mirror: the other player's Limit script effects moved: states applied %u, for an effect we don't "
            "have (any more) %u, older than one applied %u; refused, not a number we'd write: %u so far",
            g_theirMoves.applied, g_theirMoves.noEffect, g_theirMoves.stale, g_statesBad);
    g_theirMoves = {};
    Log("motion mirror: the other player's Limit effects ended (%s)%s", why,
        !listed ? ": the game had let go of them already"
        : inPlace ? "" : ": BUG: its file wasn't in place any more (a change we didn't see)");
    g_limitFxPax = g_limitFxEntry = 0;
}

// Our holder for the other player's Limit whose live motion file is `bar`, filled once per Limit from our own copy of
// its PAX: the Limit file's type-0x12 entry, as the game finds it (exe+0x3D96D0, L258). 0 if there is none.
std::uintptr_t LimitFxFor(const Event& e, std::uintptr_t bar) {
    std::uintptr_t entry = FormLookLiveFileAt(bar), file = 0, pax = 0;
    if (!entry || !ReadAny(entry + 0x58, &file)) return 0;
    std::uint32_t n = BarCount(file);
    for (std::uint32_t i = 0; i < n && !pax; ++i) {
        std::uint16_t type = 0;
        std::uint32_t handle = 0;
        if (ReadAny(file + 0x10 + 0x10 * i, &type) && type == 0x12 && ReadAny(file + 0x18 + 0x10 * i, &handle))
            pax = DecodeHandle(handle);
    }
    static int logged = 0;
    const char* name = reinterpret_cast<const char*>(entry + 4);
    if (!IsPax(pax) || FormLookLiveFileAt(pax) != entry) {
        if (logged++ < 5)
            Log("motion mirror: the other player's Limit file %.40s has no PAX of its own (exe+0x%X): its effects aren't "
                "made here", name, ExeOffset(pax));
        return 0;
    }
    if (e.pax && pax != bar + e.pax - e.file && logged++ < 5)  // the sender's PAX, at the same place in the file
        Log("motion mirror: the other player's Limit PAX: ours at exe+0x%X, theirs exe+0x%X (file exe+0x%X, ours exe+0x%X)",
            ExeOffset(pax), e.pax, e.file, ExeOffset(bar));
    std::uintptr_t h = LimitFxHolder();
    if (g_limitFxPax == pax && LimitFxLive()) return h;
    EndLimitFx("another Limit's file");
    // The fill links it by handle: our DLL's 32 MB area takes one of the handle table's 64 slots for good (L259).
    std::uintptr_t area = h & ~std::uintptr_t(0x1FFFFFF);
    int freeSlots = 0;
    bool ours = false;
    for (std::uint32_t i = 0; i < 64; ++i) {
        std::uintptr_t base = HandleBase(0x80000000u | i << 25);
        freeSlots += !base;
        ours = ours || base == area;
    }
    if (!ours && freeSlots < 4) {
        if (logged++ < 5) Log("motion mirror: only %d handle slots free: the other player's Limit effects aren't made", freeSlots);
        return 0;
    }
    if (!FormLookHolderFill(h, pax)) {
        if (logged++ < 5) Log("motion mirror: BUG: our Limit effect holder is still listed: not filled again");
        return 0;
    }
    g_limitFxPax = pax;
    g_limitFxEntry = entry;
    g_limitFxRoom = Room();
    g_limitFxEpoch = live::RoomEpoch();
    ++g_limitFxFills;
    Log("motion mirror: the other player's Limit effects: our holder filled from %.40s's PAX at exe+0x%X (handle slots "
        "free %d%s)", name, ExeOffset(pax), freeSlots, ours ? "" : ", our area takes one now");
    return h;
}

// Why our Limit preload waits, or null. The other player's Limit runs here: its partner and our copy play motions from
// its file, and a party member leaving for it changes which Limits are usable, so the preload moved that file under
// the replay (TODO 1.119: purecall on a destroyed motion object in exe+0x3C8A40, bench 2026-11-10 2 of 2). Or an actor
// of ours still plays a motion from a replayed Limit's file after it ended. Kept rule: the actor is in the actor list
// and still plays from the bank we gave it (a new actor at that address in another motion releases it).
const char* PreloadHold() {
    if (LimitSyncPeerLimit()) return "the other player's Limit runs";
    for (const Kept& k : g_kept)
        if (k.limit && live::Listed(k.actor) && ReadPtr(k.actor + game::kActorMotionBank) == k.bank)
            return "an actor of ours still plays a motion from the other player's Limit file";
    return nullptr;
}

void __fastcall HookLimitPreload() {
    const char* why = PreloadHold();
    if (why != g_preloadWhy) {
        std::uint64_t now = GetTickCount64();
        if (!g_preloadWhy) {
            g_preloadSince = now;
            ++g_preloadHolds;
        }
        if (why)
            Log("motion mirror: our Limit preload waits: %s", why);
        else
            Log("motion mirror: our Limit preload runs again (held %.1f s)", (now - g_preloadSince) / 1000.0);
        g_preloadWhy = why;
    }
    if (why) return;
    EndLimitFx("our Limit preload may move its file now");
    g_preloading = true;
    g_realLimitPreload();
    g_preloading = false;
}

// TODO 1.499: an effect tied to the camera (its entry's flag 0x20000: the game puts it before our camera each frame,
// F1731) belongs to the doer's screen only. Every start by an effect set goes through here; only the sets that play
// the other player's moves are looked at, so a boss's, our own Limit's and our own form's stay.
constexpr std::uint8_t kHolderStartBytes[] = {0x40, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x58, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0xF1};
constexpr std::uint32_t kFxOnCamera = 0x20000;
using PFN_HolderStart = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t, std::uint32_t, std::uint32_t,
                                                    std::uint32_t, std::uintptr_t);
PFN_HolderStart g_realHolderStart = nullptr;

// The other player's moves' effect sets here: their Limit's, our copy's own, their Limit's prop's own.
bool TheirHolder(std::uintptr_t holder) {
    const std::uintptr_t copy = PuppetCloneActor();
    return holder == LimitFxHolder() || (copy && holder == copy + game::kHolderAt) ||
           (g_theirProp.actor && holder == g_theirProp.actor + game::kHolderAt &&
            live::Kept(g_theirProp.held, g_theirProp.actor));
}

bool OnCamera(std::uintptr_t holder, std::uint32_t id) {  // as the game picks it: the first entry with that id
    std::uintptr_t pax = 0, entries = 0;
    std::int32_t count = 0;
    if (!ReadAny(holder, &pax) || !pax || !ReadAny(pax + 8, &count) || !ReadAny(holder + 8, &entries)) return false;
    for (std::int32_t i = 0; i < count && i < 0x1000; ++i) {
        std::uint16_t is = 0;
        std::uint32_t flags = 0;
        if (!ReadAny(entries + 0x50 * i + 2, &is)) return false;
        if (is == id) return ReadAny(entries + 0x50 * i + 0x10, &flags) && (flags & kFxOnCamera);
    }
    return false;
}

// 0 is the game's own answer for an id its set hasn't got, so every caller takes it.
std::uintptr_t __fastcall HookHolderStart(std::uintptr_t holder, std::uint32_t id, std::uint32_t a, std::uint32_t b,
                                          std::uint32_t c, std::uintptr_t owner) {
    if (TheirHolder(holder) && OnCamera(holder, id)) {
        static std::uint32_t kept = 0;
        if (kept++ < 40)
            Log("motion mirror: the other player's %s effect %u not made: it belongs to their camera (TODO 1.499; %u so far)",
                holder == LimitFxHolder() ? "Limit" : "body", id, kept);
        return 0;
    }
    return g_realHolderStart(holder, id, a, b, c, owner);
}

// Inside our Limit preload a Limit counts as usable without its ability, so the game also loads the Limits the other
// player has equipped and we don't: the replay plays them from our own file, and without it the copy and the partner
// stand idle (TODO 1.65, F528). The row's ability id is 0 for the second call only, which makes the check skip it;
// the menu and the Limit start ask outside the preload and get the game's own answer. No more rows pass than on a
// save with every Limit equipped (5 with Donald and Goofy; the preload's list holds 8).
std::uint64_t __fastcall HookLimitUsable(std::uintptr_t row) {
    std::uint64_t ok = g_realLimitUsable(row);
    if (static_cast<std::uint8_t>(ok) || !g_preloading) return ok;
    std::uint16_t* ability = reinterpret_cast<std::uint16_t*>(row + 0x2A);
    std::uint16_t was = *ability;
    *ability = 0;
    ok = g_realLimitUsable(row);
    *ability = was;
    std::uint32_t bit = 1u << (*reinterpret_cast<const std::uint8_t*>(row) & 31);
    if (static_cast<std::uint8_t>(ok) && !(g_preloadTook & bit)) {
        g_preloadTook |= bit;
        Log("motion mirror: our Limit preload also takes %.32s (ability 0x%X isn't equipped here): the other player may "
            "use it", reinterpret_cast<const char*>(row + 4), was);
    }
    return ok;
}

// The peer's spell on our copy: the game's own cast, as the command does it (exe+0x3A9DD0 also keeps the entry at
// +0xDA0 for the cast trigger and sets +0x124 bit 18).
void PlaySpell(const Event& e) {
    std::uintptr_t copy = PuppetCloneActor();
    if (!copy) return Skip(e, "no Sora copy in this room");
    if (SpellSlot(static_cast<std::uint32_t>(e.motion)) < 0) {
        LogSpellSlots();
        return Skip(e, "that spell isn't loaded in our game");
    }
    // The caster's form for the spell's variant (TODO 1.187): the copy is never in a form (+0xDE0 0, puppet.cpp), and
    // the cast hands the variant to the spell script there and then (exe+0x3C6150 doesn't read it): for the call only.
    std::uint32_t form = 0, flags = 0;
    bool asForm = e.form && ReadAny(copy + game::kActorForm, &form) && ReadAny(copy + game::kActorFlags6C8, &flags);
    if (asForm) {
        *reinterpret_cast<std::uint32_t*>(copy + game::kActorForm) = e.form;
        *reinterpret_cast<std::uint32_t*>(copy + game::kActorFlags6C8) = flags | 0x80;
    }
    ReactionSyncCopyAim(e.sourceNet, e.sourceInstance, e.hitA, e.hitB);  // before the cast: its 2/23 (TODO 1.416)
    std::uintptr_t entry = 0;
    bool ok = true;
    g_replaying = true;
    g_replayTarget = copy;
    g_casting = true;
    __try {
        entry = g_realCast(copy, static_cast<std::uint32_t>(e.motion), static_cast<std::uint8_t>(e.source ? 1 : 0));
        if (entry) {
            *reinterpret_cast<std::uintptr_t*>(copy + kCastEntry) = entry;
            *reinterpret_cast<std::uint32_t*>(copy + game::kActorFlags124) |= 0x40000;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    if (asForm) {
        *reinterpret_cast<std::uint32_t*>(copy + game::kActorForm) = form;
        auto* f = reinterpret_cast<std::uint32_t*>(copy + game::kActorFlags6C8);
        *f = (*f & ~0x80u) | (flags & 0x80);
        if (g_playLogs < 40)
            Log("motion mirror: the %s's spell 0x%X cast as form %u (the copy's own: form %u, +0x6C8 bit 7 %u)",
                g_host ? "friend" : "host", e.motion, e.form, form, (flags >> 7) & 1);
    }
    g_casting = false;
    g_replaying = false;
    g_replayTarget = 0;
    if (!ok) return Skip(e, "exception in the game's cast");
    if (!entry) return Skip(e, "the game didn't start it");
    g_castActor = copy;
    g_castEntry = entry;
    g_castSpell = static_cast<std::uint32_t>(e.motion);
    g_castTriggered = false;
    g_reflect[1].cast = e.id;
    ++g_spellsCast;
    if (std::int32_t motion = 0; ReadAny(copy + game::kActorMotion, &motion)) Keep(copy, 0, motion, true, false);
    if (g_playLogs++ < 40)
        Log("motion mirror: cast the %s's spell 0x%X on our copy of their Sora%s (motion now %d)", g_host ? "friend" : "host",
            e.motion, e.source ? " (in the air)" : "", ReadAt<std::int32_t>(copy + game::kActorMotion));
}

// shortcut: a distance (500) for 'the thing the other Sora is using', guessed with room for lag. Real state: a
// number both games share for it (a chest's treasure row, a spawn serial). TODO 8.11.
constexpr float kNearSource = 500.0f;

bool IsSource(std::uintptr_t a, std::uint32_t obj) {
    return a && live::Listed(a) && ObjId(a) == obj && ReadPtr(a + game::kActorMotCtrl + 0x10) == a;
}

// A capture's source in our game: our copy world sync paired with the host's actor, else the actor at the same address.
std::uintptr_t CaptureSource(const Event& e, bool& paired) {
    paired = false;
    __try {
        if (e.sourceNet) {
            std::uintptr_t a = g_host ? WorldSyncHostActor(e.sourceNet, e.sourceInstance)
                                      : WorldSyncBoundActor(e.sourceNet, e.sourceInstance);
            if (IsSource(a, e.sourceObj)) {
                paired = true;
                return a;
            }
        }
        std::uintptr_t a = Resolve(e.sourceRole, e.source, e.sourceObj);
        if (a != StandInCopyRide() && IsSource(a, e.sourceObj)) return a;
        // A source world sync doesn't number and that isn't at the same address here (a chest: the other Sora's
        // opening pose showed only when the two games happened to make the chest at one address, TODO 1.234): our
        // actor of that object nearest to our copy of their Sora, which the capture plays on and which stands at
        // it. Never for a numbered source: that one waits for its pairing (SourceNotPairedYet). Except a ride each game
        // runs for its own player (a skateboard): the host numbers its boards, the friend's game binds none, so the
        // number pairs nothing there and the same address is luck (two-PC run 2026-11-22: no Hop On shown, F807). Our board may be
        // anywhere in the room, ridden off by our own Sora (TODO 1.578): only its motions are used.
        std::uintptr_t copy = PuppetCloneActor(), best = 0;
        if ((e.sourceNet && !WorldSyncCarrierObject(e.sourceObj)) || !e.sourceObj || !copy) return 0;
        const float* me = reinterpret_cast<const float*>(copy + 0x40) + 12;  // where the copy is drawn
        float bestGap = WorldSyncSkateboard(e.sourceObj) ? 1e30f : kNearSource * kNearSource;
        std::uintptr_t c = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
        for (int n = 0; c && n < 512; ++n, c = DecodeHandle(ReadAt<std::uint32_t>(c + game::kNextActor))) {
            if (c == copy || c == StandInCopyRide() || ObjId(c) != e.sourceObj || ReadPtr(c + game::kActorMotCtrl + 0x10) != c) continue;
            const float* at = reinterpret_cast<const float*>(c + 0x40) + 12;
            float dx = at[0] - me[0], dy = at[1] - me[1], dz = at[2] - me[2], gap = dx * dx + dy * dy + dz * dz;
            if (gap < bestGap) best = c, bestGap = gap;
        }
        return best;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Our first actor of that object, else 0 (the holder of its effects for the host's hits, PlayHitOnUs).
std::uintptr_t ActorOfObj(std::uint32_t obj) {
    std::uintptr_t a = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    for (int n = 0; a && n < 512 && ObjId(a) != obj; ++n) a = DecodeHandle(ReadAt<std::uint32_t>(a + game::kNextActor));
    return a && ObjId(a) == obj ? a : 0;
}

// A capture by an actor world sync pairs, which our game hasn't paired yet (a script made it a frame before the
// capture, and our copy of it is bound when the host's next packets come): it waits, up to kLateMs after it came.
// The same for the host's hit from an object our game makes a frame later (Data Luxord's cards, TODO 1.402).
bool SourceNotPairedYet(const Event& e) {
    bool paired;
    if (e.kind == kKindHit && (e.source == kHitOnUs || e.source == kHitOnHost))
        return !g_host && e.room == Room() && !ActorOfObj(e.sourceObj);
    return e.kind == kKindCapture && e.sourceNet && e.room == Room() && !CaptureSource(e, paired);
}

// The other player's Limit's landed hit: made from our holder of that Limit at the sender's place (owner 0, as the
// game's own hits, L256), only in the effects' field mode (L256: mode 2 reads the owner).
void PlayLimitHit(const Event& e) {
    const char* why = !LimitFxLive() ? "no effects of the other player's Limit here (yet)"
                      : ReadAt<std::uint32_t>(ExeBase() + game::kEffectMode) != 1 ? "the effects aren't in their field mode"
                                                                           : nullptr;
    std::uintptr_t fx = 0;
    if (!why) {
        g_replaying = true;
        fx = g_realHitEffect(LimitFxHolder(), e.hitMask, e.place, e.hitA, e.hitB, e.hitC);
        g_replaying = false;
        if (!fx) why = "the game made no effect";
    }
    if (why) {
        if (g_limitHitsSkipped++ < 5) Log("motion mirror: the other player's Limit hit effect not made: %s", why);
        return;
    }
    if (g_limitHitsPlayed++ < 3)
        Log("motion mirror: the other player's Limit hit effect (mask 0x%llX) made at (%.0f, %.0f, %.0f)",
            static_cast<unsigned long long>(e.hitMask), e.place[0], e.place[1], e.place[2]);
}

// Receiver: `record` is still on our holder's record list (our Limit's holder by default) and still holds the effect
// `fx` (live::HolderKeeps). The walk's longest run is its cost, in the per-Limit moves line.
bool HolderKeeps(std::uintptr_t record, std::uintptr_t fx, std::uintptr_t holder) {
    std::uint32_t steps = 0;
    const bool kept = live::HolderKeeps(holder ? holder : LimitFxHolder(), record, fx, &steps);
    g_holderWalkMax = (std::max)(g_holderWalkMax, steps);
    return kept;
}

// The other player's Limit script's effect: its start made from our holder of that Limit with the game's own call and
// put where the doer's script put it, or one of its end calls run on ours by its number.
void PlayLimitFx(const Event& e) {
    std::uint32_t index = e.source;
    if (StartsScriptFx(index)) {
        const bool onProp = index == kShotStartBound;  // from the prop's own effects (TODO 1.501)
        std::uintptr_t owner = e.targetRole == kRoleNone ? 0 : Resolve(e.targetRole, 0, e.targetObj);
        const std::uintptr_t holder = onProp && owner ? owner + game::kHolderAt : 0;
        const char* why = !onProp && !LimitFxLive() ? "no effects of the other player's Limit here (yet)"
                          : ReadAt<std::uint32_t>(ExeBase() + game::kEffectMode) != 1 ? "the effects aren't in their field mode"
                          : e.targetRole != kRoleNone && !owner ? "its owner isn't in our game"
                          : !Sane(e.place) ? "its place isn't one we'd write"
                                                                : nullptr;
        std::uintptr_t fx = 0, record = 0, part = 0;
        if (!why) {
            using PFN_Start = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t, std::uint32_t, std::uintptr_t);
            using PFN_Bound = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t, std::uint32_t, std::uint32_t,
                                                         std::uintptr_t);
            g_replaying = true;
            fx = onProp ? reinterpret_cast<PFN_Bound>(ExeBase() + game::kEffectStart)(
                              owner, e.hitB, e.hitC, static_cast<std::uint32_t>(e.motion), 0)
                        : reinterpret_cast<PFN_Start>(ExeBase() + kLimitEffectStart)(LimitFxHolder() - 0x18, e.hitB,
                                                                                    e.hitC, owner);
            g_replaying = false;
            part = FxPart(fx);
            if (!part || !ReadAny((onProp ? holder : LimitFxHolder()) + 0x18, &record) ||
                !HolderKeeps(record, fx, holder))
                why = "the game made no effect";
        }
        if (why) {
            if (g_scriptFxSkipped++ < 5)
                Log("motion mirror: the other player's Limit script effect %u (start 2/%u) not made: %s", e.hitB, index, why);
            return;
        }
        if (!onProp) std::memcpy(reinterpret_cast<void*>(part), e.place, sizeof(e.place));  // where the doer's is
        float* rot = g_limitFxMoves && !onProp ? WorldMirrorFxField(41, fx) : nullptr;  // and which way (TODO 1.189)
        if (rot && Sane(e.rot)) std::memcpy(rot, e.rot, sizeof(e.rot));
        else if (rot) ++g_statesBad;
        for (TheirFx& o : g_theirFx)
            if (o.n == e.hitA || o.fx == fx) o = {};
        // An empty slot first (TODO 1.190; one whose effect ran out by itself still waits for the doer's kill to finish
        // it), else the next one.
        TheirFx* slot = nullptr;
        for (int k = 0; k < kFxRing && !slot; ++k)
            if (!g_theirFx[k].fx) slot = &g_theirFx[k];
        if (!slot) {
            slot = &g_theirFx[g_theirFxNext++ % kFxRing];
            if (slot->fx && FxPart(slot->fx) == slot->part) ++g_theirFxOverwritten;  // alive: its end won't find it
        }
        *slot = {e.hitA, fx, record, part, {e.place[0], e.place[1], e.place[2]}, e.senderMs, holder};
        if (g_scriptFxMade++ < 3)
            Log("motion mirror: the other player's Limit script effect %u (start %s%u) made at (%.0f, %.0f, %.0f)%s%s",
                e.hitB, onProp ? "1/" : "2/", onProp ? index - 100 : index, e.place[0], e.place[1], e.place[2],
                owner ? " on our " : "", owner ? Model(owner) : "");
        return;
    }
    TheirFx* t = nullptr;
    for (TheirFx& o : g_theirFx)
        if (e.hitA && o.n == e.hitA) t = &o;
    if (!t) {
        ++g_scriptFxEndsGone;
        return;
    }
    TheirFx f = *t;
    if (EndsScriptFx(index)) *t = {};
    std::uint32_t flags = 0;
    std::uintptr_t part = 0;
    const std::uintptr_t prop = f.holder ? TheirPropActor() : 0;
    bool listed = (f.holder ? prop && prop + game::kHolderAt == f.holder : LimitFxLive()) &&
                  HolderKeeps(f.record, f.fx, f.holder) && ReadAny(f.fx + kFxFlags, &flags) &&
                  ReadAny(f.fx + kFxPart, &part);
    bool same = listed && !(flags & kFxKilled) && part == f.part;
    // Ours ran out by itself before the doer's kill: the kill finishes it (world_mirror.cpp EndedNotFinished).
    bool unfinished = listed && EndsScriptFx(index) && (flags & kFxKilled) && !(flags & 1) && !part;
    std::uint32_t h = same || unfinished ? HandleOf(f.fx) : 0;
    // 0/85 doesn't test the part (exe+0x2BE8F0 -> exe+0x2C2830 writes part+0x91, F382): 0/51 does, same finish.
    int call = unfinished && index == 85 ? 51 : static_cast<int>(index);
    auto fn = reinterpret_cast<void(__fastcall*)(std::uint64_t*)>(WorldCensusTrapReal(0, call));
    if (!h || !fn) {
        ++g_scriptFxEndsGone;
        return;
    }
    std::uint64_t args[16] = {kTagAddr | h, e.hitB, e.hitC};
    g_replaying = true;
    fn(args);
    g_replaying = false;
    ++g_scriptFxEndsRun;
}

// `want` on ours: on whom, or where it was let go, its motion, hidden or not. Our copy away for a moment: tried again at
// each step.
void ApplyTheirProp() {
    TheirProp& p = g_theirProp;
    const std::uintptr_t actor = TheirPropActor();
    if (!actor) return;
    const Event& e = p.want;
    const std::uintptr_t parent = e.targetRole == kRoleNone ? 0 : Resolve(e.targetRole, 0, e.targetObj);
    std::uint32_t on = 0, how = 0;
    ReadAny(actor + game::kActorParent, &on);
    ReadAny(actor + game::kActorParent + 4, &how);
    const std::uintptr_t had = on ? DecodeHandle(on) : 0;
    if (p.dirty && (parent || e.targetRole == kRoleNone)) {
        p.dirty = false;
        if (parent && (had != parent || how != e.hitA))
            GrabSyncAttach(actor, parent, static_cast<int>(e.hitA & 0xFFFF), static_cast<int>(e.hitA >> 16));
        if (!parent && had) GrabSyncDetach(actor);
        if (p.motion && PuppetHasMotion(actor, e.motion)) PuppetSetMotion(actor, e.motion, 0.0f, e.blend);
        p.motion = false;
        auto* fade = reinterpret_cast<float*>(actor + game::kActorFade);
        const bool hidden = fade[0] <= 0.0f && fade[1] <= 0.0f;
        if (hidden != ((e.hitB & kPropHidden) != 0)) fade[0] = hidden ? 1.0f : 0.0f, fade[1] = 0.0f;
    }
    if (e.targetRole != kRoleNone || p.dirty || !Sane(e.place) || !(std::fabs(e.rot[0]) < 100.0f)) return;
    // Let go of: held where the doer's is, and not solid, as it isn't while it rides (stand_in.cpp's free bike too).
    std::memcpy(reinterpret_cast<void*>(actor + game::kActorPlace), e.place, 3 * sizeof(float));
    *reinterpret_cast<float*>(actor + game::kActorEntity + game::kEntityAngle) = e.rot[0];
    *reinterpret_cast<float*>(actor + game::kActorEntity + game::kEntitySin) = std::sin(e.rot[0]);
    *reinterpret_cast<float*>(actor + game::kActorEntity + game::kEntityCos) = std::cos(e.rot[0]);
    std::memset(reinterpret_cast<void*>(actor + game::kActorVelocity), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void*>(actor + game::kActorCarried), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void*>(actor + game::kActorAccel), 0, 0x18);
    *reinterpret_cast<std::uint8_t*>(actor + game::kActorMotionFlags) |= 0x40;
}

// Ours leaves the game's way (trap_obj_leave's flag, faded out). `stop`: nothing ends its effects any more, and the game
// keeps an actor until they end, so they stop here; else the doer's script ended them, and it is looked at once more at
// that Limit's end.
void EndTheirProp(const char* why, bool stop) {
    TheirProp& p = g_theirProp;
    const bool here = p.actor && live::Kept(p.held, p.actor) && live::ActorValid(p.actor);
    g_propOver = p.n;
    if (here && stop) FormLookStopEffectsOf(p.actor);
    if (here && !p.leaving) {
        WorldSyncFadeOut(p.actor);
        p.leaving = true;
        if (g_propLogs++ < 60) Log("motion mirror: the other player's Limit's prop #%u leaves here too: %s", p.n, why);
    }
    if (stop || !here) p = {};
}

void PlayLimitProp(const Event& e) {
    TheirProp& p = g_theirProp;
    if (e.hitB & kPropGone) {
        if (p.n == e.source) EndTheirProp("their Limit's script let it go", false);
        return;
    }
    if (e.source == g_propOver) return;
    if (p.n != e.source) {
        if (p.n) EndTheirProp("their Limit made another", true);
        p = {};
        p.n = e.source;
        p.obj = e.sourceObj;
        p.since = GetTickCount64();
        p.epoch = live::RoomEpoch();
    }
    if (p.failed) return;
    p.want = e;
    p.dirty = true;
    p.motion = p.motion || (e.hitB & kPropMotion);
    ApplyTheirProp();
}

// That Limit's effects wait while its prop is on its way: one bound to it has no owner before that.
bool PropPending() {
    const TheirProp& p = g_theirProp;
    return p.n && !p.actor && !p.failed && GetTickCount64() - p.since < kPropWaitMs;
}

// In the spawn task, as the game's own actors: the prop made once its files are in (summon_sync.cpp's way), then kept to
// the doer's state.
void TheirPropStep() {
    TheirProp& p = g_theirProp;
    if (!p.n || p.failed || p.leaving || p.epoch != live::RoomEpoch()) return;
    if (p.actor) return ApplyTheirProp();
    const std::uintptr_t copy = PuppetCloneActor();
    if (!copy) return;
    if (g_propFiles.obj != p.obj || g_propFiles.epoch != p.epoch || !FormLookCopyFilesOurs(g_propFiles.group)) {
        char what[64];
        std::snprintf(what, sizeof(what), "the other player's Limit's prop (object %#x)", p.obj);
        const int group = FormLookAskObjectFiles(what, p.obj, &p.failed);
        if (group) g_propFiles = {p.obj, p.epoch, group};
        else if (p.failed) Log("motion mirror: %s not made: its files were declined", what);
        return;  // else the room isn't settled yet: asked again next step
    }
    if (!FormLookCopyFilesLoaded(g_propFiles.group)) return;
    float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 3; ++i) ReadAny(copy + game::kActorPlace + 4 * i, &at[i]);
    FormLookCopyFilesFill(true);  // its any-group file lookups take our entries
    p.actor = SpawnSyncMake(p.obj, at, 0.0f);
    FormLookCopyFilesFill(false);
    p.failed = !p.actor;
    if (p.failed) {
        Log("motion mirror: the other player's Limit's prop (object %#x) not made: the factory made nothing", p.obj);
        return;
    }
    p.held = live::TakeActor(p.actor);
    std::uintptr_t script = 1, row = 0;
    std::uint8_t type = 0;
    bool ours = ReadAny(p.actor + game::kActorMainScript, &script) && !script &&
                ReadAny(p.actor + game::kObjRow, &row) && row && ReadAny(row + 4, &type) && type == kPropType;
    constexpr std::uintptr_t kSetFiles[] = {0x920, 0x928, 0x930};  // its set: model, effects, motions
    for (std::uintptr_t off : kSetFiles) {
        std::uintptr_t file = 0, entry = 0;
        int group = 0;
        if (!ReadAny(p.actor + off, &file) || !file) continue;
        entry = FormLookLiveFileAt(file);
        ours = ours && entry && ReadAny(entry + 0x48, &group) && FormLookCopyFilesOurs(group);
    }
    Log("motion mirror: the other player's Limit's prop %s made here (#%u, %llu ms after its word, TODO 1.501)%s",
        Model(p.actor), p.n, static_cast<unsigned long long>(GetTickCount64() - p.since),
        ours ? "" : ": it has a script or reads a file that isn't ours: taken away again");
    if (ours) return ApplyTheirProp();
    WorldSyncFadeOut(p.actor);
    p.failed = true;
}

// The effect system is in its field mode (F292).
bool EffectsInField() {
    std::uint32_t mode = 0;
    return ReadAny(ExeBase() + game::kEffectMode, &mode) && mode == 1;
}
bool MotionsInField() { return !g_testMotionModeMiss && EffectsInField(); }

// The other player's form shot we made, while it is still that shot (the kept rules above), else 0. `killedOk`: also
// one that ran out by itself before the doer's end (the end finishes it, world_mirror.cpp EndedNotFinished).
std::uintptr_t ShotStill(const TheirShot& t, bool killedOk = false) {
    std::uintptr_t pax = 0, holder = t.fx ? FormLookCopyHolder(t.obj, &pax) : 0, part = 0;
    std::uint32_t flags = 0;
    if (!holder || holder != t.copy + 0x80 || pax != t.pax || t.room != Room() || !HolderKeeps(t.record, t.fx, holder) ||
        !ReadAny(t.fx + kFxFlags, &flags) || !ReadAny(t.fx + kFxPart, &part))
        return 0;
    if (!(flags & kFxKilled) && part == t.part) return t.fx;
    return killedOk && (flags & kFxKilled) && !(flags & 1) && !part ? t.fx : 0;
}

// Runs end call `index` (0/44, 51, 52, 85; b, c its numbers) on an effect we made, as the doer's script ran it.
bool RunEndCall(std::uintptr_t fx, std::uint32_t index, std::uint32_t b, std::uint32_t c) {
    // 0/85 doesn't test the part (exe+0x2BE8F0 -> exe+0x2C2830 writes part+0x91, F382): one that ran out by itself
    // (no part) gets 0/51, which does, and finishes it the same way.
    if (index == 85 && !FxPart(fx)) index = 51;
    auto fn = reinterpret_cast<void(__fastcall*)(std::uint64_t*)>(WorldCensusTrapReal(0, static_cast<int>(index)));
    std::uint32_t h = HandleOf(fx);
    if (!fn || !h) return false;
    std::uint64_t args[16] = {kTagAddr | h, b, c};
    g_replaying = true;
    fn(args);
    g_replaying = false;
    return true;
}

// The other player's form body's script effect (Wisdom's shot): its start made on our copy's own holder with the
// game's own call, put where the doer's was and turned the same way; or one of its end calls run on ours.
void PlayFormFx(const Event& e) {
    if (e.source == kShotStart || e.source == kShotStartBound || e.source == kShotStartWeapon) {
        bool bound = e.source != kShotStart;
        std::uintptr_t pax = 0, holder = FormLookCopyHolder(e.targetObj, &pax), copy = holder ? holder - 0x80 : 0;
        const char* why = !holder ? "the copy's effects aren't from that form body's file (yet)"
                          : !EffectsInField() ? "the effects aren't in their field mode"
                                                                               : nullptr;
        std::uintptr_t weapon = 0;  // 1/149: bound to our copy's Keyblade, read now from the live copy
        if (!why && e.source == kShotStartWeapon && (!ReadAny(copy + game::kActorWeapons, &weapon) || !weapon))
            why = "our copy has no Keyblade";
        std::uintptr_t fx = 0, record = 0, part = 0;
        float *place = nullptr, *rot = nullptr;
        if (!why) {
            using PFN_Start = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t, std::uint32_t, std::uint32_t);
            using PFN_Bound = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t, std::uint32_t, std::uint32_t,
                                                         std::uintptr_t);
            g_replaying = true;
            fx = bound ? reinterpret_cast<PFN_Bound>(ExeBase() + game::kEffectStart)(
                             copy, e.hitB, e.hitC, static_cast<std::uint32_t>(e.motion), weapon)
                       : reinterpret_cast<PFN_Start>(ExeBase() + game::kEffectStartPlain)(
                             copy, e.hitB, e.hitC, static_cast<std::uint32_t>(e.motion));
            g_replaying = false;
            part = FxPart(fx);
            if (!part || !ReadAny(holder + 0x18, &record) || !HolderKeeps(record, fx, holder))
                why = "the game made no effect";
            else if (!(place = WorldMirrorFxField(38, fx)) || !(rot = WorldMirrorFxField(41, fx)))
                why = "its place has no field";
        }
        if (why) {
            if (g_shotsSkipped++ < 5) Log("motion mirror: the other player's form shot (effect %u) not made: %s", e.hitB, why);
            return;
        }
        if (!bound) {  // a bound one is placed by the game, on our copy's body
            std::memcpy(place, e.place, sizeof(e.place));
            std::memcpy(rot, e.rot, sizeof(e.rot));
        }
        TheirShot* slot = &g_theirShots[0];
        for (TheirShot& o : g_theirShots) {
            if (o.n == e.hitA || o.fx == fx) o = {};
            if (o.at < slot->at) slot = &o;  // a free one (0), else the oldest
        }
        *slot = {e.hitA, e.targetObj, fx, record, part, copy, pax, GetTickCount64(), Room(), 0, 0, 0, e.senderMs};
        if (g_shotsMade++ < 3)
            Log("motion mirror: the other player's form shot (effect %u) made on our copy at (%.0f, %.0f, %.0f)", e.hitB,
                e.place[0], e.place[1], e.place[2]);
        return;
    }
    TheirShot* t = nullptr;
    for (TheirShot& o : g_theirShots)
        if (e.hitA && o.n == e.hitA) t = &o;
    std::uintptr_t fx = t ? ShotStill(*t, EndsScriptFx(e.source)) : 0;
    if (t && !fx && t->room == Room() && PuppetCopyPaused() == t->copy) {  // paused, not gone: run it afterwards
        if (!EndsScriptFx(t->due)) t->due = e.source, t->dueB = e.hitB, t->dueC = e.hitC;
        ++g_shotEndsHeld;
        return;
    }
    if (t && EndsScriptFx(e.source)) *t = {};
    if (fx && RunEndCall(fx, e.source, e.hitB, e.hitC))
        ++g_shotEndsRun;
    else
        ++g_shotEndsGone;
}

// The other player's Wisdom body's landed hit (its shot's), from our copy's holder of that body's file.
void PlayFormHit(const Event& e) {
    std::uintptr_t holder = FormLookCopyHolder(e.targetObj, nullptr);
    const char* why = !holder ? "the copy's effects aren't from that form body's file"
                      : !EffectsInField() ? "the effects aren't in their field mode"
                                                                           : nullptr;
    std::uintptr_t fx = 0;
    if (!why) {
        g_replaying = true;
        fx = g_realHitEffect(holder, e.hitMask, e.place, e.hitA, e.hitB, e.hitC);
        g_replaying = false;
        if (!fx) why = "the game made no effect";
    }
    if (why) {
        if (g_formHitsSkipped++ < 5) Log("motion mirror: the other player's form hit effect not made: %s", why);
        return;
    }
    if (g_formHitsPlayed++ < 3)
        Log("motion mirror: the other player's form hit effect (mask 0x%llX) made at (%.0f, %.0f, %.0f)",
            static_cast<unsigned long long>(e.hitMask), e.place[0], e.place[1], e.place[2]);
}

// A state of the other player's Limit script effect, written into ours while it is still the effect we made (TheirFx's
// kept rule: `live` = our holder of that Limit is still in place) and not older than the last place written there.
void ApplyLimitState(const ShotState& p, bool live) {
    TheirFx* t = nullptr;
    for (TheirFx& o : g_theirFx)
        if (p.e.n && o.n == p.e.n) t = &o;
    if (t && static_cast<std::int32_t>(p.senderMs - t->lastMs) < 0) {  // came after a newer one
        ++g_theirMoves.stale;
        return;
    }
    bool same = t && live && p.room == Room() && HolderKeeps(t->record, t->fx) && FxPart(t->fx) == t->part;
    float* place = same ? WorldMirrorFxField(38, t->fx) : nullptr;
    float* rot = place ? WorldMirrorFxField(41, t->fx) : nullptr;
    if (!rot) {
        ++g_theirMoves.noEffect;
        return;
    }
    std::memcpy(place, p.e.place, sizeof(p.e.place));
    std::memcpy(rot, p.e.rot, sizeof(p.e.rot));
    t->lastMs = p.senderMs;
    ++g_theirMoves.applied;
}

// Each frame: the shots' states due at the doer's time our copy is shown at (half a second at most, should the clocks
// be off), the ends that waited out a pause, then shots whose end never came (a lost or late end: killed here). A
// shot's 3 s only count while our copy is updated.
void ShotStatesAndTimeouts() {
    std::uint32_t target = AvatarLinkPlaybackSenderMs();
    std::uint64_t now = GetTickCount64();
    static std::uint64_t last = now;
    bool paused = PuppetCopyPaused() != 0;
    for (TheirShot& t : g_theirShots) {
        if (!t.fx) continue;
        if (paused) t.at += now - last;
        std::uintptr_t fx = !paused && t.due ? ShotStill(t, EndsScriptFx(t.due)) : 0;
        if (!fx) continue;
        RunEndCall(fx, t.due, t.dueB, t.dueC) ? ++g_shotEndsRun : ++g_shotEndsGone;
        if (EndsScriptFx(t.due)) t = {};
        else t.due = 0;
    }
    last = now;
    int live = -1;  // our holder of the other player's Limit, checked once a frame (it walks the file list)
    while (g_shotHead != g_shotTail) {
        const ShotState& p = g_shotStates[g_shotHead];
        if (target && static_cast<std::int32_t>(target - p.senderMs) < 0 && now - p.arrived < 500) break;
        g_shotHead = (g_shotHead + 1) % kStateRing;
        if (p.list == kListLimitFx) {
            if (live < 0) live = LimitFxLive();
            ApplyLimitState(p, live == 1);
            continue;
        }
        if (p.list == kListWeapon) {  // the other player's thrown Keyblade: ours leaves the copy's hand and goes there
            std::uintptr_t copy = PuppetCloneActor(), weapon = 0;
            if (copy && p.room == Room() && ReadAny(copy + game::kActorWeapons, &weapon) && weapon) {
                GrabSyncThrownWeapon(weapon, copy, p.e.place, p.e.rot, static_cast<std::int32_t>(p.e.n & ~kWeaponEuler) - 1,
                                     (p.e.n & kWeaponEuler) != 0);
                g_weaponAt = now;
                ++g_weaponApplied;
            }
            continue;
        }
        if (p.list == kListAllyWeapon) {
            ApplyAllyWeapon(p, now);
            continue;
        }
        TheirShot* t = nullptr;
        for (TheirShot& o : g_theirShots)
            if (p.e.n && o.n == p.e.n && o.room == p.room) t = &o;
        if (t && static_cast<std::int32_t>(p.senderMs - t->lastMs) < 0) {  // came after a newer one
            ++g_shotStatesStale;
            continue;
        }
        std::uintptr_t fx = t ? ShotStill(*t) : 0;
        float* place = fx ? WorldMirrorFxField(38, fx) : nullptr;
        float* rot = place ? WorldMirrorFxField(41, fx) : nullptr;
        if (rot) {
            std::memcpy(place, p.e.place, sizeof(p.e.place));
            std::memcpy(rot, p.e.rot, sizeof(p.e.rot));
            t->lastMs = p.senderMs;
            ++g_shotStatesApplied;
        } else {
            ++g_shotStatesNoShot;
        }
    }
    EndAllyWeapons(now);
    if (g_weaponAt && now - g_weaponAt > 200) {  // no state for 0.2 s: caught again, back in the copy's hand
        std::uintptr_t copy = PuppetCloneActor(), weapon = 0;
        if (copy && ReadAny(copy + game::kActorWeapons, &weapon) && weapon) GrabSyncThrownWeapon(weapon, copy, nullptr, nullptr);
        g_weaponAt = 0;
    }
    for (TheirShot& t : g_theirShots) {
        // Limit Form's live through a whole Limit (its ends come with the Limit's): 10 s before one counts as lost
        if (!t.fx || paused || now - t.at < (LimitBody(t.obj) ? 10000 : kShotTimeoutMs)) continue;
        std::uintptr_t fx = ShotStill(t, true);  // also one that ran out: the kill finishes it
        if (fx && RunEndCall(fx, 51, 0, 0)) ++g_shotTimeouts;  // 0/51 trap_effect_kill
        t = {};
    }
}

// Friend: the host's hit on our copy (kHitOnUs, TODO 1.304), made at our Sora from a holder of the same object here.
void PlayHitOnUs(const Event& e) {
    const bool onHost = e.source == kHitOnHost || e.source == kHitOnHostOwn;  // TODO 1.402: at our copy of the host's Sora
    auto skip = [&](const char* why) {
        if (onHost && g_hostHitSkips++ < 200 && g_hostHitLog)
            Log("motion mirror: the host's hit on its Sora #%u not made: %s", g_hostHitSkips, why);
        Skip(e, why);
    };
    if (g_host || !(onHost ? g_hostHitFx : g_onUsFx))
        return skip(onHost ? "not the friend's game, or KH2COOP_HOST_HITS_FX is off here"
                              : "not the friend's game, or KH2COOP_HITS_ON_US_FX is off here");
    std::uintptr_t sora = onHost ? (g_testHostHitMiss ? 0 : CopyHere()) : ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    if (!sora) return skip(!onHost ? "our Sora isn't there" : g_testHostHitMiss ? "TEST (KH2COOP_TEST_HOST_HIT_MISS): no copy"
                                                                            : "no copy of the host's Sora here");
    if (!onHost && ReadAt<std::int32_t>(sora + game::kActorMotion) == kBlockRecoil && ReadAt<float>(sora + game::kActorStar) > 0)
        return skip("our Sora blocked it here (TODO 1.489)");
    std::uintptr_t from = sora;
    if (e.source == kHitOnUs || e.source == kHitOnHost) from = ActorOfObj(e.sourceObj);
    std::uintptr_t pax = 0;  // the game makes none from a holder with no effects (exe+0x3D1B40)
    if (!from || !ReadAny(from + 0x80, &pax) || !pax) {
        ++g_onUsNoHolder;
        if (g_onUsNoHolder <= 10) Log("motion mirror: the host's hit on our copy: no object %u with effects here", e.sourceObj);
        return skip("no holder of its object here");
    }
    if (!EffectsInField()) return skip("the effects aren't in their field mode");
    const float* at = reinterpret_cast<const float*>(sora + 0x40) + 12;  // where that Sora is drawn
    const float place[4] = {at[0] + e.place[0], at[1] + e.place[1], at[2] + e.place[2], e.place[3]};
    // shortcut: made unturned and outside the game's ring of 8 hit effects (L2281), as the companions' replays; send the
    // hit's direction if a spark looks turned wrong.
    g_replaying = true;
    std::uintptr_t fx = g_realHitEffect(from + 0x80, e.hitMask, place, e.hitA, e.hitB, e.hitC);
    g_replaying = false;
    if (!fx) return skip("the game made no effect");
    if (onHost) {
        if (g_hostHitPlayed++ < 5 || g_hostHitLog)
            Log("motion mirror: the host's hit on its Sora #%u: its effect (mask 0x%llX) made at our copy of it from our %s",
                g_hostHitPlayed, static_cast<unsigned long long>(e.hitMask), Model(from));
        return;
    }
    if (g_onUsPlayed++ < 5 || g_hitFxTrace)
        Log("motion mirror: the host's hit on our copy: its effect (mask 0x%llX) made at our Sora from our %s",
            static_cast<unsigned long long>(e.hitMask), Model(from));
}

// Friend: the rest of a block that only the host's game saw (exe+0x3D61D0 does it with the spark, L2594): our Sora turns to
// the attack, is pushed off it, recoils and can't be hit for 80 frames. Only while it still plays the guard it blocked
// with (a strike that reached our Sora here just after it cuts nothing, TODO 1.495): nothing the player started since is cut.
void BlockRecoil(std::uintptr_t sora, const Event& e) {
    const std::uintptr_t exe = ExeBase(), motions = sora + game::kActorMotCtrl;
    const int now = ReadAt<std::int32_t>(sora + game::kActorMotion);
    // A swing that clashed recoils too in the game (F1716), but a push 0.2 s late would cut the combo: only a guard here.
    if (!(e.hitC && now == e.motion) ||
        reinterpret_cast<int(__fastcall*)(std::uintptr_t, int)>(exe + game::kFindMotion)(motions, kBlockRecoil) < 0) {
        Log("motion mirror: a block only the host's game saw: no recoil, our Sora plays %d now (it blocked with %d, %s)", now, e.motion, e.hitC ? "a guard" : "a swing");
        return;
    }
    *reinterpret_cast<std::uint32_t*>(sora + game::kActorState) |= 0x2000000;
    if (e.rot[0] * e.rot[0] + e.rot[2] * e.rot[2] > 1.0f) {
        float to[4] = {e.rot[0], 0, e.rot[2], 1}, off[4] = {-e.rot[0], 0, -e.rot[2], 1};
        reinterpret_cast<void(__fastcall*)(std::uintptr_t, float*)>(exe + game::kSetDir)(sora, to);
        reinterpret_cast<void(__fastcall*)(std::uintptr_t, float*, float)>(exe + game::kHitback)(sora, off, 200.0f);
    }
    reinterpret_cast<void(__fastcall*)(std::uintptr_t, int, float, float)>(exe + game::kSetMotion)(motions, kBlockRecoil, 0, 0);
    reinterpret_cast<void(__fastcall*)(std::uintptr_t, int, float, float, std::uintptr_t)>(exe + game::kNextMotion)(motions, 0, 0, 0, 0);
    *reinterpret_cast<float*>(sora + game::kActorStar) = 80.0f;
    if (g_clashRecoils++ < 5 || g_clashLog) Log("motion mirror: a block only the host's game saw: our Sora recoils (#%u, it played %d)", g_clashRecoils, now);
}

// The other game's clash spark (kHitClash), at the same Sora here, from the same effect set the game uses
// (game::kSystemFx, as exe+0x3D0F00 does: start, place, the ring of hit effects).
void PlayClash(const Event& e) {
    std::uintptr_t sora = 0;
    if (e.hitB == 1) ReadAny(ExeBase() + game::kListHead, &sora);
    else sora = CopyHere();
    if (!g_clashFx) return Skip(e, "KH2COOP_CLASH_FX is off here");
    const bool friends = g_host ? e.hitB == 0 : e.hitB == 1;  // on the friend's Sora
    const std::uint32_t playback = AvatarLinkPlaybackSenderMs();
    if (friends && playback && static_cast<std::int32_t>(playback - e.senderMs) > 400)  // a resend: ShownAlready may have
        return Skip(e, "a clash of the friend's Sora that came too late");               // forgotten ours, and he may guard again
    if (friends && ShownAlready(true, e.hitA)) {
        if (g_clashTwice <= 5 || g_clashLog)
            Log("motion mirror: the other game's clash spark (entry %u) not made at %s: shown already", e.hitA,
                e.hitB == 1 ? "our Sora" : "our copy of theirs");
        return;
    }
    if (!sora) return Skip(e, e.hitB == 1 ? "our Sora isn't there" : "no copy of their Sora here");
    if (friends && e.hitA != kBounceSpark) {
        g_toldAt = GetTickCount64();
        if (!g_host) BlockRecoil(sora, e);
    }
    std::uint32_t mode = 0;
    std::uintptr_t holder = ExeBase() + game::kSystemFx, pax = 0;
    if (g_testClashMiss) pax = 0;  // the forced case: as if the set weren't loaded
    else if (!ReadAny(ExeBase() + game::kEffectMode, &mode) || mode != 1 || !ReadAny(holder, &pax)) pax = 0;
    if (!pax) return Skip(e, g_testClashMiss ? "TEST (KH2COOP_TEST_CLASH_MISS): no effect set" : "no effect set here");
    using PFN_Start = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t, std::uint32_t, std::uint32_t,
                                                  std::uint32_t, std::uintptr_t);
    const std::uintptr_t fx = reinterpret_cast<PFN_Start>(ExeBase() + game::kHolderEffectStart)(holder, e.hitA, 1, 1, 10000, 0);
    if (!fx) return Skip(e, "the game made no effect");
    const float* at = reinterpret_cast<const float*>(sora + 0x40) + 12;  // where that Sora is drawn
    if (float* p = WorldMirrorFxField(38, fx))
        for (int i = 0; i < 3; ++i) p[i] = at[i] + e.place[i];
    reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(ExeBase() + kHitFxRing)(fx);
    if (friends) NoteShown(true, e.hitA);
    if (g_clashPlayed++ < 5 || g_clashLog)
        Log("motion mirror: the other game's clash spark #%u (entry %u) made at %s", g_clashPlayed, e.hitA,
            e.hitB == 1 ? "our Sora" : "our copy of theirs");
}

// Friend: the host's companion's hit effect, from our mirrored companion (or its weapon) at the host's place.
void PlayHit(const Event& e) {
    if (e.source == kHitOnUs || e.source == kHitOnUsOwn || e.source == kHitOnHost || e.source == kHitOnHostOwn)
        return PlayHitOnUs(e);
    if (e.source == kHitClash) return PlayClash(e);
    if (e.source == kHitLimit) return PlayLimitHit(e);
    if (e.source == kHitForm) return g_formShots ? PlayFormHit(e) : Skip(e, "KH2COOP_FORM_FX_SHOTS is off here");
    if (e.source == kHitWeapon) {  // the other player's thrown Keyblade's hit, from our copy's Keyblade's own effects
        std::uintptr_t copy = PuppetCloneActor(), weapon = 0;
        if (!g_formShots || !copy || !ReadAny(copy + game::kActorWeapons, &weapon) || !weapon || !EffectsInField())
            return Skip(e, "no Keyblade on our copy to make it from");
        g_replaying = true;
        g_realHitEffect(weapon + 0x80, e.hitMask, e.place, e.hitA, e.hitB, e.hitC);
        g_replaying = false;
        ++g_formHitsPlayed;
        return;
    }
    if (e.source >= kHitSora && e.source < kHitSora + 3) {  // the other Sora's own hit, from our copy or its weapon
        std::uintptr_t owner = g_soraHitFx && WorldSyncPlaysFriendHits() ? (g_host ? PuppetCloneActor() : CopyHere()) : 0;
        if (owner && e.source > kHitSora && !ReadAny(owner + game::kActorWeapons + 8 * (e.source - kHitSora - 1), &owner)) owner = 0;
        std::uintptr_t pax = 0;  // its effect set: exe+0x3F6410 reads it unchecked
        if (!owner || !ReadAny(owner + game::kHolderAt, &pax) || !pax || !EffectsInField())
            return Skip(e, "no copy or weapon of it with effects to make it from");
        g_replaying = true;
        g_realHitEffect(owner + game::kHolderAt, e.hitMask, e.place, e.hitA, e.hitB, e.hitC);
        g_replaying = false;
        ++g_soraHitsPlayed;
        return;
    }
    std::uintptr_t companion = Resolve(kRoleCompanion, 0, e.targetObj), owner = companion;
    if (!companion) return Skip(e, "no mirrored companion");
    if (e.source) owner = ReadAt<std::uintptr_t>(companion + game::kActorWeapons + 8 * (e.source - 1));
    if (!owner) return Skip(e, "our companion has no such weapon");
    if (ReadAt<std::uint32_t>(ExeBase() + game::kEffectMode) != 1) return Skip(e, "the effects aren't in their field mode");
    std::uintptr_t fx = 0;
    g_replaying = true;
    __try {
        fx = g_realHitEffect(owner + game::kHolderAt, e.hitMask, e.place, e.hitA, e.hitB, e.hitC);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_replaying = false;
    if (!fx) return Skip(e, "the game made no effect");
    if (g_hitsPlayed++ < 5)
        Log("motion mirror: the host's %s's hit effect (mask 0x%llX) played on ours at (%.0f, %.0f, %.0f)", Model(owner),
            static_cast<unsigned long long>(e.hitMask), e.place[0], e.place[1], e.place[2]);
}

TheirFile* TheirFileOf(std::uint32_t fileHash, std::uint32_t namesHash) {
    for (TheirFile& t : g_theirFiles)
        if (t.used && t.fileHash == fileHash && t.namesHash == namesHash) return &t;
    return nullptr;
}

// Receiver: the doer's file name. Only a path of the shape limit/<language>/<name>.bar is kept: it goes to the game's
// loader, and it is the other PC's word.
void PlayFileName(const Event& e) {
    char path[sizeof(TheirFile::path)] = {};
    std::memcpy(path, reinterpret_cast<const char*>(&e) + kNameAt, kNameBytes);
    path[kNameBytes < sizeof(path) ? kNameBytes : sizeof(path) - 1] = 0;
    std::size_t len = std::strlen(path);
    int slashes = 0;
    bool ok = len > 12 && !std::strncmp(path, "limit/", 6) && !std::strcmp(path + len - 4, ".bar");
    for (std::size_t i = 0; ok && i < len; ++i) {
        char c = path[i];
        slashes += c == '/';
        ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '/' || (c == '.' && i == len - 4);
    }
    if (!ok || slashes != 2) {
        static int logs = 0;
        if (logs++ < 5) Log("motion mirror: the other player's Limit file name isn't one we'd load: not kept");
        return;
    }
    TheirFile* t = TheirFileOf(e.fileHash, e.namesHash);
    if (!t) {
        t = &g_theirFiles[g_theirFileNext++ % 4];
        *t = {};
        t->used = true;
        t->fileHash = e.fileHash;
        t->namesHash = e.namesHash;
    }
    std::memcpy(t->path, path, sizeof(t->path));
}

// The path in our own game's language folder (a Limit BAR holds the same in each, F527).
void OwnPath(const char* theirs, char* out, std::size_t size) {
    strncpy_s(out, size, theirs, _TRUNCATE);
    const char* rest = std::strchr(theirs + 6, '/');
    std::uintptr_t p = 0;
    char lang[4] = {};
    if (!rest || !ReadAny(ExeBase() + game::kLanguage, &p)) return;
    std::uint32_t word = 0;
    // The lead says 'at *(exe+0x8EC5D0)': a pointer to the name, or the name itself.
    if (!(p > 0x10000 && ReadAny(p, &word)) && !ReadAny(ExeBase() + game::kLanguage, &word)) return;
    std::memcpy(lang, &word, 3);
    std::size_t n = std::strlen(lang);
    for (std::size_t i = 0; i < n; ++i)
        if (lang[i] < 'a' || lang[i] > 'z') return;
    if (n < 2) return;
    _snprintf_s(out, size, _TRUNCATE, "limit/%s%s", lang, rest);
}

// Receiver: true while one of the other player's Limit files is on its way into our game.
bool FilePending() {
    std::uint64_t now = GetTickCount64();
    for (const TheirFile& t : g_theirFiles)
        if (t.used && (t.state == kFileWanted || t.state == kFileAsked) && t.room == Room() && now - t.since < kFileWaitMs)
            return true;
    return false;
}

std::uintptr_t FindBar(std::uint32_t count, std::uint32_t fileHash, std::uint32_t namesHash, std::uint32_t theirs);

// Receiver, before a due event is played: true = it waits. A Limit motion from a file our game doesn't hold, whose
// name we know, makes the file wanted (asked at the next spawn step); while one is on its way every event waits, so
// the Limit's hits and script effects keep their order behind its first motion.
bool HoldForFile(const Event& e) {
    if (!g_fileOnDemand || e.kind == kKindFileName || e.room != Room()) return false;
    if (e.kind == kKindFile) {
        TheirFile* t = TheirFileOf(e.fileHash, e.namesHash);
        if (t && t->room != Room() && t->state != kFileKnown) {  // another room's: ours went with it
            t->state = kFileKnown;
            t->group = 0;
        }
        if (t && t->state == kFileKnown) {
            std::uintptr_t bar = ExeBase() + e.file;
            BarPrint p;
            bool same = FormLookLiveFileAt(bar) && BarCount(bar) == e.fileCount && PrintBar(bar, e.fileCount, p) &&
                        p.names == e.namesHash;
            if (!same && !FindBar(e.fileCount, e.fileHash, e.namesHash, e.file)) {
                t->state = kFileWanted;
                t->room = Room();
                t->since = GetTickCount64();
                Log("motion mirror: the other player's Limit file %s isn't loaded in our game: asking for it ourselves; "
                    "its events wait (%llu ms at most)", t->path, static_cast<unsigned long long>(kFileWaitMs));
            }
        }
    }
    return FilePending();
}

// ---- A Limit's pull (TODO 1.567, F1826) ----
// Ten Limits' scripts make an attack that hurts nobody and draws the enemies near it to its place (L2657). The friend's runs in
// its game alone, where the enemies are copies of ours and don't answer it: so our game makes the same attack, by the copy, at
// the same place, for as long. The copy's own pulls are let through on our enemies (CopyPull, TODO 1.363).
constexpr std::uintptr_t kPullOwner = 0x10, kPullPlace = 0xE4, kPullRadius = 0x104;  // F1830: f32[4]; f32[2]. A script's attack only (kPullScript)
constexpr std::uint32_t kPullPlaced = 1, kPullScript = 0x100, kPullOver = 0x800;  // attack +8
constexpr std::uintptr_t kPullSetPlace = 0x437A80;  // (attack, const f32[4]): what trap_attack_set_pos runs
constexpr float kPullMoved = 30.0f;       // a pull that follows somebody: sent again past this
constexpr std::uint64_t kPullMostMs = 10000;  // ours goes by itself then: its end was lost with the link

struct OurPull {
    std::uintptr_t attack;
    std::uint32_t n;
    std::uint16_t id;
    float place[4];
    bool seen;
};
struct TheirPull {
    std::uint32_t n, handle, owner;  // owner: the attack's own field, kept as it was made (the copy may go before the pull)
    std::uint16_t id;
    std::uint64_t at;
};
OurPull g_ourPulls[16] = {};
TheirPull g_theirPulls[16] = {};
std::uint32_t g_pullCount = 0, g_pullsMade = 0;

// The id of a live pull's record, else 0.
std::uint16_t PullId(std::uintptr_t attack) {
    std::uintptr_t data = 0;
    std::uint32_t flags = 0;
    std::uint8_t reaction = 0;
    std::uint16_t id = 0;
    return attack && ReadAny(attack + 8, &flags) && !(flags & kPullOver) && ReadAny(attack + game::kAttackData, &data) && data &&
                   ReadAny(data + game::kAttackReaction, &reaction) && reaction == game::kReactionPull && ReadAny(data + 2, &id)
               ? id : 0;
}

bool ReadFloats(std::uintptr_t at, float* out, int n) {
    for (int i = 0; i < n; ++i)
        if (!ReadAny(at + 4 * i, out + i)) return false;
    return true;
}

void SendPull(const OurPull& p, bool over, const float* radii) {
    Event e{};
    e.kind = kKindPull;
    e.source = p.id;
    e.hitA = p.n, e.hitB = over;
    std::memcpy(e.place, p.place, sizeof(e.place));
    if (radii) std::memcpy(e.rot, radii, 2 * sizeof(float));
    Queue(e, 0, kRoleNone);
}

// Friend, each frame: the pulls our own Limit's script has in the game's list of attacks now.
void SendPulls() {
    for (OurPull& p : g_ourPulls) p.seen = false;
    if (PuppetOurLimitRunning()) {
        std::uintptr_t a = ReadExe<std::uintptr_t>(game::kAttackList);
        for (int left = 512; a && left; --left) {
            std::uint32_t flags = 0, next = 0;
            float place[4], radii[2];
            const std::uint16_t id = PullId(a);
            if (id && ReadAny(a + 8, &flags) && (flags & kPullScript) && (flags & kPullPlaced) && ReadFloats(a + kPullPlace, place, 4) &&
                ReadFloats(a + kPullRadius, radii, 2) && Sane(place)) {
                OurPull* p = nullptr;
                for (OurPull& o : g_ourPulls)
                    if (o.attack == a && o.id == id) p = &o;
                for (OurPull& o : g_ourPulls)
                    if (!p && !o.attack) p = &o;
                if (p) {
                    const bool first = !p->attack;
                    const float d[3] = {place[0] - p->place[0], place[1] - p->place[1], place[2] - p->place[2]};
                    if (first) p->attack = a, p->id = id, p->n = ++g_pullCount;
                    if (first || d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > kPullMoved * kPullMoved) {
                        std::memcpy(p->place, place, sizeof(p->place));
                        SendPull(*p, false, radii);
                        if (first && p->n <= 40)
                            Log("motion mirror: our Limit's pull (attack %u) at (%.0f, %.0f, %.0f), radius %.0f: sent (TODO 1.567)", id,
                                place[0], place[1], place[2], radii[0]);
                    }
                    p->seen = true;
                }
            }
            if (!ReadAny(a + game::kAttackNext, &next)) break;
            a = DecodeHandle(next);
        }
    }
    for (OurPull& p : g_ourPulls)
        if (p.attack && !p.seen) {
            SendPull(p, true, nullptr);
            p = {};
        }
}

// Ours for the friend's: still the attack we made (in the game's list, the same id and owner), or 0.
std::uintptr_t TheirPullAttack(const TheirPull& p) {
    const std::uintptr_t attack = p.handle ? DecodeHandle(p.handle) : 0;
    std::uint32_t owner = 0;
    std::uintptr_t a = attack ? ReadExe<std::uintptr_t>(game::kAttackList) : 0;
    for (int left = 512; a && a != attack && left; --left) {
        std::uint32_t next = 0;
        a = ReadAny(a + game::kAttackNext, &next) ? DecodeHandle(next) : 0;
    }
    return a && PullId(a) == p.id && ReadAny(a + kPullOwner, &owner) && owner == p.owner ? a : 0;
}

void EndTheirPull(TheirPull& p) {
    const auto release = reinterpret_cast<void(__fastcall*)(std::uint64_t*)>(WorldCensusTrapReal(2, 13));  // trap_attack_free
    if (TheirPullAttack(p) && release) {
        std::uint64_t a[16] = {kTagAddr | p.handle};
        g_replaying = true;
        release(a);
        g_replaying = false;
    }
    p = {};
}

// Host: the friend's pull starts, moves or ends.
void PlayPull(const Event& e) {
    if (!g_host || !e.hitA) return;
    TheirPull* p = nullptr;
    for (TheirPull& o : g_theirPulls)
        if (o.n == e.hitA) p = &o;
    if (e.hitB) {
        if (p) EndTheirPull(*p);
        return;
    }
    if (!Sane(e.place) || !(e.rot[0] >= 0.0f && e.rot[0] <= 10000.0f && e.rot[1] >= 0.0f && e.rot[1] <= 10000.0f))
        return Skip(e, "its place or size isn't one we'd write");
    float place[4];
    std::memcpy(place, e.place, sizeof(place));
    const auto setPlace = reinterpret_cast<void(__fastcall*)(std::uintptr_t, const float*)>(ExeBase() + kPullSetPlace);
    if (p) {
        if (const std::uintptr_t a = TheirPullAttack(*p)) setPlace(a, place);
        return;
    }
    const std::uintptr_t copy = PuppetCopyDrawn();  // also while a clash or a pause holds its update: a start comes only once
    const auto make = reinterpret_cast<void(__fastcall*)(std::uint64_t*)>(WorldCensusTrapReal(2, 10));  // trap_attack_new
    for (TheirPull& o : g_theirPulls)
        if (!p && !o.n) p = &o;
    if (!copy || !make || !p) return Skip(e, !copy ? "no copy of the friend's Sora here" : "no room for it");
    std::uint64_t a[16] = {kTagAddr | HandleOf(copy), e.source, 0xFFFFFFFFull, 0};
    g_replaying = true;
    make(a);
    g_replaying = false;
    *p = {e.hitA, static_cast<std::uint32_t>(a[0]), 0, static_cast<std::uint16_t>(e.source), GetTickCount64()};
    if (const std::uintptr_t made = DecodeHandle(p->handle)) ReadAny(made + kPullOwner, &p->owner);
    const std::uintptr_t attack = TheirPullAttack(*p);
    if (!attack) {  // no memory, or not a pull: nothing of ours stays
        *p = {};
        return Skip(e, "our game didn't make it");
    }
    std::memcpy(reinterpret_cast<void*>(attack + kPullRadius), e.rot, 2 * sizeof(float));
    setPlace(attack, place);
    if (g_pullsMade++ < 40)
        Log("motion mirror: the friend's Limit's pull (attack %u) made here at (%.0f, %.0f, %.0f), radius %.0f (TODO 1.567)", p->id,
            place[0], place[1], place[2], e.rot[0]);
}

void PullsFrame() {
    if (!g_host) return SendPulls();
    for (TheirPull& p : g_theirPulls)
        if (p.n && (GetTickCount64() - p.at > kPullMostMs || !TheirPullAttack(p))) EndTheirPull(p);
}

void Play(const Event& e) {
    if (e.kind == kKindFileName) return PlayFileName(e);  // before the room test: the name holds in any room
    if (e.room != Room()) return Skip(e, "another room");
    if (e.kind == kKindPull) return PlayPull(e);
    if (e.kind == kKindSpell) return PlaySpell(e);
    if (e.kind == kKindHit) return PlayHit(e);
    if (e.kind == kKindLimitFx) {
        bool end = !StartsScriptFx(e.source);
        for (const TheirFx& t : g_theirFx)
            if (end && e.hitA && t.n == e.hitA) TraceTheirFx(t, e.source);
        return PlayLimitFx(e);
    }
    if (e.kind == kKindLimitProp) return PlayLimitProp(e);
    if (e.kind == kKindFormFx) return g_formShots ? PlayFormFx(e) : Skip(e, "KH2COOP_FORM_FX_SHOTS is off here");
    if (e.kind == kKindAgain) {
        PuppetMotionTwice(e.motion);
        return;
    }
    std::uintptr_t target = Resolve(e.targetRole, 0, e.targetObj);
    std::uintptr_t exe = ExeBase(), bar = 0, source = 0;
    void* slot = g_noEffects;
    bool paired = false;
    if (e.kind == kKindFile) {
        bar = exe + e.file;
        BarPrint p;
        // A file the game moved or let go of leaves its bytes behind, but the motion objects its handles name are
        // destroyed: only a file the game lists as loaded and in place counts (TODO 1.119).
        bool same = FormLookLiveFileAt(bar) && BarCount(bar) == e.fileCount && PrintBar(bar, e.fileCount, p) &&
                    p.names == e.namesHash;
        if (!same) bar = FindBar(e.fileCount, e.fileHash, e.namesHash, e.file);
        if (!bar) return Skip(e, "no loaded file with the same contents in our game");
        // Before the target check (TODO 1.190): a Limit begun just after our own, with our partner still busy in it,
        // has no actor here for its first motions, and its first script effects came with no holder to be made from.
        std::uintptr_t fx = g_limitFxHits || g_limitFxTriggers || g_limitFxScript ? LimitFxFor(e, bar) : 0;
        if (fx && g_limitFxTriggers) slot = reinterpret_cast<void*>(fx);
    }
    if (!target)
        return Skip(e, e.targetRole == kRoleSora ? "no copy of their Sora with Sora's motions"
                       : g_host ? "none of our companions plays the friend's Limit partner now" : "no mirrored companion");
    if (e.kind != kKindFile) {
        source = CaptureSource(e, paired);
        if (!source) return Skip(e, "we don't have its source actor");
        if (BarCount(ReadPtr(source + game::kActorMotCtrl)) != e.fileCount) return Skip(e, "our source actor's motion file differs");
        const int motion = TestMotion(e.motion);
        if (!PuppetCanCapture(source, motion)) {  // the capture would play a null entry and fault (F690, L2289)
            static std::uint32_t refused = 0;
            if (refused++ < 20)
                Log("motion mirror: the %s's captured motion %d not played: our %s has no entry for it (%u so far)",
                    g_host ? "friend" : "host", motion, Model(source), refused);
            ++g_skipped;
            return;
        }
    }
    if (!MotionsInField()) {  // TODO 1.403: held up to kLateMs (MotionMirrorFrame), the field's effects never came back
        if (g_motionModeSkipped++ < 20)
            Log("motion mirror: the %s's %s %d not played: our effects aren't the field's (another scene's, e.g. the save "
                "menu), so its triggers would fault (TODO 1.403; %u so far)%s", g_host ? "friend" : "host",
                e.kind == kKindFile ? "Limit motion" : "captured motion", e.motion, g_motionModeSkipped,
                g_testMotionModeMiss ? " [TEST: KH2COOP_TEST_MOTION_MODE_MISS]" : "");
        ++g_skipped;
        return;
    }
    if (!Call(e, target, bar, source, slot)) return Skip(e, "exception in the game's call");
    std::uintptr_t bank = ReadPtr(target + game::kActorMotionBank);
    std::int32_t now = 0;
    if (!ReadAny(target + game::kActorMotion, &now) || now != e.motion || !bank) return Skip(e, "the game didn't take it");
    ++g_played;
    if (paired) ++g_sourcePaired;
    bool ride = source && WorldSyncCarrier(source);
    Keep(target, bank, e.motion, false, e.kind == kKindFile, ride ? source : 0);
    if (ride)
        Log("motion mirror: the %s rides their %s (motion %d)", g_host ? "friend" : "host",
            Model(source), e.motion);
    if (g_playLogs++ < 40)
        Log("motion mirror: played the %s's %s motion %d (file exe+0x%X, ours exe+0x%X) on our %s%s%s%s",
            g_host ? "friend" : "host", e.kind == kKindFile ? "Limit" : "captured", e.motion, e.file,
            bar ? ExeOffset(bar) : e.file, Whose(e.targetRole),
            source ? " from our " : "", source ? Model(source) : "", paired ? " (paired with the host's)" : "");
}

// TODO 1.494: the game keeps one record of 'a barrier is up' for every Sora, team block 0x10002 (+4 its effect), so one
// Sora's Reflect protected both anywhere and ended the other's (F1717, F1718). The copy's Reflect gets a block of its own,
// and the protection checks ask whose barrier it is. Nothing is kept: the blocks are looked up at each question.
constexpr std::int32_t kBarrierTeam = 0x10002, kCopyBarrierTeam = 0x40010002;  // the second: no script's id
constexpr std::uint32_t kBarrierAttack = 573, kAttackId = 0x18;                // +0x18: what 2/25 answers (L349)
constexpr std::uint8_t kPlayerProtectedBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xDA, 0xB9, 0x02, 0x00, 0x01, 0x00};
constexpr std::uint8_t kPartyProtectedBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xBA, 0x0C, 0x00, 0x00, 0x00};
using PFN_PlayerProtected = bool(__fastcall*)(std::uintptr_t cls, std::uintptr_t actor);
using PFN_Protected = bool(__fastcall*)(std::uintptr_t actor);
PFN_PlayerProtected g_realPlayerProtected = nullptr;
PFN_Protected g_realPartyProtected = nullptr;
bool g_barriersApart = false;                 // both hooks are on
std::uint32_t g_barrierShared = 0xFFFFFFFFu;  // the room load in which the copy's had to stay in the game's own block
std::uint32_t g_barrierOwn = 0, g_barrierInside = 0, g_barrierOutside = 0;

bool BarrierUp(bool ofCopy) {
    std::uint32_t effect = 0;
    const std::uintptr_t block = TeamBlock(ofCopy ? kCopyBarrierTeam : kBarrierTeam);
    return block && ReadAny(block + 4, &effect) && DecodeHandle(effect);  // as the game asks
}

// What every Sora's class asks (its vtable +0xB8, exe+0x404E60, goes to exe+0x3A8EC0): safe behind its own barrier or standing
// inside the other Sora's, else only by its own states. Another actor that asks here: safe while either is up, the game's rule.
bool __fastcall HookPartyProtected(std::uintptr_t actor) {
    const std::uintptr_t copy = PuppetCloneActor();
    std::uintptr_t sora = 0;
    ReadAny(ExeBase() + game::kListHead, &sora);
    if (!g_barriersApart || !copy || !sora || (actor != sora && actor != copy) || g_barrierShared == live::RoomEpoch())
        return g_realPartyProtected(actor) || (copy && BarrierUp(true));
    const bool ofCopy = actor == copy;
    if (BarrierUp(ofCopy)) return true;
    if (BarrierUp(!ofCopy)) {
        const float gap = TraceGap(actor, reinterpret_cast<const float*>((ofCopy ? sora : copy) + 0x40) + 12);
        const bool inside = gap <= g_reflect[!ofCopy].radius;
        std::uint32_t& count = inside ? g_barrierInside : g_barrierOutside;
        if (count++ % 20 == 0 && count < 2000)
            Log("motion mirror: %s stands %.0f from the other Sora's Reflect (radius %.0f): %s (asked %u times, TODO 1.494)",
                ofCopy ? "the copy" : "our Sora", gap, g_reflect[!ofCopy].radius, inside ? "inside, safe" : "not protected by it", count);
        if (inside) return true;
    }
    return reinterpret_cast<PFN_Protected>(ExeBase() + game::kActorProtected)(actor);
}

// The same check again for three other classes, and what our own code asks.
bool __fastcall HookPlayerProtected(std::uintptr_t, std::uintptr_t actor) { return HookPartyProtected(actor); }
}  // namespace

void MotionMirrorTraceHit(std::uintptr_t victim, std::uintptr_t hit, bool applied) { TraceHitRecord(victim, hit, applied); }

void MotionMirrorInit(bool host) {
    g_host = host;
    if (EnvInt("KH2COOP_MIRROR_MOTIONS", 1) != 1) {
        Log("motion mirror: off (MIRROR_MOTIONS=0): the other player's copy stands idle during Limits and reaction commands");
        return;
    }
    bool a = HookFunction(kFileMotion, kFileMotionBytes, sizeof(kFileMotionBytes), reinterpret_cast<void*>(HookFileMotion),
                          reinterpret_cast<void**>(&g_realFileMotion), "Limit motion");
    bool b = HookFunction(game::kCapture, kCaptureBytes, sizeof(kCaptureBytes), reinterpret_cast<void*>(HookCapture),
                          reinterpret_cast<void**>(&g_realCapture), "motion capture");
    bool c = HookFunction(kMotionAttack, kMotionAttackBytes, sizeof(kMotionAttackBytes),
                          reinterpret_cast<void*>(HookMotionAttack), reinterpret_cast<void**>(&g_realMotionAttack),
                          "motion attack");
    bool d = HookFunction(kCast, kCastBytes, sizeof(kCastBytes), reinterpret_cast<void*>(HookCast),
                          reinterpret_cast<void**>(&g_realCast), "spell cast");
    bool f = HookFunction(kAttackNew, kAttackNewBytes, sizeof(kAttackNewBytes), reinterpret_cast<void*>(HookAttackNew),
                          reinterpret_cast<void**>(&g_realAttackNew), "attack made (the copy's spells')");
    bool g = HookFunction(kCanHit, kCanHitBytes, sizeof(kCanHitBytes), reinterpret_cast<void*>(HookCanHit),
                          reinterpret_cast<void**>(&g_realCanHit), "attack can hit (not the copy's spells')");
    g_on = a && b && c && d && f && g;
    g_barriersApart = g_on &&
        HookFunction(game::kPlayerProtected, kPlayerProtectedBytes, sizeof(kPlayerProtectedBytes),
                     reinterpret_cast<void*>(HookPlayerProtected), reinterpret_cast<void**>(&g_realPlayerProtected),
                     "an actor is protected (three other classes)") &&
        HookFunction(game::kPartyProtected, kPartyProtectedBytes, sizeof(kPartyProtectedBytes),
                     reinterpret_cast<void*>(HookPartyProtected), reinterpret_cast<void**>(&g_realPartyProtected),
                     "a player is protected (one Reflect barrier per Sora, TODO 1.494)");
    g_fileOnDemand = EnvInt("KH2COOP_LIMIT_FILE_ON_DEMAND", 1) == 1;
    g_hitsOn = g_on && HookFunction(kHitEffect, kHitEffectBytes, sizeof(kHitEffectBytes),
                                    reinterpret_cast<void*>(HookHitEffect), reinterpret_cast<void**>(&g_realHitEffect),
                                    "hit effect (the companions' hits: the host's)");
    Log("motion mirror: %s", g_on ? "on: Limit and reaction-command motions and spells show on the other player's copy"
                                  : "OFF: a hook failed");
    if (g_on && !HookFunction(kLimitPreload, kLimitPreloadBytes, sizeof(kLimitPreloadBytes),
                              reinterpret_cast<void*>(HookLimitPreload), reinterpret_cast<void**>(&g_realLimitPreload),
                              "Limit preload (waits while a replayed Limit motion may use its file)"))
        Log("motion mirror: our Limit preload isn't held: a Limit file it moves is skipped, not played (TODO 1.119)");
    else if (g_on && !HookFunction(kLimitUsable, kLimitUsableBytes, sizeof(kLimitUsableBytes),
                                   reinterpret_cast<void*>(HookLimitUsable),
                                   reinterpret_cast<void**>(&g_realLimitUsable),
                                   "Limit usable (our preload also loads the Limits only the other player has equipped)"))
        Log("motion mirror: our Limit preload loads only the Limits equipped here: another of the other player's isn't "
            "played (TODO 1.65)");
    if (g_on)
        HookFunction(game::kHolderEffectStart, kHolderStartBytes, sizeof(kHolderStartBytes),
                     reinterpret_cast<void*>(HookHolderStart), reinterpret_cast<void**>(&g_realHolderStart),
                     "effect start (none of the other player's camera effects, TODO 1.499)");
    // Our holder needs copy_blade.cpp's file hooks to end before its file is freed or moved (MotionMirrorFileChange).
    bool fileHooks = EnvInt("KH2COOP_COPY_BLADE", 1) == 1;
    g_limitFxHits = g_hitsOn && fileHooks && EnvInt("KH2COOP_LIMIT_FX_HITS", 1) == 1;
    g_limitFxTriggers = g_on && fileHooks && EnvInt("KH2COOP_LIMIT_FX_TRIGGERS", 0) == 1;
    g_limitFxScript = g_on && fileHooks && EnvInt("KH2COOP_LIMIT_FX_SCRIPT", 0) == 1;
    g_limitFxMoves = g_limitFxScript && EnvInt("KH2COOP_LIMIT_FX_MOVES", 0) == 1;
    g_movesTrace = g_limitFxMoves && EnvInt("KH2COOP_DEBUG", 0) == 1;
    Log("motion mirror: the other player's Limit effects: hits %s, motion triggers %s, script effects %s%s%s",
        g_limitFxHits ? "on" : "off", g_limitFxTriggers ? "on" : "off", g_limitFxScript ? "on" : "off",
        g_limitFxMoves ? " (and their moves: KH2COOP_LIMIT_FX_MOVES)" : "",
        fileHooks ? "" : " (COPY_BLADE=0: no file hooks to end them before a move)");
    g_formShots = g_hitsOn && EnvInt("KH2COOP_FORM_FX_SHOTS", 0) == 1;
    g_soraHitFx = g_hitsOn && EnvInt("KH2COOP_SORA_HIT_FX", 1) == 1;
    g_onUsFx = g_hitsOn && EnvInt("KH2COOP_HITS_ON_US_FX", 1) == 1 &&
               HookFunction(kHitEffects, kHitEffectsBytes, sizeof(kHitEffectsBytes),
                            reinterpret_cast<void*>(HookHitEffects), reinterpret_cast<void**>(&g_realHitEffects),
                            "a landed hit's effects (TODO 1.304: the enemies' hits on the friend's Sora)");
    g_hitFxTrace = g_hitsOn && EnvInt("KH2COOP_HIT_FX_TRACE", 0) == 1;
    g_hostHitFx = g_onUsFx && EnvInt("KH2COOP_HOST_HITS_FX", 1) == 1;
    g_hostHitLog = EnvInt("KH2COOP_HOST_HIT_LOG", 0) == 1;
    g_testHostHitMiss = EnvInt("KH2COOP_TEST_HOST_HIT_MISS", 0);
    g_testMotionModeMiss = EnvInt("KH2COOP_TEST_MOTION_MODE_MISS", 0);
    if (g_testMotionModeMiss) Log("motion mirror: TEST (KH2COOP_TEST_MOTION_MODE_MISS): every replayed motion finds the effects out of the field's mode");
    Log("motion mirror: hit effects on the host's Sora (TODO 1.402): %s%s", g_hostHitFx
        ? "the host's game sends each, the friend's makes it at its copy and drops its own" : "each game's own (off)",
        g_testHostHitMiss ? "; TEST (KH2COOP_TEST_HOST_HIT_MISS): the friend finds no copy" : "");
    g_clashFx = g_hitsOn && EnvInt("KH2COOP_CLASH_FX", 1) == 1;
    g_clashLog = EnvInt("KH2COOP_CLASH_LOG", 0) == 1;
    g_testPullRemovesCopy = EnvInt("KH2COOP_TEST_PULL_REMOVES_COPY", 0) == 1;
    g_testNoBlocks = EnvInt("KH2COOP_TEST_NO_BLOCKS", 0) == 1;
    if (g_testPullRemovesCopy) Log("motion mirror: TEST (KH2COOP_TEST_PULL_REMOVES_COPY): the copy is removed as its first pull lands");
    g_testClashMiss = EnvInt("KH2COOP_TEST_CLASH_MISS", 0);
    if ((g_clashFx || g_clashLog) &&
        !HookFunction(kClashSpark, kClashSparkBytes, sizeof(kClashSparkBytes), reinterpret_cast<void*>(HookClashSpark),
                      reinterpret_cast<void**>(&g_realClashSpark), "clash spark (TODO 1.388, 1.489: sent)"))
        g_clashFx = g_clashLog = false;
    Log("motion mirror: clash sparks (TODO 1.388): %s%s%s", g_clashFx ? "the host's sent; the friend's Sora's from both games, each clash once" : "each game's own",
        g_clashLog ? "; logged (KH2COOP_CLASH_LOG)" : "", g_testClashMiss ? "; TEST: the friend finds no effect set" : "");
    g_stepTrace = HookFunction(kStepSound, kStepSoundBytes, sizeof(kStepSoundBytes), reinterpret_cast<void*>(HookStepSound),
                               reinterpret_cast<void**>(&g_realStepSound), "step sound (the copy's stop scuff, TODO 1.424)") &&
                  EnvInt("KH2COOP_STEP_TRACE", 0) == 1 &&
                  HookFunction(kPlaySound, kPlaySoundBytes, sizeof(kPlaySoundBytes), reinterpret_cast<void*>(HookPlaySound),
                               reinterpret_cast<void**>(&g_realPlaySound), "sound at a place (research)");
    if (g_hitFxTrace || g_stepTrace)
        Log("motion mirror: research traces: hit effects %s, step sounds %s", g_hitFxTrace ? "on" : "off",
            g_stepTrace ? "on" : "off");
    Log("motion mirror: a form body's script effects (Wisdom's shots) and its hits on the other player's copy: %s",
        g_formShots ? "on (KH2COOP_FORM_FX_SHOTS; made only while the copy's effects come from its form file)" : "off");
}

// Reflect's script on the copy asks for the barrier's block (2/21, before the call): its own. And the size of each Sora's
// barrier as its script sets it (2/11: attack, radius).
void MotionMirrorBarrierCall(int index, std::uint64_t* args) {
    if (!g_on || !g_barriersApart) return;
    const std::uint32_t arg = static_cast<std::uint32_t>(args[0]);
    if (index == 21 && arg != kBarrierTeam) return;
    const std::uintptr_t by = ScriptActor(), copy = PuppetCloneActor();
    if (!by || (by != copy && by != ReadExe<std::uintptr_t>(game::kListHead))) return;
    if (index == 11) {
        std::uint32_t id = 0;
        const std::uintptr_t attack = DecodeHandle(arg);
        if (attack && ReadAny(attack + kAttackId, &id) && id == kBarrierAttack)
            std::memcpy(&g_reflect[by == copy].radius, &args[1], sizeof(float));
        return;
    }
    if (by != copy) return;
    // The table takes 8 and the game never checks: one is left free for the room. shortcut: a room whose own scripts need
    // all 8 would overflow it once the copy has cast; none is known (4 at most in the kept logs).
    if (!TeamBlock(kCopyBarrierTeam) && ReadExe<std::int32_t>(game::kTeamCount) > 6) {
        if (g_barrierShared != live::RoomEpoch()) Log("motion mirror: no free team block: this room's Reflects share one barrier (TODO 1.494)");
        g_barrierShared = live::RoomEpoch();
        return;
    }
    args[0] = (args[0] & 0xFFFFFFFF00000000ull) | kCopyBarrierTeam;
    if (g_barrierOwn++ < 20) Log("motion mirror: the copy's Reflect keeps its own barrier (TODO 1.494)");
}

// After the game's own 2/66 trap_attack_get_reflect_count(attack): only Reflect's script asks, each frame its barrier is
// up (L2502). The host tells the friend each time a count rises; the friend's script gets the larger of the two games'
// counts (melee is blocked in both), so it sparkles, bursts and sizes the burst as it does alone.
// Cure's script makes its burst (entry 2), then asks for party members 0 to 2 and lights each: entry 3 on the one who casts, 4 on
// the others. With both companions here the copy isn't one of them, so the friend who cast had no glow (issue 11). Asked as the
// script is about to ask: with a slot empty the copy is in it and gets its own.
void MotionMirrorAfterPaxStart(std::uintptr_t by, const std::uint64_t* args) {
    using PFN_Trap = void(__fastcall*)(std::uint64_t*);
    const std::uintptr_t copy = PuppetCloneActor();
    if (static_cast<std::uint32_t>(args[1]) != 2 || !copy || by != copy || g_castActor != copy ||
        (g_castSpell != 0x34 && g_castSpell != 0x7D && g_castSpell != 0x7E))  // Cure, Cura, Curaga (00battle.bin, magc)
        return;
    const auto party = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 93));   // trap_sysobj_party
    const auto start = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 139));  // trap_pax_start_bind
    if (!party || !start) return;
    for (std::uint64_t i = 0; i < 3; ++i) {
        std::uint64_t ask[16] = {i};
        party(ask);
        if (DecodeHandle(static_cast<std::uint32_t>(ask[0])) == copy) return;
    }
    std::uint64_t glow[16] = {args[0], 3, kTagAddr | HandleOf(copy), 1, 0};
    start(glow);
    if (static int logs = 0; logs++ < 20) Log("motion mirror: the other player's Cure: its own glow made on the copy (TODO 1.518)");
}

void MotionMirrorReflectCount(std::uint32_t attack, std::uint64_t* args) {
    if (!g_on) return;
    const std::uintptr_t by = ScriptActor(), copy = PuppetCloneActor();
    std::uintptr_t sora = 0;
    ReadAny(ExeBase() + game::kListHead, &sora);
    if (!by || (by != sora && by != copy)) return;
    const bool ofCopy = by == copy;
    Reflect& r = g_reflect[ofCopy];
    const std::uint32_t count = static_cast<std::uint32_t>(args[0]);
    // A new cast's barrier is another attack (HookAttackNew forgets one whose memory is used again). Never by a count of 0:
    // a barrier still up at the next cast reads 0 here too, and lost the host's count for its burst.
    if (r.cast != r.tied && attack != r.attack) r.tied = r.cast, r.count = 0;
    r.attack = attack;
    r.readAt = GetTickCount64();
    if (!r.tied) return;
    if (g_host) {
        if (count <= r.count) return;
        r.count = count;
        Event e{};
        e.kind = kKindHit;
        e.source = kHitBlocks;
        e.hitA = count, e.hitB = ofCopy, e.hitC = r.tied;
        Queue(e, by, kRoleSora);
        if (g_blocksSent++ < 20)
            Log("motion mirror: %s Reflect has blocked %u so far: sent (TODO 1.404)", ofCopy ? "the friend's" : "our", count);
        return;
    }
    for (const BlockCount& b : g_blockCounts) {
        if (b.cast != r.tied || b.copy != ofCopy || b.epoch != live::RoomEpoch() || b.count <= count) continue;
        if (b.count > r.count && g_blocksUsed++ < 20)
            Log("motion mirror: %s Reflect counts the host's %u blocks (ours alone: %u, TODO 1.404)",
                ofCopy ? "the host's" : "our", b.count, count);
        r.count = b.count;
        args[0] = (args[0] & 0xFFFFFFFF00000000ull) | b.count;
        return;
    }
}

namespace {
// shortcut: a block in the barrier's last ~0.15 s comes after the script's last look (no or a smaller burst); if players
// miss bursts, let a late count start the burst itself.
void OnBlockCount(const Event& e) {
    if (g_host || g_testNoBlocks) return;
    const bool ofCopy = !e.hitB;  // the host's own Sora is our copy
    const Reflect& r = g_reflect[ofCopy];
    if (r.tied == e.hitC && GetTickCount64() - r.readAt > 100 && g_blocksLate++ < 20)
        Log("motion mirror: the host's count %u for %s Reflect came %llu ms after its barrier ended (TODO 1.404)", e.hitA,
            ofCopy ? "the host's" : "our", static_cast<unsigned long long>(GetTickCount64() - r.readAt));
    BlockCount* b = nullptr;
    for (BlockCount& c : g_blockCounts)
        if (c.cast == e.hitC && c.copy == ofCopy) b = &c;
    if (!b) b = &g_blockCounts[g_blockCountNext++ % 8];
    *b = {e.hitC, e.hitA, live::RoomEpoch(), ofCopy};
}
}  // namespace

void MotionMirrorOnPacket(const char* buf, int n) {
    if (!g_on || n < static_cast<int>(sizeof(Packet))) return;
    Packet p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.version != kVersion || p.build != AvatarLinkBuild()) return;
    if (n != static_cast<int>(sizeof(Packet) + p.count * sizeof(Event))) return;
    for (int i = 0; i < p.count; ++i) {
        Event e;
        std::memcpy(&e, buf + sizeof(Packet) + i * sizeof(Event), sizeof(e));
        if (e.kind == kKindHit && e.source == kHitBlocks) {  // now, not at its moment: a barrier lives under a second
            OnBlockCount(e);
            continue;
        }
        if (g_pendingCount == kWaitMax) {  // full: the oldest of the most droppable kind waiting, else this one
            int drop = 0;
            for (int k = 1; k < kWaitMax; ++k)
                if (DropOrder(g_pending[k].e) > DropOrder(g_pending[drop].e)) drop = k;
            if (DropOrder(e) > DropOrder(g_pending[drop].e)) {
                ++g_waitDrops[DropOrder(e)];
                Skip(e, "too many waiting");
                continue;
            }
            ++g_waitDrops[DropOrder(g_pending[drop].e)];
            Skip(g_pending[drop].e, "too many waiting");
            std::memmove(&g_pending[drop], &g_pending[drop + 1], (kWaitMax - 1 - drop) * sizeof(Pending));
            --g_pendingCount;
        }
        g_pending[g_pendingCount++] = {e, GetTickCount64()};
    }
}

void MotionMirrorFrame() {
    if (!g_on) return;
    static std::uint32_t modeWas = 0, modeLogs = 0;  // L2296: which modes the effects take, room by room
    if (std::uint32_t mode = 0; ReadAny(ExeBase() + game::kEffectMode, &mode) && mode != modeWas) {
        if (modeLogs++ < 40)
            Log("motion mirror: effect mode exe+0xB63628 %u -> %u in room %02X/%02X (1 = the field's; replays need 1)",
                modeWas, mode, ReadAt<std::uint8_t>(ExeBase() + game::kNow), ReadAt<std::uint8_t>(ExeBase() + game::kNow + 1));
        modeWas = mode;
    }
    if (g_debugCast >= 0) {
        int slot = g_debugCast;
        g_debugCast = -1;
        LogSpellSlots();
        __try {
            std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
            std::uintptr_t data = ReadAt<std::uintptr_t>(ExeBase() + kSpellSlots + 0x50 * slot + 0x48);
            std::uint32_t spell = data ? ReadAt<std::uint16_t>(data + 0x26) : 0;
            Log("motion mirror: debug cast: our Sora casts slot %d (spell 0x%X)", slot, spell);
            if (sora && spell)
                reinterpret_cast<void(__fastcall*)(std::uintptr_t, std::uint32_t)>(ExeBase() + kCastSpell)(sora, spell);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("motion mirror: debug cast: exception");
        }
    }
    const bool roomGone = Room() != g_limitFxRoom || live::RoomEpoch() != g_limitFxEpoch;
    if (g_limitFxPax && (roomGone || !PreloadHold()))
        EndLimitFx(roomGone ? "another room or a reload of it" : "the other player's Limit is over");
    if (g_theirProp.n && g_theirProp.epoch != live::RoomEpoch())
        g_theirProp = {};  // the load took it
    else if (g_theirProp.n && !LimitSyncPeerLimit() && GetTickCount64() - g_theirProp.since > 1000)
        EndTheirProp("their Limit is over", true);  // the 1 s: the prop's first word can come before that Limit's
    // A kept ride whose copy is gone (TODO 1.268). Our room changed or reloads: its boards go with it, and a new board
    // can come at the same address (host log 2026-11-22: the old ride 'ended' on the next room's board 4.5 s later), so
    // the ride is forgotten; the same when the copy is removed in our room (its player left). A paused copy (a menu) keeps it.
    static std::uint16_t rideRoom = 0;
    bool moved = Room() != rideRoom || !ReadAt<std::uint8_t>(ExeBase() + game::kInField);
    rideRoom = Room();
    std::uintptr_t copyNow = PuppetCloneActor();
    if (moved || copyNow || !PuppetCopyPaused())
        for (Kept& k : g_kept) {
            // Moved: a cast's entry goes too, or whoever comes at the old copy's address loses its own attacks.
            if (!moved && (!k.ride || k.actor == copyNow)) continue;
            EndRide(k);
            k = {};
        }
    SendNumbered();
    g_statePacketsLeft = kStatePacketsPerFrame;
    if (g_limitFxScript) SendLimitProp();  // before the effects bound to it
    if (g_limitFxScript) SendScriptFx();
    if (g_formShots) SendFormShots();
    if (g_formShots) SendThrownWeapon();
    if (g_formShots) SendAllyWeapons();
    PullsFrame();
    SendQueued();
    std::uint32_t playback = AvatarLinkPlaybackSenderMs();
    std::uint64_t now = GetTickCount64();
    int kept = 0;
    bool spellPlayed = false;
    for (int i = 0; i < g_pendingCount; ++i) {
        Pending& p = g_pending[i];
        bool late = now - p.arrived > kLateMs;
        bool due = !playback || static_cast<std::int32_t>(playback - p.e.senderMs) >= 0 || late;
        if (due && !late && SourceNotPairedYet(p.e)) {
            ++g_sourceWaits;
            due = false;
        }
        if (due && HoldForFile(p.e)) due = false;  // the other player's Limit file is on its way (TODO 1.60)
        if (due && p.e.kind == kKindLimitFx && PropPending()) due = false;
        if (due && !late && (p.e.kind == kKindCapture || p.e.kind == kKindFile) && !MotionsInField()) {
            if (!p.modeHeld) ++g_motionModeHeld;
            p.modeHeld = true;
            due = false;  // TODO 1.403: until our effects are the field's again
        }
        // One spell a frame (TODO 1.416): a spell's aim waits for its 2/23 (Cure asks in its cast's frame, Thunder ~23
        // frames on), so a second spell played in the same frame would hand its aim to the first one's asks.
        if (due && p.e.kind == kKindSpell && spellPlayed) due = false;
        if (due) {
            spellPlayed |= p.e.kind == kKindSpell;
            Play(p.e);
        } else {
            g_pending[kept++] = p;
        }
    }
    g_pendingCount = kept;
    if (g_formShots || g_limitFxMoves) ShotStatesAndTimeouts();  // after the starts above
    if (now - g_statsTick < 30000) return;
    g_statsTick = now;
    std::uint32_t lost = g_sendOverwritten + g_waitDrops[0] + g_waitDrops[1] + g_waitDrops[2] + g_ourFxOverwritten +
                         g_theirFxOverwritten;
    if (lost != g_lostSeen) {
        g_lostSeen = lost;
        Log("motion mirror: lost to full lists: unsent written over %u; waiting dropped: starts and hits %u, end calls "
            "%u, motions and spells %u; live effects written over: ours %u, theirs %u",
            g_sendOverwritten, g_waitDrops[2], g_waitDrops[1], g_waitDrops[0], g_ourFxOverwritten, g_theirFxOverwritten);
    }
    std::uint32_t seen = g_sent + g_played + g_skipped + g_attacksDropped + g_spellsCast + g_quietHits + g_limitlessHits +
                         g_hitsDropped + g_shotsMade + g_shotsSkipped + g_formHitsPlayed + g_shotStatesApplied;
    if (g_formShots && seen != g_statsSeen)
        Log("motion mirror: form shots: sent starts %u, end calls %u, states %u, hits %u (dropped %u); made %u, not made "
            "%u, end calls run %u (held through a pause %u), gone %u, states applied %u, no shot %u, timed out %u, hits "
            "made %u, not made %u, states older than one applied %u",
            g_shotsSent, g_shotEndsSent, g_shotStatesSent, g_formHitsSent, g_shotsDropped, g_shotsMade, g_shotsSkipped,
            g_shotEndsRun, g_shotEndsHeld, g_shotEndsGone, g_shotStatesApplied, g_shotStatesNoShot, g_shotTimeouts,
            g_formHitsPlayed, g_formHitsSkipped, g_shotStatesStale);
    if (std::uint32_t sora = g_soraHitsSent + g_soraHitsPlayed + g_copyHitFxDropped; sora != g_soraHitsLogged) {
        g_soraHitsLogged = sora;
        Log("motion mirror: the other Sora's own hit effects (the host's: only on walls): sent %u, made from the copy "
            "here %u, the copy's own dropped here %u", g_soraHitsSent, g_soraHitsPlayed, g_copyHitFxDropped);
    }
    static std::uint32_t blocksLogged = 0;
    if (std::uint32_t n = g_blocksSent + g_blocksUsed + g_blocksLate; n != blocksLogged) {
        blocksLogged = n;
        Log("motion mirror: Reflect's blocks (TODO 1.404): counts sent %u, used here %u, too late %u", g_blocksSent,
            g_blocksUsed, g_blocksLate);
    }
    if (std::uint32_t n = g_onUsSent + g_onUsPlayed + g_onUsDropped + g_onUsNoHolder; n != g_onUsLogged) {
        g_onUsLogged = n;
        Log("motion mirror: hit effects on the friend's Sora (TODO 1.304): sent %u, made here %u, our own dropped %u, "
            "no holder %u", g_onUsSent, g_onUsPlayed, g_onUsDropped, g_onUsNoHolder);
    }
    if (std::uint32_t n = g_hostHitSent + g_hostHitPlayed + g_hostHitDropped + g_hostHitSeen + g_hostHitSkips + g_hostHitKept +
                          g_hostHitKeptMode; n != g_hostHitLogged) {
        g_hostHitLogged = n;
        Log("motion mirror: hit effects on the host's Sora (TODO 1.402): sent %u, made at our copy %u, our own dropped %u; "
            "host: hits seen %u, not sent: no effect %u, a companion's holder %u, no holder %u; friend: not made %u, our own "
            "kept: we run the attacker %u, no field mode %u", g_hostHitSent, g_hostHitPlayed, g_hostHitDropped, g_hostHitSeen,
            g_hostHitNoFx, g_hostHitCompanion, g_hostHitNoHolder, g_hostHitSkips, g_hostHitKept, g_hostHitKeptMode);
    }
    static std::uint32_t modeLogged = 0;
    if (std::uint32_t n = g_motionModeHeld + g_motionModeSkipped; n != modeLogged) {
        modeLogged = n;
        Log("motion mirror: replayed motions held for the field's effect mode (TODO 1.403): %u, skipped after %u ms %u",
            g_motionModeHeld, kLateMs, g_motionModeSkipped);
    }
    if (std::uint32_t n = g_clashSent + g_clashPlayed + g_clashDropped + g_clashTwice; n != g_clashFxLogged) {
        g_clashFxLogged = n;
        Log("motion mirror: clash sparks (TODO 1.388): sent %u, made here %u, our own not drawn %u, the second of one clash left out %u, recoils from the host's block %u", g_clashSent,
            g_clashPlayed, g_clashDropped, g_clashTwice, g_clashRecoils);
    }
    if (std::uint32_t n = g_clashDrawn[0] + g_clashDrawn[1] + g_clashDrawn[2] + g_clashSkipped; n != g_clashLogged) {
        g_clashLogged = n;
        Log("motion mirror: clash sparks (TODO 1.388 log): drawn with our Sora %u, with the copy %u, with neither %u; not "
            "drawn (an attack already sparked) %u", g_clashDrawn[0], g_clashDrawn[1], g_clashDrawn[2], g_clashSkipped);
    }
    if (seen == g_statsSeen) return;
    g_statsSeen = seen;
    Log("motion mirror: sent %u (spells %u; captures that waited for their source's number %u, sent without one %u, "
        "source gone meanwhile %u, target gone %u), "
        "played %u (captures from our copy paired with the host's source %u, frames one waited for the pairing %u), "
        "spells cast on the copy %u (let go %u), not played %u, copies' attacks dropped %u, copy spell attacks %u "
        "(hits stopped %u), Limit attacks with no Limit here stopped %u; companions' hit effects %s: sent %u, played %u, "
        "our own not drawn %u; our Limit preload held %u times; Limit hit effects %s: sent %u, made %u, not made %u, "
        "holders filled %u (triggers %s); Limit script effects %s: starts sent %u, end calls sent %u, made %u, not made "
        "%u, end calls run %u, not run %u", g_sent, g_spellsSent, g_numberedLate,
        g_neverNumbered, g_numberSourceGone, g_numberTargetGone, g_played, g_sourcePaired, g_sourceWaits, g_spellsCast, g_castTriggers, g_skipped,
        g_attacksDropped, g_quietMade, g_quietHits, g_limitlessHits, g_hitsOn ? "on" : "OFF", g_hitsSent, g_hitsPlayed,
        g_hitsDropped, g_preloadHolds, g_limitFxHits ? "on" : "off", g_limitHitsSent, g_limitHitsPlayed,
        g_limitHitsSkipped, g_limitFxFills, g_limitFxTriggers ? "on" : "off", g_limitFxScript ? "on" : "off",
        g_scriptFxSent, g_scriptFxEnds, g_scriptFxMade, g_scriptFxSkipped, g_scriptFxEndsRun, g_scriptFxEndsGone);
}

bool MotionMirrorWantsTrap(int table, int index) {
    bool end = table == 0 && (index == 44 || index == 51 || index == 52 || index == 85);
    return (g_limitFxScript && (end || (table == 2 && index >= 57 && index <= 59) ||
                                (table == 1 && (index == 0 || index == 87)))) ||
           (g_formShots && (end || (table == 1 && (index == 21 || index == 22 || index == 87 || index == 149))));
}

void MotionMirrorSpawnStep() {
    if (!g_on) return;
    __try {
        TheirPropStep();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("motion mirror: exception with the other player's Limit's prop: left out for this Limit");
        FormLookCopyFilesFill(false);
        g_theirProp.failed = true;
    }
    if (!g_fileOnDemand) return;
    std::uint64_t now = GetTickCount64();
    for (TheirFile& t : g_theirFiles) {
        if (!t.used || t.state == kFileKnown || t.state == kFileLoaded) continue;
        if (t.room != Room()) {  // our groups went with that room
            t.state = kFileKnown;
            t.group = 0;
            continue;
        }
        if (t.state == kFileWanted) {
            char path[sizeof(t.path)], what[112];
            OwnPath(t.path, path, sizeof(path));
            _snprintf_s(what, sizeof(what), _TRUNCATE, "the other player's Limit file %s", path);
            bool declined = false;
            int group = FormLookAskFile(what, path, &declined);
            if (group) {
                t.group = group;
                t.state = kFileAsked;
                ++g_filesAsked;
            } else if (declined || now - t.since > kFileWaitMs) {
                t.state = kFileFailed;
                ++g_filesFailed;
                Log("motion mirror: the other player's Limit file %s: %s: its Limit isn't shown in this room", path,
                    declined ? "declined (no room for it, or no such file)" : "the room's files didn't settle in time");
            }
        } else if (t.state == kFileAsked) {
            if (FormLookCopyFilesLoaded(t.group)) {
                t.state = kFileLoaded;
                ++g_filesLoaded;
                for (FoundBar& f : g_foundBars)  // the miss kept for it: looked for again now
                    if (f.fileHash == t.fileHash && f.namesHash == t.namesHash) f = {};
                Log("motion mirror: the other player's Limit file %s is loaded (group %d, %llu ms after it was wanted; "
                    "asked %u, loaded %u, failed %u so far)", t.path, t.group, static_cast<unsigned long long>(now - t.since),
                    g_filesAsked, g_filesLoaded, g_filesFailed);
            } else if (now - t.since > 2 * kFileWaitMs) {
                t.state = kFileFailed;
                ++g_filesFailed;
                Log("motion mirror: the other player's Limit file %s (group %d) didn't load in %llu ms: given up for this "
                    "room", t.path, t.group, static_cast<unsigned long long>(2 * kFileWaitMs));
            }
        }
    }
}

bool MotionMirrorSecondStart(const std::uint64_t* args, int argc) {
    if (!g_on || !g_formShots || g_replaying || argc < 2) return false;
    std::uintptr_t body = OurBody();
    if (!body || ScriptActor() != body || !ShotBody(ObjId(body))) return false;
    std::uintptr_t arg = DecodeHandle(static_cast<std::uint32_t>(args[0]));
    std::uint32_t ah = 0;
    std::int32_t motion = 0;
    float time = 0.0f;
    if (!arg || !ReadAny(arg + 4, &ah) || DecodeHandle(ah) != body) return false;  // onto the body itself
    if (!ReadAny(body + game::kActorMotion, &motion) || !ReadAny(body + game::kActorMotionClock, &time)) return false;
    return motion == static_cast<std::int32_t>(args[1]) && time < 1.0f;
}

void MotionMirrorSendSecondStart(std::int32_t motion) {
    std::uintptr_t body = OurBody();
    if (!body) return;
    Event e{};
    e.kind = kKindAgain;
    e.motion = motion;
    Queue(e, body, kRoleSora);
}

void MotionMirrorOnTrap(int table, int index, const std::uint64_t* args, int argc, std::uint64_t result) {
    if (g_replaying) return;
    if (g_limitFxScript && (table != 1 || index == 0 || index == 87)) OnLimitTrap(table, index, args, argc, result);
    if (g_formShots && table != 2) OnFormTrap(table, index, args, argc, result);
}

void MotionMirrorOnShotPacket(const char* buf, int n) {
    if (n < static_cast<int>(sizeof(ShotPacket))) return;
    ShotPacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.version != kShotVersion || p.build != AvatarLinkBuild()) return;
    if (n != static_cast<int>(sizeof(ShotPacket) + p.count * sizeof(ShotEntry))) return;
    if (!(p.list == kListShots || p.list == kListWeapon || p.list == kListAllyWeapon ? g_formShots : p.list == kListLimitFx && g_limitFxMoves))
        return;  // off here, or unknown
    std::uint64_t now = GetTickCount64();
    for (int i = 0; i < p.count; ++i) {
        ShotState& q = g_shotStates[g_shotTail];
        std::memcpy(&q.e, buf + sizeof(ShotPacket) + i * sizeof(ShotEntry), sizeof(ShotEntry));
        if (!q.e.n || !Sane(q.e.place) || !Sane(q.e.rot)) {  // the peer's numbers: never written unchecked
            ++g_statesBad;
            continue;
        }
        q.senderMs = p.senderMs;
        q.arrived = now;
        q.room = p.room;
        q.list = p.list;
        g_shotTail = (g_shotTail + 1) % kStateRing;
        if (g_shotTail == g_shotHead) g_shotHead = (g_shotHead + 1) % kStateRing;  // full: the oldest goes
    }
}

void MotionMirrorNoteHostOnly(std::uintptr_t attack, const char* maker, int id) {
    if (!g_on || !attack) return;
    g_hostOnlyAttacks[g_hostOnlyNext++ % 64] = attack;
    static std::uint32_t logs = 0;
    if (logs++ < 60)
        Log("motion mirror: %s's script made attack %d in the friend's name, and only our game makes it: its hits count here "
            "(TODO 1.448)", maker, id);
}

bool MotionMirrorHostOnly(std::uintptr_t attack) {
    for (std::uintptr_t q : g_hostOnlyAttacks)
        if (q && q == attack) return true;
    return false;
}

bool MotionMirrorInLimit(std::uintptr_t actor) {
    std::uintptr_t bank = 0;
    if (!g_on || !actor || !ReadAny(actor + game::kActorMotionBank, &bank) || !bank) return false;
    for (const Kept& k : g_kept)
        if (k.limit && k.actor == actor && k.bank == bank) return true;
    return false;
}

bool MotionMirrorKeeps(std::uintptr_t actor, bool peerOtherBank, int peerMotion, float peerTime) {
    if (!g_on || !actor) return false;
    for (Kept& k : g_kept) {
        if (k.actor != actor) continue;
        bool playing = false;
        __try {
            playing = ReadAt<std::int32_t>(actor + game::kActorMotion) == k.motion && ReadAt<std::uintptr_t>(actor + game::kActorMotionBank) == k.bank;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        bool young = GetTickCount64() - k.tick < kKeepMs;
        // A ride's next motions (the skateboard's ride 266 / 267 and its tricks) come from the board's own calls, not a
        // capture (F602): the peer's pose names them, still from another file, and our copy plays the same one from
        // our board's set; the copy's own board follows (stand_in.cpp CopyBoardFrame).
        bool ride = false;
        __try {
            ride = k.ride && IsSource(k.ride, k.rideObj);
            // The same trick again: the rider's time in it fell back (as puppet.cpp's restart check).
            bool again = ride && peerMotion == k.motion && peerTime >= 0.0f && peerTime + 4.0f < k.rideTime;
            if (ride && peerTime >= 0.0f) k.rideTime = peerTime;
            // -1 (their Sora between two motions, after an air trick) or any motion the board's set lacks: the capture
            // plays it from a null entry and faults (TODO 1.239, F690), so the copy keeps its pose. Asked as the
            // capture asks (PuppetCanCapture, L2289).
            const bool wants = ride && peerOtherBank && peerMotion >= 0 && (peerMotion != k.motion || again) &&
                               ReadAt<std::uintptr_t>(actor + game::kActorMotionBank) == k.bank &&
                               (ReadAt<std::int32_t>(actor + game::kActorMotion) == k.motion || young);
            const int asked = wants ? TestMotion(peerMotion) : peerMotion;
            static std::uint32_t missing = 0;
            if (wants && !PuppetCanCapture(k.ride, asked)) {
                if (missing++ < 20)
                    Log("motion mirror: the rider's motion %d not played: our %s has no entry for it; the copy keeps its "
                        "pose (%u so far)", asked, Model(k.ride), missing);
            } else if (wants) {
                g_replaying = true;
                g_replayTarget = actor;
                g_realCapture(reinterpret_cast<std::uintptr_t*>(k.ride + game::kActorMotCtrl), actor, peerMotion, 0.0f);
                g_replaying = false;
                g_replayTarget = 0;
                if (std::int32_t now = 0; ReadAny(actor + game::kActorMotion, &now) && now == peerMotion) {
                    int was = k.motion;
                    k.motion = peerMotion;
                    k.tick = GetTickCount64();
                    if (g_rideLogs++ < 60)
                        Log("motion mirror: the rider's motion %d -> %d played on our copy from our %s", was, peerMotion, Model(k.ride));
                    return true;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_replaying = false;
            g_replayTarget = 0;
        }
        if (playing && (k.spell ? peerMotion == k.motion || young : peerOtherBank || young)) return true;
        EndRide(k);
        k = {};
        return false;
    }
    return false;
}

std::uintptr_t MotionMirrorCopyRides(std::uintptr_t copy, int* motion, std::uint64_t* started) {
    if (!g_on || !copy) return 0;
    for (const Kept& k : g_kept) {
        if (k.actor != copy || !k.ride || !WorldSyncSkateboard(k.rideObj)) continue;  // not the tornado
        *motion = k.motion - 0x65;  // the board's own (F606)
        *started = k.tick;
        __try {
            return IsSource(k.ride, k.rideObj) ? k.ride : 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }
    return 0;
}

bool MotionMirrorCopySpellRunning() { return g_on && CopySpellRunning(); }

std::uintptr_t MotionMirrorLimitFx() { return g_limitFxPax ? LimitFxHolder() : 0; }

bool MotionMirrorEndFx(std::uintptr_t fx) { return fx && RunEndCall(fx, 85, 0, 0); }

// Our copy (and our partner) leave the other player's Limit's motion before its file goes or moves: the controller keeps
// a plain pointer to the motion object (+0x18), and its next update called a destroyed one (purecall under
// exe+0x3C8520: our own Drive into Limit Form during Tron's Limit, film run 2026-12-26, TODO 1.464). Motion 0 of its own
// set replaces that pointer and clears the bank; the pose goes on from there.
void LeaveLimitMotions(int group) {
    static const bool testStay = EnvInt("KH2COOP_TEST_LIMIT_MOTION_STAYS", 0) != 0;  // bench only: the old way
    if (testStay) return;
    for (Kept& k : g_kept) {
        if (!k.limit || !live::Listed(k.actor) || ReadPtr(k.actor + game::kActorMotionBank) != k.bank) continue;
        std::uintptr_t entry = FormLookLiveFileAt(k.bank);  // 0: let go of, or about to move
        int g = 0;
        std::uint32_t flags = 0;
        if (entry && ReadAny(entry + 0x48, &g) && ReadAny(entry + 0x44, &flags) && g != group && !(flags & 2)) continue;
        PuppetSetMotion(k.actor, 0, 0.0f, 0.0f);
        Log("motion mirror: our %s left the other player's Limit motion %d: its file goes or moves (%d)%s", Model(k.actor),
            k.motion, group, ReadPtr(k.actor + game::kActorMotionBank) == k.bank ? ": BUG: still in it" : "");
        k = {};
    }
}

void MotionMirrorFileChange(int group) {
    LeaveLimitMotions(group);
    if (!g_limitFxPax) return;
    int g = 0;
    std::uint32_t flags = 0;
    bool known = ReadAny(g_limitFxEntry + 0x48, &g) && ReadAny(g_limitFxEntry + 0x44, &flags);
    // A group free takes that group's files; a layout frees let-go or marked files (+0x44 bit 1) and moves the rest.
    bool reaches = !known || (group >= 0 ? g == group
                                         : FormLookLiveFileAt(g_limitFxPax) != g_limitFxEntry || (flags & 2) != 0);
    if (reaches)
        EndLimitFx(group >= 0 ? "the game frees its file's group" : group == -1 ? "a file layout may free its file"
                                                                                 : "a file layout moves its file");
}

bool MotionMirrorLimitFilesInUse() { return LimitSyncAnyLimit() || PreloadHold(); }

bool MotionMirrorCasting(std::uintptr_t actor) { return g_casting && actor == g_replayTarget; }

void MotionMirrorMute(bool on) { g_muted = on; }

bool MotionMirrorCastTrigger(std::uintptr_t actor, std::uintptr_t record) {
    if (!g_on || !actor) return false;
    static int logged = 0;
    bool listed = record == g_castEntry && OnMagicList(record, logged < 20);
    if (actor != g_castActor || record != g_castEntry || g_castTriggered || !listed) {
        if (logged++ < 20)
            Log("motion mirror: the copy's cast trigger: not ours to let go (record %s, %s, %s)",
                record == g_castEntry ? "ours" : "another", g_castTriggered ? "already let go" : "not let go yet",
                listed ? "its script runs" : "its script ended");
        return false;
    }
    g_castTriggered = true;
    ++g_castTriggers;
    return true;
}

void MotionMirrorDebugCast(int slot) {
    if (slot >= 0 && slot < 6) g_debugCast = slot;
}

// Test command (tools/debug_cmd.py deadowner, TODO 1.132): the attack guard on handles whose answer we know, then one
// dead handle through the hook itself (it returns before the game's attack maker: nothing is made).
void MotionMirrorDebugDeadOwner() {
    std::uint32_t dead = 0;
    for (std::uint32_t i = 0; i < 64 && !dead; ++i)
        if (!HandleBase(0x80000000u | i << 25)) dead = 0x80000000u | i << 25 | 0x10;
    std::uintptr_t first = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    std::uint32_t live = first ? ReadAt<std::uint32_t>(first + game::kNextActor) : 0;  // the second actor in the list
    bool zeroOk = OwnerGone(0), liveOk = live && DecodeHandle(live) && !OwnerGone(live), deadOk = dead && OwnerGone(dead);
    std::uint32_t before = g_deadOwnerSkips, set[1] = {dead};
    if (deadOk) HookMotionAttack(set, 0, 0, 0, 0);
    bool hookOk = g_deadOwnerSkips == before + 1;
    Log("dead owner test: handle 0 %s, live %08X %s, dead %08X %s, the hook %s: %s", zeroOk ? "skipped" : "MADE", live,
        liveOk ? "made" : "WRONG", dead, deadOk ? "skipped" : "WRONG", hookOk ? "skipped it" : "DID NOT skip it",
        zeroOk && liveOk && deadOk && hookOk ? "PASS" : "FAIL");
}

}  // namespace kh2coop
