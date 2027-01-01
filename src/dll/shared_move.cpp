// A boss's move that both players play at once (TODO 1.20; you, 2026-10-14: Final Xemnas's desperation move shared,
// "both games play it"). With one brain only the host's Xemnas thinks, so only the host's game played the move (bench
// 2026-10-14: capture of Sora and Riku, the laser barrage, 'Reflect', ~88 s from scene 're_b_ex170-60' to the end of
// '-72'; VERIFIED_OFFSETS row 'Final Xemnas's desperation move'). An exception to the one-brain rule, for this move only:
//   Host:   remembers the acts its Xemnas starts (trap_obj_act_start, 1/8: the act is a name, looked up in the actor's
//           act table by exe+0x3CA700). When the move's scene starts, it sends the first act started on him in that
//           frame (the move's own act; the one a frame before is 'mode_battle_boss', his normal fight: bench
//           2026-10-14 12:16) with world sync's number for that Xemnas ("KH2X", once, over the reliable channel).
//   Friend: its Xemnas bound to that one gets its own brain back (world_sync.cpp: no brain skip, no pose or motion
//           from the host) and starts the same act by name (exe+0x3CAE60, what 1/8 calls), so its own script plays
//           the move on our Sora and our Riku. It goes back to the host's brain once its script has let go of our Sora
//           (trap_obj_hook_stop, 1/214, as at the end of '-72') and turned control back on (its own 1/43 a frame later,
//           or the frozen groups' bits 0 / 1 clear; capped by kControlWaitRuns / Frames: TODO 1.369, F1104, F1110), after
//           kMaxFrames, or when the room changes.
// KH2COOP_SHARED_MOVE=0 turns it off.

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "avatar_link.hpp"
#include "common.hpp"
#include "downed.hpp"
#include "game.hpp"
#include "liveness.hpp"
#include "puppet.hpp"
#include "shared_move.hpp"
#include "world_census.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uint32_t kMagic = 0x5832484B;  // "KH2X"
constexpr std::uint16_t kVersion = 1;
constexpr std::uintptr_t kActStart = 0x3CAE60;   // (actor + 0x390, act name): trap_obj_act_start's work
constexpr std::uint64_t kMaxFrames = 60 * 180;   // the move took ~88 s on the bench
// TODO 1.369: after its let-go our Xemnas keeps its own brain until its script's control_on, a frame later (F1104,
// F1110); handed back at once, its 1/43 never ran and our Sora stayed frozen to the fight's end. The cap counts runs of
// its held main thread (no runs while paused) and frames, whichever ends first. shortcut: the cap is unbenched (your
// pick 2026-12-04); a test switch that skips his 1/43 would bench it.
constexpr std::uint32_t kControlWaitRuns = 60;
constexpr std::uint64_t kControlWaitFrames = 300;
using PFN_ActStart = void(__fastcall*)(std::uintptr_t, const char*);

// The moves both players play: the scene that starts it, the boss's model, the act that holds our Sora (F198).
struct Move {
    const char* scene;
    const char* model;
    const char* act;
};
// A boss model matches its Data version too (B_EX170_LAST_LV99 = Data Xemnas's second part).
const Move kMoves[] = {{"re_b_ex170-60", "B_EX170_LAST", "btl_super_hard"}};  // Final Xemnas's desperation move

#pragma pack(push, 1)
struct Packet {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t id;
    std::uint16_t netId, instance;  // the host's Xemnas (world sync's number and room instance)
    char act[32];
};
#pragma pack(pop)

bool g_on = false, g_host = false;
bool g_testMiss = false;  // KH2COOP_TEST_SHARED_MOVE_MISS=1: the friend refuses every start (Start's checks' bench)
std::uint64_t g_frame = 0;

// Host: the last acts started on each boss of a shared move.
struct Act {
    std::uintptr_t actor;
    std::uint64_t frame;
    char name[32];
};
Act g_acts[8];
int g_actNext = 0;
std::uint32_t g_sendId = 0;
std::uint32_t g_actLogs = 0;  // research: act names seen (first kActLogs)
// Host: the move holds our own Sora (its act started, no let-go yet); 0 = not.
std::uint64_t g_hostHoldSince = 0;
std::uint32_t g_hostHoldEpoch = 0;  // the load epoch it began in
std::uintptr_t g_hostHoldBy = 0;     // the boss that began it (compared only)
constexpr std::uint32_t kActLogs = 60;

// Friend.
Packet g_inbox {};
bool g_pending = false;
std::uintptr_t g_own = 0;          // our Xemnas running its own brain, or 0
live::Held g_ownHeld;              // taken at the move's start: freed or remade since, the move is over (SharedMoveFrame)
std::uint64_t g_ownSince = 0;
std::uint32_t g_ownEpoch = 0;  // the load epoch it began in: a reload of the same room ends it too
std::uint64_t g_letGo = 0;          // frame its script let go of our Sora (1/214); 0 = not yet
std::uint32_t g_letGoRuns = 0;      // g_heldRuns then
bool g_controlOn = false;           // its own 1/43 seen after the let-go
char g_ownAct[32] = "";
std::uint32_t g_heldRuns = 0;      // runs of its main thread held this move (SharedMoveHoldsThread)
constexpr std::uintptr_t kActLock = 0x4BC;     // actor + 0x4BC bit 0: its act controller ignores starts (L331)

// A script's actor argument: a handle to an object whose +4 is the actor's handle.
std::uintptr_t ActorArg(std::uint64_t arg) {
    __try {
        std::uintptr_t x = DecodeHandle(static_cast<std::uint32_t>(arg));
        return x ? DecodeHandle(ReadAt<std::uint32_t>(x + 4)) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool IsModel(std::uintptr_t a, const char* model) {
    std::uintptr_t row = 0;  // ReadAny, not a try block (F335)
    if (!a || !ReadAny(a + game::kObjRow, &row) || row <= ExeBase() || row >= ExeBase() + 0x3000000) return false;
    const char* name = reinterpret_cast<const char*>(row + 8);
    std::size_t n = std::strlen(model);
    return std::strncmp(name, model, n) == 0 && (name[n] == 0 || std::strncmp(name + n, "_LV99", 6) == 0);
}

bool InMoves(std::uintptr_t a) {
    for (const Move& m : kMoves)
        if (IsModel(a, m.model)) return true;
    return false;
}

// Host: an act started on a boss of a shared move (1/8 trap_obj_act_start(actor, act name)).
void NoteAct(const std::uint64_t* args) {
    std::uintptr_t actor = ActorArg(args[0]);
    if (!actor || !InMoves(actor)) return;
    Act& a = g_acts[g_actNext++ % 8];
    a.actor = actor;
    a.frame = g_frame;
    a.name[0] = 0;
    __try {
        auto name = reinterpret_cast<const char*>(DecodeHandle(static_cast<std::uint32_t>(args[1])));
        if (name) std::snprintf(a.name, sizeof(a.name), "%s", name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        a.name[0] = 0;
    }
    if (g_actLogs < kActLogs) {
        ++g_actLogs;
        Log("shared move: act '%s' started on %s (exe+0x%llX) by %s", a.name, kMoves[0].model,
            static_cast<unsigned long long>(actor - ExeBase()),
            WorldCensusScriptActor() == actor ? "its own script" : "another script");
    }
    // The move's act: its script captures our Sora next (in this run, F198), which a down would block (TODO 1.320).
    if (std::strcmp(a.name, kMoves[0].act) == 0) {
        g_hostHoldSince = g_frame ? g_frame : 1;
        g_hostHoldEpoch = live::RoomEpoch();
        g_hostHoldBy = actor;
        DownedReviveNow("Final Xemnas's desperation move takes our Sora: up at once");
    }
}

void SendStart(const Move& m) {
    const Act* pick = nullptr;  // the first act started on that boss in this frame (the ring holds them in order)
    for (int k = 0; k < 8; ++k) {
        const Act& a = g_acts[(g_actNext + k) % 8];
        if (a.actor && a.name[0] && a.frame == g_frame && IsModel(a.actor, m.model)) {
            pick = &a;
            break;
        }
    }
    if (!pick) {
        Log("shared move: scene '%s' started, but no act of %s seen in this frame: not sent", m.scene, m.model);
        return;
    }
    // The row's own act, if that same boss began it and hasn't let go since: the scene can start well after it, with a later
    // act of the move ('rc_crowd_laser' 13 frames on, F1093; 1.7 s on while a Limit ran, TODO 1.545), and started there the
    // friend's script skipped the capture of its Sora, then played the whole move once more by itself.
    const char* act = pick->name;
    if (g_hostHoldSince && g_hostHoldBy == pick->actor && g_hostHoldEpoch == live::RoomEpoch() && std::strcmp(act, m.act) != 0) {
        act = m.act;
        Log("shared move: scene '%s' started with act '%s'; its move began with '%s' %llu frames before: that one sent",
            m.scene, pick->name, act, static_cast<unsigned long long>(g_frame - g_hostHoldSince));
    }
    std::uint16_t instance = 0;
    std::uint16_t netId = WorldSyncNetIdOf(pick->actor, &instance);
    if (!netId) {
        Log("shared move: scene '%s': %s isn't tracked by world sync: not sent", m.scene, m.model);
        return;
    }
    Packet p {kMagic, kVersion, AvatarLinkBuild(), ++g_sendId, netId, instance, {}};
    std::snprintf(p.act, sizeof(p.act), "%s", act);
    AvatarLinkSendReliable(&p, sizeof(p));
    Log("shared move: scene '%s' started: the friend's %s (host#%u) plays it too, from act '%s'", m.scene, m.model,
        netId, p.act);
}

// Friend: our Xemnas bound to the host's starts the act with its own brain.
void Start() {
    g_pending = false;
    std::uintptr_t actor = WorldSyncBoundActor(g_inbox.netId, g_inbox.instance);
    if (!actor) {
        Log("shared move: the host's move (host#%u, act '%s') not played: no enemy of ours bound to it",
            g_inbox.netId, g_inbox.act);
        return;
    }
    // The act start's crash checks, as SharedMoveStartAct's (F403, F407; L331): refused, our Xemnas stays on the host's
    // brain, as with no bound enemy. KH2COOP_TEST_SHARED_MOVE_MISS=1 (bench only) refuses every start.
    const char* why = g_testMiss ? "TEST (KH2COOP_TEST_SHARED_MOVE_MISS)" : WorldSyncScriptGone(actor);
    if (!why && !ReadAt<std::uintptr_t>(actor + game::kActorMainScript)) why = "no main AI thread (+0x5B0)";
    if (why) {
        Log("shared move: the host's move (host#%u, act '%s') not played on our Xemnas: %s", g_inbox.netId, g_inbox.act, why);
        return;
    }
    std::uint8_t lock = 0;  // logged only: refusing the start here would change the move (yours to pick)
    if (ReadAny(actor + kActLock, &lock) && (lock & 1))
        Log("shared move: our Xemnas's act controller ignores starts (+0x4BC bit 0) as act '%s' starts", g_inbox.act);
    std::snprintf(g_ownAct, sizeof(g_ownAct), "%s", g_inbox.act);
    DownedReviveNow("Final Xemnas's desperation move takes our Sora: up at once");  // TODO 1.320, before its capture
    g_own = actor;  // from now on its brain runs (WorldSyncSkipsBrain) and world sync leaves it alone
    g_ownHeld = live::TakeActor(actor);
    g_ownSince = g_frame;
    g_ownEpoch = live::RoomEpoch();
    g_letGo = 0;
    g_controlOn = false;
    bool ok = true;
    __try {
        reinterpret_cast<PFN_ActStart>(ExeBase() + kActStart)(actor + game::kActorActScript, g_ownAct);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    Log("shared move: our %s (bound to host#%u) runs its own brain and starts act '%s'%s", "B_EX170_LAST",
        g_inbox.netId, g_ownAct, ok ? "" : ": the act start faulted, back to the host's brain");
    if (!ok) g_own = 0;
}

void End(const char* why) {
    char wait[64] = "";
    if (g_letGo)
        std::snprintf(wait, sizeof(wait), ", %llu frames after its let-go",
                      static_cast<unsigned long long>(g_frame - g_letGo));
    Log("shared move: our Xemnas back on the host's brain after %llu frames (%s%s); its main thread held %u runs",
        static_cast<unsigned long long>(g_frame - g_ownSince), why, wait, g_heldRuns);
    g_own = 0;
    g_heldRuns = 0;
    g_letGo = 0;
    g_controlOn = false;
}

}  // namespace

void SharedMoveInit(bool host) {
    g_host = host;
    g_on = EnvInt("KH2COOP_SHARED_MOVE", 1) == 1;
    g_testMiss = EnvInt("KH2COOP_TEST_SHARED_MOVE_MISS", 0) != 0;
    if (g_on)
        Log("shared move: on (%s)", host ? "Final Xemnas's desperation move is sent to the friend's game"
                                         : "the host's Final Xemnas desperation move plays in our game too");
}

void SharedMoveOnCall(int table, int index, const std::uint64_t* args) {
    if (!g_on || table != 1 || !CoopActive()) return;
    if (g_host) {
        if (index == 8) NoteAct(args);
        if (index == 214 && g_hostHoldSince && InMoves(WorldCensusScriptActor()) &&
            ActorArg(args[0]) == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) {
            Log("shared move: its script let go of our Sora after %llu frames",
                static_cast<unsigned long long>(g_frame - g_hostHoldSince));
            g_hostHoldSince = 0;
        }
        return;
    }
    // Friend: our Xemnas's script lets go of our Sora (1/214 trap_obj_hook_stop): its move is over, but its brain
    // stays ours until its control_on (1/43) a frame later (TODO 1.369).
    if (!g_own || WorldCensusScriptActor() != g_own) return;
    if (index == 214 && !g_letGo && ActorArg(args[0]) == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) {
        g_letGo = g_frame ? g_frame : 1;
        g_letGoRuns = g_heldRuns;
        Log("shared move: its script let go of our Sora; its brain stays ours until its control_on (TODO 1.369)");
    } else if (index == 43 && g_letGo) {
        g_controlOn = true;  // this call runs right after this hook; End waits for the next frame, its other 1/43 too
    }
}

void SharedMoveOnScene(const char* name) {
    if (!g_on || !g_host || !name || !CoopActive()) return;
    for (const Move& m : kMoves)
        if (std::strncmp(name, m.scene, 20) == 0) SendStart(m);
}

void SharedMoveOnPacket(const char* buf, int n) {
    if (!g_on || g_host || n != static_cast<int>(sizeof(Packet))) return;
    Packet p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.version != kVersion || p.build != AvatarLinkBuild()) return;
    p.act[sizeof(p.act) - 1] = 0;
    g_inbox = p;
    g_pending = true;
}

void SharedMoveFrame() {
    if (!g_on) return;
    ++g_frame;
    // TODO 1.320: a down that began before the move's start (a hit in that same frame) is ended too.
    if (SharedMoveHoldsOurSora() && DownedIsDown()) DownedReviveNow("a boss move holds our Sora: up at once");
    if (g_host) {
        if (g_hostHoldSince && (live::RoomEpoch() != g_hostHoldEpoch || g_frame - g_hostHoldSince > kMaxFrames)) {
            Log("shared move: our Sora's hold ended without a let-go (%s)",
                live::RoomEpoch() != g_hostHoldEpoch ? "room changed or reloaded" : "time limit");
            g_hostHoldSince = 0;
        }
        return;
    }
    if (g_pending && !g_own) Start();
    if (!g_own) return;
    std::uint32_t frozen = 3;  // unread: still off
    if (live::RoomEpoch() != g_ownEpoch) End("room changed or reloaded");
    else if (!live::Kept(g_ownHeld, g_own, live::kTestSharedMove)) End("he is gone from our game");
    else if (g_letGo && g_controlOn) End("its script let go of our Sora and turned control back on");
    else if (g_letGo && ReadAny(ExeBase() + game::kFrozenGroups, &frozen) && !(frozen & 3))
        End("its script let go of our Sora; control back on (frozen groups clear)");
    else if (g_letGo && (g_heldRuns - g_letGoRuns >= kControlWaitRuns || g_frame - g_letGo >= kControlWaitFrames)) {
        Log("shared move: its control_on not seen after its let-go (frozen groups %X)", frozen);
        End("its script let go of our Sora; control_on not seen");
    } else if (g_frame - g_ownSince > kMaxFrames) End("time limit");
}

bool SharedMoveOwnBrain(std::uintptr_t actor) { return g_on && !g_host && actor && actor == g_own; }

// The friend's hold ends at its let-go, as the host's does (no lethal hit kept at 1 HP while it waits for control_on).
bool SharedMoveHoldsOurSora() {
    return g_on && CoopActive() && (g_host ? g_hostHoldSince != 0 : g_own != 0 && !g_letGo);
}

bool SharedMoveHoldsThread(std::uintptr_t thread) {
    std::uintptr_t root = 0;
    if (!g_on || g_host || !g_own || !thread || !live::Kept(g_ownHeld, g_own) || !ReadAny(g_own + game::kActorMainScript, &root) ||
        thread != root)
        return false;
    ++g_heldRuns;
    return true;
}

const char* SharedMoveDebugAct(std::uintptr_t actor, const char* name) {
    __try {
        std::uintptr_t row = ReadAt<std::uintptr_t>(actor + game::kObjRow);
        if (row <= ExeBase() || row >= ExeBase() + 0x3000000 ||
            (std::strncmp(reinterpret_cast<const char*>(row + 8), "B_", 2) != 0 &&
             std::strncmp(reinterpret_cast<const char*>(row + 8), "M_", 2) != 0 &&
             std::strncmp(reinterpret_cast<const char*>(row + 8), "N_", 2) != 0))
            return "error: not a boss or enemy (model B_... / M_... / N_..., as Sephiroth's)";
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return "error: the act start faulted";
    }
    return SharedMoveStartAct(actor, name);
}

const char* SharedMoveStartAct(std::uintptr_t actor, const char* name) {
    // The start looks the name up in its labels (exe+0x3CA700), the lookup that crashed at exe+0x3CA743 (F403, F407).
    if (const char* gone = WorldSyncScriptGone(actor)) return gone;
    bool started = false;
    __try {
        // exe+0x3CAD00 reads *(actor + 0x5B0) + 0x38 unchecked (L331).
        if (!ReadAt<std::uintptr_t>(actor + game::kActorMainScript)) return "error: no main AI thread (+0x5B0)";
        std::uint8_t lock = 0;
        if (!ReadAny(actor + kActLock, &lock)) return "error: the act start faulted";
        if (lock & 1) return "busy: its act controller ignores starts (+0x4BC bit 0)";
        reinterpret_cast<PFN_ActStart>(ExeBase() + kActStart)(actor + game::kActorActScript, name);
        started = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (!started) return "error: the act start faulted";
    Log("shared move: act '%s' started on exe+0x%llX", name, static_cast<unsigned long long>(actor - ExeBase()));
    return "started (a name its act table lacks does nothing)";
}

}  // namespace kh2coop
