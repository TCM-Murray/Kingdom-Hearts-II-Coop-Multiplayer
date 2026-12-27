// A story fight's mission values are the host's and the friend's game shows them (TODO 1.22: "owned by the host and
// shown on the friend"; you, 2026-10-15: "Implement 1, 2 and 4", 1 = the mission gauges, timers and counters).
//
// The mission (the object at exe+0x2A0FF68, VERIFIED_OFFSETS 'Mission object') holds the HUD's timer, 3 counters and
// 3 gauges: Data Demyx's 30 s timer and clone counter, Luxord's two time gauges, the 1000 Heartless count. Both games
// run the mission's own script (scene_sync.cpp), but much of what changes the values didn't run in the friend's game:
// the bosses' scripts are skipped there (one brain; Data Demyx's B_EX120_HB_LV99 sets up his timer and counter, Luxord's
// B_EX150_LV99 drains his gauges every frame), and the engine changes some values itself (prizes, beaten enemies). So
// the friend's HUD showed other values or none, and its mission could end or fail on its own.
// Here:
//   host:   sends its mission's values every frame ("KH2N"): which mission (its file name, +0x40) in which room, the
//           timer (exe+0xABB850..0xABB868: clock, pause bits, start, duration, value, state, mode), each counter's and
//           gauge's flags, value and maximum.
//   friend: while the host's packets are fresh and name the same mission in our room ("the host owns it here"):
//           - each counter and gauge in use on both sides takes the host's value through the game's own setter
//             (exe+0x3FA230 counter, exe+0x3FA310 gauge), so the HUD moves and our mission script gets the same
//             "empty" / "full" signals (triggers 0xE / 0x7B, 0x88 / 0x89) the host's got;
//           - our own scripts' value calls (set, add, increment, decrement count; set, add gauge, ratio; a counter's
//             digit) are held: the host's values count. Logged, and so is a value our game changed by itself (a prize,
//             a beaten enemy), so a playthrough shows which of the friend's own contributions are lost;
//           - our own Sora's prize pickup (exe+0x3DC650, the game's own player alone; with trap 4/9, held here, the only
//             caller of the gauge add exe+0x3FB3A0, L2032) goes to the host, which adds it (TODO 1.272, your pick
//             2026-11-23; Hostile Program's clusters, F826). Only the pickup's own change, read around it by our hook:
//             our game changes a gauge in other ways too (Bailey's GATES 100 -> 0 at 4 s, TODO 1.405), and those stay
//             ours, replaced by the host's value. A counter isn't sent (a beaten enemy is counted in both games), but
//             our Sora's coins and Phil's orbs are, each for one of the host's own (OwnMedal, TODO 1.462, 1.478);
//           - the timer: paused and unpaused with the host's (pause bit 2), and set to the host's value when it is
//             more than 15 frames off (its start, from the clock, so the game's own countdown goes on from there);
//             never while ours is paused: it stays frozen, then jumps (TODO 1.196).
//   The bosses' setup calls (show the HUD, set the timer, a counter's start and end, information messages) are run
//   on the friend's copy of the boss by world_mirror.cpp; the mission's failure is the host's (scene_sync.cpp).
// A Mushroom XIII challenge (a mission whose file name has _KINOKO_, TODO 1.462): its script files the record on the
// signals its Mushroom or its timer sends, only ever in the host's game. The host sends each with the score and time it
// comes with; the friend's game sets those and runs the signal, so each save files its own record. Counter 1 is the
// save's own record there: each game keeps its own.
// MISSION_SYNC=0 in kh2coop.ini turns it off (both PCs).

#include "mission_sync.hpp"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "avatar_link.hpp"
#include "common.hpp"
#include "game.hpp"
#include "link_watch.hpp"
#include "puppet.hpp"
#include "scene_sync.hpp"
#include "world_census.hpp"

namespace kh2coop {
namespace {

constexpr std::uint32_t kMagic = 0x4E32484B;  // "KH2N"
constexpr std::uint16_t kVersion = 7;  // v2: the other player's counter (TODO 1.291); v3: the friend's medals (1.292); v4: presents; v5: presents
                                       // held; v6: a challenge's end, coins (1.462); v7: Phil's orbs (1.478)
constexpr std::uintptr_t kMissionFlags = 4;     // bit 2: the setters are off (exe+0x3A39F0); 0x14: ended or failed
constexpr std::uint32_t kSettersOff = 4, kEnded = 0x14;
constexpr std::uintptr_t kMissionName = 0x40;   // its file's name, e.g. "B_EX150_LV99"
// 3 counters at +0x160 (0x50 apart), 3 gauges at +0x250 (0x48 apart); in each: +0x18 flags (bit 0 in use, bit 4
// turned off), +0x24 maximum, +0x38 value (counter: int, gauge: float).
constexpr std::uintptr_t kCounters = 0x160, kCounterSize = 0x50, kGauges = 0x250, kGaugeSize = 0x48;
constexpr std::uintptr_t kSlotFlags = 0x18, kSlotMax = 0x24, kSlotValue = 0x38;
constexpr std::uint32_t kSlotOn = 1, kSlotOff = 0x10;
// The mission timer: u32 clock (+1 a frame unless a pause bit is set), pause bits, start (the clock then), duration
// and value (frames), state (1 starting, 2 running, 0 stopped), u8 mode (1 counts down).
constexpr std::uintptr_t kTimer = 0xABB850;
constexpr std::uintptr_t kTimerClock = 0, kTimerPause = 4, kTimerStart = 8, kTimerDuration = 0xC, kTimerValue = 0x10,
                         kTimerState = 0x14, kTimerMode = 0x18;
constexpr std::uint32_t kMissionPause = 2;  // exe+0x157130(2), the mission's pause_timer
constexpr int kTimerSlack = 15;             // frames
constexpr std::uintptr_t kCounterSet = 0x3FA230;  // (counter, int): clamps, signals 0xE at 0 and 0x7B at the maximum
constexpr std::uintptr_t kGaugeSet = 0x3FA310;    // (gauge, float): clamps, signals 0x88 at 0 and 0x89 at the maximum
using PFN_CounterSet = void(__fastcall*)(std::uintptr_t, std::int32_t);
using PFN_GaugeSet = void(__fastcall*)(std::uintptr_t, float);
constexpr ULONGLONG kFreshMs = 1000;
constexpr std::uint32_t kTagInt = 0x544E4940, kTagFloat = 0x544C4640;  // "@INT" "@FLT"

#pragma pack(push, 1)
struct Slot {
    std::uint32_t flags;
    std::uint32_t value;  // int, or a gauge's float bits
    std::int32_t max;
};
struct Packet {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t seq;
    std::uint8_t world, room;
    std::uint16_t programs[3];
    std::uint8_t present, mode;  // a mission is there; the timer's mode
    std::uint32_t flags, name;   // the mission's flags (+4) and its name's hash
    std::uint32_t pause;
    std::int32_t duration, value, state;
    Slot counters[3], gauges[3];
    std::int32_t extra;  // the friend's Sora's count for kPlayerCounters, -1 = none
};
// Friend -> host, reliable: our own Sora's pickup changed a gauge (TODO 1.272). The state packet's magic, told apart by
// its size and by who gets it.
struct OwnGauge {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t name;  // the mission's name hash
    std::uint8_t world, room, gauge;
    float delta;
};
// Friend -> host, reliable: our own Sora took medals or presents from our floor (TODO 1.292), where it stood.
struct OwnMedal {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t name;  // the mission's name hash
    std::uint8_t world, room, count, kind;  // kind 0 medals: count = pickups; kind 1 presents: count = our Sora holds now
    float x, y, z;
};
// Host -> friend, reliable: a signal that ends a challenge, and what it ends with (TODO 1.462).
struct EndSignal {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t name;  // the mission's name hash
    std::uint8_t world, room;
    std::int32_t signal, arg;
    std::int32_t score, time;  // counter 0, the timer's value
};
#pragma pack(pop)
static_assert(sizeof(OwnGauge) != sizeof(Packet) && sizeof(OwnMedal) != sizeof(Packet) &&
                  sizeof(OwnMedal) != sizeof(OwnGauge),
              "the host's three are told apart by size");
static_assert(sizeof(EndSignal) != sizeof(Packet), "the friend's two are told apart by size");
// The mission's +0x6A0 (L2033): the game's own gauge set exe+0x3FBCB0 does nothing while it is non-zero.
constexpr std::uintptr_t kMissionGaugeHold = 0x6A0;

bool g_on = false, g_host = false;
std::uint64_t g_frame = 0;
std::uint32_t g_seq = 0;
std::uint32_t g_loggedName = 0;  // the mission whose name we logged last (both sides)
// Host: the values sent last frame, to log the changes that aren't a boss's steady drain (who changes what, for the
// playthrough logs).
Packet g_prevSent {};
bool g_prevValid = false;
int g_changeLines = 0;
std::uintptr_t g_loggedMission = 0;
// Host: presents found none left for (our game counted them already: 'count nothing', TODO 1.292), never asked for
// again until the mission starts, restarts or ends (LogMissionChange) or the friend's packets name another. A present
// ask still waiting then (g_friendHolds) is dropped too, or it would land in the new mission as a shortfall.
int g_friendShort = 0, g_friendHolds = -1;
// Host: the friend's pickups not added yet (they come with the link's packets and wait for our frame code), with the
// mission and room they were picked up in. Numbers only: nothing of the game's is kept.
float g_friendAdds[3] {};
std::uint32_t g_friendAddsName = 0, g_friendAddsPlace = 0, g_friendAdded = 0;
int g_addLogs = 0;

// Friend.
Packet g_hostPacket {};
bool g_haveHost = false;
ULONGLONG g_hostAt = 0;
std::uint32_t g_lastSeq = 0;
bool g_owning = false;
std::uintptr_t g_ownedMission = 0;
std::uint32_t g_ownedName = 0;
struct Last {
    std::uint32_t value;
    bool valid;
};
Last g_last[2][3];               // [gauge?][slot]: the value our setter left, to tell when our game changed it since
std::uint32_t g_mismatchLogged;  // bits: slots whose use differed from the host's (logged once per mission)
bool g_timerMismatchLogged = false;
int g_timerMismatchFrames = 0;  // frames in a row the timers differed (one starts a frame before the other)
std::uint32_t g_applied = 0, g_localChanges = 0, g_held = 0, g_timerMoves = 0, g_timerPauses = 0;
int g_heldLogs = 0, g_changeLogs = 0, g_moveLogs = 0, g_pausedLogs = 0;
std::uint32_t g_ownSent = 0;  // our Sora's gauge pickups sent to the host
int g_ownLogs = 0;
bool g_timerPaused = false;  // our timer was paused last frame (ApplyTimer leaves it alone then)
std::uint64_t g_statsTick = 0;

// The host's challenge ends that came and wait for our frame code. Each killed copy sends a 75 too (F1403): room for a
// screen full of them in one frame, before the 174 that files the record.
constexpr int kMaxEnds = 32;
EndSignal g_ends[kMaxEnds] {};
int g_endCount = 0;

struct Place {
    std::uint8_t world, room;
    std::uint16_t programs[3];
};

Place Here() {
    std::uintptr_t now = ExeBase() + game::kNow;
    Place p {ReadAt<std::uint8_t>(now), ReadAt<std::uint8_t>(now + 1), {}};
    for (int i = 0; i < 3; ++i) p.programs[i] = ReadAt<std::uint16_t>(now + 4 + 2 * i);
    return p;
}

// The mission object, or 0. One we can't read counts as none: every read of it lies within +0x6A4 (kMissionGaugeHold),
// under a page, so its two ends prove each page.
std::uintptr_t Mission() {
    std::uintptr_t m = ReadAt<std::uintptr_t>(ExeBase() + game::kMission);
    std::uint32_t probe = 0;
    return m && ReadAny(m, &probe) && ReadAny(m + kMissionGaugeHold, &probe) ? m : 0;
}

void MissionName(std::uintptr_t m, char (&out)[33]) {
    out[0] = 0;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(m + kMissionName), 32);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
    out[32] = 0;
    for (char& c : out) {
        if (!c) break;
        if (c < 0x20 || c > 0x7E) c = '?';
    }
}

std::uint32_t HashText(const char* text) {
    std::uint32_t h = 2166136261u;
    for (const char* c = text; *c; ++c) h = (h ^ static_cast<std::uint8_t>(*c)) * 16777619u;
    return h;
}

// The file's name without its folder: the folder is the game's language ('msn/us/TT08_MS701.bar' in an English game,
// 'msn/sp/TT08_MS701.bar' in a Spanish one; two-PC run 2026-10-15: the friend's game never took the host's mission).
std::uint32_t NameHash(std::uintptr_t m) {
    char name[33];
    MissionName(m, name);
    const char* file = name;
    for (const char* c = name; *c; ++c)
        if (*c == '/') file = c + 1;
    return HashText(file);
}

bool IsChallenge(std::uintptr_t m) {
    char name[33];
    MissionName(m, name);
    return std::strstr(name, "_KINOKO_") != nullptr;
}
constexpr int kRecordCounter = 1;  // a challenge's: the save's own record

std::uintptr_t CounterSlot(std::uintptr_t m, int i) { return m + kCounters + i * kCounterSize; }
std::uintptr_t GaugeSlot(std::uintptr_t m, int i) { return m + kGauges + i * kGaugeSize; }

Slot ReadSlot(std::uintptr_t slot) {
    return {ReadAt<std::uint32_t>(slot + kSlotFlags), ReadAt<std::uint32_t>(slot + kSlotValue),
            ReadAt<std::int32_t>(slot + kSlotMax)};
}

bool InUse(std::uint32_t flags) { return (flags & (kSlotOn | kSlotOff)) == kSlotOn; }

// ---- the other player's counter (TODO 1.291) ----
// A mission counter that shows the game's own player's count (its script reads trap_sysobj_player's) shows one Sora's.
// For the missions below both games show one more counter, the friend's Sora's, under the host's (your pick
// 2026-11-25; DECISIONS 'Exceptions to the general rules'). The game has three counter slots and these missions use
// them all (L2104), so ours is a copy of the source counter's YS::MISSION_COUNT in our memory, added to the mission's
// list of 2D parts: the game's own walks show and hide it with the rest (L2109), its widget reads its value through a
// pointer into our copy (L2110), and its row is the list's next one (the append's own rule), so it sits one counter
// lower in the source's group and moves with it when the INFO bar pushes the rows down (F924). Its value: the copy's
// actor field in the host's game, the host's packet in the friend's.
struct PlayerCounter {
    const char* file;      // the mission file, without its language folder
    int source;            // the counter that shows our own Sora's count
    std::uintptr_t field;  // the Sora actor's field it counts
    int labelSprite;       // the source sequence's label sprite, -1: ours shows the source's label
    int labelShift;        // texel rows lower that ours takes its label (tools/make_roxas/Labels.cs draws it there)
};
constexpr PlayerCounter kPlayerCounters[] = {
    // the Grim Reaper (Harbor 10/01): medals (F918, F922); labels SORA (the game's) / ROXAS (L2112, L2433); TODO 1.291
    {"CA01_MS204.bar", 0, 0xD1C, 0, 19},
};
constexpr std::uintptr_t kCountVtable = 0x5C4248;            // YS::MISSION_COUNT (L2104)
constexpr std::uintptr_t kParts = 0x3D0, kPartCount = 0x418;  // the mission's 2D parts: pointers, s32 count (L2109)
constexpr int kMaxParts = 9;
constexpr std::uintptr_t kCountEvent = 0x1C, kCountWarnAt = 0x28, kCountWarnText = 0x34, kCountRow = 0x30,
                         kCountImage = 0x8, kCountSequence = 0x10, kCountWidget = 0x40;
constexpr std::uint32_t kPartShown = 4, kPartWarned = 8, kPartDisabled = 0x10;
constexpr int kPartShow = 2, kPartHide = 3;     // YS::MISSION_COUNT's vtable slots (L2105)
alignas(16) std::uint8_t g_extra[kCounterSize];  // static: its widget reads +0x38 and +0x24 every frame (L2110)
const PlayerCounter* g_extraRow = nullptr;      // set while g_extra is in a mission's list
int g_extraLogs = 0;

std::uintptr_t Extra() { return reinterpret_cast<std::uintptr_t>(g_extra); }
template <typename T>
T& ExtraField(std::uintptr_t offset) {
    return *reinterpret_cast<T*>(Extra() + offset);
}

// Our counter's label: a copy of the source's sequence (a SEQD, read in place, L2113) with the label sprite moved
// labelShift texel rows down, where tools/make_roxas/Labels.cs draws ROXAS (the source's spot says SORA).
// SEQD header (u32): [0] magic, [2] sprite count, [3] their offset (0x2C each: palette, u0, v0, u1, v1, ...),
// [10] animation group count, [11] their offset (0x24 each, the file's last section).
constexpr std::uint32_t kSeqdMagic = 0x44514553;  // "SEQD"
constexpr std::uint32_t kSeqdSprite = 0x2C, kSeqdAnimGroup = 0x24;
alignas(16) std::uint8_t g_extraSeq[0x4000];  // static: the widget's player reads it every frame; a new copy is the
                                              // same mission's same bytes (one row per mission file)
// Null when moved, else why not (logged). The mission's files are in the file heap (bench 2026-11-25: a known area).
const char* RelabelExtra(const PlayerCounter& row) {
    const std::uintptr_t seq = ExtraField<std::uintptr_t>(kCountSequence);
    std::uint32_t h[12];
    if (!KnownArea(seq, sizeof(h))) return "its header is outside the known areas";
    std::memcpy(h, reinterpret_cast<const void*>(seq), sizeof(h));
    const std::uint64_t size = h[11] + static_cast<std::uint64_t>(h[10]) * kSeqdAnimGroup;
    const std::uint64_t sprite = h[3] + static_cast<std::uint64_t>(row.labelSprite) * kSeqdSprite;
    if (h[0] != kSeqdMagic) return "not a SEQD";
    if (size > sizeof(g_extraSeq) || static_cast<std::uint32_t>(row.labelSprite) >= h[2] || sprite + kSeqdSprite > size)
        return "an unexpected size or sprite count";
    if (!KnownArea(seq, static_cast<std::uint32_t>(size))) return "its end is outside the known areas";
    std::memcpy(g_extraSeq, reinterpret_cast<const void*>(seq), static_cast<std::size_t>(size));
    auto* uv = reinterpret_cast<std::int32_t*>(g_extraSeq + sprite);
    uv[2] += row.labelShift;  // v0
    uv[4] += row.labelShift;  // v1
    ExtraField<std::uintptr_t>(kCountSequence) = reinterpret_cast<std::uintptr_t>(g_extraSeq);
    return nullptr;
}

const PlayerCounter* PlayerCounterRow(std::uintptr_t m) {
    const std::uint32_t name = NameHash(m);
    for (const PlayerCounter& row : kPlayerCounters)
        if (HashText(row.file) == name) return &row;
    return nullptr;
}

bool Listed(std::uintptr_t m, std::uintptr_t part) {
    const std::int32_t n = ReadAt<std::int32_t>(m + kPartCount);
    for (std::int32_t i = 0; i < n && i < kMaxParts; ++i)
        if (ReadAt<std::uintptr_t>(m + kParts + 8 * i) == part) return true;
    return false;
}

// The HUD layer a widget was made in: exe+0x166950 keeps its task at +0x18 and the layer at the task's +0x18 (L2110).
std::uintptr_t WidgetLayer(std::uintptr_t widget) {
    std::uintptr_t task = 0, layer = 0;
    return widget && ReadAny(widget + 0x18, &task) && task && ReadAny(task + 0x18, &layer) ? layer : 0;
}

void CallPart(int slot) {  // through our copy's vtable: the game's YS::MISSION_COUNT (checked when copied)
    using PFN_Part = void(__fastcall*)(std::uintptr_t);
    const std::uintptr_t vtable = ExtraField<std::uintptr_t>(0);
    reinterpret_cast<PFN_Part>(ReadAt<std::uintptr_t>(vtable + 8 * slot))(Extra());
}

// Host: what the friend's counter shows, or -1 (not one of ours, no copy).
std::int32_t ExtraValueHost(std::uintptr_t m) {
    const PlayerCounter* row = m ? PlayerCounterRow(m) : nullptr;
    const std::uintptr_t copy = row ? PuppetCloneActor() : 0;
    std::int32_t value = -1;
    return copy && ReadAny(copy + row->field, &value) ? value : -1;
}

// Both games, each frame in the field. value < 0: no news (the shown one stays).
void ExtraCounterFrame(std::uintptr_t m, std::int32_t value) {
    if (!m) return;
    if (!Listed(m, Extra())) {
        // Not in this mission's list: none of ours yet, or a new mission (its constructor emptied the list). A widget
        // our copy had belongs to the old list now, as the game's own counters' do (the room's HUD teardown frees
        // them, L2110): forgotten, never hidden.
        if (g_extraRow) {
            ExtraField<std::uintptr_t>(kCountWidget) = 0;
            g_extraRow = nullptr;
        }
        const PlayerCounter* row = PlayerCounterRow(m);
        if (!row || value < 0) return;  // not one of ours, or no other player
        const std::uintptr_t source = CounterSlot(m, row->source);
        const std::int32_t n = ReadAt<std::int32_t>(m + kPartCount);
        // The mission's loader set the source up and listed it (its look loaded, the game's class); the list has room.
        if (!InUse(ReadAt<std::uint32_t>(source + kSlotFlags)) || !ReadAt<std::uintptr_t>(source + kCountImage) ||
            ReadAt<std::uintptr_t>(source) != ExeBase() + kCountVtable || !Listed(m, source) || n < 0 || n >= kMaxParts)
            return;
        std::memcpy(g_extra, reinterpret_cast<const void*>(source), kCounterSize);  // its look, group, digits, maximum
        ExtraField<std::uint32_t>(kSlotFlags) &= ~(kPartShown | kPartWarned);
        ExtraField<std::uintptr_t>(kCountWidget) = 0;
        ExtraField<std::int32_t>(kCountEvent) = -1;  // none of the source's mission events at 0 or the maximum (L2111)
        ExtraField<std::int32_t>(kCountWarnAt) = 0;  // no warning blink or message (L2111)
        ExtraField<std::int32_t>(kCountWarnText) = 0;
        ExtraField<std::int32_t>(kCountRow) = n + 3;  // the append's own rule (L2109): the next row in its group
        ExtraField<std::int32_t>(kSlotValue) = value;
        const std::uintptr_t sequence = ExtraField<std::uintptr_t>(kCountSequence);
        const char* kept = row->labelSprite >= 0 ? RelabelExtra(*row) : "none in its row";
        *reinterpret_cast<std::uintptr_t*>(m + kParts + 8 * n) = Extra();
        *reinterpret_cast<std::int32_t*>(m + kPartCount) = n + 1;
        g_extraRow = row;
        if (g_extraLogs++ < 20)
            Log("mission sync: the other player's counter added to mission '%s' (counter %d's look, row %d, value %d, "
                "label %s%s; its sequence at 0x%llX, %s)", row->file, row->source, n + 3, value,
                kept ? "the source's: " : "moved", kept ? kept : "", static_cast<unsigned long long>(sequence),
                KnownArea(sequence, 4) ? "a known area" : "outside the known areas");
    }
    const std::uintptr_t source = CounterSlot(m, g_extraRow->source);
    const std::uint32_t sourceFlags = ReadAt<std::uint32_t>(source + kSlotFlags);
    std::uint32_t& flags = ExtraField<std::uint32_t>(kSlotFlags);
    flags = (flags & ~kPartDisabled) | (sourceFlags & kPartDisabled);  // the source's 4/44 disable is ours too (L2109)
    const std::uintptr_t sourceWidget = ReadAt<std::uintptr_t>(source + kCountWidget);
    const bool sourceShown = (sourceFlags & kPartShown) && sourceWidget;
    const bool shown = (flags & kPartShown) || ExtraField<std::uintptr_t>(kCountWidget);
    if (shown && !sourceShown) {
        CallPart(kPartHide);  // the source hidden alone (4/44): ours too (a list walk hides both at once)
        if (g_extraLogs++ < 20) Log("mission sync: the other player's counter hidden with counter %d", g_extraRow->source);
    } else if (!shown && sourceShown) {
        // Shown with the source, in the HUD layer its widget is in (ours is made in the current one, L2110).
        const std::uintptr_t layer = ReadAt<std::uintptr_t>(ExeBase() + game::kHudSystem);
        if (layer && layer == WidgetLayer(sourceWidget)) {
            CallPart(kPartShow);
            if (g_extraLogs++ < 20) Log("mission sync: the other player's counter shown with counter %d", g_extraRow->source);
        }
    }
    if (value >= 0) reinterpret_cast<PFN_CounterSet>(ExeBase() + kCounterSet)(Extra(), value);
}

const char* ValueText(bool gauge, std::uint32_t v, char* buf, int size) {
    if (gauge) {
        float f;
        std::memcpy(&f, &v, sizeof(f));
        std::snprintf(buf, size, "%.3f", f);
    } else {
        std::snprintf(buf, size, "%d", static_cast<std::int32_t>(v));
    }
    return buf;
}

void LogMissionChange(std::uintptr_t m) {
    std::uint32_t name = m ? NameHash(m) : 0;
    if (m == g_loggedMission && name == g_loggedName) return;
    g_loggedMission = m;
    g_loggedName = name;
    g_friendShort = 0;
    if (g_friendHolds >= 0)
        Log("mission sync: the friend's present pickup (its Sora holds %d) dropped: the mission changed here", g_friendHolds);
    g_friendHolds = -1;
    if (!m) return;
    char text[33];
    MissionName(m, text);
    Place here = Here();
    char uses[64];
    int n = 0;
    for (int i = 0; i < 3; ++i)
        n += std::snprintf(uses + n, sizeof(uses) - n, "%s%c", i ? "" : "counters ",
                           InUse(ReadAt<std::uint32_t>(CounterSlot(m, i) + kSlotFlags)) ? 'x' : '-');
    for (int i = 0; i < 3; ++i)
        n += std::snprintf(uses + n, sizeof(uses) - n, "%s%c", i ? "" : ", gauges ",
                           InUse(ReadAt<std::uint32_t>(GaugeSlot(m, i) + kSlotFlags)) ? 'x' : '-');
    Log("mission sync: mission '%s' in 0x%02X/0x%02X programs %u/%u/%u (%s)%s", text, here.world, here.room,
        here.programs[0], here.programs[1], here.programs[2], uses,
        g_host ? "; sending its timer, counters and gauges to the friend's game" : "");
}

// ---- host ----
// Counter changes, and gauge changes of 0.05 or more in one frame (Luxord drains both gauges 0.0037 a frame).
void LogHostChanges(const Packet& p) {
    bool same = g_prevValid && p.present && g_prevSent.present && p.name == g_prevSent.name;
    if (!same) g_changeLines = 0;
    for (int i = 0; same && i < 3 && g_changeLines < 300; ++i) {
        const Slot &c = p.counters[i], &pc = g_prevSent.counters[i];
        if (InUse(c.flags) && InUse(pc.flags) && c.value != pc.value) {
            ++g_changeLines;
            Log("mission sync: counter %d %d -> %d", i, static_cast<std::int32_t>(pc.value),
                static_cast<std::int32_t>(c.value));
        }
        const Slot &g = p.gauges[i], &pg = g_prevSent.gauges[i];
        float a, b;
        std::memcpy(&a, &pg.value, sizeof(a));
        std::memcpy(&b, &g.value, sizeof(b));
        if (InUse(g.flags) && InUse(pg.flags) && (b - a >= 0.05f || a - b >= 0.05f)) {
            ++g_changeLines;
            Log("mission sync: gauge %d %.3f -> %.3f (%+.3f)", i, a, b, b - a);
        }
    }
    g_prevSent = p;
    g_prevValid = true;
}

void SendState() {
    std::uintptr_t exe = ExeBase();
    std::uintptr_t m = Mission();
    if (!m && g_frame % 30 != 0) return;  // no mission: a word now and then, so the friend's game stops taking values
    Packet p {};
    p.magic = kMagic;
    p.version = kVersion;
    p.build = AvatarLinkBuild();
    p.seq = ++g_seq;
    Place here = Here();
    p.world = here.world;
    p.room = here.room;
    std::memcpy(p.programs, here.programs, sizeof(p.programs));
    p.extra = -1;
    __try {
        if (m) {
            p.present = 1;
            p.extra = ExtraValueHost(m);
            p.flags = ReadAt<std::uint32_t>(m + kMissionFlags);
            p.name = NameHash(m);
            for (int i = 0; i < 3; ++i) {
                p.counters[i] = ReadSlot(CounterSlot(m, i));
                p.gauges[i] = ReadSlot(GaugeSlot(m, i));
            }
        }
        std::uintptr_t t = exe + kTimer;
        p.pause = ReadAt<std::uint32_t>(t + kTimerPause);
        p.duration = ReadAt<std::int32_t>(t + kTimerDuration);
        p.value = ReadAt<std::int32_t>(t + kTimerValue);
        p.state = ReadAt<std::int32_t>(t + kTimerState);
        p.mode = ReadAt<std::uint8_t>(t + kTimerMode);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    AvatarLinkSendRaw(&p, sizeof(p));
    LogHostChanges(p);
}

// ---- friend ----
bool HostOwnsHere(bool throughSilence = false) {
    if (!g_on || g_host || !g_haveHost || (!throughSilence && GetTickCount64() - g_hostAt > kFreshMs)) return false;
    const Packet& h = g_hostPacket;
    if (!h.present || (h.flags & kEnded)) return false;
    std::uintptr_t exe = ExeBase();
    if (!ReadAt<std::uint8_t>(exe + game::kInField)) return false;
    Place here = Here();
    if (here.world != h.world || here.room != h.room || std::memcmp(here.programs, h.programs, sizeof(h.programs)) != 0)
        return false;
    std::uintptr_t m = Mission();
    return m && NameHash(m) == h.name;
}

// The prize pickup into a mission gauge, exe+0x3DC650(prize, amount, gauge) (the friend's pickups, TODO 1.405). Our
// hook adds the change the game's own call made to g_pickup; ApplySlot sends it once a frame (one packet per gauge).
constexpr std::uintptr_t kPrizeGauge = 0x3DC650;
constexpr std::uint8_t kPrizeGaugeBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30};
using PFN_PrizeGauge = void(__fastcall*)(std::uintptr_t prize, float amount, std::int32_t gauge);
PFN_PrizeGauge g_realPrizeGauge = nullptr;
float g_pickup[3] = {};  // our Sora's pickups per gauge since the last send

void __fastcall HookPrizeGauge(std::uintptr_t prize, float amount, std::int32_t gauge) {
    const std::uintptr_t m = g_on && !g_host && gauge >= 0 && gauge < 3 && HostOwnsHere() ? Mission() : 0;
    float before = 0.0f, after = 0.0f;
    const bool read = m && ReadAny(GaugeSlot(m, gauge) + kSlotValue, &before);
    g_realPrizeGauge(prize, amount, gauge);
    // the same mission still there, and a number both times (no pickup is sent from a mission that went in between)
    if (read && Mission() == m && ReadAny(GaugeSlot(m, gauge) + kSlotValue, &after) && before == before && after == after)
        g_pickup[gauge] += after - before;
}

// Friend: see the header. The change as our game made it (its own add already scaled it where the game does).
void SendOwnGauge(int i, float delta) {
    if (!(delta == delta) || delta == 0.0f) return;  // not a number, or nothing
    Place here = Here();
    OwnGauge p {kMagic, kVersion, AvatarLinkBuild(), g_ownedName, here.world, here.room, static_cast<std::uint8_t>(i), delta};
    AvatarLinkSendReliable(&p, sizeof(p));
    ++g_ownSent;
    if (g_ownLogs++ < 40)
        Log("mission sync: our Sora's pickup changed gauge %d by %+.3f: sent to the host's game to add", i, delta);
}

// ---- medals and presents (TODO 1.292) ----
// Two mission pickups, one rule. A medal (Port Royal's gold, F918) is an item in the medal manager's pool; each game's
// medals land in their own places (F1401, L2397). Its pickup (exe+0x40B420 / exe+0x40BEA0: the first player actor
// touching it) adds 1 to the taker's +0xD1C and sends signal 17, which the medallion missions count (F1400). A present
// (Halloween Town Square, F1013) is a PRIZE_BOX_NM object (0x883) a Heartless carrying one drops where it dies; the walk
// pickup exe+0x3F8400 (the player, or any fighter: a Heartless takes it too) runs the take exe+0x3F8770(box, taker):
// +1 on the taker's +0xD20, signal 81 for a Sora (F1403, L2399; the copy has +0x6C8 bit 7). The friend's own pickup
// takes its own game's item, and the host's twin lies elsewhere. So the friend's game sends each of its Sora's pickups,
// and the host's gives the one nearest that place on its floor to the friend's copy through the game's own give: its
// own signal counts it once and the item leaves the host's floor. None left there (your pick 2026-12-18 for presents):
// the host's game counted it already, or one of its Heartless holds it; nothing is counted.
constexpr std::uintptr_t kMedalManager = 0x2AE9E80;  // u64: the medal manager; its item pool at +0xBF8
constexpr std::uintptr_t kItemPool = 0xBF8, kPoolFirst = 0x10, kItemNext = 0x24;  // first item; next item's handle (F408)
constexpr std::uintptr_t kItemFlags = 0x28, kItemTaker = 0x48;  // bit 0: can be picked up; who it flies to (0: on the floor)
constexpr std::uintptr_t kGiveMedal = 0x40B670;                 // (actor, medal): flies to it, +0xD1C + 1, signal 17
constexpr std::uintptr_t kTakeBox = 0x3F8770;                   // (box, taker): flies to it; a present: +0xD20 + 1, signal 81
constexpr std::uintptr_t kBoxPickable = 0x3BA970;               // (box) -> bool: the walk pickup's own check
constexpr std::uintptr_t kBoxFlags = 0xBD0;                     // bit 2: taken (the walk pickup skips it)
constexpr std::uint32_t kPresentObj = 0x883;                    // PRIZE_BOX_NM
// A coin (Xaldin's Mushroom, TODO 1.462) is an item of the same kind of pool in its own manager. The pickup (the game's
// own player alone) makes it fly to the taker and adds 1 to counter 0: no signal, no count on the actor.
constexpr std::uintptr_t kCoinManager = 0x2AF8B90;
constexpr std::uintptr_t kCoinTouch = 0x42AC50;  // (manager, place, coin): each coin, each frame
constexpr std::uint8_t kCoinTouchBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x3D};
constexpr std::uintptr_t kFlyTo = 0x413650;      // (item, taker, 0)
using PFN_CoinTouch = void(__fastcall*)(std::uintptr_t, std::uintptr_t, std::uintptr_t);
PFN_CoinTouch g_realCoinTouch = nullptr;
// An orb of Phil's training (PRIZE_HE, TODO 1.478): the coin's twin, with its worth by the orb's type. The two types are two
// kinds here: the friend's big one is paid with a big one of the host's, wherever its small ones lie.
constexpr std::uintptr_t kOrbManager = 0x2AEA3D0;
constexpr std::uintptr_t kOrbTouch = 0x414600;   // (manager, place, orb): starts with the coin's bytes
constexpr std::uintptr_t kOrbWorth = 0x5D0478;   // int[2]: 10, 1
constexpr std::uintptr_t kItemType = 0x14;       // u8: 0 a big orb, 1 a small one
PFN_CoinTouch g_realOrbTouch = nullptr;
int g_coins = 0, g_orbs[2] = {};  // friend: our Sora's coins and orbs (by type) since the last frame's end
using PFN_Give = void(__fastcall*)(std::uintptr_t, std::uintptr_t);
enum Kind : std::uint8_t { kMedal, kPresent, kSignalled, kCoin = kSignalled, kBigOrb, kOrb, kKinds };  // the first ones have a signal and a count
struct Pickup {
    const char* name;      // for the log: "medal", "present"
    std::int32_t signal;   // the take's signal (exe+0x3AABE0)
    std::uintptr_t count;  // the taker's count of them
};
constexpr Pickup kPickups[kKinds] = {{"medal", 0x11, 0xD1C}, {"present", 0x51, 0xD20}, {"coin", 0, 0}, {"big orb", 0, 0}, {"orb", 0, 0}};
constexpr int kMaxItems = 256;
std::uintptr_t g_medalHead = 0;  // both: our player body at the last frame's end, and its counts then
std::int32_t g_seen[kSignalled] = {-1, -1};
int g_floorShown[kSignalled] = {-1, -1}, g_floorLogs[kSignalled] = {}, g_signalLogs = 0, g_medalLogs = 0;
std::uint16_t g_floorRoom = 0xFFFF;
std::uint32_t g_medalsSent = 0, g_medalsGiven = 0;
bool g_testMedal = false;  // friend, TEST setting KH2COOP_TEST_MEDAL=1: our pickups aren't sent (the forced failure)
bool g_testOnePerPickup = false;  // host, TEST setting KH2COOP_TEST_MEDAL=2: one present per friend pickup (forced)
constexpr std::uintptr_t kDropPresents = 0x3F8310;  // (actor, u32 n): drops up to n presents where it stands, signal 80
std::atomic<int> g_debugDrop {0};  // test: presents dropped at our next frame (debug command drop): > 0 our Sora, < 0 the copy
// Host: the friend's pickups not given yet (they come with the link's packets and wait for our frame code), with the
// mission, room and place they were taken in. Numbers only: nothing of the game's is kept.
// Presents (g_friendHolds, above): what the friend's Sora holds after its last pickup (-1: none waiting); the copy is
// given presents only until it holds as many, less g_friendShort (your pick 'copy follows friend' 2026-12-18): a hit
// on the copy drops one (F1405) and the friend's Sora, hit too, takes its own back (F1407: the copy can't), so the
// next pickup makes the copy whole again, while a drop and take-back in the friend's game alone gives nothing.
int g_friendMedals[kKinds] = {};
std::uint32_t g_friendMedalsName = 0, g_friendMedalsPlace = 0;
float g_friendMedalAt[kKinds][3] {};

// The items of that kind on our floor (can be picked up, no taker yet), walked fresh: up to `max` into `out`; their
// count. Medals and coins: their pool. Presents: the actor list's PRIZE_BOX_NM not taken that the walk pickup would take.
int FloorItems(int kind, std::uintptr_t* out, int max) {
    int n = 0;
    if (kind == kPresent) {
        std::uintptr_t a = 0, row = 0;
        std::uint32_t next = 0, id = 0, flags = 0;
        ReadAny(ExeBase() + game::kListHead, &a);
        for (int guard = 0; a && guard < 512; ++guard, a = ReadAny(a + game::kNextActor, &next) ? DecodeHandle(next) : 0) {
            if (!ReadAny(a + game::kObjRow, &row) || !row || !ReadAny(row, &id) || id != kPresentObj) continue;
            if (!ReadAny(a + kBoxFlags, &flags) || (flags & 4) ||
                !reinterpret_cast<bool(__fastcall*)(std::uintptr_t)>(ExeBase() + kBoxPickable)(a))
                continue;
            if (n < max) out[n] = a;
            ++n;
        }
        return n;
    }
    std::uintptr_t manager = 0, pool = 0, item = 0;
    if (!ReadAny(ExeBase() + (kind == kCoin ? kCoinManager : kind >= kBigOrb ? kOrbManager : kMedalManager), &manager) || !manager || !ReadAny(manager + kItemPool, &pool) || !pool ||
        !ReadAny(pool + kPoolFirst, &item))
        return 0;
    for (int guard = 0; item && guard < kMaxItems; ++guard) {
        std::uint32_t flags = 0, next = 0;
        std::uintptr_t taker = 1;
        std::uint8_t type = 0;
        if (!ReadAny(item + kItemFlags, &flags) || !ReadAny(item + kItemTaker, &taker) || !ReadAny(item + kItemNext, &next) ||
            !ReadAny(item + kItemType, &type))
            break;
        if ((flags & 1) && !taker && (kind < kBigOrb || kind == kBigOrb + type)) {
            if (n < max) out[n] = item;
            ++n;
        }
        item = DecodeHandle(next);
    }
    return n;
}

bool ReadPlace(std::uintptr_t at, float (&p)[3]) {
    return ReadAny(at, &p[0]) && ReadAny(at + 4, &p[1]) && ReadAny(at + 8, &p[2]);
}

bool ItemPlace(int kind, std::uintptr_t item, float (&p)[3]) {
    return ReadPlace(kind == kPresent ? item + game::kActorPlace : item, p);
}

// Friend: see above.
void SendOwnMedal(int kind, int count, std::uintptr_t body) {
    const char* name = kPickups[kind].name;
    if (g_testMedal) {
        if (g_medalLogs++ < 200)
            Log("mission sync: our Sora took %d %s(s): not sent (TEST setting KH2COOP_TEST_MEDAL=1)", count, name);
        return;
    }
    float at[3] {};
    ReadPlace(body + game::kActorEntity + game::kEntityPos, at);
    Place here = Here();
    OwnMedal p {kMagic, kVersion, AvatarLinkBuild(), g_ownedName, here.world, here.room,
                static_cast<std::uint8_t>(count > 255 ? 255 : count), static_cast<std::uint8_t>(kind), at[0], at[1], at[2]};
    AvatarLinkSendReliable(&p, sizeof(p));
    g_medalsSent += kind == kPresent ? 1u : static_cast<std::uint32_t>(count);
    if (g_medalLogs++ < 200) {
        if (kind == kPresent)
            Log("mission sync: our Sora took a present at (%.0f, %.0f, %.0f), it holds %d: sent to the host's game, its "
                "copy of our Sora is given its own until it holds as many (TODO 1.292)", at[0], at[1], at[2], count);
        else
            Log("mission sync: our Sora took %d %s(s) at (%.0f, %.0f, %.0f): sent to the host's game, its copy of our Sora "
                "takes the nearest of its own (TODO 1.292)", count, name, at[0], at[1], at[2]);
    }
}

// Both games, from the signal hook (scene_sync.cpp) on a pickup's signal: one was taken, by someone. Marked here and
// counted at our frame's end (MedalFrame): the present take signals before it adds 1, the medal give after (L2399).
bool g_signalled[kSignalled] = {};
void PickupSignal(int kind, std::uintptr_t from) {
    const Pickup& k = kPickups[kind];
    g_signalled[kind] = true;
    std::uintptr_t body = 0;
    std::int32_t now = -1, copyNow = -1;
    if (ReadAny(ExeBase() + game::kListHead, &body) && body) ReadAny(body + k.count, &now);
    const std::uintptr_t copy = PuppetCloneActor();
    if (copy) ReadAny(copy + k.count, &copyNow);
    if (g_signalLogs++ < 60)
        Log("mission sync: signal %d (a %s taken) from exe+0x%llX: our Sora's %ss %d (last frame %d), the copy's %d; "
            "%ss on our floor %d", k.signal, k.name, static_cast<unsigned long long>(from), k.name, now, g_seen[kind],
            copyNow, k.name, FloorItems(kind, nullptr, 0));
}

// Host, in our frame code: see above. Each pickup takes the item nearest the friend's place on the ground (x, z).
void GiveFriendMedals() {
    const std::uintptr_t m = ReadAt<std::uint8_t>(ExeBase() + game::kInField) ? Mission() : 0;
    const Place here = Here();
    const bool same = m && NameHash(m) == g_friendMedalsName &&
                      ((static_cast<std::uint32_t>(here.world) << 8) | here.room) == g_friendMedalsPlace;
    const std::uintptr_t copy = same ? PuppetCloneActor() : 0;
    static std::uintptr_t items[kMaxItems];
    for (int kind = 0; kind < kKinds; ++kind) {
        int count = g_friendMedals[kind];
        const char* name = kPickups[kind].name;
        const float* from = g_friendMedalAt[kind];
        g_friendMedals[kind] = 0;
        if (kind == kPresent) {  // up to what the friend's Sora holds
            const int holds = g_friendHolds;
            g_friendHolds = -1;
            if (holds < 0) continue;
            std::int32_t has = 0;
            if (copy) ReadAny(copy + kPickups[kPresent].count, &has);
            count = g_testOnePerPickup ? 1 : holds - has - g_friendShort;
            if (count <= 0) {
                if (g_medalLogs++ < 200)
                    Log("mission sync: the friend's Sora took a present and holds %d, its copy holds %d here (%d none "
                        "left before): nothing given (TODO 1.292)", holds, has, g_friendShort);
                continue;
            }
        }
        for (int k = 0; k < count; ++k) {
            if (!copy) {
                if (g_medalLogs++ < 200)
                    Log("mission sync: the friend's %d %s pickup(s) dropped: %s", count - k, name,
                        !same ? "that mission isn't running here (ended, or another room)" : "its Sora's copy isn't here");
                break;
            }
            const int n = FloorItems(kind, items, kMaxItems);
            std::uintptr_t best = 0;
            float bestD = 0.0f, bestAt[3] {};
            for (int i = 0; i < n && i < kMaxItems; ++i) {
                float at[3];
                if (!ItemPlace(kind, items[i], at)) continue;
                const float dx = at[0] - from[0], dz = at[2] - from[2], d = std::sqrt(dx * dx + dz * dz);
                if (!best || d < bestD) best = items[i], bestD = d, std::memcpy(bestAt, at, sizeof(at));
            }
            if (!best) {
                if (g_medalLogs++ < 200)
                    Log("mission sync: the friend's %s (taken at (%.0f, %.0f, %.0f) in its game): none left on our floor, "
                        "our game counted that %s already or one of ours holds it", name, from[0], from[1], from[2], name);
                if (kind == kPresent) g_friendShort += count - k;
                break;
            }
            std::int32_t before = -1, after = -1;
            const bool counted = kind >= kCoin;  // in the mission's counter 0, not on the copy
            const std::uintptr_t held = counted ? CounterSlot(m, 0) + kSlotValue : copy + kPickups[kind].count;
            ReadAny(held, &before);
            if (counted) {  // as its pickup does
                std::int32_t worth = 1;
                if (kind >= kBigOrb && !ReadAny(ExeBase() + kOrbWorth + (kind - kBigOrb) * 4, &worth)) worth = 1;
                reinterpret_cast<void(__fastcall*)(std::uintptr_t, std::uintptr_t, int)>(ExeBase() + kFlyTo)(best, copy, 0);
                reinterpret_cast<void(__fastcall*)(int, int)>(ExeBase() + game::kMissionCount)(worth, 0);
            } else if (kind == kPresent) reinterpret_cast<PFN_Give>(ExeBase() + kTakeBox)(best, copy);
            else reinterpret_cast<PFN_Give>(ExeBase() + kGiveMedal)(copy, best);
            ReadAny(held, &after);
            ++g_medalsGiven;
            if (g_medalLogs++ < 200)
                Log("mission sync: the friend's %s (taken at (%.0f, %.0f, %.0f) in its game): our %s at (%.0f, %.0f, "
                    "%.0f), %.0f away on the ground, given to its copy: %s %ss %d -> %d (%u so far, TODO 1.292)",
                    name, from[0], from[1], from[2], name, bestAt[0], bestAt[1], bestAt[2], bestD,
                    counted ? "our mission's" : "the copy's", name, before, after,
                    g_medalsGiven);
        }
    }
}

// Runs the game's pickup of one floor item; true when it was free and has a taker after it (only the game's own player takes one).
bool Took(PFN_CoinTouch real, std::uintptr_t manager, std::uintptr_t place, std::uintptr_t item) {
    std::uintptr_t before = 1, after = 0;
    const bool free = g_on && !g_host && ReadAny(item + kItemTaker, &before) && !before;
    real(manager, place, item);
    return free && ReadAny(item + kItemTaker, &after) && after;
}

void __fastcall HookCoinTouch(std::uintptr_t manager, std::uintptr_t place, std::uintptr_t coin) {
    if (Took(g_realCoinTouch, manager, place, coin)) ++g_coins;
}

void __fastcall HookOrbTouch(std::uintptr_t manager, std::uintptr_t place, std::uintptr_t orb) {
    std::uint8_t type = 2;
    ReadAny(orb + kItemType, &type);
    if (Took(g_realOrbTouch, manager, place, orb) && type < 2) ++g_orbs[type];
}

// Both games, each frame in the field: our own takes since the last frame's end (sent by the friend), our body's counts
// now, and a line when our floor's items change (where they lie, to compare the two games).
void MedalFrame() {
    std::uintptr_t body = 0;
    ReadAny(ExeBase() + game::kListHead, &body);
    const std::uintptr_t head = g_medalHead;
    g_medalHead = body;
    const Place here = Here();
    const std::uint16_t room = static_cast<std::uint16_t>((here.world << 8) | here.room);
    const bool newRoom = room != g_floorRoom;
    g_floorRoom = room;
    if (const int drop = g_debugDrop.exchange(0); drop != 0) {
        const std::uintptr_t who = drop > 0 ? body : PuppetCloneActor();
        std::int32_t before = -1, after = -1;
        if (who) {
            ReadAny(who + kPickups[kPresent].count, &before);
            reinterpret_cast<void(__fastcall*)(std::uintptr_t, std::uint32_t)>(ExeBase() + kDropPresents)(
                who, static_cast<std::uint32_t>(drop > 0 ? drop : -drop));
            ReadAny(who + kPickups[kPresent].count, &after);
        }
        Log("mission sync: debug drop: %s dropped presents (%d asked): its presents %d -> %d",
            drop > 0 ? "our Sora" : "the other Sora's copy", drop > 0 ? drop : -drop, before, after);
    }
    if (g_coins && HostOwnsHere()) SendOwnMedal(kCoin, g_coins, body);
    for (int type = 0; type < 2; ++type)
        if (g_orbs[type] && HostOwnsHere()) SendOwnMedal(kBigOrb + type, g_orbs[type], body);
    g_coins = g_orbs[0] = g_orbs[1] = 0;
    for (int kind = 0; kind < kSignalled; ++kind) {
        // Ours when a take's signal came since the last frame's end and our same body's count rose; the other Sora's
        // copy's takes leave ours. Medals send the rise, presents the count our Sora holds now.
        std::int32_t now = -1;
        if (body) ReadAny(body + kPickups[kind].count, &now);
        const int rise =
            g_signalled[kind] && body && body == head && g_seen[kind] >= 0 && now > g_seen[kind] ? now - g_seen[kind] : 0;
        g_signalled[kind] = false;
        g_seen[kind] = now;
        if (rise > 0 && !g_host && HostOwnsHere()) SendOwnMedal(kind, kind == kPresent ? now : rise, body);
        if (newRoom) g_floorShown[kind] = -1, g_floorLogs[kind] = 0;
        if (kind == kPresent && !Mission()) continue;  // the floor line only: presents count in a mission alone
        std::uintptr_t items[6];
        const int n = FloorItems(kind, items, 6);
        if (n == g_floorShown[kind] || g_floorLogs[kind] >= 40 || (kind == kPresent && n == 0 && g_floorShown[kind] < 0))
            continue;  // presents: no line until a room has had one
        g_floorShown[kind] = n;
        ++g_floorLogs[kind];
        char list[240];
        int used = 0;
        list[0] = 0;
        for (int i = 0; i < n && i < 6 && used < static_cast<int>(sizeof(list)) - 40; ++i) {
            float at[3];
            if (ItemPlace(kind, items[i], at))
                used += std::snprintf(list + used, sizeof(list) - used, " (%.0f, %.0f, %.0f)", at[0], at[1], at[2]);
        }
        Log("mission sync: %ss on our floor %d in 0x%02X/0x%02X:%s%s", kPickups[kind].name, n, here.world, here.room, list,
            n > 6 ? " ..." : "");
    }
}

// Host: the friend's pickups, through the game's own setter under the conditions of its own set (exe+0x3FBCB0: setters
// on, +0x6A0 zero, the gauge in use): it clamps and signals a full gauge as our own pickup does. The game's add
// (exe+0x3FB3A0) isn't called again: it scales by mission name and frame time, and the friend's game already did.
void AddFriendGauges() {
    if (!g_friendAddsName) return;
    std::uintptr_t m = ReadAt<std::uint8_t>(ExeBase() + game::kInField) ? Mission() : 0;
    Place here = Here();
    const bool same = m && NameHash(m) == g_friendAddsName &&
                      ((static_cast<std::uint32_t>(here.world) << 8) | here.room) == g_friendAddsPlace;
    const bool open = same && !(ReadAt<std::uint32_t>(m + kMissionFlags) & kSettersOff) &&
                      ReadAt<std::int32_t>(m + kMissionGaugeHold) == 0;
    for (int i = 0; i < 3; ++i) {
        const float d = g_friendAdds[i];
        if (d == 0.0f) continue;
        g_friendAdds[i] = 0.0f;
        std::uintptr_t slot = open ? GaugeSlot(m, i) : 0;
        if (!slot || !InUse(ReadAt<std::uint32_t>(slot + kSlotFlags))) {
            if (g_addLogs++ < 40)
                Log("mission sync: the friend's pickup (%+.3f to gauge %d) dropped: %s", d, i,
                    !same ? "that mission isn't running here (ended, or another room)"
                    : !open ? "our mission takes no values now" : "the gauge isn't in use here");
            continue;
        }
        float before, after;
        std::uint32_t raw = ReadAt<std::uint32_t>(slot + kSlotValue);
        std::memcpy(&before, &raw, sizeof(before));
        reinterpret_cast<PFN_GaugeSet>(ExeBase() + kGaugeSet)(slot, before + d);
        raw = ReadAt<std::uint32_t>(slot + kSlotValue);
        std::memcpy(&after, &raw, sizeof(after));
        ++g_friendAdded;
        if (g_addLogs++ < 40)
            Log("mission sync: the friend's pickup adds %+.3f to gauge %d: %.3f -> %.3f (%u so far)", d, i, before, after,
                g_friendAdded);
    }
    g_friendAddsName = 0;
}

void ApplySlot(std::uintptr_t slot, const Slot& h, bool gauge, int i) {
    Slot ours = ReadSlot(slot);
    bool hostOn = InUse(h.flags), ourOn = InUse(ours.flags);
    std::uint32_t bit = 1u << (gauge * 3 + i);
    if (hostOn != ourOn) {
        if (!(g_mismatchLogged & bit)) {
            g_mismatchLogged |= bit;
            Log("mission sync: %s %d is %s in the host's game but %s in ours (flags 0x%X / 0x%X): left as it is",
                gauge ? "gauge" : "counter", i, hostOn ? "in use" : "not in use", ourOn ? "in use" : "not",
                h.flags, ours.flags);
        }
        g_last[gauge][i].valid = false;
        if (gauge) g_pickup[i] = 0.0f;
        return;
    }
    if (!hostOn) return;
    // In use with no maximum yet: the host's script hasn't filled it. Its 0 here would tell our script the gauge ran
    // out (signal 0x88: the cylinders' countdown started in the friend's game only, TODO 1.362, F1091).
    if (gauge && !h.max) return;
    Last& last = g_last[gauge][i];
    const bool own = last.valid && ours.value != last.value;  // our game changed it since our last set
    const bool picked = gauge && g_pickup[i] != 0.0f;
    if (picked) SendOwnGauge(i, g_pickup[i]);  // before the test below: the host's may equal it by chance
    if (gauge) g_pickup[i] = 0.0f;
    if (ours.value == h.value) {
        last = {ours.value, true};
        return;
    }
    char a[24], b[24], c[24];
    if (own) {
        ++g_localChanges;
        if (g_changeLogs++ < 40)
            Log("mission sync: our game changed %s %d from %s to %s %s; the host's %s replaces it",
                gauge ? "gauge" : "counter", i, ValueText(gauge, last.value, a, sizeof(a)),
                ValueText(gauge, ours.value, b, sizeof(b)),
                picked ? "with our Sora's pickup (sent to the host)" : gauge ? "by itself, not a pickup (not sent)" : "by itself",
                ValueText(gauge, h.value, c, sizeof(c)));
    }
    if (ours.max != h.max && !(g_mismatchLogged & (bit << 8))) {
        g_mismatchLogged |= bit << 8;
        Log("mission sync: %s %d's maximum is %d in the host's game but %d in ours", gauge ? "gauge" : "counter", i,
            h.max, ours.max);
    }
    std::uintptr_t exe = ExeBase();
    if (gauge) {
        float f;
        std::memcpy(&f, &h.value, sizeof(f));
        reinterpret_cast<PFN_GaugeSet>(exe + kGaugeSet)(slot, f);
    } else {
        reinterpret_cast<PFN_CounterSet>(exe + kCounterSet)(slot, static_cast<std::int32_t>(h.value));
    }
    last = {ReadAt<std::uint32_t>(slot + kSlotValue), true};
    ++g_applied;
}

void ApplyTimer() {
    const Packet& h = g_hostPacket;
    std::uintptr_t t = ExeBase() + kTimer;
    auto* pause = reinterpret_cast<std::uint32_t*>(t + kTimerPause);
    if ((h.pause & kMissionPause) != (*pause & kMissionPause)) {
        *pause = (*pause & ~kMissionPause) | (h.pause & kMissionPause);
        ++g_timerPauses;
    }
    std::int32_t state = ReadAt<std::int32_t>(t + kTimerState), duration = ReadAt<std::int32_t>(t + kTimerDuration);
    std::uint8_t mode = ReadAt<std::uint8_t>(t + kTimerMode);
    if (h.state != 2 || state != 2 || mode != h.mode || duration != h.duration) {
        if (h.state == 2 || state == 2) ++g_timerMismatchFrames;
        else g_timerMismatchFrames = 0;
        if (g_timerMismatchFrames >= 60 && !g_timerMismatchLogged) {
            g_timerMismatchLogged = true;
            Log("mission sync: the timers differ: the host's state %d mode %u %d frames (now %d), ours state %d mode %u "
                "%d frames (now %d); not moved", h.state, h.mode, h.duration, h.value, state, mode, duration,
                ReadAt<std::int32_t>(t + kTimerValue));
        }
        return;
    }
    g_timerMismatchFrames = 0;
    // A pause bit (our RC scene, a menu, a summon, the host's mission pause) stops our clock and the value's update
    // (L334, L335): the value is stale, so leave it frozen and set it once it runs again (your pick 'Freeze, then
    // jump', TODO 1.196: moving it meanwhile piled up and ran our timer out, F574).
    if (*pause) {
        if (!g_timerPaused && g_pausedLogs++ < 20)
            Log("mission sync: our timer is paused by %s (bits 0x%X): not moved until it runs again",
                (*pause & ~kMissionPause) ? "our own game" : "the host's mission pause", *pause);
        g_timerPaused = true;
        return;
    }
    g_timerPaused = false;
    std::int32_t diff = h.value - ReadAt<std::int32_t>(t + kTimerValue);
    if (diff >= -kTimerSlack && diff <= kTimerSlack) return;
    // The tick writes value = start + duration - clock counting down, clock - start counting up (L334): a start set
    // from the clock gives the host's value at the next tick, and the same start however often it runs before then.
    auto clock = static_cast<std::int32_t>(ReadAt<std::uint32_t>(t + kTimerClock));
    *reinterpret_cast<std::int32_t*>(t + kTimerStart) = mode == 1 ? clock + h.value - duration : clock - h.value;
    ++g_timerMoves;
    if (g_moveLogs++ < 20)
        Log("mission sync: our timer was %d frames off the host's (%d): moved", diff, h.value);
}

void FriendFrame() {
    if (!HostOwnsHere()) {
        if (g_owning) Log("mission sync: the host's game no longer owns the mission here (ended, left, or no word)");
        g_owning = false;
        std::memset(g_pickup, 0, sizeof(g_pickup));
        return;
    }
    std::uintptr_t m = Mission();
    if (!g_owning || m != g_ownedMission || g_hostPacket.name != g_ownedName) {
        g_owning = true;
        g_ownedMission = m;
        g_ownedName = g_hostPacket.name;
        std::memset(g_last, 0, sizeof(g_last));
        std::memset(g_pickup, 0, sizeof(g_pickup));
        g_mismatchLogged = 0;
        g_timerMismatchLogged = false;
        g_timerMismatchFrames = 0;
        g_heldLogs = g_changeLogs = g_moveLogs = g_pausedLogs = g_ownLogs = 0;
        g_timerPaused = false;
        char text[33];
        MissionName(m, text);
        Log("mission sync: the host's game owns mission '%s' here: its timer, counters and gauges count in ours", text);
    }
    if (ReadAt<std::uint32_t>(m + kMissionFlags) & kSettersOff) return;  // ours ended: nothing to set
    const bool challenge = IsChallenge(m);
    for (int i = 0; i < 3; ++i)
        if (!challenge || i != kRecordCounter) ApplySlot(CounterSlot(m, i), g_hostPacket.counters[i], false, i);
    for (int i = 0; i < 3; ++i) ApplySlot(GaugeSlot(m, i), g_hostPacket.gauges[i], true, i);
    ApplyTimer();
}

// Friend: the host's challenge ends that came, on the same mission in the same room; else dropped.
void RunEnds() {
    for (int i = 0; i < g_endCount; ++i) {
        const EndSignal e = g_ends[i];
        const std::uintptr_t m = Mission();
        const Place here = Here();
        if (!m || NameHash(m) != e.name || here.world != e.world || here.room != e.room) {
            Log("mission sync: the host's challenge end (signal %d) dropped: that mission isn't here", e.signal);
            continue;
        }
        const std::uintptr_t score = CounterSlot(m, 0), t = ExeBase() + kTimer;
        if (InUse(ReadAt<std::uint32_t>(score + kSlotFlags)))
            reinterpret_cast<PFN_CounterSet>(ExeBase() + kCounterSet)(score, e.score);
        const auto clock = static_cast<std::int32_t>(ReadAt<std::uint32_t>(t + kTimerClock));
        *reinterpret_cast<std::int32_t*>(t + kTimerStart) =
            ReadAt<std::uint8_t>(t + kTimerMode) == 1 ? clock + e.time - ReadAt<std::int32_t>(t + kTimerDuration) : clock - e.time;
        *reinterpret_cast<std::int32_t*>(t + kTimerValue) = e.time;
        Log("mission sync: the host's challenge ends (signal %d) with score %d, time %d: run here for our own record",
            e.signal, e.score, e.time);
        SceneSyncRunSignal(e.signal, e.arg);
    }
    g_endCount = 0;
}

const char* HeldName(int index) {
    switch (index) {
        case 5: return "set_count";
        case 6: return "increment_count";
        case 8: return "set_gauge";
        case 9: return "add_gauge";
        case 10: return "set_gauge_ratio";
        case 20: return "decrement_count";
        case 41: return "add_count";
        case 48: return "set_count_figure_num";
    }
    return nullptr;
}

int ArgText(std::uint64_t v, char* out, int size) {
    std::uint32_t tag = static_cast<std::uint32_t>(v >> 32), lo = static_cast<std::uint32_t>(v);
    int n;
    if (tag == kTagFloat) {
        float f;
        std::memcpy(&f, &lo, sizeof(f));
        n = std::snprintf(out, size, "%.4g", f);
    } else if (tag == kTagInt) {
        n = std::snprintf(out, size, "%d", static_cast<std::int32_t>(lo));
    } else {
        n = std::snprintf(out, size, "0x%llX", static_cast<unsigned long long>(v));
    }
    return n < 0 ? 0 : n >= size ? size - 1 : n;
}

const char* ModelOf(std::uintptr_t a) {
    if (!a) return "-";
    __try {
        std::uintptr_t row = ReadAt<std::uintptr_t>(a + 0x918);
        return row > ExeBase() && row < ExeBase() + 0x3000000 ? reinterpret_cast<const char*>(row + 8) : "?";
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return "?";
    }
}

}  // namespace

void MissionSyncInit(bool host) {
    g_host = host;
    g_on = EnvInt("KH2COOP_MISSION_SYNC", 1) == 1;
    Log("mission sync: %s", !g_on ? "off (MISSION_SYNC=0)"
                            : host ? "on (host): our missions' timer, counters and gauges are sent to the friend's game"
                                   : "on (friend): the host's mission timer, counters and gauges count in our game");
    // On both roles (a pass-through on the host); without it the friend's pickups aren't sent, nothing else changes.
    if (g_on && !HookFunction(kPrizeGauge, kPrizeGaugeBytes, sizeof(kPrizeGaugeBytes),
                              reinterpret_cast<void*>(HookPrizeGauge), reinterpret_cast<void**>(&g_realPrizeGauge),
                              "prize pickup into a mission gauge (the friend's pickups, TODO 1.405)"))
        Log("mission sync: the friend's gauge pickups won't reach the host (no hook)");
    if (g_on && !host && !HookFunction(kCoinTouch, kCoinTouchBytes, sizeof(kCoinTouchBytes),
                                       reinterpret_cast<void*>(HookCoinTouch), reinterpret_cast<void**>(&g_realCoinTouch),
                                       "coin pickup (the friend's coins, TODO 1.462)"))
        Log("mission sync: the friend's coins won't reach the host (no hook)");
    if (g_on && !host && !HookFunction(kOrbTouch, kCoinTouchBytes, sizeof(kCoinTouchBytes), reinterpret_cast<void*>(HookOrbTouch),
                                       reinterpret_cast<void**>(&g_realOrbTouch), "orb pickup (the friend's orbs in Phil's training, TODO 1.478)"))
        Log("mission sync: the friend's orbs won't reach the host (no hook)");
    g_testMedal = g_on && !host && EnvInt("KH2COOP_TEST_MEDAL", 0) == 1;
    g_testOnePerPickup = g_on && host && EnvInt("KH2COOP_TEST_MEDAL", 0) == 2;
    if (g_testOnePerPickup)
        Log("mission sync: TEST setting KH2COOP_TEST_MEDAL=2: one present per friend pickup, whatever its Sora holds");
    if (g_testMedal) Log("mission sync: TEST setting KH2COOP_TEST_MEDAL=1: our Sora's medal pickups aren't sent to the host");
}

void MissionSyncFrame() {
    if (!g_on) return;
    ++g_frame;
    __try {
        LogMissionChange(ReadAt<std::uint8_t>(ExeBase() + game::kInField) ? Mission() : 0);
        if (g_host) {
            AddFriendGauges();
            SendState();
        } else {
            FriendFrame();
        }
        if (ReadAt<std::uint8_t>(ExeBase() + game::kInField)) {
            const std::uintptr_t m = Mission();
            ExtraCounterFrame(m, g_host ? (m ? ExtraValueHost(m) : -1) : HostOwnsHere() ? g_hostPacket.extra : -1);
            if (g_host) GiveFriendMedals();
            else if (g_endCount) RunEnds();
            MedalFrame();
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int logged = 0;
        if (logged++ < 5) Log("mission sync: exception in the frame update");
    }
    if (g_host) return;
    std::uint64_t now = GetTickCount64();
    if (now - g_statsTick < 10000 || !(g_applied || g_held || g_timerMoves)) return;
    g_statsTick = now;
    Log("mission sync: host values set %u, our own changes replaced %u (gauge pickups sent to the host %u, medals %u), our "
        "value calls held %u, timer moved %u, timer pauses copied %u", g_applied, g_localChanges, g_ownSent, g_medalsSent,
        g_held, g_timerMoves, g_timerPauses);
}

void MissionSyncOnPacket(const char* buf, int n) {
    if (g_on && g_host && n == static_cast<int>(sizeof(OwnGauge))) {  // the friend's pickup: added in our frame code
        OwnGauge o;
        std::memcpy(&o, buf, sizeof(o));
        if (o.version != kVersion || o.build != AvatarLinkBuild() || o.gauge >= 3 || !(o.delta == o.delta)) return;
        const std::uint32_t place = (static_cast<std::uint32_t>(o.world) << 8) | o.room;
        if (o.name != g_friendAddsName || place != g_friendAddsPlace) std::memset(g_friendAdds, 0, sizeof(g_friendAdds));
        g_friendAddsName = o.name;
        g_friendAddsPlace = place;
        g_friendAdds[o.gauge] += o.delta;
        return;
    }
    if (g_on && g_host && n == static_cast<int>(sizeof(OwnMedal))) {  // the friend's medals: given in our frame code
        OwnMedal o;
        std::memcpy(&o, buf, sizeof(o));
        if (o.version != kVersion || o.build != AvatarLinkBuild() || !o.count || o.kind >= kKinds || !(o.x == o.x) ||
            !(o.z == o.z))
            return;
        const std::uint32_t place = (static_cast<std::uint32_t>(o.world) << 8) | o.room;
        if (o.name != g_friendMedalsName || place != g_friendMedalsPlace) {
            std::memset(g_friendMedals, 0, sizeof(g_friendMedals));
            g_friendHolds = -1;
            g_friendShort = 0;
        }
        g_friendMedalsName = o.name;
        g_friendMedalsPlace = place;
        if (o.kind == kPresent) g_friendHolds = o.count;  // the latest count wins: they come in order (reliable)
        else g_friendMedals[o.kind] += o.count;
        g_friendMedalAt[o.kind][0] = o.x, g_friendMedalAt[o.kind][1] = o.y, g_friendMedalAt[o.kind][2] = o.z;
        return;
    }
    if (g_on && !g_host && n == static_cast<int>(sizeof(EndSignal))) {
        EndSignal e;
        std::memcpy(&e, buf, sizeof(e));
        if (e.version != kVersion || e.build != AvatarLinkBuild()) return;
        if (g_endCount < kMaxEnds) g_ends[g_endCount++] = e;
        else Log("mission sync: the host's challenge end (signal %d) dropped: %d wait already", e.signal, g_endCount);
        return;
    }
    if (!g_on || g_host || n != static_cast<int>(sizeof(Packet))) return;
    Packet p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.version != kVersion || p.build != AvatarLinkBuild()) return;
    if (g_haveHost && p.seq <= g_lastSeq && g_lastSeq - p.seq < 600) return;  // late (an older frame)
    g_lastSeq = p.seq;
    g_hostPacket = p;
    g_haveHost = true;
    g_hostAt = GetTickCount64();
}

bool MissionSyncHostOwnsHere() { return HostOwnsHere(LinkWaits()); }  // a silence isn't 'gone'

void MissionSyncDebugDrop(int count) { g_debugDrop = count; }

void MissionSyncSignal(std::int32_t signal, std::uintptr_t from) {
    for (int kind = 0; g_on && kind < kSignalled; ++kind)  // its reads all go through ReadAny
        if (signal == kPickups[kind].signal) PickupSignal(kind, from);
}

bool MissionSyncEndSignal(std::int32_t signal, std::int32_t arg) {
    if (!g_on || (signal != 74 && signal != 75 && signal != 174)) return false;
    const std::uintptr_t m = Mission();
    if (!m || !IsChallenge(m)) return false;
    if (!g_host) {
        if (!HostOwnsHere()) return false;  // the host is gone or elsewhere: ours counts
        Log("mission sync: our own challenge end (signal %d) left out: the host's comes", signal);
        return true;
    }
    const Place here = Here();
    const EndSignal e {kMagic, kVersion, AvatarLinkBuild(), NameHash(m), here.world, here.room, signal, arg,
                       ReadAt<std::int32_t>(CounterSlot(m, 0) + kSlotValue), ReadAt<std::int32_t>(ExeBase() + kTimer + kTimerValue)};
    AvatarLinkSendReliable(&e, sizeof(e), kMustArrive);
    Log("mission sync: the challenge ends (signal %d) with score %d, time %d: sent to the friend's game", signal, e.score,
        e.time);
    return false;
}

bool MissionSyncHolds(int table, int index, const std::uint64_t* args) {
    if (!g_on || g_host || table != 4) return false;
    const char* name = HeldName(index);
    if (!name || !HostOwnsHere()) return false;
    if (static_cast<std::int32_t>(args[0]) == kRecordCounter && index != 8 && index != 9 && index != 10 && IsChallenge(Mission()))
        return false;  // our own record
    ++g_held;
    if (g_heldLogs < 30) {
        ++g_heldLogs;
        char text[64];
        int n = ArgText(args[0], text, sizeof(text));
        if (index != 6 && index != 20) {  // increment / decrement: one argument (the counter)
            n += std::snprintf(text + n, sizeof(text) - n, ", ");
            ArgText(args[1], text + n, static_cast<int>(sizeof(text)) - n);
        }
        Log("mission sync: our script's mission_%s(%s) by %s held: the host's values count here", name, text,
            ModelOf(WorldCensusScriptActor()));
    }
    return true;
}

bool MissionSyncCovers(int table, int index) {
    if (table != 4) return false;
    switch (index) {
        case 3: case 11: case 16: case 22:  // the endings (scene_sync.cpp)
        case 12: case 21: case 26: case 29:  // getters
            return true;
    }
    return HeldName(index) != nullptr;
}

}  // namespace kh2coop
