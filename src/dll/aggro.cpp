// Aggro log (KH2COOP_AGGRO_LOG=1): pass-through hooks on the two functions
// that decide whom an enemy attacks (found 2026-10-05 with the write watch):
//   exe+0x411300 RecordAttacker(enemy, attacker): enemy+0xD38 = attacker;
//                if the attacker is valid and on team 1, enemy+0xD40 = attacker.
//   exe+0x3BE2B0 SetTarget(slot, mode, actor): slot = {cptr target, ...};
//                mode 0 = player, 1 = last party attacker (actor+0xD40), ...
// Logs who hits enemies (is it ever the Sora copy?) and a per-mode tally of
// the targets SetTarget picks. Finding (2026-10-05): the copy's mirrored
// attack motions never hit anything (0 RecordAttacker calls with the copy), so
// enemies can't pick it up through mode 1.
//
// KH2COOP_COPY_AGGRO=1 (works without the log): an enemy whose
// target slot (enemy+0xBF8, mode at +0xC04) holds Sora in modes 0-2 (player /
// last attacker / player) gets the Sora copy instead whenever the copy is
// closer: checked when SetTarget runs and every 10 frames over the entity list
// (enemies mostly pick a target once, when they appear).
//
// Downed players (DOWNED=1, default; works without COPY_AGGRO): an enemy whose
// target is a downed Sora (ours, or the copy of a downed peer) switches to the
// player who is still up, at the same two moments. User test 2026-10-06:
// enemies kept piling on the downed Sora while the other player was free.
// Except an enemy far from the player who is up (DOWNED_STAY=1, default): it stays on the downed one, so
// enemies stay where they are instead of crossing the map (TODO 1.39).

#include <windows.h>

#include <intrin.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "aggro.hpp"
#include "avatar_link.hpp"
#include "crowd_sync.hpp"
#include "common.hpp"
#include "downed.hpp"
#include "game.hpp"
#include "grab_sync.hpp"
#include "link_watch.hpp"
#include "liveness.hpp"
#include "puppet.hpp"
#include "reaction_sync.hpp"
#include "scene_sync.hpp"
#include "shared_move.hpp"
#include "watch.hpp"
#include "world_census.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uint8_t kRecordAttackerBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20};
constexpr std::uintptr_t kSetTarget = 0x3BE2B0;
constexpr std::uint8_t kSetTargetBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x57};
using game::kIsActorValid;                           // (actor) -> bool: in the entity list, not dying

// Enemies near the other player vanish on the host (TODO 1.4): an enemy's AI script checks how far
// "the player" (exe+0x2A105D0, = GetPartyMember(0)) is and, when too far, sinks back and is removed
// (fade +0xA08 down to 0 -> slot +0x38 -> exe+0x3B4700 sets +0x120 bit 28 -> removal check
// exe+0x3DAC30, lead: Volpestyle docs/ENEMY_PARITY.md); its group then makes it again. Session 13 and
// bench 2026-10-08: Shadows the friend's position spawned ~3300 units from the host's Sora lived ~3 s
// each (appear 44, fall, land, sink 45), 16 in 12 s; with the player pointer set to the copy for 12 s,
// 4 stayed the whole time and fought. KH2COOP_AI_NEAREST_PLAYER=1 (default): during the update of an
// enemy closer to the Sora copy (see AggroPlayerSwapFor), the player pointer is the copy. Until 2026-10-30 only
// past kSwapMinDist from our Sora: the 1000 Heartless left long before that (F397). Also while the other player is downed (user, 2026-10-08): the
// enemies near them stay instead of sinking away and coming back (two-PC test: 6 Shadows in a row while
// the friend was down, each "gone" one paid the friend EXP and drops). Who they attack is still
// MaybeRetarget's job (a downed player isn't kept as the target).
// The swap is made around the enemy's actor update (puppet.cpp) and around every run of its AI
// script (exe+0x41B400, called by the VM exe+0x3E1C80 / 0x3E1410 with the script thread in rcx, owner
// actor at thread+0x60), which also happens outside the actor update: with the update alone the
// Shadows still sank after 4-8 s (bench).
// Bosses (model B_...) are left out (KH2COOP_AI_NEAREST_PLAYER_BOSSES=0, default): their scripts run whole phases
// around "the player" (grabs, reaction commands, scenes). Final Xemnas, extra copy, two-copy bench 2026-10-13
// (session 32, `test_extra_copy.py xend`): with the swap, the host's game stuck on a white loading screen after
// scene re_b_ex170-61 in 2 of 2 runs and the friend's Xemnas never asked for its scenes (-11, -40, -50, -60);
// with the swap off (1 run) or bosses left out (2 runs) the host went on to -70 / -71 / -72 every time.
constexpr float kSwapMinDist = 1500.0f;
constexpr std::uintptr_t kAiRun = 0x41B400;
constexpr std::uint8_t kAiRunBytes[] = {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54};
using PFN_AiRun = int(__fastcall*)(std::uintptr_t, void*, void*, void*);
PFN_AiRun g_realAiRun = nullptr;
using PFN_RecordAttacker = void(__fastcall*)(std::uintptr_t, std::uintptr_t);
using PFN_SetTarget = void(__fastcall*)(std::uint32_t*, int, std::uintptr_t);
using PFN_IsActorValid = bool(__fastcall*)(std::uintptr_t);
using PFN_EncodeHandle = std::uint32_t(__fastcall*)(std::uintptr_t);
bool g_copyAggro = false;
bool g_downedAggro = false;          // DOWNED=1: never keep a downed player as the target
std::uint32_t g_offDowned = 0;
// TODO 1.39 (user, 2026-10-08): one player down and the enemy far (kSwapMinDist) from the one still up:
// it stays on the downed player (whose hits are dropped) instead of crossing the map. Bench 2026-10-08:
// emptying its target instead left the Shadows running in place against a wall (their AI asked for a new
// target ~1000 times a second, exe+0x4319D0 -> SetTarget mode 2), so that was dropped.
bool g_downedStay = false;
std::uint32_t g_stayed = 0;
bool g_aggroLog = false;
std::uint32_t g_hostTargetsSet = 0;  // friend: our enemies' targets set to the host's pick (FollowHostTarget)
std::uint32_t g_retargeted = 0, g_noCopy = 0, g_notCloser = 0;
PFN_RecordAttacker g_realRecordAttacker = nullptr;
PFN_SetTarget g_realSetTarget = nullptr;
bool g_nearestPlayerAi = false;
bool g_swapBosses = false;
std::uint32_t g_bossSwapsSkipped = 0;
// One brain (TODO 1.62, you 2026-10-13: bosses go for the nearest player): a boss's "player" (what its script grabs,
// aims at and offers reaction commands to, reaction_sync.cpp) is the nearer Sora, ours or the friend's copy. It
// switches only when the other one is nearer by kBossMargin, at most every kBossHoldMs, never while the boss is in
// a reaction command (it offered one in the last second), and never to a downed player while the other is up.
// A boss that strikes or grabs a player (a script's trap_attack_strike, grab sync's grab and let go) keeps that
// player for kBossActHoldMs after each such call, so a move in steps ends on the player it started on (Armored
// Xemnas II: his push grabs with attack 269, then throws with 1703 + 1704 1.5 s later; the switch to the nearer
// player right after 269 threw the host's Sora instead and left the friend's close, 2026-10-14). An attached boss
// (Xemnas on the dragon) is measured from where it is drawn: its own place is (0, 0, 0) then. A player its script
// holds (hooked) stays its player until the let-go, unless down (TODO 1.191).
// BOSS_NEAREST_PLAYER=0: bosses keep our Sora as the player, as before.
bool g_bossNearest = false;
std::uint32_t g_xemnasOnUs = 0;
constexpr float kBossMargin = 300.0f;
constexpr std::uint64_t kBossHoldMs = 4000;
// TODO 1.371: with nothing heard from the friend for this long its copy stands where it was last: no enemy or boss
// changes to it for being nearer until the link is back.
constexpr std::uint32_t kStalePlaceMs = 500;
// shortcut: "the boss's move in steps is over" is guessed as 2 s after its last strike or grab (host only, no lag in
// it); a longer chain of strikes switches player mid-move (a hold now uses the real hook, TODO 1.191). Real state:
// the boss script's current attack or act. TODO 8.11.
constexpr std::uint64_t kBossActHoldMs = 2000;
struct BossPick {
    std::uintptr_t boss;
    bool copy;
    std::uint64_t since;  // GetTickCount64 of the last switch
    std::uint64_t holdUntil;  // a strike or grab on its player: kept until then
};
std::uint32_t g_bossActHolds = 0;
BossPick g_bossPicks[64] = {};  // as many as world sync's enemies: with more bosses' objects than places, no pick was held
std::uint32_t g_bossSwitches = 0;
std::uint32_t g_aiSwaps = 0;  // enemy updates run with the copy as the player

std::uint64_t g_frame = 0;
int g_attackerLogs = 0;
constexpr int kMaxAttackerLogs = 150;
// tally[mode 0..7][class 0 none, 1 Sora, 2 companion, 3 copy, 4 other]
std::uint32_t g_tally[8][5] = {};
std::uint32_t g_copyAttacks = 0, g_copyAsPartyAttacker = 0;

const char* Model(std::uintptr_t actor, char* out) {
    strcpy_s(out, 33, "?");
    __try {
        std::uintptr_t exe = ExeBase();
        auto row = *reinterpret_cast<const std::uintptr_t*>(actor + 0x918);
        if (row > exe && row < exe + 0x3000000) {
            std::memcpy(out, reinterpret_cast<const void*>(row + 8), 32);
            out[32] = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return out;
}

// Final Xemnas: the story one (B_EX170_LAST) and Data Xemnas's second part (B_EX170_LAST_LV99), the same fight and
// the same Riku grab (your two-PC Data Xemnas run 2026-10-16: the rule matched only the story name, Data Xemnas
// grabbed the friend's copy and the host crashed at exe+0x1A8E67 as on the session 35 bench).
bool IsFinalXemnas(const char* model) {
    return std::strncmp(model, "B_EX170_LAST", 12) == 0 && (model[12] == 0 || model[12] == '_');
}

// A boss by its name, or by the game's own object type (row +4: 3 boss, 12 large boss): Marluxia is N_CM000_BTL, Sephiroth
// N_HB630 (TODO 1.496). Not a boss's field pieces (F_...), which have those types too: those keep the enemies' rule.
bool NamedBoss(const char* model) { return model[0] == 'B' && model[1] == '_'; }
bool TypedBoss(std::uintptr_t actor, const char* model) {
    std::uintptr_t row = 0;
    std::uint8_t type = 0;
    return !NamedBoss(model) && model[0] != 'F' && ReadAny(actor + game::kObjRow, &row) && row && ReadAny(row + 4, &type) &&
           (type == 3 || type == 12);
}

bool IsPlayerClass(std::uintptr_t actor) {
    __try {
        std::uintptr_t exe = ExeBase();
        auto row = *reinterpret_cast<const std::uintptr_t*>(actor + 0x918);
        return row > exe && row < exe + 0x3000000 && *reinterpret_cast<const std::uint8_t*>(row + 4) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int ActorClass(std::uintptr_t a) {
    if (!a) return 0;
    std::uintptr_t exe = ExeBase();
    std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(exe + game::kListHead);
    if (a == sora) return 1;
    for (int i = 0; i < 2; ++i)
        if (a == *reinterpret_cast<const std::uintptr_t*>(exe + game::kFriendSlots + 8 * i)) return 2;
    return IsPlayerClass(a) ? 3 : 4;
}

std::uint32_t Team(std::uintptr_t a) {
    __try {
        return *reinterpret_cast<const std::uint32_t*>(a + 0x4DC);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0xFFFFFFFF;
    }
}

void __fastcall HookRecordAttacker(std::uintptr_t enemy, std::uintptr_t attacker) {
    g_realRecordAttacker(enemy, attacker);
    WorldSyncAttackerRecorded(enemy, attacker);
    if (!g_aggroLog) return;
    int cls = ActorClass(attacker);
    if (cls == 3) {
        ++g_copyAttacks;
        if (DecodeHandle(*reinterpret_cast<const std::uint32_t*>(enemy + 0xD40)) == attacker) ++g_copyAsPartyAttacker;
    }
    if (g_attackerLogs >= kMaxAttackerLogs) return;
    ++g_attackerLogs;
    char model[33];
    bool valid = attacker && reinterpret_cast<PFN_IsActorValid>(ExeBase() + kIsActorValid)(attacker);
    static const char* kClass[] = {"none", "Sora", "companion", "Sora copy", "other"};
    Log("aggro: enemy exe+0x%llX hit by %s 0x%llX (model %s, team %d, valid %d); +0xD40 now %s",
        static_cast<unsigned long long>(enemy - ExeBase()), kClass[cls], static_cast<unsigned long long>(attacker),
        Model(attacker, model), static_cast<int>(Team(attacker)), valid ? 1 : 0,
        kClass[ActorClass(DecodeHandle(*reinterpret_cast<const std::uint32_t*>(enemy + 0xD40)))]);
}

float Dist2(std::uintptr_t a, std::uintptr_t b) {
    auto pa = reinterpret_cast<const float*>(a + game::kActorPlace);
    auto pb = reinterpret_cast<const float*>(b + game::kActorPlace);
    float dx = pa[0] - pb[0], dy = pa[1] - pb[1], dz = pa[2] - pb[2];
    return dx * dx + dy * dy + dz * dz;
}

bool PeerDowned() {
    PeerPose p;
    return AvatarLinkPeerNow(p) && p.downed;
}

// Down or still in its get-up: control isn't back yet (user, 2026-10-08: waiting enemies wake up then).
bool PeerNotBackYet() {
    PeerPose p;
    return AvatarLinkPeerNow(p) && (p.downed || p.gettingUp);
}

// TODO 5.5a (DECISIONS row 160, your pick 2026-12-11, option a): in a running mission (a forced or boss fight) with one
// Sora down or getting up and the other up, enemies neither wait by the downed one nor stay on it: every enemy's player
// is the up one (two PCs 2026-12-10: Sephiroth's fire pillars stayed up while he waited). Free roam keeps the wait.
// Host only (the friend's enemies don't think). 0: not that case; 1: our Sora up; 2: the copy up.
// Not for Final Xemnas (always our Sora: his grab of the copy crashed this game, F196, F302) nor for an enemy holding
// a Sora (it stays on the one it holds, F446).
std::uintptr_t AttachedTo(std::uintptr_t a);
int MissionUpSora(std::uintptr_t enemy) {
    const std::uintptr_t copy = PuppetCloneActor();
    if (!AvatarLinkIsHost() || !copy || !SceneSyncMissionRunning()) return 0;
    char model[33];
    const std::uintptr_t sora = ReadExe<std::uintptr_t>(game::kListHead);
    if (IsFinalXemnas(Model(enemy, model)) || AttachedTo(copy) == enemy || (sora && AttachedTo(sora) == enemy)) return 0;
    const bool soraDown = DownedIsDown(), copyDown = PeerNotBackYet();
    static bool told = false;
    if (soraDown == copyDown) {
        told = false;
        return 0;
    }
    if (!told) {
        told = true;
        Log("aggro: %s down in a mission: enemies keep thinking and go for %s (TODO 5.5a)",
            soraDown ? "our Sora" : "the copy", soraDown ? "the copy" : "our Sora");
    }
    return soraDown ? 2 : 1;
}

// TODO 1.42 (user, 2026-10-08): a companion (Goofy, Donald) who is up counts like the player still up, so it
// wakes waiting enemies near it and they turn on it; a knocked-out one (HP 0, collapse 54, get-up 55) doesn't.
// Mirrored companions on the friend's PC copy the host's position, HP and motion, so both games agree.
// The nearest such companion within kSwapMinDist of the enemy, or 0.
std::uintptr_t NearUpCompanion(std::uintptr_t enemy) {
    std::uintptr_t exe = ExeBase(), best = 0;
    std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(exe + game::kListHead), copy = PuppetCloneActor();
    float bestD = kSwapMinDist * kSwapMinDist;
    for (int i = 0; i < 2; ++i) {
        std::uintptr_t c = *reinterpret_cast<const std::uintptr_t*>(exe + game::kFriendSlots + 8 * i);
        if (!c || c == sora || c == copy || Team(c) != 1) continue;
        if (!reinterpret_cast<PFN_IsActorValid>(exe + kIsActorValid)(c)) continue;
        auto stats = *reinterpret_cast<const std::uintptr_t*>(c + game::kActorStats);
        if (!stats || *reinterpret_cast<const std::int32_t*>(stats) <= 0) continue;
        std::uint32_t motion = *reinterpret_cast<const std::uint32_t*>(c + game::kActorMotion);
        if (motion == 54 || motion == 55) continue;
        float d = Dist2(enemy, c);
        if (d < bestD) {
            bestD = d;
            best = c;
        }
    }
    return best;
}

// In a player-target slot (modes 0-2): a downed player -> the other player if
// that one is up; with COPY_AGGRO, Sora -> copy when the copy is closer.
// Friend (one brain): the host's enemy goes for a player; our copy of it goes for the same one here (TODO 1.80: Data
// Xigbar's shots, which copy his target slot when they start, flew at the host's copy because COPY_AGGRO had put it
// there when it was closer). host 1 = the host's Sora (our copy of it), 2 = the friend (our Sora). True = set.
bool FollowHostTarget(std::uint32_t* slot, std::uintptr_t enemy) {
    if (AvatarLinkIsHost()) return false;
    int host = WorldSyncHostTargetOf(enemy);
    if (!host) return false;
    std::uintptr_t want = host == 2 ? *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead) : PuppetCloneActor();
    if (!want) return false;
    if (DecodeHandle(slot[0]) != want) {
        slot[0] = reinterpret_cast<PFN_EncodeHandle>(ExeBase() + game::kEncodeHandle)(want);
        slot[1] = 0;
        ++g_hostTargetsSet;
    }
    return true;
}

// EXCEPTION TABLE of 'a boss goes for the nearer player' (the gates: docs/DECISIONS.md 'Exceptions to the general rules';
// your pick 2026-12-24, TODO 1.374): a boss one player took something from goes only for that Sora until he has it back.
// He has it back once his script ends its hooked motion set (+0x160: set at the end of the steal, cleared as the
// take-back starts, L2514). While that Sora is down or gone he picks as usual. At 5 rows, rethink.
constexpr const char* kThiefBosses[] = {
    // Roxas, story and Data (one script): 'The End' (672) takes his two Keyblades. His own thread swings them for 'the
    // player' and his take-back grabs 'the player' (F1138, F1579), so both went to whoever he went for by then.
    "B_EX390",
};

// Host: the Sora (1 ours, 2 the copy) `boss` was robbed by and goes for, 0 none. toldBoss is only compared, for the log.
int KeybladeThief(std::uintptr_t boss) {
    std::uintptr_t set = 0;
    if (!boss || !ReadAny(boss + game::kActorHookedSet, &set)) return 0;
    static std::uintptr_t toldBoss = 0;
    static int told = 0;
    if (!set && boss == toldBoss) {
        toldBoss = 0;
        Log("aggro: the robbed boss has it back: he goes for the nearer player again (TODO 1.374)");
    }
    char model[33];
    bool row = false;
    if (set && reinterpret_cast<PFN_IsActorValid>(ExeBase() + kIsActorValid)(boss)) {
        Model(boss, model);
        for (const char* m : kThiefBosses) row |= std::strcmp(model, m) == 0;
    }
    if (!row) return 0;
    int thief = GrabSyncLastHooked(boss);  // 0 on the friend's PC
    if (thief == 2 && ((!PuppetCloneActor() && !PuppetCopyPaused()) || (g_downedAggro && PeerDowned()))) thief = 0;
    if (thief == 1 && g_downedAggro && DownedIsDown()) thief = 0;
    if (boss != toldBoss || thief != told)
        Log("aggro: boss %s was robbed: he goes %s (TODO 1.374)", model,
            thief == 2   ? "only for the friend's copy until he has it back"
            : thief == 1 ? "only for our Sora until he has it back"
                         : "for whoever he picks: the thief is down or gone");
    toldBoss = boss;
    told = thief;
    return thief;
}

// Host, TODO 1.508 (F1737): an object with a script whose only RC is Examine (an Absent Silhouette's portal) switches that
// prompt off while its target is over 500 away. The prompt is one for both games, so it measures from the nearer Sora.
constexpr std::uint16_t kRcExamine = 131;
bool ExamineOnly(std::uintptr_t actor) {
    if (!AvatarLinkIsHost() || !ReadAt<std::uintptr_t>(actor + game::kActorMainScript) || Team(actor) == 2 ||
        WorldSyncIsNpc(actor))
        return false;
    const std::uintptr_t data = ReadAt<std::uintptr_t>(actor + game::kActorCollision);
    const std::int32_t rows = data ? ReadAt<std::int32_t>(data) : 0;
    bool examine = false;
    for (std::int32_t i = 0; i < rows && i < 256; ++i) {
        const std::uintptr_t row = data + 0x40 + 0x14 * static_cast<std::uintptr_t>(i);
        const std::uint8_t kind = ReadAt<std::uint8_t>(row + 4);
        if (kind != 5 && kind != 14) continue;
        if (kind == 14 || ReadAt<std::uint16_t>(row + 2) != kRcExamine) return false;
        examine = true;
    }
    return examine;
}

void MaybeRetarget(std::uint32_t* slot, int mode, std::uintptr_t enemy) {
    if (FollowHostTarget(slot, enemy)) return;
    if (mode < 0 || mode > 2) return;
    std::uintptr_t target = DecodeHandle(slot[0]);
    if (!target) return;
    std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
    std::uintptr_t copy = PuppetCloneActor();
    if (target != sora && (!copy || target != copy)) return;
    bool soraUp = !(g_downedAggro && DownedIsDown());
    bool copyUp = copy && !(g_downedAggro && PeerDowned());
    std::uintptr_t want = target;
    char name[33];
    if (ExamineOnly(enemy)) {
        want = AggroPlayerSwapFor(enemy) ? copy : sora;
        static int told = 0;
        if (want != target && told++ < 40) {
            char model[33];
            Log("aggro: %s measures its Examine prompt from %s, the nearer player (TODO 1.508)", Model(enemy, model),
                want == copy ? "the friend's copy" : "our Sora");
        }
    } else if (g_downedStay && copy && soraUp != copyUp && !MissionUpSora(enemy) &&
        Dist2(enemy, soraUp ? sora : copy) >= kSwapMinDist * kSwapMinDist) {
        std::uintptr_t companion = NearUpCompanion(enemy);
        want = companion ? companion : soraUp ? copy : sora;
    } else if (soraUp && GrabSyncHostLeads(enemy)) {
        want = sora;  // its opening grab takes a target that is also 'the player' (BossOnCopy; kBothGrabs, F1016)
    } else if (const int thief = KeybladeThief(enemy)) {
        if (thief == 1 || copy) want = thief == 1 ? sora : copy;
    } else if (soraUp && copyUp && WorldSyncIsNpc(enemy)) {
        // NPCs follow the nearer Sora both ways (your pick 2026-11-01, TODO 1.163): an enemy, once on the copy, stays
        // there; BC's helpers then kept the friend's Sora all the minigame (bench 2026-11-01 15:26 and 15:32).
        want = AggroPlayerSwapFor(enemy) ? copy : sora;
    } else if (g_bossNearest && soraUp && copyUp && AvatarLinkIsHost() &&
               ((NamedBoss(Model(enemy, name)) && !IsFinalXemnas(name)) || TypedBoss(enemy, name))) {
        // Its target is its player, both ways: Marluxia's script asks for the target, hardly ever 'the player' (TODO 1.496).
        // The B_ ones' too: theirs only went to the copy, never back, and most pick once a fight (issue 12, TODO 1.552). Not
        // Final Xemnas: 'the player' is always our Sora for his grab, his attacks go for the target.
        want = AggroPlayerSwapFor(enemy) ? copy : sora;
    } else if (target == sora) {
        if (!soraUp && copyUp) {
            want = copy;
        } else if (g_copyAggro && soraUp) {
            if (!copy) ++g_noCopy;
            else if (!copyUp || AvatarLinkPeerAgeMs() > kStalePlaceMs || Dist2(enemy, copy) >= Dist2(enemy, sora)) ++g_notCloser;
            else want = copy;
        }
    } else if (!copyUp && soraUp) {
        want = sora;
    }
    if (want == target) return;
    if (g_downedStay && ((want == sora && !soraUp) || (want == copy && !copyUp))) ++g_stayed;
    slot[0] = reinterpret_cast<PFN_EncodeHandle>(ExeBase() + game::kEncodeHandle)(want);
    slot[1] = 0;
    ++g_retargeted;
    if ((target == sora && !soraUp) || (target == copy && !copyUp)) ++g_offDowned;
}

// TODO 1.519 (your pick 2026-12-29): a target an enemy's script saved (1/131) follows DECISIONS row 160 too. Sephiroth aims
// all 60 meteors, 10 s of them, with the one his Meteor thread saved at its start. By pool slot, the enemy that saved it:
// 1/131 is the pool's only taker (L2618), so a slot used again is noted again.
live::Held g_savedBy[game::kTargetSlots] = {};

// EXCEPTION TABLE: a boss whose saved targets follow his player of now. Vexen saves one for his circle as he makes it and keeps
// it for most of the fight; his bar fills only while his player of now stands in it, so after a switch neither player's place
// counted (L2643, TODO 1.232). At 5 rows, rethink.
constexpr const char* kSavedFollow[] = {"N_CM040_BTL"};

void RetargetSaved() {
    const std::uintptr_t sora = ReadExe<std::uintptr_t>(game::kListHead), copy = PuppetCloneActor();
    for (int i = 0; i < game::kTargetSlots; ++i) {
        const std::uintptr_t by = g_savedBy[i].at;
        if (!by) continue;
        if (!live::Unmoved(g_savedBy[i])) {
            g_savedBy[i] = {};
            continue;
        }
        char model[33];
        Model(by, model);
        int up = MissionUpSora(by);
        const bool follows = !up && copy && std::any_of(std::begin(kSavedFollow), std::end(kSavedFollow),
                                                        [&](const char* m) { return !std::strcmp(m, model); });
        if (follows) up = AggroPlayerSwapFor(by) ? 2 : 1;
        auto* saved = reinterpret_cast<std::uint32_t*>(ExeBase() + game::kTargetPool + game::kTargetSize * i);
        if (!up || !sora || DecodeHandle(saved[0]) != (up == 1 ? copy : sora)) continue;
        saved[0] = reinterpret_cast<PFN_EncodeHandle>(ExeBase() + game::kEncodeHandle)(up == 1 ? sora : copy);
        saved[1] = 0;
        static std::uint32_t told = 0;
        if (told++ < 60)
            Log("aggro: %s's saved target (slot %d) goes from %s to %s", model, i,
                follows ? "the player he left" : "the downed player", up == 1 ? "our Sora" : "the copy");
    }
}

void RetargetAll() {
    std::uintptr_t exe = ExeBase();
    std::uintptr_t a = *reinterpret_cast<const std::uintptr_t*>(exe + game::kListHead);
    for (int n = 0; a && n < 512; ++n, a = DecodeHandle(*reinterpret_cast<const std::uint32_t*>(a + game::kNextActor))) {
        if (*reinterpret_cast<const std::uint32_t*>(a + 0x4DC) != 2 && !WorldSyncIsNpc(a) && !ExamineOnly(a)) continue;
        auto slot = reinterpret_cast<std::uint32_t*>(a + game::kActorTarget);
        MaybeRetarget(slot, static_cast<int>(slot[3]), a);
    }
}

void __fastcall HookSetTarget(std::uint32_t* slot, int mode, std::uintptr_t actor) {
    g_realSetTarget(slot, mode, actor);
    if ((g_copyAggro || g_downedAggro) && actor) MaybeRetarget(slot, mode, actor);
    int m = mode >= 0 && mode < 8 ? mode : 7;
    ++g_tally[m][ActorClass(DecodeHandle(slot[0]))];
}

}  // namespace

namespace {
std::uintptr_t AttachedTo(std::uintptr_t a) { return DecodeHandle(*reinterpret_cast<const std::uint32_t*>(a + game::kActorParent)); }
constexpr std::uintptr_t kRidden = 0x9D8;  // the handle of the object this actor rides, set by the game each frame (F547)
std::uintptr_t Ridden(std::uintptr_t a) { return DecodeHandle(*reinterpret_cast<const std::uint32_t*>(a + kRidden)); }

// A field object's script taking the copy as its player because only the copy rides it (TODO 1.193): once per object.
std::uintptr_t g_rideFollows[16] = {};
int g_rideFollowNext = 0;
void NoteRideFollows(std::uintptr_t actor) {
    for (std::uintptr_t x : g_rideFollows)
        if (x == actor) return;
    g_rideFollows[g_rideFollowNext++ % 16] = actor;
    char model[33];
    if (g_rideFollowNext <= 60)
        Log("aggro: %s has the friend's copy as its player: the copy rides it and our Sora doesn't (TODO 1.193)",
            Model(actor, model));
}

// Where an actor is: its place, or for one attached to another (+0x6A0) where it is drawn (world matrix row 3).
const float* Where(std::uintptr_t a) {
    if (*reinterpret_cast<const std::uint32_t*>(a + game::kActorParent)) return reinterpret_cast<const float*>(a + 0x40 + 48);
    return reinterpret_cast<const float*>(a + game::kActorPlace);
}
float DrawnDist(std::uintptr_t a, std::uintptr_t b) {
    const float *pa = Where(a), *pb = Where(b);
    float dx = pa[0] - pb[0], dy = pa[1] - pb[1], dz = pa[2] - pb[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

BossPick* FindPick(std::uintptr_t boss, BossPick** oldest) {
    BossPick* p = nullptr;
    *oldest = &g_bossPicks[0];
    for (BossPick& b : g_bossPicks) {
        if (b.boss == boss) p = &b;
        if (b.since < (*oldest)->since) *oldest = &b;
    }
    return p;
}

// TODO 1.370 (your picks 2026-12-04; F1114-F1117, F1119, F1128): a boss's effect bound onto a Sora with 1/149's 4th
// argument 0 is one its own script keeps and ends (L2240): story and Data Xemnas's mark (effect 29), Lingering Will's
// command lock (L2239). The mark stays on the Sora it was bound to while the drain, its tether and Facedown follow "the
// player" of each tick (F1115), so while such a bind lives the boss's player is that Sora: no nearer-player switch, no
// act hold or follow-up offer for the other one. No cap, as in solo (F1128). Not a bind made while the boss holds a
// Sora (Larxene's effect 9 inside her grab, F1119). Ends: its script's 0/44, 0/51, 0/52 or 0/85 on the handle, the
// effect gone (its part cleared or changed, F268), that Sora gone (the copy replaced), the room changed, the boss gone
// (the game's own check) or another model at its address. While that Sora is down the hold pauses (the boss picks as
// before) and comes back with its revive (your pick 2026-12-05).
struct MarkHold {
    std::uintptr_t boss;
    char model[33];       // the boss's model at the bind
    std::uint32_t fx;     // the bound effect's handle, as its script holds it
    std::uintptr_t part;  // the effect's part at the bind (the liveness rule: cleared or changed once it's gone)
    std::uintptr_t sora;  // the copy it went onto (compared only); our Sora isn't compared: a Drive swaps its actor (F78)
    bool onCopy;
    std::uint16_t room;   // world and room at the bind
    bool paused;          // that Sora is down: no hold until it's up
};
MarkHold g_marks[4] = {};
std::uint32_t g_markLogs = 0;      // start and end lines
std::uint32_t g_markDropLogs = 0;  // 'its player stays' lines, apart so a long mark can't use up the start and end lines
constexpr std::uintptr_t kFxPart = 0x30;  // an effect's part (world_census.cpp, F268)

void EndMark(MarkHold& m, const char* why) {
    if (g_markLogs++ < 200)
        Log("aggro: boss %s's bind on %s ended (%s): its player is picked as before (TODO 1.370)", m.model,
            m.onCopy ? "the friend's copy" : "our Sora", why);
    m = {};
}

// The Sora a live bind of `boss` holds, or the one who robbed it: 1 our Sora, 2 the copy, 0 none (an ended bind is
// cleared here).
int LiveMark(std::uintptr_t boss) {
    for (MarkHold& m : g_marks) {
        if (!boss || m.boss != boss) continue;
        char model[33];
        std::uint16_t room = 0;
        std::uintptr_t part = 0;
        const std::uintptr_t fx = DecodeHandle(m.fx);
        // The copy while paused (no update for a few frames) is still the same copy, not gone.
        const std::uintptr_t copy = m.onCopy ? (PuppetCloneActor() ? PuppetCloneActor() : PuppetCopyPaused()) : 0;
        const char* why = !reinterpret_cast<PFN_IsActorValid>(ExeBase() + kIsActorValid)(boss) ? "the boss is gone"
                          : std::strcmp(Model(boss, model), m.model)                       ? "another actor at its place"
                          : !ReadAny(ExeBase() + game::kNow, &room) || room != m.room      ? "the room changed"
                          : !fx || !ReadAny(fx + kFxPart, &part) || part != m.part         ? "its effect is gone"
                          : m.onCopy && copy != m.sora                                    ? "the copy is gone"
                                                                                           : nullptr;
        if (why) {
            EndMark(m, why);
            continue;
        }
        const bool down = g_downedAggro && (m.onCopy ? PeerDowned() : DownedIsDown());
        if (down != m.paused && g_markLogs++ < 200)
            Log("aggro: boss %s's bind on %s %s (TODO 1.370)", m.model, m.onCopy ? "the friend's copy" : "our Sora",
                down ? "paused: that Sora is down, its player is picked as before" : "back: that Sora is up again");
        m.paused = down;
        return down ? 0 : m.onCopy ? 2 : 1;
    }
    return KeybladeThief(boss);
}

// The boss's player now: true = the copy (see g_bossNearest).
bool BossOnCopy(std::uintptr_t boss, std::uintptr_t sora, std::uintptr_t copy, const char* model) {
    std::uint64_t now = GetTickCount64();
    BossPick* oldest;
    BossPick* p = FindPick(boss, &oldest);
    bool soraUp = !(g_downedAggro && DownedIsDown()), copyUp = !(g_downedAggro && PeerDowned());
    // A kBothGrabs boss leads with our Sora until its first grab of it is let go; before the holds below, so no press
    // of the friend's or grab can flip it (TODO 1.338 step 2; MaybeRetarget keeps its target on our Sora too).
    if (soraUp && GrabSyncHostLeads(boss)) {
        if (!p || p->copy) {
            if (!p) p = oldest;
            *p = {boss, false, now, 0};
        }
        return false;
    }
    // Its bind's Sora (TODO 1.370), before the act hold: a strike on the other one mustn't move its drain. A grab of
    // the other Sora during it goes on below.
    const int marked = LiveMark(boss);
    if (marked) {
        const int held = GrabSyncHolding(boss);
        if (!held || held == marked) {
            const bool onCopy = marked == 2;
            if (!p) {
                p = oldest;
                *p = {boss, onCopy, now, 0};
            } else if (p->copy != onCopy) {
                p->copy = onCopy;
                p->since = now;
            }
            return onCopy;
        }
    }
    if (p && now < p->holdUntil && !(marked && GrabSyncHolding(boss))) return p->copy;  // its grab of the other one wins
    // The player its script holds (hooked, grab sync's victim) stays its player until the let-go, unless that one is
    // down (TODO 1.191, your picks 2026-11-13; F532: the Hydra's player poll freed Urninator's attack when we switched
    // to the nearer Sora off the flung, still-hooked copy).
    if (int held = GrabSyncHolding(boss)) {
        bool onCopy = held == 2;
        if (onCopy ? copyUp : soraUp) {
            if (!p || p->copy != onCopy) {
                if (!p) p = oldest;
                *p = {boss, onCopy, now, 0};
                if (g_bossSwitches++ < 60)
                    Log("aggro: boss %s holds %s: keeps it as its player until the let-go", model,
                        onCopy ? "the friend's copy" : "our Sora");
            }
            return onCopy;
        }
    }
    float ds = DrawnDist(boss, sora), dc = DrawnDist(boss, copy);
    const bool fresh = AvatarLinkPeerAgeMs() <= kStalePlaceMs;
    bool want = !soraUp && copyUp ? true : !copyUp && soraUp ? false : fresh ? dc < ds : p && p->copy;
    if (!p) {
        p = oldest;
        *p = {boss, want, now, 0};
        static std::uint32_t told = 0;
        if (told++ < 300)
            Log("aggro: boss %s goes for the nearer player: %s (ours %.0f away, the copy %.0f)", model,
            want ? "the friend's copy" : "our Sora", ds, dc);
        return want;
    }
    if (want == p->copy || ReactionSyncBusy(boss)) return p->copy;
    bool forced = (p->copy && !copyUp && soraUp) || (!p->copy && !soraUp && copyUp);
    bool nearer = p->copy ? ds + kBossMargin < dc : dc + kBossMargin < ds;
    if (!forced && (!nearer || now - p->since < kBossHoldMs)) return p->copy;
    p->copy = want;
    p->since = now;
    if (g_bossSwitches++ < 60)
        Log("aggro: boss %s now goes for %s (ours %.0f away, the copy %.0f%s)", model,
            want ? "the friend's copy" : "our Sora", ds, dc, forced ? ", the other player is down" : "");
    return want;
}
}  // namespace

void AggroBossActedOn(std::uintptr_t boss, bool copy, const char* what) {
    if (!g_bossNearest || !boss) return;
    char model[33];
    if (!NamedBoss(Model(boss, model)) && !TypedBoss(boss, model)) return;  // bosses only (BossOnCopy)
    if (const int marked = LiveMark(boss)) {  // its bind's Sora stays its player (TODO 1.370)
        if ((marked == 2) != copy && g_markDropLogs++ < 40)
            Log("aggro: boss %s %s %s: its player stays %s, the Sora its bind is on (TODO 1.370)", model, what,
                copy ? "the friend's copy" : "our Sora", marked == 2 ? "the friend's copy" : "our Sora");
        if ((marked == 2) != copy) return;
    }
    std::uint64_t now = GetTickCount64();
    BossPick* oldest;
    BossPick* p = FindPick(boss, &oldest);
    bool changed = !p || p->copy != copy;
    if (!p) {
        p = oldest;
        *p = {boss, copy, now, 0};
    } else if (p->copy != copy) {
        p->copy = copy;
        p->since = now;
    }
    p->holdUntil = now + kBossActHoldMs;
    if (changed || g_bossActHolds < 20) {
        ++g_bossActHolds;
        if (g_bossActHolds <= 60)
            Log("aggro: boss %s %s %s: keeps it as its player for %llu s%s", model, what,
                copy ? "the friend's copy" : "our Sora", static_cast<unsigned long long>(kBossActHoldMs / 1000),
                changed ? " (switched to it)" : "");
    }
}

void AggroAfterEffectBind(std::uintptr_t boss, std::uintptr_t onto, std::uint32_t keep, std::uint32_t fxHandle) {
    if (!g_bossNearest || keep != 0 || !boss || !onto || !AvatarLinkIsHost()) return;
    char model[33];
    if ((!NamedBoss(Model(boss, model)) && !TypedBoss(boss, model)) || IsFinalXemnas(model)) return;  // bosses (BossOnCopy)
    const std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
    const std::uintptr_t copy = PuppetCloneActor();
    if (onto != sora && (!copy || onto != copy)) return;
    if (GrabSyncHolding(boss)) return;  // a bind inside its own grab (Larxene's effect 9, F1119)
    const std::uintptr_t fx = DecodeHandle(fxHandle);
    std::uintptr_t part = 0;
    std::uint16_t room = 0;
    if (!fx || !ReadAny(fx + kFxPart, &part) || !part || !ReadAny(ExeBase() + game::kNow, &room)) return;
    for (MarkHold& m : g_marks) LiveMark(m.boss);  // ended ones cleared, so a free slot is a real one
    MarkHold* slot = nullptr;
    for (MarkHold& m : g_marks)
        if (m.boss == boss || (!slot && !m.boss)) slot = &m;
    if (!slot) slot = &g_marks[0];  // four bosses binding at once: the first one's hold gives way
    const bool onCopy = onto == copy;
    *slot = {boss, {}, fxHandle, part, onto, onCopy, room};
    std::memcpy(slot->model, model, sizeof(model));
    const std::uint64_t now = GetTickCount64();
    BossPick* oldest;
    BossPick* p = FindPick(boss, &oldest);
    if (!p) {
        p = oldest;
        *p = {boss, onCopy, now, 0};
    } else if (p->copy != onCopy) {
        p->copy = onCopy;
        p->since = now;
    }
    if (g_markLogs++ < 200)
        Log("aggro: boss %s bound an effect its script keeps onto %s (1/149, 4th argument 0): keeps it as its player "
            "until that effect ends (TODO 1.370)", model, onCopy ? "the friend's copy" : "our Sora");
}

void AggroEffectEnded(std::uint32_t fxHandle, int index) {
    char why[32];
    std::snprintf(why, sizeof(why), "its script's 0/%d", index);
    for (MarkHold& m : g_marks)
        if (m.boss && m.fx == fxHandle) EndMark(m, why);
}

int AggroMarkedOf(std::uintptr_t boss) { return g_bossNearest && AvatarLinkIsHost() ? LiveMark(boss) : 0; }

void AggroAfterTargetDup(std::uintptr_t maker, std::uint32_t saved) {
    const std::uintptr_t slot = DecodeHandle(saved), pool = ExeBase() + game::kTargetPool;
    if (slot < pool || slot >= pool + game::kTargetSlots * game::kTargetSize) return;
    g_savedBy[(slot - pool) / game::kTargetSize] = maker && Team(maker) == 2 ? live::TakeActor(maker) : live::Held {};
}

// EXCEPTION TABLE: a boss's safe spot, checked by his script for one player only. Here each player's own place counts (your pick
// 2026-12-31, issue 12, TODO 1.561). Zexion shows the real one of his three circles with effect 35 (1/22), asks for his player's
// place each frame (1/147) for 60 frames, 40 in the Data fight (0/3 counts them), then starts the meteors (2/67); within 300 of it
// in time, a shield comes up around it at once, a wall for whoever is still outside (your pick 2026-12-31: as in the game).
// A row: the boss, that effect. At 5 rows, rethink.
struct SafeSpot {
    const char* boss;
    std::uint32_t effect;
};
constexpr SafeSpot kSafeSpots[] = {{"B_EX370", 35}};
constexpr std::uint64_t kSpotFrames = 120;  // longer than any row's own time: only ends a spot whose 2/67 never comes
struct {
    live::Held by;        // compared with the script's own actor, live as it calls
    float at[3];
    std::uint64_t late;   // his count starts at this frame: the friend sees the spot a playback later, and we their step a trip later
    std::uint64_t until;  // 0: no spot
    float ours, theirs;   // the last distances (-1 not asked, or down)
} g_spot {};

bool AggroSpotCall(int table, int index, std::uint64_t* args, void(__fastcall* real)(std::uint64_t*)) {
    const bool shows = table == 1 && index == 22, asks = table == 1 && index == 147, counts = table == 0 && index == 3,
               over = table == 2 && index == 67;
    if ((!shows && !g_spot.until) || (!shows && !asks && !counts && !over) || !AvatarLinkIsHost()) return false;
    const std::uintptr_t by = WorldCensusScriptActor();
    if (!by) return false;
    if (shows) {
        char model[33];
        Model(by, model);
        for (const SafeSpot& row : kSafeSpots) {
            float at[3] = {};
            const std::uintptr_t place = DecodeHandle(static_cast<std::uint32_t>(args[2]));
            if (static_cast<std::uint32_t>(args[1]) != row.effect || std::strcmp(model, row.boss) || !place ||
                !ReadXyz(place, at))
                continue;
            const std::uint64_t late =
                PuppetCloneActor() ? (2ull * AvatarLinkTripMs() + static_cast<std::uint64_t>(AvatarLinkInterpMs())) * 60 / 1000 : 0;
            g_spot = {live::TakeActor(by), {at[0], at[1], at[2]}, g_frame + late, g_frame + late + kSpotFrames, -1.0f, -1.0f};
            Log("aggro: %s's safe spot is at (%.0f, %.0f): either player's place counts, %llu frames longer for the link", model,
                at[0], at[2], static_cast<unsigned long long>(late));
        }
        return false;
    }
    if (by != g_spot.by.at || !live::Unmoved(g_spot.by) || g_frame > g_spot.until) {
        if (by == g_spot.by.at || g_frame > g_spot.until) g_spot = {};
        return false;
    }
    if (over) {
        Log("aggro: the safe spot is over: our Sora %.0f from it, the other player %.0f (-1: down, or not here)", g_spot.ours, g_spot.theirs);
        g_spot = {};
        return false;
    }
    if (counts) {
        if (g_frame >= g_spot.late) return false;
        args[0] = 0x544C4640ull << 32;  // "@FLT" 0: his count waits
        return true;
    }
    // The actor he asks about, as the call itself finds it (the handle at +4 of what the argument names).
    const std::uintptr_t named = DecodeHandle(static_cast<std::uint32_t>(args[0]));
    std::uint32_t handle = 0;
    const std::uintptr_t asked = named && ReadAny(named + 4, &handle) ? DecodeHandle(handle) : 0;
    const std::uintptr_t sora = ReadExe<std::uintptr_t>(game::kListHead), copy = PuppetCloneActor();
    if (!asked || !copy || (asked != sora && asked != copy)) return false;
    real(args);
    const std::uintptr_t answer = DecodeHandle(static_cast<std::uint32_t>(args[0]));
    float ours[3] = {}, probe[3] = {};
    PeerPose pose {};
    const auto away = [](const float* p) { return std::hypot(p[0] - g_spot.at[0], p[2] - g_spot.at[2]); };
    g_spot.ours = !DownedIsLying() && ReadXyz(sora + game::kActorPlace, ours) ? away(ours) : -1.0f;
    // A silence isn't 'gone' (as PartnerUp, downed.cpp).
    g_spot.theirs = (LinkWaits() ? AvatarLinkPeerLast(pose) : AvatarLinkPeerNow(pose)) && pose.hasActor && !pose.downed ? away(pose.pos) : -1.0f;
    if (!answer || !ReadXyz(answer, probe) || (g_spot.ours < 0.0f && g_spot.theirs < 0.0f)) return true;
    const bool theirs = g_spot.ours < 0.0f || (g_spot.theirs >= 0.0f && g_spot.theirs < g_spot.ours);
    std::memcpy(reinterpret_cast<void*>(answer), theirs ? pose.pos : ours, sizeof(ours));
    return true;
}

void AggroTargetFreed(std::uint32_t saved) {
    const std::uintptr_t slot = DecodeHandle(saved), pool = ExeBase() + game::kTargetPool;
    if (slot >= pool && slot < pool + game::kTargetSlots * game::kTargetSize) g_savedBy[(slot - pool) / game::kTargetSize] = {};
}

void AggroRetargetNow(std::uintptr_t enemy) {
    if (!g_realSetTarget || !(g_copyAggro || g_downedAggro) || !enemy) return;
    auto slot = reinterpret_cast<std::uint32_t*>(enemy + game::kActorTarget);
    MaybeRetarget(slot, static_cast<int>(slot[3]), enemy);
}

int AggroTargetOf(std::uintptr_t actor) {
    __try {
        std::uintptr_t copy = PuppetCloneActor();
        if (!actor || !copy) return 0;
        char model[33];
        // (a boss known by its type: its target slot, which MaybeRetarget keeps on its player)
        if (g_bossNearest && NamedBoss(Model(actor, model))) {
            if (IsFinalXemnas(model)) return 1;  // always our Sora (AggroPlayerSwapFor)
            BossPick* oldest;
            if (BossPick* p = FindPick(actor, &oldest)) return p->copy ? 2 : 1;
        }
        std::uintptr_t t = DecodeHandle(*reinterpret_cast<const std::uint32_t*>(actor + game::kActorTarget));
        return t == copy ? 2 : t == *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

namespace {
// Log when an object a boss made changes whom it follows (bench check of the Keyblade rule, at most 60 lines).
struct MadeFollow {
    std::uintptr_t actor;
    bool copy;
};
MadeFollow g_madeFollows[16];
int g_madeFollowNext = 0;
std::uint32_t g_madeFollowLogs = 0;

void NoteMadeFollows(std::uintptr_t actor, std::uintptr_t maker, bool copy, const char* why) {
    MadeFollow* f = nullptr;
    for (MadeFollow& x : g_madeFollows)
        if (x.actor == actor) f = &x;
    if (f && f->copy == copy) return;
    if (!f) f = &g_madeFollows[g_madeFollowNext++ % 16];
    *f = {actor, copy};
    char model[33], by[33];
    if (g_madeFollowLogs++ < 60)
        Log("aggro: %s (made by %s) follows %s (%s)", Model(actor, model), Model(maker, by),
            copy ? "the friend's copy" : "our Sora", why);
}
}  // namespace

std::uintptr_t AggroPlayerSwapFor(std::uintptr_t actor) {
    if (!g_nearestPlayerAi) return 0;
    __try {
        std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kPlayerPtr);
        if (!sora) return 0;
        // A rider's own ride (TODO 1.302's rule) keeps its rider as 'the player': its action follows 'the player' each
        // update (L2145), and with the copy nearer the friend's own carpet flew off to the copy (TODO 1.313).
        if (WorldSyncOwnRide(actor)) return 0;
        // In a running mission with one Sora down: the up one, for every enemy (TODO 5.5a; a boss of any model, not only
        // the B_ ones below: Sephiroth is N_HB630).
        if (Team(actor) == 2) {
            if (const int up = MissionUpSora(actor)) {
                if (up == 1) return 0;
                ++g_aiSwaps;
                return PuppetCloneActor();
            }
        }
        // An object (no enemy, no NPC: those have their rules below) whose own script holds the copy by a hook has the
        // copy as its player, on every thread of it: Port Royal's barrel F_CA050 takes its RC's user, and its main
        // loop puts it back on team 1 while 'the player' is in no captured motion, so the copy's swing (it hits teams
        // 2 to 7) threw nothing (TODO 1.225, F670). Host only; the hook is read at each call, so it ends with the hold.
        if (Team(actor) != 2 && !WorldSyncIsNpc(actor) && GrabSyncCopyHookedBy(actor)) {
            ++g_aiSwaps;
            return PuppetCloneActor();
        }
        if (ExamineOnly(actor)) {
            const std::uintptr_t copy = PuppetCloneActor(), own = ReadExe<std::uintptr_t>(game::kListHead);
            return copy && own && Dist2(actor, copy) < Dist2(actor, own) ? copy : 0;
        }
        // An object an enemy's script made (team 3) sees its maker's player: Data Roxas's keyblades, made by his
        // trap_sysobj_appear, go to "the player" after the steal, and went to our Sora when the friend stole them
        // (you, 2026-10-14: "the extra keyblades seems to be given to Host Sora, not Host Sora's clone"). Once the maker
        // has grabbed a player with a hook (the steal), they stay with that player (your pick, 2026-10-14), not with
        // the maker's current target.
        if (Team(actor) == 3) {
            // A field object the friend's copy rides and our Sora doesn't has the copy as its player (TODO 1.193, your
            // pick B): the scaffold F_WI360 launches 'the player' riding it (F543, F544), and the game sets the copy's
            // ride itself (F547). Host only (the friend's bound objects don't think); not a downed copy (as today);
            // not for a second after it launched the copy (the copy's pose still stands on it for a round trip). Also
            // while our player's RC on it runs: the fault that once forbade that (L318) was the target pool's, guarded
            // in world_mirror.cpp since (F649), and the wait kept the friend from a second launch (your look).
            std::uintptr_t copy = PuppetCloneActor(), head = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
            if (AvatarLinkIsHost() && copy && head && Ridden(copy) == actor && Ridden(head) != actor && !PeerDowned() &&
                !GrabSyncCopyLaunchedBy(actor)) {
                NoteRideFollows(actor);
                ++g_aiSwaps;
                return copy;
            }
            std::uintptr_t maker = WorldCensusMadeBy(actor);
            if (!maker || maker == actor || Team(maker) != 2) return 0;
            int hooked = GrabSyncLastHooked(maker);
            // Not hooked: the player it targets itself, else the player who hit it last, else its maker's player. The
            // steamboat's barrels home on their own target and compare it with 'the player', and one thrown back
            // checks where 'the player' faces: with the other Sora answered they flew along that Sora's facing, away
            // from both players and from the boat (your run, 2026-11-15).
            std::uintptr_t own = DecodeHandle(*reinterpret_cast<const std::uint32_t*>(actor + game::kActorTarget));
            std::uintptr_t hitBy = DecodeHandle(*reinterpret_cast<const std::uint32_t*>(actor + 0xD40));
            bool ownIs = copy && head && (own == copy || own == head);
            bool hitIs = !ownIs && copy && head && (hitBy == copy || hitBy == head);
            std::uintptr_t to = hooked  ? (hooked == 2 ? copy : 0)
                                : ownIs ? (own == copy ? copy : 0)
                                : hitIs ? (hitBy == copy ? copy : 0)
                                        : AggroPlayerSwapFor(maker);
            NoteMadeFollows(actor, maker, to != 0,
                            hooked ? "the player its maker hooked" : ownIs ? "its own target" : hitIs ? "the player who hit it last"
                                                                                                   : "its maker's target");
            return to;
        }
        // NPCs too (your pick 2026-11-01, TODO 1.163): helpers follow, and NPCs react to, the nearer Sora.
        if (Team(actor) != 2 && !WorldSyncIsNpc(actor)) return 0;
        std::uintptr_t copy = PuppetCloneActor();
        if (!copy) return 0;
        if (!AvatarLinkIsHost()) {  // one brain: our copy of the host's enemy has the host's player (FollowHostTarget)
            if (int host = WorldSyncHostTargetOf(actor)) return host == 1 ? copy : 0;
        }
        // A player attached to it is the one it holds, bosses too: Shadow Stalker's ground trap swallows with
        // trap_obj_attach, then strikes "the player"; the held copy's own place reads (0, 0, 0), so the nearer-player
        // rule below saw it far away and our Sora got the strike (TODO 1.177, F446). Not a boss whose grab the copy
        // follows our Sora through: its script holds our Sora, and Fend's win or loss (on 'the player') would act on
        // the copy and leave our Sora in its hold (TODO 1.338 step 3).
        if (AttachedTo(copy) == actor && !GrabSyncFollows(actor)) {
            ++g_aiSwaps;
            return copy;
        }
        if (AttachedTo(sora) == actor) return 0;
        if (g_bossNearest && AvatarLinkIsHost()) {  // the friend's bosses don't think (one brain)
            char model[33];
            const bool named = NamedBoss(Model(actor, model));
            if (named || TypedBoss(actor, model)) {
                // Final Xemnas always goes for our Sora (you, 2026-10-14, option 3): his grab hands "the player" over
                // to Riku, so the host is the one grabbed and plays Riku while the friend fights on as Sora. His grab
                // of the friend's copy crashed our game (session 35 bench). An exception to the nearer-player rule.
                if (IsFinalXemnas(model)) {
                    if (g_xemnasOnUs++ == 0) Log("aggro: boss %s always goes for our Sora (his grab gives Riku to the host)", model);
                    return 0;
                }
                // One known by its type keeps the rule it had: a player whose RC runs on it stays its player (Sephiroth).
                const int rc = named ? 0 : ReactionSyncPlayerOf(actor);
                if (rc ? rc == 1 : !BossOnCopy(actor, sora, copy, model)) return 0;
                ++g_aiSwaps;
                return copy;
            }
        }
        // The nearer player, not only past kSwapMinDist (TODO 1.146, your pick 2026-10-30): the 1000 Heartless leave
        // from ~600 away from "the player" (F397). Within kBossMargin of the middle it keeps the player it targets; a
        // player it holds or whose reaction command runs on it stays its player.
        float ds = std::sqrt(Dist2(actor, sora)), dc = std::sqrt(Dist2(actor, copy));
        int held = ReactionSyncPlayerOf(actor);
        bool onCopy = held                      ? held == 2
                      : dc + kBossMargin < ds   ? true
                      : ds + kBossMargin < dc   ? false
                                                : AggroTargetOf(actor) == 2;
        if (!onCopy) return 0;
        if (!g_swapBosses) {
            char model[33];
            if (NamedBoss(Model(actor, model))) {
                if (g_bossSwapsSkipped++ == 0)
                    Log("aggro: boss %s is far from our Sora: it keeps our Sora as the player (bosses are left out)",
                        model);
                return 0;
            }
        }
        ++g_aiSwaps;
        return copy;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

namespace {
int __fastcall HookAiRun(std::uintptr_t thread, void* table, void* a, void* b) {
    // 1 = paused at its place, still alive (exe+0x3E1C80 ends a thread on any other result); its children still run.
    // shortcut: needs this hook (AI_NEAREST_PLAYER=1, the default); give it its own hook if that setting goes.
    if (SharedMoveHoldsThread(thread)) return 1;
    std::uintptr_t owner = 0;
    __try {
        owner = thread ? *reinterpret_cast<const std::uintptr_t*>(thread + game::kThreadOwner) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        owner = 0;
    }
    std::uintptr_t copy = owner ? AggroPlayerSwapFor(owner) : 0;
    if (!copy) return g_realAiRun(thread, table, a, b);
    auto player = reinterpret_cast<std::uintptr_t*>(ExeBase() + game::kPlayerPtr);
    std::uintptr_t sora = *player;
    *player = copy;
    bool outer = g_swapActive;
    if (!outer) g_swapFrom = sora, g_swapThread = GetCurrentThreadId();
    g_swapActive = true;
    int result = g_realAiRun(thread, table, a, b);
    g_swapActive = outer;
    if (!outer) g_swapFrom = 0;  // the kill grant hook never puts back a past frame's actor
    if (*player == copy) *player = sora;
    return result;
}

// The crowd system (the 1000 Heartless, TODO 1.146, F400, L168): its controller copies the player's place to
// kCrowdPoint, turns on the areas near it, then runs each crowd member; a member near the point in an area that's on
// becomes a fighter. Host, with the copy here (your pick 2026-10-30): the areas near the copy are on too, and while a
// member nearer the copy runs, the point is the copy's place. Only on the thread that runs the controller (the member
// list can run on worker threads, exe+0x411B90; the 1000 Heartless ran on ours). The fighter cap stays the game's (your
// pick: more fighters would need more actor budget, F234).
constexpr std::uintptr_t kCrowdRun = 0x41F830;     // (controller): the point, then its members (from exe+0x427D30)
constexpr std::uintptr_t kCrowdMember = 0x411EA0;  // (member): runs one member's state (place at +0)
constexpr std::uint8_t kCrowdBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9};
constexpr std::uintptr_t kCrowdPoint = 0x7538A0;   // float[4]
constexpr std::uintptr_t kCrowdAreaReach2 = 0x5D5740;  // float: squared reach of an area that's on (1800^2)
using PFN_Crowd = void(__fastcall*)(std::uintptr_t);
using PFN_CrowdMember = char(__fastcall*)(std::uintptr_t);
PFN_Crowd g_realCrowdRun = nullptr;
PFN_CrowdMember g_realCrowdMember = nullptr;
constexpr std::uintptr_t kNextCrowdFighter = 0x3DB9D0;  // (previous or 0): next actor with bit 4 at +0x6C8, the list the recycle walks
using PFN_NextCrowdFighter = std::uintptr_t(__fastcall*)(std::uintptr_t);
DWORD g_crowdThread = 0;  // set while the controller runs its members
bool g_crowdOnCopy = false;  // ...with the copy here
bool g_crowdCopyAhead = false;  // ...and more fighters nearer the copy than nearer our Sora: none made there this frame
bool g_crowdNoFighter = false;  // set while a member nearer the copy runs with the copy's side ahead (the maker hook)
constexpr std::uintptr_t kCrowdMaker = 0x4270B0;  // (member) -> fighter or 0; refuses within 400 of the point itself
constexpr std::uint8_t kCrowdMakerBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10};
using PFN_CrowdMaker = std::uintptr_t(__fastcall*)(std::uintptr_t);
PFN_CrowdMaker g_realCrowdMaker = nullptr;
std::uint32_t g_crowdMakerBlocked = 0;
float g_crowdCopy[3] = {};
std::uint32_t g_crowdAreasOn = 0, g_crowdMembersOnCopy = 0, g_crowdMembersHeld = 0, g_crowdMembersThisRun = 0, g_crowdMembersMost = 0;

// The crowd's fighters (the recycle's list) nearer the copy and nearer our Sora.
void CountCrowdSides(std::uintptr_t copy, std::uintptr_t sora, int& onCopy, int& onSora) {
    auto next = reinterpret_cast<PFN_NextCrowdFighter>(ExeBase() + kNextCrowdFighter);
    onCopy = onSora = 0;
    for (std::uintptr_t a = next(0); a && onCopy + onSora < 256; a = next(a)) ++(Dist2(a, copy) < Dist2(a, sora) ? onCopy : onSora);
}

void __fastcall HookCrowdRun(std::uintptr_t controller) {
    std::uintptr_t copy = 0;
    __try {
        copy = g_nearestPlayerAi && AvatarLinkIsHost() ? PuppetCloneActor() : 0;
        if (copy) {
            std::memcpy(g_crowdCopy, reinterpret_cast<const void*>(copy + game::kActorPlace), sizeof(g_crowdCopy));
            std::uintptr_t exe = ExeBase();
            int count = *reinterpret_cast<const std::int32_t*>(exe + game::kCrowdAreaCount);
            float reach2 = *reinterpret_cast<const float*>(exe + kCrowdAreaReach2);
            for (int i = 0; i < count && i < 64; ++i) {
                auto area = reinterpret_cast<float*>(exe + game::kCrowdAreas + 0x20 * i);
                auto flags = reinterpret_cast<std::uint32_t*>(exe + game::kCrowdAreas + 0x20 * i + 0x1C);
                float dx = area[0] - g_crowdCopy[0], dz = area[2] - g_crowdCopy[2];
                if (!(*flags & 5) && dx * dx + dz * dz <= reach2) {
                    *flags |= 1;
                    ++g_crowdAreasOn;
                }
            }
            // The even split, at the maker: with the copy's side ahead, its members still run with the copy's place but
            // the maker gives them no fighter, so those within 400 jump back and ring the copy as they ring our Sora
            // (exe+0x426C30, L171). Gating only at the recycle made and removed one there each frame (bench 23:09:57:
            // 871 fighters near the copy, median life 0 s); handing them our Sora's place left the copy amid idle
            // members (your two-PC try and bench watch 2026-10-30).
            int onCopy = 0, onSora = 0;
            if (std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(exe + game::kListHead)) CountCrowdSides(copy, sora, onCopy, onSora);
            g_crowdCopyAhead = onCopy > onSora;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        copy = 0;
    }
    g_crowdOnCopy = copy != 0;
    g_crowdMembersThisRun = 0;
    g_crowdThread = GetCurrentThreadId();
    if (AvatarLinkIsHost()) CrowdSyncHostBeforeRun(controller);
    g_realCrowdRun(controller);
    g_crowdThread = 0;
    if (AvatarLinkIsHost()) CrowdSyncHostAfterRun();
    g_crowdMembersMost = (std::max)(g_crowdMembersMost, g_crowdMembersThisRun);
}

char RunCrowdMember(std::uintptr_t member) {
    if (!g_crowdThread || g_crowdThread != GetCurrentThreadId()) return g_realCrowdMember(member);
    ++g_crowdMembersThisRun;
    if (!g_crowdOnCopy) return g_realCrowdMember(member);
    auto point = reinterpret_cast<float*>(ExeBase() + kCrowdPoint);
    float saved[3];
    bool swap = false;
    __try {
        auto at = reinterpret_cast<const float*>(member);
        float sx = at[0] - point[0], sz = at[2] - point[2], cx = at[0] - g_crowdCopy[0], cz = at[2] - g_crowdCopy[2];
        swap = cx * cx + cz * cz < sx * sx + sz * sz;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        swap = false;
    }
    if (!swap) return g_realCrowdMember(member);
    g_crowdNoFighter = g_crowdCopyAhead;
    g_crowdMembersHeld += g_crowdNoFighter;
    std::memcpy(saved, point, sizeof(saved));
    std::memcpy(point, g_crowdCopy, sizeof(saved));
    ++g_crowdMembersOnCopy;
    char result = g_realCrowdMember(member);
    std::memcpy(point, saved, sizeof(saved));
    g_crowdNoFighter = false;
    return result;
}

std::uintptr_t __fastcall HookCrowdMaker(std::uintptr_t member) {
    if (g_crowdNoFighter && g_crowdThread == GetCurrentThreadId()) {
        ++g_crowdMakerBlocked;
        return 0;
    }
    return g_realCrowdMaker(member);
}

// The friend's members follow the host's crowd (crowd_sync.cpp, TODO 1.149); the host's removals are noted for it.
char __fastcall HookCrowdMember(std::uintptr_t member) {
    char result;
    if (CrowdSyncFriendMember(member, result)) return result;
    result = RunCrowdMember(member);
    CrowdSyncHostMember(member, result);
    return result;
}

// "Out of the camera's view" (exe+0x3BA4A0, the host's camera) for two callers (TODO 1.146): the crowd frees room for
// a new fighter by removing the first fighter out of view (exe+0x41F730), and an enemy's script asks it
// (method_obj_is_culling 1/56, exe+0x42EE40). A fighter nearer the copy is always out of the host's view, so it was
// removed as soon as it was made (bench 2026-10-30: median life 0 s). An enemy whose script runs with the copy as its
// player counts as in view. For the recycle, the shared cap is split: a fighter on the side (nearer Sora) with fewer
// fighters counts as in view, so the side with more gives one up (your pick; keeping every copy-side fighter gave
// 2.1 near the host vs 9.1 near the copy). On a tie the host's side keeps the game's rule.
// A fighter attached to someone (Snag's robot holding a player, TODO 1.572) is never the one that goes: told to leave, it can't
// while it holds, and is only no longer updated, so its laser never came.
constexpr std::uintptr_t kOutOfView = 0x3BA4A0;
constexpr std::uint8_t kOutOfViewBytes[] = {0x8B, 0x81, 0xB8, 0x09, 0x00, 0x00};
constexpr std::uintptr_t kRecycleReturn = 0x41F768, kCullingCallReturn = 0x42EE60;
using PFN_OutOfView = char(__fastcall*)(std::uintptr_t);
PFN_OutOfView g_realOutOfView = nullptr;
std::uint32_t g_keptFromRecycle = 0, g_seenForScript = 0;

char __fastcall HookOutOfView(std::uintptr_t actor) {
    std::uintptr_t from = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase();
    if (from == kCullingCallReturn && g_swapActive) {
        ++g_seenForScript;
        return 0;
    }
    if (from == kRecycleReturn && PuppetCloneActor() && AttachedTo(actor)) return 0;
    if (from == kRecycleReturn && AvatarLinkIsHost()) {
        __try {
            std::uintptr_t copy = PuppetCloneActor();
            std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
            if (copy && sora) {
                int onCopy, onSora;
                CountCrowdSides(copy, sora, onCopy, onSora);
                bool mineOnCopy = Dist2(actor, copy) < Dist2(actor, sora);
                if (mineOnCopy ? onCopy <= onSora : onSora < onCopy) {
                    ++g_keptFromRecycle;
                    return 0;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return g_realOutOfView(actor);
}

// Wait while a player is down (TODO 1.39 test, KH2COOP_DOWNED_WAIT=1): an enemy near the downed player
// (kSwapMinDist) and far from the one still up (and from any companion who is up, 1.42) skips its brain, so it doesn't move, attack or leave, and
// stands in its idle motion, until the downed player has control again (after the get-up); its target
// stays the downed player (MaybeRetarget). The brain exe+0x3B4460
// (actor) runs the actor's AI script (+0x5B0, VM exe+0x3E1C80) and its action script (+0x390,
// exe+0x3CA550); 32 classes' think slot (+0x20, `mov rcx,rdx; jmp`) jump to it (exe scan 2026-10-08;
// lead: Volpestyle ENEMY_PARITY.md, they skip it for mirrored enemies). Dying enemies are never held.
constexpr std::uintptr_t kBrain = 0x3B4460;
constexpr std::uint8_t kBrainBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9};
constexpr int kEnemyIdleMotion = 0;
using PFN_Brain = void(__fastcall*)(std::uintptr_t);
PFN_Brain g_realBrain = nullptr;
bool g_downedWait = false;
std::uint32_t g_brainSkips = 0, g_idleSets = 0, g_oneBrainSkips = 0;

bool WaitsForDowned(std::uintptr_t actor) {
    if (Team(actor) != 2 || (AvatarLinkIsHost() && SceneSyncMissionRunning())) return false;  // TODO 5.5a: none waits
    auto stats = *reinterpret_cast<const std::uintptr_t*>(actor + game::kActorStats);
    if (!stats || *reinterpret_cast<const std::int32_t*>(stats) <= 0) return false;
    if (!reinterpret_cast<PFN_IsActorValid>(ExeBase() + kIsActorValid)(actor)) return false;
    std::uintptr_t copy = PuppetCloneActor();
    if (!copy) return false;
    std::uintptr_t sora = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kListHead);
    bool soraDown = DownedIsDown(), copyDown = PeerNotBackYet();  // both include the get-up
    if (soraDown == copyDown) return false;
    std::uintptr_t up = soraDown ? copy : sora, down = soraDown ? sora : copy;
    constexpr float kFar2 = kSwapMinDist * kSwapMinDist;
    return Dist2(actor, up) >= kFar2 && Dist2(actor, down) < kFar2 && !NearUpCompanion(actor);
}

void __fastcall HookBrain(std::uintptr_t actor) {
    bool wait = false;
    __try {
        if (actor && WorldSyncSkipsBrain(actor)) {  // one brain: the host's enemy thinks for it
            ++g_oneBrainSkips;
            return;
        }
        wait = g_downedWait && actor && WaitsForDowned(actor);
        if (wait && *reinterpret_cast<const std::uint32_t*>(actor + game::kActorMotion) != kEnemyIdleMotion &&
            PuppetHasMotion(actor, kEnemyIdleMotion)) {
            PuppetSetMotion(actor, kEnemyIdleMotion);
            ++g_idleSets;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        wait = false;
    }
    if (wait) {
        ++g_brainSkips;
        return;
    }
    g_realBrain(actor);
}
}  // namespace

void AggroInit() {
    g_aggroLog = EnvInt("KH2COOP_AGGRO_LOG", 0) == 1;
    g_copyAggro = EnvInt("KH2COOP_COPY_AGGRO", 1) == 1;
    g_downedAggro = EnvInt("KH2COOP_DOWNED", 1) == 1;
    g_nearestPlayerAi = EnvInt("KH2COOP_AI_NEAREST_PLAYER", 1) == 1;
    g_swapBosses = EnvInt("KH2COOP_AI_NEAREST_PLAYER_BOSSES", 0) == 1;
    g_bossNearest = EnvInt("KH2COOP_BOSS_NEAREST_PLAYER", 1) == 1;
    if (g_nearestPlayerAi)
        g_nearestPlayerAi = HookFunction(kAiRun, kAiRunBytes, sizeof(kAiRunBytes), reinterpret_cast<void*>(HookAiRun),
                                         reinterpret_cast<void**>(&g_realAiRun), "enemy AI script run (nearest player)");
    if (g_nearestPlayerAi) {
        Log("aggro: enemies nearer the Sora copy see it as the player (they stay and fight it instead of "
            "vanishing)%s", g_bossNearest ? "; bosses (one brain) go for the nearer player" : "");
        if (HookFunction(kCrowdRun, kCrowdBytes, sizeof(kCrowdBytes), reinterpret_cast<void*>(HookCrowdRun),
                         reinterpret_cast<void**>(&g_realCrowdRun), "crowd run (the 1000 Heartless, nearer Sora)"))
            if (HookFunction(kCrowdMember, kCrowdBytes, sizeof(kCrowdBytes), reinterpret_cast<void*>(HookCrowdMember),
                             reinterpret_cast<void**>(&g_realCrowdMember), "crowd member (nearer Sora)"))
                HookFunction(kCrowdMaker, kCrowdMakerBytes, sizeof(kCrowdMakerBytes),
                             reinterpret_cast<void*>(HookCrowdMaker), reinterpret_cast<void**>(&g_realCrowdMaker),
                             "crowd fighter maker (the even split)");
        HookFunction(kOutOfView, kOutOfViewBytes, sizeof(kOutOfViewBytes), reinterpret_cast<void*>(HookOutOfView),
                     reinterpret_cast<void**>(&g_realOutOfView), "out of view (fighters by the copy stay)");
    }
    if (!(g_downedAggro && EnvInt("KH2COOP_DOWNED_STAY", 1) == 1 && EnvInt("KH2COOP_DOWNED_WAIT", 1) == 1))
        HookFunction(kBrain, kBrainBytes, sizeof(kBrainBytes), reinterpret_cast<void*>(HookBrain),
                     reinterpret_cast<void**>(&g_realBrain), "enemy brain (one brain)");
    // Also for world sync (TODO 1.40): each hit's attacker decides whether the hit counts in co-op.
    if (g_aggroLog || EnvInt("KH2COOP_OWN_HITS_ONLY", 1) == 1)
        HookFunction(game::kRecordAttacker, kRecordAttackerBytes, sizeof(kRecordAttackerBytes),
                     reinterpret_cast<void*>(HookRecordAttacker), reinterpret_cast<void**>(&g_realRecordAttacker),
                     "RecordAttacker (each hit's attacker)");
    if (!g_aggroLog && !g_copyAggro && !g_downedAggro) return;
    HookFunction(kSetTarget, kSetTargetBytes, sizeof(kSetTargetBytes), reinterpret_cast<void*>(HookSetTarget),
                 reinterpret_cast<void**>(&g_realSetTarget), "SetTarget (aggro log)");
    if (g_copyAggro) Log("aggro: experiment on: enemies that would target Sora target the copy when it is closer");
    if (g_downedAggro) {
        g_downedStay = EnvInt("KH2COOP_DOWNED_STAY", 1) == 1;
        Log("aggro: enemies leave a downed player for the one still up%s",
            g_downedStay ? " (those far from that one stay on the downed player)" : "");
        g_downedWait = g_downedStay && EnvInt("KH2COOP_DOWNED_WAIT", 1) == 1 &&
                       HookFunction(kBrain, kBrainBytes, sizeof(kBrainBytes), reinterpret_cast<void*>(HookBrain),
                                    reinterpret_cast<void**>(&g_realBrain), "enemy brain (wait while a player is down)");
        if (g_downedWait) Log("aggro: those enemies wait in place (idle, no attacks) until the downed player is up");
    }
}

void AggroFrame() {
    if (!g_realSetTarget) return;
    ++g_frame;
    if (g_spot.until && ReadExe<std::uint8_t>(game::kOpenMenu) != 0xFF) ++g_spot.late, ++g_spot.until;  // his script stands still too
    if ((g_copyAggro || g_downedAggro) && (g_frame % 10 == 0 || !AvatarLinkIsHost())) {
        __try {
            RetargetAll();
            RetargetSaved();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    static std::uint32_t loggedHostTargets = 0;
    if (g_frame % 600 == 0 && g_hostTargetsSet != loggedHostTargets) {
        Log("aggro: our enemies' targets set to the host's pick so far: %u", g_hostTargetsSet);
        loggedHostTargets = g_hostTargetsSet;
    }
    static std::uint32_t loggedAiSwaps = 0;
    if (g_frame % 600 == 0 && g_aiSwaps != loggedAiSwaps) {
        Log("aggro: enemy updates with the Sora copy as the player so far: %u; crowd: areas turned on near the copy %u, "
            "members run with the copy's place %u (with no fighter for the split %u, fighters refused %u); in view for the copy: kept from the crowd's recycle %u, for "
            "scripts %u", g_aiSwaps, g_crowdAreasOn, g_crowdMembersOnCopy, g_crowdMembersHeld, g_crowdMakerBlocked, g_keptFromRecycle, g_seenForScript);
        loggedAiSwaps = g_aiSwaps;
    }
    static std::uint32_t loggedCrowdMost = 0;
    if (g_frame % 600 == 0 && g_crowdMembersMost != loggedCrowdMost) {
        Log("aggro: crowd members run in one frame, most so far: %u", g_crowdMembersMost);
        loggedCrowdMost = g_crowdMembersMost;
    }
    static std::uint32_t loggedOffDowned = 0;
    if (g_frame % 600 == 0 && g_offDowned != loggedOffDowned) {
        Log("aggro: enemies moved off a downed player so far: %u", g_offDowned);
        loggedOffDowned = g_offDowned;
    }
    static std::uint32_t loggedStayed = 0;
    if (g_frame % 600 == 0 && g_stayed != loggedStayed) {
        Log("aggro: enemies kept in place while a player is down (far from the one still up) so far: %u", g_stayed);
        loggedStayed = g_stayed;
    }
    static std::uint32_t loggedOneBrain = 0;
    if (g_frame % 600 == 0 && g_oneBrainSkips != loggedOneBrain) {
        Log("aggro: brain steps of bound enemies skipped so far (one brain): %u", g_oneBrainSkips);
        loggedOneBrain = g_oneBrainSkips;
    }
    static std::uint32_t loggedSkips = 0;
    if (g_frame % 600 == 0 && g_brainSkips != loggedSkips) {
        Log("aggro: enemy brain steps skipped while waiting for a downed player so far: %u (idle motion set %u)",
            g_brainSkips, g_idleSets);
        loggedSkips = g_brainSkips;
    }
    if (!g_aggroLog || g_frame % 600 != 0) return;
    bool any = g_copyAttacks != 0;
    for (auto& row : g_tally)
        for (auto n : row) any |= n != 0;
    if (!any) return;
    Log("aggro: last 10 s: copy hits recorded %u (as party attacker %u); Sora -> copy %u (no copy %u, copy not "
        "closer %u). SetTarget picks by mode (none / Sora / companion / Sora copy / other):", g_copyAttacks,
        g_copyAsPartyAttacker, g_retargeted, g_noCopy, g_notCloser);
    g_retargeted = g_noCopy = g_notCloser = 0;
    for (int m = 0; m < 8; ++m) {
        auto& t = g_tally[m];
        if (t[0] + t[1] + t[2] + t[3] + t[4] == 0) continue;
        Log("  mode %d: %u / %u / %u / %u / %u", m, t[0], t[1], t[2], t[3], t[4]);
    }
    std::memset(g_tally, 0, sizeof(g_tally));
    g_copyAttacks = g_copyAsPartyAttacker = 0;
}

}  // namespace kh2coop
