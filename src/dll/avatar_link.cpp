#include "avatar_link.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
#include <share.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "common.hpp"
#include "crown.hpp"
#include "cutscene_twin.hpp"
#include "diag_hud.hpp"
#include "downed.hpp"
#include "game.hpp"
#include "liveness.hpp"
#include "mickey_sync.hpp"
#include "party_hud.hpp"
#include "follow.hpp"
#include "gummi_flight.hpp"
#include "gummi_menu.hpp"
#include "companion_heal.hpp"
#include "event_block.hpp"
#include "fx_pool.hpp"
#include "game_over.hpp"
#include "gear_share.hpp"
#include "load_barrier.hpp"
#include "motion_mirror.hpp"
#include "scene_sync.hpp"
#include "skip_sync.hpp"
#include "link_menu.hpp"
#include "link_watch.hpp"
#include "solo_copy.hpp"
#include "pause_sync.hpp"
#include "grab_sync.hpp"
#include "copy_blade.hpp"
#include "peer_sora.hpp"
#include "crowd_sync.hpp"
#include "limit_sync.hpp"
#include "companion_sync.hpp"
#include "mission_sync.hpp"
#include "story_sync.hpp"
#include "shared_move.hpp"
#include "reaction_sync.hpp"
#include "world_mirror.hpp"
#include "world_sync.hpp"
#include "puppet.hpp"
#include "spawn_step.hpp"
#include "form_look.hpp"
#include "spawn_sync.hpp"
#include "stand_in.hpp"
#include "summon_sync.hpp"
#include "world_census.hpp"
#include "steam_link.hpp"
#include "link_key.hpp"
#include "reliable.hpp"

namespace kh2coop {
namespace {

bool g_isHost = false;  // our role (AvatarLinkIsHost), known from AvatarLinkLockRole
bool g_setUp = false;   // PEER is set and valid: co-op can start (AvatarLinkInit)
bool g_locked = false;  // the role is set until the game closes (TODO 7.6)

// Verified addresses: see VERIFIED_OFFSETS.md.

constexpr std::uint32_t kMagic = 0x4132484B;     // "KH2A"
constexpr std::uint32_t kHitMagic = 0x4832484B;  // "KH2H"
constexpr std::uint32_t kHealMagic = 0x5232484B;  // "KH2R": a heal for the peer's player (HitPacket layout)
constexpr std::uint32_t kWorldMagic = 0x5732484B;  // "KH2W" (world_sync.cpp)
constexpr std::uint32_t kFeaturesMagic = 0x4632484B;  // "KH2F": which co-op features this PC has on
constexpr std::uint32_t kPingMagic = 0x5132484B;  // "KH2Q": a ping (kind 0) and its answer (kind 1), for the round trip
constexpr std::uint32_t kCmdMagic = 0x7632484B;  // "KH2v": test command v2 with a reply (TODO 2.1, tools/kh2cmd.py)
constexpr std::uint32_t kDebugMagic = 0x4432484B;  // "KH2D": a test command (tools/debug_cmd.py)
constexpr std::uint32_t kRelMagic = 0x2632484B;  // "KH2&": a reliable message (reliable.hpp) around another packet

// Feature handshake: both PCs must run with the same features, or the game
// behaves half-synced (two-PC test 23:27: the friend's kh2coop.ini lacked
// WORLD_SYNC/PAUSE_SYNC, so Goofy and enemies weren't mirrored there). Each
// side announces its settings every 2 s; a difference is logged plainly. The fallbacks are the defaults of the
// settings themselves (since 2026-10-14 the co-op modes in use: start_host.bat and the friend package set them too).
struct Feature {
    const char* setting;
    int fallback;
};
constexpr Feature kFeatures[] = {
    {"KH2COOP_WORLD_SYNC", 1}, {"KH2COOP_PAUSE_SYNC", 1}, {"KH2COOP_COPY_AGGRO", 1},
    {"KH2COOP_PUPPET", 1},     {"KH2COOP_FORWARD_HITS", 1},
    {"KH2COOP_SPAWN_SYNC", 1}, {"KH2COOP_DOWNED", 1},     {"KH2COOP_GAMEOVER_SYNC", 1},
    {"KH2COOP_AI_NEAREST_PLAYER", 1}, {"KH2COOP_LOAD_BARRIER", 1}, {"KH2COOP_DOWNED_STAY", 1},
    {"KH2COOP_SCENE_SYNC", 1}, {"KH2COOP_SKIP_SYNC", 1},
    {"KH2COOP_MIRROR_MOTIONS", 1}, {"KH2COOP_MISSION_SYNC", 1}, {"KH2COOP_MICKEY_SYNC", 1},
    {"KH2COOP_STORY_SYNC", 1}, {"KH2COOP_COPY_BLADE", 1}, {"KH2COOP_PEER_SORA", 1}, {"KH2COOP_COPY_SHEET", 1},
    {"KH2COOP_LIMIT_FX_SCRIPT", 0}, {"KH2COOP_FORM_FX_SHOTS", 0}, {"KH2COOP_LIMIT_FX_MOVES", 0},
    {"KH2COOP_NO_ENEMY_LIMIT", 0}, {"KH2COOP_DIRECT_COPY", 0}, {"KH2COOP_GUMMI_SHIP_TEST", 0},
};
#pragma pack(push, 1)
struct FeaturesPacket {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t bits;
    std::uint32_t moves;  // cutscene_moves.txt (TODO 5.42)
};
#pragma pack(pop)
int g_rttMs = -1;  // the last ping's round trip
float g_rttLow = -1.0f;  // its low line: drops at once, rises 5 % a ping (PredictAhead: the fastest trip, steady)
constexpr int kTripPings = 9;  // AvatarLinkTripMs: the middle one of these; a room load's long frames stretch single pings
constexpr std::uint32_t kTripFreshMs = 3000, kTripMaxMs = 250;
int g_trips[kTripPings] = {};  // the last round trips
int g_tripCount = 0;           // since the last silence
std::uint32_t g_tripAt = 0;    // our clock at the last one
struct PingPacket {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint8_t kind;        // 0 ping, 1 the answer
    std::uint32_t senderMs;   // the pinging PC's clock, sent back as it came
};
std::uint32_t g_featureBits = 0;
std::uint32_t g_peerFeatureBits = 0xFFFFFFFF;  // unknown until the first announcement
constexpr std::uint16_t kVersion = 21;  // v21: the room we wait for and our role (TODO 1.493, 6.20); v20: our game's run (g_run); v19: over UDP every packet is signed (link_key.hpp); v18: a hit names the friend's last RC press run before it; v17: our Sora's action id; v16: our Drive gauge; v15: our ride relative to our Sora; v14: our Sora's motion variant; v13: our turn mode and angles; v12: our MP; v11: our held buttons; v10: our held Sora's 1/113 answer; v9: our held Sora's movement; v8: the gauge's hit events; v7: the motion's blend; v2: build id + sender clock; v3: room programs; v4: body + form; v5: reliable; v6: ordered streams

// Both PCs must run the same DLL; packets from another build are ignored.
// Fallback only: the compile time changes only when this file is recompiled (TODO 8.6).
constexpr std::uint32_t CompileTimeId() {
    const char* s = __DATE__ " " __TIME__;
    std::uint32_t h = 2166136261u;
    for (; *s; ++s) h = (h ^ static_cast<std::uint8_t>(*s)) * 16777619u;
    return h;
}

// The build ID: the first 4 bytes of this DLL file's SHA-256, so any change to the DLL changes it (TODO 8.6). The hash
// also names its symbols (tools/deploy.py) and stands in the package's INSTALL.txt.
std::uint32_t FileBuildId() {
    HMODULE self = nullptr;
    wchar_t path[MAX_PATH];
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&FileBuildId), &self);
    DWORD len = self ? GetModuleFileNameW(self, path, MAX_PATH) : 0;
    std::FILE* f = (len && len < MAX_PATH) ? _wfsopen(path, L"rb", _SH_DENYNO) : nullptr;  // the loader holds it open
    std::vector<unsigned char> bytes;
    if (f) {
        unsigned char chunk[65536];
        for (std::size_t n; (n = std::fread(chunk, 1, sizeof(chunk), f)) > 0;) bytes.insert(bytes.end(), chunk, chunk + n);
        std::fclose(f);
    }
    UCHAR d[32];
    if (bytes.empty() || !BCRYPT_SUCCESS(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, bytes.data(),
                                                    static_cast<ULONG>(bytes.size()), d, sizeof(d)))) {
        Log("avatar link: cannot hash kh2coop.dll; the build ID falls back to the compile time");
        return CompileTimeId();
    }
    Log("avatar link: kh2coop.dll sha256 %02x%02x%02x%02x%02x%02x...", d[0], d[1], d[2],
        d[3], d[4], d[5]);
    return (std::uint32_t{d[0]} << 24) | (std::uint32_t{d[1]} << 16) | (std::uint32_t{d[2]} << 8) | d[3];
}
std::uint32_t g_build = 0;  // set once by AvatarLinkInit, before the link opens

// kOtherBank: the motion id is from another file's set (see kActorMotionBank), so the same id in
// Sora's own set is a different motion (Bushido's 252/253 vs our rescue motions).
enum : std::uint8_t {
    kHasActor = 1, kAirborne = 2, kDowned = 4, kOtherBank = 8, kGettingUp = 16, kCaptured = 32,
    kSteer = 64,  // `move` is set: a host's script holds our Sora (TODO 1.264)
    kTutorial = 128  // a minigame's how-to screen (pause_sync.cpp, TODO 1.274) or a tutorial window (1.425) is open
};

#pragma pack(push, 1)
struct AvatarPacket {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t seq;
    std::uint32_t run;       // g_run: another number = the other game was started again (TODO 1.471)
    std::uint32_t senderMs;  // sender's clock (NowMs stepped by its game's frame step: FrameClock), whole ms ...
    std::uint8_t senderSub;  // ... and 256ths of a ms past it
    std::uint8_t world, room, door, flags;
    float pos[3];
    float angle;
    std::uint32_t motion;
    float motionTime;
    std::int32_t hp, maxHp;
    std::int32_t mp, maxMp;     // our Sora's MP (its sheet +0x180 / +0x184, F38)
    std::uint16_t programs[3];  // the room's loaded map/btl/evt programs (event and boss versions of a room differ)
    std::uint16_t body;         // object id of our player body (0x54 Sora, 0x602 the die; stand_in.cpp)
    std::uint8_t form;          // the form byte game::kFormByte (Drive Forms; stays 0 for the die)
    std::uint8_t motionBlend;   // the blend, in frames, the game passed when our Sora went into `motion` (TODO 1.56)
    std::uint8_t hudHit;        // the hit events our own gauge played (party_hud.cpp's hit byte; TODO 3.18)
    std::uint8_t motionVariant; // the variant (0-3) of `motion` our Sora plays, 0xFF unknown (TODO 1.309)
    std::uint8_t ride;          // TODO 1.312: bit 0 our Sora rides, bit 1 both turn by three angles (PeerPose's ride);
                                // bit 2: nothing hits our Sora now (game::kActorStar: a roll; TODO 1.512)
    float rideRel[12];          // ... our ride's rotation (rows 0-8) and place (9-11) in our Sora's frame
    float rideTurn[3];          // ... its turn minus our Sora's (the rails)
    std::int32_t rideMotion;    // ... its motion
    float move[4];              // kSteer: our Sora's movement vector (game::kActorMove), from our stick and camera
    float stick[4];             // kSteer: our 1/113 answer for our Sora (game::kGetMovement), all 0 = the stick at rest
    std::uint64_t buttons;      // our pad 0's held buttons (game::kPad0), for a host script on our copy (0/80, 0/81)
    float turn[3];              // euler: our body's turn as three angles x, y, z (game::kActorRotVec; the rails)
    std::uint8_t euler;         // our body's turn mode has game::kFlagTurnEuler
    std::uint8_t drive[game::kSheetDriveBytes];  // our own gauge's Drive bytes (PartyHudOwnDrive; TODO 3.24)
    std::uint8_t action;        // our Sora's action id (GrabSyncActionId: 0xA the carpet), 0xFF unknown (TODO 1.373)
    std::uint8_t roomState;     // LoadBarrierRoomState (TODO 1.493)
    std::uint8_t host;          // 1 = the sender is the Host: two of a kind don't play together (SameRole, TODO 6.20)
    std::uint32_t ackEpoch, ackBase, ackBits;  // our reliable receiver's confirmation (reliable::Ack)
};
static_assert(sizeof(PeerPose::drive) == sizeof(AvatarPacket::drive), "the pose's Drive bytes are the packet's");
// A reliable message: this header, then the other packet as it would go alone (AvatarLinkSendReliable).
struct ReliableHeader {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t epoch, seq, oldest;  // reliable::Sender's run, this message's number, its oldest still sent
    std::uint32_t prev;                // the one before it in its stream, handed over first (0 = none)
    std::uint32_t to;                  // the run of the other game it is for (AvatarPacket's run), 0 = not heard yet
};
struct HitPacket {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t hitId;
    std::int32_t damage;
    std::int32_t react;
    std::int32_t info;  // a hit's details for the receiver's own rules (puppet.cpp OurHitRules); a heal's item (puppet.cpp)
    HitShape shape;     // for the receiver's reaction (puppet.cpp); zero for heals
    std::uint32_t mark; // a hit: the friend's last RC press the host's game ran before it (ReactionSyncHitMark)
};
#pragma pack(pop)

// Reliable messages (reliable.hpp): sent again until the pose packets confirm them; given up after 10 s (the link
// is gone by then: link_watch.cpp).
reliable::Sender g_relSend;
reliable::Receiver g_relRecv;
reliable::Orderer g_relOrder;  // a stream's message waits here for the one before it (at most kRelGiveUpMs)
constexpr std::uint32_t kRelGiveUpMs = 10000;
// An unconfirmed message goes again every 50 ms (3 frames), so a lost one costs ~50 ms, as the old blind repeats did;
// that's ~RTT / 50 copies each (~10 at 600 ms), a few KB/s. A wait of one round trip (06b6a77, reverted, your pick
// 2026-11-05) cut copies ~10x but made each loss cost a round trip: RC presses given up, an ordered stream held.
constexpr std::uint32_t kRelResendMs = 50;
// Past this round trip our own queue is what's late (the 1000 Heartless: 2 s, TODO 1.569) and the resends kept it full:
// those after a message's first one then wait half the round trip.
constexpr int kRelJammedMs = 400;
// Resends after a message's first one share 48 KB/s (your pick 2026-11-30, TODO 1.351): a full window of big messages
// was resent at ~2.6 MB/s in the MCP fight, ten times what Steam sends (L2181), and every packet queued 2 s behind it.
// Normal play never reaches it (two-PC logs: upload p99 129 KB/s); reliable_test measures where it binds.
constexpr std::uint32_t kRelBudget = 48000;
constexpr std::uint32_t kRelOwnBudget = 16000;  // messages with their own give-up (RC presses, motion batches): their own share
DWORD g_frameThread = 0;  // AvatarLinkFrame's: the sender has no lock, so pushes must come from it

std::uint32_t NewEpoch() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (static_cast<std::uint32_t>(t.QuadPart) ^ (GetCurrentProcessId() << 16)) | 1;
}
// This run of our game, never 0. Not g_relSend's epoch: that one also starts anew when the OTHER game restarts.
const std::uint32_t g_run = NewEpoch();

SOCKET g_socket = INVALID_SOCKET;
sockaddr_in g_peer {};         // UDP: where we send
sockaddr_in g_from {};         // ... and where the peer's packets come from: a Host with two network cards (cable and
                               // Wi-Fi) can answer from another address than the LOCAL_IP we send to
bool g_peerKnown = false;      // false while a host waits to learn the friend's address
bool g_learnPeer = false;      // KH2COOP_PEER=auto: take the address of whoever proves it has our join code (OnHello)
link_key::Session g_key;       // UDP only: who may talk to us, by the join code
bool g_noCode = false;         // no JOIN_CODE (or a too short one) for a link other PCs can reach: nobody can join
std::uint32_t g_refused = 0;       // packets that weren't our peer's: another address, unsigned, changed or sent again
std::uint32_t g_wrongCodeMs = 0;  // the last Hello signed with another code, for the F3 panel (0 = none)
std::uint32_t g_sameRoleMs = 0;   // the last word from a game with our own role, all of it ignored (0 = none; TODO 6.20)
constexpr std::uint32_t kPeerSilentMs = 10000;  // a friend this quiet gives up its place, as over Steam (steam_link.cpp)
std::uint32_t g_hitSendId = 0;
std::uint32_t g_sendSeq = 0;
std::uint64_t g_frames = 0;
bool g_warnedBuild = false;
// The last packet from a peer on another build (all ignored), for the F3 panel (your idea, 2026-11-11).
bool g_otherSeen = false;
std::uint16_t g_otherVersion = 0;
std::uint32_t g_otherBuild = 0, g_otherBuildMs = 0;
bool g_debug = false;  // KH2COOP_DEBUG=1: accept test commands from this PC (tools/debug_cmd.py)
bool g_steam = false;  // PEER=steam...: packets go over Steam (steam_link.cpp) instead of the UDP socket

bool LinkUp() { return g_socket != INVALID_SOCKET || g_steam; }
bool PeerKnown() { return g_steam ? SteamLinkHasPeer() : g_key.Ready(); }

// Test command v2 (TODO 2.1): {u32 "KH2v", u32 seq, text} from this PC; the answer is one packet per line
// {u32 "KH2v", u32 seq, text} back to the sender, the last one "end <lines>". Runs on the game thread (DrainReceive).
struct CmdReply {
    sockaddr_in to;
    std::uint32_t seq;
    int lines;
};

void CmdLine(const char* text, void* ctx) {
    auto& r = *static_cast<CmdReply*>(ctx);
    char out[1400];
    int len = static_cast<int>(strnlen(text, sizeof(out) - 8));
    std::memcpy(out, &kCmdMagic, 4);
    std::memcpy(out + 4, &r.seq, 4);
    std::memcpy(out + 8, text, len);
    sendto(g_socket, out, 8 + len, 0, reinterpret_cast<const sockaddr*>(&r.to), sizeof(r.to));
    ++r.lines;
}

void DevCommand(const char* buf, int n, const sockaddr_in& from) {
    CmdReply r{from, 0, 0};
    std::memcpy(&r.seq, buf + 4, 4);
    char cmd[256] = {}, text[96];
    std::memcpy(cmd, buf + 8, (std::min)(n - 8, 255));
    std::uintptr_t addr = std::strncmp(cmd, "actor ", 6) == 0 ? std::strtoull(cmd + 6, nullptr, 16) : 0;
    if (std::strcmp(cmd, "ping") == 0) {
        auto now = reinterpret_cast<const std::uint8_t*>(ExeBase() + game::kNow);  // the exe image: always mapped
        std::snprintf(text, sizeof(text), "pong %s room %02X/%02X fps %d", AvatarLinkIsHost() ? "host" : "friend", now[0],
                      now[1], DiagHudFps());
        CmdLine(text, &r);
    } else if (std::strcmp(cmd, "actors") == 0) {
        WorldCensusInspect(0, CmdLine, &r);
    } else if (addr) {
        if (!WorldCensusInspect(addr, CmdLine, &r)) CmdLine("gone", &r);
    } else if (std::strncmp(cmd, "act ", 4) == 0) {  // act <address hex> <act name>: a boss starts that act
        char* name = nullptr;
        addr = std::strtoull(cmd + 4, &name, 16);
        while (name && *name == ' ') ++name;
        if (!addr || !name || !*name) CmdLine("error: act <address hex> <act name>", &r);
        else if (!WorldCensusInspect(addr, CmdLine, &r)) CmdLine("gone", &r);  // still in the active list: alive
        else CmdLine(SharedMoveDebugAct(addr, name), &r);
    } else if (std::strncmp(cmd, "menu", 4) == 0 && (cmd[4] == ' ' || !cmd[4])) {  // the menu lab (link_menu.cpp)
        LinkMenuDebug(cmd + 4, CmdLine, &r);
    } else if (std::strncmp(cmd, "live", 4) == 0 && (cmd[4] == ' ' || !cmd[4])) {  // the liveness registry (8.15)
        live::Debug(cmd + 4, CmdLine, &r);
    } else if (std::strncmp(cmd, "fault ", 6) == 0) {  // the crash log's test (crash_log.cpp)
        CrashLogTest(std::atoi(cmd + 6));
        CmdLine("raised", &r);
    } else {
        CmdLine("error: unknown command (ping, actors, actor <address hex>, act <address hex> <act name>, menu ..., "
                "live ..., fault <times>)", &r);
    }
    std::snprintf(text, sizeof(text), "end %d", r.lines);
    CmdLine(text, &r);
}

// Milliseconds from the high-resolution counter. GetTickCount64 ticks only
// every ~15.6 ms (one game frame), which made the copy repeat a frame about
// every 0.4 s (measured with tools/netbench.py).
std::uint32_t NowMs() {
    static const double kMsPerTick = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return 1000.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<std::uint32_t>(static_cast<std::uint64_t>(static_cast<double>(c.QuadPart) * kMsPerTick));
}

// ---- Network simulator (KH2COOP_NET_SIM=latency_ms,jitter_ms,loss_percent[,rate_KBps]) ----
// Delays and drops our outgoing packets so the one-PC test bench behaves like a real link. Off when unset. Loss may
// be a fraction (0.3). Jitter keeps the packets in order, as the two-PC links of 2026-11-29/30 did (0.00 % late);
// KH2COOP_NET_SIM_REORDER=1 gives each packet its own delay instead, so they cross (the older benches' wire).
struct SimPacket {
    std::uint32_t due;
    int len;
    char data[1400];
};
// The wire: a ring of packets in send order, made when the simulator is on. 8192 hold 5 s of a busy host's sends
// (about 600 a second in an Underdrome round; 512 held under 1 s: the late-friend bench, TODO 8.11).
std::vector<SimPacket> g_simQueue;
int g_simHead = 0, g_simCount = 0;
SimPacket& SimAt(int i) { return g_simQueue[(g_simHead + i) % g_simQueue.size()]; }
int g_simLatency = 0, g_simJitter = 0;
float g_simLoss = 0.0f;  // percent
bool g_sim = false, g_simReorder = false;
std::uint32_t g_simDropped = 0, g_simFull = 0;
// The 4th number (KB/s, 0 = off): our sends leave at that rate, first in first out, as Steam meters them (256 KB/s by
// default, L2181); a send that finds 512 KB waiting is dropped, as Steam's 'limit exceeded' (TODO 1.351's bench).
constexpr std::uint32_t kSimRateQueueMax = 512 * 1024;
std::vector<std::vector<char>> g_simRateQueue;  // from g_simRateHead on, in send order
std::size_t g_simRateHead = 0;
std::uint32_t g_simRate = 0, g_simRateQueued = 0, g_simRateMs = 0, g_simRateDropped = 0;
std::int64_t g_simRateTokens = 0;

// Our upload, payload + 28 B UDP a packet (Steam's own headers and link_key's trailer not counted): the most in one
// second of the last 10 s.
std::uint32_t g_upStart = 0, g_upBytes = 0, g_upMost = 0;

void SendNow(const void* data, int len) {
    std::uint32_t now = NowMs();
    if (now - g_upStart >= 1000) g_upStart = now, g_upBytes = 0;
    g_upBytes += static_cast<std::uint32_t>(len) + 28;
    g_upMost = (std::max)(g_upMost, g_upBytes);
    if (g_steam) return SteamLinkSend(data, len);
    char out[1500];
    if (len > static_cast<int>(sizeof(out)) - link_key::kTrailer) return;  // none of ours is that long
    std::memcpy(out, data, static_cast<std::size_t>(len));
    sendto(g_socket, out, g_key.Seal(out, len), 0, reinterpret_cast<const sockaddr*>(&g_peer), sizeof(g_peer));
}

void SimWire(const void* data, int len) {  // the simulated wire: loss, then latency and jitter
    if (std::rand() % 10000 < static_cast<int>(g_simLoss * 100.0f)) {
        ++g_simDropped;
        return;
    }
    if (g_simCount == static_cast<int>(g_simQueue.size()) || len > static_cast<int>(sizeof(SimPacket::data))) {
        ++g_simFull;
        return;
    }
    int jitter = g_simJitter ? std::rand() % (2 * g_simJitter + 1) - g_simJitter : 0;
    std::uint32_t due = NowMs() + static_cast<std::uint32_t>((std::max)(0, g_simLatency + jitter));
    if (!g_simReorder && g_simCount && static_cast<std::int32_t>(due - SimAt(g_simCount - 1).due) < 0)
        due = SimAt(g_simCount - 1).due;  // in order: not before the packet sent ahead of it
    SimPacket& p = SimAt(g_simCount++);
    p.due = due;
    p.len = len;
    std::memcpy(p.data, data, len);
}

// What fills the link (TODO 1.569): the bytes sent in these 10 s by packet kind, its magic's last letter ("KH2W" = W): plain
// packets, reliable messages, and those sent again.
std::uint32_t g_upKinds[3][256] = {};
bool g_sendingAgain = false;

void CountKind(const char* data, int len) {
    std::uint32_t magic = 0;
    if (len < static_cast<int>(sizeof(magic))) return;
    std::memcpy(&magic, data, sizeof(magic));
    const bool reliable = magic == kRelMagic && len > static_cast<int>(sizeof(ReliableHeader) + 3);
    const auto letter = static_cast<std::uint8_t>(data[reliable ? sizeof(ReliableHeader) + 3 : 3]);
    g_upKinds[!reliable ? 0 : g_sendingAgain ? 2 : 1][letter] += static_cast<std::uint32_t>(len) + 28;
}

void LogKinds() {
    char line[200] = "";
    int at = 0;
    for (int k = 0; k < 8; ++k) {
        std::uint32_t* most = &g_upKinds[0][0];
        for (auto& row : g_upKinds)
            for (std::uint32_t& n : row)
                if (n > *most) most = &n;
        if (*most < 10 * 1024) break;  // under 1 KB a second
        const auto i = static_cast<int>(most - &g_upKinds[0][0]);
        at += std::snprintf(line + at, sizeof(line) - at, "%s%c%s %u", k ? ", " : "", static_cast<char>(i % 256),
                            i / 256 == 2 ? " again" : i / 256 ? " reliable" : "", *most / 10240);
        *most = 0;
    }
    std::memset(g_upKinds, 0, sizeof(g_upKinds));
    if (at) Log("avatar link: upload by kind, KB a second over these 10 s: %s", line);
}

std::uint32_t g_debugMute = 0;  // test command 'silence': our packets are dropped until this time (0 = no)

void Send(const void* data, int len) {
    if (!PeerKnown()) return;
    CountKind(static_cast<const char*>(data), len);
    if (g_debugMute) {
        if (static_cast<std::int32_t>(NowMs() - g_debugMute) < 0) return;
        g_debugMute = 0;
        Log("debug command: the silence is over");
    }
    if (!g_sim) {
        SendNow(data, len);
        return;
    }
    if (!g_simRate) return SimWire(data, len);
    if (g_simRateQueued + static_cast<std::uint32_t>(len) > kSimRateQueueMax) {
        ++g_simRateDropped;
        return;
    }
    const char* p = static_cast<const char*>(data);
    g_simRateQueue.emplace_back(p, p + len);
    g_simRateQueued += static_cast<std::uint32_t>(len);
}

void FlushSim() {
    std::uint32_t now = NowMs();
    if (g_simRate) {  // at most 100 ms of the rate saved up
        g_simRateTokens = (std::min)(g_simRateTokens + static_cast<std::int64_t>(now - g_simRateMs) * g_simRate / 1000,
                                     static_cast<std::int64_t>(g_simRate / 10));
        g_simRateMs = now;
        for (; g_simRateHead < g_simRateQueue.size() && g_simRateTokens > 0; ++g_simRateHead) {
            const std::vector<char>& q = g_simRateQueue[g_simRateHead];
            g_simRateTokens -= static_cast<std::int64_t>(q.size());
            g_simRateQueued -= static_cast<std::uint32_t>(q.size());
            SimWire(q.data(), static_cast<int>(q.size()));
        }
        if (g_simRateHead == g_simRateQueue.size() || g_simRateHead >= 4096) {  // a queue that never empties: trim
            g_simRateQueue.erase(g_simRateQueue.begin(), g_simRateQueue.begin() + static_cast<std::ptrdiff_t>(g_simRateHead));
            g_simRateHead = 0;
        }
    }
    if (!g_simReorder) {  // in send order, the due ones at the front
        for (; g_simCount && static_cast<std::int32_t>(now - SimAt(0).due) >= 0; --g_simCount) {
            SendNow(SimAt(0).data, SimAt(0).len);
            g_simHead = (g_simHead + 1) % static_cast<int>(g_simQueue.size());
        }
        return;
    }
    int kept = 0;  // the queue stays in send order: the due ones go in it, the rest close up
    for (int i = 0; i < g_simCount; ++i) {
        if (static_cast<std::int32_t>(now - SimAt(i).due) >= 0) {
            SendNow(SimAt(i).data, SimAt(i).len);
        } else {
            if (kept != i) SimAt(kept) = SimAt(i);
            ++kept;
        }
    }
    g_simCount = kept;
}

// ---- Receiving: a short history of the peer's poses, played back slightly late ----
// Showing the peer ~100 ms in the past lets us blend between two received
// poses instead of snapping to each one as it arrives (smooth on Wi-Fi, where
// packets come in bunches). KH2COOP_INTERP_MS=0 = snap to the newest (old behaviour).
struct Sample {
    std::uint32_t senderMs;
    AvatarPacket p;
};
constexpr int kHistory = 64;
Sample g_history[kHistory];  // sorted by senderMs, oldest first
int g_historyCount = 0;
std::int32_t g_offsets[128];  // localMs - senderMs per packet (clock offset + this packet's delay)
int g_offsetCount = 0, g_offsetNext = 0;
std::uint32_t g_lastArrivalMs = 0;
int g_interpMs = 100;

struct RemoteView {
    bool seen = false;
    std::uint32_t lastSeq = 0;
    std::uint32_t received = 0;
    std::uint32_t lost = 0;
    std::uint32_t late = 0;   // arrived after a newer one (still used for playback)
    AvatarPacket last {};
} g_remote;

// Plain data only, so the structured exception guard can wrap it: during room
// loads the actor pointer can briefly point at freed memory.
bool Capture(AvatarPacket& p) {
    p.motionVariant = 0xFF;  // unknown unless our Sora's actor is read below
    p.action = 0xFF;
    p.ride = 0;
    p.rideMotion = -1;
    __try {
        std::uintptr_t exe = ExeBase();
        p.world = ReadAt<std::uint8_t>(exe + game::kNow);
        p.room = ReadAt<std::uint8_t>(exe + game::kNow + 1);
        p.door = ReadAt<std::uint8_t>(exe + game::kNow + 2);
        for (int i = 0; i < 3; ++i) p.programs[i] = ReadAt<std::uint16_t>(exe + game::kNow + 4 + 2 * i);
        p.hp = ReadAt<std::int32_t>(exe + game::kSoraSlot);
        p.maxHp = ReadAt<std::int32_t>(exe + game::kSoraSlot + 4);
        p.mp = ReadAt<std::int32_t>(exe + game::kSoraSlot + 0x180);
        p.maxMp = ReadAt<std::int32_t>(exe + game::kSoraSlot + 0x184);
        // Before the actor check: the other game's cutscene twin takes our form at its scene's start (TODO 5.35), and a
        // scene can start while our Sora isn't the list head.
        p.form = ReadAt<std::uint8_t>(exe + game::kFormByte);
        PartyHudOwnDrive(p.drive);  // for the other game's gauge of our copy (TODO 3.24)
        std::uintptr_t actor = ReadAt<std::uintptr_t>(exe + game::kListHead);
        std::uintptr_t lying = MickeyRescueSora();  // our Mickey is out: the other game shows our Sora lying
        if (lying && !MickeyRescueSoraKept()) lying = 0;  // the game no longer keeps it: the list head's pose
        std::uintptr_t handBack = lying ? 0 : MickeyHandBackSora();  // Mickey left, still the list head a while
        if (lying) actor = lying;
        if (handBack) actor = handBack;
        if (!actor || p.world == 0xFF) return true;
        std::uintptr_t entity = actor + game::kActorEntity;
        std::uint32_t probe = 0;
        if (!ReadAny(actor + game::kActorMotion, &probe) || !ReadAny(actor + game::kActorFlags, &probe))
            return false;  // as its handler did: no sample this frame
        for (int i = 0; i < 3; ++i) p.pos[i] = ReadAt<float>(entity + game::kEntityPos + 4 * i);
        p.angle = ReadAt<float>(entity + game::kEntityAngle);
        // The Sora that lies while Mickey fights can be freed already as its room loads again (the 0xEFACCAFE fill, F216): sent
        // as a loading frame, and nothing more is asked of it (TODO 1.476).
        bool place = true;
        for (float v : {p.pos[0], p.pos[1], p.pos[2], p.angle}) place = place && std::fabs(v) <= 1000000.0f;  // no number fails too
        if (!place) {
            static std::uint32_t said = 0;
            if (said++ < 10) Log("avatar link: our Sora's place is impossible (its room loads again?): sent as 'no Sora there'");
            std::memset(p.pos, 0, sizeof(p.pos));
            p.angle = 0.0f;
            return true;
        }
        // The rails: our body turns by three angles, tilt included, not by its facing alone (F952). Not while it is
        // attached: an attach sets that mode with the angles from its parent's bone (F531), and the copy, not attached
        // there, took them as its own turn: a chest's pose drew it ~90 deg off (two PCs 2026-11-30, TODO 1.349).
        const bool turnEuler = (ReadAt<std::uint32_t>(actor + game::kActorFlags) & game::kFlagTurnEuler) != 0;
        const std::uint32_t parent = ReadAt<std::uint32_t>(actor + game::kActorParent);
        p.euler = turnEuler && !parent ? 1 : 0;
        static int lastMode = 0;  // research (TODO 1.349): each change of our turn mode, with its parent
        static std::uint32_t modeLogs = 0;
        const int mode = !turnEuler ? 0 : parent ? 2 : 1;
        if (mode != lastMode && modeLogs++ < 60)
            Log("avatar link: our Sora's turn mode: %s (parent %08X, motion %u, angles %.2f %.2f %.2f)",
                mode == 0 ? "its facing" : mode == 1 ? "three angles, sent" : "three angles from its parent: sent as its facing",
                parent, ReadAt<std::uint32_t>(actor + game::kActorMotion), ReadAt<float>(actor + game::kActorRotVec),
                ReadAt<float>(actor + game::kActorRotVec + 4), ReadAt<float>(actor + game::kActorRotVec + 8));
        lastMode = mode;
        if (p.euler)
            for (int i = 0; i < 3; ++i) p.turn[i] = ReadAt<float>(actor + game::kActorRotVec + 4 * i);
        p.motion = ReadAt<std::uint32_t>(actor + game::kActorMotion);
        p.motionTime = ReadAt<float>(actor + game::kActorMotionClock);
        p.motionVariant = PuppetOurMotionVariant(actor, p.motion);  // first: a variant swap sets the blend
        p.action = GrabSyncActionId(actor);
        p.motionBlend = PuppetOurMotionBlend(actor, p.motion);
        bool rideEuler = false;
        if (StandInOurRidePose(p.rideRel, p.rideTurn, &rideEuler, &p.rideMotion)) p.ride = rideEuler ? 3 : 1;
        if (ReadAt<float>(actor + game::kActorStar) > 0.0f) p.ride |= 4;
        p.hudHit = PartyHudOwnHit();
        std::uintptr_t row = ReadAt<std::uintptr_t>(actor + 0x918);  // object table row: u32 object id at +0
        p.body = row > exe && row < exe + 0x3000000 ? static_cast<std::uint16_t>(ReadAt<std::uint32_t>(row)) : 0;
        p.flags = kHasActor | (ReadAt<std::uint32_t>(entity + game::kEntityAirborne) ? kAirborne : 0) |
                  (DownedIsLying() || MickeyStandIn(actor) ? kDowned : 0) | (DownedIsDown() && !DownedIsLying() ? kGettingUp : 0) |
                  (ReadAt<std::uintptr_t>(actor + game::kActorMotionBank) ? kOtherBank : 0) |
                  (StandInWeAreCaptured() ? kCaptured : 0) |
                  (PauseSyncHowToUp() || PauseSyncTutorialUp() ? kTutorial : 0);
        // Always, not only while held: a press right after boarding comes before our game knows it's held (TODO 1.126).
        std::uint64_t buttons = 0;
        ReadAny(exe + game::kPad0, &buttons);
        p.buttons = buttons;
        // A host's script holds our Sora: it steers the copy there by this (the claymore's ride; puppet.cpp HeldSteer).
        // Only a field player: for some frames of a starting scene the list head is its placeholder F_EX000, whose
        // +0xDD0 is no menu, and the stick call faulted there (TODO 1.447).
        std::uintptr_t sora = 0;
        if (GrabSyncOurSoraHeld() && ReadAny(exe + game::kListHead, &sora) && sora && PuppetIsFieldPlayer(sora)) {
            bool ok = true;
            for (int i = 0; ok && i < 4; ++i) ok = ReadAny(sora + game::kActorMove + 4 * i, &p.move[i]);
            if (ok) p.flags |= kSteer;
            // A ride that reads its rider's stick (the Living Bone's Rodeo, 1/113): the game's own answer for our Sora,
            // our stick through our camera (exe+0x19CE40 is a static slot, never null). Needs our menu, else left 0.
            std::uintptr_t menu = 0;
            if (ok && ReadAny(sora + game::kActorMenu, &menu) && menu) {
                alignas(16) float s[4];
                reinterpret_cast<float* (*)(std::uintptr_t, float*)>(exe + game::kGetMovement)(sora, s);
                std::memcpy(p.stick, s, sizeof(s));
            }
        }
        // Another file's motion at (0, 0, 0): an NPC's capture (BC's wardrobe push, 252/253) puts our place there and
        // the other game took it for a room still loading, hiding the copy (TODO 1.158, F417). Where we're drawn
        // instead (world matrix row 3, F152), as world sync does for a Limit partner; still (0, 0, 0) = keep it.
        if ((p.flags & kOtherBank) && p.pos[0] == 0.0f && p.pos[1] == 0.0f && p.pos[2] == 0.0f) {
            const float* m = reinterpret_cast<const float*>(actor + 0x40);
            if (m[12] != 0.0f || m[13] != 0.0f || m[14] != 0.0f) {
                std::memcpy(p.pos, m + 12, sizeof(p.pos));
                p.angle = std::atan2(-m[8], -m[10]);  // row 2 = (-sin, 0, -cos) of the facing
            }
        }
        if (lying) {  // 252/253 there come from the rescue's file; the copy's own set has them (our mod)
            p.flags = static_cast<std::uint8_t>((p.flags & ~kOtherBank) | (p.motion == 253 ? kGettingUp : kDowned));
        }
        if (handBack && p.motion >= 252 && p.motion <= 254) {  // the rescue's get-ups (253, 254): in the copy's own set
            p.flags = static_cast<std::uint8_t>((p.flags & ~kOtherBank) | (p.motion != 252 ? kGettingUp : kDowned));
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A clock stepped once a frame by our game's own frame step (TODO 5.36, F953): our world moves by that step, which
// follows each frame's length, while the wall clock read at another moment of the frame doesn't; at the rails' speed
// the copy shook against our Sora. Pulled toward the wall clock's time so the delay stays; snapped to it past kSnapMs
// (a pause, a load, a jump in the clock offset; see kLagSnapMs). Two of them: the stamp on our own samples (the sender's side) and the
// time we show the peer's at (the receiver's side), so both ends count the same game time.
struct FrameClock {
    static constexpr float kPull = 0.05f;  // of the gap, each frame
    // Behind the wall clock (a stall the frame step doesn't cover, F954) it snaps at kLagSnapMs: a lag would come out of
    // the other game's playback delay and part this stream from the ones stamped by the wall clock (world, grabs,
    // motion events). Ahead of it (rare) only past kSnapMs, so the stamps never go back in small steps.
    static constexpr std::int32_t kLagSnapMs = 30, kSnapMs = 100;
    bool set = false;
    std::uint32_t ms = 0;  // whole ms ...
    float rem = 0.0f;      // ... and the part of a ms past it
    std::uint32_t snaps = 0;

    void Step(std::uint32_t wall, const char* what) {
        float step = 0.0f;  // in 60ths of a second (the game's timers count down by it)
        if (!wall || !ReadAny(ExeBase() + game::kFrameStep, &step) || !(step >= 0.0f && step < 30.0f)) {
            set = false;
            return;
        }
        Add(step * (1000.0f / 60.0f));
        const float gap = static_cast<float>(static_cast<std::int32_t>(wall - ms)) - rem;
        if (!set || gap > kLagSnapMs || gap < -kSnapMs) {
            if (set && ++snaps <= 20) Log("avatar link: %s was %.0f ms off the wall clock's: set to it", what, gap);
            ms = wall;
            rem = 0.0f;
            set = true;
            return;
        }
        Add(gap * kPull);
    }
    void Add(float delta) {
        const float total = rem + delta;
        const float whole = std::floor(total);
        ms += static_cast<std::uint32_t>(static_cast<std::int32_t>(whole));
        rem = total - whole;
    }
};
FrameClock g_sendClock;  // our samples' stamps
FrameClock g_playClock;  // the peer's samples we show this frame

void SendOwnAvatar() {
    g_sendClock.Step(NowMs(), "our samples' stamp");  // every frame, sent or not
    AvatarPacket p {};
    p.magic = kMagic;
    p.version = kVersion;
    p.build = g_build;
    if (!Capture(p)) return;
    p.roomState = LoadBarrierRoomState();
    static const bool saysHost = EnvInt("KH2COOP_TEST_POSE_HOST", 0) == 1;  // bench: a second Host over Steam (6.20)
    p.host = g_isHost || saysHost;
    reliable::Ack a = g_relRecv.Current();
    p.ackEpoch = a.epoch;
    p.ackBase = a.base;
    p.ackBits = a.bits;
    p.seq = ++g_sendSeq;
    p.run = g_run;
    p.senderMs = g_sendClock.ms;
    p.senderSub = static_cast<std::uint8_t>(g_sendClock.rem * 256.0f);
    Send(&p, sizeof(p));
}

void LogPeerChanges(const AvatarPacket& p) {
    const AvatarPacket& last = g_remote.last;
    if (p.world != last.world || p.room != last.room)
        Log("peer moved to world 0x%02X room 0x%02X door 0x%02X", p.world, p.room, p.door);
    else if (std::memcmp(p.programs, last.programs, sizeof(p.programs)) != 0)
        Log("peer's room programs changed: map %u btl %u evt %u (door 0x%02X)", p.programs[0], p.programs[1],
            p.programs[2], p.door);
    if (p.motion != last.motion || ((p.flags ^ last.flags) & (kAirborne | kOtherBank)))
        Log("peer motion %u%s%s at (%.0f, %.0f, %.0f)", p.motion, (p.flags & kOtherBank) ? " (other set)" : "",
            (p.flags & kAirborne) ? " airborne" : "", p.pos[0],
            p.pos[1], p.pos[2]);
    if (p.hp != last.hp) Log("peer HP %d/%d", p.hp, p.maxHp);
}

// Late (reordered) packets still go into the time-sorted history, where
// playback can use them; only the "latest state" bookkeeping ignores them.
void AddToHistory(const AvatarPacket& p) {
    int i = g_historyCount;
    while (i > 0 && static_cast<std::int32_t>(g_history[i - 1].senderMs - p.senderMs) > 0) --i;
    if (i > 0 && g_history[i - 1].p.seq == p.seq) return;  // duplicate
    if (g_historyCount == kHistory) {
        if (i == 0) return;  // older than everything we keep
        std::memmove(&g_history[0], &g_history[1], (i - 1) * sizeof(Sample));
        --i;
    } else {
        std::memmove(&g_history[i + 1], &g_history[i], (g_historyCount - i) * sizeof(Sample));
        ++g_historyCount;
    }
    g_history[i] = {p.senderMs, p};
}

// The peer's buttons that went not held -> held in a packet since the last AvatarLinkTakePeerPresses (host, a script
// on its copy reads them as 0/81's presses): every in-order packet's, not only the newest of a frame's bunch.
std::uint64_t g_peerPresses = 0;

void OnRemote(const AvatarPacket& p) {
    RemoteView& r = g_remote;
    std::uint32_t now = NowMs();
    if (r.seen && p.run != r.last.run) {
        // Its counter starts at 1 again, so without this every packet counted as "late" and was never shown (two-PC test 23:45).
        // Guessed from that counter before: a first run of under 10 s, or one we didn't hear start, went unnoticed (TODO 1.471).
        Log("avatar link: the other game restarted (packet %u after %u); starting fresh", p.seq, r.lastSeq);
        r = RemoteView {};
        g_historyCount = 0;
        g_offsetCount = g_offsetNext = 0;
        g_relSend.Start(NewEpoch());  // what we still had in flight was for its old run
        g_warnedBuild = false;
        WorldSyncOnPeerRestart();
        WorldMirrorOnPeerRestart();
        PauseSyncOnPeerRestart();
        GameOverSyncOnPeerRestart();
        MickeySyncOnPeerRestart();
        SceneSyncOnPeerRestart();
        ReactionSyncOnPeerRestart();
        CrowdSyncOnPeerRestart();
        GummiFlightOnPeerRestart();
        LimitSyncOnPeerRestart();
        CompanionSyncOnPeerRestart();
    }
    g_offsets[g_offsetNext] = static_cast<std::int32_t>(now - p.senderMs);
    g_offsetNext = (g_offsetNext + 1) % 128;
    if (g_offsetCount < 128) ++g_offsetCount;
    if (!r.seen) {
        Log("avatar link: first packet from peer (seq %u)", p.seq);
    } else if (p.seq <= r.lastSeq) {
        // shortcut: a press seen only in a late packet is lost (against the newer state it could count twice),
        // upgrade: a per-button press counter in the packet if a two-PC run shows taps lost to reordering.
        ++r.late;
        AddToHistory(p);
        return;
    } else {
        r.lost += p.seq - r.lastSeq - 1;
        g_peerPresses |= p.buttons & ~r.last.buttons;
        LogPeerChanges(p);
    }
    FollowOnHostLocation(p.world, p.room, p.door, p.programs, (p.flags & kHasActor) != 0, p.roomState);
    r.seen = true;
    r.lastSeq = p.seq;
    ++r.received;
    r.last = p;
    g_lastArrivalMs = now;
    AddToHistory(p);
}

const Sample& History(int age) {  // 0 = newest
    return g_history[g_historyCount - 1 - age];
}

float LerpAngle(float a, float b, float t) {
    constexpr float kPi = 3.14159265f;
    float d = std::fmod(b - a + 3 * kPi, 2 * kPi) - kPi;
    return a + d * t;
}

// The playback time read off the wall clock now: the sender's clock g_interpMs behind its newest fastest packet.
std::uint32_t WallPlaybackTarget() {
    if (g_offsetCount == 0) return 0;
    std::int32_t offset = g_offsets[0];
    for (int i = 1; i < g_offsetCount; ++i) offset = (std::min)(offset, g_offsets[i]);
    return NowMs() - static_cast<std::uint32_t>(offset) - static_cast<std::uint32_t>(g_interpMs);
}

std::uint32_t PlaybackTarget() {
    return g_playClock.set ? g_playClock.ms : WallPlaybackTarget();
}

// The peer's pose as it was (interp) ms before the newest data, blended
// between the two received poses around that moment.
std::uint32_t g_playedSeq = 0;      // the sample PoseAtPlayback chose last
std::uint32_t g_playedMotion = 0;   // its motion

// The peer's place at its clock's `at` (+ `rem` ms), blended as PoseAtPlayback does; false unless between two samples
// of one room with a body.
bool PlaceAt(std::uint32_t at, float rem, float out[3]) {
    for (int age = 0; age + 1 < g_historyCount; ++age) {
        const Sample& newer = History(age);
        const Sample& older = History(age + 1);
        if (static_cast<std::int32_t>(at - older.senderMs) < 0) continue;
        const float span = static_cast<float>(static_cast<std::int32_t>(newer.senderMs - older.senderMs)) +
                           (newer.p.senderSub - older.p.senderSub) / 256.0f;
        if (!(span > 0) || older.p.world != newer.p.world || older.p.room != newer.p.room ||
            !(older.p.flags & newer.p.flags & kHasActor))
            return false;
        const float t = (std::min)(1.0f, (static_cast<float>(static_cast<std::int32_t>(at - older.senderMs)) + rem -
                                          older.p.senderSub / 256.0f) / span);
        for (int i = 0; i < 3; ++i) out[i] = older.p.pos[i] + (newer.p.pos[i] - older.p.pos[i]) * t;
        return true;
    }
    return false;
}

// Fast rides (TODO 5.36, your pick: predict ahead): the copy drawn where the peer is now, not g_interpMs and the
// trip ago, so neither player sees themselves in front on the rails. Its place plus its speed (over the last
// kPredictSlopeMs of playback: smooth, unlike the newest packets') times that age, phased in between these speeds.
constexpr float kPredictFrom = 1500.0f, kPredictFull = 2500.0f;  // units per second
constexpr float kPredictCeiling = 6000.0f;  // past any ride: a jump (a start, a warp), not motion: no push
constexpr float kPredictMaxMs = 250.0f;
float g_ahead[3] = {};                // the push given last frame
std::uint16_t g_aheadRoom = 0xFFFF;
// Past the newest sample (late packets) the base stops at it: a pushed copy keeps going at its last steady speed for
// kCoastMaxMs and keeps its push, instead of the push easing out and the copy sliding back (the review, 2026-11-27).
constexpr float kCoastMaxMs = 100.0f;
float g_lastVel[3] = {};  // units per ms, the last steady window's
bool g_pushing = false;   // last frame gave a push
std::uint32_t g_predictLogs = 0;

float PredictAheadMs() {
    return (std::min)(kPredictMaxMs, static_cast<float>(g_interpMs) + (g_rttLow > 0.0f ? g_rttLow / 2.0f : 0.0f));
}

}  // namespace

float AvatarLinkPredictPush(const float pos[3], const float back[3], const float mid[3], const float* facing,
                            float want[3], float v[3], float* speedOut) {
    float speed = 0.0f, odd = 0.0f;  // units per ms; odd: the two halves' difference
    for (int i = 0; i < 3; ++i) {
        v[i] = (pos[i] - back[i]) / kPredictSlopeMs;
        speed += v[i] * v[i];
        const float halves = (pos[i] - mid[i]) - (mid[i] - back[i]);
        odd += halves * halves;
    }
    speed = std::sqrt(speed) * 1000.0f;
    if (speedOut) *speedOut = speed;
    // Steady motion only: a jump inside the window reads as a huge speed, or as halves that disagree.
    const bool steady = speed < kPredictCeiling && std::sqrt(odd) < 0.25f * speed * kPredictSlopeMs / 1000.0f;
    const float weight =
        steady ? (std::min)(1.0f, (std::max)(0.0f, (speed - kPredictFrom) / (kPredictFull - kPredictFrom))) : 0.0f;
    const float ahead = PredictAheadMs();
    // A slide across the way it faces (the Light Cycle's Charge) isn't pushed: its motion and its attack play at
    // playback, and pushed it overshot and slid back before they did (TODO 1.500). One that moves more across than along
    // doesn't face where it goes (turned to its target): all of it is pushed.
    float slide[3] = {};
    if (facing) {
        const float s = std::sin(*facing), c = std::cos(*facing);
        const float across = v[0] * c - v[2] * s;
        if (std::fabs(across) <= std::fabs(v[0] * s + v[2] * c)) slide[0] = across * c, slide[2] = -across * s;
        static std::uint32_t logs = 0, lastMs = 0;
        if (slide[0] * slide[0] + slide[2] * slide[2] > 0.25f && weight > 0.0f && logs < 30 && NowMs() - lastMs > 1000) {
            ++logs;
            lastMs = NowMs();
            Log("avatar link: a fast body slides %.0f units/s across its facing (moving %.0f): shown at playback, not ahead",
                std::fabs(across) * 1000.0f, speed);
        }
    }
    for (int i = 0; i < 3; ++i) want[i] = (v[i] - slide[i]) * ahead * weight;
    return weight;
}

namespace {

// Once a frame. Only a `ride` is pushed. A lunge on foot stops at a wall and we hear of it a trip later: pushed, the copy
// went 190 units past the arena's wall, Data Roxas grabbed it where there is no floor and fell for good (TODO 1.565).
void PredictAhead(std::uint32_t target, float rem, std::uint16_t room, const float* facing, bool ride, float pos[3]) {
    const Sample& newest = History(0);
    const float over = static_cast<float>(static_cast<std::int32_t>(target - newest.senderMs)) + rem -
                       newest.p.senderSub / 256.0f;
    if (ride && over > 0.0f && g_pushing && room == g_aheadRoom) {
        const float coast = (std::min)(over, kCoastMaxMs);
        for (int i = 0; i < 3; ++i) pos[i] += g_lastVel[i] * coast + g_ahead[i];
        return;
    }
    float want[3] = {}, back[3], mid[3], v[3] = {};
    if (PlaceAt(target - kPredictSlopeMs, rem, back) && PlaceAt(target - kPredictSlopeMs / 2, rem, mid)) {
        float speed = 0.0f;
        float weight = AvatarLinkPredictPush(pos, back, mid, facing, want, v, &speed);
        if (!ride) weight = want[0] = want[1] = want[2] = 0.0f;  // a push left from a ride still eases out below
        g_pushing = weight > 0.0f;
        if (g_pushing) std::memcpy(g_lastVel, v, sizeof(v));
        if (weight >= 1.0f && ++g_predictLogs <= 5)
            Log("avatar link: the copy drawn %.0f ms ahead of its playback (moving %.0f units/s)", PredictAheadMs(),
                speed);
    } else {
        g_pushing = false;
    }
    if (room == g_aheadRoom) AvatarLinkEasePush(g_ahead, want, v);
    else std::memcpy(g_ahead, want, sizeof(want));
    for (int i = 0; i < 3; ++i) pos[i] += g_ahead[i];
    g_aheadRoom = room;
}

bool OnRide(const AvatarPacket& p) {
    constexpr std::uint8_t kCarpetRide = 0xA, kCarpetJump = 0x14;  // action ids (L2141)
    constexpr std::uint16_t kRideBodies[] = {0x4FF, 0x5E9, 0x5F5, 0x840};  // carpet, its rails, Light Cycle, sidecar (L2131)
    return p.world == game::kWorldMap || (p.ride & 3) || p.action == kCarpetRide || p.action == kCarpetJump ||
           std::find(std::begin(kRideBodies), std::end(kRideBodies), p.body) != std::end(kRideBodies);
}

PeerPose PoseAtPlayback() {
    const AvatarPacket* chosen = &History(0).p;
    float blend[4] = {};
    float turn[3] = {};
    bool blended = false;
    if (g_interpMs > 0 && g_historyCount >= 2) {
        // Smallest observed (local - sender) ~ clock difference + the fastest delivery.
        std::uint32_t target = PlaybackTarget();
        for (int age = 0; age + 1 < g_historyCount; ++age) {
            const Sample& newer = History(age);
            const Sample& older = History(age + 1);
            if (static_cast<std::int32_t>(target - older.senderMs) < 0) {
                chosen = &older.p;  // keep walking back
                continue;
            }
            chosen = &older.p;
            const float span = static_cast<float>(static_cast<std::int32_t>(newer.senderMs - older.senderMs)) +
                               (newer.p.senderSub - older.p.senderSub) / 256.0f;
            bool sameRoom = older.p.world == newer.p.world && older.p.room == newer.p.room;
            if (span > 0 && sameRoom && (older.p.flags & kHasActor) && (newer.p.flags & kHasActor)) {
                const float since = static_cast<float>(static_cast<std::int32_t>(target - older.senderMs)) +
                                    (g_playClock.set ? g_playClock.rem : 0.0f) - older.p.senderSub / 256.0f;
                float t = (std::min)(1.0f, since / span);
                for (int i = 0; i < 3; ++i) blend[i] = older.p.pos[i] + (newer.p.pos[i] - older.p.pos[i]) * t;
                blend[3] = LerpAngle(older.p.angle, newer.p.angle, t);
                if (older.p.euler && newer.p.euler)
                    for (int i = 0; i < 3; ++i) turn[i] = LerpAngle(older.p.turn[i], newer.p.turn[i], t);
                else
                    std::memcpy(turn, older.p.turn, sizeof(turn));
                blended = true;
            }
            break;
        }
    }
    const AvatarPacket& p = *chosen;
    PeerPose pose {p.world, p.room, (p.flags & kHasActor) != 0, (p.flags & kAirborne) != 0,
                   {p.pos[0], p.pos[1], p.pos[2]}, p.angle, p.motion, (p.flags & kDowned) != 0, p.hp,
                   (p.flags & kOtherBank) != 0, (p.flags & kGettingUp) != 0, p.maxHp, p.body, p.form,
                   (p.flags & kCaptured) != 0, p.motionTime, p.motionBlend, p.hudHit,
                   p.mp, p.maxMp};
    pose.euler = p.euler != 0;
    pose.motionVariant = p.motionVariant;
    pose.action = p.action;
    pose.ride = p.ride;
    std::memcpy(pose.drive, p.drive, sizeof(pose.drive));
    std::memcpy(pose.rideRel, p.rideRel, sizeof(pose.rideRel));
    std::memcpy(pose.rideTurn, p.rideTurn, sizeof(pose.rideTurn));
    pose.rideMotion = p.rideMotion;
    std::memcpy(pose.turn, p.turn, sizeof(pose.turn));
    if (blended) {
        for (int i = 0; i < 3; ++i) pose.pos[i] = blend[i];
        pose.angle = blend[3];
        std::memcpy(pose.turn, turn, sizeof(pose.turn));
        PredictAhead(PlaybackTarget(), g_playClock.set ? g_playClock.rem : 0.0f,
                     static_cast<std::uint16_t>(p.world << 8 | p.room), pose.euler ? nullptr : &pose.angle, OnRide(p), pose.pos);
    }
    // The samples our playback stepped over since the last one it chose: a motion among them that is neither the last
    // one's nor this one's was played for less than one of our frames (Strike Raid's catch between two quick throws
    // lasts one frame in the thrower's game, and the copy never caught on 2 of 5, F838). The newest such is handed on.
    if (g_playedSeq && p.seq > g_playedSeq && p.seq - g_playedSeq < kHistory) {
        for (int age = g_historyCount - 1; age >= 0; --age) {  // oldest first
            const AvatarPacket& q = History(age).p;
            if (q.seq <= g_playedSeq || q.seq >= p.seq) continue;
            if (!(q.flags & kHasActor) || (q.flags & kOtherBank) || q.world != p.world || q.room != p.room) continue;
            if (q.motion != p.motion && q.motion != g_playedMotion) pose.skippedMotion = q.motion + 1;
        }
    }
    g_playedSeq = p.seq;
    g_playedMotion = p.motion;
    return pose;
}

// stranger: it asked with another join code, so only F3 and the log name its build.
bool SameBuild(std::uint16_t version, std::uint32_t build, bool stranger = false) {
    if (version == kVersion && build == g_build) return true;
    static bool said = false;
    if (!said && !stranger) SceneSyncSayOtherVersion(), said = true;
    g_otherSeen = true;
    g_otherVersion = version;
    g_otherBuild = build;
    g_otherBuildMs = NowMs();
    if (!g_warnedBuild) {
        Log("avatar link: IGNORING the peer: it runs a different mod build (version %u build %08X, ours %u %08X). "
            "Copy the same kh2coop.dll to both PCs.", version, build, kVersion, g_build);
        g_warnedBuild = true;
    }
    return false;
}

// Both games are the Host, or both the Client: nothing of the other's is used. Over Steam only a pose can tell: a Client
// that restarted and loaded its save without Join Game is a Host, and the old Host still sends to it (TODO 6.20). Asked
// of every pose, so the other game coming back in the right role is heard at once.
bool SameRole(const AvatarPacket& p) {
    if ((p.host != 0) != g_isHost) {
        g_sameRoleMs = 0;
        return false;
    }
    g_sameRoleMs = NowMs() | 1;
    static std::uint32_t said = 0;  // once for each run of the other game
    if (said == p.run) return true;
    said = p.run;
    Log("avatar link: IGNORING the peer: it is the %s too. One of the two restarts and %s", g_isHost ? "Host" : "Client",
        g_isHost ? "uses Join Game before it loads" : "hosts: only the Client's kh2coop.ini has a STEAM_ID");
    // Who had a friend here before stays; the game that came later goes.
    SceneSyncSaySameRole(!g_isHost ? 3 : g_remote.seen ? 1 : 0);
    return true;
}

bool FromPeer(const sockaddr_in& from) {
    return from.sin_addr.s_addr == g_from.sin_addr.s_addr && from.sin_port == g_from.sin_port;
}

void SendHello(const sockaddr_in& to, const link_key::Hello& h) {
    sendto(g_socket, reinterpret_cast<const char*>(&h), sizeof(h), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
}

// UDP: a game asks to be (or stay) our peer. It gets in only with our join code, and only while the place is free: the
// Host keeps the friend it has until 10 s of silence, whatever address asks, as over Steam; so does the Client its Host.
void OnHello(const char* buf, int n, const sockaddr_in& from) {
    link_key::Hello h;
    if (n != static_cast<int>(sizeof(h))) return;
    std::memcpy(&h, buf, sizeof(h));
    const bool ours = FromPeer(from);
    static bool taken = false, wrong = false, sameRole = false;  // each said once: a stranger can't fill the log
    char ip[32];
    inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
    if (!ours && g_key.Ready() && AvatarLinkPeerAgeMs() <= kPeerSilentMs) {
        if (!taken) Log("avatar link: %s:%d tried to join; refused (the friend is connected)", ip, ntohs(from.sin_port));
        taken = true;
        return;
    }
    const link_key::Heard heard = g_key.Check(h);
    if (!SameBuild(h.version, h.build, heard == link_key::Heard::kWrongCode)) {
        // The Client hears nothing else from a Host of another build: tell it ours, so it can name the cause too.
        if (g_learnPeer && heard != link_key::Heard::kWrongCode) SendHello(from, g_key.Say(kVersion, g_build));
        return;
    }
    if (heard == link_key::Heard::kWrongCode) {
        g_wrongCodeMs = NowMs() | 1;
        if (!wrong) {
            Log("avatar link: %s:%d tried to join; refused (its JOIN_CODE isn't ours)", ip, ntohs(from.sin_port));
            if (g_isHost) SceneSyncSayJoinCode(false);
        }
        wrong = true;
    } else if (heard == link_key::Heard::kSameRole) {
        g_sameRoleMs = NowMs() | 1;
        if (!sameRole) {
            Log("avatar link: %s:%d has our JOIN_CODE but is the %s too: only the Client's kh2coop.ini has a LOCAL_IP", ip,
                ntohs(from.sin_port), g_isHost ? "Host" : "Client");
            SceneSyncSaySameRole(2);
        }
        sameRole = true;
    } else if (heard == link_key::Heard::kNotProven || (heard == link_key::Heard::kSame && !ours)) {
        SendHello(from, g_key.Answer(kVersion, g_build, h));  // also this session's own, from another address: prove it
    } else if (heard == link_key::Heard::kPeer && g_key.Accept(h)) {
        if (!ours) Log("avatar link: friend found at %s:%d", ip, ntohs(from.sin_port));
        g_from = from;
        if (g_learnPeer) g_peer = from;
        g_peerKnown = true;
        Log("avatar link: the join codes match; a new session");
        SendHello(g_peer, g_key.Say(kVersion, g_build));
    }
}

// What a UDP packet holds for us: its length without the signature, 0 = drop it. Only a signed packet from our peer's
// address goes on, and in a bench our own test commands from this PC.
int Admit(const char* buf, int n, const sockaddr_in& from) {
    std::uint32_t magic;
    if (n < 10) return 0;
    std::memcpy(&magic, buf, 4);
    if ((magic == kCmdMagic || magic == kDebugMagic) && g_debug && ntohl(from.sin_addr.s_addr) == 0x7F000001) return n;
    if (magic == link_key::kHelloMagic) {
        OnHello(buf, n, from);
        return 0;
    }
    if (g_key.Ready()) {
        const int len = FromPeer(from) ? g_key.Open(buf, n) : 0;
        if (!len) ++g_refused;
        return len;
    }
    if (magic == kMagic) {  // a pose before any Hello: a build from before the join codes, named in the F3 panel
        std::uint16_t version;
        std::uint32_t build;
        std::memcpy(&version, buf + 4, 2);
        std::memcpy(&build, buf + 6, 4);
        SameBuild(version, build);
    }
    return 0;
}

void DrainReceive() {
    char buf[1500];
    for (;;) {
        sockaddr_in from {};  // stays empty over Steam
        int n;
        if ((n = g_relOrder.Next(g_relRecv, NowMs(), kRelGiveUpMs, buf)) > 0) {
            // a kept reliable message whose turn came: on as if it had just arrived alone
        } else if (g_steam) {
            n = SteamLinkReceive(buf, sizeof(buf));
            if (n <= 0) return;
        } else {
            int fromLen = sizeof(from);
            n = recvfrom(g_socket, buf, sizeof(buf), 0, reinterpret_cast<sockaddr*>(&from), &fromLen);
            if (n == SOCKET_ERROR && WSAGetLastError() == WSAEMSGSIZE) continue;  // too long to be ours: the next one
            if (n == SOCKET_ERROR) return;  // WSAEWOULDBLOCK: nothing left (or ICMP "port closed" noise)
            n = Admit(buf, n, from);
        }
        std::uint32_t magic;
        if (n < 10) continue;
        std::memcpy(&magic, buf, 4);
        if (g_steam && g_sameRoleMs && magic != kMagic) continue;  // SameRole; over UDP such a game never got in (OnHello)
        if (magic == kRelMagic) {  // a reliable message: once only, then the packet inside goes on as usual
            ReliableHeader r;
            if (n < static_cast<int>(sizeof(r)) + 10) continue;
            std::memcpy(&r, buf, sizeof(r));
            if (!SameBuild(r.version, r.build)) continue;
            if (r.to && r.to != g_run) continue;  // kept for the run before ours: a scene skipped then isn't ours (TODO 1.473)
            if (!g_relRecv.Accept(r.epoch, r.seq, r.oldest)) continue;
            n -= static_cast<int>(sizeof(r));
            if (!g_relOrder.Offer(g_relRecv, r.seq, r.prev, buf + sizeof(r), n, NowMs())) continue;  // kept for later
            std::memmove(buf, buf + sizeof(r), static_cast<std::size_t>(n));
            std::memcpy(&magic, buf, 4);
        }
        if (magic == kMagic) {
            if (n != sizeof(AvatarPacket)) {
                SameBuild(0, 0);
                continue;
            }
            AvatarPacket p;
            std::memcpy(&p, buf, sizeof(p));
            if (!SameBuild(p.version, p.build) || SameRole(p)) continue;
            g_relSend.OnAck({p.ackEpoch, p.ackBase, p.ackBits});
            OnRemote(p);
        } else if (magic == kWorldMagic) {
            WorldSyncOnPacket(buf, n);
        } else if (magic == 0x4532484B) {  // "KH2E": the friend hit one of our enemies
            WorldSyncOnClaim(buf, n);
        } else if (magic == 0x6832484B) {  // "KH2h": the HP of the host's bosses' parts (world_sync.cpp)
            WorldSyncOnParts(buf, n);
        } else if (magic == 0x5632484B) {  // "KH2V": the host's enemies' script calls (world_mirror.cpp)
            WorldMirrorOnPacket(buf, n);
        } else if (magic == 0x5932484B) {  // "KH2Y": the host's effect and rotation states (world_mirror.cpp)
            WorldMirrorOnStatePacket(buf, n);
        } else if (magic == 0x4D32484B) {  // "KH2M": a Limit or reaction-command motion (motion_mirror.cpp)
            MotionMirrorOnPacket(buf, n);
        } else if (magic == 0x7332484B) {  // "KH2s": the other player's script effects' place (motion_mirror.cpp)
            MotionMirrorOnShotPacket(buf, n);
        } else if (magic == 0x4332484B) {  // "KH2C": a reaction command offered / used (reaction_sync.cpp)
            ReactionSyncOnPacket(buf, n);
        } else if (magic == 0x4232484B) {  // "KH2B": an enemy's grab of our copy in the host's game (grab_sync.cpp)
            GrabSyncOnPacket(buf, n);
        } else if (magic == 0x5832484B) {  // "KH2X": a boss's move both players play (shared_move.cpp)
            SharedMoveOnPacket(buf, n);
        } else if (magic == 0x4932484B) {  // "KH2I": the other player's Limit runs (limit_sync.cpp)
            LimitSyncOnPacket(buf, n);
        } else if (magic == 0x4F32484B || magic == 0x5332484B) {  // "KH2O": the other player's form or summon holds
            CompanionSyncOnPacket(buf, n);  // companions; "KH2S": the companions' status, a gain (companion_sync.cpp)
        } else if (magic == 0x4E32484B) {  // "KH2N": the host's mission timer, counters and gauges (mission_sync.cpp)
            MissionSyncOnPacket(buf, n);
        } else if (magic == 0x5532484B) {  // "KH2U": the host's story progress (story_sync.cpp)
            StorySyncOnPacket(buf, n);
        } else if (magic == 0x7232484B) {  // "KH2r": the host's crowd members (crowd_sync.cpp)
            CrowdSyncOnPacket(buf, n);
        } else if (magic == 0x6B32484B) {  // "KH2k": the friend knocked one of the crowd (crowd_sync.cpp)
            CrowdSyncOnKnock(buf, n);
        } else if (magic == 0x4A32484B) {  // "KH2J": the other player's Keyblade items (copy_blade.cpp)
            CopyBladeOnPacket(buf, n);
        } else if (magic == 0x7032484B) {  // "KH2p": the other player's Sora record (peer_sora.cpp)
            PeerSoraOnPacket(buf, n);
        } else if (magic == 0x6532484B) {  // "KH2e": Donald's and Goofy's shared gear (gear_share.cpp)
            GearShareOnPacket(buf, n);
        } else if (magic == kPingMagic && n == sizeof(PingPacket)) {
            PingPacket q;
            std::memcpy(&q, buf, sizeof(q));
            if (!SameBuild(q.version, q.build)) continue;
            if (q.kind == 0) {
                q.kind = 1;
                Send(&q, sizeof(q));
            } else {
                g_rttMs = static_cast<int>(NowMs() - q.senderMs);
                g_rttLow = (g_rttLow < 0.0f || g_rttMs < g_rttLow) ? static_cast<float>(g_rttMs)
                                                                    : g_rttLow + (g_rttMs - g_rttLow) * 0.05f;
                if (NowMs() - g_tripAt > kTripFreshMs) g_tripCount = 0;
                g_trips[g_tripCount++ % kTripPings] = g_rttMs;
                g_tripAt = NowMs();
            }
        } else if (magic == kFeaturesMagic && n == sizeof(FeaturesPacket)) {
            FeaturesPacket f;
            std::memcpy(&f, buf, sizeof(f));
            if (!SameBuild(f.version, f.build)) continue;
            // Said once, when two packets in a row show it: a changed file is read as a scene starts, in one game a moment
            // before the other, and a packet in between still has the old one (TODO 5.44).
            static std::uint32_t s_movesDiffer = 0;
            static int s_movesTimes = 0;
            const std::uint32_t differ = f.moves ^ CutsceneTwinMovesHash();
            s_movesTimes = differ == s_movesDiffer ? s_movesTimes + 1 : 1;
            s_movesDiffer = differ;
            if (differ && s_movesTimes == 2)
                Log("avatar link: CUTSCENE MOVES DIFFER: cutscene_moves.txt is not the same on the other PC, so characters "
                    "stand in other places there. Copy the same KH2 Coop folder to both PCs.");
            if (f.bits == g_peerFeatureBits) continue;
            g_peerFeatureBits = f.bits;
            if (f.bits == g_featureBits) {
                Log("avatar link: the other PC runs the same co-op features as us");
                continue;
            }
            for (int i = 0; i < static_cast<int>(sizeof(kFeatures) / sizeof(kFeatures[0])); ++i) {
                bool ours = (g_featureBits >> i) & 1, theirs = (f.bits >> i) & 1;
                if (ours != theirs)
                    Log("avatar link: SETTINGS DIFFER: %s is %s here but %s on the other PC. Both PCs need the same "
                        "settings (copy the new kh2coop.ini too).", kFeatures[i].setting + 8, ours ? "ON" : "off",
                        theirs ? "ON" : "off");
            }
            SceneSyncSaySettingsDiffer();
        } else if (magic == 0x5032484B) {  // "KH2P": the other player's combat pause
            PauseSyncOnPacket(buf, n);
        } else if (magic == 0x4732484B) {  // "KH2G": the host's Game Over screen and choice
            GameOverSyncOnPacket(buf, n);
        } else if (magic == 0x5A32484B) {  // "KH2Z": Mickey's roll and rescue (mickey_sync.cpp)
            MickeySyncOnPacket(buf, n);
        } else if (magic == 0x4C32484B) {  // "KH2L": load barrier (both games leave a load together)
            LoadBarrierOnPacket(buf, n);
        } else if (magic == 0x5432484B) {  // "KH2T": walk-in story scene areas (scene_sync.cpp)
            SceneSyncOnPacket(buf, n);
        } else if (magic == 0x6732484B) {  // "KH2g": the Gummi menus (gummi_menu.cpp)
            GummiMenuOnPacket(buf, n);
        } else if (magic == 0x6632484B) {  // "KH2f": the Gummi flight (gummi_flight.cpp)
            GummiFlightOnPacket(buf, n);
        } else if (magic == 0x4B32484B) {  // "KH2K": the host skipped a cutscene (skip_sync.cpp)
            SkipSyncOnPacket(buf, n);
        } else if (magic == kCmdMagic && g_debug && ntohl(from.sin_addr.s_addr) == 0x7F000001) {
            DevCommand(buf, n, from);  // test command v2 with a reply (tools/kh2cmd.py, TODO 2.1)
        } else if (magic == kDebugMagic && n == 12 && g_debug && ntohl(from.sin_addr.s_addr) == 0x7F000001) {
            // "KH2D" {u32 magic, i32 who, i32 amount}: test command from tools/debug_cmd.py on this PC only
            std::int32_t who, amount;
            std::memcpy(&who, buf + 4, 4);
            std::memcpy(&amount, buf + 8, 4);
            if (who == 10) {  // link <choice>: the player's choice while the other game is gone (link_watch.cpp)
                Log("debug command: link choice %d", amount);
                LinkWatchChoose(amount);
                continue;
            }
            if (who == 36) {  // silence <ms>: the link goes quiet from us that long, this game runs on
                Log("debug command: nothing sent for %d ms", amount);
                g_debugMute = (NowMs() + static_cast<std::uint32_t>(amount)) | 1u;
                continue;
            }
            if (who == 11) {  // double: two room requests in one frame (follow.cpp, TODO 6.10)
                Log("debug command: two room requests in one frame");
                FollowDebugDoubleRequest();
                continue;
            }
            if (who == 34) {  // drop <n>: our Sora (n > 0) or the copy (n < 0) drops presents, the game's drop (mission_sync.cpp)
                Log("debug command: drop %d presents", amount);
                MissionSyncDebugDrop(amount);
                continue;
            }
            if (who == 14) {  // cast <slot>: our Sora casts the spell in that slot (motion_mirror.cpp)
                Log("debug command: cast slot %d", amount);
                MotionMirrorDebugCast(amount);
                continue;
            }
            if (who == 13) {  // bosshp <hp>: every boss's HP (world_sync.cpp)
                Log("debug command: boss HP %d", amount);
                WorldSyncDebugBossHp(amount);
                continue;
            }
            if (who == 17) {  // body <object id>: research, make that body beside the copy (spawn_sync.cpp, TODO 1.24)
                SpawnSyncDebugBody(amount);
                continue;
            }
            if (who == 19) {  // spawn <object id> [count]: load its files, make it in front of our Sora (spawn_sync.cpp, TODO 2.5)
                SpawnSyncDebugSpawn(amount & 0xFFFF, (amount >> 16) & 0xFF);
                continue;
            }
            if (who == 20) {  // battle <on|off>: hold the forced battle state, Limits with no enemies (spawn_sync.cpp)
                SpawnSyncDebugBattle(amount != 0);
                continue;
            }
            if (who == 21) {  // chest <bit>: the friend's game opens that chest through its chest take (story_sync.cpp)
                StorySyncDebugChest(amount);
                continue;
            }
            if (who == 22) {  // openchest <bit>: 'Open' on our chest object of that chest, as a press (story_sync.cpp)
                StorySyncDebugOpen(amount);
                continue;
            }
            if (who == 18) {  // formlook <form or object id>: the copy takes that look (form_look.cpp, TODO 1.24)
                FormLookDebug(amount);
                continue;
            }
            if (who == 27) {  // summon <object id>: build that summon by the copy, 0 removes it (summon_sync.cpp, TODO 1.61)
                SummonSyncDebug(amount);
                continue;
            }
            if (who == 24) {  // negfiles <form>: that form's look in a negative group of ours (form_look.cpp, 5.2.6)
                FormLookDebugNeg(amount);
                continue;
            }
            if (who == 25) {  // limitgap: the Limits' files out, the game's preload brings them back (form_look.cpp, F356)
                FormLookDebugLimitGap();
                continue;
            }
            if (who == 26) {  // deadowner: the dead-owner attack guard (motion_mirror.cpp, TODO 1.132)
                Log("debug command: dead owner test");
                MotionMirrorDebugDeadOwner();
                continue;
            }
            if (who == 28) {  // endedloop: 0/44 and 0/85 on an effect already gone (world_census.cpp, TODO 5.2d)
                Log("debug command: ended loop test");
                WorldCensusDebugEndedLoop();
                continue;
            }
            if (who == 23) {  // saferead: the safe read's proof, 100 faults and the guard pages (safe_read.cpp)
                Log("debug command: saferead test");
                SafeReadDebugTest();
                continue;
            }
            if (who == 29) {  // drivehud <packed>: the other Sora's Drive gauge's size and place, live (party_hud.cpp)
                PartyHudDebugDrive(amount);
                continue;
            }
            if (who == 30) {  // driveshadow <packed>: its number's black copy and MAX's offset, live (party_hud.cpp)
                PartyHudDebugDriveShadow(amount);
                continue;
            }
            if (who == 31) {  // mpdrive <1 our Sora | 2 the copy>: Sephiroth's MP drain call (world_mirror.cpp, TODO 1.390)
                Log("debug command: mpdrive %d", amount);
                WorldMirrorDebugMpDrive(amount);
                continue;
            }
            if (who == 32) {  // gearlock <record id | 0x100 no back step | 0x200 unlist>: gear_share.cpp's guards
                GearShareDebugLock(amount);
                continue;
            }
            if (who == 33) {  // gearstrip <record id | 0x100 late drop>: the story's strip's effect (gear_share.cpp, 3.26 C2, 3.29 D)
                GearShareDebugStrip(amount);
                continue;
            }
            if (who == 35) {  // knock <reaction>: a hit with that reaction on our own Sora (puppet.cpp, TODO 1.263)
                PuppetDebugKnock(amount);
                continue;
            }
            if (who == 16) {  // lowhp <hp>: god mode leaves our Sora at that HP (puppet.cpp, TODO 1.58 heal bench)
                PuppetDebugLowHp(amount);
                continue;
            }
            Log("debug command: damage %d to %d", amount, who);
            PuppetDebugDamage(who, amount);
        } else if (magic == kDebugMagic && n == 20 && g_debug && ntohl(from.sin_addr.s_addr) == 0x7F000001) {
            // "KH2D" warp {u32 magic, i32 12, u8 world, room, door, pad, u16 map, btl, evt, pad} (follow.cpp, TODO 2.2)
            // or teleport {u32 magic, i32 15, f32 x, y, z}: our Sora to that spot in this room (bench fixtures)
            std::int32_t who;
            std::memcpy(&who, buf + 4, 4);
            if (who == 15) {
                float p[3];
                std::memcpy(p, buf + 8, sizeof(p));
                PuppetDebugTeleport(p[0], p[1], p[2]);
                continue;
            }
            if (who != 12) continue;
            auto b = reinterpret_cast<const std::uint8_t*>(buf);
            std::uint16_t programs[3];
            std::memcpy(programs, buf + 12, sizeof(programs));
            Log("debug command: warp");
            FollowDebugWarp(b[8], b[9], b[10], programs[0], programs[1], programs[2], b[11]);
        } else if (magic == kHitMagic && n == sizeof(HitPacket)) {
            HitPacket h;
            std::memcpy(&h, buf, sizeof(h));
            if (!SameBuild(h.version, h.build)) continue;
            Log("peer says our player was hit: %d damage (hit #%u, details %08X, after our press #%u)", h.damage,
                h.hitId, static_cast<unsigned>(h.info), h.mark);
            PuppetOnPeerHit(h.damage, h.react, h.info, h.shape, h.mark);
        } else if (magic == kHealMagic && n == sizeof(HitPacket)) {
            HitPacket h;  // damage = heal in % of max HP, react = source (1 Cure, 2 item), info = the item (puppet.cpp)
            std::memcpy(&h, buf, sizeof(h));
            if (!SameBuild(h.version, h.build)) continue;
            Log("peer healed our player: %d%% of max HP (%s, #%u, item %08X)", h.damage, h.react == 1 ? "Cure" : "item",
                h.hitId, static_cast<unsigned>(h.info));
            PuppetOnPeerHeal(h.damage, h.react, h.info);
        }
    }
}

}  // namespace

void AvatarLinkInit() {
    g_build = FileBuildId();
    char peer[64] = {};
    if (!PeerSetting(peer, sizeof(peer))) return;

    std::uint64_t steamPeer = 0;
    if (_strnicmp(peer, "steam", 5) == 0) {
        // Steam (TODO 6.7): "steam" waits (host: a friend joins; friend: Join Game), "steam:<SteamID64>" sends to it
        if (peer[5] == ':') steamPeer = std::strtoull(peer + 6, nullptr, 10);
        if (peer[5] != 0 && !steamPeer && !(peer[5] == ':' && peer[6] == 0)) {  // "steam:" alone = "steam"
            Log("avatar link: PEER must be steam or steam:<SteamID64>, got \"%s\"", peer);
            return;
        }
        g_steam = true;
    } else if (ListenPort() <= 0) {
        return;
    } else if (_stricmp(peer, "auto") == 0) {
        g_learnPeer = true;  // host: the friend's address comes from its first packet
    } else {
        char* colon = std::strrchr(peer, ':');
        if (!colon) {
            Log("avatar link: PEER must be ip:port or auto, got \"%s\"", peer);
            return;
        }
        *colon = '\0';
        g_peer.sin_family = AF_INET;
        g_peer.sin_port = htons(static_cast<u_short>(std::atoi(colon + 1)));
        if (inet_pton(AF_INET, peer, &g_peer.sin_addr) != 1) {
            Log("avatar link: bad peer address \"%s\"", peer);
            return;
        }
        g_peerKnown = true;
    }
    g_setUp = true;

    // What needs no role starts with the game; the rest at AvatarLinkLockRole. Our co-op hooks are only written into
    // the game once co-op goes on, so a later part's check of the game's bytes still sees the game's own; not so for
    // HookFunctionAlways and the script table: a part that checks what those change must run before them.
    PauseSyncInit();
    DownedInit();
    FxPoolInit();
    EventBlockInit();
    SoloCopyInit();
    LinkMenuInit();  // its message lookup hook also gives the title's Play Style page its texts
    GummiMenuInit();  // after LinkMenuInit: its text goes through that hook
    GummiFlightInit();
    if (g_steam) SteamLinkInit(steamPeer);  // now, so Join Game works on the title
    Log("avatar link: the role is picked when co-op starts: %s", g_steam ? "Host, or Client if Join Game was used before"
        : g_learnPeer ? "Host (no Host IP is set here)" : "Client (the Host's IP is set here)");
}

void AvatarLinkLockRole() {
    if (!g_setUp || g_locked) return;
    g_locked = true;
    const int listenPort = ListenPort();
    const bool loopbackPeer = g_peerKnown && (ntohl(g_peer.sin_addr.s_addr) >> 24) == 127;

    // Listen on loopback for the one-PC bench (no firewall prompt), on every
    // network interface otherwise. KH2COOP_BIND overrides.
    char bindIp[32] = {};
    if (!EnvStr("KH2COOP_BIND", bindIp, sizeof(bindIp))) strcpy_s(bindIp, loopbackPeer ? "127.0.0.1" : "0.0.0.0");

    char sim[64] = {};
    if (EnvStr("KH2COOP_NET_SIM", sim, sizeof(sim))) {
        g_simLatency = std::atoi(sim);
        const char* c = std::strchr(sim, ',');
        if (c) g_simJitter = std::atoi(c + 1), c = std::strchr(c + 1, ',');
        if (c) g_simLoss = static_cast<float>(std::atof(c + 1)), c = std::strchr(c + 1, ',');
        if (c) g_simRate = static_cast<std::uint32_t>((std::max)(0, std::atoi(c + 1))) * 1024;
        g_sim = g_simLatency > 0 || g_simJitter > 0 || g_simLoss > 0 || g_simRate > 0;
        g_simReorder = EnvInt("KH2COOP_NET_SIM_REORDER", 0) == 1;
        if (g_sim) g_simQueue.resize(8192);
        std::srand(GetCurrentProcessId());
    }
    g_interpMs = EnvInt("KH2COOP_INTERP_MS", 100);
    g_debug = EnvInt("KH2COOP_DEBUG", 0) == 1;
    // Role: the host owns the world (rooms, enemies); the friend follows. ROLE (our benches and launchers) wins; else
    // who joined someone, or has the host's IP in its settings file, is the friend (your picks 2026-12-07, 12-21).
    char role[16] = {};
    bool host = EnvStr("KH2COOP_ROLE", role, sizeof(role)) ? _stricmp(role, "host") == 0
                : g_steam                                  ? !SteamLinkJoined()
                                                           : g_learnPeer;
    g_isHost = host;
    // KH2COOP_REL_BUDGET=0 (bench only): no resend budget, every resend at 50 ms as before, the control run (TODO 1.351)
    if (EnvInt("KH2COOP_REL_BUDGET", 1) != 0) g_relSend.Budget(kRelBudget, 4096, 8192, kRelOwnBudget);
    else Log("avatar link: no resend budget (KH2COOP_REL_BUDGET=0, a control run)");
    g_relSend.Start(NewEpoch());
    Log("avatar link: role %s", host ? "HOST" : "FRIEND");
    FollowInit(host);
    LoadBarrierInit(host);
    for (int i = 0; i < static_cast<int>(sizeof(kFeatures) / sizeof(kFeatures[0])); ++i)
        if (EnvInt(kFeatures[i].setting, kFeatures[i].fallback) == 1) g_featureBits |= 1u << i;
    WorldSyncInit(host);
    SceneSyncInit(host);  // after WorldSyncInit: spawn sync checks GroupTrigger's bytes before we hook it
    CompanionHealInit(host);
    GameOverSyncInit(host);
    MickeySyncInit(host);
    StorySyncInit(host);
    SpawnStepInit(host);
    CrownInit(host);
    SkipSyncInit(host);
    MotionMirrorInit(host);
    LinkWatchInit(host);

    if (g_steam) {
        SteamLinkLockRole(host);
        Log("avatar link v%u build %08X: over Steam, %s; playback delay %d ms", kVersion, g_build,
            host ? "waiting for a Steam friend to join" : SteamLinkJoined() ? "sending to the Host" : "waiting for Join Game",
            g_interpMs);
        return;
    }

    // Other PCs can reach this link: only one with our join code gets in (link_key.hpp; your pick 2026-12-23). Not
    // needed between two copies on this PC; never written to the log.
    char code[1024] = {};  // more than an ini line gives (EnvStr: 255 characters)
    EnvStr("KH2COOP_JOIN_CODE", code, sizeof(code));
    g_noCode = std::strcmp(bindIp, "127.0.0.1") != 0 && std::strlen(code) < link_key::kMinCode;
    if (g_noCode) {
        Log("avatar link: OFF: JOIN_CODE in kh2coop.ini is %s; both PCs need the same one, %d characters or more",
            *code ? "too short" : "empty", link_key::kMinCode);
        SceneSyncSayJoinCode(true);
        return;
    }
    if (!g_key.Start(code, host)) {
        Log("avatar link: OFF: Windows gave no random number or no hash for the session's key");
        return;
    }

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;
    g_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    u_long nonBlocking = 1;
    ioctlsocket(g_socket, FIONBIO, &nonBlocking);
    // An ICMP "port unreachable" (peer not started yet) would otherwise make
    // recvfrom fail with WSAECONNRESET until the next send.
    BOOL reportReset = FALSE;
    DWORD ignored = 0;
    constexpr DWORD kSioUdpConnReset = 0x9800000C;  // SIO_UDP_CONNRESET
    WSAIoctl(g_socket, kSioUdpConnReset, &reportReset, sizeof(reportReset), nullptr, 0, &ignored, nullptr, nullptr);
    sockaddr_in local {};
    local.sin_family = AF_INET;
    local.sin_port = htons(static_cast<u_short>(listenPort));
    inet_pton(AF_INET, bindIp, &local.sin_addr);
    if (bind(g_socket, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) == SOCKET_ERROR) {
        Log("avatar link: cannot listen on %s:%d (error %d)", bindIp, listenPort, WSAGetLastError());
        closesocket(g_socket);
        g_socket = INVALID_SOCKET;
        return;
    }
    Log("avatar link v%u build %08X: listening on %s:%d, %s; playback delay %d ms%s", kVersion, g_build, bindIp,
        listenPort, g_learnPeer ? "waiting for the friend's first packet" : "sending to the peer", g_interpMs,
        "");
    if (g_peerKnown) {
        char ip[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &g_peer.sin_addr, ip, sizeof(ip));
        Log("avatar link: peer %s:%d", ip, ntohs(g_peer.sin_port));
    }
    if (g_sim)
        Log("avatar link: NETWORK SIMULATOR on: +%d ms, jitter +-%d ms (%s), %.2f%% loss, rate %u KB/s on everything we send",
            g_simLatency, g_simJitter, g_simReorder ? "packets cross" : "in order", g_simLoss, g_simRate / 1024);
}

void AvatarLinkSendHeal(int percent, int source, int info) {
    if (!LinkUp()) return;
    HitPacket h {kHealMagic, kVersion, g_build, ++g_hitSendId, percent, source, info, {}};
    AvatarLinkSendReliable(&h, sizeof(h));
    Log("heal for the peer's player: %d%% of max HP sent (%s, #%u, item %08X)", percent, source == 1 ? "Cure" : "item",
        h.hitId, static_cast<unsigned>(info));
}

void AvatarLinkSendHit(int damage, int react, int info, const HitShape* shape) {
    if (!LinkUp()) return;
    HitPacket h {kHitMagic, kVersion, g_build, ++g_hitSendId, damage, react, info, shape ? *shape : HitShape {},
                 ReactionSyncHitMark()};
    AvatarLinkSendReliable(&h, sizeof(h));
    Log("hit on the peer's copy: %d damage sent (hit #%u, details %08X, after the friend's press #%u)", damage, h.hitId,
        static_cast<unsigned>(info), h.mark);
}

bool AvatarLinkIsHost() { return g_isHost; }

void AvatarLinkSendRaw(const void* data, int len) {
    if (LinkUp()) Send(data, len);
}

void AvatarLinkSendReliable(const void* data, int len, std::uint32_t giveUpMs, int stream) {
    // Nobody has joined since our game started: a one-time message is for who is here (TODO 1.473). Not PeerKnown: over Steam it
    // is true for a player with another build too, and over UDP false for half a second after a single-player detour.
    if (!LinkUp() || !g_remote.seen) return;
    static bool warned = false;
    if (g_frameThread && GetCurrentThreadId() != g_frameThread && !warned) {
        warned = true;
        Log("avatar link: BUG: a reliable message from thread %lu, not the frame thread %lu (no lock)",
            GetCurrentThreadId(), g_frameThread);
    }
    // The mirrors (up to 60 calls a second) leave room for the one-time events: with the queue full of them the host's
    // "mission failed" was refused, and the friend's game waited for it for good (TODO 1.453). A grab's ordinary calls leave
    // a few for its let go (TODO 1.472).
    const int spare = stream == kStreamNone || giveUpMs == kMustArrive ? 0
                      : stream == kStreamGrab ? reliable::kLetGoSlots : reliable::kEventSlots;
    if (!g_relSend.Push(data, len, giveUpMs, stream, spare))
        Log("avatar link: a reliable message (magic %08X, %d bytes) refused: %d in flight, %d waiting (the link is gone?)",
            len >= 4 ? *static_cast<const std::uint32_t*>(data) : 0u, len, g_relSend.InFlight(), g_relSend.Waiting());
}

std::uint32_t AvatarLinkPlaybackSenderMs() { return PlaybackTarget(); }
int AvatarLinkInterpMs() { return g_interpMs; }
std::uint32_t AvatarLinkNowMs() { return NowMs(); }
std::uint32_t AvatarLinkTripMs() {
    if (g_tripCount < kTripPings || NowMs() - g_tripAt > kTripFreshMs) return 0;
    int sorted[kTripPings];
    std::copy(std::begin(g_trips), std::end(g_trips), sorted);
    std::nth_element(sorted, sorted + kTripPings / 2, sorted + kTripPings);
    return (std::min)(static_cast<std::uint32_t>(sorted[kTripPings / 2]) / 2, kTripMaxMs);
}
std::uint32_t AvatarLinkBuild() { return g_build; }
std::uint32_t AvatarLinkPeerAgeMs() { return g_remote.seen ? NowMs() - g_lastArrivalMs : 0xFFFFFFFFu; }

std::uint32_t AvatarLinkPeerRun() { return g_relRecv.Current().epoch; }

void AvatarLinkDiag(LinkDiag& out) {
    std::int32_t minOff = g_offsetCount ? g_offsets[0] : 0, maxOff = minOff;
    for (int i = 1; i < g_offsetCount; ++i) {
        minOff = (std::min)(minOff, g_offsets[i]);
        maxOff = (std::max)(maxOff, g_offsets[i]);
    }
    out = LinkDiag {g_isHost, g_steam, LinkUp() && PeerKnown(), g_sendSeq, g_remote.received, g_remote.lost,
                    g_remote.late, static_cast<int>(maxOff - minOff), g_interpMs, g_rttMs, AvatarLinkPeerAgeMs(),
                    g_remote.last.world, g_remote.last.room, g_build, g_otherVersion, g_otherBuild,
                    g_otherSeen ? NowMs() - g_otherBuildMs : 0xFFFFFFFFu, g_setUp, g_noCode,
                    g_wrongCodeMs && NowMs() - g_wrongCodeMs < 3000, g_sameRoleMs && NowMs() - g_sameRoleMs < 3000};
}

bool AvatarLinkPeerNow(PeerPose& out) {
    return g_remote.seen && NowMs() - g_lastArrivalMs <= 500 && AvatarLinkPeerLast(out);
}

bool AvatarLinkPeerLast(PeerPose& out) {
    if (!g_remote.seen) return false;
    const AvatarPacket& p = g_remote.last;
    out = PeerPose {p.world, p.room, (p.flags & kHasActor) != 0, (p.flags & kAirborne) != 0,
                    {p.pos[0], p.pos[1], p.pos[2]}, p.angle, p.motion, (p.flags & kDowned) != 0, p.hp,
                   (p.flags & kOtherBank) != 0, (p.flags & kGettingUp) != 0, p.maxHp, p.body, p.form,
                   (p.flags & kCaptured) != 0, p.motionTime, p.motionBlend, p.hudHit,
                   p.mp, p.maxMp};
    out.motionVariant = p.motionVariant;
    out.action = p.action;
    out.ride = p.ride;
    std::memcpy(out.drive, p.drive, sizeof(out.drive));
    std::memcpy(out.rideRel, p.rideRel, sizeof(out.rideRel));
    std::memcpy(out.rideTurn, p.rideTurn, sizeof(out.rideTurn));
    out.rideMotion = p.rideMotion;
    std::memcpy(out.programs, p.programs, sizeof(out.programs));
    out.roomState = p.roomState;
    return true;
}

bool AvatarLinkPeerTutorial() {
    return g_remote.seen && NowMs() - g_lastArrivalMs <= 500 && (g_remote.last.flags & kTutorial) != 0;
}

bool AvatarLinkPeerSteer(float out[4]) {
    if (!g_remote.seen || !(g_remote.last.flags & kSteer) || NowMs() - g_lastArrivalMs > 250) return false;
    std::memcpy(out, g_remote.last.move, sizeof(g_remote.last.move));
    return true;
}

std::uint64_t AvatarLinkTakePeerPresses() {
    std::uint64_t b = g_peerPresses;
    g_peerPresses = 0;
    return b;
}

bool AvatarLinkPeerButtons(std::uint64_t* out) {
    if (!g_remote.seen || NowMs() - g_lastArrivalMs > 250) return false;
    *out = g_remote.last.buttons;
    return true;
}

bool AvatarLinkPeerStick(float out[4]) {
    if (!g_remote.seen || !(g_remote.last.flags & kSteer) || NowMs() - g_lastArrivalMs > 250) return false;
    std::memcpy(out, g_remote.last.stick, sizeof(g_remote.last.stick));
    return true;
}

void AvatarLinkIgnore() {
    if (!LinkUp()) return;
    char buf[1500];
    if (g_steam) {
        SteamLinkFrame(false);
        while (SteamLinkReceive(buf, sizeof(buf)) > 0) {
        }
        return;
    }
    sockaddr_in from {};
    int fromLen = sizeof(from);
    while (recvfrom(g_socket, buf, sizeof(buf), 0, reinterpret_cast<sockaddr*>(&from), &fromLen) != SOCKET_ERROR ||
           WSAGetLastError() == WSAEMSGSIZE)
        fromLen = sizeof(from);
    g_key.Forget();  // what we throw away here can't be sent to us again later
}

void AvatarLinkFrame() {
    if (!LinkUp()) return;
    g_frameThread = GetCurrentThreadId();
    if (g_steam) SteamLinkFrame(true);
    if (!g_steam && g_peerKnown && g_frames % 30 == 5) SendHello(g_peer, g_key.Say(kVersion, g_build));  // twice a second
    SendOwnAvatar();
    // With nobody there too (Send drops it then): the messages' time to give up runs on.
    g_relSend.laterMs = g_rttMs > kRelJammedMs ? static_cast<std::uint32_t>(g_rttMs) / 2 : 0;
    g_relSend.Pump(NowMs(), kRelResendMs, kRelGiveUpMs, [](std::uint32_t seq, std::uint32_t prev, const char* data, int len) {
        char out[sizeof(ReliableHeader) + reliable::kMaxPayload];
        ReliableHeader r {kRelMagic, kVersion, g_build, g_relSend.Epoch(), seq, g_relSend.Oldest(), prev, g_remote.last.run};
        std::memcpy(out, &r, sizeof(r));
        std::memcpy(out + sizeof(r), data, static_cast<std::size_t>(len));
        static std::uint32_t again = 0;
        g_sendingAgain = g_relSend.resent != again, again = g_relSend.resent;
        Send(out, static_cast<int>(sizeof(r)) + len);
    });
    if (g_frames % 120 == 0) {
        FeaturesPacket f {kFeaturesMagic, kVersion, g_build, g_featureBits, CutsceneTwinMovesHash()};
        Send(&f, sizeof(f));
    }
    if (g_frames % 30 == 15) {  // twice a second: the round trip for the diagnostic panel
        PingPacket q {kPingMagic, kVersion, g_build, 0, NowMs()};
        Send(&q, sizeof(q));
    }
    if (g_sim) FlushSim();
    DrainReceive();
    // Feed the puppet every frame while data is fresh; after 2 s of silence
    // stop, so the puppet's own staleness rule takes over.
    g_playClock.Step(WallPlaybackTarget(), "the playback time");  // this frame's, for the copy here and every reader
    if (g_historyCount > 0 && NowMs() - g_lastArrivalMs < 2000) PuppetOnPeerPose(PoseAtPlayback());
    if (++g_frames % 600 == 0) {  // about every 10 s
        const AvatarPacket& p = g_remote.last;
        std::int32_t minOff = g_offsetCount ? g_offsets[0] : 0, maxOff = minOff;
        for (int i = 1; i < g_offsetCount; ++i) {
            minOff = (std::min)(minOff, g_offsets[i]);
            maxOff = (std::max)(maxOff, g_offsets[i]);
        }
        Log("avatar link: sent %u, received %u in order, gaps %u, late %u, delay spread %d ms, upload at most %u B/s%s | "
            "peer world 0x%02X room 0x%02X pos (%.0f, %.0f, %.0f) angle %.2f motion %u",
            g_sendSeq, g_remote.received, g_remote.lost, g_remote.late, maxOff - minOff, g_upMost,
            PeerKnown() ? "" : " (friend not found yet)", p.world, p.room, p.pos[0], p.pos[1], p.pos[2], p.angle,
            p.motion);
        g_upMost = 0;
        LogKinds();
        static std::uint32_t refusedSaid = 0;
        if (g_refused != refusedSaid) Log("avatar link: %u packets refused so far (not signed by our friend, or had before)", g_refused);
        refusedSaid = g_refused;
        if (g_sim && (g_simDropped || g_simFull || g_simRateDropped || g_simRateQueued))
            Log("avatar link: simulator dropped %u of our packets so far (lost %u, its wire full %u, its rate queue full "
                "%u; %u B waiting there)", g_simDropped + g_simFull + g_simRateDropped, g_simDropped, g_simFull,
                g_simRateDropped, g_simRateQueued);
        if (int code = 0; std::uint32_t failed = SteamLinkSendFailures(&code))
            Log("avatar link: Steam refused %u of our sends so far (last result %d; 25 = its send queue full)", failed, code);
        if (g_relSend.sent)
            Log("avatar link: reliable: sent %u, sent again %u, confirmed %u, given up %u, refused %u, in flight %d, "
                "waited %u, waiting %d, resend holds %u (a message held one frame each); round trip %d ms",
                g_relSend.sent, g_relSend.resent, g_relSend.confirmed, g_relSend.givenUp, g_relSend.refused,
                g_relSend.InFlight(), g_relSend.waited, g_relSend.Waiting(), g_relSend.deferred, g_rttMs);
        if (g_relOrder.kept)
            Log("avatar link: reliable: kept back for their stream's order %u, let go at the cap %u, overflow %u, kept now %d",
                g_relOrder.kept, g_relOrder.overCap, g_relOrder.overflow, g_relOrder.Count());
    }
}

}  // namespace kh2coop
