// World mirror research (TODO 1.55, docs/WORLD_MIRROR_RESEARCH.md): logging only, off by default.
//   KH2COOP_CENSUS=1    actor census: every actor in the active list (head exe+0x2A171C8, next = handle at
//                       actor+0xA90) with its object, model, type, team, spawn serial or what made it, HP,
//                       position, motion and live script threads. The whole list one second after each room
//                       load and every 10 s, a line whenever one appears or goes, and every actor the
//                       factory exe+0x3DF930 makes with the script call or code that asked for it.
//   KH2COOP_TRAP_LOG=1  script system calls ("traps"): the script interpreter exe+0x41B400 calls them through
//                       16-byte entries {fn, u32 flags} in the tables at exe+0x753490 as fn(u64* args), the
//                       result in args[0] (flags: low 16 bits = argument count, bit 30 = returns a value).
//                       We put a thunk in each entry: counts per call every 10 s, the first calls of each per
//                       room with the actor whose script made it and the arguments, and for a call that acts
//                       on an actor, the bytes of that actor it changed.
//   KH2COOP_FX_LOG=1    effect creations (TODO 1.31, the other player's particles): every effect made from an
//                       effect instance, exe+0x2BD510(instance + 0x10, ...) (callers exe+0x2C6B30 by effect id and
//                       four others): whose instance it is (an actor's own +0x80, the effects of the motion it plays
//                       at +0x158+0x148, the running Limit's +0x18, or none of those), its PAX, the code that made
//                       it and the script call running then. The first 200 per room one by one.
//   KH2COOP_HEAL_TRACE=1 the companions' heal choice (TODO 1.52 / 1.58): who each one sees as needing help, the
//                       action and target it picks, the items it uses, a count every 10 s (see HookThink).
//   KH2COOP_UNSENT_LOG=1 (default on, host): the script calls an enemy's or field object's script makes that the world
//                       mirror doesn't send, once per call and object per session (2000 lines at most), with the
//                       arguments and the room. Playing through the game with it on lists the calls the friend's game
//                       may still miss (you, 2026-10-15: "you can get those functions that would need
//                       implementation"). Left out: queries, maths, and the calls of the enemies' own thinking, moves
//                       and attacks (one brain and world sync cover those).
// All only while co-op is on. Names of the calls: trap_names.inc (from OpenKH).

#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>

#include "aggro.hpp"
#include "avatar_link.hpp"
#include "common.hpp"
#include "companion_heal.hpp"
#include "form_look.hpp"
#include "game.hpp"
#include "puppet.hpp"
#include "copy_sheet.hpp"
#include "grab_sync.hpp"
#include "liveness.hpp"
#include "mission_sync.hpp"
#include "limit_sync.hpp"
#include "motion_mirror.hpp"
#include "shared_move.hpp"
#include "summon_sync.hpp"
#include "stand_in.hpp"
#include "reaction_sync.hpp"
#include "world_census.hpp"
#include "world_mirror.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kTrapTables = 0x753490;     // u64[12] -> tables of {fn, u32 flags} (16 bytes each)
constexpr std::uint8_t kFactoryBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x40};
// Actor fields (world_sync.cpp, VERIFIED_OFFSETS.md).
constexpr std::uintptr_t 
                         kThreads = 0x5B8,
                         kFlags120 = 0x120, kFade = 0xA08;
constexpr std::size_t kActorBytes = 0xD50;  // a field actor's allocation (event actors: 0xBB0)
constexpr std::uint32_t kTagInt = 0x544E4940, kTagFloat = 0x544C4640, kTagAddr = 0x52444140;  // "@INT" "@FLT" "@ADR"
constexpr std::uint32_t kReturns = 0x40000000;

struct TrapName {
    std::uint8_t table;
    std::uint16_t index;
    std::uint32_t flags;
    const char* name;
};
constexpr TrapName kNames[] = {
#include "trap_names.inc"
};
constexpr int kTrapCount = static_cast<int>(sizeof(kNames) / sizeof(kNames[0]));

using PFN_Trap = void(__fastcall*)(std::uint64_t* args);
struct TrapState {
    PFN_Trap real;
    std::uint32_t count;           // calls since the last counts line
    std::uint32_t logged, diffs;   // logged one by one / with the actor's changed bytes, in room g_roomGen
    std::uint32_t room;
    std::uint64_t last;            // the last logged call (actor, arguments, result), and how often it came again
    std::uint32_t repeats;
    bool quiet;                    // maths and prints: counted only
    bool makes;                    // returns what it made (an effect, an actor, an attack): logged like an action
    bool unsentSkip;               // left out of the log of calls not sent (see Unsent)
};
TrapState g_trap[kTrapCount];
constexpr std::uint32_t kLogActions = 300, kLogQueries = 12, kDiffs = 6;  // different calls per call and room

bool g_census = false, g_trapLog = false, g_unsentLog = false;
bool g_starLog = false;  // KH2COOP_STAR_LOG=1: why a player reads 'star' (TODO 1.94)
// The log of calls not sent: (call, object) pairs logged this session (open addressing, key + 1; 0 = empty).
constexpr int kUnsentSeen = 8192, kUnsentLines = 2000;
std::uint64_t g_unsentSeen[kUnsentSeen];
int g_unsentLines = 0;
std::uint64_t g_frame = 0;
std::uint32_t g_roomGen = 1;  // +1 per room load: resets the per-room limits
std::uint64_t g_countsTick = 0;

// The calls running now (a call can run scripts that make calls), with their arguments and the game thread that
// runs them: a crash inside one names it (WorldCensusLogCrashCall; TODO 1.113, the friend's crash in a call 2026-10-22).
int g_depth = 0;
int g_curTrap[8];
const std::uint64_t* g_curArgs[8];
DWORD g_trapThread = 0;

bool InExe(std::uintptr_t a) { return a > ExeBase() && a < ExeBase() + 0x3000000; }

std::uintptr_t ScriptActor() {
    __try {
        std::uintptr_t thread = ReadAt<std::uintptr_t>(ExeBase() + game::kScriptThread);
        return thread ? ReadAt<std::uintptr_t>(thread + 0x60) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

int ScriptPc() {
    __try {
        std::uintptr_t thread = ReadAt<std::uintptr_t>(ExeBase() + game::kScriptThread);
        return thread ? ReadAt<std::int32_t>(thread + 8) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// An "@ADR" argument as an actor: the handle itself, or (the objects scripts get from trap_sysobj_*)
// the handle at +4 of what it points to (trap_obj_hide exe+0x42B640 decodes both).
std::uintptr_t ActorOf(std::uint64_t arg) {
    if (static_cast<std::uint32_t>(arg >> 32) != kTagAddr) return 0;
    std::uintptr_t x = DecodeHandle(static_cast<std::uint32_t>(arg));
    if (live::Listed(x)) return x;
    __try {
        std::uintptr_t y = x ? DecodeHandle(ReadAt<std::uint32_t>(x + 4)) : 0;
        return live::Listed(y) ? y : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

struct ActorInfo {
    std::uint32_t objId;
    std::uint8_t type;
    char model[24];
    std::uint16_t serial;
};

void Info(std::uintptr_t a, ActorInfo& out) {
    out = {};
    out.model[0] = '?';
    // A Limit's script threads have no actor: the read of 0x918 was guarded, but the .NET runtime's handler died on
    // it once (the friend's game, 2026-10-29).
    if (!a) return;
    __try {
        std::uintptr_t row = ReadAt<std::uintptr_t>(a + game::kObjRow);
        if (InExe(row)) {
            out.objId = ReadAt<std::uint32_t>(row);
            out.type = ReadAt<std::uint8_t>(row + 4);
            std::memcpy(out.model, reinterpret_cast<const void*>(row + 8), sizeof(out.model) - 1);
            out.model[sizeof(out.model) - 1] = 0;
        }
        std::uintptr_t rec = ReadAt<std::uintptr_t>(a + game::kActorSpawnRecord);
        if (rec && Readable(rec + 0x1E, 2)) out.serial = ReadAt<std::uint16_t>(rec + 0x1E);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// "M_EX050#1A2B30" (model and the low address bits, to tell two of the same apart) or "-".
void Name(std::uintptr_t a, char* out, unsigned size) {
    if (!a) {
        std::snprintf(out, size, "-");
        return;
    }
    ActorInfo i;
    Info(a, i);
    std::snprintf(out, size, "%s#%llX", i.model, static_cast<unsigned long long>(a & 0xFFFFFF));
}

int FormatArg(std::uint64_t v, char* out, int size) {
    if (size <= 0) return 0;
    std::uint32_t tag = static_cast<std::uint32_t>(v >> 32), lo = static_cast<std::uint32_t>(v);
    int n;
    if (tag == kTagInt) {
        n = std::snprintf(out, size, "%d", static_cast<std::int32_t>(lo));
    } else if (tag == kTagFloat) {
        float f;
        std::memcpy(&f, &lo, 4);
        n = std::snprintf(out, size, "%.4g", f);
    } else if (tag == kTagAddr) {
        std::uintptr_t actor = ActorOf(v);
        std::uintptr_t x = DecodeHandle(lo);
        if (actor) {
            char name[48];
            Name(actor, name, sizeof(name));
            n = std::snprintf(out, size, "%s", name);
        } else if (!x) {
            n = std::snprintf(out, size, "adr 0x%X", lo);
        } else if (InExe(x)) {
            n = std::snprintf(out, size, "exe+0x%llX", static_cast<unsigned long long>(x - ExeBase()));
        } else {
            n = std::snprintf(out, size, "adr 0x%llX", static_cast<unsigned long long>(x));
        }
    } else {
        n = std::snprintf(out, size, "0x%llX", static_cast<unsigned long long>(v));
    }
    return n < 0 ? 0 : n >= size ? size - 1 : n;
}

bool SafeCopy(void* to, std::uintptr_t from, std::size_t bytes) {
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Runs the call and writes the actor's changed bytes to out: "+0x9B8 83 04 00 00 -> 93 04 00 00, ...".
__declspec(noinline) void CallWithDiff(PFN_Trap real, std::uint64_t* args, std::uintptr_t actor, char* out,
                                       int size) {
    std::uint8_t before[kActorBytes], after[kActorBytes];
    bool ok = SafeCopy(before, actor, kActorBytes);
    real(args);
    if (!ok || !SafeCopy(after, actor, kActorBytes)) {
        std::snprintf(out, size, "actor not readable");
        return;
    }
    int n = 0, ranges = 0, more = 0;
    for (std::size_t i = 0; i < kActorBytes;) {
        if (before[i] == after[i]) {
            ++i;
            continue;
        }
        std::size_t start = i & ~std::size_t(3), end = i + 1;  // a run of changes with gaps under 4 bytes
        for (std::size_t j = end; j < kActorBytes && j < end + 4; ++j)
            if (before[j] != after[j]) end = j + 1;
        while (end < kActorBytes) {
            std::size_t next = end;
            for (std::size_t j = end; j < kActorBytes && j < end + 4; ++j)
                if (before[j] != after[j]) next = j + 1;
            if (next == end) break;
            end = next;
        }
        end = (end + 3) & ~std::size_t(3);
        if (end > kActorBytes) end = kActorBytes;
        if (ranges++ >= 10 || n >= size - 64) {
            ++more;
        } else if (end - start <= 8) {
            n += std::snprintf(out + n, size - n, "%s+0x%zX", n ? ", " : "", start);
            for (std::size_t j = start; j < end; ++j) n += std::snprintf(out + n, size - n, " %02X", before[j]);
            n += std::snprintf(out + n, size - n, " ->");
            for (std::size_t j = start; j < end; ++j) n += std::snprintf(out + n, size - n, " %02X", after[j]);
        } else {
            n += std::snprintf(out + n, size - n, "%s+0x%zX..+0x%zX (%zu bytes)", n ? ", " : "", start, end, end - start);
        }
        i = end;
    }
    if (more && n < size - 16) std::snprintf(out + n, size - n, ", %d more", more);
    if (!ranges) std::snprintf(out, size, "no change");
}

// Host: an enemy's or field object's script call the world mirror doesn't send, the first time per call and object.
void LogUnsent(int k, std::uintptr_t owner, const std::uint64_t* in, int argc) {
    if (!owner) return;
    ActorInfo info;
    std::uint32_t team = 0;
    __try {
        team = ReadAt<std::uint32_t>(owner + game::kActorTeam);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (team != 2 && team != 3 && !WorldSyncIsNpc(owner)) return;
    Info(owner, info);
    std::uint64_t key = ((static_cast<std::uint64_t>(k) << 32) | info.objId) + 1;
    std::uint32_t i = static_cast<std::uint32_t>((key * 0x9E3779B97F4A7C15ull) >> 51) % kUnsentSeen;
    for (int n = 0; g_unsentSeen[i] && n < kUnsentSeen; ++n, i = (i + 1) % kUnsentSeen)
        if (g_unsentSeen[i] == key) return;
    if (g_unsentSeen[i]) return;  // full
    g_unsentSeen[i] = key;
    char text[400];
    int n = 0;
    for (int a = 0; a < argc && n < static_cast<int>(sizeof(text)) - 2; ++a) {
        if (a) n += std::snprintf(text + n, sizeof(text) - n, ", ");
        n += FormatArg(in[a], text + n, static_cast<int>(sizeof(text)) - n);
    }
    text[n] = 0;
    const TrapName& name = kNames[k];
    ++g_unsentLines;
    Log("unsent call %u/%u %s(%s) by %s (obj 0x%X, team %u) in 0x%02X/0x%02X: not sent to the friend's game%s",
        name.table, name.index, name.name, text, info.model, info.objId, team, ReadAt<std::uint8_t>(ExeBase() + game::kNow),
        ReadAt<std::uint8_t>(ExeBase() + game::kNow + 1),
        g_unsentLines == kUnsentLines ? " (the last line of this log this session)" : "");
}

// Research (TODO 1.94, Data Luxord stalled after trap_obj_is_star(the host's Sora) = 1): when that call says 1 for a
// player, log what the game's protection check reads (VERIFIED_OFFSETS lead 'trap_obj_is_star', and 'How a landed hit
// becomes damage'): actor+0x6C8 bit 1, then the class check exe+0x3A7360(class, actor): exe+0x3D3570(actor) (flags
// +0x120, +0x18C, +0x9B8 & 0x210, ...), +0x126 bit 0, float +0xD70 > 0, exe+0x2A11400 bit 1.
void StarReport(std::uint64_t arg, std::uint64_t result) {
    static int lines = 0;
    static std::uint64_t lastFrame[2] = {};
    if (!g_starLog || lines >= 60 || static_cast<std::uint32_t>(result) != 1) return;
    std::uintptr_t a = ActorOf(arg);
    if (!a || !PuppetIsFieldPlayer(a)) return;
    std::uintptr_t ours = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    int who = a == ours ? 0 : 1;
    if (lastFrame[who] && g_frame - lastFrame[who] < 60) return;
    lastFrame[who] = g_frame;
    ++lines;
    __try {
        using PFN_Check = bool(__fastcall*)(std::uintptr_t, std::uintptr_t);
        using PFN_One = bool(__fastcall*)(std::uintptr_t);
        std::uint32_t handle = 0;
        if (!ReadAny(a, &handle)) {
            Log("star: exception reading the protection check");
            return;
        }
        std::uintptr_t cls = DecodeHandle(handle);
        bool prot = cls && reinterpret_cast<PFN_Check>(ExeBase() + game::kPlayerProtected)(cls, a);
        bool inner = reinterpret_cast<PFN_One>(ExeBase() + game::kProtectedFlags)(a);
        Log("star: %s reads 'star' (frame %llu): +0x6C8 %08X, class check %d (exe+0x3D3570 %d; +0x120 %08X, +0x18C "
            "%08X, +0x9B8 %08X, +0x126 %02X, +0xD70 %.1f, exe+0x2A11400 %08X), motion %d, HP slot %u",
            a == ours ? "our Sora" : a == PuppetCloneActor() ? "the copy" : "another player actor",
            static_cast<unsigned long long>(g_frame), ReadAt<std::uint32_t>(a + 0x6C8), prot, inner,
            ReadAt<std::uint32_t>(a + 0x120), ReadAt<std::uint32_t>(a + 0x18C), ReadAt<std::uint32_t>(a + 0x9B8),
            ReadAt<std::uint8_t>(a + 0x126), ReadAt<float>(a + 0xD70), ReadAt<std::uint32_t>(ExeBase() + 0x2A11400),
            ReadAt<std::int32_t>(a + 0x180), ReadAt<std::uint32_t>(ExeBase() + game::kSoraSlot));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("star: exception reading the protection check");
    }
}

// Host: before a big move a boss's script waits while the player it's after is protected, as a Sora in its Limit is (F1673). The
// copy isn't, so the friend's Limit didn't hold him back: while it runs, the answer for the copy is yes too (TODO 1.276, your pick).
// The same for a roll's safe frames: the roll's action sets that timer, not its motion, and the copy only plays the motion, so
// Sephiroth caught a rolling friend (issue 11, TODO 1.512). The newest packet's: the roll itself is shown a moment later.
void StarForPeerLimit(std::uint64_t asked, std::uint64_t* answer) {
    static const bool old = EnvInt("KH2COOP_TEST_OLD_ARENA", 0) == 1;  // bench only
    if (old || static_cast<std::uint32_t>(*answer) || !AvatarLinkIsHost()) return;
    PeerPose peer;
    const bool limit = LimitSyncPeerLimit();
    if (!limit && !(AvatarLinkPeerNow(peer) && (peer.ride & 4))) return;
    const std::uintptr_t a = ActorOf(asked);
    if (!a || a != PuppetCloneActor()) return;
    *answer |= 1;  // its type tag kept
    static std::uint32_t told = 0;
    if (told++ % 60 == 0 && told < 2400)
        Log("star: a script (host#%u) asks about the friend's copy %s: answered yes, it waits (asked %u times)",
            WorldSyncNetIdOf(ScriptActor(), nullptr), limit ? "during the friend's Limit" : "while nothing hits the friend's Sora", told);
}

// A script ending the loop of an effect that has already run out (TODO 5.2d, L1563): 0/44 and 0/85 write through the
// effect's part (+0x30) unchecked, and the game zeroes the part once the effect has ended (F268): a crash at
// exe+0x2C2830. Seen once, 2026-11-18, on a Gummi boss's death; likely our shared kill (TODO 5.2b) put it down at a
// point of its loop where the game never lets it die. What must exist: the record the script's handle points at, read
// now, and its part. Not there: 0/44 isn't run (nothing is left to end); 0/85 gets only the hard stop its kill makes
// (game::kStopEffect, which checks the part: +0xC |= 0x10001 where 0/85 sets bit 0), so the record still finishes, as
// motion_mirror.cpp does (F382); a handle whose area is gone isn't run at all. Our world mirror isn't told of either.
constexpr std::uintptr_t kFxFlags = 0xC, kFxPart = 0x30;  // effect: +0xC flags, +0x30 its part (motion_mirror.cpp)
std::uint32_t g_endedLoops = 0;

bool SkipEndedLoop(int index, std::uintptr_t effect) {
    std::uintptr_t part = 0;
    const bool known = effect && ReadAny(effect + kFxPart, &part);
    if (known && part) return false;  // it still plays: the game's own call
    const bool stop = index == 85 && known;
    if (stop) reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kStopEffect)(effect);
    if (g_endedLoops++ < 20)
        Log("world census: script call 0/%d on an effect that has already run out (%s): %s (TODO 5.2d)", index,
            effect ? "its part is gone" : "no record", stop ? "only its kill's stop run" : "not run");
    return true;
}

bool EndsLoopOfEndedEffect(const TrapName& name, const std::uint64_t* args) {
    if (name.table != 0 || (name.index != 44 && name.index != 85)) return false;
    return SkipEndedLoop(name.index, DecodeHandle(static_cast<std::uint32_t>(args[0])));  // the handle: its low word
}

// 0/53 trap_effect_pos and 0/54 (its direction) read the effect's part unchecked and copy from it into a vector of the
// exe's, whose handle they return (exe+0x41E2C0 -> exe+0x2AEA810, exe+0x41E380 -> exe+0x2AEA840; Ghidra 2026-12-03,
// L2215). A part the game has freed (a fade or a loop end ran out, F268; world mirror's twin end fades effects a
// host-run enemy's own script may still read, TODO 1.295) is a null read. What must exist: the effect's record and
// its part. Not there: the game's own call isn't run, and the script gets that vector as the last call left it.
constexpr std::uintptr_t kFxPosAnswer = 0x2AEA810, kFxDirAnswer = 0x2AEA840;
std::uint32_t g_goneReads = 0;

bool ReadsGoneEffect(const TrapName& name, std::uint64_t* args) {
    if (name.table != 0 || (name.index != 50 && name.index != 53 && name.index != 54)) return false;
    const std::uintptr_t effect = DecodeHandle(static_cast<std::uint32_t>(args[0]));
    std::uint32_t flags = 0;
    // 0/50 trap_effect_is_active: any part counts as playing, so a freed effect's fill pattern does too (F162, L2504) and
    // its script goes on using it. Freed, or no effect at all: 0 (Hercules's thread on a sphere the twin end freed, 1.298).
    if (name.index == 50) {
        if (effect && !(ReadAny(effect + kFxFlags, &flags) && flags == 0xEFACCAFE)) return false;
        args[0] = static_cast<std::uint64_t>(kTagInt) << 32;
        return true;
    }
    std::uintptr_t part = 0;
    if (effect && ReadAny(effect + kFxFlags, &flags) && flags != 0xEFACCAFE && ReadAny(effect + kFxPart, &part) && part)
        return false;  // it still plays: the game's own call
    const std::uintptr_t answer = ExeBase() + (name.index == 53 ? kFxPosAnswer : kFxDirAnswer);
    std::uint32_t h = HandleOf(answer);
    if (!h) h = reinterpret_cast<std::uint32_t(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kEncodeHandle)(answer);
    args[0] = static_cast<std::uint64_t>(kTagAddr) << 32 | h;
    if (g_goneReads++ < 20) {
        char by[64];
        Name(ScriptActor(), by, sizeof(by));
        Log("world census: script call 0/%d by %s on an effect whose part is gone: not run, its last answer given "
            "(%u so far)", name.index, by, g_goneReads);
    }
    return true;
}

// GitHub issue 9: Minnie's and King Mickey's light balls make attacks in a loop that waits only while their own effect
// plays. With it ended under them (world mirror's EndOwnTwin, OwnStartRunsAlone) the loop never ends and fills the memory.
// Past the limit 2/10 answers 0, the game's own answer with no memory left: both scripts leave by it and clean up.
constexpr int kMostAttacks = 64;    // by one thread in one frame; no counted loop in the game's scripts goes over 12
std::uintptr_t g_attackThread = 0;  // only compared
int g_attacksByThread = 0;          // cleared each frame, and when that thread's record is made again
std::uint32_t g_attacksRefused = 0;

// Final Xemnas's laser dome (8/3): each start makes a task on the one record at exe+0x2B59250; the first of two tasks to
// end clears it and the other reads nothing: the game closes (exe+0x538404, L2639, TODO 1.545). So never a second one.
constexpr std::uintptr_t kLaserDome = 0x2B59250;
bool SecondLaserDome(const TrapName& name) {
    if (name.table != 8 || name.index != 3 || !ReadExe<std::uintptr_t>(kLaserDome)) return false;
    Log("world census: a second laser dome while the first is still up: not started");
    return true;
}

bool RefusesAttack(const TrapName& name, std::uint64_t* args) {
    if (name.table != 2) return false;
    // What a script does with the attack it just made: the game uses it unchecked (Ghidra; 2/38 crashed at exe+0x432599).
    // With none (2/10 answered 0) the call does nothing and an asking one answers 0 (TODO 1.506).
    switch (name.index) {
        case 12: case 14: case 17: case 18: case 19: case 22: case 29: case 38: case 39:
            if (DecodeHandle(static_cast<std::uint32_t>(args[0]))) return false;
            if (name.flags & kReturns) args[0] = static_cast<std::uint64_t>(kTagInt) << 32;
            return true;
    }
    if (name.index != 10) return false;
    const std::uintptr_t thread = WorldCensusScriptThread();
    if (g_attackThread != thread) g_attackThread = thread, g_attacksByThread = 0;
    if (++g_attacksByThread <= kMostAttacks) return false;
    args[0] = static_cast<std::uint64_t>(kTagAddr) << 32;
    if (g_attacksRefused++ < 20) {
        char by[64];
        Name(ScriptActor(), by, sizeof(by));
        Log("world census: %s's script made %d attacks in one frame: no more in it (%u refused so far)", by, kMostAttacks,
            g_attacksRefused);
    }
    return true;
}

// TODO 1.322 research (KH2COOP_CALLBACK_CENSUS=1; the friend's game only): every script call a host-run enemy's own
// script still makes in our game (one brain skips its brain), by model, call and where it ran from: a motion callback
// (script event 0x11), an effect callback (0x10), another script event run at once (exe+0x3E1840), or a thread (its
// magic threads and the like). Counted before our holds, so a call they drop is counted too. Logged every 30 s and at
// each room change, then cleared.
struct CensusRow {
    std::uint32_t objId, count;
    std::uint16_t k;
    std::uint8_t source;  // 0 a thread, 1 motion callback, 2 effect callback, 3 another script event
    char model[24];
};
constexpr int kCensusRows = 4096;
CensusRow g_cbRows[kCensusRows];
std::uint32_t g_cbFull = 0;
bool g_cbCensus = false;
int g_events[8];
int g_eventDepth = 0;
DWORD g_eventThread = 0;
std::uint64_t g_cbReportFrame = 0;
std::uint32_t g_cbRoomGen = 0;
const char* const kSources[] = {"a thread", "a motion callback", "an effect callback", "another script event"};

// Host, TODO 1.322 rule B (your pick 'Host tags callback objects' 2026-11-29): what an enemy's motion or effect callback
// (script events 0x11 / 0x10) does, directly or in a magic thread it started. 2/20 returns a wrapper whose first word is
// the new script thread's handle (exe+0x432CD0 -> exe+0x3C4E90). The friend's game skips those callbacks with the
// switch on, so it never makes these objects itself: its spawn sync copies them at once (world_sync.cpp).
struct CallbackThread {
    std::uintptr_t thread, owner;  // a thread record is reused: the same owner (+0x60) and 20 s at most prove it
    std::uint64_t ms;
    bool other;  // started in a land, attack or reflect event, not a callback: only for WorldCensusFriendRunsThis
};
CallbackThread g_cbThreads[256];
int g_cbThreadNext = 0;
std::uint32_t g_cbTagged = 0;
bool InCallbackLineage() {
    if (g_eventDepth > 0 && g_eventThread == GetCurrentThreadId())
        for (int d = 0; d < g_eventDepth && d < 8; ++d)
            if (g_events[d] == 0x10 || g_events[d] == 0x11) return true;
    std::uintptr_t thread = 0, owner = 0;
    if (!ReadAny(ExeBase() + game::kScriptThread, &thread) || !thread || !ReadAny(thread + 0x60, &owner)) return false;
    const std::uint64_t now = GetTickCount64();
    for (const CallbackThread& t : g_cbThreads)
        if (t.thread == thread && t.owner == owner && !t.other && now - t.ms < 20000) return true;
    return false;
}
// A magic thread just started (2/20's result) that the friend's game starts too.
void NoteCallbackThread(std::uint64_t result, bool callback) {
    std::uintptr_t wrapper = DecodeHandle(static_cast<std::uint32_t>(result)), thread = 0, owner = 0;
    std::uint32_t h = 0;
    if (!wrapper || !ReadAny(wrapper, &h) || !h || !(thread = DecodeHandle(h)) || !ReadAny(thread + 0x60, &owner)) return;
    g_cbThreads[g_cbThreadNext++ % 256] = {thread, owner, GetTickCount64(), !callback};
}

void CensusCount(int k) {
    if (AvatarLinkIsHost()) return;
    std::uintptr_t owner = ScriptActor();
    if (!owner || !WorldSyncSkipsBrain(owner)) return;
    std::uint8_t source = 0;
    if (g_eventDepth > 0 && GetCurrentThreadId() == g_eventThread) {
        int e = g_events[g_eventDepth <= 8 ? g_eventDepth - 1 : 7];
        source = e == 0x11 ? 1 : e == 0x10 ? 2 : 3;
    }
    ActorInfo i;
    Info(owner, i);
    std::uint64_t h = (static_cast<std::uint64_t>(i.objId) * 2654435761u + static_cast<std::uint64_t>(k) * 40503u) ^ source;
    for (int n = 0; n < 64; ++n) {
        CensusRow& r = g_cbRows[(h + n) % kCensusRows];
        if (!r.count) {
            r.objId = i.objId, r.k = static_cast<std::uint16_t>(k), r.source = source, r.count = 1;
            std::memcpy(r.model, i.model, sizeof(r.model));
            return;
        }
        if (r.objId == i.objId && r.k == k && r.source == source) {
            ++r.count;
            return;
        }
    }
    ++g_cbFull;
}

void CensusReport(const char* why) {
    static std::uint16_t used[kCensusRows];
    int count = 0;
    for (int a = 0; a < kCensusRows; ++a)
        if (g_cbRows[a].count) used[count++] = static_cast<std::uint16_t>(a);
    std::sort(used, used + count, [](std::uint16_t x, std::uint16_t y) {
        const CensusRow &a = g_cbRows[x], &b = g_cbRows[y];
        return a.objId != b.objId ? a.objId < b.objId : a.source != b.source ? a.source < b.source : a.count > b.count;
    });
    bool any = count > 0;
    for (int a = 0; a < count;) {  // one line per model and source, its calls most first
        const CensusRow& first = g_cbRows[used[a]];
        char text[900];
        int n = 0, names = 0, b = a;
        std::uint32_t total = 0;
        for (; b < count && g_cbRows[used[b]].objId == first.objId && g_cbRows[used[b]].source == first.source; ++b) {
            const CensusRow& r = g_cbRows[used[b]];
            total += r.count;
            if (n < static_cast<int>(sizeof(text)) - 80)
                n += std::snprintf(text + n, sizeof(text) - n, "%s%u/%u %s x%u", names++ ? ", " : "",
                                   kNames[r.k].table, kNames[r.k].index, kNames[r.k].name, r.count);
        }
        Log("callback census (%s): %s from %s: %u calls: %s", why, first.model, kSources[first.source], total, text);
        a = b;
    }
    std::memset(g_cbRows, 0, sizeof(g_cbRows));
    if (any && g_cbFull) Log("callback census: %u calls not counted (the table was full)", g_cbFull);
    g_cbFull = 0;
}

void Called(int k, std::uint64_t* args) {
    TrapState& t = g_trap[k];
    if (!CoopActive()) return t.real(args);
    ++t.count;
    if (g_cbCensus) CensusCount(k);
    if (t.room != g_roomGen) {
        t.room = g_roomGen;
        t.logged = t.diffs = t.repeats = 0;
        t.last = 0;
    }
    const TrapName& name = kNames[k];
    bool returns = (name.flags & kReturns) != 0;
    int argc = static_cast<int>(name.flags & 0xFFFF);
    if (argc > 16) argc = 16;
    bool log = g_trapLog && !t.quiet && t.logged < (returns && !t.makes ? kLogQueries : kLogActions);
    // A Sora's 1/120 (its spell's aim, TODO 1.416's bench) past the query cap, which an enemy's own 1/120 fills.
    if (g_trapLog && !log && !t.quiet && name.table == 1 && name.index == 120 && t.logged < kLogActions) {
        const std::uintptr_t by = ScriptActor();
        log = by && (by == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead) || by == PuppetCloneActor());
    }
    bool mirror = WorldMirrorWants(name.table, name.index);
    bool limitFx = MotionMirrorWantsTrap(name.table, name.index);  // the Limit script's effects, either game
    SharedMoveOnCall(name.table, name.index, args);  // watches only (a boss's move both players play)
    if (ReactionSyncCopyLockOn(name.table, name.index, args)) return;  // the copy's lock-on target: the friend's
    if (ReactionSyncCopySpellTarget(name.table, name.index, args)) return;  // the copy's spell's target: the copy
    // 1/101 trap_obj_motion_is_capture on a party member just picked: the script is about to take it (the Twin Lords'
    // freeze and burn, Zexion's books). For the copy the answer is yes: a script leaves a held member alone (TODO 1.421).
    if (name.table == 1 && name.index == 101 && PuppetPartyCopyAsked(ActorOf(args[0]))) {
        static int logged = 0;
        if (logged < 40 && ++logged) {
            char by[48];
            Name(ScriptActor(), by, sizeof(by));
            Log("party: %s asked if the copy it got from a party slot is held: yes, so it leaves it alone (TODO 1.421)", by);
        }
        args[0] = (static_cast<std::uint64_t>(kTagInt) << 32) | 1;
        return;
    }
    if (SummonSyncHolds(name.table, name.index, args, argc)) {  // our leaving summon's call on what its script never made
        // Its result, if any, stays 'never set': the calls that take it are held too (an int 0 from a held
        // trap_obj_sheet went into trap_sheet_get_drive_time: a crash at exe+0x536F90).
        if (returns) args[0] = 0xEFACCAFEEFACCAFEull;
        return;
    }
    if (GrabSyncHolds(name.table, name.index, args) ||      // a grab's camera or flash: the friend's (sent)
        ReactionSyncHolds(name.table, name.index, args) ||  // a reaction command for the friend (held back)
        MissionSyncHolds(name.table, name.index, args) ||   // our mission value call: the host's values count
        WorldMirrorHolds(name.table, name.index, args)) {   // our bound enemy's own prizes: the host's come
        // Not run: a call that returns a value still gives its script 0, not its first argument left in args[0]
        // (today only 1/29, a skipped or refused capture, whose script would read the grabber's handle as the id).
        if (returns) args[0] = static_cast<std::uint64_t>(kTagInt) << 32;
        return;
    }
    // Host: a script's end of an effect (0/44 loop end, 0/51 kill, 0/52 fade, 0/85 loop end and kill): a boss's bind
    // it kept ends its hold on that Sora (aggro.cpp, TODO 1.370)
    if (name.table == 0 && (name.index == 44 || name.index == 51 || name.index == 52 || name.index == 85) &&
        AvatarLinkIsHost())
        AggroEffectEnded(static_cast<std::uint32_t>(args[0]), name.index);
    if (EndsLoopOfEndedEffect(name, args)) return;  // 0/44, 0/85 on an effect already gone (TODO 5.2d)
    if (ReadsGoneEffect(name, args)) return;  // 0/50, 0/53, 0/54 on an effect that is gone (TODO 1.295, 1.298)
    if (name.table == 2 && (name.index == 11 || name.index == 21)) MotionMirrorBarrierCall(name.index, args);  // TODO 1.494
    if (SecondLaserDome(name)) return;
    if (AggroSpotCall(name.table, name.index, args, t.real)) return;  // Zexion's circle: either player's place (TODO 1.561)
    if (name.table == 1 && name.index == 132 && AvatarLinkIsHost()) AggroTargetFreed(static_cast<std::uint32_t>(args[0]));
    if (RefusesAttack(name, args)) return;  // 2/10 in an endless loop, and calls on no attack (GitHub issue 9)
    if (name.table == 1 && name.index == 111) {  // a ride steered by the held copy: the friend's stick and place
        std::uintptr_t rider = ActorOf(args[0]), vec = DecodeHandle(static_cast<std::uint32_t>(args[1]));
        std::uint32_t bits = static_cast<std::uint32_t>(args[2]);  // the speed's float bits, as the game reads them
        float speed;
        std::memcpy(&speed, &bits, sizeof(speed));
        GrabSyncBeforeSetMovement(rider, vec, speed);  // TODO 1.359 (the friend's stick: puppet.cpp's HeldSteer)
    }
    // 1/113 trap_player_get_movement(rider): its answer for the held copy, the friend's stick (after: args[0] is the
    // answer by then, TODO 1.266)
    std::uintptr_t stickOf = name.table == 1 && name.index == 113 ? ActorOf(args[0]) : 0;
    // 1/11 trap_sysobj_motion_start by our form body's script on a motion it went into this frame (TODO 1.205)
    const bool secondStart = name.table == 1 && name.index == 11 && MotionMirrorSecondStart(args, argc);
    const std::int32_t secondMotion = secondStart ? static_cast<std::int32_t>(args[1]) : 0;
    // 0/80 pad_is_button(n), 0/81 pad_is_trigger(n) read pad 0, the host's: for the script hooked on the copy, the
    // friend's (after: args[0] is the answer by then, TODO 1.126)
    bool padRead = name.table == 0 && (name.index == 80 || name.index == 81);
    // 1/3 trap_sysobj_player: for a Light Cycle enemy that rides with the other player, their cycle (after: args[0]
    // is the answer by then, TODO 1.274)
    const std::uintptr_t whoAsks = name.table == 1 && name.index == 3 ? ScriptActor() : 0;
    // ... and for a script with no actor, a mission's, that hears of the friend's hit: the copy (TODO 1.497)
    const bool missionAsks = name.table == 1 && name.index == 3 && !whoAsks;
    if (whoAsks) PuppetPartyAskOver();  // what it asks next is about the player, not a party member (Zexion's target)
    // 1/34 trap_event_is_exec on the host: 'yes' to a script whose scene camera plays in the friend's game (TODO 1.354)
    const std::uintptr_t eventAsker = name.table == 1 && name.index == 34 && AvatarLinkIsHost() ? ScriptActor() : 0;
    const bool formAsk = name.table == 6 && name.index == 2;  // the player's form: a die or card counts for both (TODO 1.419)
    // A host-run enemy's own effect start: hidden after the game's call, args[0] its handle by then (TODO 1.322 D)
    const std::uintptr_t hideFxOf = returns ? WorldMirrorHidesOwnEffect(name.table, name.index, args) : 0;
    // Host: a magic thread started in an enemy's callback (or in a thread one started): noted after the call (rule B)
    const bool sharedThread = name.table == 2 && name.index == 20 && AvatarLinkIsHost() && WorldCensusFriendRunsThis();
    const bool cbThread = sharedThread && InCallbackLineage();
    int padBit = static_cast<int>(static_cast<std::uint32_t>(args[0]) & 0x3F);
    std::uintptr_t padThread = 0;
    if (padRead) ReadAny(ExeBase() + game::kScriptThread, &padThread);
    bool unsent = g_unsentLog && !mirror && !t.unsentSkip && g_unsentLines < kUnsentLines && AvatarLinkIsHost();
    // An attach, a capture or a strike: its arguments, for after the game's call (GrabSyncAfterCall, TODO 1.338 step 3)
    // ... and a magic thread's start, for his combo's thread (2/20, TODO 1.394)
    bool after = (name.table == 1 && (name.index == 18 || name.index == 29)) ||
                 (name.table == 2 && (name.index == 17 || name.index == 20));
    // Host: 1/149 trap_obj_effect_start_bind_other(owner, effect, onto, keep, ...): a boss's bind its script keeps, for
    // after the game's call, args[0] its handle by then (aggro.cpp, TODO 1.370)
    const bool bindOther = name.table == 1 && name.index == 149 && AvatarLinkIsHost();
    const std::uintptr_t paxBy = name.table == 1 && name.index == 138 ? ScriptActor() : 0;  // for after the call (TODO 1.518)
    const bool savedTarget = name.table == 1 && name.index == 131 && AvatarLinkIsHost();  // for after the call (TODO 1.519)
    // trap_damage_is_reaction (2/8): its hit, for after the game's call (PuppetQuietHitReaction, TODO 1.257 case B)
    bool isReaction = name.table == 2 && name.index == 8;
    std::uint64_t reactionHit = isReaction ? args[0] : 0;
    // 2/66 trap_attack_get_reflect_count: its attack, for after the game's call (TODO 1.404)
    const std::uint32_t barrier = name.table == 2 && name.index == 66 ? static_cast<std::uint32_t>(args[0]) : 0;
    const bool ownTarget = name.table == 1 && name.index == 160 && AvatarLinkIsHost();  // for after the call (TODO 1.542)
    std::uint64_t at[4] = {};
    if (after || bindOther || paxBy || ownTarget) std::memcpy(at, args, sizeof(at));
    // The prizes an enemy's script gives go by our own player's Jackpot, Lucky Lucky and Drive Converter, whoever it fights: the
    // host's game gave them by the friend's when the friend was the nearer one (TODO 1.532).
    const OwnPlayerBack ours(WorldMirrorIsPrize(name.table, name.index));
    if (g_depth < 8) {
        g_curTrap[g_depth] = k;
        g_curArgs[g_depth] = args;
    }
    if (g_depth == 0) g_trapThread = GetCurrentThreadId();
    ++g_depth;
    if (!log && !mirror && !limitFx && !unsent) {
        std::uint64_t a0 = args[0];
        t.real(args);
        --g_depth;
        if (name.table == 1 && name.index == 225) StarReport(a0, args[0]), StarForPeerLimit(a0, args);
        if (after) GrabSyncAfterCall(name.table, name.index, at, args[0]);
        if (bindOther) AggroAfterEffectBind(ActorOf(at[0]), ActorOf(at[2]), static_cast<std::uint32_t>(at[3]),
                                            static_cast<std::uint32_t>(args[0]));
        if (stickOf) PuppetAfterGetMovement(stickOf);
        if (secondStart) MotionMirrorSendSecondStart(secondMotion);
        if (padRead) PuppetAfterPadRead(padThread, name.index == 81, padBit, args);
        if (whoAsks)
            StandInSharePlayer(whoAsks, args), GrabSyncComboPlayer(whoAsks, args), PuppetHookedPlayer(whoAsks, args);
        if (missionAsks) PuppetMissionPlayer(args);
        if (eventAsker) GrabSyncAfterEventAsk(eventAsker, args);
        if (formAsk) GrabSyncAfterFormAsk(args);
        if (hideFxOf) WorldMirrorHideEffect(hideFxOf, args[0]);
        if (sharedThread) NoteCallbackThread(args[0], cbThread);
        if (isReaction && PuppetQuietHitReaction(DecodeHandle(static_cast<std::uint32_t>(reactionHit))))
            args[0] &= 0xFFFFFFFF00000000ull;  // the answer 0, its type tag kept
        if (barrier) MotionMirrorReflectCount(barrier, args);
        if (paxBy) MotionMirrorAfterPaxStart(paxBy, at);
        if (savedTarget) AggroAfterTargetDup(ScriptActor(), static_cast<std::uint32_t>(args[0]));
        if (ownTarget) CompanionHealAfterOwnTarget(ScriptActor(), DecodeHandle(static_cast<std::uint32_t>(at[0])), ActorOf(at[1]));
        return;
    }
    std::uint64_t in[16];
    std::memcpy(in, args, argc * sizeof(std::uint64_t));
    std::uintptr_t owner = log || unsent ? ScriptActor() : 0;
    int pc = log ? ScriptPc() : 0;
    std::uintptr_t target = log && !returns && argc ? ActorOf(in[0]) : 0;
    char diff[400] = "";
    if (target && t.diffs < kDiffs) {
        ++t.diffs;
        CallWithDiff(t.real, args, target, diff, sizeof(diff));
    } else {
        t.real(args);
    }
    --g_depth;
    if (name.table == 1 && name.index == 225) StarReport(in[0], args[0]), StarForPeerLimit(in[0], args);
    if (after) GrabSyncAfterCall(name.table, name.index, at, args[0]);
    if (bindOther) AggroAfterEffectBind(ActorOf(at[0]), ActorOf(at[2]), static_cast<std::uint32_t>(at[3]),
                                        static_cast<std::uint32_t>(args[0]));
    if (stickOf) PuppetAfterGetMovement(stickOf);
    if (secondStart) MotionMirrorSendSecondStart(secondMotion);
    if (padRead) PuppetAfterPadRead(padThread, name.index == 81, padBit, args);
    if (whoAsks)
        StandInSharePlayer(whoAsks, args), GrabSyncComboPlayer(whoAsks, args), PuppetHookedPlayer(whoAsks, args);
    if (missionAsks) PuppetMissionPlayer(args);
    if (eventAsker) GrabSyncAfterEventAsk(eventAsker, args);
    if (formAsk) GrabSyncAfterFormAsk(args);
    if (hideFxOf) WorldMirrorHideEffect(hideFxOf, args[0]);
    if (sharedThread) NoteCallbackThread(args[0], cbThread);
    if (isReaction && PuppetQuietHitReaction(DecodeHandle(static_cast<std::uint32_t>(reactionHit))))
        args[0] &= 0xFFFFFFFF00000000ull;  // the answer 0, its type tag kept (as above)
    if (barrier) MotionMirrorReflectCount(barrier, args);
    if (paxBy) MotionMirrorAfterPaxStart(paxBy, at);
    if (savedTarget) AggroAfterTargetDup(ScriptActor(), static_cast<std::uint32_t>(args[0]));
    if (ownTarget) CompanionHealAfterOwnTarget(ScriptActor(), DecodeHandle(static_cast<std::uint32_t>(at[0])), ActorOf(at[1]));
    if (mirror) WorldMirrorOnTrap(name.table, name.index, in, argc, returns ? args[0] : 0);
    if (limitFx) MotionMirrorOnTrap(name.table, name.index, in, argc, returns ? args[0] : 0);
    if (unsent) LogUnsent(k, owner, in, argc);
    if (!log) return;
    std::uint64_t hash = 1469598103934665603ull ^ owner;  // FNV-1a over the actor, the arguments and the result
    for (int i = 0; i <= argc; ++i) {
        hash = (hash ^ (i < argc ? in[i] : returns ? args[0] : 0)) * 1099511628211ull;
    }
    // 1/120 trap_target_pos answers a vector the game reuses (exe+0x756B48): its contents, so a spell's aim can be
    // read and two different aims aren't folded as one (TODO 1.416's bench).
    float pos[3] = {};
    const std::uintptr_t posAt = returns && name.table == 1 && name.index == 120 && (args[0] >> 32) == kTagAddr
                                     ? DecodeHandle(static_cast<std::uint32_t>(args[0])) : 0;
    const bool hasPos = posAt && ReadAny(posAt, &pos[0]) && ReadAny(posAt + 4, &pos[1]) && ReadAny(posAt + 8, &pos[2]);
    if (hasPos) {
        std::uint32_t bits[3];
        std::memcpy(bits, pos, sizeof(bits));
        for (std::uint32_t b : bits) hash = (hash ^ b) * 1099511628211ull;
    }
    if (hash == t.last && !diff[0]) {
        ++t.repeats;
        return;
    }
    t.last = hash;
    ++t.logged;
    char again[40] = "";
    if (t.repeats) std::snprintf(again, sizeof(again), " (the one before: %u more times)", t.repeats);
    t.repeats = 0;
    char text[480];
    int n = 0;
    for (int i = 0; i < argc && n < static_cast<int>(sizeof(text)) - 2; ++i) {
        if (i) n += std::snprintf(text + n, sizeof(text) - n, ", ");
        n += FormatArg(in[i], text + n, static_cast<int>(sizeof(text)) - n);
    }
    text[n] = 0;
    char result[64] = "";
    if (returns) {
        std::memcpy(result, " = ", 4);
        int m = 3 + FormatArg(args[0], result + 3, static_cast<int>(sizeof(result)) - 3);
        if (hasPos && m < static_cast<int>(sizeof(result)))
            std::snprintf(result + m, sizeof(result) - m, " (%.0f, %.0f, %.0f)", pos[0], pos[1], pos[2]);
    }
    char who[48];
    Name(owner, who, sizeof(who));
    Log("trap %u/%u %s(%s)%s by %s pc %d frame %llu%s%s%s%s", name.table, name.index, name.name, text, result, who, pc,
        static_cast<unsigned long long>(g_frame), again, diff[0] ? " | changed: " : "", diff,
        g_depth ? " (inside another call)" : "");
}

template <int K>
void __fastcall Thunk(std::uint64_t* args) {
    Called(K, args);
}
template <int... K>
std::array<PFN_Trap, sizeof...(K)> MakeThunks(std::integer_sequence<int, K...>) {
    return {{&Thunk<K>...}};
}

bool Quiet(const char* name) {
    static const char* const kQuiet[] = {"trap_vector_", "trap_abs", "trap_frametime", "trap_puti", "trap_putf",
                                         "trap_puts", "trap_stput", "trap_sqrt", "trap_sin", "trap_cos",
                                         "trap_atan", "trap_vector"};
    for (const char* q : kQuiet)
        if (std::strncmp(name, q, std::strlen(q)) == 0) return true;
    return false;
}

// Left out of the log of calls not sent: maths and prints (Quiet), queries (a result and not 'Makes'), the calls of an
// enemy's own thinking, moves and attacks (one brain: only the host's enemies think; world sync sends where they are
// and their motions, the host's game deals their damage), and the calls other modules take care of.
bool UnsentSkip(const TrapName& name, bool quiet, bool makes) {
    if (quiet || ((name.flags & kReturns) && !makes)) return true;
    static const char* const kInternal[] = {
        "trap_act_", "trap_obj_act_", "trap_obj_set_act_table", "trap_attack_", "trap_target_", "trap_memory_",
        "method_vector_", "trap_vector", "trap_obj_wish_dir", "trap_obj_set_movement", "trap_obj_search",
        "trap_obj_set_pos", "trap_obj_move_request", "trap_sysobj_motion_", "trap_obj_motion_", "trap_magic_start_thread",
        "trap_teamwork_", "trap_obj_set_dir", "trap_obj_fly", "trap_obj_set_unit_arg", "trap_thread_",
        // objects made, dying, leaving: spawn sync and world sync
        "trap_sysobj_appear", "trap_obj_dead", "trap_obj_leave"};
    for (const char* q : kInternal)
        if (std::strncmp(name.name, q, std::strlen(q)) == 0) return true;
    if (MissionSyncCovers(name.table, name.index)) return true;
    if (name.table == 1 && (name.index == 165 || name.index == 237)) return true;  // reaction_sync.cpp
    if (name.table == 1 && (name.index == 29 || name.index == 112 || name.index == 153 || name.index == 164))
        return true;  // grab_sync.cpp
    if (name.table == 0 && (name.index == 31 || name.index == 32)) return true;  // grab_sync.cpp (white flash)
    return false;
}

// Calls that return what they made: an effect start returned a handle and was capped like a query (12 per room), so
// most of a fight's effects were missing from the log. A capture too (it returns its id): Groundshaker's throw, Fend
// and climb captures came after the 12th (bench 2026-11-30).
bool Makes(const char* name) {
    if (!std::strcmp(name, "trap_obj_motion_capture")) return true;
    static const char* const kMakes[] = {"_start", "_appear", "_new", "_alloc", "_dup"};
    for (const char* m : kMakes)
        if (std::strstr(name, m)) return true;
    return false;
}

void InstallTrapLog() {
    static const std::array<PFN_Trap, kTrapCount> thunks = MakeThunks(std::make_integer_sequence<int, kTrapCount>{});
    std::uintptr_t exe = ExeBase();
    int patched = 0, skipped = 0;
    for (int k = 0; k < kTrapCount; ++k) {
        const TrapName& name = kNames[k];
        std::uintptr_t table = ReadAt<std::uintptr_t>(exe + kTrapTables + 8 * name.table);
        if (!InExe(table)) {
            ++skipped;
            continue;
        }
        std::uintptr_t entry = table + 16 * name.index;
        auto fn = ReadAt<std::uintptr_t>(entry);
        if (ReadAt<std::uint32_t>(entry + 8) != name.flags || !fn) {
            if (skipped++ < 5)
                Log("trap log: %u/%u %s: entry differs (flags 0x%X, fn 0x%llX); not logged", name.table, name.index,
                    name.name, ReadAt<std::uint32_t>(entry + 8), static_cast<unsigned long long>(fn));
            continue;
        }
        if (fn <= exe + game::kTextStart || fn >= exe + game::kTextEnd) {  // already redirected (scene_sync.cpp, another mod): we go in front
            HMODULE module = nullptr;
            char path[MAX_PATH] = "?";
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCSTR>(fn), &module))
                GetModuleFileNameA(module, path, sizeof(path));
            const char* file = std::strrchr(path, '\\');
            Log("trap log: %u/%u %s already goes to %s+0x%llX (redirected before us); logged in front of it", name.table,
                name.index, name.name, file ? file + 1 : path,
                static_cast<unsigned long long>(module ? fn - reinterpret_cast<std::uintptr_t>(module) : fn));
        }
        g_trap[k].real = reinterpret_cast<PFN_Trap>(fn);
        g_trap[k].quiet = Quiet(name.name);
        g_trap[k].makes = Makes(name.name);
        g_trap[k].unsentSkip = UnsentSkip(name, g_trap[k].quiet, g_trap[k].makes);
        DWORD old;
        if (!VirtualProtect(reinterpret_cast<void*>(entry), 8, PAGE_READWRITE, &old)) {
            ++skipped;
            continue;
        }
        InterlockedExchange64(reinterpret_cast<volatile LONG64*>(entry),
                              static_cast<LONG64>(reinterpret_cast<std::uintptr_t>(thunks[k])));
        VirtualProtect(reinterpret_cast<void*>(entry), 8, old, &old);
        ++patched;
    }
    Log("trap log: %d of %d script calls logged (%d skipped)", patched, kTrapCount, skipped);
}

// Every 10 s: the calls made since, most first.
void LogCounts() {
    std::uint64_t now = GetTickCount64();
    if (now - g_countsTick < 10000) return;
    g_countsTick = now;
    std::uint64_t total = 0;
    int used = 0;
    for (const TrapState& t : g_trap)
        if (t.count) total += t.count, ++used;
    if (!total) return;
    Log("trap counts, last 10 s: %llu calls, %d different, room 0x%02X/0x%02X", static_cast<unsigned long long>(total),
        used, ReadAt<std::uint8_t>(ExeBase() + game::kNow), ReadAt<std::uint8_t>(ExeBase() + game::kNow + 1));
    char line[400];
    int n = 0;
    for (;;) {
        int best = -1;
        for (int k = 0; k < kTrapCount; ++k)
            if (g_trap[k].count && (best < 0 || g_trap[k].count > g_trap[best].count)) best = k;
        if (best < 0) break;
        const char* name = kNames[best].name;
        if (std::strncmp(name, "trap_", 5) == 0) name += 5;
        n += std::snprintf(line + n, sizeof(line) - n, "%s%s %u", n ? ", " : "  ", name, g_trap[best].count);
        g_trap[best].count = 0;
        if (n > 300) {
            Log("%s", line);
            n = 0;
        }
    }
    if (n) Log("%s", line);
}

// ---- Census ----
struct Made {
    std::uintptr_t actor;
    std::uint32_t objId;
    int trap;              // the script call that asked, -1 = game code
    std::uintptr_t owner;  // the actor whose script it was
    char chain[100];
};
Made g_made[64];
int g_madeNext = 0;
// Objects a script made (Data Roxas's keyblades, made by his trap_sysobj_appear) and their maker, kept with one brain
// too (not only with the census): aggro.cpp gives such an object its maker's player (WorldCensusMadeBy).
struct Owner {
    std::uintptr_t actor;
    std::uint32_t objId;
    std::uintptr_t owner;
    bool callback;  // host: made in an enemy's callback or a thread one started (rule B's tag)
    // The maker, taken at the make: its script thread is running then, so it's live (liveness registry). Once it's
    // freed or the room changes, WorldCensusMadeBy names no maker and the object has our Sora as its player; also
    // after the registry's map fills, which refuses every take (seen only in 04/11's crowd, after 3 min).
    live::Held maker;
};
Owner g_owners[128];
int g_ownerNext = 0;

using PFN_Factory = std::uintptr_t(__fastcall*)(std::uint32_t objId, const float* pos, float yaw);
PFN_Factory g_realFactory = nullptr;

std::uintptr_t __fastcall HookFactory(std::uint32_t objId, const float* pos, float yaw) {
    std::uintptr_t a = g_realFactory(objId, pos, yaw);
    live::OnMade(a);  // first: something new at this address
    int trap = g_depth > 0 && g_depth <= 8 ? g_curTrap[g_depth - 1] : -1;
    if (a && trap >= 0) {
        Owner* slot = nullptr;
        for (Owner& o : g_owners)
            if (o.actor == a) slot = &o;  // the same memory made again: replace
        if (!slot) slot = &g_owners[g_ownerNext++ % 128];
        const bool callback = AvatarLinkIsHost() && InCallbackLineage();
        const std::uintptr_t owner = ScriptActor();
        *slot = {a, objId, owner, callback, live::TakeSeen(owner)};
        if (callback && g_cbTagged++ < 10) {
            char maker[48] = "?";
            Name(slot->owner, maker, sizeof(maker));
            Log("world census: %s made object %#x in a callback or a thread one started: tagged for the friend's "
                "spawn sync (TODO 1.322 rule B)", maker, objId);
        }
        WorldSyncScriptMade(a, slot->owner);  // one brain: a copy from birth when our copy of a host enemy made it
    }
    if (!g_census) return a;
    Made& m = g_made[g_madeNext++ % 64];
    m.actor = a;
    m.objId = objId;
    m.trap = g_depth > 0 && g_depth <= 8 ? g_curTrap[g_depth - 1] : -1;
    m.owner = m.trap >= 0 ? ScriptActor() : 0;
    CallerChain(m.chain, sizeof(m.chain), 0);
    char name[48], owner[48];
    Name(a, name, sizeof(name));
    Name(m.owner, owner, sizeof(owner));
    float p[3] = {};
    if (pos) SafeCopy(p, reinterpret_cast<std::uintptr_t>(pos), sizeof(p));
    Log("census: made %s (object 0x%X) at (%.0f, %.0f, %.0f) %s%s%s%s, from %s, frame %llu", name, objId, p[0], p[1],
        p[2], m.trap >= 0 ? "by script call " : "by game code", m.trap >= 0 ? kNames[m.trap].name : "",
        m.trap >= 0 ? " of " : "", m.trap >= 0 ? owner : "", m.chain, static_cast<unsigned long long>(g_frame));
    return a;
}

const Made* MadeFor(std::uintptr_t a, std::uint32_t objId) {
    for (int i = 0; i < 64; ++i) {
        const Made& m = g_made[(g_madeNext - 1 - i + 64 * 64) % 64];
        if (m.actor == a && (m.objId & 0xFFFF) == (objId & 0xFFFF)) return &m;
    }
    return nullptr;
}

struct Seen {
    std::uintptr_t actor;
    std::uint32_t objId;
    std::uint64_t first, last;  // frames
    char model[16];
};
Seen g_seen[300];
int g_seenCount = 0;
std::uint16_t g_room = 0xFFFF;
bool g_wasField = false;
std::uint64_t g_dumpFrame = 0;

void Describe(std::uintptr_t a, char* out, int size) {
    ActorInfo i;
    Info(a, i);
    int n = std::snprintf(out, size, "%s#%llX obj 0x%X t%u", i.model, static_cast<unsigned long long>(a & 0xFFFFFF),
                          i.objId, i.type);
    __try {
        std::uintptr_t stats = ReadAt<std::uintptr_t>(a + game::kActorStats);
        const float* pos = reinterpret_cast<const float*>(a + game::kActorPlace);
        std::uintptr_t cls = DecodeHandle(ReadAt<std::uint32_t>(a));
        n += std::snprintf(out + n, size - n,
                           " team %u hp %d pos (%.0f %.0f %.0f) mot %d%s thr %u f120 0x%X 9b8 0x%X fade %.2f cls %s0x%llX "
                           "self4 %d",
                           ReadAt<std::uint32_t>(a + game::kActorTeam), stats && Readable(stats, 4) ? ReadAt<std::int32_t>(stats) : -1,
                           pos[0], pos[1], pos[2],
                           ReadAt<std::int32_t>(a + game::kActorMotion), ReadAt<std::uintptr_t>(a + game::kActorMotionBank) ? " (bank)" : "",
                           ReadAt<std::uint32_t>(a + kThreads), ReadAt<std::uint32_t>(a + kFlags120),
                           ReadAt<std::uint32_t>(a + game::kActorFlags), ReadAt<float>(a + kFade), InExe(cls) ? "exe+" : "",
                           static_cast<unsigned long long>(InExe(cls) ? cls - ExeBase() : cls),
                           DecodeHandle(ReadAt<std::uint32_t>(a + 4)) == a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::snprintf(out + n, size - n, " (not readable)");
        return;
    }
    if (n >= size - 8) return;
    if (i.serial) {
        std::snprintf(out + n, size - n, " | spawn serial %u", i.serial);
    } else if (const Made* m = MadeFor(a, i.objId)) {
        char owner[48];
        Name(m->owner, owner, sizeof(owner));
        if (m->trap >= 0)
            std::snprintf(out + n, size - n, " | made by %s of %s", kNames[m->trap].name, owner);
        else
            std::snprintf(out + n, size - n, " | made by %s", m->chain);
    } else {
        std::snprintf(out + n, size - n, " | no spawn record");
    }
}

void CensusFrame() {
    std::uintptr_t exe = ExeBase();
    std::uint16_t room = static_cast<std::uint16_t>(ReadAt<std::uint8_t>(exe + game::kNow) << 8 | ReadAt<std::uint8_t>(exe + game::kNow + 1));
    bool field = ReadAt<std::uint8_t>(exe + game::kInField) != 0;
    if (room != g_room || (field && !g_wasField)) {
        g_room = room;
        ++g_roomGen;
        g_seenCount = 0;
        g_dumpFrame = g_frame + 60;
    }
    g_wasField = field;
    if (!g_census || !field || g_frame % 15 != 0) return;
    bool dump = g_frame >= g_dumpFrame;
    bool first = g_seenCount == 0;
    if (dump) {
        g_dumpFrame = g_frame + 600;
        Log("census: room 0x%02X/0x%02X, frame %llu, the actor list:", room >> 8, room & 0xFF,
            static_cast<unsigned long long>(g_frame));
    }
    char text[400];
    int count = 0;
    __try {
        std::uintptr_t a = ReadAt<std::uintptr_t>(exe + game::kListHead);
        for (int n = 0; a && n < 512; ++n, a = DecodeHandle(ReadAt<std::uint32_t>(a + game::kNextActor))) {
            ++count;
            ActorInfo i;
            Info(a, i);
            int s = 0;
            while (s < g_seenCount && !(g_seen[s].actor == a && g_seen[s].objId == i.objId)) ++s;
            if (s == g_seenCount && g_seenCount < 300) {
                Seen& seen = g_seen[g_seenCount++];
                seen = {a, i.objId, g_frame, g_frame, {}};
                std::memcpy(seen.model, i.model, sizeof(seen.model) - 1);
                if (!first && !dump) {
                    Describe(a, text, sizeof(text));
                    Log("census: + %s", text);
                }
            }
            if (s < g_seenCount) g_seen[s].last = g_frame;
            if (dump) {
                Describe(a, text, sizeof(text));
                Log("census:   %s", text);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("census: the actor list changed while read; next time");
        return;
    }
    for (int s = 0; s < g_seenCount;) {
        if (g_seen[s].last == g_frame) {
            ++s;
            continue;
        }
        Log("census: - %s#%llX obj 0x%X (was there %.1f s)", g_seen[s].model,
            static_cast<unsigned long long>(g_seen[s].actor & 0xFFFFFF), g_seen[s].objId,
            (g_frame - g_seen[s].first) / 60.0);
        g_seen[s] = g_seen[--g_seenCount];
    }
    if (dump) Log("census: %d actors", count);
}

// KH2COOP_FX_LOG: effect creations.
constexpr std::uintptr_t kMakeEffect = 0x2BD510;  // (instance + 0x10, entry, u32, u32, u32, float) -> effect
constexpr std::uint8_t kMakeEffectBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10};
using PFN_MakeEffect = std::uintptr_t(__fastcall*)(std::uintptr_t, std::int32_t, std::uint32_t, std::uint32_t,
                                                   std::uint32_t, float);
PFN_MakeEffect g_realMakeEffect = nullptr;
bool g_fxLog = false;
std::uint32_t g_fxRoom = 0, g_fxLogged = 0, g_fxCount = 0;
std::uint32_t g_fxLogMax = 200;  // lines per room; KH2COOP_FX_LOG_MAX for a bench that needs a late Limit's (TODO 1.205)

// Whose effect instance it is: "own" = actor + 0x80, "motion" = the effects of the motion the actor plays now
// (actor+0x158+0x148, when that isn't its own), "limit" = the running Limit's.
const char* FxOwner(std::uintptr_t inst, std::uintptr_t& actor) {
    actor = 0;
    __try {
        std::uintptr_t limit = ReadAt<std::uintptr_t>(ExeBase() + game::kRunningLimit);
        if ((limit && inst == limit + 0x18) || (inst && inst == MotionMirrorLimitFx())) return "limit";
        std::uintptr_t a = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
        for (int n = 0; a && n < 512; ++n, a = DecodeHandle(ReadAt<std::uint32_t>(a + game::kNextActor))) {
            if (inst == a + 0x80) {
                actor = a;
                return "own";
            }
            if (inst == ReadAt<std::uintptr_t>(a + 0x158 + 0x148)) {
                actor = a;
                return "motion";
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return "other";
}

// KH2COOP_FX_COUNT (research, TODO 1.128 step 0): every effect made, counted by its cause (owner kind and model,
// entry, the two exe functions that made it: the same in both games), one 'fx count:' line per kind every 5 s. Unlike
// the effect log it has no per-room cap and catches effects too short for the bench's sampler (hit sparks).
// Round 2 (EFFECT_SYNC_PLAN section 7): also the file the instance's PAX lies in (the copy in a form: which effect
// file its own instance reads), and our own form body counts as "our Sora".
bool g_fxCountOn = false;
struct FxCount {
    const char* kind;
    char model[24];
    char file[40];
    std::int32_t entry;
    std::uint32_t from, from2, n;
};
std::array<FxCount, 256> g_fxCounts{};
std::uint32_t g_fxKinds = 0, g_fxOverflow = 0, g_fxCountFrame = 0;

void CountEffect(std::uintptr_t mgr, std::int32_t entry, std::uint32_t from, std::uint32_t from2) {
    std::uintptr_t actor = 0;
    const char* kind = FxOwner(mgr - 0x10, actor);
    char model[24] = "-";
    if (actor == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) {
        std::snprintf(model, sizeof(model), "our Sora");
    } else if (actor && actor == PuppetCloneActor()) {
        std::snprintf(model, sizeof(model), "the copy");
    } else if (actor) {
        ActorInfo i;
        Info(actor, i);
        std::snprintf(model, sizeof(model), "%s", std::strncmp(i.model, "P_EX100", 7) ? i.model : "our Sora");
    }
    std::uintptr_t pax = 0;
    char file[40] = "-";
    if (ReadAny(mgr - 0x10, &pax)) std::snprintf(file, sizeof(file), "%.39s", FormLookFileHolding(pax));
    for (std::uint32_t k = 0; k < g_fxKinds; ++k) {
        FxCount& f = g_fxCounts[k];
        if (f.kind == kind && f.entry == entry && f.from == from && f.from2 == from2 && !std::strcmp(f.model, model) &&
            !std::strcmp(f.file, file)) {
            ++f.n;
            return;
        }
    }
    if (g_fxKinds == g_fxCounts.size()) {
        ++g_fxOverflow;
        return;
    }
    FxCount& f = g_fxCounts[g_fxKinds++];
    f = {kind, {}, {}, entry, from, from2, 1};
    std::memcpy(f.model, model, sizeof(model));
    std::memcpy(f.file, file, sizeof(file));
}

void FxCountFrame() {
    if (++g_fxCountFrame < 300 || (!g_fxKinds && !g_fxOverflow)) return;
    g_fxCountFrame = 0;
    for (std::uint32_t k = 0; k < g_fxKinds; ++k) {
        const FxCount& f = g_fxCounts[k];
        Log("fx count: %u x %s %s entry %d from exe+0x%X <- 0x%X file %s", f.n, f.kind, f.model, f.entry, f.from,
            f.from2, f.file);
    }
    Log("fx count: %u kinds in the last 5 s (%u more not counted: table full)", g_fxKinds, g_fxOverflow);
    g_fxKinds = g_fxOverflow = 0;
}

std::uintptr_t __fastcall HookMakeEffect(std::uintptr_t mgr, std::int32_t entry, std::uint32_t a, std::uint32_t b,
                                         std::uint32_t c, float d) {
    std::uintptr_t fx = g_realMakeEffect(mgr, entry, a, b, c, d);
    live::OnMade(fx);  // first: a new effect at this address (F1155)
    ++g_fxCount;
    std::uint32_t maker = 0;  // who called the effect start: a motion trigger's callback or a script (TODO 1.372)
    if (WorldMirrorWantsMaker()) {
        void* up[3] = {};  // [1] is our own hook on the effect start (motion_mirror.cpp, TODO 1.499) where it's in: past it
        const USHORT n = RtlCaptureStackBackTrace(1, 3, up, nullptr);
        for (USHORT i = 1; i < n && !maker; ++i)
            if (const auto from = reinterpret_cast<std::uintptr_t>(up[i]); InExe(from))
                maker = static_cast<std::uint32_t>(from - ExeBase());
    }
    WorldMirrorEffectMade(mgr - 0x10, entry, fx, g_depth > 0, maker);  // an enemy's own, for the twin end (TODO 1.295)
    if (g_fxCountOn) {
        void* up[2] = {};
        RtlCaptureStackBackTrace(1, 2, up, nullptr);
        auto rel = [](void* p) {
            auto f = reinterpret_cast<std::uintptr_t>(p);
            return InExe(f) ? static_cast<std::uint32_t>(f - ExeBase()) : 0u;
        };
        CountEffect(mgr, entry, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase()),
                    rel(up[1]));
    }
    if (!g_fxLog) return fx;
    if (g_fxRoom != g_roomGen) {
        g_fxRoom = g_roomGen;
        g_fxLogged = 0;
    }
    if (g_fxLogged >= g_fxLogMax) return fx;
    ++g_fxLogged;
    std::uintptr_t exe = ExeBase();
    void* frames[8] = {};
    USHORT n = RtlCaptureStackBackTrace(1, 8, frames, nullptr);
    std::uint32_t stack[7] = {};
    stack[0] = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - exe);
    for (int i = 1; i < 7 && i < n; ++i) {
        auto f = reinterpret_cast<std::uintptr_t>(frames[i]);
        stack[i] = InExe(f) ? static_cast<std::uint32_t>(f - exe) : 0;
    }
    std::uintptr_t inst = mgr - 0x10, actor = 0, pax = 0;
    const char* owner = FxOwner(inst, actor);
    __try {
        pax = ReadAt<std::uintptr_t>(inst);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    char who[48], script[48];
    Name(actor, who, sizeof(who));
    Name(ScriptActor(), script, sizeof(script));
    int trap = g_depth > 0 && g_depth <= 8 ? g_curTrap[g_depth - 1] : -1;
    std::uintptr_t player = ReadAt<std::uintptr_t>(exe + game::kListHead);
    Log("fx: #%u entry %d (%u, %u, %u) -> %llX, instance %s %s%s (%s0x%llX), PAX %s0x%llX; call %s by %s; "
        "stack exe+0x%X <- 0x%X <- 0x%X <- 0x%X <- 0x%X <- 0x%X <- 0x%X",
        g_fxCount, entry, a, b, c, static_cast<unsigned long long>(fx & 0xFFFFFF), owner, who,
        actor && actor == player ? " (our Sora)" : "", InExe(inst) ? "exe+" : "",
        static_cast<unsigned long long>(InExe(inst) ? inst - exe : inst), InExe(pax) ? "exe+" : "",
        static_cast<unsigned long long>(InExe(pax) ? pax - exe : pax), trap >= 0 ? kNames[trap].name : "-", script,
        stack[0], stack[1], stack[2], stack[3], stack[4], stack[5], stack[6]);
    return fx;
}

// Same switch: script threads made for a P_ actor (exe+0x3E1970(parent, 0, pc, args, n) -> thread, +0x60 = its
// actor), with the code that made them: which code starts a spell's script on which Sora. In the friend's game also
// those of a boss the host runs (TODO 1.113: what starts the friend's own Data Final Xemnas grab of the host's copy,
// F369), their own 400 a room.
constexpr std::uintptr_t kMakeThread = 0x3E1970;
constexpr std::uint8_t kMakeThreadBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10};
using PFN_MakeThread = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t, std::uint32_t, std::uintptr_t,
                                                   std::uint32_t);
PFN_MakeThread g_realMakeThread = nullptr;
std::uint32_t g_threadRoom = 0, g_threadLogged = 0, g_bossThreadLogged = 0;

std::uintptr_t __fastcall HookMakeThread(std::uintptr_t parent, std::uint32_t a, std::uint32_t pc, std::uintptr_t args,
                                         std::uint32_t n) {
    std::uintptr_t thread = g_realMakeThread(parent, a, pc, args, n);
    if (g_threadRoom != g_roomGen) {
        g_threadRoom = g_roomGen;
        g_threadLogged = g_bossThreadLogged = 0;
    }
    if (!thread) return thread;
    std::uintptr_t actor = 0;
    __try {
        actor = ReadAt<std::uintptr_t>(thread + 0x60);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    ActorInfo i;
    Info(actor, i);
    if (!actor) return thread;
    if (i.model[0] == 'P') {
        if (g_threadLogged >= 100) return thread;
        ++g_threadLogged;
    } else {
        if (i.model[0] != 'B' || AvatarLinkIsHost() || g_bossThreadLogged >= 400 || !WorldSyncSkipsBrain(actor))
            return thread;
        ++g_bossThreadLogged;
    }
    std::uintptr_t exe = ExeBase();
    void* frames[8] = {};
    USHORT got = RtlCaptureStackBackTrace(1, 8, frames, nullptr);
    std::uint32_t stack[7] = {};
    stack[0] = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - exe);
    for (int k = 1; k < 7 && k < got; ++k) {
        auto f = reinterpret_cast<std::uintptr_t>(frames[k]);
        stack[k] = InExe(f) ? static_cast<std::uint32_t>(f - exe) : 0;
    }
    char who[48], script[48];
    Name(actor, who, sizeof(who));
    Name(ScriptActor(), script, sizeof(script));
    int trap = g_depth > 0 && g_depth <= 8 ? g_curTrap[g_depth - 1] : -1;
    std::uintptr_t prog = 0;
    __try {
        prog = ReadAt<std::uintptr_t>(parent);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    Log("fx: thread for %s%s at pc %u (%u args), program %s0x%llX; call %s by %s; stack exe+0x%X <- 0x%X <- 0x%X <- "
        "0x%X <- 0x%X <- 0x%X <- 0x%X",
        who, actor == ReadAt<std::uintptr_t>(exe + game::kListHead) ? " (our Sora)" : "", pc, n, InExe(prog) ? "exe+" : "",
        static_cast<unsigned long long>(InExe(prog) ? prog - exe : prog), trap >= 0 ? kNames[trap].name : "-", script,
        stack[0], stack[1], stack[2], stack[3], stack[4], stack[5], stack[6]);
    return thread;
}

// KH2COOP_HEAL_TRACE: the companions' heal choice (TODO 1.52 / 1.58, VERIFIED_OFFSETS lead 'Companion heal choice').
// The brain exe+0x1B15F0 (type handler +0x20) runs the think callback at actor+0xE00, exe+0x1B53B0: it sets
// actor+0xF78 = who needs help (the player, itself or the other companion at a quarter HP or less) and picks an
// action (+0xEE8, a record whose handler is at +8) with a target (handle at +0xBF8). After each think, a line when
// one of those changes; each item a companion uses (exe+0x1B7D90(companion, item, target, u32)); every 10 s a count.
constexpr std::uint8_t kThinkBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x8B, 0x81, 0xB8, 0x09, 0x00, 0x00};
constexpr std::uintptr_t kUseItem = 0x1B7D90;
constexpr std::uint8_t kUseItemBytes[] = {0x4D, 0x85, 0xC0, 0x0F, 0x84, 0x89, 0x00, 0x00, 0x00};
using PFN_Think = void(__fastcall*)(std::uintptr_t);
using PFN_UseItem = void(__fastcall*)(std::uintptr_t, std::uint32_t, std::uintptr_t, std::uint32_t);
PFN_Think g_realThink = nullptr;
PFN_UseItem g_realUseItem = nullptr;
bool g_healTrace = false;
struct Mind {
    std::uintptr_t actor, needs, action, target;
    std::uint32_t thinks, mirrored, skipped, picks, help[4];  // help: our Sora, the Sora copy, itself, other
};
Mind g_minds[4];
std::uint32_t g_mindLines = 0, g_mindRoom = 0, g_mindEpoch = 0;  // lines logged in this room (world, room | 0x10000) and load
std::uint64_t g_mindTick = 0;

const char* WhoFor(std::uintptr_t x, std::uintptr_t self, char* buf, unsigned size) {
    if (!x) return "nobody";
    if (x == self) return "itself";
    if (x == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) return "our Sora";
    if (x == PuppetCloneActor()) return "the Sora copy";
    Name(x, buf, size);
    return buf;
}

void Hp(std::uintptr_t a, int& hp, int& max) {
    hp = max = -1;
    __try {
        std::uintptr_t stats = a && Readable(a + game::kActorStats, 8) ? ReadAt<std::uintptr_t>(a + game::kActorStats) : 0;
        if (stats && Readable(stats, 8)) {
            hp = ReadAt<std::int32_t>(stats);
            max = ReadAt<std::int32_t>(stats + 4);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// After a companion's think (companion_sync.cpp owns the hook; skipped = it didn't run: a mirrored companion).
void ThinkTrace(std::uintptr_t self, bool skipped) {
    __try {
        // A reload of the same room remakes the companions, often at their old addresses (F1154); from the think hook,
        // so the map id stays beside the load epoch (which moves only at the next frame's start).
        const std::uint32_t room = ReadAt<std::uint16_t>(ExeBase() + game::kNow) | 0x10000, epoch = live::RoomEpoch();
        if (g_mindRoom != room || g_mindEpoch != epoch) {
            g_mindRoom = room;
            g_mindEpoch = epoch;
            g_mindLines = 0;
            std::memset(g_minds, 0, sizeof(g_minds));
        }
        Mind* m = nullptr;
        for (auto& x : g_minds)
            if (x.actor == self || (!m && !x.actor)) m = &x;
        if (!m || (m->actor && m->actor != self)) return;
        m->actor = self;
        bool mirrored = WorldSyncSkipAi(self);
        if (skipped) {
            ++m->skipped;
            return;
        }
        ++m->thinks;
        if (mirrored) ++m->mirrored;
        std::uintptr_t needs = ReadAt<std::uintptr_t>(self + game::kCompanionNeedsHelp), action = ReadAt<std::uintptr_t>(self + game::kCompanionAction);
        std::uintptr_t target = DecodeHandle(ReadAt<std::uint32_t>(self + game::kActorTarget));
        std::uintptr_t player = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
        if (needs) ++m->help[needs == player ? 0 : needs == PuppetCloneActor() ? 1 : needs == self ? 2 : 3];
        if (action && action != m->action) ++m->picks;
        bool changed = needs != m->needs || action != m->action || target != m->target;
        m->needs = needs;
        m->action = action;
        m->target = target;
        if (!changed || g_mindLines >= 400) return;
        ++g_mindLines;
        char me[48], b1[48], b2[48];
        Name(self, me, sizeof(me));
        int hp, max;
        Hp(needs, hp, max);
        std::uintptr_t handler = action ? ReadAt<std::uintptr_t>(action + 8) : 0;
        Log("heal trace: %s%s: needs help %s (HP %d/%d), action %s0x%llX (flags 0x%X), target %s, motion %d", me,
            mirrored ? " (mirrored: its brain still ran)" : "", WhoFor(needs, self, b1, sizeof(b1)), hp, max,
            InExe(handler) ? "exe+" : "", static_cast<unsigned long long>(InExe(handler) ? handler - ExeBase() : handler),
            action ? ReadAt<std::uint8_t>(action) : 0, WhoFor(target, self, b2, sizeof(b2)), ReadAt<std::int32_t>(self + game::kActorMotion));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void __fastcall HookThink(std::uintptr_t self) {
    g_realThink(self);
    ThinkTrace(self, false);
}

void __fastcall HookUseItem(std::uintptr_t self, std::uint32_t item, std::uintptr_t target, std::uint32_t flag) {
    __try {
        char me[48], b[48];
        Name(self, me, sizeof(me));
        int hp, max;
        Hp(target, hp, max);
        Log("heal trace: %s uses item %u on %s (HP %d/%d)", me, item, WhoFor(target, self, b, sizeof(b)), hp, max);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_realUseItem(self, item, target, flag);
}

void HealTraceFrame() {
    // Entries from an older load (cleared only at the next think): their companions may be freed or remade (F1154).
    if (g_mindEpoch != live::RoomEpoch()) return;
    std::uint64_t now = GetTickCount64();
    if (now - g_mindTick < 10000) return;
    g_mindTick = now;
    for (auto& m : g_minds) {
        if (!m.actor || !(m.thinks || m.skipped)) continue;
        __try {
            char me[48];
            Name(m.actor, me, sizeof(me));
            int hp, max;
            Hp(m.actor, hp, max);
            // Checked, not only guarded: a fault here, even caught, can kill the game in the .NET runtime's handler
            // (F335); a freed actor's sheet pointer read -1 (2-PC test 2026-10-25, this log on).
            std::uintptr_t stats = Readable(m.actor + game::kActorStats, 8) ? ReadAt<std::uintptr_t>(m.actor + game::kActorStats) : 0;
            if (stats && !Readable(stats + 0x180, 8)) stats = 0;
            Log("heal trace: %s in 10 s: %u thinks (%u mirrored, %u skipped), needs help: our Sora %u, the Sora copy %u, itself %u, "
                "other %u; %u action picks; HP %d/%d, stat +0x180/+0x184 (MP?) %d/%d",
                me, m.thinks, m.mirrored, m.skipped, m.help[0], m.help[1], m.help[2], m.help[3], m.picks, hp, max,
                stats ? ReadAt<std::int32_t>(stats + 0x180) : -1, stats ? ReadAt<std::int32_t>(stats + 0x184) : -1);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        m.thinks = m.mirrored = m.skipped = m.picks = 0;
        std::memset(m.help, 0, sizeof(m.help));
    }
}

}  // namespace

std::uintptr_t WorldCensusScriptActor() { return ScriptActor(); }
std::uintptr_t WorldCensusScriptThread() {
    std::uintptr_t thread = 0;
    return ReadAny(ExeBase() + game::kScriptThread, &thread) ? thread : 0;
}

// The VM (exe+0x41B400) re-reads the pc (thread +8) before each fetch at program +0x10 + pc * 2, and halfword 0x0049
// exits (returns 2); exe+0x3E1C80 takes that as the run's end, with the same single owner +0x5B8 decrement as a ret
// (L337, L340). So the exit word goes into the thread's own value stack (+0x30 block, (program +0x18) * 2 + 0x100
// bytes) 16 past its top (+0x18; the VM pushes a call's 8-byte result there first) and the pc points at it. Gated to
// a one-shot thread of `owner` (+0x38 bit 0, not ended, never its root) built on this game thread's own C stack, as
// exe+0x3E1840's is (F582): exe+0x3E1970 / exe+0x3E1E30 set bit 0 too on lasting heap threads, never ended here.
bool WorldCensusEndScriptThread(std::uintptr_t owner, const char** why) {
    std::uintptr_t thread = 0, who = 0, root = 0, program = 0, sp = 0, base = 0;
    std::uint32_t flags = 0;
    std::int32_t words = 0;
    *why = "no running thread";
    if (!ReadAny(ExeBase() + game::kScriptThread, &thread) || !thread) return false;
    *why = "another actor's thread";
    if (!ReadAny(thread + 0x60, &who) || who != owner) return false;
    *why = "its root thread";
    if (!ReadAny(owner + 0x5B0, &root) || thread == root) return false;
    *why = "not a one-shot thread";
    if (!ReadAny(thread + 0x38, &flags) || (flags & 3) != 1) return false;
    ULONG_PTR low = 0, high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    *why = "not on this thread's stack (a lasting thread)";
    if (thread < low || thread + 0x68 > high) return false;
    *why = "its program or stack unreadable";
    if (!ReadAny(thread, &program) || !ReadAny(thread + 0x18, &sp) || !ReadAny(thread + 0x30, &base) || !program ||
        !ReadAny(program + 0x18, &words) || words <= 0 || words > 0xFFFF)
        return false;
    std::uintptr_t slot = sp + 16;
    std::int64_t d = static_cast<std::int64_t>(slot) - static_cast<std::int64_t>(program + 0x10);
    if (d & 1) ++slot, ++d;
    *why = "the exit word out of its stack's bounds";
    if (sp < base || slot + 2 > base + static_cast<std::uintptr_t>(words) * 2 + 0x100 || !KnownArea(slot, 2) ||
        d / 2 < INT32_MIN || d / 2 > INT32_MAX)
        return false;
    *reinterpret_cast<volatile std::uint16_t*>(slot) = 0x0049;
    *reinterpret_cast<volatile std::int32_t*>(thread + 8) = static_cast<std::int32_t>(d / 2);
    *why = "";
    return true;
}

void WorldCensusLogCrashCall() {
    if (g_depth <= 0 || GetCurrentThreadId() != g_trapThread) return;
    int depth = g_depth < 8 ? g_depth : 8;
    for (int d = depth - 1; d >= 0; --d) {
        int k = g_curTrap[d];
        if (k < 0 || k >= static_cast<int>(sizeof(kNames) / sizeof(kNames[0]))) continue;
        const TrapName& name = kNames[k];
        int argc = static_cast<int>(name.flags & 0xFFFF);
        if (argc > 8) argc = 8;
        char text[400];
        int n = 0;
        __try {
            for (int i = 0; i < argc && n < static_cast<int>(sizeof(text)) - 64; ++i) {
                if (i) n += std::snprintf(text + n, sizeof(text) - n, ", ");
                n += FormatArg(g_curArgs[d][i], text + n, static_cast<int>(sizeof(text)) - n);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            std::snprintf(text + n, sizeof(text) - n, "(arguments not readable)");
        }
        char owner[48] = "?";
        if (d == depth - 1) Name(ScriptActor(), owner, sizeof(owner));
        Log("  in script call %d/%d %s(%s)%s%s, pc %d", name.table, name.index, name.name, text,
            d == depth - 1 ? " by " : " (an outer call)", d == depth - 1 ? owner : "",
            d == depth - 1 ? ScriptPc() : -1);
    }
}

void WorldCensusThinkTrace(std::uintptr_t self, bool skipped) {
    if (g_healTrace) ThinkTrace(self, skipped);
}

bool WorldCensusMadeInCallback(std::uintptr_t a) {
    std::uintptr_t row = 0;
    std::uint32_t objId = 0;
    if (!a || !ReadAny(a + game::kObjRow, &row) || !InExe(row) || !ReadAny(row, &objId)) return false;
    for (const Owner& o : g_owners)
        if (o.actor == a && (o.objId & 0xFFFF) == (objId & 0xFFFF)) return o.callback;
    return false;
}

std::uintptr_t WorldCensusMadeBy(std::uintptr_t a) {
    if (!a) return 0;
    __try {
        std::uintptr_t row = ReadAt<std::uintptr_t>(a + game::kObjRow);
        if (!InExe(row)) return 0;
        std::uint32_t objId = ReadAt<std::uint32_t>(row);
        for (const Owner& o : g_owners)
            if (o.actor == a && (o.objId & 0xFFFF) == (objId & 0xFFFF)) {
                if (live::Same(o.maker)) return o.owner;
                static std::uint32_t refused = 0;
                if (refused++ < 10)
                    Log("world census: object %#x's maker isn't the one that made it (freed, remade or another room): "
                        "no maker's player (%u so far)", objId, refused);
                return 0;
            }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}

void* WorldCensusTrapReal(int table, int index) {
    for (int k = 0; k < kTrapCount; ++k)
        if (kNames[k].table == table && kNames[k].index == index) {
            if (g_trap[k].real) return reinterpret_cast<void*>(g_trap[k].real);
            std::uintptr_t t = ReadAt<std::uintptr_t>(ExeBase() + kTrapTables + 8 * table);
            return InExe(t) ? reinterpret_cast<void*>(ReadAt<std::uintptr_t>(t + 16 * index)) : nullptr;
        }
    return nullptr;
}

// The call table's entry as the script interpreter reads it (our thunk once installed): a test command's way in.
void* WorldCensusTrapEntry(int table, int index) {
    std::uintptr_t t = ReadAt<std::uintptr_t>(ExeBase() + kTrapTables + 8 * table);
    return InExe(t) ? reinterpret_cast<void*>(ReadAt<std::uintptr_t>(t + 16 * index)) : nullptr;
}

bool WorldCensusCallHooked(int table, int index, std::uint64_t* args) {
    for (int k = 0; k < kTrapCount; ++k) {
        if (kNames[k].table != table || kNames[k].index != index) continue;
        std::uintptr_t t = 0, fn = 0;  // a call we patched (real kept), whose entry isn't the game's own any more
        if (!CoopActive() || !g_trap[k].real || !ReadAny(ExeBase() + kTrapTables + 8 * table, &t) || !InExe(t) ||
            !ReadAny(t + 16 * index, &fn) || !fn || InExe(fn))
            return false;
        const int depth = g_depth;  // a fault in the game's call skips the thunk's own --g_depth (code review)
        __try {
            reinterpret_cast<PFN_Trap>(fn)(args);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_depth = depth;
            return false;
        }
        return true;
    }
    return false;
}

// Test command (tools/debug_cmd.py endedloop, TODO 5.2d): the guard on two records made here (one with no part, one
// 'playing'), then the real case through the hooked 0/44 and 0/85 themselves: a Potion's sparkle made on our Sora,
// its loop ended while it plays (the game's call runs), stopped, then both calls on its handle (skipped).
void WorldCensusDebugEndedLoop() {
    alignas(16) static std::uint8_t ended[0x100], playing[0x100];
    std::memset(ended, 0, sizeof(ended));
    std::memset(playing, 0, sizeof(playing));
    const auto e = reinterpret_cast<std::uintptr_t>(ended), p = reinterpret_cast<std::uintptr_t>(playing);
    *reinterpret_cast<std::uintptr_t*>(p + kFxPart) = p + 0x80;  // never touched: its calls aren't run here
    const bool endedOk = SkipEndedLoop(44, e) && SkipEndedLoop(85, e) &&
                         *reinterpret_cast<std::uint32_t*>(e + kFxFlags) == 0x10001;  // 0/85: the hard stop's bits
    const bool playingOk = !SkipEndedLoop(44, p) && !SkipEndedLoop(85, p);
    const bool noneOk = SkipEndedLoop(44, 0) && SkipEndedLoop(85, 0);
    std::uintptr_t table = 0;
    const bool tableOk = CoopActive() && ReadAny(ExeBase() + kTrapTables, &table) && InExe(table);
    auto hooked = [&](int index) -> PFN_Trap {  // our thunk in the game's table, not the game's call
        std::uintptr_t fn = 0;
        return tableOk && ReadAny(table + 16 * index, &fn) && fn && !InExe(fn) ? reinterpret_cast<PFN_Trap>(fn) : nullptr;
    };
    const PFN_Trap loopEnd = hooked(44), loopEndKill = hooked(85);
    const char* real = "not tried (co-op off, or the hooks aren't in the table)";
    bool realOk = false;
    if (loopEnd && loopEndKill) {
        const std::uintptr_t fx = PuppetDebugSparkle();
        const std::uint32_t h = HandleOf(fx);
        std::uintptr_t part = 0;
        if (!h || !ReadAny(fx + kFxPart, &part) || !part) {
            real = "not tried (no sparkle made: the effects aren't in the field, or the holder is empty)";
        } else {
            const std::uint64_t arg = static_cast<std::uint64_t>(kTagAddr) << 32 | h;
            std::uint64_t args[16] = {arg};
            const std::uint32_t n0 = g_endedLoops;
            loopEnd(args);  // still playing: the game's own loop end
            const bool ran = g_endedLoops == n0;
            reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kStopEffect)(fx);
            const bool gone = ReadAny(fx + kFxPart, &part) && !part;
            const std::uint32_t n1 = g_endedLoops;
            args[0] = arg;
            loopEnd(args);
            args[0] = arg;
            loopEndKill(args);
            const bool skipped = g_endedLoops == n1 + 2;
            realOk = ran && gone && skipped;
            real = realOk ? "playing: run; stopped: 0/44 and 0/85 skipped"
                   : !ran  ? "WRONG: skipped while it played"
                   : !gone ? "WRONG: its part stayed after the stop"
                           : "WRONG: 0/44 or 0/85 not skipped after the stop";
        }
    }
    Log("ended loop test: no part %s, playing %s, no record %s, a real sparkle through the hooks: %s: %s",
        endedOk ? "skipped (0/85: the stop)" : "WRONG", playingOk ? "run" : "WRONG", noneOk ? "skipped" : "WRONG", real,
        endedOk && playingOk && noneOk && realOk ? "PASS" : "FAIL");
}

const char* WorldCensusTrapName(int table, int index) {
    for (const TrapName& n : kNames)
        if (n.table == table && n.index == index) return n.name;
    return "?";
}

void WorldCensusInit() {
    g_census = EnvInt("KH2COOP_CENSUS", 0) == 1;
    g_trapLog = EnvInt("KH2COOP_TRAP_LOG", 0) == 1;
    g_starLog = EnvInt("KH2COOP_STAR_LOG", 0) == 1;
    g_unsentLog = EnvInt("KH2COOP_UNSENT_LOG", 1) == 1;
    g_fxLog = EnvInt("KH2COOP_FX_LOG", 0) == 1;
    g_fxLogMax = static_cast<std::uint32_t>(EnvInt("KH2COOP_FX_LOG_MAX", 200));
    g_fxCountOn = EnvInt("KH2COOP_FX_COUNT", 0) == 1;
    g_healTrace = EnvInt("KH2COOP_HEAL_TRACE", 0) == 1;
    g_cbCensus = EnvInt("KH2COOP_CALLBACK_CENSUS", 0) == 1;
    if (g_cbCensus) Log("callback census (research, TODO 1.322): a host-run enemy's own script calls here are counted");
    if (g_healTrace) {
        Log("heal trace (research, TODO 1.52 / 1.58): the companions' heal choice is logged");
        if (EnvInt("KH2COOP_COMPANION_SYNC", 1) != 1)  // else companion_sync.cpp hooks the think and calls ThinkTrace
            HookFunction(game::kThink, kThinkBytes, sizeof(kThinkBytes), reinterpret_cast<void*>(HookThink),
                         reinterpret_cast<void**>(&g_realThink), "companion think (heal trace)");
        HookFunction(kUseItem, kUseItemBytes, sizeof(kUseItemBytes), reinterpret_cast<void*>(HookUseItem),
                     reinterpret_cast<void**>(&g_realUseItem), "companion item use (heal trace)");
    }
    // The world mirror (one brain) gets the host's script calls from the thunks, so they always go in.
    Log("world census (research, TODO 1.55): census %s, script call log %s, effect log %s, log of calls not sent %s "
        "(host only); script call thunks for the world mirror", g_census ? "on" : "off", g_trapLog ? "on" : "off",
        g_fxLog ? "on" : "off", g_unsentLog ? "on" : "off");
    if (g_fxCountOn) Log("effect count (research, TODO 1.128): every effect made, by cause, every 5 s");
    live::MakerHooked(HookFunction(kMakeEffect, kMakeEffectBytes, sizeof(kMakeEffectBytes),
                                   reinterpret_cast<void*>(HookMakeEffect), reinterpret_cast<void**>(&g_realMakeEffect),
                                   "effect maker (effect log, liveness)"));
    if (g_fxLog)
        HookFunction(kMakeThread, kMakeThreadBytes, sizeof(kMakeThreadBytes), reinterpret_cast<void*>(HookMakeThread),
                     reinterpret_cast<void**>(&g_realMakeThread), "script thread maker (effect log)");
    InstallTrapLog();
    HookFunction(game::kFactory, kFactoryBytes, sizeof(kFactoryBytes), reinterpret_cast<void*>(HookFactory),
                 reinterpret_cast<void**>(&g_realFactory), "actor factory (census, objects' makers)");
}

// Host: a script thread's record is made (again): an older note of it is of an ended thread. Every kind of thread takes its
// record from the same store, plain ones too (0/9: Data Roxas's stolen Keyblades' swings), which nothing notes.
void WorldCensusThreadMade(std::uintptr_t thread) {
    if (g_attackThread == thread) g_attacksByThread = 0;
    for (CallbackThread& t : g_cbThreads)
        if (t.thread == thread) t = {};
}

// Host: whether the friend's game runs this too, for an enemy it has no brain for: the script events both games play (effect
// 0x10 and motion 0x11 callbacks, land 0xE, attack 0xF, reflect 0x13) and the magic threads started in one. Its hits come by
// claims then. In doubt, yes (TODO 1.448).
bool WorldCensusFriendRunsThis() {
    if (g_eventDepth > 0 && g_eventThread == GetCurrentThreadId())
        for (int d = 0; d < g_eventDepth && d < 8; ++d)
            if (const int e = g_events[d]; e == 0x10 || e == 0x11 || e == 0xE || e == 0xF || e == 0x13) return true;
    std::uintptr_t thread = 0, owner = 0;
    if (!ReadAny(ExeBase() + game::kScriptThread, &thread) || !thread || !ReadAny(thread + game::kThreadOwner, &owner)) return true;
    for (const CallbackThread& t : g_cbThreads)
        if (t.thread == thread && t.owner == owner) return true;
    return false;
}

void WorldCensusScriptEventBegin(int event) {
    if (g_eventDepth == 0) g_eventThread = GetCurrentThreadId();
    if (g_eventDepth < 8) g_events[g_eventDepth] = event;
    ++g_eventDepth;
}

void WorldCensusScriptEventEnd() {
    if (g_eventDepth > 0) --g_eventDepth;
}

void WorldCensusFrame() {
    g_attacksByThread = 0;
    if (g_healTrace) HealTraceFrame();
    if (g_fxCountOn) FxCountFrame();
    if (g_cbCensus) {  // TODO 1.322 research: every 30 s and at each room change
        static std::uint64_t frames = 0;
        std::uint8_t now[2] = {};
        ReadAny(ExeBase() + game::kNow, &now[0]);
        ReadAny(ExeBase() + game::kNow + 1, &now[1]);
        std::uint32_t room = now[0] << 8 | now[1];
        ++frames;
        if (room != g_cbRoomGen || frames >= g_cbReportFrame + 1800) {
            CensusReport(room != g_cbRoomGen ? "room change" : "30 s");
            g_cbRoomGen = room;
            g_cbReportFrame = frames;
        }
    }
    if (!g_census && !g_trapLog) return;
    ++g_frame;
    CensusFrame();
    if (g_trapLog) LogCounts();
}

int WorldCensusInspect(std::uintptr_t only, void (*line)(const char* text, void* ctx), void* ctx) {
    std::uintptr_t head = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    std::uintptr_t copy = PuppetDrivenActor() ? PuppetDrivenActor() : PuppetCloneActor();
    bool host = AvatarLinkIsHost();
    char text[560];
    int count = 0;
    __try {
        std::uintptr_t a = head;
        for (int n = 0; a && n < 512; ++n, a = DecodeHandle(ReadAt<std::uint32_t>(a + game::kNextActor))) {
            if (only && a != only) continue;
            Describe(a, text, 440);
            // The pairing key on both sides is the host's number for the enemy (host: ours; friend: the bound one).
            std::uint16_t inst = 0, net = host ? WorldSyncNetIdOf(a, &inst) : WorldSyncBoundTo(a, &inst);
            std::uintptr_t stats = ReadAt<std::uintptr_t>(a + game::kActorStats);
            int len = static_cast<int>(std::strlen(text));
            std::snprintf(text + len, sizeof(text) - len, " || addr 0x%llX max %d net %u/%u who %s",
                          static_cast<unsigned long long>(a), stats && Readable(stats + 4, 4) ? ReadAt<std::int32_t>(stats + 4) : -1,
                          net, net ? inst : 0,
                          a == head ? "sora" : a == copy ? "copy" : "-");
            line(text, ctx);
            ++count;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        line("error: the actor list changed while read; ask again", ctx);
    }
    return count;
}

}  // namespace kh2coop
