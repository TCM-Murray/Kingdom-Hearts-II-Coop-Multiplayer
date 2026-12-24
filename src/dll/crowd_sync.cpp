// The exe's crowd system the same in both games (TODO 1.149; your pick 2026-10-30: full crowd sync).
//
// Step 1, the same layout: the crowd (the 1000 Heartless' idle members, F401) is set up area by area by
// exe+0x427570(controller, place), which spreads each area's members with the game's random number exe+0x783CA0.
// Each game drew its own, so the two crowds differed from the first area (F404). Here each area's setup draws from a
// seed made from its place (the script gives both games the same), and the game's own random number is put back
// after, so nothing else in the game changes. Both games then hold the same members in the same list order (F404).
//
// Step 2, the host's crowd drives the friend's (one brain for the crowd): after each setup both games number their
// members in list order. A member is drawn only from its place and the bytes +0x14..+0x18 (exe+0x412450, L171), so
// the host sends those for each member that changed, "gone" for each member its game removed, and a few unchanged
// ones each frame so a lost packet heals; the friend's member runner writes them instead of running the member, so
// the friend's crowd makes no fighters, rings and knock-aways of its own: it shows the host's. The host's kill count
// goes along.
//
// Step 4, the friend's knock-aways (TODO 1.147; your pick: the knocker's game alone gets the prize): the friend's game
// runs the game's own knock test exe+0x427220 on its members (its own Sora's swing and facing; it plays the knock, the
// EXP and the journal tally there; a knock makes no prize, L175) and sends the member and its push; the host's game knocks that member if it's
// still idle with the parts of exe+0x427C10 that aren't the reward: the kill count, the mission counter
// (exe+0x3FB2B0(1, 0)) and the flight state.

#include "crowd_sync.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>

#include "avatar_link.hpp"
#include "common.hpp"
#include "game.hpp"
#include "liveness.hpp"
#include "puppet.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kAreaSetup = 0x427570;  // (controller, place) -> controller
constexpr std::uint8_t kAreaSetupBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x41, 0x54, 0x41, 0x55};
constexpr std::uintptr_t kKills = 0x2AF8AB0;     // the crowd's kill count (1000 ends it)
constexpr std::uintptr_t kMemberList = 0xBF8;    // controller +0xBF8: the list the members are made in
constexpr std::uintptr_t kListHead = 0x10, kMemberNext = 0x24;  // first member; next member's handle
constexpr std::uintptr_t kLook = 0x14, kAlive = 0x19;  // member: drawn bytes +0x14..+0x18; runner's kept flag
// +0x17 is the animation frame, copied by the runner from the member's animation object each frame: 98% of all changes
// (bench 2026-10-30: 863655 in 30 s against 7182 of the place), so it isn't sent; the friend sets it as the runner does.
// Its byte carries whether the member is idle in the host's game instead: only those can be knocked (TODO 1.398).
constexpr int kFrameByte = 0x17 - kLook;
constexpr std::uintptr_t kAnimHandle = 0x20, kKindHandle = 0x1C;  // member: animation object; the list's kind (+8)
constexpr std::uintptr_t kKnockTest = 0x427220;   // (member) -> 1: the player's swing knocked it (all its effects)
constexpr std::uintptr_t kMissionCount = 0x3FB2B0;  // (amount, counter): the mission's counter
constexpr std::uintptr_t kIdleState = 0x426C30, kFlightState = 0x426A80;  // member +0x50
constexpr std::uintptr_t kState = 0x50, kPush = 0x38;  // member: state; push (x, y, z, w), +0x44 float, +0x48 byte
using PFN_KnockTest = char(__fastcall*)(std::uintptr_t);
using PFN_MissionCount = void(__fastcall*)(int, int);
using PFN_AreaSetup = std::uintptr_t(__fastcall*)(std::uintptr_t, const float*);
using PFN_DecodeHandle = std::uintptr_t(__fastcall*)(std::uint32_t);

constexpr int kMaxMembers = 2048;
constexpr std::uint32_t kMagic = 0x7232484B;  // "KH2r"
constexpr std::uint16_t kVersion = 1;
constexpr std::uint16_t kGone = 0x8000;       // entry index bit: the member is gone
constexpr int kEntriesPerPacket = 80;         // 24 + 80 * 14 = 1144 bytes
constexpr int kPacketsPerFrame = 3;           // changed members past that wait for the next frame
constexpr int kRefreshPerFrame = 8;           // unchanged members sent again each frame (all 645 in ~1.3 s)
constexpr std::uint64_t kFreshMs = 1000;

#pragma pack(push, 1)
struct Look {  // a member as drawn
    std::int16_t x, y, z;
    std::uint8_t bytes[5];  // +0x14..+0x18
    bool operator==(const Look& o) const { return std::memcmp(this, &o, sizeof(Look)) == 0; }
};
struct Entry {
    std::uint16_t index;  // | kGone
    Look look;
    std::uint8_t pad;
};
struct Header {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint16_t count;  // entries
    std::uint32_t build;
    std::uint32_t layout;  // the places hash of both games' crowds (step 1): applied only on the same
    std::int32_t kills;
    std::uint32_t seq;
};
struct Knock {  // friend -> host, "KH2k"
    std::uint32_t magic;
    std::uint16_t version;
    std::uint16_t index;
    std::uint32_t build;
    std::uint32_t layout;
    float push[4];
};
#pragma pack(pop)
static_assert(sizeof(Entry) == 14 && sizeof(Header) == 24 && sizeof(Knock) == 32, "packet layout");
constexpr std::uint32_t kKnockMagic = 0x6B32484B;  // "KH2k"

PFN_AreaSetup g_realAreaSetup = nullptr;
bool g_seed = false, g_sync = false;

// Both games: the members in list order after the last setup, and the hash of their places then.
std::uintptr_t g_member[kMaxMembers];
int g_memberCount = 0;
std::uint32_t g_layout = 0;
std::unordered_map<std::uintptr_t, std::uint16_t> g_index;
std::uintptr_t g_list = 0;  // the crowd's member list (controller +0xBF8)
bool g_gone[kMaxMembers];
bool g_ourRun = false;  // host: this run's controller has the list our members were numbered in (CrowdSyncHostBeforeRun)
std::uint32_t g_runs = 0, g_otherRuns = 0;

// Host: what the friend was last sent per member; the refresh cursor.
Look g_sent[kMaxMembers];
bool g_sentValid[kMaxMembers];
int g_refresh = 0;
std::uint32_t g_seq = 0;
std::int32_t g_killsSent = -1;  // the kill count the friend was last sent
std::uint32_t g_killsAlone = 0;
std::uint32_t g_packets = 0, g_entries = 0, g_bytes = 0, g_changedWaiting = 0;
std::uint32_t g_changedBy[6];  // diagnostic: changes seen by field (place, +0x14..+0x18)
Knock g_knockIn[64];  // the friend's knock-aways, applied at the next controller run
int g_knockInCount = 0;
std::uint32_t g_knocksApplied = 0, g_knocksLate = 0;

// Friend: the host's latest per member.
Look g_hostLook[kMaxMembers];
bool g_hostHas[kMaxMembers], g_hostGone[kMaxMembers];
std::uint32_t g_hostLayout = 0, g_lastSeq = 0;
std::uint64_t g_hostAt = 0;
std::int32_t g_hostKills = -1;
std::uint32_t g_applied = 0, g_removed = 0, g_skipped = 0, g_otherList = 0, g_wrongLayout = 0, g_received = 0;
bool g_knocked[kMaxMembers];  // knocked here: not tested again
Knock g_knockOut[32];         // sent once at the next frame, reliably
int g_knockOutCount = 0;
// A knock that comes later than this hits a member that has moved on from the friend's swing: given up.
constexpr std::uint32_t kKnockGiveUpMs = 1000;
std::uint32_t g_knocksSent = 0;

// FNV-1a over the bytes.
std::uint32_t Hash(std::uint32_t h, const void* data, std::size_t size) {
    auto p = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

std::int16_t Q(float v) { return static_cast<std::int16_t>(std::lround((std::max)(-32767.0f, (std::min)(32767.0f, v)))); }

Look LookOf(std::uintptr_t m) {
    auto p = reinterpret_cast<const float*>(m);
    Look l {Q(p[0]), Q(p[1]), Q(p[2]), {}};
    std::memcpy(l.bytes, reinterpret_cast<const void*>(m + kLook), sizeof(l.bytes));
    l.bytes[kFrameByte] = ReadAt<std::uintptr_t>(m + kState) == ExeBase() + kIdleState;
    return l;
}

// All members in list order: numbered for step 2, their count and a hash of their places (the same = same layout).
void NumberMembers(std::uintptr_t controller, int& count, std::uint32_t& hash) {
    count = 0;
    hash = 2166136261u;
    auto decode = reinterpret_cast<PFN_DecodeHandle>(ExeBase() + game::kDecodeHandle);
    std::uintptr_t list = *reinterpret_cast<const std::uintptr_t*>(controller + kMemberList);
    g_index.clear();
    g_list = list;
    if (list) {
        for (std::uintptr_t m = *reinterpret_cast<const std::uintptr_t*>(list + kListHead); m && count < kMaxMembers;
             m = decode(*reinterpret_cast<const std::uint32_t*>(m + kMemberNext))) {
            hash = Hash(hash, reinterpret_cast<const void*>(m), 12);
            g_member[count] = m;
            g_index[m] = static_cast<std::uint16_t>(count);
            ++count;
        }
    }
    g_memberCount = count;
    g_layout = hash;
    std::memset(g_gone, 0, sizeof(g_gone));
    std::memset(g_sentValid, 0, sizeof(g_sentValid));
    std::memset(g_hostHas, 0, sizeof(g_hostHas));
    std::memset(g_hostGone, 0, sizeof(g_hostGone));
    std::memset(g_knocked, 0, sizeof(g_knocked));
    g_knockInCount = g_knockOutCount = 0;
    g_refresh = 0;
}

std::uintptr_t __fastcall HookAreaSetup(std::uintptr_t controller, const float* place) {
    auto random = reinterpret_cast<std::uint32_t*>(ExeBase() + game::kRandom);
    std::uint32_t saved = *random, seed = 0;
    if (g_seed) {
        seed = Hash(2166136261u, place, 12) | 1;  // odd: a multiply-only generator stays odd
        *random = seed;
    }
    std::uintptr_t result = g_realAreaSetup(controller, place);
    if (g_seed) *random = saved;
    __try {
        std::uintptr_t exe = ExeBase();
        int area = *reinterpret_cast<const std::int32_t*>(exe + game::kCrowdAreaCount) - 1;
        int members = area >= 0 ? *reinterpret_cast<const std::int32_t*>(exe + game::kCrowdAreas + 0x20 * area + 0x10) : -1;
        int all = 0;
        std::uint32_t hash = 0;
        if (result) NumberMembers(result, all, hash);
        Log("crowd: area %d at (%.0f, %.0f, %.0f) set up, %d members (seed %08X); all members %d, places hash %08X",
            area, place[0], place[1], place[2], members, seed, all, hash);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_memberCount = 0;
        Log("crowd: area set up (its members couldn't be read; no crowd sync until the next setup)");
    }
    return result;
}

int IndexOf(std::uintptr_t member) {
    auto it = g_index.find(member);
    return it == g_index.end() ? -1 : it->second;
}

}  // namespace

// ---- host ----
void CrowdSyncHostMember(std::uintptr_t member, char result) {
    if (!g_sync || result || !AvatarLinkIsHost()) return;
    int i = IndexOf(member);  // the map is only read while members run (the list run may use worker threads)
    if (i >= 0) g_gone[i] = true;  // the runner's caller unlinks and frees it now: never read again
}

void CrowdSyncHostBeforeRun(std::uintptr_t controller) {
    if (!g_sync || !g_memberCount) return;
    // Our members are read and written only in a run of the list they were numbered in: a run with another list (its
    // controller made, or ours freed, with no setup since) says nothing about them. Knocks wait for the next own run.
    std::uintptr_t list = 0;
    g_ourRun = ReadAny(controller + kMemberList, &list) && list && list == g_list && !live::TestGone(live::kTestCrowd);
    ++g_runs;
    if (!g_ourRun && g_otherRuns++ < 5)
        Log("crowd sync: a crowd run with another list (%p, ours %p): our members are left alone",
            reinterpret_cast<void*>(list), reinterpret_cast<void*>(g_list));
    if (!g_ourRun || !g_knockInCount) return;
    std::uintptr_t exe = ExeBase();
    for (int k = 0; k < g_knockInCount; ++k) {
        const Knock& c = g_knockIn[k];
        int i = c.index;
        if (c.layout != g_layout || i >= g_memberCount || g_gone[i]) continue;
        std::uintptr_t m = g_member[i];
        __try {
            if (*reinterpret_cast<const std::uintptr_t*>(m + kState) != exe + kIdleState) {  // already going, or ours
                ++g_knocksLate;
                continue;
            }
            std::memcpy(reinterpret_cast<void*>(m + kPush), c.push, sizeof(c.push));
            *reinterpret_cast<float*>(m + kPush + 4) = -30.0f;  // as exe+0x427220 / 0x427C10 write them
            *reinterpret_cast<float*>(m + 0x44) = 14.0f;
            *reinterpret_cast<std::uint8_t*>(m + 0x48) = 0x14;
            *reinterpret_cast<std::uintptr_t*>(m + kState) = exe + kFlightState;
            InterlockedIncrement(reinterpret_cast<volatile LONG*>(exe + kKills));
            reinterpret_cast<PFN_MissionCount>(exe + kMissionCount)(1, 0);
            ++g_knocksApplied;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    g_knockInCount = 0;
}

void CrowdSyncOnKnock(const char* buf, int n) {
    if (!g_sync || !AvatarLinkIsHost() || n != static_cast<int>(sizeof(Knock))) return;
    Knock c;
    std::memcpy(&c, buf, sizeof(c));
    if (c.version != kVersion || c.build != AvatarLinkBuild() || g_knockInCount == 64) return;
    g_knockIn[g_knockInCount++] = c;
}

void CrowdSyncHostAfterRun() {
    if (!g_sync || !g_memberCount || !g_ourRun) return;
    char buf[sizeof(Header) + kEntriesPerPacket * sizeof(Entry)];
    auto* h = reinterpret_cast<Header*>(buf);
    auto* e = reinterpret_cast<Entry*>(buf + sizeof(Header));
    int n = 0, packets = 0;
    std::int32_t kills = *reinterpret_cast<const std::int32_t*>(ExeBase() + kKills);
    auto flush = [&]() {
        if (!n) return;
        *h = {kMagic, kVersion, static_cast<std::uint16_t>(n), AvatarLinkBuild(), g_layout, kills, ++g_seq};
        int len = static_cast<int>(sizeof(Header) + n * sizeof(Entry));
        AvatarLinkSendRaw(buf, len);
        g_killsSent = kills;
        ++g_packets;
        g_entries += n;
        g_bytes += len;
        ++packets;
        n = 0;
    };
    auto add = [&](int i, bool gone, const Look& look) {
        e[n] = {static_cast<std::uint16_t>(i | (gone ? kGone : 0)), look, 0};
        if (++n == kEntriesPerPacket) flush();
    };
    // Changed members first (gone ones are sent once here, then by the refresh).
    int waiting = 0;
    for (int i = 0; i < g_memberCount; ++i) {
        if (g_gone[i]) {
            if (g_sentValid[i]) {
                if (packets < kPacketsPerFrame) {
                    add(i, true, {});
                    g_sentValid[i] = false;
                } else {
                    ++waiting;
                }
            }
            continue;
        }
        Look look;
        __try {
            look = LookOf(g_member[i]);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            continue;
        }
        if (g_sentValid[i] && g_sent[i] == look) continue;
        if (g_sentValid[i]) {
            const Look& o = g_sent[i];
            g_changedBy[0] += o.x != look.x || o.y != look.y || o.z != look.z;
            for (int b = 0; b < 5; ++b) g_changedBy[1 + b] += o.bytes[b] != look.bytes[b];
        }
        if (packets >= kPacketsPerFrame) {
            ++waiting;
            continue;
        }
        add(i, false, look);
        g_sent[i] = look;
        g_sentValid[i] = true;
    }
    // A few more as they stand, round the list, so a lost packet heals within ~0.5 s.
    for (int k = 0; k < kRefreshPerFrame && packets < kPacketsPerFrame && g_memberCount; ++k) {
        int i = g_refresh++ % g_memberCount;
        if (g_gone[i]) {
            add(i, true, {});
        } else if (g_sentValid[i]) {
            add(i, false, g_sent[i]);
        }
    }
    flush();
    g_changedWaiting += waiting;
}

// ---- friend ----
void CrowdSyncOnPeerRestart() { g_lastSeq = 0; }

void CrowdSyncOnPacket(const char* buf, int n) {
    if (!g_sync || AvatarLinkIsHost() || n < static_cast<int>(sizeof(Header))) return;
    Header h;
    std::memcpy(&h, buf, sizeof(h));
    if (h.version != kVersion || h.build != AvatarLinkBuild()) return;
    if (n != static_cast<int>(sizeof(Header) + h.count * sizeof(Entry))) return;
    ++g_received;
    g_hostAt = GetTickCount64();
    g_hostLayout = h.layout;
    if (h.layout != g_layout) {
        ++g_wrongLayout;
        return;
    }
    if (h.seq > g_lastSeq || g_lastSeq - h.seq > 1000000) {  // a late packet's kills are older
        g_lastSeq = h.seq;
        g_hostKills = h.kills;
    }
    for (int k = 0; k < h.count; ++k) {
        Entry e;
        std::memcpy(&e, buf + sizeof(Header) + k * sizeof(Entry), sizeof(e));
        int i = e.index & ~kGone;
        if (i >= g_memberCount) continue;
        if (e.index & kGone) {
            g_hostGone[i] = true;
        } else if (!g_hostGone[i]) {
            g_hostLook[i] = e.look;
            g_hostHas[i] = true;
        }
    }
}

bool CrowdSyncFriendMember(std::uintptr_t member, char& result) {
    if (!g_sync || AvatarLinkIsHost() || !g_memberCount || PuppetSolo()) return false;  // alone: the game's own crowd
    // shortcut: the game can run this list on worker threads (exe+0x411B90), where a member half written by a packet
    // would show for a frame. The 1000 Heartless ran on the thread our packets land on (aggro.cpp, F1157).
    int i = IndexOf(member);
    result = 1;
    if (i < 0) {
        // The runner runs other lists too (the prizes, F408): only the crowd's own unnumbered members are held, as one
        // would make fighters of its own; the rest are the game's.
        auto decode = reinterpret_cast<PFN_DecodeHandle>(ExeBase() + game::kDecodeHandle);
        if (decode(*reinterpret_cast<const std::uint32_t*>(member + kKindHandle)) != g_list) return ++g_otherList, false;
        ++g_skipped;
        *reinterpret_cast<std::uint8_t*>(member + kAlive) = 1;
        return true;
    }
    if (g_hostGone[i]) {  // the game unlinks and frees it; members are made only at a setup, which renumbers
        result = 0;
        *reinterpret_cast<std::uint8_t*>(member + kAlive) = 0;
        ++g_removed;
        return true;
    }
    if (g_hostHas[i] && g_hostLayout == g_layout) {
        const Look& l = g_hostLook[i];
        auto p = reinterpret_cast<float*>(member);
        p[0] = l.x;
        p[1] = l.y;
        p[2] = l.z;
        auto look = reinterpret_cast<std::uint8_t*>(member + kLook);
        for (int b = 0; b < 5; ++b)
            if (b != kFrameByte) look[b] = l.bytes[b];
        ++g_applied;
    }
    // The friend's own swing (step 4): the game's knock test on the host's member here, while it's idle there (your pick
    // 2026-12-09, TODO 1.398): the host refuses the others, and they gave EXP here.
    if (!g_knocked[i] && g_hostHas[i] && g_hostLook[i].bytes[kFrameByte] && g_knockOutCount < 32 &&
        reinterpret_cast<PFN_KnockTest>(ExeBase() + kKnockTest)(member)) {
        g_knocked[i] = true;
        Knock& c = g_knockOut[g_knockOutCount++];
        c = {kKnockMagic, kVersion, static_cast<std::uint16_t>(i), AvatarLinkBuild(), g_layout, {}};
        std::memcpy(c.push, reinterpret_cast<const void*>(member + kPush), sizeof(c.push));
        ++g_knocksSent;
    }
    // The animation frame, as the runner exe+0x411EA0 sets it after a member's state.
    auto decode = reinterpret_cast<PFN_DecodeHandle>(ExeBase() + game::kDecodeHandle);
    if (std::uintptr_t anim = decode(*reinterpret_cast<const std::uint32_t*>(member + kAnimHandle))) {
        std::uintptr_t kind = decode(*reinterpret_cast<const std::uint32_t*>(member + kKindHandle));
        int k = kind ? *reinterpret_cast<const std::int32_t*>(kind + 8) : 0;
        *reinterpret_cast<std::uint8_t*>(member + 0x17) =
            k == 0 ? *reinterpret_cast<const std::uint8_t*>(anim + 0xF) : k == 1 ? *reinterpret_cast<const std::uint8_t*>(anim + 0xD) : 0;
    }
    *reinterpret_cast<std::uint8_t*>(member + kAlive) = 1;
    return true;
}

void CrowdSyncFrame() {
    if (!g_sync) return;
    static std::uint64_t frame = 0;
    if (!AvatarLinkIsHost() && g_knockOutCount) {
        // Filled by the members' run, on this same thread as far as seen (CrowdSyncFriendMember's note).
        for (int k = 0; k < g_knockOutCount; ++k) AvatarLinkSendReliable(&g_knockOut[k], sizeof(Knock), kKnockGiveUpMs);
        g_knockOutCount = 0;
    }
    // Host: the count goes with the members' packets, sent after the crowd's run. The 1000th kill ends the crowd, so
    // no run follows it and the friend's count stayed at 999 (TODO 1.153): a count no run sent goes alone, reliably.
    if (AvatarLinkIsHost() && g_memberCount) {
        std::int32_t kills = *reinterpret_cast<const std::int32_t*>(ExeBase() + kKills);
        if (kills != g_killsSent) {
            Header h{kMagic, kVersion, 0, AvatarLinkBuild(), g_layout, kills, ++g_seq};
            AvatarLinkSendReliable(&h, sizeof(h));
            g_killsSent = kills;
            if (g_killsAlone++ < 20) Log("crowd sync: kill count %d sent alone (no crowd run sent it)", kills);
        }
    }
    if (!AvatarLinkIsHost() && g_hostKills >= 0 && GetTickCount64() - g_hostAt < kFreshMs)
        *reinterpret_cast<std::int32_t*>(ExeBase() + kKills) = g_hostKills;
    if (++frame % 600 != 0 || !g_memberCount) return;
    if (AvatarLinkIsHost()) {
        int gone = 0;
        for (int i = 0; i < g_memberCount; ++i) gone += g_gone[i];
        Log("crowd sync: members %d (gone %d), layout %08X; sent so far %u packets, %u entries, %u bytes; changed "
            "members held to a later frame %u; changes by field: place %u, +0x14 %u, +0x15 %u, +0x16 %u, +0x17 %u, "
            "+0x18 %u; the friend's knock-aways applied %u (already going %u); crowd runs %u, with another list %u",
            g_memberCount, gone, g_layout, g_packets, g_entries, g_bytes, g_changedWaiting, g_changedBy[0],
            g_changedBy[1], g_changedBy[2], g_changedBy[3], g_changedBy[4], g_changedBy[5], g_knocksApplied,
            g_knocksLate, g_runs, g_otherRuns);
    } else {
        Log("crowd sync: members %d, layout %08X (host's %08X); packets %u (other layout %u); member updates "
            "applied %u, removed %u, unnumbered kept %u, other lists run by the game %u; kills %d; "
            "our knock-aways sent %u",
            g_memberCount, g_layout, g_hostLayout, g_received, g_wrongLayout, g_applied, g_removed, g_skipped,
            g_otherList, g_hostKills, g_knocksSent);
    }
}

void CrowdSyncInit() {
    g_seed = EnvInt("KH2COOP_CROWD_SEED", 1) == 1;
    g_sync = g_seed && EnvInt("KH2COOP_CROWD_SYNC", 1) == 1;
    bool hooked = HookFunction(kAreaSetup, kAreaSetupBytes, sizeof(kAreaSetupBytes),
                               reinterpret_cast<void*>(HookAreaSetup), reinterpret_cast<void**>(&g_realAreaSetup),
                               "crowd area setup");
    if (!hooked) g_sync = false;
    Log("crowd: %s; %s", !hooked   ? "area setup hook failed: each game lays out its own crowd"
                         : g_seed ? "each crowd area is laid out from a seed made from its place, the same in both games"
                                  : "each game lays out its own crowd (CROWD_SEED=0); setups are logged",
        g_sync ? "the host's crowd drives the friend's (CROWD_SYNC=1; needs AI_NEAREST_PLAYER=1 for its hooks)"
               : "each game's crowd runs on its own");
}

}  // namespace kh2coop
