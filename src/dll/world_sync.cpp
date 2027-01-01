// World sync (N3): the host's game owns the world; the friend's game shows it.
//
// N3a companions: the host streams its party companions (the actors in the
// friend slots, e.g. Goofy); on the friend's PC each local companion with the
// same object id stops running its own AI and copies the host's: position,
// facing and motion (blended like the Sora copy, same playback delay), HP.
// Damage from the friend's own game to a mirrored companion is blocked: the
// host owns companion HP.
//
// N3b enemy census: the host also streams its enemies (team 2) with a per-room
// id, object id and the spot where each first appeared; the friend tracks its
// own enemies the same way and logs how well they match (object id + spawn
// spot). Bench 22:50: the Borough's first wave matched 4/4 on fixed spawn points.
//
// N3c/d enemy mirror (friend side): each host enemy is bound to a local enemy
// of the same object id (nearest spawn spot). A bound enemy copies the host's
// position, facing, motion and HP; its own motion changes are blocked. Damage
// the friend deals to it is dropped locally and sent to the host as a claim
// ("KH2E"); the host applies it to its enemy with the game's own HP change and
// records the friend's copy as the attacker (so that enemy turns on the copy).
// When the host's enemy reaches 0 HP, the local one dies through the game's own
// death path (animation, EXP, drops). When it disappears without dying (it sank
// away, an event removed it), the local one is removed the way the game removes
// a faded-out enemy: no death, no EXP, no drops (TODO 1.37). Local enemies with
// no host match are parked far below the room and removed the same way once the
// host has none left.
// A bound enemy also copies the host's height scale (actor+0x34): a Shadow squashes to ~0.1 as it sinks and
// grows back as it rises, in its own code; without the copy the friend's Shadows stayed flat (TODO 1.2). And its
// whole-body scale (actor+0x3C): a Bee Careful! swarm starts at 0.1 and its act grows it to 1, so in the friend's
// game, where the host runs its brain, its 8 bees stayed bunched in one spot (TODO 1.409).
// Hits from local enemies on our own Sora are dropped (the host's enemies hit
// our copy in the host's game; those hits are forwarded, see puppet.cpp).
//
// Packet "KH2W" (host -> friend, every frame): header + 37-byte entries, in parts of at most kMaxPartBytes
// (one frame's parts share a seq). On unless WORLD_SYNC=0 (both PCs).

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "aggro.hpp"
#include "avatar_link.hpp"
#include "common.hpp"
#include "game.hpp"
#include "motion_mirror.hpp"
#include "puppet.hpp"
#include "spawn_sync.hpp"
#include "grab_sync.hpp"
#include "copy_blade.hpp"
#include "copy_sheet.hpp"
#include "peer_sora.hpp"
#include "limit_sync.hpp"
#include "companion_sync.hpp"
#include "gear_share.hpp"
#include "world_census.hpp"
#include "mickey_sync.hpp"
#include "mission_sync.hpp"
#include "shared_move.hpp"
#include "solo_copy.hpp"
#include "stand_in.hpp"
#include "reaction_sync.hpp"
#include "world_mirror.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kActorMatrix = 0x40;  // world matrix, 4 rows of 4 floats: row 2 facing, row 3 position
// Scale vector {x, y, z, w} (bench dumps 2026-10-13): a Shadow's y runs 0.1 (sunk) .. 0.985 (up); 1 on the rest.
// w scales the whole body (F1364).
constexpr std::uintptr_t kActorScaleY = 0x34, kActorScaleW = 0x3C;
constexpr float kClockSlack = 10.0f;  // friend: our enemy's or companion's clock this many frames off the host's = set to the host's
// Fade-out removal (bench 2026-10-08, Ghidra exe+0x3BFD30): fade {f32 value, f32 speed per step} at +0xA08,
// stepped by exe+0x3B77C0; once the value is 0 with +0x9B8 bit 4 set, the actor update calls class slot +0x38
// (Shadow: exe+0x3B4700 ends the AI script, sets +0x120 bit 28), then the removal check and disposal.
using game::kActorFade;

constexpr std::uint32_t kMagic = 0x5732484B;  // "KH2W"
constexpr std::uint16_t kVersion = 13;  // v13: an EnemySpawn only when it says something new (kKindSpawn, TODO 1.569); v12: the motion clock in every entry, companions too, and who made it (EnemySpawn::maker); v11: a script-made copy's number (EnemySpawn::unit); v10: the blend into a motion; v9: enemy whole-body scale; v8: the host's Experience Boost verdict on its kills (kFlagBoostKill); v7: hit claims for enemies with HP (revenge multiplier, room instance); v6: sent in parts; v5: enemy motion clock; v4: enemy height scale; v3: enemy spawn serials; v2: room instance + paused flag
// One frame's packet in parts of at most this many bytes. A whole one was up to ~2,100 bytes and the receiver takes
// 1,500: in the Land of Dragons' first morale fight (35 enemies and objects) every one was lost and the friend's game
// showed no enemies (TODO 1.74, two-PC run 2026-10-16). 1,200 also stays under a VPN's MTU (no IP fragments).
constexpr int kMaxPartBytes = 1200;
int g_partBytes = kMaxPartBytes;  // KH2COOP_WORLD_PART_BYTES (bench: smaller parts in any room)
constexpr int kMaxEntries = 64;  // all we track (g_enemies) plus the two companions fit in the parts
constexpr std::uint8_t kLastPart = 0x80;  // Header::part: index in the low bits, this bit on the frame's last part
// The friend drops an entity the host no longer reports once it was missing from this many of the host's frames
// that came whole (a lost part only delays its entities, it doesn't remove them). Past kMissingFramesLossy frames
// with no sample it goes anyway (~5 s: a dead enemy's copy stays that long at most under heavy loss, TODO 1.353).
constexpr std::uint32_t kMissingFrames = 4;
constexpr std::uint32_t kMissingFramesLossy = 300;
enum : std::uint8_t { kKindCompanion = 0, kKindEnemy = 1, kKindSpawn = 0x80 };  // kKindSpawn, only in the packet: its EnemySpawn is there
// An enemy's EnemySpawn hardly ever changes, and in the 1000 Heartless 55 of them 60 times a second took the Host past what
// Steam lets through (F1833): it goes in this many frames when new or changed, then every kSpawnEvery frames, for a lost one.
constexpr int kSpawnRepeats = 20, kSpawnEvery = 15;
// kFlagOtherBank: the motion comes from another file's set (e.g. the partner's part of a Limit); its id
// means something else in the actor's own set.
// kFlagAttached: attached to another actor (actor+0x6A0); pos and angle are where it is drawn (its world matrix).
// kFlagOnHost / kFlagOnFriend: the enemy goes for the host's Sora / the friend's copy (AggroTargetOf; TODO 1.80).
// kFlagBoostKill: the host's kill grant ran on it and its last attacker passed the game's Experience Boost check (a
// Sora, not Donald or Goofy: F915); the friend's game, whose copy dies by HP 0 with no attacker, follows it (TODO 3.21).
// kFlagCallbackMade: made in an enemy's callback or a thread one started (WorldCensusMadeInCallback): the friend's
// game, skipping those callbacks (KH2COOP_SKIP_ENEMY_CALLBACKS=3), copies it with no wait (TODO 1.322 rule B).
// kFlagStopped: the host's enemy stands in a stop (a Limit's stop-all, F823; TODO 1.498).
enum : std::uint8_t { kFlagAirborne = 1, kFlagOtherBank = 2, kFlagAttached = 4, kFlagOnHost = 8, kFlagOnFriend = 16,
                      kFlagBoostKill = 32, kFlagCallbackMade = 64, kFlagStopped = 128 };

#pragma pack(push, 1)
struct Header {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t seq;
    std::uint32_t senderMs;
    std::uint8_t world, room, count, companions;  // companions come first in the entries
    std::uint16_t instance;  // +1 after every completed room load (also Continue's same-room reload)
    std::uint8_t flags;  // kPaused: the host's game updated no entities this frame (menu, Game Over, load)
    std::uint8_t part;   // index | kLastPart
};
enum : std::uint8_t { kPaused = 1 };
struct Entry {
    std::uint32_t objId;
    std::uint16_t netId;
    std::uint8_t kind, flags;
    float pos[3];
    float angle;
    std::uint32_t motion;
    std::int32_t hp;
    // The blend it goes into that motion with, in frames (0 = none, or over). Ours went into every motion at once: it
    // snapped, and ran some 8 frames ahead of its place (Pete running on the spot; TODO 1.243, 1.218).
    std::uint8_t blend;
    // Its motion clock now. Each game ran its own: Armored Xemnas II's dragon swayed about 4 s ahead in the
    // friend's game, so Xemnas's platform on its head was up to ~1,000 units from the host's (you + bench,
    // 2026-10-14 22:18). A companion's too: the same motion started again shows only here (TODO 1.543).
    float clock;
};
struct EnemySpawn {  // sent after the entries: where an enemy first appeared (in the order of the entries with kKindSpawn)
    float pos[3];
    std::uint16_t serial;  // its spawn record's serial (same on both PCs: same room file); 0 = none
    std::uint16_t scaleY;  // the enemy's height scale now (actor+0x34) x 4096; 0 = not known
    std::uint16_t scaleW;  // its whole-body scale now (actor+0x3C) x 4096; 0 = not known
    std::uint8_t unit[2];  // its unit arguments 1 and 2 (NumberedCopy's objects; 0 = none)
    std::uint16_t maker;   // the number of the enemy whose script made it, 0 = none (MadeByOff)
};
#pragma pack(pop)
static_assert(sizeof(Entry) == 37, "entry layout");
static_assert(sizeof(EnemySpawn) == 22, "spawn layout");

bool g_on = false, g_host = false;
std::uint64_t g_frame = 0;
std::uint32_t g_seq = 0;
std::uint16_t g_roomKey = 0xFFFF;  // world << 8 | room the tables belong to
std::uint16_t g_instance = 0;      // our room instance: +1 after every completed load
std::uint32_t g_epoch = 0;         // +1 whenever our room or the host's room instance changes (spawn_sync.cpp)
std::uint8_t g_lastInField = 0;
int g_inPlayFrames = 0;            // frames in a row with kInField 1 (WorldSyncSaveInPlay)
constexpr int kSettleFrames = 30;  // half a second in the field before our save counts as in play

std::uint16_t RoomKey() {
    return static_cast<std::uint16_t>(ReadAt<std::uint8_t>(ExeBase() + game::kNow) << 8 | ReadAt<std::uint8_t>(ExeBase() + game::kNow + 1));
}

bool InExe(std::uintptr_t a) { return a > ExeBase() && a < ExeBase() + 0x3000000; }

// The actor this one is attached to (the game's attach exe+0x3D9FE0: parent handle at +0x6A0, bone at +0x6A4), or 0.
// An attached actor is drawn from its parent's bone: its own position (entity+0x30) can say anything, often (0, 0, 0)
// (bench 2026-10-14: a Larxene attached to another drawn at (-463, -85, 948) with her position at the origin).
std::uintptr_t AttachedTo(std::uintptr_t a) {
    __try {
        return DecodeHandle(ReadAt<std::uint32_t>(a + 0x6A0));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

std::uint32_t ObjId(std::uintptr_t actor) {
    std::uintptr_t row = ReadAt<std::uintptr_t>(actor + game::kObjRow);
    return InExe(row) ? ReadAt<std::uint32_t>(row) : 0;
}

// Field objects a player rides, steered with that player's stick (TODO 1.126; your pick 2026-10-25: the rider's game
// runs it). One brain made the friend's ride the host's: the host's tornado took the copy by touch and steered it with
// the host's stick (two PCs 2026-10-25, F337). Each game runs its own: the host still sends them, so the friend's
// game spawns its own from the same spawn record (spawn_sync.cpp: one per serial, no duplicate), but the friend's
// isn't bound to the host's: its brain runs, it goes its own way and takes only the friend's own Sora; in neither game
// can one take the copy (motion_mirror.cpp's hit check). The two screens show them in different places.
// KH2COOP_OWN_CARRIERS=0: back to one brain for them too.
// The skateboards too (TODO 1.200, the same pick): the ride's state is one set of globals and the rider's own stick
// (exe+0x53BC70, L347), and the host's board let go of the copy a frame after the friend's Hop On (F601). The other
// game shows the ride from the rider's motions (motion_mirror.cpp), on a second board (stand_in.cpp CopyBoardFrame).
constexpr std::uint32_t kCarriers[] = {
    0x151,                                     // F_MU070, Land of Dragons' tornado
    0x5AB, 0x81A,                              // F_TT010, F_TT010_SORA: Twilight Town's skateboards
    0x8C0, 0x8C1, 0x8C2, 0x8C3, 0x8C4, 0x8C5,  // F_TT010_NM, _WI, _AL, _HE, _CA, _TR: the other worlds' skateboards
    0x654,  // F_TR140, the Light Cycle's bike: bound, its moves ran on the host's clock, off its own rider (TODO 1.573)
};
bool g_ownCarriers = true;

// Scenery each game makes and runs for itself: F_TR080 to F_TR130, the Light Cycle track's walls and columns (TODO
// 1.274; your direction 2026-11-23: the friend's game makes them itself). The room records each at a fixed place, in
// groups each game starts when its own cycle enters the group's box (F846). As one brain's, a friend's wall with no
// match among the host's was parked and a friend ahead of the host rode a track with no walls (F847); and with
// another rider's stretch of walls made here too, the game's pool of 80 ran over and the game faulted (F852). So
// neither game binds, makes or spawns the other's (spawn_sync.cpp).
// The last Mushroom XIII too (M_EX350_13, Hollow Bastion 04/02, a row of 13; TODO 1.462): its script reads the records of
// its own game's save and gives that save the two proofs. As one brain's, the friend's No. 13 never came forward.
bool OwnScenery(std::uint32_t objId) { return (objId >= 0x3F8 && objId <= 0x3FD) || objId == 0x932; }

// serial: also a ride the room spawned with a directly spawned rider (TODO 1.302, your pick 2026-11-26: the spawn-group
// rule, solo_copy.cpp): Agrabah's carpets, the sidecar. 0 (the exported queries, which feed
// motion_mirror.cpp's grabs and rides) checks the list only.
bool IsCarrier(std::uint32_t objId, std::uint16_t serial = 0) {
    if (!g_ownCarriers) return false;
    if (OwnScenery(objId)) return true;
    for (std::uint32_t c : kCarriers)
        if (c == objId) return true;
    return serial && SoloCopyOwnRide(objId, serial);
}

// NPCs are the host's too (TODO 1.163, your pick 2026-11-01), picked by object type: their team says nothing (town NPCs
// 0, battle NPCs 1 like the party; F425). Object types 2 NPC, 9 battle NPC, 15 town NPC (L177). Only the room's own, from
// a spawn record (a serial): an event's actors are that event's in each game (L179: the host's 'Ask for Help' event made
// H_BB050_TSURU and F_BB550, type 2, no serial; the friend's game made them too and aborted on a pure virtual call).
std::uint16_t Serial(std::uintptr_t actor);
bool IsNpc(std::uintptr_t actor) {
    std::uintptr_t row = ReadAt<std::uintptr_t>(actor + game::kObjRow);
    if (!InExe(row)) return false;
    std::uint8_t type = ReadAt<std::uint8_t>(row + 4);
    return (type == 2 || type == 9 || type == 15) && Serial(actor);
}

// One brain's actors: enemies (team 2), field objects (team 3) and NPCs.
bool Shared(std::uintptr_t actor) {
    std::uint32_t team = ReadAt<std::uint32_t>(actor + game::kActorTeam);
    return team == 2 || team == 3 || IsNpc(actor);
}

std::uintptr_t ObjRow(std::uint32_t objId) {
    // Object table at exe+0x2A254D0: {u32 version, u32 count}, 0x60-byte rows, id @+0, type @+4, model @+8.
    std::uintptr_t table = ExeBase() + game::kObjTable;
    std::uint32_t count = ReadAt<std::uint32_t>(table + 4);
    for (std::uint32_t i = 0; i < count && i < 8192; ++i) {
        std::uintptr_t row = table + 8 + i * 0x60;
        if (ReadAt<std::uint32_t>(row) == objId) return row;
    }
    return 0;
}

const char* Model(std::uint32_t objId) {
    std::uintptr_t row = ObjRow(objId);
    return row ? reinterpret_cast<const char*>(row + 8) : "?";
}

// A Mushroom XIII or one of its copies (TODO 1.462).
bool Mushroom(std::uint32_t objId) { return !std::strncmp(Model(objId), "M_EX350_", 8); }

// Copies whose script must be told their number (unit arguments 1 and 2) before its first step, as the game does: with
// none each takes itself for the original. Luxord's then each added five entries to the original's list in a 64-byte team
// block and ran over the heap (exe+0x19C366, bench 2026-12-25). Not Vexen's: they add nothing at their start, and a numbered
// one killed here would run its main script for the first time and leave (act 'leave') instead of dying (read, not tried).
bool NumberedCopy(std::uint32_t objId) { return objId == 0x92F || objId == 0x931; }  // M_EX350_10, M_EX350_12

bool NpcObject(std::uint32_t objId) {  // IsNpc's object types, by id
    std::uintptr_t row = ObjRow(objId);
    std::uint8_t type = row ? ReadAt<std::uint8_t>(row + 4) : 0;
    return type == 2 || type == 9 || type == 15;
}

// Readable, committed memory without a guard page (see Readable in puppet.cpp:
// a guarded read of a stack guard page breaks that thread's stack growth).
bool Readable4(std::uintptr_t address) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi))) return false;
    constexpr DWORD kReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                                PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return mbi.State == MEM_COMMIT && (mbi.Protect & kReadable) && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
           address + 4 <= reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
}

std::uint16_t Serial(std::uintptr_t actor) {
    std::uintptr_t rec = ReadAt<std::uintptr_t>(actor + game::kActorSpawnRecord);
    return rec && Readable4(rec + 0x1C) ? ReadAt<std::uint16_t>(rec + 0x1E) : 0;
}

// A script holds this actor: trap_obj_hook set its hook (+0xD48).
bool HeldByScript(std::uintptr_t actor) {
    __try {
        return ReadAt<std::uintptr_t>(actor + 0xD48) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int Hp(std::uintptr_t actor) {
    std::uintptr_t stats = ReadAt<std::uintptr_t>(actor + game::kActorStats);
    return stats && Readable4(stats) ? ReadAt<std::int32_t>(stats) : -1;
}

// The enemy HP bar (dk::GAUGE_ENEMY) only moves when HP changes through the game's own stat change
// (exe+0x3D2EB0), which tells it. Mirrored HP is written straight into memory, so tell it ourselves (TODO 1.21:
// the friend's bars stood still). Both do nothing unless the actor is the enemy the bar shows.
constexpr std::uintptr_t kBarHit = 0x3DCC10;  // (actor, channel, hp): drops, the lost part shown in red
constexpr std::uintptr_t kBarSet = 0x3DCBB0;  // (actor, channel, hp): jumps (a heal)
constexpr std::uint8_t kBarBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24,
                                      0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x05};
constexpr std::uintptr_t kBarTarget = 0x2A24E90;  // -> the bar's target: +4 actor handle, +0x28 gauge
using PFN_BarUpdate = void(__fastcall*)(std::uintptr_t, int, int);
int g_barOk = -1;  // -1 = not checked yet
std::uint32_t g_barUpdates = 0;

void TellHpBar(std::uintptr_t actor, int before, int after, int channel = 0) {
    std::uintptr_t exe = ExeBase();
    if (g_barOk < 0) {
        g_barOk = std::memcmp(reinterpret_cast<void*>(exe + kBarHit), kBarBytes, sizeof(kBarBytes)) == 0 &&
                  std::memcmp(reinterpret_cast<void*>(exe + kBarSet), kBarBytes, sizeof(kBarBytes)) == 0;
        if (!g_barOk) Log("world: the enemy HP bar's functions differ on this build; mirrored HP won't move the bar");
    }
    if (!g_barOk || !ReadAt<std::uintptr_t>(exe + kBarTarget)) return;
    __try {
        reinterpret_cast<PFN_BarUpdate>(exe + (after < before ? kBarHit : kBarSet))(actor, channel, after);
        ++g_barUpdates;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_barOk = 0;
        Log("world: telling the enemy HP bar crashed; turned off");
    }
}

// The actor's scale at `at` (kActorScaleY or kActorScaleW) for the packet (x 4096, at least 1; 0 = unreadable).
std::uint16_t ScaleBits(std::uintptr_t actor, std::uintptr_t at) {
    float y = ReadAt<float>(actor + at);
    if (!std::isfinite(y) || y <= 0.0f) return 0;
    return static_cast<std::uint16_t>((std::min)(65535.0f, (std::max)(1.0f, y * 4096.0f + 0.5f)));
}

// ---- Enemy tables (both sides): per room instance, by first sighting ----
struct LocalEnemy {
    std::uintptr_t actor;
    std::uint16_t netId;
    std::uint32_t objId;
    std::uint16_t serial;
    float spawn[3];
    std::uint64_t lastFrame;
    bool matched;          // census
    std::uint64_t firstFrame;
    std::uint16_t bound;   // friend: host netId it copies (0 = none)
    bool parked, killed;
    const char* killPending;  // friend: kill in this enemy's next update (never from the frame hook)
    bool killIsDeath;         // ... through the game's death (EXP, drops), else removed like a faded-out enemy
    bool vanished;            // removed without a death: hits on it are dropped until the game disposes of it
    std::uint64_t vanishedFrame;
    bool shutdownCalled;      // the game's shutdown start ran on it (FinishRemoval)
    std::uint64_t parkedFrame;
    int lastMotion;
    int traceMotion, traceAttempt;  // ENEMY_TRACE: last motion / blocked AI motion logged
    std::uint8_t traceCollision;
    Entry cached;          // host: state read right after the game's update (actor known valid then)
    bool cachedOk;
    std::uint16_t cachedScale;   // host: its height scale then, as sent (EnemySpawn::scaleY)
    std::uint16_t cachedScaleW;  // host: its whole-body scale then (EnemySpawn::scaleW)
    std::uint8_t cachedUnit[2];  // host: its unit arguments then (EnemySpawn::unit)
    std::uint64_t attachedAlone;  // friend: frame since ours is attached and the host's (in our samples) isn't, or 0
    bool attachedBoth;            // friend: ours is attached and our samples showed the host's attached too
    std::uint8_t hostTarget;      // friend: whom the host's enemy goes for (WorldSyncHostTargetOf)
    bool died;                    // host: our kill grant ran on it (WorldSyncHostKill): sent with HP 0 from then on
    bool boostKill;               // host: our kill grant's last attacker passed Experience Boost's check (TODO 3.21)
    std::uint8_t hostBoost;       // friend: the host's verdict on its kill: 0 not known, 1 no boost, 2 boost (TODO 3.21)
    float ahead[3];               // friend: the push drawn last frame, a fast steady enemy (PushAhead, TODO 1.340)
    bool pushing;                 // friend: PushAhead wanted one last frame
    std::uint16_t maker;          // host: the number of the enemy whose script made it (EnemySpawn::maker)
    EnemySpawn sentSpawn;         // host: the last one sent, and in how many more frames it goes
    int spawnLeft;
    float coastV[3];              // friend: its speed then, units per ms, for a frame past the newest sample
    bool stopHeld;                // friend: ours stands as the host's stopped one does (HoldAsHost, TODO 1.498)
    std::uint64_t killSince;      // friend: the frame killPending came
    bool killWaited;              // friend: killPending has waited (KillWaits; logged once)
    bool noLockOn;                // friend: we set the game's 'can't be locked on to' on it while parked
    bool sunk;                    // friend: parked, so its place is ours, far below (EndSunk)
    float kept[3];                // friend: the place it had before that
};
LocalEnemy g_enemies[64];
int g_enemyCount = 0;
std::uint16_t g_nextNetId = 1;
std::uint32_t g_updatesThisFrame = 0;

void ResetRoom(std::uint16_t key) {
    g_roomKey = key;
    ++g_epoch;
    g_enemyCount = 0;
    g_nextNetId = 1;
}

bool FillEntry(Entry& e, std::uintptr_t a, std::uint32_t objId, std::uint16_t netId, std::uint8_t kind);

// Host: a thing with no HP that has left (its fade at 0, taken off by exe+0x3B4700: +0x120 bit 28) stays in the game's
// actor list about 2 s more. It isn't sent, so the friend's goes with it (Oogie's bags, TODO 1.251). One with HP is: its
// kill or death still has to reach the friend.
bool LeftWithNoHp(std::uintptr_t a, const Entry& e) {
    std::uint32_t flags = 0;
    float fade = 1.0f;
    return g_host && e.hp < 0 && ReadAny(a + 0x120, &flags) && (flags & 0x10000000) && ReadAny(a + kActorFade, &fade) && fade <= 0.0f;
}

// Research (ENEMY_TRACE=1, both PCs): each enemy's motion and collision byte changes, and on the
// friend the motions its own AI asked for that the mirror blocked. For the Shadows that came back
// from underground unhittable on the friend's side (two-PC session 5).
bool g_trace = false;
bool g_claimLog = false;  // KH2COOP_CLAIM_LOG=1: LogClaimAttacker

void TraceEnemy(LocalEnemy& le) {
    int motion = ReadAt<std::int32_t>(le.actor + game::kActorMotion);
    std::uint8_t col = ReadAt<std::uint8_t>(le.actor + 0x18C);
    if (motion == le.traceMotion && col == le.traceCollision) return;
    const float* pos = reinterpret_cast<const float*>(le.actor + game::kActorEntity + game::kEntityPos);
    Log("trace: enemy #%u (obj 0x%X, serial %u%s) motion %d -> %d, collision 0x%02X -> 0x%02X, clock %.0f, pos (%.0f, "
        "%.0f, %.0f), hp %d", le.netId, le.objId, le.serial, le.bound ? ", bound" : "", le.traceMotion, motion,
        le.traceCollision, col, ReadAt<float>(le.actor + 0x19C), pos[0], pos[1], pos[2], Hp(le.actor));
    le.traceMotion = motion;
    le.traceCollision = col;
}

// The game reuses a removed actor's memory for the next one it makes, sometimes while our entry for the
// old one is still fresh (a dying enemy updates until it is disposed). Session 18b bench (TODO 1.41): the
// host's Shadow #4 (serial 79) died, group 244's new enemy got its address 1.4 s later and was sent as #4
// with the Shadow's object, serial and spawn spot; the friend spawned a Shadow from that record, copied
// the new enemy's motions onto it (T-pose) and crashed at exe+0x3C795C. So an address only keeps its
// entry while the object, the spawn serial and "alive" stay the same.
bool SameEnemy(const LocalEnemy& le, std::uintptr_t actor, const Entry& now, bool nowOk) {
    if (ObjId(actor) != le.objId || Serial(actor) != le.serial) return false;
    return !(le.cachedOk && nowOk && le.cached.hp <= 0 && now.hp > 0);
}
std::uint32_t g_reusedLogs = 0;

void UnitArgs(std::uintptr_t actor, std::uint32_t objId, std::uint8_t (&out)[2]) {
    for (int i = 0; i < 2; ++i) {
        const std::int32_t arg = NumberedCopy(objId) ? ReadAt<std::int32_t>(actor + game::kActorUnitArgs + 4 * (i + 1)) : 0;
        out[i] = arg > 0 && arg < 256 ? static_cast<std::uint8_t>(arg) : 0;
    }
}

LocalEnemy* LocalFor(std::uintptr_t actor);
void TrackEnemy(std::uintptr_t actor, bool byRequest = false) {
    for (int i = 0; i < g_enemyCount; ++i) {
        if (g_enemies[i].actor == actor) {
            LocalEnemy& le = g_enemies[i];
            Entry now;
            bool nowOk = FillEntry(now, actor, le.objId, le.netId, kKindEnemy);
            if (!SameEnemy(le, actor, now, nowOk)) {
                if (g_reusedLogs++ < 20)
                    Log("world: a new enemy %s (serial %u) took the memory of #%u %s (serial %u, HP %d); tracked as "
                        "a new one", Model(ObjId(actor)), Serial(actor), le.netId, Model(le.objId), le.serial,
                        le.cachedOk ? le.cached.hp : -1);
                g_enemies[i] = g_enemies[--g_enemyCount];
                break;
            }
            if (g_trace) TraceEnemy(le);
            le.lastFrame = g_frame;
            le.cached = now;
            le.cachedOk = nowOk && !LeftWithNoHp(actor, now);
            le.cachedScale = ScaleBits(actor, kActorScaleY), le.cachedScaleW = ScaleBits(actor, kActorScaleW);
            UnitArgs(actor, le.objId, le.cachedUnit);
            return;
        }
    }
    // A new one only by its team or type (Tracked keeps old ones), or by request (WorldSyncTrackNow, BindEnemies).
    if (g_enemyCount == 64 || (!byRequest && !Shared(actor))) return;
    LocalEnemy& e = g_enemies[g_enemyCount++];
    e = {actor, g_nextNetId++, ObjId(actor), Serial(actor), {}, g_frame, false, g_frame, 0, false, false, nullptr, false,
         false, 0, false, 0, -1, -1, -1, 0xFF, {}, false};
    std::memcpy(e.spawn, reinterpret_cast<const void*>(actor + game::kActorEntity + game::kEntityPos), sizeof(e.spawn));
    e.cachedOk = FillEntry(e.cached, actor, e.objId, e.netId, kKindEnemy);
    e.cachedScale = ScaleBits(actor, kActorScaleY), e.cachedScaleW = ScaleBits(actor, kActorScaleW);
    UnitArgs(actor, e.objId, e.cachedUnit);
    if (g_host)
        if (const LocalEnemy* by = LocalFor(WorldCensusMadeBy(actor))) e.maker = by->netId;
}

void AgeEnemies() {
    if (g_updatesThisFrame == 0) return;  // menu/pause: nothing updated, nothing gone
    for (int i = 0; i < g_enemyCount;) {
        if (g_frame - g_enemies[i].lastFrame > 30) {
            g_enemies[i] = g_enemies[--g_enemyCount];
        } else {
            ++i;
        }
    }
}

// ---- Friend side: what the host sent ----
struct Sample {
    std::uint32_t senderMs;
    Entry e;
    std::uint16_t scaleY;  // enemies: EnemySpawn::scaleY (0 = not known)
    std::uint16_t scaleW;  // enemies: EnemySpawn::scaleW (0 = not known)
};
struct Remote {
    std::uint8_t kind;
    std::uint16_t netId;
    std::uint32_t objId;
    std::uint16_t serial;  // enemies: spawn record serial (0 = none)
    std::uint8_t unit[2];  // enemies: EnemySpawn::unit
    std::uint16_t maker;   // enemies: EnemySpawn::maker
    std::uint16_t scaleY, scaleW;  // enemies: the newest EnemySpawn's
    float spawn[3];   // enemies
    Sample hist[16];  // by host time, newest last (16: late packets now fill it too, plan step 6b)
    int count;
    std::uint32_t lastSeq;
    std::uint64_t firstFrame;  // our frame when it first came
    std::uint8_t missed;       // the host's whole frames since its last sample (kMissingFrames)
};
Remote g_remote[64];
int g_remoteCount = 0;
std::uint32_t g_partsSeq = 0;  // the host frame whose parts g_partsGot holds (bit = part index)
std::uint64_t g_partsGot = 0;
int g_partsLast = -1;         // that frame's last part index, once it came
bool g_partsCounted = false;  // that frame already counted whole
std::uint32_t g_remoteFull = 0;  // host entities left out of a full g_remote
std::uint32_t g_removedMissed = 0, g_removedLossy = 0;  // g_remote entries dropped by each rule (kMissingFrames / ...Lossy)
std::uint16_t g_remoteRoom = 0xFFFF;
std::uint16_t g_remoteInstance = 0xFFFF;
bool g_remotePaused = false;
std::uint32_t g_lastPacketMs = 0;
std::uint32_t g_lastPacketSeq = 0;  // newest host packet applied (0 = none yet)
std::uint32_t g_lastPacketSenderMs = 0;  // its host clock time (parity sampler)
std::uint32_t g_latePackets = 0;
std::uint32_t g_lateKept = 0, g_lateInTime = 0, g_lateTooOld = 0;  // a late packet's samples (KeepLate)
std::uint32_t g_badSamples = 0;

// The TWTNW ship fight (0x12/0x16) plays past z 115,000; the old 100,000 limit froze its enemies on the
// friend's screen (two-PC run session 28, TODO 1.48).
bool SaneEntry(const Entry& e) {
    for (float v : e.pos)
        if (!std::isfinite(v) || std::fabs(v) > 1000000.0f) return false;
    return std::isfinite(e.angle) && std::fabs(e.angle) < 100.0f;
}

Remote* FindRemote(std::uint8_t kind, std::uint16_t netId) {
    for (int i = 0; i < g_remoteCount; ++i)
        if (g_remote[i].kind == kind && g_remote[i].netId == netId) return &g_remote[i];
    return nullptr;
}

// Interpolated pose of a remote entity at the playback time; false if none.
// The host's Limit plays the partner's part from the Limit's own set and puts him at (0, 0, 0) while he
// warps in and out (bench 2026-10-06: Auron at the origin at motions 253 and 257). He's attached to Sora then:
// where he's drawn is in his world matrix (bench 2026-10-13); both senders now send that (UseDrawnPlace), so
// this only holds a partner whose matrix also says (0, 0, 0).
// Not for other attached actors: there (0, 0, 0) can be the real place (bench 2026-10-14: Data Roxas's steal of the
// host's Sora is staged at the origin, both drawn there; holding the friend's Roxas left him 1076 away).
bool Warped(const Entry& e) {
    return (e.flags & kFlagOtherBank) && e.pos[0] == 0.0f && e.pos[1] == 0.0f && e.pos[2] == 0.0f;
}

// A Limit partner attached to its Sora (Warped) is drawn where its world matrix says (bench 2026-10-13: it starts on
// that Sora and moves with the Limit motion): send that place and facing instead, so the other game's companion,
// which isn't attached, shows up there. Still (0, 0, 0) = hidden: the receiver holds it where it was.
void UseDrawnPlace(Entry& e, std::uintptr_t a) {
    if (!Warped(e)) return;
    const float* m = reinterpret_cast<const float*>(a + kActorMatrix);
    std::memcpy(e.pos, m + 12, sizeof(e.pos));
    e.angle = std::atan2(-m[8], -m[10]);  // row 2 = (-sin, 0, -cos) of the facing
}

bool PoseAt(const Remote& r, std::uint32_t target, Entry& out) {
    if (r.count == 0) return false;
    const Sample* older = &r.hist[0];
    out = r.hist[r.count - 1].e;  // default: newest
    for (int i = r.count - 1; i >= 0; --i) {
        if (static_cast<std::int32_t>(target - r.hist[i].senderMs) >= 0) {
            older = &r.hist[i];
            if (i == r.count - 1) {
                out = older->e;
                return true;
            }
            const Sample& newer = r.hist[i + 1];
            if (Warped(older->e) || Warped(newer.e)) {  // no blending toward the origin
                out = Warped(older->e) ? newer.e : older->e;
                return true;
            }
            std::int32_t span = static_cast<std::int32_t>(newer.senderMs - older->senderMs);
            float t = span > 0 ? static_cast<float>(static_cast<std::int32_t>(target - older->senderMs)) / span : 1.0f;
            t = (std::min)(1.0f, (std::max)(0.0f, t));
            out = older->e;
            for (int k = 0; k < 3; ++k) out.pos[k] = older->e.pos[k] + (newer.e.pos[k] - older->e.pos[k]) * t;
            constexpr float kPi = 3.14159265f;
            float d = std::fmod(newer.e.angle - older->e.angle + 3 * kPi, 2 * kPi) - kPi;
            out.angle = older->e.angle + d * t;
            return true;
        }
    }
    out = r.hist[0].e;  // target older than everything we have
    return true;
}

// The sample shown at the playback time, for its height scale and motion clock (no blending: the host sends one
// every frame).
const Sample* SampleAt(const Remote& r, std::uint32_t target) {
    for (int i = r.count - 1; i >= 0; --i)
        if (static_cast<std::int32_t>(target - r.hist[i].senderMs) >= 0) return &r.hist[i];
    return r.count ? &r.hist[0] : nullptr;
}
std::uint32_t g_clockFixes = 0;
// The frame an actor's motion goes on from at its end, asked as the game does there (exe+0x3C6740: the motion object's
// vtable +0x30); its length or more = no loop, it stays at its end.
float LoopFrame(std::uintptr_t actor) {
    std::uintptr_t motion = 0, table = 0, ask = 0;
    if (!ReadAny(actor + game::kActorClip, &motion) || !motion || !ReadAny(motion, &table) || !InExe(table) ||
        !ReadAny(table + 0x30, &ask) || !InExe(ask))
        return 1e9f;
    return reinterpret_cast<float(__fastcall*)(std::uintptr_t)>(ask)(motion);
}
// The host's motion clock, when ours plays the same motion of its own set and has drifted (your pick: every
// enemy, only when off, so normal animations don't stutter; companions too, TODO 1.543). Not in a blend: the clock counts
// that first. Nor while only the host's world stands still (its save menu, a Talk's list): ours walk on the spot, and set
// back every 11 frames each walker played its step sound over and over (TODO 1.424). Measured around a loop's turn: there
// the two clocks are a frame apart at opposite ends, and a jump plays its last events twice or not at all.
void FollowClock(std::uintptr_t actor, std::uint32_t objId, std::uint16_t netId, const Entry& e, const Sample* s) {
    if (!s || g_remotePaused || s->e.motion != e.motion || (e.flags & kFlagOtherBank) || s->e.blend ||
        ReadAt<float>(actor + game::kActorMotionBlend) > 0.0f ||
        ReadAt<std::int32_t>(actor + game::kActorMotion) != static_cast<std::int32_t>(e.motion) ||
        ReadAt<std::uintptr_t>(actor + game::kActorMotionBank))
        return;
    const float ours = ReadAt<float>(actor + game::kActorMotionClock), theirs = s->e.clock;
    if (std::fabs(ours - theirs) <= kClockSlack) return;
    const float length = ReadAt<float>(actor + game::kActorMotionLength), back = LoopFrame(actor);
    const float early = (std::min)(ours, theirs), late = (std::max)(ours, theirs);
    if (back < length && early >= back && length - late + early - back <= kClockSlack) return;
    *reinterpret_cast<float*>(actor + game::kActorMotionClock) = theirs;
    if (g_clockFixes++ < 30)
        Log("world: ours#%u %s motion %u clock %.0f -> the host's %.0f (length %.0f, loops to %.0f)", netId, Model(objId), e.motion,
            ours, theirs, length, back < length ? back : -1.0f);
}
// shortcut: our copy attached while the host's says 'not attached' is held 30 frames for the host's attach to arrive
// (~100 ms behind on the bench); a delay past 0.5 s puts the host's place on it. Real state: the host's attach event
// with its playback time. TODO 8.11; 6.3.
constexpr std::uint64_t kAttachedAloneWait = 30;  // frames (see ApplyEnemy)
std::uint32_t g_attachedAloneHeld = 0;           // frames a copy's place was held for that

// ---- Friend side: mirrored companions ----
struct Mirror {
    std::uintptr_t actor;
    std::uint16_t netId;
    int lastMotion;
};
Mirror g_mirrors[2];
std::uint32_t g_mirrorWrites = 0, g_blockedDamage = 0;

Mirror* MirrorFor(std::uintptr_t actor) {
    for (auto& m : g_mirrors)
        if (m.actor && m.actor == actor) return &m;
    return nullptr;
}

// While the friend's own Limit runs, its game's companions are its own: the Limit drives the world's ally
// (Auron) next to the friend's Sora, so no mirroring, AI skip or motion block until it ends (user decision
// 2026-10-06: "local Limit"; the friend's hits still reach the host's enemies as claims). Before this, a
// friend's Bushido fought the mirror and left Auron invisible on the friend's screen (user test 23:14).
bool g_ownLimit = false;
bool g_partnerLimit = false;     // KH2COOP_PARTNER_LIMIT (TODO 1.57, see SendPartner)
// The companions our running Limit plays its partners' parts on, by party slot: one for most Limits, both for
// Trinity (Donald and Goofy; you, 2026-10-14: the host's Donald stayed with the host's Sora).
std::uintptr_t g_ourPartners[2] = {};
std::uint32_t g_partnerSent = 0;

void UpdateMirrors() {
    bool ownLimit = PuppetOurLimitRunning();
    if (ownLimit != g_ownLimit) {
        Log("world: our own Limit %s: companions %s", ownLimit ? "started" : "ended",
            ownLimit ? "run locally until it ends" : "follow the host's again");
        if (!ownLimit && (g_ourPartners[0] || g_ourPartners[1])) {
            Log("world: our Limit partners' poses sent to the host so far: %u", g_partnerSent);
            Header h{kMagic, kVersion, AvatarLinkBuild(), ++g_seq, AvatarLinkNowMs(), ReadAt<std::uint8_t>(ExeBase() + game::kNow),
                     ReadAt<std::uint8_t>(ExeBase() + game::kNow + 1), 0, 0, g_instance, 0, kLastPart};
            AvatarLinkSendReliable(&h, static_cast<int>(sizeof(h)));  // the end: the host's companion comes back
        }
        g_ownLimit = ownLimit;
        if (!ownLimit) g_ourPartners[0] = g_ourPartners[1] = 0;  // (a first motion can come before we see the start)
    }
    bool fresh = AvatarLinkNowMs() - g_lastPacketMs < 1000 && g_remoteRoom == RoomKey() && !ownLimit;
    for (int slot = 0; slot < 2; ++slot) {
        Mirror& m = g_mirrors[slot];
        std::uintptr_t actor = ReadAt<std::uintptr_t>(ExeBase() + game::kFriendSlots + 8 * slot);
        std::uintptr_t want = 0;
        std::uint16_t netId = 0;
        if (fresh && InExe(actor)) {
            std::uint32_t id = ObjId(actor);
            for (int i = 0; i < g_remoteCount; ++i) {
                if (g_remote[i].kind == kKindCompanion && g_remote[i].objId == id) {
                    want = actor;
                    netId = g_remote[i].netId;
                    break;
                }
            }
        }
        if (want != m.actor) {
            if (want)
                Log("world: mirroring our companion %s (slot %d) from the host's", Model(ObjId(want)), slot);
            else if (m.actor)
                Log("world: companion in slot %d released (%u writes so far)", slot, g_mirrorWrites);
            m = {want, netId, -1};
        }
    }
}

// A companion takes the other game's pose (pos, facing, motion; HP when writeHp).
void ApplyPose(std::uintptr_t a, const Entry& e, int& lastMotion, bool writeHp) {
    std::uintptr_t entity = a + game::kActorEntity;
    // A warp to the origin (see Warped) would hide him under the map on the friend's screen (user test
    // 2026-10-06 23:14): hold him where he was, idle, until he's back.
    bool otherBank = (e.flags & kFlagOtherBank) != 0;
    bool warped = Warped(e);
    auto* pos = reinterpret_cast<float*>(entity + game::kEntityPos);
    if (!warped) {
        pos[0] = e.pos[0];
        pos[1] = e.pos[1];
        pos[2] = e.pos[2];
    }
    *reinterpret_cast<float*>(entity + game::kEntityAngle) = e.angle;
    *reinterpret_cast<float*>(entity + game::kEntitySin) = std::sin(e.angle);
    *reinterpret_cast<float*>(entity + game::kEntityCos) = std::cos(e.angle);
    std::memset(reinterpret_cast<void*>(a + game::kActorVelocity), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void*>(a + game::kActorCarried), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void*>(a + game::kActorAccel), 0, 0x18);
    std::uint32_t motion = otherBank ? 0 : e.motion;  // the Limit's ids aren't in his own set: idle
    if (MotionMirrorKeeps(a, otherBank, static_cast<int>(e.motion))) {
        lastMotion = -1;  // the other game sent which file (motion_mirror.cpp); set ours again after it
    } else if (static_cast<int>(motion) != lastMotion && motion != 0xFFFFFFFF) {
        PuppetSetMotion(a, static_cast<int>(motion), lastMotion >= 0 && !otherBank ? e.blend : 0.0f);
        lastMotion = static_cast<int>(motion);
    }
    if (!writeHp) return;
    // Not on a KO'd one: companion_sync.cpp KOs it and gets it up the game's way from the host's status, which comes
    // sooner than this pose (played ~110 ms late): its last HP above 0 showed on the KO'd copy (bench 2026-10-21).
    if (ReadAt<std::uint32_t>(a + 0x9B8) & 4) return;
    std::uintptr_t stats = ReadAt<std::uintptr_t>(a + game::kActorStats);
    if (stats && e.hp > 0 && ReadAt<std::int32_t>(stats) != e.hp) *reinterpret_cast<std::int32_t*>(stats) = e.hp;
}

void ApplyMirror(Mirror& m) {
    Remote* r = FindRemote(kKindCompanion, m.netId);
    const std::uint32_t playback = AvatarLinkPlaybackSenderMs();
    Entry e;
    if (!r || !PoseAt(*r, playback, e)) return;
    // TODO 1.50: our own bike's script attaches Riku to it in our game too; he rides beside the host's Sora only.
    // shortcut: the host gone for good, he isn't put back on our bike; attach him again if a run shows it matters.
    if (WorldSyncOwnRide(AttachedTo(m.actor))) {
        GrabSyncDetach(m.actor);
        static int logged = 0;
        if (logged++ < 20)
            Log("world: our companion %s taken off our own ride: it rides with the host's Sora%s", Model(ObjId(m.actor)),
                AttachedTo(m.actor) ? ", STILL ON" : "");
    }
    float shift[3];
    if (!Warped(e) && StandInRidesAlong(m.actor, shift))
        for (int i = 0; i < 3; ++i) e.pos[i] += shift[i];
    ApplyPose(m.actor, e, m.lastMotion, true);
    FollowClock(m.actor, e.objId, m.netId, e, SampleAt(*r, playback));
    ++g_mirrorWrites;
}

// ---- The friend's Limit partner in the host's game (TODO 1.57) ----
// During the friend's own Limit its game runs its companions itself (UpdateMirrors) and the Limit plays the
// partner's part on one of them (on both for Trinity); the host's game had that companion go on following the host's
// Sora while the friend's copy played the Limit alone (two-PC run 2026-10-12, Mulan). Now the friend's game sends each
// partner's pose every frame while its Limit runs (a "KH2W" packet with that one companion entry each), and the host's
// companion with the same object id leaves our Sora for it: its AI and its own motions are held, it takes the friend's
// positions and the Limit motions motion_mirror.cpp plays on it, and it takes no damage, until the friend's Limit
// end comes (a reliable header with no entry) or our own Limit needs it. KH2COOP_PARTNER_LIMIT=0 turns it off.
struct Borrow {                   // host: our companion playing the friend's partner
    std::uintptr_t actor;
    std::uint32_t objId;
    Sample hist[8];               // newest last (the friend's clock)
    int count;
    std::uint32_t lastSeq, lastArrivalMs, writes;
    int lastMotion;
};
Borrow g_borrows[2];  // one per partner (Trinity has two)

Borrow* BorrowFor(std::uintptr_t actor) {
    for (Borrow& b : g_borrows)
        if (actor && b.actor == actor) return &b;
    return nullptr;
}
std::uint32_t g_partnerDamageDropped = 0, g_borrowRefusedLogs = 0;
std::uint32_t g_partnerEndSeq = 0;  // the friend's last Limit end: its pose packets up to this number are late
// Only for a friend's game that went quiet (crashed, the link down); its Limit end comes reliably. The old 400 ms
// released the actor mid-Limit on a lag spike (TODO 8.11; 6.3).
constexpr std::uint32_t kBorrowTimeoutMs = 5000;

std::uintptr_t CompanionWithId(std::uint32_t objId) {
    for (int slot = 0; slot < 2; ++slot) {
        std::uintptr_t a = ReadAt<std::uintptr_t>(ExeBase() + game::kFriendSlots + 8 * slot);
        if (InExe(a) && ObjId(a) == objId) return a;
    }
    return 0;
}

int CompanionSlot(std::uintptr_t actor) {
    for (int slot = 0; slot < 2; ++slot)
        if (actor && ReadAt<std::uintptr_t>(ExeBase() + game::kFriendSlots + 8 * slot) == actor) return slot;
    return -1;
}

bool OurLimitBusy() { return PuppetOurLimitRunning() || PuppetLimitCommand(); }

// Friend: a partner's pose, every frame while our Limit runs.
void SendPartner(std::uintptr_t partner) {
    int slot = CompanionSlot(partner);
    if (slot < 0) return;
    char buf[sizeof(Header) + sizeof(Entry)];
    auto* h = reinterpret_cast<Header*>(buf);
    auto* e = reinterpret_cast<Entry*>(buf + sizeof(Header));
    if (!FillEntry(*e, partner, ObjId(partner), static_cast<std::uint16_t>(slot + 1), kKindCompanion)) return;
    UseDrawnPlace(*e, partner);
    *h = {kMagic, kVersion, AvatarLinkBuild(), ++g_seq, AvatarLinkNowMs(),
          ReadAt<std::uint8_t>(ExeBase() + game::kNow), ReadAt<std::uint8_t>(ExeBase() + game::kNow + 1), 1, 1, g_instance, 0, kLastPart};
    AvatarLinkSendRaw(buf, static_cast<int>(sizeof(buf)));
    ++g_partnerSent;
}

void ReleaseBorrow(Borrow& b, const char* why) {
    if (!b.actor) return;
    Log("world: our companion %s is back with our Sora (%s; %u pose writes)", Model(b.objId), why, b.writes);
    b = {};
}

void ReleaseBorrows(const char* why) {
    for (Borrow& b : g_borrows) ReleaseBorrow(b, why);
}

// Host: a partner packet from the friend.
void OnPartnerPacket(const Header& h, const Entry& e) {
    if (!g_partnerLimit || !SaneEntry(e)) return;
    if (h.seq <= g_partnerEndSeq && h.seq + 600 > g_partnerEndSeq) return;  // sent before its Limit's end, came after
    if (static_cast<std::uint16_t>(h.world << 8 | h.room) != RoomKey()) return;
    if (OurLimitBusy()) {  // our own Limit has it
        if (g_borrowRefusedLogs++ < 5) Log("world: the friend's Limit partner %s not shown: our own Limit runs", Model(e.objId));
        return ReleaseBorrows("our own Limit started");
    }
    std::uintptr_t a = CompanionWithId(e.objId);
    if (!a) {
        if (g_borrowRefusedLogs++ < 5)
            Log("world: the friend's Limit partner %s not shown: no companion with that id here", Model(e.objId));
        return;
    }
    Borrow* b = nullptr;  // the borrow for this partner, else a free one
    for (Borrow& x : g_borrows)
        if (x.actor && x.objId == e.objId) b = &x;
    for (Borrow& x : g_borrows)
        if (!b && !x.actor) b = &x;
    if (!b) b = &g_borrows[0];
    if (a != b->actor) {
        ReleaseBorrow(*b, "another partner");
        b->actor = a;
        b->objId = e.objId;
        b->lastMotion = -1;
        Log("world: our companion %s plays the friend's Limit partner (its own AI held until the friend's Limit ends)",
            Model(e.objId));
    }
    b->lastArrivalMs = AvatarLinkNowMs();
    if (b->count && h.seq <= b->lastSeq) return;  // late
    if (b->count == 8) std::memmove(&b->hist[0], &b->hist[1], 7 * sizeof(Sample)), --b->count;
    b->hist[b->count++] = {h.senderMs, e, 0};
    b->lastSeq = h.seq;
}

void UpdateBorrows() {
    for (Borrow& b : g_borrows) {
        if (!b.actor) continue;
        if (AvatarLinkNowMs() - b.lastArrivalMs > kBorrowTimeoutMs)
            ReleaseBorrow(b, "no pose from the friend for 5 s: its Limit taken as ended");
        else if (OurLimitBusy()) ReleaseBorrow(b, "our own Limit started");
        else if (CompanionWithId(b.objId) != b.actor) ReleaseBorrow(b, "it left our party slots");
    }
}

void ApplyBorrow(Borrow& b) {
    Remote r{};
    r.count = b.count;
    std::memcpy(r.hist, b.hist, sizeof(b.hist));
    Entry e;
    if (!PoseAt(r, AvatarLinkPlaybackSenderMs(), e)) return;
    ApplyPose(b.actor, e, b.lastMotion, false);
    ++b.writes;
}

// ---- Friend side: enemy mirror ----
constexpr std::uint32_t kClaimMagic = 0x4532484B;  // "KH2E"
#pragma pack(push, 1)
struct Claim {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint16_t worldRoom;
    std::uint16_t netId;
    std::int32_t damage, react;
    std::uint8_t stat;  // the HP channel hit: 0 the main bar, 1 to 31 a boss part (TODO 1.277)
};
// A hit on an object with no stat block (TODO 1.201; Mickey's House's furniture, F600): the same claim, longer, with
// what the host's game needs to play the hit on its object (puppet.cpp PuppetPlayHit). Told apart by its size.
struct HitClaim {
    Claim c;
    std::uint32_t info;
    HitShape shape;
    std::uint8_t attack[0x30];  // the attack's record (00battle.bin's atkp entry: +2 its id, which scripts ask for)
    std::uint32_t frame;        // the friend's frame of the hit: the host keeps the gaps between them (HitDue)
    float revenge;              // the friend's own multiplier for the revenge its hits add (REVENGE_MULT, Q18)
    std::int32_t taken;         // the HP the friend's game took for it by its own rules: what it costs as HP only
    std::uint16_t instance;     // the host's room instance the friend's bindings are for
};
#pragma pack(pop)
// Friend: actors spawn_sync.cpp made for a host object with nothing of ours to bind to (WorldSyncMadeFor).
struct MadeFor {
    std::uintptr_t actor;
    std::uint16_t netId;
    std::uint32_t epoch;
};
MadeFor g_madeFor[32] = {};
int g_madeForNext = 0;

// The host object this actor of ours was made for, while that one is still alive in the host's game. Once it is gone
// (bench 2026-10-14: a card killed in the moment ours was made), ours is free for the next host object of its kind;
// kept for the dead one, it stayed parked and, counted as free, stopped every later card from being made.
std::uint16_t MadeForNetId(std::uintptr_t actor) {
    for (const MadeFor& m : g_madeFor) {
        if (m.actor != actor || m.epoch != g_epoch) continue;
        const Remote* r = FindRemote(kKindEnemy, m.netId);
        return r && r->count && r->hist[r->count - 1].e.hp != 0 ? m.netId : 0;
    }
    return 0;
}

// Ours made for this host object, listed or not, or 0. Still the same one: its entry goes when the game frees it
// (WorldSyncOnActorFree) and with the room (epoch).
std::uintptr_t MadeActor(std::uint16_t netId) {
    for (const MadeFor& m : g_madeFor)
        if (m.actor && m.netId == netId && m.epoch == g_epoch) return m.actor;
    return 0;
}

std::uint32_t g_claimsSent = 0, g_ownDamageDropped = 0, g_binds = 0, g_kills = 0, g_parks = 0, g_vanished = 0;
std::uint32_t g_ownDamageKept = 0;  // hits on our Sora counted here: no game has a copy of it (TODO 1.340)
std::uint64_t g_hostEmptySince = 0;

LocalEnemy* LocalFor(std::uintptr_t actor) {
    for (int i = 0; i < g_enemyCount; ++i)
        if (g_enemies[i].actor == actor) return &g_enemies[i];
    return nullptr;
}
// Once tracked, an actor stays one brain's until it's freed, whatever team its script gives it: a countered projectile
// turns team 1 to hurt its thrower (the steamboat's barrels, F_WI400 / 410 / 420). Dropped from the list 30 frames
// later, the friend's got its own brain back mid-flight and started its script over, and the host's entry bound to
// another barrel (your session, 2026-11-15). The same actor: same memory, same object id, updated within 30 frames.
bool Tracked(std::uintptr_t actor) {
    LocalEnemy* le = LocalFor(actor);
    return le && le->objId == ObjId(actor);
}
std::uint32_t g_targetLogs = 0;

bool HostFresh() { return AvatarLinkNowMs() - g_lastPacketMs < 1000 && g_remoteRoom == RoomKey(); }

// Friend: enemies and field objects that are a copy of the host's from birth (one brain): made by a script of one of
// our bound enemies (the Twin Lords' threads make their fire and ice objects in both games, and ours bind to the
// host's), or made by spawn_sync.cpp for a host object. Their brain is off from the start, so they never run their
// own script. Before (bench 2026-10-15 21:26, you watching): in the one frame before its bind, each fire object of ours
// started its own fire floor, hitbox and thread; nothing ended them (you counted 8 fire floors left on the friend's
// screen), and they kept the game from ever removing the object (its removal test exe+0x3DAC30 wants no script
// threads and no effect records). Once bound it is like any bound enemy; with nothing of the host's bound to it after
// 1 s its brain turns on, as for our other enemies with no match.
struct BornCopy {
    std::uintptr_t actor;
    std::uint32_t objId;
    std::uint64_t frame;
    const char* why;
};
BornCopy g_born[32] = {};
int g_bornNext = 0;
std::uint32_t g_bornCount = 0, g_bornLate = 0;
// shortcut: a newborn copy's brain waits 60 frames for the host's packets to bind it; past that it runs its own brain
// (counted as 'late'). Bench 2026-11-04 at 300 ms +-100: every real bind came within 0.1 s; the 'late' ones were
// extras the host never made (F437), hidden at once, their own brain letting them end and free themselves. Real
// state: the host's birth of that actor sent with its number. TODO 8.11; 6.3.
constexpr std::uint64_t kBornWait = 60;  // frames

void AddBorn(std::uintptr_t actor, const char* why) {
    BornCopy b = {actor, ObjId(actor), g_frame, why};
    if (!b.objId) return;
    ++g_bornCount;
    for (BornCopy& o : g_born)
        if (o.actor == actor) {
            o = b;  // the same memory made again
            return;
        }
    g_born[g_bornNext++ % 32] = b;
}

// Its brain waits: born a copy, an enemy or field object, not bound yet, within the wait.
bool BornWaits(std::uintptr_t actor) {
    for (BornCopy& b : g_born) {
        if (b.actor != actor || !actor) continue;
        if (ObjId(actor) != b.objId || !Shared(actor)) {
            b = {};
            return false;
        }
        if (g_frame - b.frame <= kBornWait) return true;
        if (++g_bornLate <= 20)
            Log("world: our %s (%s) has nothing of the host's bound to it after 1 s: its brain turns on",
                Model(b.objId), b.why);
        b = {};
        return false;
    }
    return false;
}

// Friend: a bound enemy that runs its own brain for now (shared_move.cpp: a boss's move both play; reaction_sync.cpp:
// our press of a field object's reaction command).
bool OwnBrain(std::uintptr_t actor) { return SharedMoveOwnBrain(actor) || ReactionSyncOwnBrain(actor); }

// Deaths are applied inside the enemy's own update (WorldSyncAfterUpdate), which
// only runs while our game is live. Two-PC test 23:45:12: a kill applied from
// the frame hook while the friend's game was still in the combat pause, then
// the pause closed and the game crashed in its task list (exe+0x14F6B8, freed
// node 0xEFACCAFE).
// death = the host's enemy died: ours dies too (EXP, drops). Otherwise it is only removed (TODO 1.37:
// two-PC test 2026-10-08, enemies that sank away on the host paid the friend EXP and drops each time).
void KillLocal(LocalEnemy& le, const char* why, bool death) {
    if (le.killed || le.killPending) return;
    le.killPending = why;
    le.killIsDeath = death;
    le.killSince = g_frame;
    le.killWaited = false;
}

constexpr std::uint32_t kShutdownBit = 0x10000000;  // +0x120: the game is taking it away

// A death (and a hit's reaction) runs the enemy's script labels: exe+0x410AF0 looks up "dead" in the table at
// *(actor+0x390+0x110) (exe+0x3CA700). That table seems to go with the root script thread +0x5B0: once the thread has
// ended (root+0x38 bit 1; freed later, filled 0xEFACCAFE) the lookup reads freed memory and crashed us at
// exe+0x3CA743, by the game's shutdown start (F403, bit 28) and once without it (F407, TODO 1.150). Null = safe.
std::uint32_t g_deathsHeld = 0;
const char* ScriptGone(std::uintptr_t actor, char* detail, int n) {
    std::uint32_t f120 = 0, rootFlags = 0, first = 0;
    std::uintptr_t root = 0, table = 0;
    const char* why = nullptr;
    if (!ReadAny(actor + 0x120, &f120) || !ReadAny(actor + 0x5B0, &root) || !ReadAny(actor + 0x390 + 0x110, &table) ||
        (root && !ReadAny(root + 0x38, &rootFlags)) || (table && !ReadAny(table, &first)))
        why = "its script couldn't be read";  // this test needs a failed read to count as one (F403)
    else if (f120 & kShutdownBit) why = "the game is taking it away";
    else if (!table) why = nullptr;
    else if (!root) why = "labels but no root script thread";
    else if (rootFlags & 2) why = "its root script thread has ended";
    else if (first == 0xEFACCAFE) why = "its script labels are freed memory";
    if (why)
        std::snprintf(detail, n, "+0x120 0x%X, root %p (+0x38 0x%X), labels %p (first 0x%X)", f120,
                      reinterpret_cast<void*>(root), rootFlags, reinterpret_cast<void*>(table), first);
    return why;
}

// Friend: the game's Talk task reads its NPC to its end: a removal waits for it (TODO 1.504). An enemy the host's RC
// killed can go on with its script, our Sora on it, and offer the next RC (Rising Sun, F1720): its death waits for the let
// go, so that offer works here as on a living one (TODO 1.492). Not a boss's: that starts its end in both games at once.
constexpr std::uint64_t kDeathWaitFrames = 1800;  // 30 s, as long as grab sync takes a hold for one
bool KillWaits(LocalEnemy& le) {
    if (le.killIsDeath) {
        const std::uintptr_t row = ReadAt<std::uintptr_t>(le.actor + game::kObjRow);
        const std::uint8_t type = InExe(row) ? ReadAt<std::uint8_t>(row + 4) : 0;  // 4 enemy, 0x15 large enemy
        const Remote* r = FindRemote(kKindEnemy, le.bound);                        // gone there: nothing goes on
        if ((type != 4 && type != 0x15) || !r || !r->count || g_frame - le.killSince > kDeathWaitFrames ||
            !ReactionSyncHoldsUs(le.bound, g_remoteInstance))
            return false;
    } else if (!ReactionSyncTalkHolds(le.actor)) {
        return false;
    }
    static int logs = 0;
    if (!le.killWaited && logs++ < 60)
        Log("world: ours#%u %s stays until %s (%s)", le.netId, Model(le.objId),
            le.killIsDeath ? "the host's lets our Sora go" : "our talk with it ends", le.killPending);
    return le.killWaited = true;
}

void ApplyPendingKill(LocalEnemy& le) {
    if (KillWaits(le)) return;
    const char* why = le.killPending;
    le.killPending = nullptr;
    if (le.killed) return;
    le.killed = true;
    if (!le.killIsDeath) {
        auto* fade = reinterpret_cast<float*>(le.actor + kActorFade);
        fade[0] = 0.0f;  // faded out
        fade[1] = 0.0f;  // no fade running
        *reinterpret_cast<std::uint32_t*>(le.actor + game::kActorFlags) |= game::kActorLeaving;
        le.vanished = true;
        le.vanishedFrame = g_frame;
        ++g_vanished;
        Log("world: ours#%u %s removed without a death (%s): no EXP, no drops", le.netId, Model(le.objId), why);
        return;
    }
    // Our game is already taking it away (our crowd's recycle, exe+0x3B4700 cleared its +0x390 list): a death now runs on
    // that list and crashed us at exe+0x3CA743 (bench 2026-10-30 23:08, TODO 1.146).
    char detail[160];
    if (const char* gone = ScriptGone(le.actor, detail, sizeof(detail))) {
        if (++g_deathsHeld <= 20)
            Log("world: ours#%u %s not killed (%s): %s; %s", le.netId, Model(le.objId), why, gone, detail);
        return;
    }
    // The host's enemy is dead, so no HP floor of a phase holds ours: with Shadow Stalker's min HP 46 the killing
    // damage stopped there and its script ran the next phase, not its death and finish effects (two PCs 18:12, F433).
    int floor = 0;
    if (std::uintptr_t stats = ReadAt<std::uintptr_t>(le.actor + game::kActorStats)) {
        floor = ReadAt<int>(stats + 8);
        if (floor > 0) *reinterpret_cast<int*>(stats + 8) = 0;
    }
    int hp = Hp(le.actor);
    if (hp > 0) PuppetApplyHp(le.actor, -hp, 0);  // the game's own death: animation, EXP, drops
    if (floor > 0) Log("world: ours#%u %s had min HP %d (its script's phase floor): set to 0 for the death", le.netId,
                       Model(le.objId), floor);
    ++g_kills;
    Log("world: ours#%u %s killed (%s)", le.netId, Model(le.objId), why);
}

// A removed one the game never takes away (bench 2026-10-18, the Land of Dragons swarm): its own script still runs,
// so the game's shutdown start never comes, and it keeps its weight in the factory's budget (VERIFIED_OFFSETS 'The
// actor factory's budget'); 11 of them left the friend's game room for 2 of the host's 13. 1.5 s after the removal,
// if it's still updated and the game hasn't begun taking it away (+0x120 bit 28), we run that start ourselves:
// exe+0x3B4700 stops its scripts and motion, gives the weight back and sets bit 28; the game disposes of it after.
constexpr std::uintptr_t kShutdownStart = 0x3B4700;
constexpr std::uint8_t kShutdownStartBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0x81, 0x20, 0x01, 0x00, 0x00};
constexpr std::uint64_t kShutdownWait = 90;         // frames after our removal
std::uint32_t g_shutdowns = 0;
bool g_shutdownOk = false;

void FinishRemoval(LocalEnemy& le) {
    if (!g_shutdownOk || !le.vanished || le.shutdownCalled || g_frame - le.vanishedFrame < kShutdownWait ||
        ReactionSyncTalkHolds(le.actor))
        return;
    le.shutdownCalled = true;
    if (ReadAt<std::uint32_t>(le.actor + 0x120) & kShutdownBit) return;  // the game is already on it
    float before = ReadAt<float>(ExeBase() + game::kBudgetUsed);
    std::uint32_t threads = ReadAt<std::uint32_t>(le.actor + 0x5B8);
    __try {
        reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(ExeBase() + kShutdownStart)(le.actor);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_shutdownOk = false;
        Log("world: the game's shutdown start on ours#%u %s failed (exception): off for this session", le.netId,
            Model(le.objId));
        return;
    }
    if (++g_shutdowns <= 30)
        Log("world: ours#%u %s still here %llu frames after its removal (script threads %u): the game's shutdown start "
            "(exe+0x3B4700), budget used %.0f -> %.0f", le.netId, Model(le.objId),
            static_cast<unsigned long long>(g_frame - le.vanishedFrame), threads, before,
            ReadAt<float>(ExeBase() + game::kBudgetUsed));
}

void UnbindAll(const char* why) {
    int n = 0;
    for (int k = 0; k < g_enemyCount; ++k) {
        LocalEnemy& le = g_enemies[k];
        if (le.bound && !le.killed) ++n;
        if (le.killPending && !le.killIsDeath && ReactionSyncTalkHolds(le.actor)) le.killPending = nullptr;  // ours now
        le.bound = 0;
        le.parked = false;
        le.firstFrame = g_frame;  // a fresh grace period before parking
    }
    if (n) Log("world: %d enemies unbound (%s)", n, why);
}

constexpr std::uint64_t kObjectParkGraceFrames = 30;  // your pick 2026-11-14: 0.5 s, field objects only

void BindEnemies() {
    if (!HostFresh() || g_remotePaused) return;  // a paused host (menu, Game Over, load) decides nothing
    int hostEnemies = 0;
    for (int i = 0; i < g_remoteCount; ++i) {
        const Remote& r = g_remote[i];
        if (r.kind != kKindEnemy || r.count == 0) continue;
        ++hostEnemies;
        // HP -1 = no stat block (field objects such as the ballroom's F_BB080): bound too, for one brain
        // (bench 2026-10-12: left unbound, the friend's own copy stayed parked out of sight all fight).
        int hp = r.hist[r.count - 1].e.hp;
        if (hp == 0) {
            static int hpLogs = 0;
            for (int k = 0; k < g_enemyCount && hpLogs < 20; ++k)
                if (MadeForNetId(g_enemies[k].actor) == r.netId && !g_enemies[k].bound) {
                    ++hpLogs;
                    Log("world: host#%u %s has HP %d: ours#%u made for it not bound", r.netId, Model(r.objId), hp,
                        g_enemies[k].netId);
                }
            continue;
        }
        bool taken = false;
        int takenBy = -1;
        for (int k = 0; k < g_enemyCount && !taken; ++k)
            if ((taken = g_enemies[k].bound == r.netId && !g_enemies[k].killed)) takenBy = k;
        if (taken) {
            static int takenLogs = 0;
            for (int k = 0; k < g_enemyCount && takenLogs < 20; ++k)
                if (MadeForNetId(g_enemies[k].actor) == r.netId && !g_enemies[k].bound && takenBy != k) {
                    ++takenLogs;
                    Log("world: host#%u %s already bound to ours#%u (killed %d), so ours#%u made for it stays unbound",
                        r.netId, Model(r.objId), g_enemies[takenBy].netId, g_enemies[takenBy].killed,
                        g_enemies[k].netId);
                }
            continue;
        }
        int best = -1;
        float bestD = 1e30f;
        // One we made for exactly this host object (spawn_sync.cpp) first.
        for (int k = 0; k < g_enemyCount; ++k) {
            const LocalEnemy& le = g_enemies[k];
            if (!le.bound && !le.killed && le.objId == r.objId && MadeForNetId(le.actor) == r.netId) best = k, bestD = 0;
        }
        // Same spawn record on both PCs (serial) next: exact, whatever the positions.
        for (int k = 0; k < g_enemyCount && r.serial && best < 0; ++k) {
            LocalEnemy& le = g_enemies[k];
            if (le.killed || le.objId != r.objId || le.serial != r.serial) continue;
            if (le.killPending && !le.killIsDeath && ReactionSyncTalkHolds(le.actor))  // the host has it again (1.504)
                le.killPending = nullptr, le.bound = 0;
            if (!le.bound) best = k, bestD = 0;
        }
        for (int k = 0; k < g_enemyCount && best < 0; ++k) {
            const LocalEnemy& le = g_enemies[k];
            if (le.bound || le.killed || le.objId != r.objId) continue;
            if (le.serial && r.serial) continue;  // both from spawn records but different ones: never the same enemy
            // NPCs only by serial: an event's own Olette (no serial) bound to the host's walking one played its motions
            // in a T-pose (bench 2026-11-01 15:42, the friend's train scene, TODO 1.163).
            if (IsNpc(le.actor)) continue;
            if (std::uint16_t made = MadeForNetId(le.actor); made && made != r.netId) continue;  // made for another
            float dx = le.spawn[0] - r.spawn[0], dy = le.spawn[1] - r.spawn[1], dz = le.spawn[2] - r.spawn[2];
            float d = dx * dx + dy * dy + dz * dz;
            if (d < bestD) bestD = d, best = k;
        }
        if (best < 0 && !IsCarrier(r.objId, r.serial) && g_enemyCount < 64) {
            // Ours of the same spawn record that our game doesn't list (not team 2 or 3 here, no NPC): the host's game
            // lists it, so it is one brain's from now. Port Royal's barrels: the host's turns team 3 at its throw
            // while ours rests, so the thrown one flew in the host's game only (TODO 1.225, F667). Found by the game's
            // own search of its actor list now; the same object, and not one we track already.
            // Or the one we made for it: a Mushroom's copies rest on the friendly team until its script changes it, so
            // each stayed unlisted and another was made every 5 s (TODO 1.462).
            std::uintptr_t a = r.serial ? SpawnSyncActorBySerial(r.serial) : 0;
            if (!a && Mushroom(r.objId)) a = MadeActor(r.netId);
            if (a && !LocalFor(a) && ObjId(a) == r.objId) {
                TrackEnemy(a, true);
                if (LocalEnemy* adopted = LocalFor(a)) {
                    best = static_cast<int>(adopted - g_enemies);
                    bestD = 0;
                    Log("world: ours %s (serial %u) listed for the host's #%u: our game didn't list it by its team",
                        Model(r.objId), r.serial, r.netId);
                }
            }
        }
        if (best < 0) {
            // Research: a host object we made one for that still has nothing bound (bench 2026-10-14, Luxord's cards).
            static std::uint16_t whyLogged[32];
            static int whyCount = 0;
            bool made = false, logged = false;
            for (int k = 0; k < g_enemyCount; ++k) made |= MadeForNetId(g_enemies[k].actor) == r.netId;
            for (int k = 0; k < whyCount; ++k) logged |= whyLogged[k] == r.netId;
            if (made && !logged && whyCount < 32) {
                whyLogged[whyCount++] = r.netId;
                for (int k = 0; k < g_enemyCount; ++k) {
                    const LocalEnemy& le = g_enemies[k];
                    if (MadeForNetId(le.actor) == r.netId)
                        Log("world: host#%u %s (HP %d) not bound to ours#%u made for it: bound %u, killed %d, object "
                            "0x%X / 0x%X", r.netId, Model(r.objId), hp, le.netId, le.bound, le.killed, le.objId, r.objId);
                }
            }
            continue;
        }
        LocalEnemy& le = g_enemies[best];
        le.bound = r.netId;
        le.parked = false;
        le.lastMotion = -1;
        std::fill(le.ahead, le.ahead + 3, 0.0f);
        le.pushing = false;
        ++g_binds;
        Log("world: host#%u %s bound to ours#%u (serial %u/%u, spawn spots %.0f apart)", r.netId, Model(r.objId),
            le.netId, r.serial, le.serial, std::sqrt(bestD));
    }
    // Host enemies that died or vanished: the local copy dies too.
    for (int k = 0; k < g_enemyCount; ++k) {
        LocalEnemy& le = g_enemies[k];
        if (!le.bound || le.killed) continue;
        Remote* r = FindRemote(kKindEnemy, le.bound);
        if (!r || r->count == 0)
            KillLocal(le, "the host's enemy is gone", false);
        else if (r->hist[r->count - 1].e.hp == 0 && !IsNpc(le.actor)) {  // an NPC at HP 0 is knocked out (Beast), not dead
            le.hostBoost = (r->hist[r->count - 1].e.flags & kFlagBoostKill) ? 2 : 1;  // TODO 3.21: for our kill grant
            KillLocal(le, "the host's enemy died", true);
        }
    }
    // Local enemies the host doesn't have: park them; once the host has none left, kill them.
    g_hostEmptySince = hostEnemies ? 0 : (g_hostEmptySince ? g_hostEmptySince : g_frame);
    for (int k = 0; k < g_enemyCount; ++k) {
        LocalEnemy& le = g_enemies[k];
        if (le.bound || le.killed || IsNpc(le.actor)) continue;  // an NPC with no host match is left as it is (1.163)
        if (!le.parked) {  // at once: its spawn animation must not show (test 23:4x)
            // A field object (F_...) waits half a second for the host's first: parked at once under lag, the scaffold
            // was gone for a frame and the friend's Sora, just spawned on it, fell (TODO 1.194, F549).
            const char* model = Model(le.objId);
            if (model && model[0] == 'F' && model[1] == '_' && g_frame - le.firstFrame < kObjectParkGraceFrames) continue;
            le.parked = true;
            le.parkedFrame = g_frame;
            ++g_parks;
            Log("world: ours#%u %s has no host match; parked out of sight", le.netId, Model(le.objId));
        }
        // The host may simply not have reached this spot yet (bench 23:55: the friend
        // spawned a group first; killing it after 2 s left nothing to bind to when
        // the host arrived). Keep it hidden 15 s, and only while the host has no enemies.
        if (le.parked && g_frame - le.parkedFrame > 900 && g_hostEmptySince && g_frame - g_hostEmptySince > 300)
            KillLocal(le, "extra; the host never had it", false);
    }
}

// ---- A boss part's HP (TODO 1.277) ----
// An enemy's sheet has 32 HP channels of 12 bytes: +0 now, +4 max, +8 its floor (OpenKH Enmp's 32 health values; the
// game's hit apply exe+0x3D3BA0 takes a hit from the channel in the hit's byte +0x25). Channel 0 is the main bar; a
// boss's parts are the others that have a max (Storm Rider's wing spikes: 1 and 2, F858). Each game kept its own:
// the friend's hits on a part never reached the host, whose script decides what a broken part does, and the host's
// breaks and refills never reached the friend's bars (F862, F864). Now they are the host's, as the main bar is: the
// friend's hit on a part is a claim with its channel, and the host sends every part's HP 10 times a second.
constexpr std::uint32_t kPartsMagic = 0x6832484B;  // "KH2h"
constexpr int kPartChannels = 32, kMaxPartItems = 48;
#pragma pack(push, 1)
struct PartItem {
    std::uint16_t netId;
    std::uint8_t stat;
    std::int32_t hp;
};
struct PartsHeader {
    std::uint32_t magic;
    std::uint32_t build;
    std::uint16_t worldRoom, instance;
    std::uint8_t count;
};
#pragma pack(pop)
PartItem g_partsOut[kMaxPartItems];  // host: this frame's list, read right after each enemy's update
int g_partsOutCount = 0;
std::uint64_t g_partsOutFrame = 0;
PartItem g_hostParts[kMaxPartItems];  // friend: the host's newest list
int g_hostPartCount = 0;
std::uint32_t g_hostPartsMs = 0;
std::uint32_t g_partWrites = 0, g_partClaims = 0;

// The channel's {now, max, floor} of an actor the game just updated, or null.
std::int32_t* PartOf(std::uintptr_t actor, int stat) {
    std::uintptr_t stats = ReadAt<std::uintptr_t>(actor + game::kActorStats);
    if (!stats || !Readable4(stats + 12 * stat) || !Readable4(stats + 12 * stat + 8)) return nullptr;
    return reinterpret_cast<std::int32_t*>(stats + 12 * stat);
}

// Host, right after the game updated this enemy (so it lives): its parts into this frame's list, every 6th frame.
void NoteParts(const LocalEnemy& le) {
    if (g_frame % 6) return;
    if (g_partsOutFrame != g_frame) g_partsOutFrame = g_frame, g_partsOutCount = 0;
    for (int stat = 1; stat < kPartChannels && g_partsOutCount < kMaxPartItems; ++stat)
        if (const std::int32_t* p = PartOf(le.actor, stat); p && p[1] > 0)
            g_partsOut[g_partsOutCount++] = {le.netId, static_cast<std::uint8_t>(stat), p[0]};
}

// Host, from the frame's send: the list of the frame whose updates just ran.
void SendParts() {
    if (!g_partsOutCount || g_partsOutFrame + 1 != g_frame) return;
    char buf[sizeof(PartsHeader) + sizeof(g_partsOut)];
    *reinterpret_cast<PartsHeader*>(buf) = {kPartsMagic, AvatarLinkBuild(), RoomKey(), g_instance,
                                             static_cast<std::uint8_t>(g_partsOutCount)};
    std::memcpy(buf + sizeof(PartsHeader), g_partsOut, g_partsOutCount * sizeof(PartItem));
    AvatarLinkSendRaw(buf, static_cast<int>(sizeof(PartsHeader) + g_partsOutCount * sizeof(PartItem)));
    g_partsOutCount = 0;
}

// Friend, from ApplyEnemy (our bound enemy, just updated): the host's HP for its parts, the bar told as for the main.
void ApplyHostParts(LocalEnemy& le) {
    if (!g_hostPartCount || AvatarLinkNowMs() - g_hostPartsMs > 1000) return;  // a stale list says nothing
    for (int i = 0; i < g_hostPartCount; ++i) {
        const PartItem& it = g_hostParts[i];
        if (it.netId != le.bound || !it.stat || it.stat >= kPartChannels) continue;
        std::int32_t* p = PartOf(le.actor, it.stat);
        if (!p || p[1] <= 0 || p[0] == it.hp) continue;
        int was = p[0];
        p[0] = it.hp;
        TellHpBar(le.actor, was, it.hp, it.stat);
        if (++g_partWrites <= 60)
            Log("world: ours#%u %s part %u HP %d -> the host's %d", le.netId, Model(le.objId), it.stat, was, it.hp);
    }
}

// Fast, steady host enemies (TODO 1.340, your pick 2026-12-03): drawn where the host's game has them now, as the other
// player's copy is (AvatarLinkPredictPush). A Light Cycle enemy riding beside our cycle there was drawn 200-300 units
// behind it here (F1079), out of our attack's reach after one hit. Past the newest sample (a late packet) it goes on at
// its last speed, up to kEnemyCoastMaxMs, as the copy does (PredictAhead; TODO 1.500).
constexpr std::int32_t kEnemyCoastMaxMs = 100;
std::uint32_t g_pushStarts = 0;

void PushAhead(LocalEnemy& le, const Remote& r, std::uint32_t playback, Entry& e) {
    const std::int32_t over = static_cast<std::int32_t>(playback - r.hist[r.count - 1].senderMs);
    const std::uint32_t at = over > 0 ? r.hist[r.count - 1].senderMs : playback;
    Entry now, back, mid;
    float want[3] = {}, v[3] = {}, speed = 0.0f, weight = 0.0f;
    // Not while a host script moves our Sora (a grab played here, or ours attached: a ride on a boss): our Sora is
    // placed from the host's samples at playback then, and a pushed enemy would leave it behind.
    std::uintptr_t ours = 0;
    const bool oursMoved =
        GrabSyncOurSoraHeld() || (ReadAny(ExeBase() + game::kListHead, &ours) && ours && AttachedTo(ours));
    if (over > 0 && le.pushing && !oursMoved) {
        // Its last speed, not one worked out from the newest sample: an uneven step there took all of this back at once.
        const float coast = static_cast<float>((std::min)(over, kEnemyCoastMaxMs));
        for (int i = 0; i < 3; ++i) e.pos[i] += le.ahead[i] + le.coastV[i] * coast;
        return;
    }
    if (!oursMoved && PoseAt(r, at, now) && PoseAt(r, at - kPredictSlopeMs, back) &&
        PoseAt(r, at - kPredictSlopeMs / 2, mid) && !Warped(now) && !Warped(back) && !Warped(mid)) {
        // Across the ground only: a fall pushed ahead would sink into the floor at its landing as the push eases out
        // (census bench: Shadow Stalker's F_BB050 at 4,500 units/s).
        back.pos[1] = mid.pos[1] = now.pos[1];
        const bool euler = ReadAt<std::uint32_t>(le.actor + game::kActorFlags) & game::kFlagTurnEuler;
        weight = AvatarLinkPredictPush(now.pos, back.pos, mid.pos, euler ? nullptr : &now.angle, want, v, &speed);
    }
    if (weight > 0.0f && !le.pushing && ++g_pushStarts <= 30)
        Log("world: ours#%u %s drawn ahead of its playback (moving %.0f units/s; push %.0f units)", le.netId,
            Model(le.objId), speed, std::sqrt(want[0] * want[0] + want[1] * want[1] + want[2] * want[2]));
    le.pushing = weight > 0.0f;
    AvatarLinkEasePush(le.ahead, want, v);
    for (int i = 0; i < 3; ++i) {
        le.coastV[i] = v[i] * weight;
        e.pos[i] += le.ahead[i];
    }
}

// Friend (TODO 1.498): while the host's enemy stands in a stop, ours does too, through the game's own stop: its motion,
// attacks and effects all hold. Before, ours played on and our clock check set it back 5 times a second (F1730). The
// record runs out by itself when we no longer renew it (unbound, the host gone).
constexpr std::uint8_t kAddStopBytes[] = {0x8B, 0x81, 0xB8, 0x09, 0x00, 0x00, 0xC1, 0xE8, 0x02, 0xA8,
                                          0x01, 0x75, 0x0C, 0x48, 0x81, 0xC1, 0x4C, 0x06, 0x00, 0x00};
constexpr int kStopOnly = 1;          // a Limit's own reason: it only stops (L2571), and until its end call: 0 frames left
constexpr float kStopFrames = 15.0f;  // above any one frame's step (6 at most)
std::uint32_t g_stopLogs = 0;

void HoldAsHost(LocalEnemy& le, bool stopped) {
    static const bool ok = !std::memcmp(reinterpret_cast<const void*>(ExeBase() + game::kAddStop), kAddStopBytes, sizeof(kAddStopBytes));
    const std::uintptr_t set = le.actor + game::kActorStopSet;
    float* ours = nullptr;
    bool room = false;
    for (std::uintptr_t rec = set + 4; rec < set + 4 + 4 * 8; rec += 8) {
        const std::int32_t reason = ReadAt<std::int32_t>(rec);
        if (!reason) room = true;
        if (reason == kStopOnly && ReadAt<float>(rec + 4) > 0.0f) ours = reinterpret_cast<float*>(rec + 4);
    }
    if (ours)
        *ours = stopped ? kStopFrames : 0.001f;  // over: gone at its next update
    else if (stopped && ok && room && !(ReadAt<std::uint16_t>(set) & 1))  // one our own game stopped already stays its own
        reinterpret_cast<void(__fastcall*)(std::uintptr_t, int, float)>(ExeBase() + game::kAddStop)(le.actor, kStopOnly, kStopFrames);
    if (stopped != le.stopHeld && g_stopLogs++ < 80)
        Log("world: ours#%u %s %s (TODO 1.498)", le.netId, Model(le.objId),
            stopped ? ok ? "stands still: the host's is stopped" : "NOT stopped as the host's: the game's stop differs" : "goes on: the host's stop is over");
    le.stopHeld = stopped;
}

// A parked enemy can't be locked on to: R1 takes the nearest enemy the game allows, some at any distance, so with Sephiroth
// away in a teleport the Client's lock-on went to a sphere hidden 5000 below the arena and stayed there (TODO 1.521).
void KeepParkedOffLockOn(LocalEnemy& le) {
    constexpr std::uint32_t kNoLockOn = 1u << 5;  // the game's own flag 5 (trap_obj_set_flag), read by exe+0x3BA260
    auto& flags = *reinterpret_cast<std::uint32_t*>(le.actor + game::kActorState);
    // Nor on one taken out without a death: it stays up to 90 frames, unseen (issue 12: Luxord's cards, TODO 1.557).
    const bool off = le.parked || ((le.killed || le.killPending) && !le.killIsDeath);
    if (off && !(flags & kNoLockOn))
        flags |= kNoLockOn, le.noLockOn = true;
    else if (!off && le.noLockOn)
        flags &= ~kNoLockOn, le.noLockOn = false;
}

// Where a parked enemy is held: y grows downward, so far below the room.
bool AtSunkPlace(const LocalEnemy& le, const float* pos) {
    return pos[0] == le.spawn[0] && pos[1] == le.spawn[1] + 5000.0f && pos[2] == le.spawn[2];
}

// No longer parked. One that hangs from another (Oogie in his container) has its offset from it as its place, and nothing
// writes that while the host's hangs too: parked for the frame before the host's word came, it stayed 5000 below until it was
// let go (TODO 1.530). One that hangs from nothing gets the host's place.
void EndSunk(LocalEnemy& le) {
    if (le.parked || !le.sunk) return;
    le.sunk = false;
    auto* pos = reinterpret_cast<float*>(le.actor + game::kActorEntity + game::kEntityPos);
    if (!AttachedTo(le.actor) || !AtSunkPlace(le, pos)) return;  // attached since the last hiding: the game set it
    std::copy(le.kept, le.kept + 3, pos);
    static int logged = 0;
    if (logged++ < 40)
        Log("world: ours#%u %s hangs from another: back in its place (%.0f, %.0f, %.0f) after its hiding", le.netId, Model(le.objId),
            pos[0], pos[1], pos[2]);
}

void ApplyEnemy(LocalEnemy& le) {
    std::uintptr_t entity = le.actor + game::kActorEntity;
    auto* pos = reinterpret_cast<float*>(entity + game::kEntityPos);
    if (le.parked) {
        if (!AtSunkPlace(le, pos)) std::copy(pos, pos + 3, le.kept);
        pos[0] = le.spawn[0];
        pos[1] = le.spawn[1] + 5000.0f;
        pos[2] = le.spawn[2];
        le.sunk = true;
        return;
    }
    Remote* r = FindRemote(kKindEnemy, le.bound);
    Entry e;
    std::uint32_t playback = AvatarLinkPlaybackSenderMs();
    if (!r || !PoseAt(*r, playback, e)) return;
    std::uint8_t target = (e.flags & kFlagOnFriend) ? 2 : (e.flags & kFlagOnHost) ? 1 : 0;
    if (target != le.hostTarget && g_targetLogs < 40) {
        ++g_targetLogs;
        Log("world: our copy of the host's enemy #%u now goes for %s (the host's pick)", le.bound,
            target == 2 ? "our Sora" : target == 1 ? "the host's copy" : "neither player");
    }
    le.hostTarget = target;
    HoldAsHost(le, !le.killed && (e.flags & kFlagStopped));
    if (const Sample* s = SampleAt(*r, playback)) {
        if (s->scaleY) *reinterpret_cast<float*>(le.actor + kActorScaleY) = s->scaleY / 4096.0f;
        if (s->scaleW) *reinterpret_cast<float*>(le.actor + kActorScaleW) = s->scaleW / 4096.0f;
    }
    // Attached in both games (e.g. grab sync's grab on our Sora): our attachment draws it from its parent's bone,
    // so writing the host's place and facing only bends it (you, 2026-10-14: Data Roxas turned to the right in the
    // clash). Attached only here: written as usual, so a copy left attached isn't stuck there, but not in its first
    // half second: grab sync runs the host's attach as soon as it comes, while our samples of the host's enemy are
    // about 100 ms behind and still say 'not attached'. The attach set our copy's place to (0, 0, 0), its offset from
    // the parent's bone; the host's place written there puts it far off (you, bench 2026-10-15 21:52:36: Data Roxas
    // not seen during his Keyblade steal on the friend's Sora, his offset left at (-1003, 0, -442)). A Limit partner
    // hidden at the origin by the host (Warped): keep it where it was.
    bool oursAttached = AttachedTo(le.actor) != 0;
    bool bothAttached = (e.flags & kFlagAttached) && oursAttached;
    bool aloneWait = false;
    // Attached in both, now only here: the host's came off, which a boss can do with no script call to send (Data Roxas,
    // F1522), and the host's place below, read as an offset from our Sora's bone, threw him far off (TODO 1.428).
    if (oursAttached && le.attachedBoth && !(e.flags & kFlagAttached)) {
        GrabSyncDetach(le.actor);
        oursAttached = AttachedTo(le.actor) != 0;
        static int logged = 0;
        if (logged++ < 40)
            Log("world: the host's enemy #%u came off what it was attached to: ours too%s", le.bound, oursAttached ? ", STILL ON" : "");
    }
    le.attachedBoth = bothAttached || (le.attachedBoth && oursAttached);
    if (oursAttached && !(e.flags & kFlagAttached)) {
        if (!le.attachedAlone) le.attachedAlone = g_frame;
        aloneWait = g_frame - le.attachedAlone < kAttachedAloneWait;
        if (aloneWait) ++g_attachedAloneHeld;
    } else {
        le.attachedAlone = 0;
    }
    if (!bothAttached && !aloneWait && !Warped(e)) {
        PushAhead(le, *r, playback, e);
        // Position and facing only: the velocity fields cleared on companions were
        // checked on party members; an enemy's layout past the shared part may differ.
        pos[0] = e.pos[0];
        pos[1] = e.pos[1];
        pos[2] = e.pos[2];
        *reinterpret_cast<float*>(entity + game::kEntityAngle) = e.angle;
        *reinterpret_cast<float*>(entity + game::kEntitySin) = std::sin(e.angle);
        *reinterpret_cast<float*>(entity + game::kEntityCos) = std::cos(e.angle);
    } else {  // attached or hidden: not written, so no push to ease out of later
        std::fill(le.ahead, le.ahead + 3, 0.0f);
        le.pushing = false;
    }
    if (!le.killed && static_cast<int>(e.motion) != le.lastMotion && e.motion != 0xFFFFFFFF) {
        PuppetSetMotion(le.actor, static_cast<int>(e.motion), le.lastMotion >= 0 && !(e.flags & kFlagOtherBank) ? e.blend : 0.0f);
        le.lastMotion = static_cast<int>(e.motion);
    }
    if (!le.killed) FollowClock(le.actor, le.objId, le.netId, e, SampleAt(*r, playback));
    std::uintptr_t stats = ReadAt<std::uintptr_t>(le.actor + game::kActorStats);
    if (!le.killed && stats && Readable4(stats) && e.hp > 0) {
        int before = ReadAt<std::int32_t>(stats);
        if (before != e.hp) {
            *reinterpret_cast<std::int32_t*>(stats) = e.hp;
            TellHpBar(le.actor, before, e.hp);
        }
    }
    if (!le.killed && le.bound) ApplyHostParts(le);
}

void SendClaim(std::uint16_t netId, int damage, int react, int stat = 0) {
    Claim c {kClaimMagic, kVersion, AvatarLinkBuild(), RoomKey(), netId, damage, react, static_cast<std::uint8_t>(stat)};
    AvatarLinkSendReliable(&c, sizeof(c));  // the link's 10 s give-up: a late hit still counts (room checked there)
    ++g_claimsSent;
}

// ---- Host side: claims from the friend ----
struct PendingClaim {
    std::uint16_t netId;
    std::int32_t damage, react;
    std::uint64_t frame;  // when it came: one whose enemy got no update since is dropped (kClaimFrames)
    bool hit;             // a HitClaim: for an object with no stat block, played as a hit
    std::uint32_t info;
    HitShape shape;
    std::uint8_t attack[0x30];
    std::uint64_t due;      // a HitClaim: our frame to play it at (HitDue)
    std::uint32_t runGap;   // its distance in the friend's frames from its run's first hit (the log)
    std::uint8_t stat;      // the HP channel: 0 the main bar, 1 to 31 a boss part
    float revenge;          // a HitClaim: the friend's revenge multiplier
    std::int32_t taken;     // a HitClaim on an enemy with HP: its cost when it takes HP only
    bool heard;             // the mission was told of it, or never is: a summon's or Limit partner's hit (TODO 1.497)
};
// A claim waits for its enemy's next update here; one whose enemy is gone (left, recycled) never got it and stayed, and
// at 32 every new claim was refused: the friend's hits did nothing from 23:27 on (two PCs 2026-10-30, the 1000 Heartless).
constexpr std::uint64_t kClaimFrames = 30;
PendingClaim g_claims[32];
int g_claimCount = 0;
std::uint32_t g_claimsApplied = 0, g_claimsStale = 0;
bool g_hitClaims = true;  // KH2COOP_HIT_CLAIMS=0: hits on objects with no stat block as before 1.201 (both PCs)
std::uint32_t g_hitClaimsSent = 0, g_hitClaimsPlayed = 0;
// TODO 1.277, docs/HIT_TELL_PLAN.md step 2 (your pick 2026-11-24): the friend's Sora's hit on an enemy with HP goes to
// the host whole, as its hits on objects with no stat block do, and is run there through the game's own hit handler
// (PlayEnemyHit); the copy's swing lands none on such an enemy. KH2COOP_PLAY_FRIEND_HITS=0: as before (both PCs).
bool g_playHits = true;
bool g_zeroRateTell = true;  // KH2COOP_ZERO_RATE_TELL (TODO 1.417)
bool g_testLoudHeld = false;       // KH2COOP_TEST_LOUD_HELD_HIT=1 (bench only): 1.397's played hits keep their reaction
bool g_playingHit = false;         // host: such a hit is running: its HP change is not the copy's own swing's
// Friend: the enemy whose running hit goes whole, and the hit, sent once the game's hit apply returned
// (WorldSyncClaimHitDone): compared only, and cleared there.
std::uintptr_t g_hitClaimFor = 0;
HitClaim g_hitClaimOut {};
// REVENGE_MULT in kh2coop_player.ini (your rulings 2026-11-24, Q18): for our own Sora's hits. The friend's goes to the
// host in each whole hit; in our own game puppet.cpp's ScaleOwnRevenge applies it.
float g_revengeMult = 1.0f;
constexpr float kRevengeMultMax = 10.0f;
std::uint32_t g_hitsPlayed = 0, g_hitsHpOnly = 0, g_hitsWhole = 0;
using PFN_RecordAttacker = void(__fastcall*)(std::uintptr_t, std::uintptr_t);

// TODO 1.40 (your decision 2026-10-13, option (a)): the friend's damage reaches the host's enemies only through its
// claims (KH2COOP_OWN_HITS_ONLY=1, default). Each hit's attacker comes from the game's RecordAttacker call for that
// hit (hook in aggro.cpp; it runs just before the HP change of the same hit). enemy+0xD38 alone can be stale: our
// ApplyClaims records the copy there after every claim, and that call is left out here.
bool g_ownHitsOnly = false;
bool g_recordingClaim = false;
std::uintptr_t g_recEnemy = 0, g_recAttacker = 0;

// This hit's attacker; *known = false when no RecordAttacker ran for this enemy since its last HP loss.
std::uintptr_t HitAttacker(std::uintptr_t enemy, bool* known) {
    *known = g_recEnemy && g_recEnemy == enemy;
    std::uintptr_t who = *known ? g_recAttacker : 0;
    g_recEnemy = 0;
    return who;
}

// The game's own rule (hit step exe+0x3D3BA0, class check +0xA8, base exe+0x3D2A20): an enemy whose flags
// (+0xD10 | +0xD14) & ~+0xD18 have bit 9 can't die; a hit that would take it to its min HP (stat +8) leaves min + 1.
// Final Xemnas's script sets it (trap_obj_pattern_enable(9)) to stay at 1 HP until his desperation move; the
// friend's claims skip that step and took him 1 -> 0 (two-PC run 2026-10-22, TODO 1.112). The lowest HP a claim
// may leave, or 0 when the game would let it die.
int KeptAliveHp(std::uintptr_t actor, int stat = 0) {
    if (!Readable4(actor + 0xD10) || !Readable4(actor + 0xD18)) return 0;
    std::uint32_t flags = (ReadAt<std::uint32_t>(actor + 0xD10) | ReadAt<std::uint32_t>(actor + 0xD14)) &
                          ~ReadAt<std::uint32_t>(actor + 0xD18);
    if (!(flags & (1u << 9))) return 0;
    std::uintptr_t stats = ReadAt<std::uintptr_t>(actor + game::kActorStats);
    if (!stats || !Readable4(stats + 12 * stat + 8)) return 0;
    return ReadAt<std::int32_t>(stats + 12 * stat + 8) + 1;
}

// The friend hit one of our boss's parts: taken from that part, and its scripts told as the game's hit handler tells
// them (a script that checks its parts in its damage callback: Storm Rider, F863). The channel's +8 is a floor only
// while the game keeps the enemy alive, as for the main bar: kept always, it left a spike at 1 HP (bench 2026-11-23).
void ApplyPartClaim(LocalEnemy& le, const PendingClaim& c) {
    const char* model = Model(le.objId);
    std::int32_t* p = PartOf(le.actor, c.stat);
    char detail[160];
    const char* gone = ScriptGone(le.actor, detail, sizeof(detail));
    int before = p ? p[0] : 0, keep = KeptAliveHp(le.actor, c.stat);
    int damage = (std::min)(c.damage, before);
    if (keep > 0 && before - damage < keep) damage = before > keep ? before - keep : 0;
    if (!p || p[1] <= 0 || damage <= 0 || gone) {
        if (++g_partClaims <= 60)
            Log("world: friend hit our#%u %s part %u for %d: dropped (%s)", le.netId, model, c.stat, c.damage,
                !p || p[1] <= 0 ? "it has no such part" : gone ? gone : "nothing left to take");
        return;
    }
    int after = PuppetApplyStat(le.actor, -damage, c.stat, c.react);
    if (std::uintptr_t copy = PuppetCloneActor()) {
        g_recordingClaim = true;
        reinterpret_cast<PFN_RecordAttacker>(ExeBase() + game::kRecordAttacker)(le.actor, copy);
        g_recordingClaim = false;
    }
    const std::uintptr_t actor = le.actor;
    bool told = PuppetTellScriptHit(actor, damage, c.stat);
    if (!c.heard) PuppetTellMissionHit(actor, damage, c.stat);
    if (++g_partClaims <= 60)
        Log("world: friend hit our#%u %s part %u for %d: HP %d -> %d; its scripts %s", le.netId, model, c.stat, c.damage,
            before, after, told ? "told" : "NOT told");
}

void ApplyClaims(LocalEnemy& le) {
    for (int i = 0; i < g_claimCount;) {
        if (g_claims[i].netId != le.netId) {
            ++i;
            continue;
        }
        if (g_claims[i].hit) {  // played from the frame hook (PlayHitClaims)
            ++i;
            continue;
        }
        if (g_claims[i].stat) {
            ApplyPartClaim(le, g_claims[i]);
            g_claims[i] = g_claims[--g_claimCount];
            continue;
        }
        int before = Hp(le.actor);
        // You, 2026-10-14: while a boss's script holds a player (a grab, Final Xemnas's laser barrage), the friend's
        // hits still count but can't kill it: in one-player play nobody can hit it then, and a kill in the first frame
        // of the barrage cut the move short and crashed our game in his laser call (bench 2026-10-14 11:32:01).
        int damage = g_claims[i].damage;
        bool spared = damage >= before && before > 0 && GrabSyncHoldsPlayer(le.actor);
        if (spared) {
            damage = before - 1;
            Log("world: friend hit our#%u %s for %d while it holds a player: %s", le.netId, Model(le.objId),
                g_claims[i].damage, damage > 0 ? "HP kept at 1" : "no damage (at 1 HP)");
        }
        // The game's rule: Mickey's hits leave a boss at 1 HP at least. The friend's Mickey hits arrive here as its
        // claims and took Shan-Yu's last HP (two-PC run 2026-10-22, TODO 1.109). While the friend's Mickey is out,
        // its claims keep a boss (model B_...) at 1 HP or more.
        const char* model = Model(le.objId);
        if (!spared && damage >= before && before > 0 && model && model[0] == 'B' && model[1] == '_' &&
            MickeyTheirsOut()) {
            damage = before - 1;
            Log("world: friend's Mickey hit our#%u %s for %d: %s (Mickey can't finish a boss)", le.netId, model,
                g_claims[i].damage, damage > 0 ? "HP kept at 1" : "no damage (at 1 HP)");
        }
        int keep = KeptAliveHp(le.actor);
        if (keep > 0 && before > 0 && before - damage < keep) {
            damage = before > keep ? before - keep : 0;
            Log("world: friend hit our#%u %s for %d while the game keeps it alive: %s", le.netId, model,
                g_claims[i].damage, damage > 0 ? "HP kept at its floor" : "no damage (at its floor)");
        }
        // The game is taking it away (the crowd's recycle, exe+0x3B4700 cleared its +0x390 list): a kill now runs its death
        // on that list and crashed us at exe+0x3CA743 (bench 2026-10-30 23:03, TODO 1.146).
        char detail[160];
        if (const char* gone = damage > 0 ? ScriptGone(le.actor, detail, sizeof(detail)) : nullptr) {
            if (++g_deathsHeld <= 20)
                Log("world: friend hit our#%u %s for %d dropped: %s; %s", le.netId, model, g_claims[i].damage, gone,
                    detail);
            damage = 0;
            g_claims[i].heard = true;  // no hit: nothing to tell the mission
        }
        // Not on one our kill grant paid already (a combo's second hit on a Mushroom's copy dying with HP left): the game
        // takes nothing from a dead one, our cache said 0, and SameEnemy took it for a new enemy: the friend made another
        // where the first had died (bench 2026-12-25, TODO 1.462).
        if (before > 0 && damage > 0 && !le.died) {
            int after = PuppetApplyHit(le.actor, damage, g_claims[i].react);
            // Sent from the cache, filled before the claims: the 1000th kill ends the crowd in this frame and its
            // fighter gets no later update, so the friend's copy never died (TODO 1.153).
            if (le.cachedOk) le.cached.hp = after;
            if (std::uintptr_t copy = PuppetCloneActor()) {
                g_recordingClaim = true;
                reinterpret_cast<PFN_RecordAttacker>(ExeBase() + game::kRecordAttacker)(le.actor, copy);
                g_recordingClaim = false;
            }
            ++g_claimsApplied;
            Log("world: friend hit our#%u %s for %d: HP %d -> %d", le.netId, Model(le.objId), g_claims[i].damage,
                before, after);
        }
        if (before > 0 && !le.died && !g_claims[i].heard) PuppetTellMissionHit(le.actor, damage, 0);  // TODO 1.497
        g_claims[i] = g_claims[--g_claimCount];
    }
}

// ---- Host side: build and send ----
// One entity, read on its own: a dying enemy's stat record can already be
// freed (bench 22:47:27: one dead Shadow made every packet throw for 11 s).
bool FillEntry(Entry& e, std::uintptr_t a, std::uint32_t objId, std::uint16_t netId, std::uint8_t kind) {
    __try {
        std::uintptr_t entity = a + game::kActorEntity;
        e.objId = objId;
        e.netId = netId;
        e.kind = kind;
        e.flags = (ReadAt<std::uint32_t>(entity + game::kEntityAirborne) ? kFlagAirborne : 0) |
                  (ReadAt<std::uintptr_t>(a + game::kActorMotionBank) ? kFlagOtherBank : 0);
        if (kind == kKindEnemy) {
            int target = AggroTargetOf(a);
            e.flags |= target == 1 ? kFlagOnHost : target == 2 ? kFlagOnFriend : 0;
            if (WorldCensusMadeInCallback(a)) e.flags |= kFlagCallbackMade;
            if (ReadAt<std::uint16_t>(a + game::kActorStopSet) & 1) e.flags |= kFlagStopped;
        }
        std::memcpy(e.pos, reinterpret_cast<const void*>(entity + game::kEntityPos), sizeof(e.pos));
        e.angle = ReadAt<float>(entity + game::kEntityAngle);
        e.motion = ReadAt<std::uint32_t>(a + game::kActorMotion);
        const float blend = ReadAt<float>(a + game::kActorMotionBlend);
        e.blend = blend > 0.0f && blend <= 255.0f ? static_cast<std::uint8_t>(blend) : 0;
        e.clock = ReadAt<float>(a + game::kActorMotionClock);
        // Attached (held, on a bone, a grab, a Limit partner): send where it is drawn, as UseDrawnPlace does for
        // the Limit partner, so a copy that isn't attached in the other game shows up there (you, 2026-10-14:
        // "animations in general get their correct position", held things floating away).
        if (AttachedTo(a)) {
            const float* m = reinterpret_cast<const float*>(a + kActorMatrix);
            e.flags |= kFlagAttached;
            std::memcpy(e.pos, m + 12, sizeof(e.pos));
            e.angle = std::atan2(-m[8], -m[10]);  // row 2 = (-sin, 0, -cos) of the facing
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    __try {
        e.hp = Hp(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        e.hp = -1;
    }
    return true;
}

std::uint32_t g_partsSent = 0, g_framesInParts = 0;  // frames that needed more than one part
int g_partsLastFrame = 0;

void SendWorld() {
    Entry companionsNow[2];
    int companions = 0;
    for (int slot = 0; slot < 2; ++slot) {
        std::uintptr_t a = ReadAt<std::uintptr_t>(ExeBase() + game::kFriendSlots + 8 * slot);
        if (InExe(a) && FillEntry(companionsNow[companions], a, ObjId(a), static_cast<std::uint16_t>(slot + 1), kKindCompanion)) {
            UseDrawnPlace(companionsNow[companions], a);  // our Limit's partner (your pick 2026-10-13: like the friend's, TODO 1.57)
            ++companions;
        }
    }
    LocalEnemy* sent[kMaxEntries];
    int enemies = 0;
    for (int i = 0; i < g_enemyCount && enemies < kMaxEntries; ++i)
        if (g_enemies[i].cachedOk) sent[enemies++] = &g_enemies[i];
    // Companions go in the first part; then as many enemies (entry, and its spawn when it goes) as fit in each part.
    std::uint32_t seq = ++g_seq;
    std::uint32_t nowMs = AvatarLinkNowMs();
    std::uint8_t world = ReadAt<std::uint8_t>(ExeBase() + game::kNow), room = ReadAt<std::uint8_t>(ExeBase() + game::kNow + 1);
    std::uint8_t flags = static_cast<std::uint8_t>(g_updatesThisFrame == 0 ? kPaused : 0);
    int next = 0;
    for (int part = 0;; ++part) {
        char buf[kMaxPartBytes];
        const int c = part == 0 ? companions : 0;
        auto* h = reinterpret_cast<Header*>(buf);
        auto* entries = reinterpret_cast<Entry*>(buf + sizeof(Header));
        EnemySpawn spawns[kMaxEntries];
        int n = c, s = 0, bytes = static_cast<int>(sizeof(Header) + c * sizeof(Entry));
        for (int k = 0; k < c; ++k) entries[k] = companionsNow[k];
        for (; next < enemies; ++next) {
            LocalEnemy& le = *sent[next];
            EnemySpawn now{};
            std::memcpy(now.pos, le.spawn, sizeof(now.pos));
            now.serial = le.serial;
            now.scaleY = le.cachedScale, now.scaleW = le.cachedScaleW;
            std::memcpy(now.unit, le.cachedUnit, sizeof(le.cachedUnit));
            now.maker = le.maker;
            if (std::memcmp(&now, &le.sentSpawn, sizeof(now)) != 0) le.sentSpawn = now, le.spawnLeft = kSpawnRepeats;
            const bool with = le.spawnLeft > 0 || (seq + le.netId) % kSpawnEvery == 0;
            const int size = static_cast<int>(sizeof(Entry) + (with ? sizeof(EnemySpawn) : 0));
            if (n && bytes + size > g_partBytes) break;  // the next part takes it
            bytes += size;
            Entry& e = entries[n++];
            e = le.cached;  // captured right after the game updated it; never re-read here
            if (le.died) e.hp = 0;  // a script's kill with HP left dies in the friend's game too (1.285)
            if (le.boostKill) e.flags |= kFlagBoostKill;  // TODO 3.21
            if (!with) continue;
            e.kind |= kKindSpawn;
            spawns[s++] = now;
            if (le.spawnLeft) --le.spawnLeft;
        }
        std::memcpy(buf + sizeof(Header) + n * sizeof(Entry), spawns, s * sizeof(EnemySpawn));
        bool last = next >= enemies;
        *h = {kMagic, kVersion, AvatarLinkBuild(), seq, nowMs, world, room, static_cast<std::uint8_t>(n),
              static_cast<std::uint8_t>(c), g_instance, flags,
              static_cast<std::uint8_t>((part & 0x7F) | (last ? kLastPart : 0))};
        AvatarLinkSendRaw(buf, bytes);
        ++g_partsSent;
        if (last) {
            if (part > 0) ++g_framesInParts;
            g_partsLastFrame = part + 1;
            break;
        }
    }
}

// ---- Census log (friend side, every 10 s) ----
void LogCensus() {
    int hostEnemies = 0, matched = 0;
    for (int i = 0; i < g_remoteCount; ++i) hostEnemies += g_remote[i].kind == kKindEnemy;
    for (int i = 0; i < g_enemyCount; ++i) g_enemies[i].matched = false;
    char unmatched[512] = {};
    int len = 0;
    for (int i = 0; i < g_remoteCount; ++i) {
        const Remote& r = g_remote[i];
        if (r.kind != kKindEnemy) continue;
        int best = -1;
        float bestD = 60.0f * 60.0f;
        for (int k = 0; k < g_enemyCount; ++k) {
            const LocalEnemy& le = g_enemies[k];
            if (le.matched || le.objId != r.objId) continue;
            float dx = le.spawn[0] - r.spawn[0], dy = le.spawn[1] - r.spawn[1], dz = le.spawn[2] - r.spawn[2];
            float d = dx * dx + dy * dy + dz * dz;
            if (d < bestD) bestD = d, best = k;
        }
        if (best >= 0) {
            g_enemies[best].matched = true;
            ++matched;
        } else if (len < 400) {
            len += std::snprintf(unmatched + len, sizeof(unmatched) - len, " host#%u %s@(%.0f,%.0f,%.0f)", r.netId,
                                 Model(r.objId), r.spawn[0], r.spawn[1], r.spawn[2]);
        }
    }
    for (int k = 0; k < g_enemyCount && len < 400; ++k)
        if (!g_enemies[k].matched)
            len += std::snprintf(unmatched + len, sizeof(unmatched) - len, " ours#%u %s@(%.0f,%.0f,%.0f)",
                                 g_enemies[k].netId, Model(g_enemies[k].objId), g_enemies[k].spawn[0],
                                 g_enemies[k].spawn[1], g_enemies[k].spawn[2]);
    if (hostEnemies == 0 && g_enemyCount == 0) return;
    Log("world: enemies host %d, ours %d, matched %d (same object, spawn within 60)%s%s", hostEnemies, g_enemyCount,
        matched, len ? "; unmatched:" : "", unmatched);
}

// One brain (world_mirror.cpp), friend, with the census every 10 s: how many of our enemies copy the host's, and
// which ones still think for themselves and why (several enemies at once, you 2026-10-13: "keep substantial logs").
void LogOneBrain() {
    int alive = 0, off = 0, len = 0;
    char own[400] = {};
    for (int k = 0; k < g_enemyCount; ++k) {
        const LocalEnemy& le = g_enemies[k];
        if (le.killed || le.vanished) continue;
        ++alive;
        if (le.bound) {
            ++off;
            continue;
        }
        if (len < 340)
            len += std::snprintf(own + len, sizeof(own) - len, " ours#%u %s (%s)", le.netId, Model(le.objId),
                                 le.parked ? "no host match, parked" : "not bound yet");
    }
    if (alive)
        Log("world mirror: one brain: %d of our %d enemies copy the host's (their brain off)%s%s", off, alive,
            len ? "; thinking on their own:" : "", own);
    // Research (session 36, Twin Lords): removed copies the game hasn't disposed of. Its removal test for them
    // (exe+0x3DAC30, Ghidra) wants no script threads (+0x5B8), no effect records (+0x80 / +0x98) and nothing playing
    // in the slot at +0xBB4 (its +0x14).
    static int lingerLogs = 0;
    for (int k = 0; k < g_enemyCount && lingerLogs < 80; ++k) {
        const LocalEnemy& le = g_enemies[k];
        if (!le.vanished || g_frame - le.lastFrame > 2) continue;
        std::uint32_t threads = 0, f120 = 0, slotPlaying = 0;
        std::uintptr_t root = 0, fx0 = 0, fxNewest = 0, slot = 0;
        __try {
            threads = ReadAt<std::uint32_t>(le.actor + 0x5B8);
            root = ReadAt<std::uintptr_t>(le.actor + 0x5B0);
            fx0 = ReadAt<std::uintptr_t>(le.actor + 0x80);
            fxNewest = ReadAt<std::uintptr_t>(le.actor + 0x98);
            f120 = ReadAt<std::uint32_t>(le.actor + 0x120);
            slot = DecodeHandle(ReadAt<std::uint32_t>(le.actor + 0xBB4));
            if (slot) slotPlaying = ReadAt<std::uint32_t>(slot + 0x14);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            continue;
        }
        // The records (newest first; record +0x40 the effect, +0x48 its entry with the effect id at +2, +0x58 age,
        // +0x70 flags, +0x74 the next one's handle): effect flags +0xC (0x10000 killed, 0xEFACCAFE freed) and part +0x30.
        char recs[200] = {};
        int len = 0;
        __try {
            std::uintptr_t r = fxNewest;
            for (int i = 0; r && i < 4 && len < 160; ++i) {
                std::uintptr_t fx = ReadAt<std::uintptr_t>(r + 0x40), entry = ReadAt<std::uintptr_t>(r + 0x48);
                len += std::snprintf(recs + len, sizeof(recs) - len, " [id %d age %.0f flags 0x%X fx 0x%X part %s]",
                                     entry ? ReadAt<std::uint16_t>(entry + 2) : -1, ReadAt<float>(r + 0x58),
                                     ReadAt<std::uint32_t>(r + 0x70), fx ? ReadAt<std::uint32_t>(fx + 0xC) : 0,
                                     fx && ReadAt<std::uintptr_t>(fx + 0x30) ? "yes" : "no");
                r = DecodeHandle(ReadAt<std::uint32_t>(r + 0x74));
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        ++lingerLogs;
        Log("world: ours#%u %s removed but still here: script threads %u (root %s), effect records %s/%s, slot %s "
            "(playing 0x%X), +0x120 0x%X;%s", le.netId, Model(le.objId), threads, root ? "yes" : "no", fx0 ? "yes" : "no",
            fxNewest ? "yes" : "no", slot ? "yes" : "no", slotPlaying, f120, recs);
    }
}

// ---- Parity sampler (KH2COOP_PARITY=1 on both PCs; tools/parity_compare.py compares the two logs) ----
// Every 250 ms (KH2COOP_PARITY_MS) of the host's clock, one line with the state each tracked enemy's own update
// left: on the host at that time, on the friend when its playback shows that time (AvatarLinkPlaybackSenderMs),
// so a host line and a friend line with the same t describe the same moment of the host's game. On the friend,
// position, motion and HP of a bound enemy are written by the mirror, so they only show it was applied; collision,
// flags, fade, attack patterns and script threads are what each game's own scripts (with one brain: the host's
// replayed calls) left. Entry fields: id = the host's enemy number (friend: the host enemy it copies, 0 = none),
// obj model, ser spawn serial, hp, pos, mot motion (bank = from another file), col +0x18C, cl the 8 bytes at
// +0x5A8 (collision switch at +0x5AC), f120 +0x120, f9b8 +0x9B8, fade +0xA08, pat +0xD10, thr +0x5B8 script
// threads, f8c8 +0x8C8 (bit 6: a Shadow's puddle form, trap_obj_shadow_move_start / end), sy the height scale
// +0x34 (a mirrored field since 2026-10-13); friend only: ours = its own number, st = b bound, p parked, k killed, v vanished, s brain skipped.
int g_parityMs = 0;  // 0 = off
int g_parityDump = 0;  // KH2COOP_PARITY_DUMP=N (research): every N-th sample also logs each enemy's whole actor
std::uint32_t g_parityTick = 0;
bool g_parityArmed = false;
std::uint32_t g_parityT = 0;  // friend: the host time its playback showed for this sample
char g_parityBuf[12288];
int g_parityLen = 0, g_parityCount = 0, g_parityDropped = 0;

int ParityHookEntry(std::uintptr_t actor);  // below, with the motion-set trace

void ParityAdd(const LocalEnemy& le) {
    if (g_parityLen > static_cast<int>(sizeof(g_parityBuf)) - 400) {
        ++g_parityDropped;
        return;
    }
    if (!g_host && g_parityCount == 0) g_parityT = AvatarLinkPlaybackSenderMs();  // the pose just applied
    std::uintptr_t a = le.actor;
    char st[8] = "-";
    if (!g_host) {
        int n = 0;
        if (le.bound) st[n++] = 'b';
        if (le.parked) st[n++] = 'p';
        if (le.killed) st[n++] = 'k';
        if (le.vanished) st[n++] = 'v';
        if (WorldSyncSkipsBrain(a)) st[n++] = 's';
        st[n ? n : 1] = 0;
    }
    __try {
        std::uintptr_t row = ReadAt<std::uintptr_t>(a + game::kObjRow);
        const char* model = InExe(row) ? reinterpret_cast<const char*>(row + 8) : "?";
        const float* pos = reinterpret_cast<const float*>(a + game::kActorEntity + game::kEntityPos);
        char* out = g_parityBuf + g_parityLen;
        int space = static_cast<int>(sizeof(g_parityBuf)) - g_parityLen;
        int w = std::snprintf(out, space,
                              " ; id=%u obj=%.15s ser=%u hp=%d pos=%.0f,%.0f,%.0f mot=%d bank=%d col=%02X cl=%016llX "
                              "f120=%X f9b8=%X fade=%.2f pat=%X thr=%u f8c8=%X sy=%.3f",
                              g_host ? le.netId : le.bound, model, le.serial, Hp(a), pos[0], pos[1], pos[2],
                              ReadAt<std::int32_t>(a + game::kActorMotion), ReadAt<std::uintptr_t>(a + game::kActorMotionBank) ? 1 : 0,
                              ReadAt<std::uint8_t>(a + 0x18C), static_cast<unsigned long long>(ReadAt<std::uint64_t>(a + 0x5A8)),
                              ReadAt<std::uint32_t>(a + 0x120), ReadAt<std::uint32_t>(a + game::kActorFlags),
                              ReadAt<float>(a + kActorFade), ReadAt<std::uint32_t>(a + 0xD10), ReadAt<std::uint32_t>(a + 0x5B8),
                              ReadAt<std::uint32_t>(a + 0x8C8), ReadAt<float>(a + kActorScaleY));
        if (w > 0 && w < space) {  // where it is drawn (world matrix row 3) and what it is attached to (+0x6A0)
            const float* m = reinterpret_cast<const float*>(a + kActorMatrix);
            std::uintptr_t parent = DecodeHandle(ReadAt<std::uint32_t>(a + 0x6A0));
            char att[40] = "-";
            if (parent) {
                std::uintptr_t prow = ReadAt<std::uintptr_t>(parent + game::kObjRow);
                std::snprintf(att, sizeof(att), "%.15s/%u/%X", InExe(prow) ? reinterpret_cast<const char*>(prow + 8) : "?",
                              ReadAt<std::uint16_t>(a + 0x6A4), ReadAt<std::uint16_t>(a + 0x6A6));
            }
            int w2 = std::snprintf(out + w, space - w, " drw=%.0f,%.0f,%.0f att=%s", m[12], m[13], m[14], att);
            if (w2 > 0 && w + w2 < space) w += w2;
        }
        if (w > 0 && w < space) {  // motion-set sync step 0: hooked entry, clip source, length (TODO 1.63)
            const int hk = ParityHookEntry(a);
            int w2 = std::snprintf(out + w, space - w, " hk=%d src=%c len=%.1f", hk, PuppetClipSource(a, hk),
                                   PuppetMotionLength(a));
            if (w2 > 0 && w + w2 < space) w += w2;
        }
        if (w > 0 && w < space && !g_host) {
            int w2 = std::snprintf(out + w, space - w, " ours=%u st=%s", le.netId, st);
            if (w2 > 0 && w + w2 < space) w += w2;
        }
        if (w > 0 && w < space) {
            g_parityLen += w;
            ++g_parityCount;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_parityBuf[g_parityLen] = 0;
        ++g_parityDropped;
    }
    if (g_parityDump && g_parityTick % g_parityDump == 0) {  // which field makes a friend's Shadow look flat (TODO 1.2)
        static char hex[0xD50 * 2 + 1];
        __try {
            const auto* b = reinterpret_cast<const std::uint8_t*>(a);
            for (int i = 0; i < 0xD50; ++i) std::snprintf(hex + 2 * i, 3, "%02X", b[i]);
            Log("parity-dump: %c t=%u id=%u at=%llX %s", g_host ? 'H' : 'F', g_host ? AvatarLinkNowMs() : g_parityT,
                g_host ? le.netId : le.bound, static_cast<unsigned long long>(a - ExeBase()), hex);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
}

// After an actor's update (and on the friend, after the mirror wrote it), while a sample is open.
void ParitySample(std::uintptr_t actor) {
    if (!g_parityArmed) return;
    if (const LocalEnemy* le = LocalFor(actor)) ParityAdd(*le);
}

// The sample opened last frame: every actor has updated since. One line, then open the next one when the clock
// reaches the next step.
void ParityFrame() {
    if (g_parityArmed) {
        g_parityArmed = false;
        float sp[3] = {};
        int sm = -1;
        std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
        if (sora) {
            std::memcpy(sp, reinterpret_cast<const void*>(sora + game::kActorEntity + game::kEntityPos), sizeof(sp));
            sm = ReadAt<std::int32_t>(sora + game::kActorMotion);
        }
        // The camera, for one that stands still in play (TODO 1.446): its mode, lock-on, a shot running, what it follows
        // (S our Sora, - nothing, else another actor), its eye.
        const std::uintptr_t cam = ExeBase() + game::kCameraMode - 0x48, follows = ReadExe<std::uintptr_t>(game::kCameraTarget);
        char view[72];
        std::snprintf(view, sizeof(view), "cam=%d/%u/%d/%c eye=%.0f,%.0f,%.0f", ReadAt<std::int32_t>(cam + 0x48),
                      ReadAt<std::uint8_t>(cam + 0x43), ReadExe<std::int32_t>(game::kViewMode), !follows ? '-' : follows == sora ? 'S' : '?',
                      ReadAt<float>(cam + 0x18), ReadAt<float>(cam + 0x1C), ReadAt<float>(cam + 0x20));
        if (g_host)  // t = the time this frame's packet (seq) carries these states with
            Log("parity: H t=%u room=%04X inst=%u seq=%u upd=%u sora=%.0f,%.0f,%.0f,%d %s n=%d drop=%d%s",
                AvatarLinkNowMs(), RoomKey(), g_instance, g_seq + 1, g_updatesThisFrame, sp[0], sp[1], sp[2], sm, view,
                g_parityCount, g_parityDropped, g_parityBuf);
        else
            Log("parity: F t=%u room=%04X hroom=%04X hinst=%u seq=%u lead=%d upd=%u sora=%.0f,%.0f,%.0f,%d %s n=%d drop=%d%s",
                g_parityT, RoomKey(), g_remoteRoom, g_remoteInstance, g_lastPacketSeq,
                static_cast<int>(g_lastPacketSenderMs - g_parityT), g_updatesThisFrame, sp[0], sp[1], sp[2], sm,
                view, g_parityCount, g_parityDropped, g_parityBuf);
    }
    std::uint32_t t = g_host ? AvatarLinkNowMs() : AvatarLinkPlaybackSenderMs();
    if (!t || t / g_parityMs == g_parityTick) return;
    g_parityTick = t / g_parityMs;
    g_parityArmed = true;
    g_parityT = t;
    g_parityLen = 0;
    g_parityCount = 0;
    g_parityDropped = 0;
    g_parityBuf[0] = 0;
}

// ---- Motion-set sync step 0 (TODO 1.63, 1.343): logs only, while the parity sampler is on ----
// Per traced actor (tracked enemies, both companions and their weapon in slot 0): a line when its hooked set changes
// (F1028), then whether the motion playing changes with the same id (does a hook show without a new motion? L2175);
// for companions and weapons also each change of motion, clip source, bank or script hold while one of them is on.
// Rows hold addresses only to compare them (found again by address and object id, cleared at a room change).
struct SetTrace {
    std::uintptr_t actor = 0, hooked = 0, clipAtHook = 0;
    std::uint32_t objId = 0;
    int entry = -1, motion = -1, motionAtHook = -1;
    char src = '?';
    bool bank = false, held = false;
    std::uint64_t hookFrame = 0;  // 0: no hook change waiting for its clip
};
constexpr int kSetTraces = 96;
constexpr std::uint32_t kSetTraceCap = 600, kSetTraceStateCap = 1500;
constexpr std::uint64_t kHookWaitFrames = 600;
SetTrace g_setTraces[kSetTraces];
std::uint32_t g_setTraceEpoch = 0, g_setTraceLogs = 0, g_setTraceStateLogs = 0;

SetTrace* SetTraceFor(std::uintptr_t actor, std::uint32_t objId) {
    if (g_setTraceEpoch != g_epoch) {
        for (SetTrace& t : g_setTraces) t = SetTrace{};
        g_setTraceEpoch = g_epoch;
    }
    SetTrace* free = nullptr;
    for (SetTrace& t : g_setTraces) {
        if (t.actor == actor && t.objId == objId) return &t;
        if (!t.actor && !free) free = &t;
    }
    if (free) {
        free->actor = actor;
        free->objId = objId;
    }
    return free;  // full: not traced
}

void TraceMotionSet(std::uintptr_t actor, const char* role, bool states) {
    const std::uint32_t objId = ObjId(actor);
    SetTrace* t = objId ? SetTraceFor(actor, objId) : nullptr;
    std::uintptr_t hooked = 0, clip = 0, bank = 0;
    std::int32_t motion = -1;
    if (!t || !ReadAny(actor + game::kActorHookedSet, &hooked) || !ReadAny(actor + game::kActorClip, &clip) ||
        !ReadAny(actor + game::kActorMotion, &motion) || !ReadAny(actor + game::kActorMotionBank, &bank))
        return;
    const std::uint32_t now = g_host ? AvatarLinkNowMs() : AvatarLinkPlaybackSenderMs();
    if (hooked != t->hooked) {
        std::uint16_t type = 0;
        const int entry = hooked ? PuppetHookedEntry(actor, t->entry, &type) : -1;
        if (g_setTraceLogs < kSetTraceCap) {
            ++g_setTraceLogs;
            Log("motion set: %s %s hook %d -> %d (type %u) at t=%u, motion %d from '%c', length %.1f", role,
                Model(objId), t->entry, entry, type, now, motion, PuppetClipSource(actor, entry),
                PuppetMotionLength(actor));
        }
        t->hooked = hooked;
        t->entry = entry;
        t->clipAtHook = clip;
        t->motionAtHook = motion;
        t->hookFrame = g_frame ? g_frame : 1;
    } else if (t->hookFrame) {
        const std::uint64_t frames = g_frame - t->hookFrame;
        const char* what = motion != t->motionAtHook ? "a new motion"
                           : clip != t->clipAtHook   ? "the same motion's clip changed"
                           : frames >= kHookWaitFrames ? "nothing"
                                                       : nullptr;
        if (what) {
            if (g_setTraceLogs < kSetTraceCap) {
                ++g_setTraceLogs;
                Log("motion set: %s %s after its hook change: %s after %llu frames (motion %d from '%c')", role,
                    Model(objId), what, static_cast<unsigned long long>(frames), motion,
                    PuppetClipSource(actor, t->entry));
            }
            t->hookFrame = 0;
        }
    }
    if (!states) return;
    const bool held = std::strcmp(role, "companion") == 0 && HeldByScript(actor);
    const char src = PuppetClipSource(actor, t->entry);
    const bool changed = motion != t->motion || src != t->src || (bank != 0) != t->bank || held != t->held;
    const bool on = t->entry != -1 || bank || held || t->bank || t->held;
    if (changed && on && g_setTraceStateLogs < kSetTraceStateCap) {
        ++g_setTraceStateLogs;
        Log("motion set: %s %s t=%u motion %d hk=%d src=%c bank=%d held=%d len=%.1f", role, Model(objId), now, motion,
            t->entry, src, bank ? 1 : 0, held ? 1 : 0, PuppetMotionLength(actor));
    }
    t->motion = motion;
    t->src = src;
    t->bank = bank != 0;
    t->held = held;
}

// The hooked entry for the parity line: the trace's, else looked up now (-1 none, -2 not an entry of its own set).
int ParityHookEntry(std::uintptr_t actor) {
    std::uintptr_t hooked = 0;
    if (!ReadAny(actor + game::kActorHookedSet, &hooked) || !hooked) return -1;
    const std::uint32_t objId = ObjId(actor);
    for (const SetTrace& t : g_setTraces)
        if (t.actor == actor && t.objId == objId && t.hooked == hooked) return t.entry;
    std::uint16_t type = 0;
    return PuppetHookedEntry(actor, -1, &type);
}

// Debug (tools/debug_cmd.py bosshp, automated tests): every boss (model name B_...) gets this HP as it next
// updates, for 1 s; each boss once.
int g_debugBossHp = -1;
std::uint64_t g_debugBossUntil = 0;
std::uintptr_t g_debugBossDone[8];
int g_debugBossDoneCount = 0;

void DebugBossHp(std::uintptr_t actor) {
    if (g_frame > g_debugBossUntil) {
        Log("world: debug boss HP %d: %d boss(es) set", g_debugBossHp, g_debugBossDoneCount);
        g_debugBossHp = -1;
        return;
    }
    if (ReadAt<std::uint32_t>(actor + game::kActorTeam) != 2 || g_debugBossDoneCount == 8) return;
    for (int i = 0; i < g_debugBossDoneCount; ++i)
        if (g_debugBossDone[i] == actor) return;
    const char* model = Model(ObjId(actor));
    if (model[0] != 'B' || model[1] != '_') return;
    std::uintptr_t stats = ReadAt<std::uintptr_t>(actor + game::kActorStats);
    if (!stats || !Readable4(stats + 4)) return;
    auto channel = reinterpret_cast<std::int32_t*>(stats);  // current, max
    int before = channel[0];
    channel[0] = g_debugBossHp < channel[1] ? g_debugBossHp : channel[1];
    g_debugBossDone[g_debugBossDoneCount++] = actor;
    Log("world: debug boss HP: %s (exe+0x%llX) %d -> %d of %d", model,
        static_cast<unsigned long long>(actor - ExeBase()), before, channel[0], channel[1]);
}

}  // namespace

void WorldSyncDebugBossHp(int hp) {
    g_debugBossHp = hp;
    g_debugBossUntil = g_frame + 60;
    g_debugBossDoneCount = 0;
    Log("world: debug boss HP %d asked for", hp);
}

const char* WorldSyncScriptGone(std::uintptr_t actor) {
    char detail[160];
    return ScriptGone(actor, detail, sizeof(detail));
}

void WorldSyncInit(bool host) {
    g_on = EnvInt("KH2COOP_WORLD_SYNC", 1) == 1;
    g_host = host;
    g_trace = g_on && EnvInt("KH2COOP_ENEMY_TRACE", 0) == 1;
    g_partBytes = (std::max)(200, (std::min)(kMaxPartBytes, EnvInt("KH2COOP_WORLD_PART_BYTES", kMaxPartBytes)));
    g_claimLog = g_on && EnvInt("KH2COOP_CLAIM_LOG", 0) == 1;
    g_ownCarriers = g_on && EnvInt("KH2COOP_OWN_CARRIERS", 1) == 1;
    g_hitClaims = EnvInt("KH2COOP_HIT_CLAIMS", 1) == 1;
    g_ownHitsOnly = g_on && EnvInt("KH2COOP_OWN_HITS_ONLY", 1) == 1;
    g_playHits = EnvInt("KH2COOP_PLAY_FRIEND_HITS", 1) == 1;
    g_zeroRateTell = EnvInt("KH2COOP_ZERO_RATE_TELL", 1) == 1;
    if (host && !g_zeroRateTell)
        Log("world: TEST setting KH2COOP_ZERO_RATE_TELL=0: a friend's zero-rate hit isn't told to the boss's scripts "
            "(TODO 1.417's forced case)");
    g_testLoudHeld = EnvInt("KH2COOP_TEST_LOUD_HELD_HIT", 0) == 1;
    if (g_testLoudHeld) Log("world: TEST (KH2COOP_TEST_LOUD_HELD_HIT=1): a friend's hit during a hold of our Sora keeps its reaction");
    char mult[32];
    if (EnvStr("KH2COOP_REVENGE_MULT", mult, sizeof(mult))) {
        for (char* p = mult; *p; ++p)
            if (*p == ',') *p = '.';  // 1,2 as 1.2
        char* end = mult;
        float m = std::strtof(mult, &end);
        g_revengeMult = end != mult && m >= 0.0f ? (std::min)(m, kRevengeMultMax) : 1.0f;  // not a number: 1
    }
    if (g_on)
        Log("world sync: the friend's Sora's hits on enemies with HP are %s; the revenge our own Sora's hits add is "
            "x%.2f (REVENGE_MULT in kh2coop_player.ini)",
            WorldSyncPlaysFriendHits() ? "played whole in the host's game, and the copy's swing lands none there"
                                       : "HP claims, as before (PLAY_FRIEND_HITS, HIT_CLAIMS or OWN_HITS_ONLY is off)",
            g_revengeMult);
    g_shutdownOk = g_on && !host && EnvInt("KH2COOP_FINISH_REMOVAL", 1) == 1 &&
                   std::memcmp(reinterpret_cast<const void*>(ExeBase() + kShutdownStart), kShutdownStartBytes,
                               sizeof(kShutdownStartBytes)) == 0;
    if (g_on && !host)
        Log("world sync: removed enemies still here after %llu frames get the game's shutdown start: %s",
            static_cast<unsigned long long>(kShutdownWait),
            g_shutdownOk ? "on" : EnvInt("KH2COOP_FINISH_REMOVAL", 1) == 1 ? "off (bytes differ)" : "off (FINISH_REMOVAL=0)");
    if (g_ownHitsOnly)
        Log("world sync: the friend's damage counts only through its claims (%s)",
            host ? "hits by the friend's Sora copy take no HP here" : "only hits by our own Sora, summon and Limit are sent");
    g_partnerLimit = g_on && EnvInt("KH2COOP_PARTNER_LIMIT", 1) == 1;
    if (g_on)
        Log("world sync: the friend's Limit partner %s", !g_partnerLimit ? "not shown in the host's game (PARTNER_LIMIT=0)"
                                                         : host ? "played by our companion with its id while the friend's Limit runs"
                                                                : "sent to the host while our Limit runs");
    if (g_on && EnvInt("KH2COOP_PARITY", 0) == 1) {
        g_parityMs = (std::max)(50, EnvInt("KH2COOP_PARITY_MS", 250));
        g_parityDump = (std::max)(0, EnvInt("KH2COOP_PARITY_DUMP", 0));
        Log("world sync: parity sampler on, every %d ms of the host's clock (tools/parity_compare.py)", g_parityMs);
    }
    if (g_on) {
        Log("world sync: on (%s)", host ? "host: sending companions and enemies"
                                        : "friend: mirroring companions, enemy census");
        SpawnSyncInit(host);
        WorldMirrorInit(host);
        ReactionSyncInit(host);
        GrabSyncInit(host);
        SharedMoveInit(host);
        LimitSyncInit(host);
        CompanionSyncInit(host);
        GearShareInit(host);
        MissionSyncInit(host);
    }
}

// The entry's EnemySpawn if it brought one (`spawns` moves on to the next), else null; its kind is then a plain one.
const EnemySpawn* TakeSpawn(Entry& e, const EnemySpawn*& spawns) {
    if (!(e.kind & kKindSpawn)) return nullptr;
    e.kind = static_cast<std::uint8_t>(e.kind & ~kKindSpawn);
    return spawns++;
}

// A late host packet (older than one applied, see below): each sample goes into its entity's history at its host time,
// for the playback to use if that time is still to come (plan step 6b: at 300,100,10 about half the packets came late
// and were dropped whole). It changes nothing else: no room, pause, new or forgotten entity, spawn record.
void KeepLate(const Header& h, const Entry* entries, const EnemySpawn* spawns) {
    if (static_cast<std::uint16_t>(h.world << 8 | h.room) != g_remoteRoom || h.instance != g_remoteInstance ||
        (h.flags & kPaused))
        return;
    std::uint32_t playback = AvatarLinkPlaybackSenderMs();
    constexpr int kHist = static_cast<int>(sizeof(Remote::hist) / sizeof(Sample));
    for (int i = 0; i < h.count; ++i) {
        Entry e;
        std::memcpy(&e, &entries[i], sizeof(e));
        const EnemySpawn* spawn = TakeSpawn(e, spawns);
        Remote* r = SaneEntry(e) ? FindRemote(e.kind, e.netId) : nullptr;
        if (!r || r->objId != e.objId || r->count == 0) continue;
        int at = r->count;
        while (at > 0 && static_cast<std::int32_t>(r->hist[at - 1].senderMs - h.senderMs) > 0) --at;
        if (at > 0 && r->hist[at - 1].senderMs == h.senderMs) continue;  // that frame's sample is here already
        if (at == 0 && r->count == kHist) {
            ++g_lateTooOld;
            continue;
        }
        if (r->count == kHist) {  // the oldest goes
            std::memmove(&r->hist[0], &r->hist[1], (at - 1) * sizeof(Sample));
            --at;
        } else {
            std::memmove(&r->hist[at + 1], &r->hist[at], (r->count - at) * sizeof(Sample));
            ++r->count;
        }
        r->hist[at] = {h.senderMs, e, spawn ? spawn->scaleY : r->scaleY, spawn ? spawn->scaleW : r->scaleW};
        if ((at > 0 && static_cast<std::int32_t>(r->hist[at].senderMs - r->hist[at - 1].senderMs) <= 0) ||
            (at + 1 < r->count && static_cast<std::int32_t>(r->hist[at + 1].senderMs - r->hist[at].senderMs) <= 0))
            Log("world: BUG late sample out of time order (netId %u, slot %d of %d)", e.netId, at, r->count);
        if (h.seq > r->lastSeq) r->lastSeq = h.seq;  // still reported by the host then (a part of a newer frame lost)
        ++g_lateKept;
        if (static_cast<std::int32_t>(h.senderMs - playback) >= 0) ++g_lateInTime;
    }
}

void WorldSyncOnPacket(const char* buf, int n) {
    if (!g_on || n < static_cast<int>(sizeof(Header))) return;
    Header h;
    std::memcpy(&h, buf, sizeof(h));
    if (h.version != kVersion || h.build != AvatarLinkBuild()) return;  // the link already warns about builds
    if (g_host) {  // from the friend: only its Limit partner's pose (TODO 1.57), and its Limit's end
        if (h.count == 0 && n == static_cast<int>(sizeof(Header))) {
            g_partnerEndSeq = h.seq;
            ReleaseBorrows("the friend's Limit ended");
        } else if (h.count == 1 && h.companions == 1 && n == static_cast<int>(sizeof(Header) + sizeof(Entry))) {
            Entry e;
            std::memcpy(&e, buf + sizeof(Header), sizeof(e));
            OnPartnerPacket(h, e);
        }
        return;
    }
    if (n < static_cast<int>(sizeof(Header) + h.count * sizeof(Entry))) return;
    const auto* entries = reinterpret_cast<const Entry*>(buf + sizeof(Header));
    const auto* spawns = reinterpret_cast<const EnemySpawn*>(buf + sizeof(Header) + h.count * sizeof(Entry));
    int brought = 0;
    for (int i = 0; i < h.count; ++i) brought += (entries[i].kind & kKindSpawn) != 0;
    if (n != static_cast<int>(sizeof(Header) + h.count * sizeof(Entry) + brought * sizeof(EnemySpawn))) return;
    // Packets can arrive out of order (Wi-Fi; the network simulator's jitter). A late one is older than what we
    // already have: only its samples are kept (KeepLate). Applied whole, it would flip the room back and drop every
    // entity whose newest sample is newer than it (the loop at the end), and the bosses bound to those would be
    // removed for good (bench 2026-10-12 11:24, NET_SIM=150,30,2: the friend's two Final Xemnas removed 0.1 s after
    // binding, 'the host's enemy is gone'; the friend fought nothing). A big jump back = the host restarted.
    // The parts of one frame share its seq: only an older seq is late.
    if (g_lastPacketSeq && h.seq < g_lastPacketSeq && h.seq + 600 > g_lastPacketSeq) {
        if (g_latePackets++ < 5) Log("world: a late host packet (seq %u, newest %u): its samples kept by time", h.seq, g_lastPacketSeq);
        KeepLate(h, entries, spawns);
        return;
    }
    g_lastPacketSeq = h.seq;
    g_lastPacketSenderMs = h.senderMs;
    std::uint16_t room = static_cast<std::uint16_t>(h.world << 8 | h.room);
    if (room != g_remoteRoom || h.instance != g_remoteInstance) {
        if (g_remoteInstance != 0xFFFF) UnbindAll("the host's room was reloaded or changed");
        ++g_epoch;
        g_remoteRoom = room;
        g_remoteInstance = h.instance;
        g_remoteCount = 0;  // new host room instance: forget the old entities
    }
    g_remotePaused = (h.flags & kPaused) != 0;
    g_lastPacketMs = AvatarLinkNowMs();
    if (g_remotePaused) {  // nothing updated on the host: keep showing the last state
        // a paused frame isn't a missing one: a 5 s menu then one lost part removed every copy in it (review 2026-11-30)
        for (int i = 0; i < g_remoteCount; ++i) g_remote[i].lastSeq = h.seq;
        return;
    }
    for (int i = 0; i < h.count; ++i) {
        Entry e;
        std::memcpy(&e, &entries[i], sizeof(e));
        const EnemySpawn* spawn = TakeSpawn(e, spawns);
        if (!SaneEntry(e)) {
            if (g_badSamples++ < 10) Log("world: ignored an impossible position from the host (netId %u)", e.netId);
            continue;
        }
        Remote* r = FindRemote(e.kind, e.netId);
        // Another actor under this number: a new room instance's, or in a companion's place Donald the frame a summon ends.
        // Only it goes: the others' EnemySpawns may not be in this packet, and an enemy we forget loses its copy.
        if (r && r->objId != e.objId) *r = g_remote[--g_remoteCount], r = nullptr;
        if (!r) {
            if (e.kind == kKindEnemy && !spawn) continue;  // where it appeared is still to come: within kSpawnEvery frames
            if (g_remoteCount == 64) {  // can fill now that a lossy stream keeps gone ones up to ~5 s (TODO 1.353)
                if (g_remoteFull++ < 10) Log("world: the host's netId %u left out: our list of its entities is full", e.netId);
                continue;
            }
            r = &g_remote[g_remoteCount++];
            *r = {};
            r->kind = e.kind;
            r->netId = e.netId;
            r->objId = e.objId;
            r->firstFrame = g_frame;
        }
        if (spawn) {
            std::memcpy(r->spawn, spawn->pos, sizeof(r->spawn));
            r->serial = spawn->serial;
            r->scaleY = spawn->scaleY, r->scaleW = spawn->scaleW;
            std::memcpy(r->unit, spawn->unit, sizeof(r->unit));
            r->maker = spawn->maker;
        }
        if (r->count && h.seq <= r->lastSeq && h.seq + 600 > r->lastSeq) continue;  // late: newest only
        constexpr int kHist = static_cast<int>(sizeof(r->hist) / sizeof(Sample));
        if (r->count == kHist) std::memmove(&r->hist[0], &r->hist[1], (kHist - 1) * sizeof(Sample)), --r->count;
        r->hist[r->count++] = {h.senderMs, e, r->scaleY, r->scaleW};
        r->lastSeq = h.seq;
        r->missed = 0;
    }
    // Entities the host no longer reports (dead, despawned): dropped once missing from kMissingFrames of the host's
    // frames that came whole, checked on each frame's last part and again when a part it lacked comes after it (the
    // swarm bench's jitter: a frame counted only when its last part came last left gone ones in the list until it was
    // full). A frame with a part lost doesn't count: in the MCP fight's flood most parts were lost and every copy was
    // removed, then re-made bare (TODO 1.353). With no sample in kMissingFramesLossy of the host's unpaused frames it
    // goes anyway (a part that never comes through).
    if (h.seq != g_partsSeq) g_partsSeq = h.seq, g_partsGot = 0, g_partsLast = -1, g_partsCounted = false;
    g_partsGot |= 1ull << (h.part & 0x3F);
    if (h.part & kLastPart) g_partsLast = h.part & 0x3F;
    if (g_partsLast < 0 || g_partsCounted) return;
    std::uint64_t all = g_partsLast == 63 ? ~0ull : (2ull << g_partsLast) - 1;
    bool whole = g_partsGot == all;
    if (!whole && !(h.part & kLastPart)) return;  // the rest may still come
    g_partsCounted = whole;
    for (int i = 0; i < g_remoteCount;) {
        Remote& r = g_remote[i];
        if (whole && r.lastSeq != h.seq && r.missed < 255) ++r.missed;
        if (r.missed >= kMissingFrames || h.seq - r.lastSeq >= kMissingFramesLossy) {
            ++(r.missed >= kMissingFrames ? g_removedMissed : g_removedLossy);
            g_remote[i] = g_remote[--g_remoteCount];
        } else {
            ++i;
        }
    }
}

// The friend's hits on objects with no stat block keep the gaps they had in its game (your pick 2026-11-22, TODO
// 1.269): a run of them (gaps up to kHitRunFrames) is played from kHitHoldFrames after its first one came, each at its
// own distance in the friend's frames from that one. Played as each came, one frame became two and Space Paranoids' core
// box, which had started its shout meanwhile, dropped the hit (F813, F816). A hit later than its place plays at once.
constexpr std::uint64_t kHitHoldFrames = 2;
constexpr std::uint32_t kHitRunFrames = 30;
bool g_hitRunOn = false;
std::uint32_t g_hitRunPeer = 0, g_hitRunLast = 0;
std::uint64_t g_hitRunHost = 0;

std::uint64_t HitDue(std::uint32_t peerFrame, std::uint32_t* runGap) {
    std::int32_t gap = static_cast<std::int32_t>(peerFrame - g_hitRunLast);
    std::uint64_t due = g_hitRunHost + (peerFrame - g_hitRunPeer);
    if (!g_hitRunOn || gap < 0 || gap > static_cast<std::int32_t>(kHitRunFrames) ||
        due > g_frame + kHitHoldFrames + kHitRunFrames) {  // a new run, or the two games' frames drifted apart
        g_hitRunOn = true;
        g_hitRunPeer = peerFrame;
        g_hitRunHost = g_frame + kHitHoldFrames;
        due = g_hitRunHost;
    }
    g_hitRunLast = peerFrame;
    *runGap = peerFrame - g_hitRunPeer;
    return due < g_frame ? g_frame : due;
}

void WorldSyncOnClaim(const char* buf, int n) {
    bool hit = n == static_cast<int>(sizeof(HitClaim));
    if (!g_on || !g_host || (!hit && n != static_cast<int>(sizeof(Claim)))) return;
    HitClaim hc {};
    std::memcpy(&hc, buf, n);
    const Claim& c = hc.c;
    if (c.version != kVersion || c.build != AvatarLinkBuild()) return;
    for (int i = 0; i < g_claimCount;) {
        if (g_frame - g_claims[i].frame > kClaimFrames && (!g_claims[i].hit || g_frame > g_claims[i].due)) {
            g_claims[i] = g_claims[--g_claimCount];
            ++g_claimsStale;
        } else {
            ++i;
        }
    }
    if (c.worldRoom != RoomKey() || (!hit && c.damage <= 0) || c.stat >= kPartChannels || g_claimCount == 32) return;
    // A hit: for this instance of the room (its net ids are another's after a reload) and a channel a sheet has.
    if (hit && (hc.instance != g_instance || (hc.info & 0xFF) >= static_cast<std::uint32_t>(kPartChannels) || c.damage < 0))
        return;
    float revenge = hc.revenge >= 0.0f ? (std::min)(hc.revenge, kRevengeMultMax) : 1.0f;  // the other PC's word; NaN = 1
    std::uint32_t runGap = 0;
    std::uint64_t due = hit ? HitDue(hc.frame, &runGap) : 0;
    g_claims[g_claimCount] = {c.netId, c.damage, c.react, g_frame, hit, hc.info, hc.shape, {}, due, runGap,
                               c.stat, revenge, hc.taken, !hit};
    std::memcpy(g_claims[g_claimCount++].attack, hc.attack, sizeof(hc.attack));
}

void WorldSyncOnParts(const char* buf, int n) {
    PartsHeader h;
    if (!g_on || g_host || n < static_cast<int>(sizeof(h))) return;
    std::memcpy(&h, buf, sizeof(h));
    if (h.magic != kPartsMagic || h.build != AvatarLinkBuild() || h.count > kMaxPartItems ||
        n != static_cast<int>(sizeof(h) + h.count * sizeof(PartItem)))
        return;
    // For the room instance our bindings are for; another one's list is dropped (its net ids are not ours).
    if (h.worldRoom != RoomKey() || h.worldRoom != g_remoteRoom || h.instance != g_remoteInstance) return;
    std::memcpy(g_hostParts, buf + sizeof(h), h.count * sizeof(PartItem));
    g_hostPartCount = h.count;
    g_hostPartsMs = AvatarLinkNowMs();
}

// The friend's Sora hit one of our enemies with HP (TODO 1.277, step 2): the hit is run whole through the game's own
// class hit entry, as the game runs our own hits: its sound, the attacker, HP by the game's own rules from the raw
// damage, the reaction, the scripts' damage callbacks (once), the class's flinch. Your ruling 2026-11-24: the friend's
// view counts, so every hit that landed there is played, however late. False = it takes HP only, kept as an HP claim
// for the enemy's next update (ApplyClaims): while the enemy's script holds the copy (TODO 1.257, 'damage, no
// reaction'; a kill is held back there), with no copy to stand in as its attacker, or when the game's handler left
// before the damage (L2046): the friend's damage still counts (TODO 1.40).
// The game's hit builder (exe+0x3CE740, L2278) gives a hit no damage and no reaction when the victim's sheet rate for
// the attack's element times its rate 6 is 0 (Data Roxas's special, F1182). False when the sheet can't be read.
bool ZeroRateFor(std::uintptr_t actor, const std::uint8_t* attack) {
    std::uintptr_t sheet = 0;
    std::uint8_t rate = 0, rate6 = 0;
    return ReadAny(actor + game::kActorStats, &sheet) && sheet &&
           ReadAny(sheet + game::kSheetElementRates + attack[game::kAttackElement], &rate) &&
           ReadAny(sheet + game::kSheetRate6, &rate6) && rate * rate6 == 0;
}

// The game's own 'can this actor be hit' (exe+0x3BA900, L2283; kCanHit refuses a hit when it says no): not dead
// (+0x9B8 bit 2), not fading out (+0x120 bit 3, F81), its entity set with a first int above 0. False when unreadable.
bool NotHittable(std::uintptr_t actor) {
    std::uint32_t dead = 0, f120 = 0;
    std::uintptr_t entity = 0;
    std::int32_t first = 0;
    if (!ReadAny(actor + game::kActorFlags, &dead) || !ReadAny(actor + 0x120, &f120) || !ReadAny(actor + game::kActorEntity, &entity))
        return false;
    return (dead & 4) || (f120 & 8) || !entity || (ReadAny(entity, &first) && first <= 0);
}

bool PlayEnemyHit(LocalEnemy& le, PendingClaim& c, const char* gone) {
    // `le` points into g_enemies: if the hit handler frees the enemy, the free's swap-remove moves another entry (or
    // leaves the dead one) there, so after the handler only these locals are read and the entry is looked up again.
    const std::uintptr_t actor = le.actor;
    const std::uint16_t netId = le.netId;
    const char* model = Model(le.objId);
    int stat = static_cast<int>(c.info & 0xFF);
    const std::int32_t* part = stat ? PartOf(actor, stat) : nullptr;
    int before = stat ? (part && part[1] > 0 ? part[0] : 0) : Hp(actor);
    if (gone || before <= 0) {  // as its HP claim: nothing left to take, or the game is taking the enemy away (1.146)
        static std::uint32_t drops = 0;
        if (++drops <= 60)
            Log("world: friend hit our#%u %s part %d for %d dropped: %s", netId, model, stat, c.damage,
                gone ? gone : "nothing left to take");
        return true;
    }
    // While its script holds the copy, HP only (TODO 1.257). While it holds our Sora it plays whole as our Sora's hit on
    // one holding the copy does (TODO 1.397, your picks 2026-12-09): no reaction (PuppetPlayHit's quiet), no kill below.
    int holds = GrabSyncHolding(actor);
    // TODO 1.413, not benched (your pick 2026-12-18: kept commented out): a hold with no hook would count as well, the
    // copy held by grab sync's grabber or our Sora captured (Axel's Overtaker and Clear Light). Host's half: puppet.cpp.
    // if (!holds) holds = GrabSyncCopyHeldBy(actor) ? 2 : GrabSyncCapturing(actor, false) ? 1 : 0;
    if (holds == 2) return false;
    // Your pick 2026-12-07 (TODO 1.385): where the host's game would give the hit no damage and no flinch (a zero rate,
    // set by the enemy's script for a move), the friend's hit takes HP only: the move plays out as in the host's game.
    // Your pick 2026-12-18 (TODO 1.417): its scripts still hear of it, as the game's own zero-rate hit runs them (the
    // Grim Reaper scatters medallions there, F1395): told once with its attack record, no damage, no reaction, the copy
    // recorded as its attacker; the class handler isn't run, so no flinch. A part hit that takes HP is told by
    // ApplyPartClaim instead. The tell can free the enemy: only locals are read after it. KH2COOP_ZERO_RATE_TELL=0: off.
    if (ZeroRateFor(actor, c.attack)) {
        bool told = false;
        if (g_zeroRateTell && (!stat || c.taken <= 0)) {
            if (std::uintptr_t copy = PuppetCloneActor()) {
                g_recordingClaim = true;
                reinterpret_cast<PFN_RecordAttacker>(ExeBase() + game::kRecordAttacker)(actor, copy);
                g_recordingClaim = false;
            }
            told = PuppetTellScriptHit(actor, 0, stat, c.attack, &c.shape, c.info & ~0xFF00u);
            PuppetTellMissionHit(actor, 0, stat, c.attack, &c.shape, c.info & ~0xFF00u);
            c.heard = true;
        }
        if (g_hitsHpOnly < 60)
            Log("world: friend hit our#%u %s for %d: takes HP only, %d (its sheet gives element %u a zero rate here: the "
                "game's hit builder would give it no damage and no flinch); its scripts %s", netId, model, c.damage,
                c.taken, static_cast<unsigned>(c.attack[game::kAttackElement]),
                told ? "told with the hit (TODO 1.417)" : g_zeroRateTell ? "not told here" : "not told (ZERO_RATE_TELL=0)");
        return false;
    }
    // Where the host's game can't hit it at all, HP only too (TODO 1.389, F1205: 2 frames into Sephiroth's teleport
    // fade-out a friend hit played whole started his flinch, and he never faded back in until his next teleport).
    if (NotHittable(actor)) {
        if (g_hitsHpOnly < 60)
            Log("world: friend hit our#%u %s for %d: takes HP only, %d (the game can't hit it now: dead, fading out or "
                "no entity)", netId, model, c.damage, c.taken);
        return false;
    }
    int damage = c.damage;
    // A hold can't end in a kill (ApplyClaims' spare, your rule 2026-10-14); the game's apply takes at most this (L2382).
    if (holds == 1 && !stat && damage >= before) {
        damage = before - 1;
        Log("world: friend hit our#%u %s for %d while it holds our Sora: %s", netId, model, c.damage,
            damage > 0 ? "HP kept at 1" : "no damage (at 1 HP)");
    }
    // The game's rule: Mickey's hits leave a boss at 1 HP at least (TODO 1.109, as ApplyClaims).
    if (!stat && damage >= before && model && model[0] == 'B' && model[1] == '_' && MickeyTheirsOut()) {
        damage = before - 1;
        Log("world: friend's Mickey hit our#%u %s for %d: %s (Mickey can't finish a boss)", netId, model, c.damage,
            damage > 0 ? "HP kept at 1" : "no damage (at 1 HP)");
    }
    PlayedHit out {};
    // Which of the handler's early exits would take this hit (exe+0x410D60, L2046), for the log below (TODO 1.399).
    const std::uint32_t status = (ReadAt<std::uint32_t>(actor + 0xD10) | ReadAt<std::uint32_t>(actor + 0xD14)) &
                                 ~ReadAt<std::uint32_t>(actor + 0xD18);
    const char* exit = status >> 13 & 1 ? "its status bit 13" : ReadAt<std::uint32_t>(actor + game::kActorFlags) & 4
                                        ? "it's dead" : "its class check, or another handler";
    g_playingHit = g_recordingClaim = true;  // the handler records the copy as its attacker: not a hit of this frame's own
    bool played = PuppetPlayHit(actor, damage, c.info, c.shape, c.attack, c.revenge, &out, holds == 1 && !g_testLoudHeld);
    g_playingHit = g_recordingClaim = false;
    if (!out.applied) {
        c.heard = played && (status >> 13 & 1);  // the one early exit that still tells the mission (L2046)
        if (g_hitsHpOnly < 60)
            Log("world: friend hit our#%u %s for %d: takes HP only, %d (%s%s), its motion %d", netId, model, c.damage, c.taken,
                played ? "the game's hit handler left before the damage: " : "not played: no copy or no class entry",
                played ? exit : "", ReadAt<std::int32_t>(actor + game::kActorMotion));
        return false;
    }
    if (!played) {  // a fault after the HP apply: its HP is taken
        Log("world: friend hit our#%u %s for %d: the game's hit handler faulted after the damage", netId, model, c.damage);
        return true;
    }
    LocalEnemy* now = LocalFor(actor);
    if (!now || now->netId != netId) {  // freed in the handler: its HP was taken, nothing more is read off it
        static std::uint32_t freed = 0;
        if (++freed <= 20) Log("world: friend hit our#%u %s for %d: the game freed it in the hit handler", netId, model, c.damage);
        return true;
    }
    int after = stat ? part[0] : Hp(actor);
    // Sent from the cache, filled before this: the 1000th kill ends the crowd in this frame (TODO 1.153).
    if (!stat && now->cachedOk) now->cached.hp = after;
    ++g_claimsApplied;
    ++g_hitsPlayed;
    char revenge[64] = "";
    if (out.revengeClass)
        std::snprintf(revenge, sizeof(revenge), ", revenge %.2f -> %.2f (x%.2f)", out.revengeBefore, out.revengeAfter, c.revenge);
    Log("world: friend hit our#%u %s for %d: HP %d -> %d; played whole (part %d, attack %u, reaction %u, kind %u), its "
        "scripts told %d time(s)%s", netId, model, c.damage, before, after, stat,
        static_cast<unsigned>(c.attack[2] | c.attack[3] << 8), (c.info >> 8) & 0xFF, (c.info >> 16) & 0xFF, out.tells, revenge);
    return true;
}

// A hit on an object with no stat block (TODO 1.201): no HP to take, the game's reaction to the hit is played on our
// object, which is what its script answers to. Played from the frame hook, after every actor's update of the frame,
// where the game's own hits land (F818): played right after its object's own update, a wrong core box's prize made the
// core flash before the core's hit of the same frame came, and the hit was dropped (TODO 1.269). Only in a frame the
// game updated actors in (a pause runs the frame hook too: F55, the kill crash above KillLocal), and only on an object
// updated in that frame (lastFrame, stamped after SameEnemy's check; freed ones leave through WorldSyncOnActorFree).
void PlayHitClaims() {
    std::uint64_t ran = g_frame - 1;  // the frame whose updates just ran (++g_frame comes first in WorldSyncFrame)
    for (int i = 0; i < g_claimCount;) {
        PendingClaim& c = g_claims[i];
        LocalEnemy* le = nullptr;
        if (c.hit && ran >= c.due)
            for (int k = 0; k < g_enemyCount && !le; ++k)
                if (g_enemies[k].netId == c.netId && g_enemies[k].lastFrame == ran) le = &g_enemies[k];
        if (!le) {  // not due, not a hit, or its object not updated this frame (the stale purge drops it in time)
            ++i;
            continue;
        }
        // `le` points into g_enemies: the hit handlers below can free the enemy (see PlayEnemyHit); read these after.
        const std::uintptr_t actor = le->actor;
        const std::uint16_t netId = le->netId;
        const std::uint32_t objId = le->objId;
        char why[160];
        const char* gone = ScriptGone(actor, why, sizeof(why));
        bool noStats = !ReadAt<std::uintptr_t>(actor + game::kActorStats);
        if (!noStats) {  // an enemy with HP (step 2); with the switch off here its damage still counts
            const bool died = le->died;
            const bool whole = g_playHits && PlayEnemyHit(*le, c, gone);
            if (whole || c.taken <= 0) {  // played, or the friend's game took none
                if (!whole && !died && !c.heard) PuppetTellMissionHit(actor, 0, static_cast<int>(c.info & 0xFF));
                g_claims[i] = g_claims[--g_claimCount];
            } else {
                c.hit = false;
                c.damage = c.taken;
                c.stat = static_cast<std::uint8_t>(c.info & 0xFF);
                c.frame = g_frame;
                ++g_hitsHpOnly;
                ++i;
            }
            continue;
        }
        int before = ReadAt<std::int32_t>(actor + game::kActorMotion), after = before;
        g_recordingClaim = true;  // the handler records the copy as its attacker: not a hit of this frame's own
        bool played = !gone && noStats && PuppetPlayHit(actor, c.damage, c.info, c.shape, c.attack);
        g_recordingClaim = false;
        const LocalEnemy* now = played ? LocalFor(actor) : nullptr;
        const bool freed = played && (!now || now->netId != netId);  // freed in the handler: nothing read off it
        if (played) ++g_hitClaimsPlayed;
        if (played && !freed) after = ReadAt<std::int32_t>(actor + game::kActorMotion);
        if (g_hitClaimsPlayed <= 200 || !played || freed)
            Log("world: friend hit our#%u %s (no HP): %s, its motion %d -> %d (its run +%u, due frame %llu, played %llu)",
                netId, Model(objId), freed ? "the hit played and the game freed it in the handler" :
                played ? "the hit played" : gone ? gone : noStats ? "not played (no copy held, or an exception)" : "not played: it has HP",
                before, after, c.runGap, static_cast<unsigned long long>(c.due), static_cast<unsigned long long>(ran));
        g_claims[i] = g_claims[--g_claimCount];
    }
}

bool WorldSyncClaimHit(std::uintptr_t actor, int damage, std::uint32_t info, const HitShape& shape, const std::uint8_t* attackData) {
    if (!g_on || g_host || !g_hitClaims) return false;
    __try {
        LocalEnemy* le = LocalFor(actor);
        if (!le || !le->bound || le->killed || le->vanished || IsCarrier(le->objId, le->serial)) return false;
        // An enemy with HP: by the rules of its HP claim (WorldSyncBlocksDamage), which this hit then doesn't send.
        bool hp = ReadAt<std::uintptr_t>(actor + game::kActorStats) != 0;
        if (hp && (!g_playHits || !g_ownHitsOnly || le->objId != ObjId(actor) || OwnBrain(actor) || GrabSyncOurSoraHeld()))
            return false;
        HitClaim hc {{kClaimMagic, kVersion, AvatarLinkBuild(), RoomKey(), le->bound, damage, 0}, info, shape};
        std::memcpy(hc.attack, attackData, sizeof(hc.attack));
        hc.frame = static_cast<std::uint32_t>(g_frame);
        hc.revenge = g_revengeMult;
        hc.instance = g_remoteInstance;
        hc.taken = 0;
        if (hp) {
            g_hitClaimFor = actor;
            g_hitClaimOut = hc;
        } else {
            AvatarLinkSendReliable(&hc, sizeof(hc));
        }
        if (hp) {
            if (++g_hitsWhole <= 200)
                Log("world: our Sora hit our#%u %s (host#%u) for %d raw: sent whole to the host (%u so far)", le->netId,
                    Model(le->objId), le->bound, damage, g_hitsWhole);
        } else if (++g_hitClaimsSent <= 200) {
            Log("world: our Sora hit our#%u %s (host#%u, no HP): sent to the host (%u so far)", le->netId, Model(le->objId),
                le->bound, g_hitClaimsSent);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Host (TODO 1.285, your word 2026-11-25: a script death pays both games): our game paid this enemy's kill. The
// friend's copy dies only on HP 0 in our samples (F891), and a script's kill (an RC's trap_obj_dead) may leave HP: the
// entry is sent with HP 0 from now on. Called inside the kill grant, the actor valid; the entry must be the same
// enemy (SameEnemy's object and serial), and it isn't re-cached at 0, which SameEnemy would take for a new enemy.
// Only with HP left: at 0 it goes as before, and one with no stat block (HP -1, Oogie's bags, F729) would be marked
// killed in the friend's game with nothing to kill, and then never removed when the host's is freed.
void WorldSyncHostKill(std::uintptr_t actor, bool boostKill) {
    if (!g_on || !g_host) return;
    LocalEnemy* le = LocalFor(actor);
    if (!le || ObjId(actor) != le->objId || Serial(actor) != le->serial) return;
    le->boostKill = boostKill;  // TODO 3.21: an ordinary kill (HP 0 already) carries it too
    if (le->died) return;
    int hp = Hp(actor);  // now, not the cache: an ordinary kill's grant may run before the next update's capture
    if (hp <= 0) return;
    le->died = true;
    Log("world: #%u %s died by our kill grant with HP %d left: sent as HP 0", le->netId, Model(le->objId), hp);
}

// Friend (TODO 3.21): the host's Experience Boost verdict on the kill of the host enemy our actor copies: 0 not a
// host's kill (not ours, not bound, not killed by the host's HP 0), 1 no boost, 2 boost. Called inside our kill grant
// on that actor (valid then); only the pointer is compared.
int WorldSyncHostKillVerdict(std::uintptr_t actor) {
    if (!g_on || g_host) return 0;
    LocalEnemy* le = LocalFor(actor);
    return le && le->bound && le->killed ? le->hostBoost : 0;
}

bool WorldSyncMadeHere(std::uintptr_t actor) { return g_on && !g_host && MadeForNetId(actor) != 0; }

void WorldSyncClaimHitDone() {
    if (!g_hitClaimFor) return;
    g_hitClaimFor = 0;
    AvatarLinkSendReliable(&g_hitClaimOut, sizeof(g_hitClaimOut));
}

bool WorldSyncPlaysFriendHits() { return g_on && g_hitClaims && g_playHits && g_ownHitsOnly; }
// Where no game has a copy of us (the Light Cycle: the host shows a stand-in, F1077) nothing is forwarded: the hits
// that land here count, enemies' and crashes' (your pick 2026-12-03, TODO 1.340).
bool WorldSyncHostOwnsOurHits() { return g_on && !g_host && HostFresh() && (PuppetCloneActor() || !StandInOurRideBody()); }
float WorldSyncRevengeMult() { return g_revengeMult; }

int WorldSyncHitsByClaim(std::uintptr_t actor) {
    if (!g_on || !g_host || !g_hitClaims || !actor) return 0;
    __try {
        LocalEnemy* le = LocalFor(actor);  // ours, sent to the friend: its game has one to hit
        if (!le || IsCarrier(le->objId, le->serial)) return 0;
        if (!ReadAt<std::uintptr_t>(actor + game::kActorStats)) return 1;
        return g_playHits && g_ownHitsOnly ? 2 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void WorldSyncAfterUpdate(std::uintptr_t actor) {
    if (g_debugBossHp >= 0) DebugBossHp(actor);
    if (!g_on) return;
    ++g_updatesThisFrame;
    std::uint16_t key = RoomKey();
    if (key != g_roomKey) ResetRoom(key), g_claimCount = 0;  // the queued claims name the old room's net ids
    // One brain: field objects (team 3) are the host's too, e.g. the ballroom's orb thrower F_BB090, and NPCs (1.163).
    if ((Shared(actor) || Tracked(actor)) && (g_host || !IsCarrier(ObjId(actor), Serial(actor)))) TrackEnemy(actor);
    if (g_parityMs) {  // motion-set sync step 0: logs only (TODO 1.63, 1.343)
        if (LocalFor(actor)) {
            TraceMotionSet(actor, "enemy", false);
        } else if (CompanionSlot(actor) >= 0) {
            TraceMotionSet(actor, "companion", true);
            std::uintptr_t weapon = 0;  // read again each time from its owner, which just updated
            if (ReadAny(actor + game::kActorWeapons, &weapon) && weapon) TraceMotionSet(weapon, "weapon", true);
        }
    }
    if (g_host) {
        if (g_claimCount)
            if (LocalEnemy* le = LocalFor(actor)) ApplyClaims(*le);
        if (LocalEnemy* le = LocalFor(actor)) NoteParts(*le);
        if (Borrow* b = BorrowFor(actor); b && WorldSyncSkipAi(actor)) ApplyBorrow(*b);  // the friend's Limit partner
        ParitySample(actor);
        return;
    }
    if (Mirror* m = MirrorFor(actor); m && WorldSyncSkipAi(actor)) ApplyMirror(*m);  // not during our own Limit
    if (LocalEnemy* le = LocalFor(actor)) {
        if (le->killPending) ApplyPendingKill(*le);
        FinishRemoval(*le);
        KeepParkedOffLockOn(*le);
        EndSunk(*le);
        if ((le->bound || le->parked) && !OwnBrain(le->actor)) ApplyEnemy(*le);
    }
    ParitySample(actor);
}

void WorldSyncOnPeerRestart() {
    if (!g_on) return;
    g_remoteCount = 0;
    g_remoteRoom = 0xFFFF;
    g_remoteInstance = 0xFFFF;
    g_lastPacketSeq = 0;
    g_partnerEndSeq = 0;
    ++g_epoch;
    g_claimCount = 0;
    if (!g_host) UnbindAll("the other game restarted");
}

void WorldSyncOnSolo() {
    if (g_on && !g_host) UnbindAll("we play on alone");
}

bool WorldSyncHostPresent() { return g_on && !g_host && HostFresh(); }

std::uint16_t WorldSyncSpawnSerial(std::uintptr_t actor) {
    std::uintptr_t record = 0;
    std::uint16_t serial = 0;
    if (!actor || !ReadAny(actor + game::kActorSpawnRecord, &record) || !record || !ReadAny(record + 0x1E, &serial)) return 0;
    return serial;
}

std::uint32_t WorldSyncEpoch() { return g_epoch; }

void WorldSyncFadeOut(std::uintptr_t actor) {
    auto* fade = reinterpret_cast<float*>(actor + kActorFade);
    fade[0] = 0.0f;  // faded out
    fade[1] = 0.0f;  // no fade running
    *reinterpret_cast<std::uint32_t*>(actor + game::kActorFlags) |= game::kActorLeaving;
}

int WorldSyncHostEnemies(HostEnemy* out, int max) {
    if (!WorldSyncHostPresent() || g_remotePaused) return 0;
    int n = 0;
    for (int i = 0; i < g_remoteCount && n < max; ++i) {
        const Remote& r = g_remote[i];
        if (r.kind != kKindEnemy || r.count == 0 || !r.serial) continue;
        const Entry& e = r.hist[r.count - 1].e;
        // Dead ones only: field objects have no HP (-1). Armored Xemnas II's shield-break buildings (F_EH060, serials
        // 22-26) were skipped and never made in the friend's game (two-PC run 2026-10-14; your pick: every field
        // object).
        if (e.hp == 0) continue;
        out[n++] = {r.serial, r.objId, {e.pos[0], e.pos[1], e.pos[2]}};
    }
    return n;
}

std::uint16_t g_noWaitLogged[10] = {};
int g_noWaitLogs = 0;
// Host objects a grab event waits for (WorldSyncHostPending): made here with no 0.5 s wait, for a short while.
struct Wanted {
    std::uint16_t netId;
    std::uint64_t frame;
};
Wanted g_wanted[8] = {};
int g_wantedNext = 0;
bool IsWanted(std::uint16_t netId) {
    for (const Wanted& w : g_wanted)
        if (w.netId == netId && g_frame - w.frame < 60) return true;
    return false;
}

bool WorldSyncHostPending(std::uint16_t netId, std::uint16_t instance) {
    if (!g_on || g_host || !netId || instance != g_remoteInstance) return false;
    for (int k = 0; k < g_enemyCount; ++k)
        if (g_enemies[k].bound == netId) return false;  // ours is (or was: dying, parked): nothing to wait for
    const Remote* r = nullptr;
    for (int i = 0; i < g_remoteCount && !r; ++i)
        if (g_remote[i].netId == netId) r = &g_remote[i];
    if (!r) return true;  // its first sample may come after the event: the caller caps the wait
    if (r->kind != kKindEnemy || !r->count || r->hist[r->count - 1].e.hp == 0 || g_frame - r->firstFrame >= 60)
        return false;
    if (!IsWanted(netId)) g_wanted[g_wantedNext++ % 8] = {netId, g_frame};
    return true;
}

// Made by the script of an enemy that doesn't think here (one brain): nothing of ours is on its way. Not for what a callback
// made (kFlagCallbackMade): ours runs those too and makes its own.
bool MadeByOff(std::uint16_t maker) {
    for (int k = 0; maker && k < g_enemyCount; ++k)
        if (g_enemies[k].bound == maker && !g_enemies[k].killed) return !OwnBrain(g_enemies[k].actor);
    return false;
}

int WorldSyncHostUnmatched(HostEnemy* out, int max, bool (*noRecord)(std::uint16_t serial)) {
    if (!WorldSyncHostPresent() || g_remotePaused) return 0;
    int n = 0;
    for (int i = 0; i < g_remoteCount && n < max; ++i) {
        const Remote& r = g_remote[i];
        if (r.kind != kKindEnemy || r.count == 0 || (r.serial && !noRecord(r.serial))) continue;  // spawn records: spawn_sync's own path, unless it found none
        if (r.objId & 0xF0000000u) continue;  // event actors and other special ids
        // Scenery each game makes for itself (the Light Cycle track's walls): never made here for the host's (TODO
        // 1.274: 60 walls made twice in one bench, and a fault in the factory on one of them, F852).
        // Rides too (skateboards, the tornado, carpets): each game spawns its own from its own record and never tracks
        // the host's, so one made here never counted as taken and another was made every 5 s (two PCs 2026-12-16,
        // 02/05: 24 boards for the host's serial 247).
        if (OwnScenery(r.objId) || IsCarrier(r.objId, r.serial)) continue;
        // TODO 1.192 (your pick A, F540): an NPC whose serial we can't find yet is never made: our room's own comes
        // (F541, by serial), and a made one has no spawn group (L309; the friend's crash, F542). The serial-less make
        // (the BC wardrobe) stays.
        if (r.serial && NpcObject(r.objId)) {
            static std::uint16_t logged[16] = {};
            static int next = 0;
            if (std::find(std::begin(logged), std::end(logged), r.netId) == std::end(logged)) {
                logged[next++ % 16] = r.netId;
                Log("world sync: the host's NPC #%u (%s, serial %u) isn't in our groups: not made, ours comes by "
                    "serial (TODO 1.192)", r.netId, Model(r.objId), r.serial);
            }
            continue;
        }
        const Entry& e = r.hist[r.count - 1].e;
        if (e.hp == 0) continue;  // what BindEnemies would bind
        // A moment for one of ours to show up and be bound; none comes for what a callback made, when ours are skipped
        // (TODO 1.322 rule B: the Twin Lords' pools and ice spikes came 0.5 s late, your look 2026-11-29).
        // ... nor for one a grab of our Sora waits for (TODO 1.339: Groundshaker's path helper, made by its script).
        // ... nor for a Mushroom's copy: our Mushroom makes none, its brain is off (TODO 1.462).
        // ... nor for anything else a script without a brain here makes: Saix's thrown claymores and Zexion's book came as
        // they landed (issue 12, TODO 1.553).
        const bool noWait = ((e.flags & kFlagCallbackMade) && PuppetSkipsEnemyCallbacks()) || IsWanted(r.netId) ||
                            Mushroom(r.objId) || (!(e.flags & kFlagCallbackMade) && MadeByOff(r.maker));
        if (g_frame - r.firstFrame < 30 && !noWait) continue;
        if (noWait && g_frame - r.firstFrame < 30 && g_noWaitLogs < 10) {
            bool logged = false;
            for (std::uint16_t id : g_noWaitLogged) logged |= id == r.netId;
            if (!logged) {
                g_noWaitLogged[g_noWaitLogs++] = r.netId;
                Log("world sync: the host's #%u (%s) %s: copied without the 0.5 s wait", r.netId, Model(r.objId),
                    IsWanted(r.netId)   ? "is one a grab of our Sora waits for"
                    : Mushroom(r.objId) ? "is a Mushroom's copy"
                    : MadeByOff(r.maker) ? "was made by an enemy that doesn't think here"
                                        : "came from a callback we skip");
            }
        }
        bool taken = false;
        for (int k = 0; k < g_enemyCount && !taken; ++k) {
            const LocalEnemy& le = g_enemies[k];
            std::uint16_t made = MadeForNetId(le.actor);
            taken = (le.bound == r.netId && !le.killed) ||
                    (!le.bound && !le.killed && le.objId == r.objId && (!made || made == r.netId));
        }
        if (taken) continue;  // bound, or one of ours is free to bind to it
        out[n++] = {0, r.objId, {e.pos[0], e.pos[1], e.pos[2]}, e.angle, r.netId, {r.unit[0], r.unit[1]}};
    }
    return n;
}

void WorldSyncMadeFor(std::uintptr_t actor, std::uint16_t netId) {
    if (!actor) return;
    g_madeFor[g_madeForNext++ % 32] = {actor, netId, g_epoch};
    if (g_on && !g_host && !IsCarrier(ObjId(actor), Serial(actor))) AddBorn(actor, "made for a host object");
}

// The game frees an actor (exe+0x3B4E80, the delete pass): forget that address. In a swarm the next copy is made at
// the same address within ~0.1 s (F406, two PCs 2026-10-31): kept, its entry made the new copy 'removed', never bound
// and never removed, and 20 of them filled the actor budget (TODO 1.96).
std::uint32_t g_freedEntries = 0;
// Friend: where our killed copies of host enemies were when the game freed them (about 1.1 s after the kill), for the
// host's script prizes that come after (world_mirror.cpp, TODO 1.285). Kept 5 s.
struct FreedPlace {
    std::uint16_t netId, instance;
    float place[4];
    std::uint64_t frame;
};
FreedPlace g_freedPlaces[8] = {};
int g_freedPlaceNext = 0;
void WorldSyncOnActorFree(std::uintptr_t actor) {
    for (int i = 0; i < g_enemyCount; ++i) {
        if (g_enemies[i].actor != actor) continue;
        const LocalEnemy& le = g_enemies[i];
        if (!g_host && le.killed && !le.vanished && le.bound) {  // the actor is still whole in the free pass
            FreedPlace& f = g_freedPlaces[g_freedPlaceNext++ % 8];
            f = {le.bound, g_remoteInstance, {}, g_frame};
            for (int k = 0; k < 4; ++k)
                if (!ReadAny(actor + game::kActorEntity + game::kEntityPos + 4 * k, &f.place[k])) f.frame = 0;
        }
        if (++g_freedEntries <= 20)
            Log("world: ours#%u %s freed by the game (%s): entry dropped", le.netId, Model(le.objId),
                le.vanished ? (le.shutdownCalled ? "removed, shutdown run" : "removed") : le.killed ? "killed"
                : le.bound ? "bound" : "unbound");
        g_enemies[i] = g_enemies[--g_enemyCount];
        break;
    }
    for (MadeFor& m : g_madeFor)
        if (m.actor == actor) m = {};
    for (BornCopy& b : g_born)
        if (b.actor == actor) b = {};
}

void WorldSyncScriptMade(std::uintptr_t actor, std::uintptr_t maker) {
    if (!g_on || g_host || !actor || !maker || !HostFresh()) return;
    __try {
        if (WorldSyncSkipsBrain(maker)) AddBorn(actor, "made by our copy of a host enemy");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool WorldSyncSkipsBrain(std::uintptr_t actor) {
    if (!g_on || g_host) return false;
    LocalEnemy* le = LocalFor(actor);
    // A removed one (no death) keeps its brain off until the game disposes of it. Two-PC run 2026-10-14 (chase before
    // Xemnas): the friend's F_EH110 got its brain back the frame it was removed; its script, held since the bind,
    // started 're_f_eh110-00' a second time and the game crashed at exe+0x3E1271 reading freed memory (0xEFACCAFE).
    if (le && le->vanished) return true;
    if (le && (le->bound || le->killed)) return le->bound && !le->killed && !OwnBrain(actor);
    return BornWaits(actor);  // a copy from birth, before its bind
}

bool WorldSyncHostToldOfHits(std::uintptr_t actor) {
    if (!g_on || g_host || !actor) return false;
    __try {
        const LocalEnemy* le = LocalFor(actor);
        return le && le->bound && !le->killed && !le->vanished && !le->parked && le->objId == ObjId(actor) &&
               ReadAt<std::uintptr_t>(actor + game::kActorStats) && !OwnBrain(actor);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int WorldSyncHostTargetOf(std::uintptr_t actor) {
    if (!g_on || g_host || !HostFresh()) return 0;
    LocalEnemy* le = LocalFor(actor);
    // Not while ours runs its own brain: Final Xemnas's shared move grabbed the host's copy, not our Sora (its script asks
    // for the player), so our screen stayed white (bench 2026-11-04, xend; since 49b9ca1).
    return le && le->bound && !le->killed && !le->parked && !OwnBrain(actor) ? le->hostTarget : 0;
}

std::uint16_t WorldSyncTrackNow(std::uintptr_t actor) {
    if (!g_on || !g_host || !actor) return 0;
    if (!LocalFor(actor)) TrackEnemy(actor, true);
    const LocalEnemy* le = LocalFor(actor);
    return le ? le->netId : 0;
}

std::uint16_t WorldSyncNetIdOf(std::uintptr_t actor, std::uint16_t* instance) {
    if (instance) *instance = g_instance;
    if (!g_on || !g_host) return 0;
    const LocalEnemy* le = LocalFor(actor);
    return le ? le->netId : 0;
}

std::uint16_t WorldSyncBoundEver(std::uintptr_t actor) {
    if (!g_on || g_host) return 0;
    const LocalEnemy* le = LocalFor(actor);
    return le ? le->bound : 0;
}

std::uint16_t WorldSyncBoundTo(std::uintptr_t actor, std::uint16_t* hostInstance) {
    if (hostInstance) *hostInstance = g_remoteInstance;
    if (!g_on || g_host) return 0;
    const LocalEnemy* le = LocalFor(actor);
    return le && !le->killed ? le->bound : 0;
}

std::uintptr_t WorldSyncHostActor(std::uint16_t netId, std::uint16_t instance) {
    if (!g_on || !g_host || !netId || instance != g_instance) return 0;
    for (int k = 0; k < g_enemyCount; ++k)
        if (g_enemies[k].netId == netId && !g_enemies[k].killed) return g_enemies[k].actor;
    return 0;
}

std::uintptr_t WorldSyncBoundActor(std::uint16_t hostNetId, std::uint16_t hostInstance) {
    if (!g_on || g_host || !hostNetId || hostInstance != g_remoteInstance) return 0;
    for (int k = 0; k < g_enemyCount; ++k)
        if (g_enemies[k].bound == hostNetId && !g_enemies[k].killed) return g_enemies[k].actor;
    return 0;
}

bool WorldSyncDeathWaits(std::uintptr_t actor) {
    const LocalEnemy* le = g_on && !g_host ? LocalFor(actor) : nullptr;
    return le && le->killPending && le->killIsDeath && le->killWaited;
}

std::uintptr_t WorldSyncDyingActor(std::uint16_t hostNetId, std::uint16_t hostInstance) {
    if (!g_on || g_host || !hostNetId || hostInstance != g_remoteInstance) return 0;
    for (int k = 0; k < g_enemyCount; ++k)
        if (g_enemies[k].bound == hostNetId && g_enemies[k].killed && !g_enemies[k].vanished) return g_enemies[k].actor;
    return 0;
}

bool WorldSyncFreedPlace(std::uint16_t hostNetId, std::uint16_t hostInstance, float place[4]) {
    if (!g_on || g_host || !hostNetId || hostInstance != g_remoteInstance) return false;
    for (const FreedPlace& f : g_freedPlaces)
        if (f.frame && f.netId == hostNetId && f.instance == hostInstance && g_frame - f.frame < 300) {
            std::memcpy(place, f.place, sizeof(f.place));
            return true;
        }
    return false;
}

std::uint16_t WorldSyncHostInstance() { return g_remoteInstance; }

bool WorldSyncHostInstanceNow(std::uint16_t hostInstance) {
    return g_on && !g_host && hostInstance == g_remoteInstance;
}

bool WorldSyncGoneHere(std::uint16_t hostNetId, std::uint16_t hostInstance) {
    if (!g_on || g_host || !hostNetId || hostInstance != g_remoteInstance) return false;
    for (int k = 0; k < g_enemyCount; ++k)
        if (g_enemies[k].bound == hostNetId && g_enemies[k].killed) return true;
    return false;
}

bool WorldSyncShared(std::uintptr_t actor) {
    __try {
        return actor && (Shared(actor) || Tracked(actor));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WorldSyncIsNpc(std::uintptr_t actor) {
    __try {
        return actor && IsNpc(actor);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WorldSyncCarrier(std::uintptr_t actor) {
    __try {
        return actor && IsCarrier(ObjId(actor));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WorldSyncCarrierObject(std::uint32_t objId) { return objId && IsCarrier(objId); }

bool WorldSyncSkateboard(std::uint32_t objId) { return objId == 0x5AB || objId == 0x81A || (objId >= 0x8C0 && objId <= 0x8C5); }

// A trick's attack is the board's own, not its rider's. The copy's board is a cutscene actor and makes none (TODO 1.578), so
// only the rider's game lands it.
bool WorldSyncOurBoard(std::uintptr_t actor) {
    // Not by who it's attached to: a rider knocked off in mid-trick is let go before that frame's hit lands.
    return actor && actor != StandInCopyRide() && WorldSyncSkateboard(ObjId(actor));
}

bool WorldSyncOwnRide(std::uintptr_t actor) {
    if (!actor) return false;
    const std::uint32_t obj = ObjId(actor);
    return SoloCopyRideObject(obj) && SoloCopyOwnRide(obj, Serial(actor));
}

bool WorldSyncOwnScenery(std::uint32_t objId) { return g_ownCarriers && OwnScenery(objId); }

bool WorldSyncSkipAi(std::uintptr_t actor) {
    if (!g_on || !actor) return false;
    // Host: our companion playing the friend's Limit partner, unless our own Limit needs it now.
    if (g_host) return BorrowFor(actor) && !OurLimitBusy();
    // our own Limit (also the frame it starts, before UpdateMirrors releases the companions)
    return MirrorFor(actor) != nullptr && !OurLimitBusy() && !HeldByScript(actor);
}

void WorldSyncOurLimitPartner(std::uintptr_t actor) {
    int slot = CompanionSlot(actor);
    if (!g_on || g_host || !g_partnerLimit || slot < 0 || actor == g_ourPartners[slot] || !OurLimitBusy()) return;
    g_ourPartners[slot] = actor;
    Log("world: our Limit plays its partner's part on %s: its pose goes to the host until the Limit ends",
        Model(ObjId(actor)));
}

std::uintptr_t WorldSyncMirroredCompanion(std::uint32_t objId) {
    if (!g_on) return 0;
    if (g_host) {
        for (const Borrow& b : g_borrows)
            if (b.actor && b.objId == objId && WorldSyncSkipAi(b.actor)) return b.actor;
        return 0;
    }
    for (const Mirror& m : g_mirrors)
        if (m.actor && WorldSyncSkipAi(m.actor) && ObjId(m.actor) == objId) return m.actor;
    return 0;
}

std::uintptr_t WorldSyncMirrorOfSlot(int hostSlot) {
    if (!g_on || g_host) return 0;
    for (const Mirror& m : g_mirrors)
        if (m.actor && m.netId == hostSlot + 1 && WorldSyncSkipAi(m.actor)) return m.actor;
    return 0;
}

bool WorldSyncBlocksMotion(std::uintptr_t actor, int motion) {
    if (WorldSyncSkipAi(actor)) return true;
    if (!g_on || g_host) return false;
    LocalEnemy* le = LocalFor(actor);
    bool block = le && (le->bound || le->parked) && !le->killed && !OwnBrain(actor);
    if (block && g_trace && motion != ReadAt<std::int32_t>(actor + game::kActorMotion) && motion != le->traceAttempt) {
        Log("trace: enemy #%u: its own AI asked for motion %d (blocked; it plays %d)", le->netId, motion,
            ReadAt<std::int32_t>(actor + game::kActorMotion));
        le->traceAttempt = motion;
    }
    return block;
}

// Who dealt a hit (TODO 1.40 / 1.1). Friend: the side of each hit on a bound enemy; the first kHitDropped kinds are
// ours and become claims. Hits by the host's Sora copy, by companions mirrored from the host (outside our own Limit),
// by enemies, by turrets (F_HB020, team 3) and by other allies happen in the host's game too, so they are dropped.
enum HitSide { kHitSora, kHitSummon, kHitLimit, kHitUnknown, kHitCopy, kHitCompanion, kHitEnemy, kHitTurret, kHitOther,
               kHitSides };
constexpr int kHitDropped = kHitCopy;
const char* const kHitSideName[kHitSides] = {"our Sora", "our summon", "our Limit", "unknown", "the Sora copy",
                                             "a companion", "an enemy", "a turret", "another ally"};
std::uint32_t g_hitSides[kHitSides] = {}, g_hitSidesLogged = 0;
std::uint32_t g_copyHitsDropped = 0, g_copyHitsDroppedLogged = 0, g_copyDamageDropped = 0;
// TODO 1.84: hits by the copy while an enemy's script holds it (a grab, or a reaction command the friend pressed:
// Data Xigbar's sniper shots, made by his script, credited to the copy) only happen in our game, so they count here;
// the friend's game sends no claims meanwhile (GrabSyncOurSoraHeld). And the friend's claims it held back.
std::uint32_t g_heldCopyHits = 0, g_heldCopyDamage = 0, g_heldClaimsDropped = 0;

int HitSideOf(std::uintptr_t who, bool known) {
    if (!known || !who) return kHitUnknown;
    if (who == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) return kHitSora;  // any form: the form is the player
    // Its bike's shots and its skateboard's tricks: only our game makes them (TODO 1.50, 1.578).
    if (WorldSyncOwnRide(who) || WorldSyncOurBoard(who)) return kHitSora;
    if (who == PuppetCloneActor()) return kHitCopy;
    bool ourLimit = PuppetOurLimitRunning() || PuppetLimitCommand();
    if (MirrorFor(who)) return ourLimit ? kHitLimit : kHitCompanion;  // our Limit's partner runs locally
    std::uint32_t team = ReadAt<std::uint32_t>(who + 0x4DC);
    if (team == 2) return kHitEnemy;
    if (team == 3) return kHitTurret;
    if (team == 1 && ReadAt<std::uint32_t>(ExeBase() + game::kSummonState) == 2) return kHitSummon;
    if (team == 1 && ourLimit) return kHitLimit;
    return kHitOther;
}

// Research log (KH2COOP_CLAIM_LOG=1, TODO 1.1 / 1.40 / 4.4): who dealt each hit on an enemy. "stale" = no
// RecordAttacker for this hit, the enemy's last attacker (enemy+0xD38) is shown instead.
std::uint32_t g_claimLogs = 0;

std::uintptr_t LastAttacker(std::uintptr_t enemy) {
    return DecodeHandle(ReadAt<std::uint32_t>(enemy + 0xD38));
}

const char* AttackerKind(std::uintptr_t who) {
    std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    return !who ? "none" : who == sora ? "our Sora" : who == PuppetCloneActor() ? "the Sora copy"
           : MirrorFor(who) ? "a companion" : "other";
}

// Host side: the HP our enemies lose in our own game (who hit them here).
void LogHostHit(std::uintptr_t enemy, int damage, std::uintptr_t who, bool known, bool dropped) {
    if (g_claimLogs >= 300 || ReadAt<std::uint32_t>(enemy + 0x4DC) != 2) return;
    ++g_claimLogs;
    if (!known) who = LastAttacker(enemy);
    Log("hit: %s exe+0x%llX -%d, attacker %s exe+0x%llX %s team %d%s%s", Model(ObjId(enemy)),
        static_cast<unsigned long long>(enemy - ExeBase()), damage, AttackerKind(who),
        static_cast<unsigned long long>(who ? who - ExeBase() : 0), who ? Model(ObjId(who)) : "-",
        who ? static_cast<int>(ReadAt<std::uint32_t>(who + 0x4DC)) : -1, known ? "" : " (stale)",
        dropped ? " (dropped: the friend's claims carry it)" : "");
}

void LogClaimAttacker(const LocalEnemy& le, int damage, std::uintptr_t who, bool known, int side, bool sent) {
    if (g_claimLogs >= 200) return;
    ++g_claimLogs;
    if (!known) who = LastAttacker(le.actor);
    Log("claim: our#%u %s -%d, attacker %s exe+0x%llX %s team %d%s: %s (%s)", le.netId, Model(le.objId), damage,
        AttackerKind(who), static_cast<unsigned long long>(who ? who - ExeBase() : 0), who ? Model(ObjId(who)) : "-",
        who ? static_cast<int>(ReadAt<std::uint32_t>(who + 0x4DC)) : -1, known ? "" : " (stale)",
        sent ? "sent" : "dropped", kHitSideName[side]);
}

void LogHitSides() {
    if (g_host) {
        std::uint32_t seen = g_copyHitsDropped + g_heldCopyHits + g_hitsPlayed + g_hitsHpOnly;
        if (seen == g_copyHitsDroppedLogged) return;
        g_copyHitsDroppedLogged = seen;
        Log("world: hits by the friend's Sora copy dropped here so far: %u (%u damage; its claims carry them); "
            "counted while a script held it: %u (%u damage); the friend's hits played whole %u, taken as HP only %u",
            g_copyHitsDropped, g_copyDamageDropped, g_heldCopyHits, g_heldCopyDamage, g_hitsPlayed, g_hitsHpOnly);
        return;
    }
    std::uint32_t total = 0;
    for (std::uint32_t n : g_hitSides) total += n;
    if (total == g_hitSidesLogged) return;
    g_hitSidesLogged = total;
    char buf[400];
    int len = 0;
    for (int i = 0; i < kHitSides && len < static_cast<int>(sizeof(buf)) - 40; ++i)
        if (g_hitSides[i])
            len += std::snprintf(buf + len, sizeof(buf) - len, "%s%s %u", len ? ", " : "", kHitSideName[i],
                                 g_hitSides[i]);
    Log("world: hits on bound enemies so far by attacker (claimed: our Sora, summon, Limit, unknown%s): %s",
        g_ownHitsOnly ? "; the rest dropped" : "; all claimed, KH2COOP_OWN_HITS_ONLY=0", buf);
}

void WorldSyncAttackerRecorded(std::uintptr_t enemy, std::uintptr_t attacker) {
    if (g_recordingClaim) return;
    g_recEnemy = enemy;
    g_recAttacker = attacker;
}

bool WorldSyncDropsOurHits(std::uintptr_t actor) {
    return g_on && !g_host && actor == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead) && HostFresh() &&
           WorldSyncHostOwnsOurHits();
}

bool WorldSyncBlocksDamage(std::uintptr_t actor, int damage, int react, int stat) {
    bool known = false;
    std::uintptr_t who = HitAttacker(actor, &known);
    if (!g_on) return false;
    if (stat && !LocalFor(actor)) return false;  // a part's HP: only an enemy we track (TODO 1.277)
    if (g_host) {
        if (g_playingHit) return false;  // the friend's hit, played whole: its HP is taken here by the game's own rules
        if (WorldSyncSkipAi(actor)) {  // our companion playing the friend's Limit partner: it's in a Limit there
            ++g_partnerDamageDropped;
            return true;
        }
        // The friend's Sora copy replays the friend's attacks here; the friend's own game claims the hits it saw
        // (also its Limit partner's, which our companion replays).
        bool drop = g_ownHitsOnly && known && who && (who == PuppetCloneActor() || BorrowFor(who));
        if (drop && who == PuppetCloneActor() && GrabSyncCopyHeld()) {  // a script holds the copy: only here (1.84)
            drop = false;
            ++g_heldCopyHits;
            g_heldCopyDamage += damage;
            Log("world: the friend's Sora copy hit %s for %d while a script held it: counted here (%u so far)",
                Model(ObjId(actor)), damage, g_heldCopyHits);
        }
        if (drop && who == PuppetCloneActor() && PuppetHostOnlyHit()) {  // the friend's game has no such attack (1.448)
            drop = false;
            static std::uint32_t logs = 0;
            if (logs++ < 60)
                Log("world: the friend's Sora copy hit %s for %d with an attack only our game makes: counted here",
                    Model(ObjId(actor)), damage);
        }
        if (drop) {
            ++g_copyHitsDropped;
            g_copyDamageDropped += damage;
        }
        if (g_claimLog) LogHostHit(actor, damage, who, known, drop);
        return drop;
    }
    if (WorldSyncSkipAi(actor)) {
        ++g_blockedDamage;
        return true;
    }
    if (LocalEnemy* le = LocalFor(actor)) {
        if (le->vanished) return true;  // being removed: a hit now must not kill it (EXP, drops)
        if (le->killed) return false;
        // A boss running its own brain for a shared move (Final Xemnas's desperation move) plays the move on our
        // Sora in our game: the hits of our copy of the move count here, as in one-player play, and aren't claimed
        // (the host's game plays its own). His script lets go of our Sora only after the move's last hit drops his HP
        // (98 -> 1); with every hit blocked our Sora stayed held (two-PC run 2026-10-22, TODO 1.114). After the
        // move the host's HP is applied again. A hit that would kill him leaves 1 HP: his death is the host's.
        if (le->bound && OwnBrain(actor)) {
            if (stat) return false;  // a part of a boss running its own brain here: counted here, as the hits below
            int hp = Hp(actor);
            if (hp > 0 && damage >= hp) {
                PuppetApplyHp(actor, 1 - hp, react);
                Log("world: our#%u %s runs its own brain: our hit for %d left it at 1 HP (its death is the host's)",
                    le->netId, Model(le->objId), damage);
                return true;
            }
            Log("world: our#%u %s runs its own brain: our hit for %d counts here (HP %d -> %d), not claimed",
                le->netId, Model(le->objId), damage, hp, hp - damage);
            return false;
        }
        if (le->bound) {
            int side = HitSideOf(who, known);
            bool send = !g_ownHitsOnly || side < kHitDropped;
            if (send && side == kHitSora && GrabSyncOurSoraHeld()) {  // the host's game counts those (1.84)
                send = false;
                ++g_heldClaimsDropped;
                Log("world: our Sora hit our#%u %s for %d while the host's script held it: not claimed, the host's "
                    "game counts it (%u so far)", le->netId, Model(le->objId), damage, g_heldClaimsDropped);
            }
            if (g_hitClaimFor == actor) {  // this hit goes to the host whole (WorldSyncClaimHit), with what it took here
                if (send) g_hitClaimOut.taken += damage;
                send = false;
            }
            ++g_hitSides[side];
            if (g_claimLog) LogClaimAttacker(*le, damage, who, known, side, send);
            if (send) SendClaim(le->bound, damage, react, stat);
        }
        return le->bound || le->parked;
    }
    // Our own Sora: while the host's world is live, only its enemies hurt us
    // (their hits on our copy arrive through the forwarded-hit path, which
    // calls the game's HP change directly and doesn't come through here).
    if (actor == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead) && HostFresh()) {
        if (!WorldSyncHostOwnsOurHits()) {  // the Light Cycle's stand-in
            ++g_ownDamageKept;
            return false;
        }
        ++g_ownDamageDropped;
        return true;
    }
    return false;
}

// Our save is in play: kInField 1 for kSettleFrames in a row. At the title the records hold the new-game set while kNow
// keeps the last room (F1286), and a load's first frames never count (TODO 3.28).
bool WorldSyncSaveInPlay() { return g_inPlayFrames >= kSettleFrames; }

void WorldSyncFrame() {
    ++g_frame;  // also with world sync off: the debug boss HP window counts frames
    if (!g_on) return;
    __try {
        if (g_parityMs) ParityFrame();
        std::uint8_t inField = ReadAt<std::uint8_t>(ExeBase() + game::kInField);
        if (inField && !g_lastInField) {  // a load just finished: new room instance, old actors are gone
            ++g_instance;
            ResetRoom(RoomKey());
            g_claimCount = 0;
            if (!g_host) UnbindAll("our room was loaded");
        }
        g_lastInField = inField;
        g_inPlayFrames = inField == 1 ? g_inPlayFrames + 1 : 0;
        AgeEnemies();
        if (g_host) {
            if (g_claimCount && g_updatesThisFrame) PlayHitClaims();
            if (ReadAt<std::uint8_t>(ExeBase() + game::kNow) != 0xFF) SendWorld(), SendParts();
            UpdateBorrows();
        } else {
            UpdateMirrors();
            if (g_ownLimit && g_partnerLimit)
                for (std::uintptr_t p : g_ourPartners)
                    if (p) SendPartner(p);
            BindEnemies();
            if (g_frame % 600 == 0) {
                LogCensus();
                LogOneBrain();
                Log("world: companion writes %u, companion damage blocked %u | enemies bound %u, killed %u, removed %u, "
                    "parked %u, claims sent %u, local hits on our Sora dropped %u (kept, no copy of us anywhere: %u), fast enemies pushed ahead %u, late host packets %u (samples kept %u, in time to be shown %u, too old %u), "
                    "HP bar calls %u, motion clocks set %u, copies from birth %u (brain on after the wait %u), "
                    "frames a copy attached before the host's was held in place %u, shutdown starts %u, "
                    "entries freed %u, deaths held (script gone) %u | host entities left out of our full list %u, "
                    "dropped from it after %u whole frames without them %u, after %u frames with no sample %u",
                    g_mirrorWrites, g_blockedDamage, g_binds, g_kills, g_vanished, g_parks, g_claimsSent,
                    g_ownDamageDropped, g_ownDamageKept, g_pushStarts, g_latePackets, g_lateKept, g_lateInTime, g_lateTooOld, g_barUpdates, g_clockFixes, g_bornCount, g_bornLate,
                    g_attachedAloneHeld, g_shutdowns, g_freedEntries, g_deathsHeld, g_remoteFull, kMissingFrames,
                    g_removedMissed, kMissingFramesLossy, g_removedLossy);
            }
        }
        if (g_host && g_frame % 600 == 0 && g_claimsApplied) Log("world: friend's hits applied so far: %u; dropped, the enemy gone here: %u; dropped, its script gone: %u", g_claimsApplied, g_claimsStale, g_deathsHeld);
        if (g_host && g_frame % 600 == 0 && g_framesInParts)
            Log("world: frames sent in more than one part so far: %u (%u parts in all)", g_framesInParts, g_partsSent);
        if (g_host && g_frame % 600 == 0 && g_partnerDamageDropped)
            Log("world: hits on our companion while it played the friend's Limit partner, dropped: %u", g_partnerDamageDropped);
        if (g_frame % 1800 == 0) LogHitSides();
        WorldMirrorFrame();
        ReactionSyncFrame();
        GrabSyncFrame();
        SharedMoveFrame();
        LimitSyncFrame();
        CopyBladeFrame();
        PeerSoraFrame();
        GearShareFrame();
        CopySheetFrame();
        CompanionSyncFrame();
        MissionSyncFrame();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int logged = 0;
        if (logged++ < 20) Log("world sync: exception in frame update");
    }
    g_updatesThisFrame = 0;
}

void WorldSyncDiag(WorldDiag& out) {
    int hostEnemies = 0, bound = 0;
    for (int i = 0; i < g_remoteCount; ++i)
        if (g_remote[i].kind == kKindEnemy) ++hostEnemies;
    for (int i = 0; i < g_enemyCount; ++i)
        if (g_enemies[i].bound) ++bound;
    out = WorldDiag {g_on, g_host, g_host ? g_enemyCount : hostEnemies, g_enemyCount, bound, g_partsLastFrame,
                     g_lastPacketMs ? AvatarLinkNowMs() - g_lastPacketMs : 0xFFFFFFFFu};
}

}  // namespace kh2coop
