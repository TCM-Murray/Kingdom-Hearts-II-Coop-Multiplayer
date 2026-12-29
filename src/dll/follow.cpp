// Room following (N2): the friend's game goes wherever the host is.
// The host does nothing new (its avatar packets already carry world/room/door).
// On the friend's PC, when the host has been settled in another room for a
// moment and our own game is in a safe state, we ask the game to load the
// host's room through the same entrance, with its own room-change function:
//   exe+0x152990 RequestTransition(const LocationPacket*, u32 fade, int mode, u8, int)
// (Ghidra + the world-map exit exe+0x154E20, which calls it with programs
// 0xFFFF and (fade | 1, 0, 0, 0); lead: Volpestyle pointer_map_v1 "cold warp").
// Door lock (user decision): on the friend's PC, the game may only load the
// room the host is in. RequestTransition is hooked; any other target (a door,
// a script exit) is refused while the host is connected and in the field.
// Same-room reloads (Continue after a Game Over) and our own follow requests
// pass, except a scene's own move into another version of our room while the host is still in our version:
// that one waits for the host's load of the room (TODO 5.23). With no host, nothing is blocked. Rooms the host went through since we were last in its room
// pass too (host trail, g_trail). A refused move is kept for 3 s and replayed if the host goes
// to that room in the meantime (our cutscene can end a moment before the host's, see g_refused).
// After the host skips a cutscene, our skip chain's own moves pass for a while (g_skipUntil, TODO 5.3).
// Only one room change at a time: no request is added while another one's load hasn't started (g_asked);
// our game's own second request is dropped too (TODO 6.10), on both PCs. While the game leaves to the title
// screen (link_watch.cpp, TODO 6.11) no room change may start at all (g_hold).
// Room versions: a room can be loaded with other programs (map/btl/evt) than
// the save's, e.g. Olympus 06/07 after the Cerberus event loads the boss
// battle (same room, door 0). We load the host's exact programs, also when
// only the programs differ (same room), so events and bosses match.
//
// Settings: ROLE=host|friend (default: host when PEER=auto, else friend),
//           FOLLOW=1 (friend side; default on).

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "common.hpp"
#include "follow.hpp"
#include "game.hpp"
#include "game_over.hpp"
#include "link_watch.hpp"
#include "load_barrier.hpp"
#include "puppet.hpp"
#include "scene_sync.hpp"
#include "story_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kRequestTransition = 0x152990;
constexpr std::uint8_t kRequestTransitionBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10,
                                                    0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20};
// Safe-state gates (leads from Volpestyle's pointer map, logged here so they
// can be checked against what we see in game):
using game::kFrozenGroups;
using game::kTreasureInfo;
// Lead (Ghidra session 28): the load task RequestTransition makes; cleared when that task starts the load.
using game::kLoadTask;

#pragma pack(push, 1)
struct LocationPacket {
    std::uint8_t world, room, door, pad;
    std::uint16_t map, btl, evt;  // 0xFFFF = the save's program for that room
    std::uint8_t spare[6];        // the game copies 10 bytes; keep 16 like a stack local
};
#pragma pack(pop)

using PFN_RequestTransition = void(__fastcall*)(const LocationPacket*, std::uint32_t, int, std::uint8_t, int);
PFN_RequestTransition g_request = nullptr;  // the original (trampoline once hooked)
bool g_lockDoors = false;
std::uint32_t g_blocked = 0;
std::uint64_t g_lastBlockedLog = 0;
std::uint64_t g_hostSeenFrame = 0;  // frame of the newest host packet

bool g_follow = false;
bool g_sceneLog = false;  // SCENE_LOG: log the game's own room changes (LogTransition)
std::uint64_t g_frame = 0;
// A move of our own the door lock refused, kept for a moment: when both games play the same cutscene
// in step, our event can ask for the next room a few ms before the host's packet saying it goes there
// too arrives. Refused and forgotten, our event then waited forever (bench 2026-10-08, Olympus 06/06
// Hades scene -> 06/0F with the load barrier). If the host goes to that room soon, it is replayed.
// "Soon" = 3 s, or for as long as our game still has entities frozen in the room it was refused in: a
// cutscene the friend skipped first waits for its move with everything frozen, and the host skipping
// 3.1 s later left the friend on a black screen for good (two-PC test 2026-10-09, Olympus 06/06).
struct RefusedMove {
    LocationPacket p;
    std::uint32_t fade;
    int mode;
    std::uint8_t flag;
    int extra;
    std::uint64_t frame;
    std::uint8_t fromWorld, fromRoom;  // where we were when it was refused
    bool valid;
    // TODO 5.23 (your pick A, F535): our scene's move into another version of the room we're in, held while the host
    // is still in our version. Passed at once, follow loaded the host's (older) version again and the scene replayed.
    bool sameRoom;
    std::uint16_t fromPrograms[3];  // our programs (and the host's) when it was held
    // TODO 1.310: our move into this room again with the save's programs, held for the host's version of the room:
    // after kShortWaitFrames it goes as it is (FollowFrame).
    bool shortWait;
    bool free;  // nothing was frozen when the lock refused it (a door): a scene that starts later doesn't wait for it
} g_refused {};
constexpr std::uint64_t kRefusedKeepFrames = 180;  // 3 s
constexpr std::uint64_t kShortWaitFrames = 30;     // 0.5 s (your pick 2026-11-28)
// A replay of g_refused that found one of our menus open: made once the menu has closed (FollowFrame). Asked for
// under the party window that opens when an ally joins or leaves, the room change left that window unusable and our
// game never loaded (two PCs 2026-11-16, F660, TODO 1.220): the game asks first and opens the window after.
struct {
    std::uint8_t world, room;
    bool hostLoads, valid;
    std::uint64_t refusedFrame;  // g_refused.frame of the request it is for: a later one isn't replayed by it
} g_replayLater {};
std::uint32_t g_sameRoomHeld = 0, g_sameRoomPassLogs = 0;
// The rooms the host went through, oldest first, since we were last in the host's room (TODO 5.13).
// A cutscene chain the host skipped through (Twilight Town 02/23 -> 02/0C -> 02/19) left our game, which
// skipped a moment later, asking for 02/23 while the host was in 02/19: refused, and our event waited on
// a black screen for good (two-PC run 2026-10-09). Our own move into one of these rooms is allowed; the
// entries up to it are dropped as we pass, and the whole list when we reach the host's room.
struct TrailRoom {
    std::uint8_t world, room;
};
constexpr int kTrailMax = 16;
TrailRoom g_trail[kTrailMax] {};
int g_trailCount = 0;
std::uint32_t g_trailAllowed = 0;
// TODO 5.51: our scene's move into a room of that list, or any room but the host's while we follow its skip (a chain back
// through our own room empties the list): the load it starts keeps our story. The host's is from after that room, so its
// scene counted as seen and our chain ended there (two PCs 2026-12-25).
// TODO 1.485: into the host's own room too, while it skips: story_sync.cpp then keeps ours only if the host's is past the
// version of the room ours leads to, whose short scene gives something (a party window) in each game.
struct {
    std::uint8_t world, room;
    bool valid, hostThere;
} g_ownStory {};
// The host skipped a cutscene (skip_sync.cpp): until this frame our own moves pass the door lock. A skip
// races through the chained scenes' rooms (bench 2026-10-11: host 04/08 -> 04/01 -> 04/08 -> Bailey in
// 0.15 s); our game, skipping a moment later, asks for the same rooms after the host has left them, and the
// host trail can't help when the host ends where we are (it is cleared there). Closed once we're in the
// host's room with its programs.
constexpr std::uint64_t kSkipWindowFrames = 900;  // 15 s
std::uint64_t g_skipUntil = 0;
std::uint32_t g_skipAllowed = 0;
bool g_skipLoaded = false;  // a load started since the window opened (the window closes only after one)
// After the host's skip our own chain may go through first (TODO 1.452). While the host is still seen in the skipped
// scene's room and programs (g_skipFrom) we are ahead of it, not behind: we don't go back there, and until it has settled
// somewhere its loads of the chain's rooms don't move us.
// It ends once the host has settled anywhere else: a Continue can take it back to that very room soon after.
// shortcut: at most 10 minutes, only a safety net (every skip in the kept logs led to a load); upgrade if one leads nowhere.
constexpr std::uint64_t kAheadFrames = 36000;
LocationPacket g_skipFrom {};
std::uint64_t g_skipFromUntil = 0;
bool g_skipAhead = false;
// A save the friend picked on the Game Over load screen: the game asks for the save's room (door 0x63, the load
// screen's own call). The door lock refused it while the host was elsewhere and the friend's game stayed on a
// black screen for good (two-PC run 2026-10-16 19:58:30: host loaded 0x08/0x00 first, friend picked a save in
// 0x05/0x01). Let it load; follow then takes us to the host's room as after LOAD (CO-OP) at the title.
std::uint32_t g_saveLoadsAllowed = 0;
// The last room change asked for (by our game or by us) whose load hasn't started yet. A second
// request stacked on it in the same frame crashed the friend's game in the room teardown (exe+0x39DA55,
// a resource released twice; two-PC test 2026-10-08 19:09, Cerberus event: the replayed event move
// from the host's avatar packet, then the load barrier's own request for the same room).
struct AskedMove {
    std::uint8_t world, room;
    std::uint64_t frame;
    bool valid;
    int kind;  // RequestTransition's 5th argument
} g_asked {};
// Friend: the kind of the host's load we couldn't follow at once (FollowLoadNow), for the follow that comes later. Asking with 0
// kept the friend's Drive Form and HP where the host's game ended the form and refilled (issue 11, TODO 1.516).
struct HostKind {
    std::uint8_t world, room, kind;
    bool loaded;  // our game has loaded something since: once we stand in that room, it was that load, and the kind is over
} g_hostKind {};
// shortcut: a room request with no load started in 2 s is guessed dropped by the game; a slower start lets a second
// request stack on it (the teardown crash above). Real state: likely the game's load task `kLoadTask` (non-zero from a
// request until its load starts; read below only for a log), though a request made while `exe+0x9BA8D1` is set makes
// none (L64, Ghidra only); not used here yet (F539). TODO 8.11.
constexpr std::uint64_t kAskedKeepFrames = 120;  // a request that never starts a load is forgotten after 2 s
std::uint32_t g_dropped = 0;
std::uint64_t g_lastDroppedLog = 0;
// Leaving to the title screen (link_watch.cpp): the soft reset and a room change starting together crash the
// game at the same spot as two requests (TODO 6.11). Set from the 'Title Screen' pick until the field is gone.
bool g_hold = false;
std::uint32_t g_held = 0;
std::uint64_t g_lastHeldLog = 0;
// Debug warp (tools/debug_cmd.py warp, TODO 2.2, tests): a room asked for by a test command, requested once our
// game is safe (in the field, no cutscene or menu), dropped after 15 s. Host side: the friend's game follows.
LocationPacket g_debugWarp {};
std::uint8_t g_debugWarpKind = 0;  // the move's kind, as a door's or an event's (tools: form_door)
bool g_debugWarpPending = false;
std::uint64_t g_debugWarpFrame = 0;
constexpr std::uint64_t kDebugWarpFrames = 900;
// Host location as last reported, and since when it has been unchanged.
std::uint8_t g_hostWorld = 0xFF, g_hostRoom = 0xFF, g_hostDoor = 0;
std::uint16_t g_hostPrograms[3] = {0xFFFF, 0xFFFF, 0xFFFF};
bool g_hostHasActor = false;
std::uint64_t g_hostSince = 0;
// Our own pending request.
bool g_pending = false;
bool g_pendingLoading = false;  // the requested load has started (in-field went 0)
std::uint8_t g_pendingWorld = 0, g_pendingRoom = 0;
std::uint16_t g_pendingPrograms[3] = {};
std::uint64_t g_pendingFrame = 0;
// A target we loaded but whose programs our game turned into others: don't
// reload it again until the host's location or programs change (no loops).
bool g_givenUp = false;
std::uint64_t g_lastBlockLog = 0;
// A try behind (TODO 1.214): the host starts our room over in the same version (a Retry, a Continue), which looks like
// 'already there'. It is a new try when the host was in this room with us since our last load (g_shared), unless our
// own game made that load first (g_ahead: its scene ended sooner). Until our reload starts, g_owed.
constexpr std::uint64_t kSharedFrames = 60;  // both here this long: past the moment both games arrive
bool g_shared = false, g_ahead = false, g_owed = false;
// Too late for the host's fight (TODO 1.493): it says its room is closed to us, or our game got no control there.
struct FreeRoom {
    std::uint8_t world, room, door;
} g_freeRoom[2] = {{0xFF, 0xFF, 0}, {0xFF, 0xFF, 0}};  // the last two rooms our player could move in, the latest first
constexpr std::uint64_t kFreeRoomFrames = 60;   // past the first frames of a load, before its scene freezes us
constexpr std::uint64_t kStuckFrames = 600;     // no control for 10 s while the host has it: past an opening of our own
bool g_hostClosed = false, g_hostFree = false;  // the host's LoadBarrierRoomState
bool g_stuckOut = false;                        // we left the host's room by ourselves: until it loads again
std::uint64_t g_freeFrames = 0, g_stuckFrames = 0;
bool g_moved = false;                           // our player could move in this room since its load
std::uint64_t g_lastClosedLog = 0;
// The chest item window (game::kTreasureInfo, TODO 1.167): since when it's been up, 0 = it isn't.
constexpr std::uint64_t kWindowFrames = 600;
constexpr const char* kItemWindowReason = "our item window is up";
std::uint64_t g_windowSince = 0;

// The chest item window shows a box or has one queued (+0x20 0 = showing, +0x30 / +0x34 its queue's write / read
// index): a room load now ends it unseen (TODO 1.167, F435; one box 2.7 s, bench 2026-11-02).
bool ItemWindowUp() {
    std::uintptr_t w = ReadExe<std::uintptr_t>(kTreasureInfo);
    if (!w) return false;
    auto u32 = [w](std::uintptr_t off) { return *reinterpret_cast<const volatile std::uint32_t*>(w + off); };
    return u32(0x20) == 0 || u32(0x30) != u32(0x34);
}

// Why we can't warp right now, or nullptr when it's safe.
const char* NotSafeReason() {
    if (g_hold) return "leaving to the title screen";
    if (ReadExe<std::uint8_t>(game::kInField) == 0) return "room loading";
    if (ReadExe<std::uint8_t>(game::kOpenMenu) != 0xFF) return "menu open";
    if (ReadExe<std::uint32_t>(kFrozenGroups) != 0) return "entities frozen (cutscene?)";
    if (ReadExe<std::uintptr_t>(game::kListHead) == 0) return "no Sora";
    if (ReadExe<std::uint32_t>(game::kSoraSlot) == 0) return "Sora is down";
    if (ReadExe<std::uint8_t>(game::kNow) == 0xFF) return "title screen";
    // shortcut: a window up longer than 10 s no longer holds us (a stuck flag must not stop following); 8 queued
    // boxes would need ~22 s, raise it if a run shows that.
    if (!ItemWindowUp()) {
        g_windowSince = 0;
    } else {
        if (!g_windowSince) g_windowSince = g_frame;
        if (g_frame - g_windowSince < kWindowFrames) return kItemWindowReason;
    }
    return nullptr;
}

bool HostPresent() {
    return g_hostHasActor && g_hostWorld != 0xFF && g_frame - g_hostSeenFrame < 120;
}

bool ClosedToUs() { return (g_hostClosed || g_stuckOut) && HostPresent(); }

// While g_hold: true, and the move is logged (at most once a second) and not done.
bool Held(const LocationPacket* p) {
    if (!g_hold) return false;
    ++g_held;
    if (g_frame - g_lastHeldLog > 60) {
        Log("follow: no room change to world 0x%02X room 0x%02X: leaving to the title screen (%u held so far)",
            p->world, p->room, g_held);
        g_lastHeldLog = g_frame;
    }
    return true;
}

int TrailIndex(std::uint8_t world, std::uint8_t room);

// Every room change that reaches the game goes through here (ours and, with the door lock, the game's own).
void Request(const LocationPacket* p, std::uint32_t fade, int mode, std::uint8_t flag, int extra) {
    if (Held(p)) return;
    const bool hostThere = p->world == g_hostWorld && p->room == g_hostRoom;
    g_ownStory = {p->world, p->room, (ReadExe<std::uint32_t>(kFrozenGroups) & 2) &&
                                         (g_frame < g_skipUntil || (!hostThere && TrailIndex(p->world, p->room) >= 0)) &&
                                         (!hostThere || p->evt == 0xFFFF), hostThere};
    g_asked = {p->world, p->room, g_frame, true, extra};
    g_request(p, fade, mode, flag, extra);
}

int TakeHostKind(std::uint8_t world, std::uint8_t room) {
    const HostKind k = g_hostKind;
    g_hostKind = {};
    if (k.world != world || k.room != room) return 0;
    return k.kind == 12 ? 2 : k.kind <= 4 ? k.kind : 0;  // 12, a cup's start: the same as 2 for the party (exe+0x3A5650)
}

// A room change was asked for and its load hasn't started yet.
bool MoveOnItsWay() {
    return g_asked.valid && g_frame - g_asked.frame <= kAskedKeepFrames;
}

// Index of world/room in the host trail, or -1.
int TrailIndex(std::uint8_t world, std::uint8_t room) {
    for (int i = 0; i < g_trailCount; ++i)
        if (g_trail[i].world == world && g_trail[i].room == room) return i;
    return -1;
}

// Forget the trail up to and including entry i (we're there now, or on our way).
void TrailDropThrough(int i) {
    std::memmove(g_trail, g_trail + i + 1, sizeof(TrailRoom) * (g_trailCount - i - 1));
    g_trailCount -= i + 1;
}

// The host went to another room while we aren't in it: add it to the trail.
void TrailAdd(std::uint8_t world, std::uint8_t room) {
    if (world == 0xFF || TrailIndex(world, room) >= 0) return;
    if (g_trailCount == kTrailMax) TrailDropThrough(0);
    g_trail[g_trailCount++] = {world, room};
}

// Research log (SCENE_LOG=1, TODO 5.16): every room change the game itself asks for, with who asked (call
// chain), on both PCs. Tells walk-in event triggers apart from doors, talk/examine and cutscene moves.
void LogTransition(const LocationPacket* p, std::uint32_t fade, int mode, std::uint8_t flag, int extra) {
    char chain[200];
    CallerChain(chain, sizeof(chain), 1);
    float x = 0, y = 0, z = 0;
    if (std::uintptr_t sora = ReadExe<std::uintptr_t>(game::kListHead)) {
        auto pos = reinterpret_cast<const float*>(sora + 0x670);
        x = pos[0], y = pos[1], z = pos[2];
    }
    Log("scene log: the game asks for world 0x%02X room 0x%02X door 0x%02X programs %u/%u/%u (fade %u mode %d flag "
        "%u extra %d); we are in 0x%02X/0x%02X programs %u/%u/%u, frozen 0x%X, menu 0x%02X, Sora (%.0f, %.0f, %.0f); "
        "from %s", p->world, p->room, p->door, p->map, p->btl, p->evt, fade, mode, flag, extra, ReadExe<std::uint8_t>(game::kNow),
        ReadExe<std::uint8_t>(game::kNow + 1), ReadExe<std::uint16_t>(game::kNow + 4), ReadExe<std::uint16_t>(game::kNow + 6),
        ReadExe<std::uint16_t>(game::kNow + 8), ReadExe<std::uint32_t>(kFrozenGroups), ReadExe<std::uint8_t>(game::kOpenMenu), x, y, z,
        chain);
}

bool OurProgramsDiffer();
bool HostAtSkip();
void TakeHostPrograms(LocationPacket& q);

// TODO 1.485: our scene goes to a room by the save's version while the host skips, and the host's story is already past that
// version: we go through it ourselves (its short scene can give something), not straight to where the host is.
bool KeepOwnVersion(const LocationPacket* p) {
    return g_frame < g_skipUntil && p->evt == 0xFFFF && (ReadExe<std::uint32_t>(kFrozenGroups) & 2) &&
           StorySyncHostPast(p->world, p->room);
}

void __fastcall HookRequestTransition(const LocationPacket* p, std::uint32_t fade, int mode, std::uint8_t flag,
                                      int extra) {
    if (g_sceneLog) LogTransition(p, fade, mode, flag, extra);
    if (Held(p)) return;
    std::uint8_t world = ReadExe<std::uint8_t>(game::kNow), room = ReadExe<std::uint8_t>(game::kNow + 1);
    // A second request before the first one's load starts crashes the game (g_asked). Two-PC run session 28
    // (TWTNW, end of the ship fight, friend 00:06:07): our follow asked for the host's new room, then in the same
    // frame our game's own mission-end move asked for it too, and the door lock lets moves to the host's room
    // through. The first one goes on; a dropped move to another room is kept like a refused one (g_refused).
    // A request once the load has started (in-field 0) is the game's own business: its skip chains do that.
    if (MoveOnItsWay() && ReadExe<std::uint8_t>(game::kInField) != 0) {
        ++g_dropped;
        bool sameTarget = p->world == g_asked.world && p->room == g_asked.room;
        if (g_lockDoors && !sameTarget) g_refused = {*p, fade, mode, flag, extra, g_frame, world, room, true};
        if (g_frame - g_lastDroppedLog > 60) {
            Log("follow: dropped our game's own move to world 0x%02X room 0x%02X (programs %u/%u/%u): a move to "
                "0x%02X/0x%02X was asked for %llu frames ago and its load hasn't started (load task %s; %u dropped "
                "so far)", p->world, p->room, p->map, p->btl, p->evt, g_asked.world, g_asked.room,
                static_cast<unsigned long long>(g_frame - g_asked.frame),
                ReadExe<std::uintptr_t>(kLoadTask) ? "waiting" : "none", g_dropped);
            g_lastDroppedLog = g_frame;
        }
        return;
    }
    bool sameRoom = p->world == world && p->room == room;
    bool hostRoom = p->world == g_hostWorld && p->room == g_hostRoom;
    // Ours goes first only while the host is still in our version: a host whose scene ended before ours has loaded already,
    // and the flag left on made its next Retry read as 'already there' (review 2026-12-24).
    if (sameRoom && !g_owed && hostRoom && (g_hostPrograms[0] == 0xFFFF || !OurProgramsDiffer()) &&
        ReadExe<std::uint8_t>(game::kInField) != 0)
        g_ahead = true;
    // A scene's own move at its end (frozen 3, no menu, in the field; F538) into this room again (F536): while the
    // host is still in our version it waits for the host's load of this room (ReplayRefusedMove), TODO 5.23.
    if (g_follow && sameRoom && ReadExe<std::uint8_t>(game::kInField) != 0 && ReadExe<std::uint32_t>(kFrozenGroups) == 3 &&
        ReadExe<std::uint8_t>(game::kOpenMenu) == 0xFF) {
        const char* pass = !g_lockDoors                   ? "the door lock is off"
                           : !HostPresent()               ? "the host isn't here (no Sora, or silent)"
                           : !hostRoom                    ? "the host is in another room"
                           : g_hostPrograms[0] == 0xFFFF  ? "the host's programs aren't known"
                           : OurProgramsDiffer()          ? "the host is in another version already (its scene ended first)"
                                                          : nullptr;
        if (!pass) {
            g_refused = {*p, fade, mode, flag, extra, g_frame, world, room, true, true,
                         {g_hostPrograms[0], g_hostPrograms[1], g_hostPrograms[2]}};
            Log("follow: holding our scene's move into 0x%02X/0x%02X again (door 0x%02X, programs %u/%u/%u) until the "
                "host's load of this room: the host is still in our version %u/%u/%u (TODO 5.23; %u held so far)",
                p->world, p->room, p->door, p->map, p->btl, p->evt, g_hostPrograms[0], g_hostPrograms[1],
                g_hostPrograms[2], ++g_sameRoomHeld);
            return;
        }
        if (g_sameRoomPassLogs++ < 20)
            Log("follow: our scene's move into 0x%02X/0x%02X again (door 0x%02X, programs %u/%u/%u) passes: %s",
                p->world, p->room, p->door, p->map, p->btl, p->evt, pass);
    }
    // TODO 1.310 (your pick 2026-11-28): our game's own move into this room again with the save's programs (0xFFFF),
    // as the fight end the host's END replays here (scene_sync.cpp): our story can still be a block behind the host's,
    // and 0xFFFF then picks another version of the room (07/0E: the mission's 2/11/13 where the host went to the scene's
    // 2/0/14: our Sora at the door, follow's reload, the scene 1 s late). With the host in this room in other programs
    // than ours, the move takes the host's; while the host is still in ours, it waits for the host's load of this room
    // (ReplayRefusedMove, which takes the host's then) for kShortWaitFrames at most, then goes as it is.
    if (g_follow && g_lockDoors && sameRoom && hostRoom && p->map == 0xFFFF && HostPresent() && !KeepOwnVersion(p) &&
        ReadExe<std::uint8_t>(game::kInField) != 0) {  // not a skip chain's move during a load (F538)
        if (g_hostPrograms[0] != 0xFFFF && OurProgramsDiffer()) {
            LocationPacket q = *p;
            TakeHostPrograms(q);
            Log("follow: our move into 0x%02X/0x%02X again (the save's programs) takes the host's %u/%u/%u (TODO 1.310)",
                p->world, p->room, q.map, q.btl, q.evt);
            Request(&q, fade, mode, flag, extra);
            return;
        }
        g_refused = {*p, fade, mode, flag, extra, g_frame, world, room, true, true,
                     {g_hostPrograms[0], g_hostPrograms[1], g_hostPrograms[2]}, true};
        Log("follow: holding our move into 0x%02X/0x%02X again (the save's programs) up to %llu frames for the host's "
            "version of the room (TODO 1.310)", p->world, p->room, static_cast<unsigned long long>(kShortWaitFrames));
        return;
    }
    // The host's fight is closed to us, its door too (TODO 1.493). Only our player's own walk: a scene's move or a load picked
    // in a menu would leave our screen black.
    if (g_follow && g_lockDoors && hostRoom && !sameRoom && ClosedToUs() && ReadExe<std::uint8_t>(game::kInField) != 0 &&
        ReadExe<std::uint32_t>(kFrozenGroups) == 0 && ReadExe<std::uint8_t>(game::kOpenMenu) == 0xFF && !GameOverAlone()) {
        if (g_frame - g_lastClosedLog > 60)
            Log("follow: door lock: refused our own move to world 0x%02X room 0x%02X: the host's fight there started without us "
                "(TODO 1.493)", p->world, p->room);
        g_lastClosedLog = g_frame;
        return;
    }
    // TODO 5.51: our scene's move into the host's room by another door: the host came in a scene later. We come in as it did
    // (our story copy skips that scene, and left us at the first one's door). Not HostPresent(): false while the host loads.
    if (g_follow && g_frame - g_hostSeenFrame < 120 && !HostAtSkip() && hostRoom && !sameRoom && p->map == 0xFFFF && p->door != g_hostDoor && g_hostPrograms[0] != 0xFFFF &&
        !KeepOwnVersion(p) &&
        (ReadExe<std::uint32_t>(kFrozenGroups) & 2)) {
        LocationPacket q = *p;
        q.door = g_hostDoor;
        q.map = g_hostPrograms[0];
        q.btl = g_hostPrograms[1];
        q.evt = g_hostPrograms[2];
        Log("follow: our scene's move into 0x%02X/0x%02X by door 0x%02X goes to the host's door 0x%02X and programs %u/%u/%u "
            "(TODO 5.51)", p->world, p->room, p->door, q.door, q.map, q.btl, q.evt);
        Request(&q, fade, mode, flag, extra);
        return;
    }
    if (!g_lockDoors || !HostPresent() || sameRoom || hostRoom) {
        Request(p, fade, mode, flag, extra);
        return;
    }
    if (g_frame < g_skipUntil) {
        ++g_skipAllowed;
        Log("follow: door lock: our own move to world 0x%02X room 0x%02X allowed: the host skipped this cutscene "
            "chain (%u allowed so far)", p->world, p->room, g_skipAllowed);
        Request(p, fade, mode, flag, extra);
        return;
    }
    if (GameOverLoadScreenOpen() || GameOverAlone()) {  // refused, the Continue's load never came, and follow waits for HP
        ++g_saveLoadsAllowed;
        Log("follow: door lock: our load to world 0x%02X room 0x%02X door 0x%02X allowed: picked by our player at "
            "Game Over; we follow the host to 0x%02X/0x%02X once it's loaded (%u allowed so far)", p->world,
            p->room, p->door, g_hostWorld, g_hostRoom, g_saveLoadsAllowed);
        Request(p, fade, mode, flag, extra);
        return;
    }
    if (int i = TrailIndex(p->world, p->room); i >= 0) {
        ++g_trailAllowed;
        Log("follow: door lock: our own move to world 0x%02X room 0x%02X allowed: the host went through it on its "
            "way to 0x%02X/0x%02X (%u allowed so far)", p->world, p->room, g_hostWorld, g_hostRoom, g_trailAllowed);
        Request(p, fade, mode, flag, extra);  // reads the list, so before the drop
        TrailDropThrough(i);
        return;
    }
    ++g_blocked;
    g_refused = {*p, fade, mode, flag, extra, g_frame, world, room, true};
    g_refused.free = ReadExe<std::uint32_t>(kFrozenGroups) == 0;
    if (g_frame - g_lastBlockedLog > 60) {
        Log("follow: door lock: refused our own move to world 0x%02X room 0x%02X door 0x%02X (programs %u/%u/%u, "
            "fade %u mode %d flag %u extra %d; host is in 0x%02X/0x%02X; %u refused so far)", p->world, p->room,
            p->door, p->map, p->btl, p->evt, fade, mode, flag, extra, g_hostWorld, g_hostRoom, g_blocked);
        g_lastBlockedLog = g_frame;
    }
}

// The host now goes where our refused move wanted to go: do our own move after all. True if done and it goes to
// world/room. A same-room hold (TODO 5.23) goes only at the host's load (hostLoads, from the load barrier) or once
// the host's room or programs are no longer the version we held in; never on a hasActor flip alone, which brought
// the race back.
// TODO 1.310: a move into the host's room with the save's programs (0xFFFF) takes the host's programs when the host
// reports others than ours: the same as ours would load our version again (a link drop's stale programs).
void TakeHostPrograms(LocationPacket& q) {
    if (q.map != 0xFFFF || q.world != g_hostWorld || q.room != g_hostRoom || g_hostPrograms[0] == 0xFFFF ||
        !OurProgramsDiffer())
        return;
    q.map = g_hostPrograms[0];
    q.btl = g_hostPrograms[1];
    q.evt = g_hostPrograms[2];
}

bool ReplayRefusedMove(std::uint8_t world, std::uint8_t room, bool hostLoads) {
    if (!g_refused.valid) return false;
    bool stillHere = ReadExe<std::uint8_t>(game::kNow) == g_refused.fromWorld && ReadExe<std::uint8_t>(game::kNow + 1) == g_refused.fromRoom;
    // our event still waits for its move
    bool waiting = stillHere && !g_refused.free && ReadExe<std::uint32_t>(kFrozenGroups) != 0;
    if (!stillHere || (g_frame - g_refused.frame > kRefusedKeepFrames && !waiting && !g_replayLater.valid)) {
        g_refused.valid = g_replayLater.valid = false;
        return false;
    }
    if (g_refused.sameRoom) {
        bool hostMoved = world != g_refused.fromWorld || room != g_refused.fromRoom ||
                         std::memcmp(g_hostPrograms, g_refused.fromPrograms, sizeof(g_hostPrograms)) != 0;
        if (!hostLoads && !hostMoved) return false;
    } else if (g_refused.p.world != world || g_refused.p.room != room) {
        return false;
    }
    std::uint8_t menu = 0xFF;
    if (ReadAny(ExeBase() + game::kOpenMenu, &menu) && menu != 0xFF) {
        if (!g_replayLater.valid)
            Log("follow: the host goes to world 0x%02X room 0x%02X: our own refused move waits until our menu 0x%02X "
                "has closed", world, room, menu);
        g_replayLater = {world, room, hostLoads, true, g_refused.frame};
        return false;
    }
    g_refused.valid = g_replayLater.valid = false;
    bool there = g_refused.p.world == world && g_refused.p.room == room;
    if (MoveOnItsWay()) {
        Log("follow: the host goes to world 0x%02X room 0x%02X; our refused move isn't needed (a room change is already "
            "on its way)", world, room);
        return there && g_asked.world == world && g_asked.room == room;
    }
    Log("follow: the host goes to world 0x%02X room 0x%02X%s: doing our own %s move now (%llu frames late)", world, room,
        there ? " too" : "", g_refused.sameRoom ? "held" : "refused",
        static_cast<unsigned long long>(g_frame - g_refused.frame));
    if (g_refused.sameRoom) TakeHostPrograms(g_refused.p);  // TODO 1.310: the host's version, not our story's pick
    Request(&g_refused.p, g_refused.fade, g_refused.mode, g_refused.flag, g_refused.extra);
    return there;
}

bool OurProgramsDiffer() {
    for (int i = 0; i < 3; ++i)
        if (ReadExe<std::uint16_t>(game::kNow + 4 + 2 * i) != g_hostPrograms[i]) return true;
    return false;
}

bool HostElsewhere() {
    if (!g_follow || g_hostWorld == 0xFF || g_hostPrograms[0] == 0xFFFF) return false;  // not known: not elsewhere
    return ReadExe<std::uint8_t>(game::kNow) != g_hostWorld || ReadExe<std::uint8_t>(game::kNow + 1) != g_hostRoom ||
           OurProgramsDiffer();
}

// Our game went into the host's fight too late and never gets control there: back to the last other room our player moved in,
// to wait outside. Its load frees a frozen game: the word is cleared at every load.
void LeaveIfStuck(std::uint8_t world, std::uint8_t room) {
    if (ReadExe<std::uint8_t>(game::kInField) == 0) {
        g_freeFrames = g_stuckFrames = 0;
        g_moved = false;
        return;
    }
    const std::uint32_t frozen = ReadExe<std::uint32_t>(kFrozenGroups);
    if (frozen == 0 && ReadExe<std::uintptr_t>(game::kListHead)) {
        g_stuckFrames = 0;
        if (++g_freeFrames != kFreeRoomFrames) return;
        g_moved = true;
        if (world == game::kWorldMap) return;  // no room to be sent back to
        if (g_freeRoom[0].world != world || g_freeRoom[0].room != room) g_freeRoom[1] = g_freeRoom[0];
        g_freeRoom[0] = {world, room, ReadExe<std::uint8_t>(game::kNow + 2)};
        return;
    }
    g_freeFrames = 0;
    if (g_moved || !(frozen & 2) || !g_hostFree || !HostPresent() || HostElsewhere() || LinkLost() || g_hold || MoveOnItsWay() ||
        world == game::kWorldMap || !SceneSyncMissionRunning() || ReadExe<std::uint8_t>(game::kOpenMenu) != 0xFF ||
        ReadExe<std::int32_t>(game::kSceneState) == 3 || ReadExe<std::uint32_t>(game::kSoraSlot) == 0) {
        g_stuckFrames = 0;
        return;
    }
    if (++g_stuckFrames != kStuckFrames) return;
    const FreeRoom& back = g_freeRoom[0].world == world && g_freeRoom[0].room == room ? g_freeRoom[1] : g_freeRoom[0];
    if (back.world == 0xFF) {
        Log("follow: we came too late for the host's fight in 0x%02X/0x%02X and can't move, but know no other room to wait in "
            "(TODO 1.493)", world, room);
        return;
    }
    Log("follow: we came too late for the host's fight in 0x%02X/0x%02X and can't move: back to 0x%02X/0x%02X until it is over "
        "(TODO 1.493)", world, room, back.world, back.room);
    g_stuckOut = true;
    LocationPacket p {};
    p.world = back.world;
    p.room = back.room;
    p.door = back.door;
    p.map = p.btl = p.evt = 0xFFFF;
    Request(&p, 1, 0, 0, 0);
}

// TODO 1.523 (your pick 2026-12-29): an exit at the bottom of a pit (the Postern's hole to the Cavern, L2614) is refused to
// us while the host is elsewhere, and nothing brings our player up again: back to ground it stood on, 10 above it. Not the last
// ground: that's the pit's edge, or over the pit (the airborne flag comes a frame late), and it would fall in again.
// The game asks for a walk-through exit once a room visit (L2619), so the pit is kept until a load: a second fall asks nothing.
// Only there: other exits stand on open ground under a ledge (the Cavern's 04/16), and a drop off it is no fall into a pit.
constexpr std::uint8_t kPitWorld = 0x04, kPitRoom = 0x06;
constexpr float kPitDepth = 400.0f;   // y grows downward: a fall this deep into it puts our player back
constexpr float kPitEdge = 100.0f;    // this far below the last ground it's in the pit: no ground to go back to
constexpr float kPitWidth = 750.0f;   // the Postern's is 550 by 500, and the exit may be refused at any side of it
constexpr std::uint32_t kStoodFrames = 30;
struct {
    float x, z;
    std::uint64_t asked;  // g_refused.frame of the last refusal looked at
    bool valid;
} g_pit {};
float g_ground[3] = {};
float g_stood[2][3] = {};     // where it stood at the last two marks, one each kStoodFrames on the ground: [1] is the way back
std::uint32_t g_standing = 0;  // frames on the ground without a break
bool g_groundOk = false;

void OutOfThePit() {
    if (ReadExe<std::uint8_t>(game::kInField) == 0 || ReadExe<std::uint8_t>(game::kNow) != kPitWorld ||
        ReadExe<std::uint8_t>(game::kNow + 1) != kPitRoom) {
        g_groundOk = g_pit.valid = false;
        return;
    }
    const std::uintptr_t sora = ReadExe<std::uintptr_t>(game::kListHead);
    if (!sora || ReadExe<std::uint32_t>(kFrozenGroups) != 0 || !PuppetIsFieldPlayer(sora)) return;
    const auto* pos = reinterpret_cast<const float*>(sora + game::kActorPlace);
    const float below = g_groundOk ? pos[1] - g_ground[1] : 0.0f;
    if (g_refused.valid && g_refused.frame != g_pit.asked) {
        g_pit.asked = g_refused.frame;
        if (g_refused.free && !g_refused.sameRoom && below > kPitEdge) {
            g_pit.x = pos[0];
            g_pit.z = pos[2];
            g_pit.valid = true;
        }
    }
    const float dx = pos[0] - g_pit.x, dz = pos[2] - g_pit.z;
    if (!g_pit.valid || below <= kPitEdge || dx * dx + dz * dz > kPitWidth * kPitWidth) {
        if (ReadAt<std::uint32_t>(sora + game::kActorEntity + game::kEntityAirborne)) {
            g_standing = 0;
            return;
        }
        std::memcpy(g_ground, pos, sizeof(g_ground));
        if (!g_groundOk || ++g_standing % kStoodFrames == 0) {
            std::memcpy(g_stood[1], g_groundOk ? g_stood[0] : pos, sizeof(g_stood[1]));
            std::memcpy(g_stood[0], pos, sizeof(g_stood[0]));
        }
        g_groundOk = true;
        return;
    }
    if (below < kPitDepth || MoveOnItsWay()) return;
    std::memcpy(g_stood[0], g_stood[1], sizeof(g_stood[0]));  // the newer mark may be the edge
    g_standing = 0;
    const float to[4] = {g_stood[1][0], g_stood[1][1] - 10.0f, g_stood[1][2], 1.0f};
    static std::uint32_t told = 0;
    if (told++ < 40)
        Log("follow: an exit at the bottom of a pit, and the host isn't there: our Sora back from (%.0f, %.0f, %.0f) to where "
            "it stood before, (%.0f, %.0f, %.0f) (TODO 1.523)", pos[0], pos[1], pos[2], to[0], to[1], to[2]);
    reinterpret_cast<void(__fastcall*)(std::uintptr_t, const float*)>(ExeBase() + game::kPlace)(sora, to);
}

// The host is still seen where the scene it skipped ran.
bool HostAtSkip() {
    return g_frame < g_skipFromUntil && g_hostWorld == g_skipFrom.world && g_hostRoom == g_skipFrom.room &&
           g_hostPrograms[0] == g_skipFrom.map && g_hostPrograms[1] == g_skipFrom.btl && g_hostPrograms[2] == g_skipFrom.evt;
}

// The room we're in, same door and programs (a reload of it).
LocationPacket OurRoom() {
    LocationPacket p {};
    p.world = ReadExe<std::uint8_t>(game::kNow);
    p.room = ReadExe<std::uint8_t>(game::kNow + 1);
    p.door = ReadExe<std::uint8_t>(game::kNow + 2);
    p.map = ReadExe<std::uint16_t>(game::kNow + 4);
    p.btl = ReadExe<std::uint16_t>(game::kNow + 6);
    p.evt = ReadExe<std::uint16_t>(game::kNow + 8);
    return p;
}

// The pending debug warp, once it's safe (see g_debugWarp).
void DebugWarpFrame() {
    if (!g_debugWarpPending) return;
    const char* why = NotSafeReason();
    if (why == kItemWindowReason) why = nullptr;  // as a door: the host's door doesn't wait for its item window
    if (!why && MoveOnItsWay()) why = "another room change is on its way";
    if (why) {
        if (g_frame - g_debugWarpFrame > kDebugWarpFrames) {
            Log("follow: debug warp NOT done: still not safe after 15 s (%s)", why);
            g_debugWarpPending = false;
        }
        return;
    }
    g_debugWarpPending = false;
    const LocationPacket& p = g_debugWarp;
    auto request = g_request ? g_request : reinterpret_cast<PFN_RequestTransition>(ExeBase() + kRequestTransition);
    g_asked = {p.world, p.room, g_frame, true, g_debugWarpKind};
    request(&p, 1, 0, 0, g_debugWarpKind);
    Log("follow: debug warp: asked for world 0x%02X room 0x%02X door 0x%02X programs %u/%u/%u (%llu frames after the "
        "command)", p.world, p.room, p.door, p.map, p.btl, p.evt,
        static_cast<unsigned long long>(g_frame - g_debugWarpFrame));
}

// TODO 5.2 probe (your pick 2026-11-07), either game: what the game reads on the World Map and in a Gummi flight,
// logged at each change while we're in world 0x0F. The Gummi design's messages (docs/GUMMI_COOP.md) wait for it: the
// INFO bar call writes into its object unchecked (L194), and IN_FIELD may read 0 in a flight (L193). Also the leads of
// the Gummi research (Ghidra 2026-11-07), to confirm in a flight: the route and mission picks (L197) and the flight's
// scroll (L201), whose progress should grow by the frame step while it runs (logged every 5 s then), and the rail
// distance the mission's triggers fire on (L203).
void GummiProbe() {
    constexpr std::uint8_t kWorldMap = 0x0F;
    constexpr std::uintptr_t kGummiRoute = 0x9A8788;    // u32 route; +4 u8 EX flag (L197)
    constexpr std::uintptr_t kGummiMission = 0x716C00;  // u32 mission 1-3; +4 u32 the number picked (L197, L203)
    constexpr std::uintptr_t kScroll = 0x729740;  // gb::SCROLL: +0x14 progress, +0x18 distance, +0xD0 state (L201, L203)
    constexpr std::uint64_t kLeft = ~0ull;
    constexpr std::uint32_t kMaxLines = 400, kRunningLogFrames = 300;
    static std::uint64_t last = kLeft, lastRunningLog = 0;
    static std::uint32_t lines = 0;
    std::uint8_t world = ReadExe<std::uint8_t>(game::kNow);
    if (world != kWorldMap) {
        if (last != kLeft && lines++ < kMaxLines) Log("gummi probe: left the World Map for world 0x%02X", world);
        last = kLeft;
        return;
    }
    std::uint32_t door = ReadExe<std::uint8_t>(game::kNow + 2), inField = ReadExe<std::uint8_t>(game::kInField),
                  menu = ReadExe<std::uint8_t>(game::kOpenMenu), route = ReadExe<std::uint32_t>(kGummiRoute),
                  ex = ReadExe<std::uint8_t>(kGummiRoute + 4), mission = ReadExe<std::uint32_t>(kGummiMission),
                  scrollState = ReadExe<std::uint32_t>(kScroll + 0xD0);
    bool frozen = ReadExe<std::uint32_t>(kFrozenGroups) != 0, sora = ReadExe<std::uintptr_t>(game::kListHead) != 0,
         bar = SceneSyncInfoBarObject() != 0;
    std::uint64_t now = door | inField << 8 | menu << 16 | std::uint32_t(frozen) << 24 | std::uint32_t(sora) << 25 |
                        std::uint32_t(bar) << 26 | std::uint64_t(scrollState & 0xFF) << 32 |
                        std::uint64_t(route & 0xFF) << 40 | std::uint64_t(mission & 0xFF) << 48 | std::uint64_t(ex) << 56;
    bool running = scrollState == 2 && g_frame - lastRunningLog >= kRunningLogFrames;
    if (now == last && !running) return;
    last = now;
    if (scrollState == 2) lastRunningLog = g_frame;
    if (lines++ < kMaxLines)
        Log("gummi probe: World Map door 0x%02X programs %u/%u/%u, in-field %u, menu 0x%02X, entities frozen %d, Sora "
            "actor %d, INFO bar object %d | route %u mission %u (picked %u) EX %u, scroll state %u progress %.2f "
            "distance %.1f (frame %llu)", door, ReadExe<std::uint16_t>(game::kNow + 4), ReadExe<std::uint16_t>(game::kNow + 6),
            ReadExe<std::uint16_t>(game::kNow + 8), inField, menu, frozen, sora, bar, route, mission,
            ReadExe<std::uint32_t>(kGummiMission + 4), ex, scrollState, ReadExe<float>(kScroll + 0x14),
            ReadExe<float>(kScroll + 0x18), static_cast<unsigned long long>(g_frame));
}

}  // namespace

bool FollowHostElsewhere() { return HostElsewhere(); }

bool FollowWaitsOutside() { return ClosedToUs() && HostElsewhere() && ReadExe<std::uint8_t>(game::kInField) != 0; }

bool FollowTakeOwnStory(std::uint8_t world, std::uint8_t room, bool* hostThere) {
    *hostThere = g_ownStory.hostThere;
    const bool own = g_ownStory.valid && g_ownStory.world == world && g_ownStory.room == room;
    g_ownStory.valid = false;
    return own;
}

bool FollowAheadOfHost() {
    if (HostAtSkip() && HostElsewhere()) g_skipAhead = true;
    return g_skipAhead;
}

void FollowHostSkipped(bool ofHost) {
    if (!g_follow) return;
    bool opening = g_frame >= g_skipUntil;
    g_skipUntil = g_frame + kSkipWindowFrames;
    if (ofHost && !HostElsewhere()) {  // both in the scene's room; a catch-up skip of ours runs in another one
        g_skipFrom = OurRoom();
        g_skipFromUntil = g_frame + kAheadFrames;
        g_skipAhead = false;
    }
    if (opening) {
        g_skipLoaded = false;
        Log("follow: the host skipped a cutscene: our own moves pass the door lock until we're in its room");
    }
    // A move refused just before (our scene ended first) goes now. Not a same-room hold (TODO 5.23): after a skip
    // either game may start its load first, so it still waits for the host's load of the room.
    if (g_refused.valid && g_refused.sameRoom) {
        Log("follow: the host skipped; our held move into 0x%02X/0x%02X still waits for its load of the room",
            g_refused.p.world, g_refused.p.room);
    } else if (g_refused.valid && !MoveOnItsWay()) {
        // Through the replay: it waits for an open menu of ours (F660), as at the host's load.
        Log("follow: our refused move to world 0x%02X room 0x%02X goes now (the host skipped)", g_refused.p.world,
            g_refused.p.room);
        ReplayRefusedMove(g_refused.p.world, g_refused.p.room, true);
    }
}

void FollowInit(bool host) {
    g_sceneLog = EnvInt("KH2COOP_SCENE_LOG", 1) == 1;
    auto target = reinterpret_cast<const void*>(ExeBase() + kRequestTransition);
    bool bytesOk = std::memcmp(target, kRequestTransitionBytes, sizeof(kRequestTransitionBytes)) == 0;
    if (host || EnvInt("KH2COOP_FOLLOW", 1) != 1) {
        Log("follow: %s", host ? "host: the friend's game follows us" : "off");
        // Research log only: the hook passes every request through (no door lock here).
        if (g_sceneLog && bytesOk &&
            !HookFunction(kRequestTransition, kRequestTransitionBytes, sizeof(kRequestTransitionBytes),
                          reinterpret_cast<void*>(HookRequestTransition), reinterpret_cast<void**>(&g_request),
                          "RequestTransition (scene log)"))
            g_sceneLog = false;
        return;
    }
    if (!bytesOk) {
        Log("follow: RequestTransition bytes differ (different game build?); room following OFF");
        return;
    }
    g_lockDoors = EnvInt("KH2COOP_LOCK_DOORS", 1) == 1;
    if (!g_lockDoors || !HookFunction(kRequestTransition, kRequestTransitionBytes, sizeof(kRequestTransitionBytes),
                                      reinterpret_cast<void*>(HookRequestTransition),
                                      reinterpret_cast<void**>(&g_request), "RequestTransition (door lock)")) {
        g_lockDoors = false;
        g_request = reinterpret_cast<PFN_RequestTransition>(ExeBase() + kRequestTransition);
    }
    g_follow = true;
    Log("follow: on: this game loads the host's room when the host changes rooms; door lock %s",
        g_lockDoors ? "on (only the host's room can be loaded)" : "off");
}

void FollowOnHostLocation(std::uint8_t world, std::uint8_t room, std::uint8_t door, const std::uint16_t programs[3],
                          bool hasActor, std::uint8_t state) {
    if (!g_follow) return;
    g_hostSeenFrame = g_frame;
    g_hostClosed = (state & kRoomClosed) != 0;
    g_hostFree = (state & kRoomFree) != 0;
    if (world != g_hostWorld || room != g_hostRoom || hasActor != g_hostHasActor ||
        std::memcmp(programs, g_hostPrograms, sizeof(g_hostPrograms)) != 0) {
        if (world != g_hostWorld || room != g_hostRoom) TrailAdd(world, room);
        if (world != g_hostWorld || room != g_hostRoom ||
            std::memcmp(programs, g_hostPrograms, sizeof(g_hostPrograms)) != 0)
            g_shared = g_ahead = g_owed = g_stuckOut = false;
        g_hostWorld = world;
        g_hostRoom = room;
        g_hostDoor = door;
        std::memcpy(g_hostPrograms, programs, sizeof(g_hostPrograms));
        g_hostHasActor = hasActor;
        g_hostSince = g_frame;
        g_givenUp = false;
        ReplayRefusedMove(world, room, false);
    }
}

const char* FollowNotSafeNow() {
    const char* why = NotSafeReason();
    if (!why && ReadExe<std::int32_t>(game::kSceneState) == 3) why = "in a cutscene";
    if (!why && MoveOnItsWay()) why = "another room change is on its way";
    return why;
}

// Reloads the room we're in (same door and programs) when that's safe: in the field, no menu, no
// cutscene, no fight. False (why says why) otherwise. Works on both PCs (link_watch.cpp: Donald and
// Goofy back at once after the other game is gone).
bool FollowReloadRoom(const char** why, bool fresh) {
    // Fights and boss fights reload too (your pick, two-PC test session 27: the fight starts over with the
    // party complete rather than going on one companion short).
    *why = FollowNotSafeNow();  // never two requests (g_asked)
    if (*why) return false;
    LocationPacket p = OurRoom();
    if (fresh) p.map = p.btl = p.evt = 0xFFFF;
    auto request = g_request ? g_request : reinterpret_cast<PFN_RequestTransition>(ExeBase() + kRequestTransition);
    g_asked = {p.world, p.room, g_frame, true};
    request(&p, 1, 0, 0, 0);
    Log("follow: reloading our room 0x%02X/0x%02X (door 0x%02X, programs %u/%u/%u)", p.world, p.room, p.door, p.map,
        p.btl, p.evt);
    return true;
}

// Debug command (tools/debug_cmd.py double, TODO 6.10): asks for our room twice in one frame through the game's
// own entry point, the way two of the game's scripts would. Without the guard in HookRequestTransition the game
// crashes (exe+0x39DA55); with it the second one is dropped.
void FollowDebugDoubleRequest() {
    if (!g_request) {
        Log("follow: debug double request: RequestTransition isn't hooked in this game (SCENE_LOG=0?); not done");
        return;
    }
    const char* why = NotSafeReason();
    if (!why && MoveOnItsWay()) why = "a room change is on its way";
    if (why) {
        Log("follow: debug double request: not now (%s)", why);
        return;
    }
    LocationPacket p = OurRoom();
    auto entry = reinterpret_cast<PFN_RequestTransition>(ExeBase() + kRequestTransition);
    Log("follow: debug double request: asking for our room 0x%02X/0x%02X twice in one frame", p.world, p.room);
    entry(&p, 1, 0, 0, 0);
    entry(&p, 1, 0, 0, 0);
}

void FollowDebugWarp(std::uint8_t world, std::uint8_t room, std::uint8_t door, std::uint16_t map, std::uint16_t btl,
                     std::uint16_t evt, std::uint8_t kind) {
    g_debugWarp = {};
    g_debugWarp.world = world;
    g_debugWarp.room = room;
    g_debugWarp.door = door;
    g_debugWarp.map = map;
    g_debugWarp.btl = btl;
    g_debugWarp.evt = evt;
    g_debugWarpKind = kind;
    g_debugWarpPending = true;
    g_debugWarpFrame = g_frame;
    Log("follow: debug warp to world 0x%02X room 0x%02X door 0x%02X programs %u/%u/%u: as soon as it's safe%s", world,
        room, door, map, btl, evt, g_follow ? " (friend side: following the host takes us back to its room)" : "");
}

bool FollowOwesReload() { return g_owed; }

bool FollowRoomChangeStarting() { return MoveOnItsWay(); }

void FollowHoldRoomChanges(bool hold) {
    if (hold == g_hold) return;
    g_hold = hold;
    if (hold)
        Log("follow: no room change may start until we've left for the title screen");
    else
        Log("follow: room changes allowed again (%u held)", g_held);
    g_held = 0;
}

// Load barrier (load_barrier.cpp): the host has just started loading this room. Load it now instead
// of waiting for the host to settle there. 1 = our load of it has started or is already running,
// 2 = we're already there with the same programs, or ahead after a skip (nothing to load), 3 = a cutscene is running (its
// own move may take us there), 4 = our item window, Examine or Talk (ask again once it's gone), 0 = can't now (why).
int FollowLoadNow(std::uint8_t world, std::uint8_t room, std::uint8_t door, const std::uint16_t programs[3],
                  std::uint8_t kind, const char** why) {
    // One we couldn't follow (a shop open) and haven't loaded anything since: its kind stays owed through a plain door.
    g_hostKind = {world, room, static_cast<std::uint8_t>(kind || g_hostKind.loaded ? kind : g_hostKind.kind)};
    *why = nullptr;
    if (!g_follow) {
        *why = "room following is off";
        return 0;
    }
    const bool skipAhead = FollowAheadOfHost();  // by the host's place before this load
    // The host's destination counts as the host's room from now on (door lock, settle timer).
    if (world != g_hostWorld || room != g_hostRoom) TrailAdd(world, room);
    g_hostSeenFrame = g_frame;
    g_hostWorld = world;
    g_hostRoom = room;
    g_hostDoor = door;
    std::memcpy(g_hostPrograms, programs, sizeof(g_hostPrograms));
    g_hostSince = g_frame;
    g_givenUp = g_hostClosed = g_stuckOut = false;  // its load is the start both make together
    const bool ahead = g_ahead;
    g_ahead = false;
    if (ReplayRefusedMove(world, room, true)) return g_hostKind = {}, 1;  // our own event's move to the same room, a moment ago
    std::uint8_t ourWorld = ReadExe<std::uint8_t>(game::kNow), ourRoom = ReadExe<std::uint8_t>(game::kNow + 1);
    bool sameRoom = world == ourWorld && room == ourRoom;
    if (ReadExe<std::uint8_t>(game::kInField) == 0) {
        // Already loading: fine if it's the same room (an event's own move, Continue), else not now.
        if (sameRoom) return 1;
        *why = "our game is loading another room";
        return 0;
    }
    if (MoveOnItsWay()) {  // never stack a second request on one whose load hasn't started (see g_asked)
        if (g_asked.world == world && g_asked.room == room) return 1;  // the kind: see FollowFrame's arrival
        *why = "another room change is on its way";
        return 0;
    }
    if (g_pending) {
        *why = "a follow request is still running";
        return 0;
    }
    if (skipAhead) {
        Log("follow: we're through the skipped scene before the host: its load of 0x%02X/0x%02X (programs %u/%u/%u) doesn't "
            "move us (TODO 1.452)", world, room, programs[0], programs[1], programs[2]);
        return g_hostKind = {}, 2;
    }
    if (sameRoom && (programs[0] == 0xFFFF || !OurProgramsDiffer())) {
        if (!g_owed && (!g_shared || ahead || world == game::kWorldMap)) return g_hostKind = {}, 2;
        if (!g_owed)
            Log("follow: the host starts 0x%02X/0x%02X over (programs %u/%u/%u) and was in it with us: ours is a try "
                "behind until it loads too (TODO 1.214)", world, room, programs[0], programs[1], programs[2]);
        g_owed = true;
        if (GameOverSyncPausePick()) {
            *why = "the host's pick runs first";
            return 4;
        }
    }
    if ((*why = NotSafeReason()) != nullptr) {
        // Both groups frozen: a scene. Bit 0 alone: our Examine or Talk (F698), which takes us nowhere (TODO 1.450).
        const std::uint32_t frozen = ReadExe<std::uint32_t>(kFrozenGroups);
        return frozen & 2 ? 3 : frozen || *why == kItemWindowReason || g_owed ? 4 : 0;
    }
    LocationPacket p {};
    p.world = world;
    p.room = room;
    p.door = door;
    p.map = programs[0];
    p.btl = programs[1];
    p.evt = programs[2];
    const int asked = TakeHostKind(world, room);
    Log("follow: the host started loading world 0x%02X room 0x%02X (door 0x%02X, programs %u/%u/%u): loading it now (kind %d, the "
        "host's %u)", world, room, door, p.map, p.btl, p.evt, asked, kind);
    Request(&p, 1, 0, 0, asked);
    g_pending = true;
    g_pendingLoading = false;
    g_pendingWorld = world;
    g_pendingRoom = room;
    std::memcpy(g_pendingPrograms, programs, sizeof(g_pendingPrograms));
    g_pendingFrame = g_frame;
    return 1;
}

void FollowFrame() {
    // On both PCs: the one-request-at-a-time guard (g_asked) works on the host too.
    ++g_frame;
    if (ReadExe<std::uint8_t>(game::kInField) == 0) {
        g_asked.valid = false;  // the asked-for load has started
        g_skipLoaded = true;
        if (g_refused.valid && g_refused.shortWait) g_refused.valid = false;  // TODO 1.310: a load replaced it
        g_shared = g_owed = false;
        g_hostKind.loaded = true;
    } else if (g_hostKind.loaded && ReadExe<std::uint8_t>(game::kNow) == g_hostKind.world &&
               ReadExe<std::uint8_t>(game::kNow + 1) == g_hostKind.room &&
               (g_hostPrograms[0] == 0xFFFF || !OurProgramsDiffer())) {  // another version of the room: we follow once more
        g_hostKind = {};
    }
    DebugWarpFrame();
    GummiProbe();
    if (!g_follow) return;
    OutOfThePit();
    if (std::uint8_t menu = 0; g_replayLater.valid && ReadAny(ExeBase() + game::kOpenMenu, &menu) && menu == 0xFF) {
        // Our menu has closed: one try (a menu still closing notes it again), and only for the request it was noted
        // for, in the field.
        auto later = g_replayLater;
        g_replayLater.valid = false;
        if (g_refused.valid && g_refused.frame == later.refusedFrame && ReadExe<std::uint8_t>(game::kInField) != 0)
            ReplayRefusedMove(later.world, later.room, later.hostLoads);
    }
    // TODO 1.310: our held move into this room again goes once the short wait is over (the host's version didn't come).
    // Not under our menu (the party window after a fight, F660) nor while a replay waits for one (g_replayLater).
    if (std::uint8_t menu = 0; g_refused.valid && g_refused.shortWait && g_frame - g_refused.frame > kShortWaitFrames &&
        ReadExe<std::uint8_t>(game::kInField) != 0 && !MoveOnItsWay() && !g_replayLater.valid &&
        ReadAny(ExeBase() + game::kOpenMenu, &menu) && menu == 0xFF) {
        g_refused.valid = false;
        LocationPacket q = g_refused.p;
        TakeHostPrograms(q);  // the host's only if they differ from ours now
        Log("follow: no host's version of 0x%02X/0x%02X in %llu frames: our held move goes now (programs %u/%u/%u, "
            "TODO 1.310)", q.world, q.room, static_cast<unsigned long long>(kShortWaitFrames), q.map, q.btl, q.evt);
        Request(&q, g_refused.fade, g_refused.mode, g_refused.flag, g_refused.extra);
    }
    std::uint8_t world = ReadExe<std::uint8_t>(game::kNow), room = ReadExe<std::uint8_t>(game::kNow + 1);
    if (LinkLost())
        g_shared = g_skipAhead = false;
    else if (ReadExe<std::uint8_t>(game::kInField) != 0 && g_frame - g_hostSeenFrame < 120 && g_hostWorld == world &&
             g_hostRoom == room && !OurProgramsDiffer() && g_frame - g_hostSince > kSharedFrames)
        g_shared = true;
    // Only after a load: when the skip arrives we're often in the host's room already, in the scene
    // whose chain is about to move us.
    if (g_frame < g_skipUntil && g_skipLoaded && ReadExe<std::uint8_t>(game::kInField) != 0 && world == g_hostWorld &&
        room == g_hostRoom && !OurProgramsDiffer()) {
        g_skipUntil = 0;
        Log("follow: in the host's room after its skip: door lock back on");
    }
    if (g_trailCount > 0 && ReadExe<std::uint8_t>(game::kInField) != 0) {  // host trail: drop the rooms we've reached
        if (world == g_hostWorld && room == g_hostRoom)
            g_trailCount = 0;
        else if (int i = TrailIndex(world, room); i >= 0)
            TrailDropThrough(i);
    }
    LeaveIfStuck(world, room);
    // A held same-room move (TODO 5.23) goes once link watch counts the host as gone (3 s, 'Connection lost'):
    // not on 2 s gaps, which happen in play and, released, bring the replay back. Not on !HostPresent() either:
    // that is also true during every host load. Through ReplayRefusedMove so a held move we've left, or whose
    // scene stopped waiting, expires instead.
    if (g_refused.valid && g_refused.sameRoom && LinkLost()) {
        Log("follow: the host's game is gone: our held move goes now if our scene still waits for it");
        ReplayRefusedMove(g_refused.fromWorld, g_refused.fromRoom, true);
    }
    // TODO 1.457: our scene's move into a room the host is past already, one it went through or skipped into while we heard
    // nothing: no word of it comes any more, and the refusal kept our screen black. The host is out of our room, so the
    // move goes, and we follow the host from there.
    if (g_refused.valid && !g_refused.sameRoom && !g_refused.free && g_frame - g_refused.frame > kRefusedKeepFrames &&
        !g_skipAhead && (ReadExe<std::uint32_t>(kFrozenGroups) & 2) && HostPresent() && g_frame - g_hostSince >= 30 &&
        HostElsewhere()) {
        static std::uint64_t said = 0;
        if (said != g_refused.frame) {
            said = g_refused.frame;
            Log("follow: our scene still waits for its move to 0x%02X/0x%02X and the host is in 0x%02X/0x%02X: it goes now "
                "(TODO 1.457)", g_refused.p.world, g_refused.p.room, g_hostWorld, g_hostRoom);
        }
        ReplayRefusedMove(g_refused.p.world, g_refused.p.room, true);
    }

    if (g_pending) {
        // A same-room reload starts in the room we're already in: count the
        // arrival only once the load has begun (in-field 0) and finished.
        if (ReadExe<std::uint8_t>(game::kInField) == 0) g_pendingLoading = true;
        if (g_pendingLoading && world == g_pendingWorld && room == g_pendingRoom && ReadExe<std::uint8_t>(game::kInField) != 0) {
            std::uint16_t now[3];
            for (int i = 0; i < 3; ++i) now[i] = ReadExe<std::uint16_t>(game::kNow + 4 + 2 * i);
            Log("follow: arrived in world 0x%02X room 0x%02X, programs map %u btl %u evt %u (%llu frames after the "
                "request)", world, room, now[0], now[1], now[2],
                static_cast<unsigned long long>(g_frame - g_pendingFrame));
            if (std::memcmp(now, g_pendingPrograms, sizeof(now)) != 0) {
                Log("follow: our game loaded other programs than the host's (map %u btl %u evt %u); not retrying "
                    "until the host moves", g_pendingPrograms[0], g_pendingPrograms[1], g_pendingPrograms[2]);
                g_givenUp = true;
            }
            g_pending = false;
        } else if (g_frame - g_pendingFrame > 900) {  // 15 s
            Log("follow: request for world 0x%02X room 0x%02X timed out (now 0x%02X/0x%02X); will retry",
                g_pendingWorld, g_pendingRoom, world, room);
            g_pending = false;
        }
        return;
    }

    // Host settled (has an actor, same room for 0.5 s) in a room, or a version
    // of our room (other programs), that isn't ours? Only a host that is still sending: its last
    // room is no reason to move once its game is gone (TODO 6.1a: the friend was loaded back into
    // the Bailey fight 80 s after the host closed its game).
    if (!HostPresent() || g_frame - g_hostSince < 30) return;
    bool sameRoom = g_hostWorld == world && g_hostRoom == room;
    if (!HostAtSkip()) g_skipAhead = false, g_skipFromUntil = 0;  // it has settled elsewhere: the skip is over
    if (sameRoom && !g_owed && (g_givenUp || g_hostPrograms[0] == 0xFFFF || !OurProgramsDiffer())) return;
    if (ClosedToUs()) {
        static std::uint64_t said = 0;
        if (said != g_hostSince)
            Log("follow: the host's fight in 0x%02X/0x%02X started without us: we wait in 0x%02X/0x%02X until it is over "
                "(TODO 1.493)", g_hostWorld, g_hostRoom, world, room);
        said = g_hostSince;
        return;
    }
    if (g_owed && GameOverSyncPausePick()) return;  // the game's own Retry loads it
    if (FollowAheadOfHost()) return;  // going back would play the skipped scene again (TODO 1.452)
    if (MoveOnItsWay()) return;  // our game's own room change: let its load start first
    if (const char* why = NotSafeReason()) {
        if (g_frame - g_lastBlockLog > 300) {
            Log("follow: host is in 0x%02X/0x%02X (programs %u/%u/%u), waiting: %s", g_hostWorld, g_hostRoom,
                g_hostPrograms[0], g_hostPrograms[1], g_hostPrograms[2], why);
            g_lastBlockLog = g_frame;
        }
        return;
    }
    LocationPacket p {};
    p.world = g_hostWorld;
    p.room = g_hostRoom;
    p.door = g_hostDoor;
    p.map = g_hostPrograms[0];
    p.btl = g_hostPrograms[1];
    p.evt = g_hostPrograms[2];
    Log("follow: host is in world 0x%02X room 0x%02X (door 0x%02X, programs map %u btl %u evt %u); we are in "
        "0x%02X/0x%02X (programs %u/%u/%u) -> loading it", p.world, p.room, p.door, p.map, p.btl, p.evt, world, room,
        ReadExe<std::uint16_t>(game::kNow + 4), ReadExe<std::uint16_t>(game::kNow + 6), ReadExe<std::uint16_t>(game::kNow + 8));
    Request(&p, 1, 0, 0, TakeHostKind(p.world, p.room));
    g_pending = true;
    g_pendingLoading = false;
    g_pendingWorld = p.world;
    g_pendingRoom = p.room;
    std::memcpy(g_pendingPrograms, g_hostPrograms, sizeof(g_pendingPrograms));
    g_pendingFrame = g_frame;
}

std::uint8_t FollowTakeAskedKind(std::uint8_t world, std::uint8_t room) {
    const int kind = g_asked.world == world && g_asked.room == room ? g_asked.kind : 0;
    g_asked.kind = 0;
    return static_cast<std::uint8_t>(kind);
}

}  // namespace kh2coop
