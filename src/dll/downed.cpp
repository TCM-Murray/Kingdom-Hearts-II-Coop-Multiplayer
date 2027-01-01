// Downed instead of dead (DOWNED=1 on both PCs, default on; user design 2026-10-06).
// The other player's Sora is a member of the host's party, so a player whose
// Sora takes a lethal hit while the other player is in the same room goes
// down like a knocked-out companion instead of getting a Game Over:
//   - HP stays at 1 (the game's own death is only triggered by its HP change
//     reaching 0), input is blocked except Start and the camera (right stick), every hit on our Sora is
//     dropped, and Sora lies on the ground with stars (motion 252).
//   - Back up after DOWN_SECONDS (default 30, Aomi 2026-10-08; was 20), or 6 s after the fight ends,
//     whichever is first: HP = 26% of max (rounded up; your pick 2026-10-18, was max/4: the game's low-HP
//     check is HP <= max/4, exe+0x3C1D30, so max/4 started the low-HP beep), get-up motion 253 (~4.8 s, still
//     protected), then idle and control back. That is the game's own
//     companion rule (bench 2026-10-06, Goofy/Donald KO'd through the game's HP
//     change): in a fight they stay down; once it ends they get up ~6-7 s later
//     with a quarter of their max HP (Goofy 7/30, Donald 5/21).
//   - 252/253 are the motions of the Mickey rescue (forced-Mickey bench
//     2026-10-06: Sora lies in 252 while Mickey fights, gets up in 253 after
//     Healing Light). The game keeps them in Mickey's motion set only; the KH2
//     Coop mod ships Sora's motion set with them added (tools/make_roxas/Msets.cs).
//     Without them (another motion set: Drive forms, other worlds' variants,
//     or a PC without the new file) the fallback is the death collapse 54 held
//     at its most collapsed frame, and a plain stand-up (motion 0).
//   - The Keyblade (user test 2026-10-06: it showed through the whole get-up in
//     a fight): as in the rescue, it is put away while down and comes back at
//     253's own frame trigger 238 (id 29 "weapon appears with effect", ~4 s in,
//     the last second). Weapons: Sora actor+0xD60/+0xD68; hide = the weapon
//     handler's vtable+0x80 (flags +0x124 |= 0x700; 0x400 clear = visible), show
//     with effect = exe+0x3D6A90(Sora), what trigger 29 calls (exe+0x40DD70).
//     The game shows it on its own in a fight, so it is re-hidden until then.
//     Each re-show in the Keyblade's update (exe+0x3EFA60: while the weapon has a motion for Sora's
//     current one, 253 in W_EX010.mset, and is away) also starts its "appear" flash effect
//     (exe+0x3B6670(weapon, 0, ...) from exe+0x3EFB64), so hiding it every frame started ~60 flashes
//     a second: ~375 KB of the game's 509 KB effect pool (exe+0x2B0EC08, tools/pool_stat.py, bench
//     2026-10-07). With a fight's own effects the pool ran out: host crash 2026-10-06 23:50:28
//     (exe+0x4B00DA, allocator exe+0x4AF240 returned null), 1 s after a get-up in the Cerberus fight.
//     That flash is now skipped for our held weapons (the frame shows them away anyway).
//   - Sora's own motions (bench 2026-10-06): 54 is a ~22-frame collapse that
//     loops; he has no 55 (the companions' get-up). Asking for a motion he
//     doesn't have leaves him in a T-pose (so availability is checked first),
//     and after 54 the game picks no motion on its own until something sets one.
//   - Healing while down (user decision 2026-10-06): HP orbs do nothing; a Cure or a healing item
//     gets the player up at once, with the heal (at least the get-up's 26%). The other player's Cure in range
//     and items used on the copy arrive as heals from their game (puppet.cpp); in our own game a
//     companion's Cure or item counts too (told apart by the code that applies it).
//   - MP: its recharge waits until the player is up again (your pick 2026-12-31, TODO 1.560); an Ether still counts.
//   - Down in a Drive Form (TODO 1.23, user decision 2026-10-08: the form ends, then the normal
//     downed state): a form's motion set has neither 252/253 nor 54, so Sora stood in a T-pose. Now the
//     lethal hit leaves 1 HP as usual, then our Sora's next update reverts the form like the menu's
//     Revert; the game swaps the player to a new normal Sora a frame later and the down continues on
//     it (lying in 252, same timer). If no new Sora shows up within 2 s (Anti Form?), the old collapse
//     fallback stays.
//   - Down while the die or a card (TODO 1.93, your pick 2026-10-17 'back to Sora, then down'): the friend lay
//     as the die and vanished after the revive. Same route as a Drive Form: the next update ends the capture
//     with the game's own trap_player_capture_form_end (1/243), and the down continues on the new normal Sora.
//     The boss's own end call for that capture is then left out (grab_sync.cpp), else it swapped our Sora again.
//   - Both players down = Game Over for both: each side, seeing the other one
//     down (or dead) while it is down itself, lets the game kill its Sora.
//   - Mickey (mickey_sync.cpp, your design 2026-10-18): the player who lost the Mickey roll comes back from
//     its Game Over (HP 0) when the winner picks 'I won't give up' and lies down here with no time limit: the
//     other player's state, heals and items don't get it up; the winner's Healing Light does (full HP), the
//     winner's Mickey going down ends in a Game Over for it too.
// With no other player in the room, death works as in the normal game.
// Same code on both PCs (host and friend).

#include <windows.h>

#include <intrin.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "avatar_link.hpp"
#include "common.hpp"
#include "downed.hpp"
#include "follow.hpp"
#include "game.hpp"
#include "grab_sync.hpp"
#include "link_watch.hpp"
#include "liveness.hpp"
#include "load_barrier.hpp"
#include "mickey_sync.hpp"
#include "puppet.hpp"
#include "shared_move.hpp"
#include "stand_in.hpp"
#include "world_census.hpp"

namespace kh2coop {
namespace {

constexpr int kMotionKnockedOut = 54, kMotionIdle = 0;
constexpr int kMotionLying = 252, kMotionRescueGetUp = 253;  // the Mickey rescue's (see above)
constexpr int kRescueGetUpMaxFrames = 330;         // 253 ran ~4.8 s in the rescue; stop by 5.5 s at the latest
constexpr float kWeaponBackFrame = 238.0f;         // 253's frame trigger 29 (game frames, = the motion clock)
// The get-up after Mickey's last-HP Potion (only the copy plays it from its own set) and its trigger 29 (TODO 1.460).
constexpr int kMotionHalfGetUp = 254;
constexpr float kHalfGetUpWeaponFrame = 158.0f;
// TODO 1.407 (your picks 2026-12-12): 253 lies still to about frame 120 (F1302), so a get-up starts there, blended from
// lying; from 119 the clock passes 120, where its voice and sound triggers are (heard after a start mid-way: not
// checked yet). After the other player's Healing Light the
// whole 253, as the game's own rescue plays it on the winner's Sora at the same moment.
constexpr float kGetUpFrom = 119.0f, kGetUpBlend = 8.0f;
// 253 has 288 frames (F1302) and stops on its last one: done there, not at the 5.5 s cap (which ended every get-up
// before, 0.7 s after he stood still).
constexpr float kGetUpLast = 287.0f;
constexpr std::uint8_t kDecodeHandleBytes[] = {0x85, 0xC9, 0x75, 0x03, 0x33, 0xC0, 0xC3};
constexpr std::uintptr_t kWeaponAppearFx = 0x3D6A90;  // (owner actor): every weapon appears with its effect
constexpr std::uint8_t kWeaponAppearFxBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83,
                                                 0xEC, 0x20, 0x48, 0x8D, 0x99, 0x60, 0x0D, 0x00, 0x00};
using game::kEffectStart;
constexpr std::uint8_t kEffectStartBytes[] = {0x48, 0x83, 0xEC, 0x38, 0x4C, 0x8D, 0x91, 0x80, 0x00, 0x00, 0x00};
constexpr std::uintptr_t kReshowFlashReturn = 0x3EFB69;  // after the Keyblade update's re-show flash call
constexpr float kHoldFrame = 18.0f;                // most collapsed frame of 54 (it restarts after ~22)
constexpr std::uint16_t kStart = 0x0008;
constexpr std::uint64_t kRollWaitFrames = 60;       // both down: our Game Over waits this long for the host's roll for Mickey
constexpr int kGetUpFrames = 10;                   // a short beat standing before control returns
constexpr int kAfterBattleFrames = 360;            // the game's companions: up ~6 s after the fight
// A Light Cycle's rider (action 0x17; TODO 1.507) got up touching the wall, and its next hit cost more HP than he had
// (F1080). No HP lost until the wall's own bounce (motion 16) has played, so he has a crash's usual time to turn.
constexpr std::uint8_t kActionCycle = 0x17;
constexpr std::uint8_t kActionDash = 0x10;   // a ground dash: Quick Run, Dodge Roll (L2640)
constexpr int kMotionCrash = 16;
constexpr std::uint64_t kWallGuardFrames = 300;  // at most: one who got up away from a wall

enum class State { Up, Down, GettingUp };
bool g_on = false;
State g_state = State::Up;
std::uintptr_t g_actor = 0;        // our Sora while down / getting up
std::uint64_t g_wallGuard = 0;     // the frame that guard began, 0 = none; it belongs to whoever is our Sora now
bool g_wallCrash = false;          // the bounce has begun
live::Held g_actorHeld;            // ... as taken (TODO 8.15): the Keyblade reads need it the list head and still the same
bool g_retakeOk = true;            // the last take again (DownedFrame) got a stamp; logged at each change
std::uint32_t g_retakeLines = 0;
std::uint64_t g_frame = 0, g_since = 0, g_calmSince = 0;
int g_downFrames = 1200;
bool g_reviveWanted = false, g_dieWanted = false;
int g_reviveHp = 0;                // HP the next revive gives (0 = ReviveHp)
bool g_rescueMotions = false;      // this down uses 252/253 (our Sora's motion set has both)
bool g_standDone = false;          // getting up finished (idle set); control returns
bool g_weaponCalls = false;        // the weapon functions' bytes match this build
bool g_weaponBack = false;         // the Keyblade came back during this get-up
bool g_weaponHold = false;         // keep our Sora's weapons put away (set in Sora's update, applied in theirs)
bool g_revertWanted = false;       // down in a Drive Form: revert it in our Sora's next update
bool g_formEnding = false;         // reverted; waiting for the game's new normal Sora
bool g_captureEnd = false;         // the form to end is a boss's capture (die / card), not a Drive Form
std::uint64_t g_formSince = 0;
bool g_mickeyHold = false;         // down while the other player's Mickey is out: no timer, no other way up
bool g_fullGetUp = false;          // the next get-up plays the whole 253 (the other player's Healing Light)
int g_getUpCap = kRescueGetUpMaxFrames;  // this get-up's frames at most (the cap less the frames skipped)
// TODO 1.407 (your pick 2026-12-12): the other player's Sora copy lies and gets up with its Keyblade away until 253's
// trigger, as their own game shows it. The copy is taken once a frame through its stamp (PuppetCloneHeld) and checked
// with live::Same again before each write; its two Keyblades' addresses are only compared.
live::Held g_copyHeld{};
std::uintptr_t g_copyBlades[2] = {};
constexpr int kFormEndFrames = 120;
float g_lastClock = 0.0f;
std::uint32_t g_flashesSkipped = 0;
using PFN_EffectStart = std::uint64_t(__fastcall*)(std::uintptr_t, std::uint64_t, std::uint64_t, std::uint32_t,
                                                   std::uintptr_t);
PFN_EffectStart g_realEffectStart = nullptr;
std::uint32_t g_downs = 0, g_revives = 0, g_bothDown = 0, g_hitsDropped = 0, g_healsDropped = 0, g_healRevives = 0;
std::uint32_t g_moveSaves = 0;  // lethal hits left at 1 HP while a boss move held our Sora (TODO 1.320)

// The game's HP change does nothing (gains or hits) on an actor with +0x9B8 bit 2 ("dead", set at its death;
// exe+0x3D2F25), which also shows the KO face in the HUD. Healing Light clears it in the Mickey winner's game only;
// the loser's Sora keeps it (bench 2026-10-18: +1 and +59 left HP as it was, the user saw the red portrait).
constexpr std::uint32_t kFlagDead = 0x4;
// Sora's death also switches its movement object (actor+0xDC0) off (exe+0x3FD5A0): no jump, and a knock-up leaves it in
// the air (your screenshot, jump bench 2026-10-18). The game's own revive (Healing Light's, through the script call at
// exe+0x42E1E0) undoes all of it: dead bit off, movement on (exe+0x3FD5F0), HP to max.
constexpr std::uint8_t kSoraReviveBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30,
                                             0x83, 0xA1, 0xB8, 0x09, 0x00, 0x00, 0xFB};

// A stop set on the actor (an RC's stop-all, the Samurai's Duel, F823, F981; TODO 1.355). An actor field: not this
// file's Read, which reads exe-relative (passed an actor, every down threw at once, two-PC run 2026-12-02).
bool StopHolds(std::uintptr_t actor) {
    std::uint16_t stop = 0;
    return ReadAny(actor + game::kActorStopSet, &stop) && stop;
}

void ClearDead(std::uintptr_t actor) {
    auto* flags = reinterpret_cast<volatile std::uint32_t*>(actor + game::kActorFlags);
    if (!(*flags & kFlagDead)) return;
    *flags &= ~kFlagDead;
    Log("downed: our Sora's dead flag (+0x9B8 bit 2) cleared: the game's HP changes reach it again");
}

// If the game's HP change still leaves HP below the target, the stat slot is written directly.
void SetHpAtLeast(std::uintptr_t actor, int target, const char* why) {
    int hp = static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot));
    if (hp >= target) return;
    PuppetApplyHp(actor, target - hp, 0);
    if (static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot)) >= target) return;
    *reinterpret_cast<volatile std::uint32_t*>(ExeBase() + game::kSoraSlot) = static_cast<std::uint32_t>(target);
    Log("downed: HP %d -> %d written directly (%s; the game's HP change left it)", hp, target, why);
}

std::uintptr_t Sora() { return ReadExe<std::uintptr_t>(game::kListHead); }

// The get-up's HP: 26% of max, rounded up, so always above the game's low-HP line (HP <= max/4, exe+0x3C1D30).
int ReviveHp(int maxHp) {
    int hp = (maxHp * 26 + 99) / 100;
    return hp > 1 ? hp : 1;
}

// The other player is in our room with a live Sora that isn't down or dead.
bool PartnerUp() {
    if (LoadBarrierFriendOutside() || FollowWaitsOutside()) return false;  // it waits in another version of this room (TODO 1.493)
    PeerPose p;
    // A silence isn't 'gone' (LinkWaits): a lethal hit in one was a Game Over for this player alone.
    if (!(LinkWaits() ? AvatarLinkPeerLast(p) : AvatarLinkPeerNow(p)) || !p.hasActor) return false;
    if (p.world != ReadExe<std::uint8_t>(game::kNow) || p.room != ReadExe<std::uint8_t>(game::kNow + 1)) return false;
    return !p.downed && p.hp > 0;
}

// The other player can no longer save us: down, dead, or at its Game Over in our room.
bool PartnerOut() {
    PeerPose p;
    if (!AvatarLinkPeerNow(p)) return false;  // no news: keep waiting (the timer still runs)
    if (p.world != ReadExe<std::uint8_t>(game::kNow) || p.room != ReadExe<std::uint8_t>(game::kNow + 1)) return false;
    return p.downed || p.hp <= 0;
}

// Weapons of our Sora: visible -> put away (the handler's own method), or report whether any is out.
bool WeaponsOut(std::uintptr_t actor, bool putAway) {
    if (!g_weaponCalls) return false;
    using PFN_Decode = std::uintptr_t(__fastcall*)(std::uint32_t);
    using PFN_Hide = void(__fastcall*)(std::uintptr_t, std::uintptr_t);
    bool out = false;
    for (int i = 0; i < 2; ++i) {
        std::uintptr_t w = *reinterpret_cast<const volatile std::uintptr_t*>(actor + game::kActorWeapons + 8 * i);
        if (!w || (*reinterpret_cast<const volatile std::uint32_t*>(w + game::kActorFlags124) & 0x400)) continue;
        out = true;
        if (!putAway) continue;
        std::uintptr_t handler =
            reinterpret_cast<PFN_Decode>(ExeBase() + game::kDecodeHandle)(*reinterpret_cast<const std::uint32_t*>(w));
        if (!handler) continue;
        auto vtable = *reinterpret_cast<const std::uintptr_t*>(handler);
        reinterpret_cast<PFN_Hide>(*reinterpret_cast<const std::uintptr_t*>(vtable + 0x80))(handler, w);
    }
    return out;
}

// Research (KH2COOP_FX_TRACE=1): which code starts effects on which actor, top entries every 10 s. Bench
// 2026-10-12: with the extra copy the host's effect pool filled in Final Xemnas (exe+0x4B00DA crash).
bool g_fxTrace = false;
struct FxCount {
    std::uint32_t rva;
    std::uintptr_t actor;
    std::uint32_t id, count;
};
FxCount g_fx[128];
int g_fxCount = 0;
std::uint32_t g_fxOverflow = 0;
std::uint64_t g_fxLastDump = 0;

void FxTrace(std::uint32_t rva, std::uintptr_t actor, std::uint32_t id) {
    int i = 0;
    for (; i < g_fxCount; ++i)
        if (g_fx[i].rva == rva && g_fx[i].actor == actor && g_fx[i].id == id) break;
    if (i == g_fxCount) {
        if (g_fxCount == 128) {
            ++g_fxOverflow;
            return;
        }
        g_fx[g_fxCount++] = {rva, actor, id, 0};
    }
    ++g_fx[i].count;
    std::uint64_t now = GetTickCount64();
    if (now - g_fxLastDump < 10000) return;
    g_fxLastDump = now;
    std::uintptr_t exe = ExeBase();
    std::uintptr_t player = *reinterpret_cast<const volatile std::uintptr_t*>(exe + game::kListHead);
    std::uintptr_t copy = PuppetCloneActor();
    Log("fx trace: last 10 s, %d distinct (+%u not kept); player exe+0x%llX, copy exe+0x%llX", g_fxCount, g_fxOverflow,
        static_cast<unsigned long long>(player ? player - exe : 0), static_cast<unsigned long long>(copy ? copy - exe : 0));
    for (int n = 0; n < 8; ++n) {
        int best = -1;
        for (int k = 0; k < g_fxCount; ++k)
            if (g_fx[k].count && (best < 0 || g_fx[k].count > g_fx[best].count)) best = k;
        if (best < 0) break;
        const FxCount& f = g_fx[best];
        Log("  %5u x  from exe+0x%X on %s exe+0x%llX, effect %u", f.count, f.rva,
            f.actor == copy ? "the copy" : f.actor == player ? "our Sora" : "actor",
            static_cast<unsigned long long>(f.actor > exe ? f.actor - exe : f.actor), f.id);
        g_fx[best].count = 0;
    }
    g_fxCount = 0;
    g_fxOverflow = 0;
}

// Research (same switch): the effect pool's allocator exe+0x4AF240(pool, size) counted by 8-frame call stack.
constexpr std::uintptr_t kPoolAlloc = 0x4AF240;
constexpr std::uint8_t kPoolAllocBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
constexpr std::uintptr_t kEffectPoolPtr = 0x2B0EC08;
using PFN_PoolAlloc = std::uintptr_t(__fastcall*)(std::uintptr_t pool, std::uint64_t size);
PFN_PoolAlloc g_realPoolAlloc = nullptr;
struct AllocCount {
    std::uint32_t stack[8];
    std::uint32_t count;
    std::uint64_t bytes;
};
AllocCount g_alloc[96];
int g_allocCount = 0;
std::uint64_t g_allocLastDump = 0, g_allocFailed = 0;
SRWLOCK g_allocLock = SRWLOCK_INIT;

std::uintptr_t __fastcall HookPoolAlloc(std::uintptr_t pool, std::uint64_t size) {
    std::uintptr_t result = g_realPoolAlloc(pool, size);
    std::uintptr_t exe = ExeBase();
    if (pool != *reinterpret_cast<const volatile std::uintptr_t*>(exe + kEffectPoolPtr)) return result;
    void* frames[9] = {};
    USHORT n = RtlCaptureStackBackTrace(1, 9, frames, nullptr);
    std::uint32_t stack[8] = {};
    stack[0] = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - exe);
    for (int i = 1; i < 8 && i < n; ++i) {
        auto f = reinterpret_cast<std::uintptr_t>(frames[i]);
        stack[i] = f > exe && f < exe + 0x3000000 ? static_cast<std::uint32_t>(f - exe) : 0;
    }
    AcquireSRWLockExclusive(&g_allocLock);
    if (!result) ++g_allocFailed;
    int i = 0;
    for (; i < g_allocCount; ++i)
        if (std::memcmp(g_alloc[i].stack, stack, sizeof(stack)) == 0) break;
    if (i == g_allocCount && g_allocCount < 96) {
        g_alloc[g_allocCount] = {};
        std::memcpy(g_alloc[g_allocCount++].stack, stack, sizeof(stack));
    }
    if (i < g_allocCount) {
        ++g_alloc[i].count;
        g_alloc[i].bytes += size;
    }
    std::uint64_t now = GetTickCount64();
    if (now - g_allocLastDump >= 10000) {
        g_allocLastDump = now;
        std::uint32_t used = *reinterpret_cast<const volatile std::uint32_t*>(pool + 0x18);
        Log("fx trace: effect pool allocations, last 10 s (in use now %u bytes, failed %llu):", used,
            static_cast<unsigned long long>(g_allocFailed));
        for (int k = 0; k < 8; ++k) {
            int best = -1;
            for (int j = 0; j < g_allocCount; ++j)
                if (g_alloc[j].count && (best < 0 || g_alloc[j].bytes > g_alloc[best].bytes)) best = j;
            if (best < 0) break;
            const AllocCount& a = g_alloc[best];
            Log("  %6llu bytes in %5u x  stack exe+0x%X <- 0x%X <- 0x%X <- 0x%X <- 0x%X <- 0x%X <- 0x%X <- 0x%X",
                static_cast<unsigned long long>(a.bytes), a.count, a.stack[0], a.stack[1], a.stack[2], a.stack[3],
                a.stack[4], a.stack[5], a.stack[6], a.stack[7]);
            g_alloc[best].count = 0;
        }
        g_allocCount = 0;
    }
    ReleaseSRWLockExclusive(&g_allocLock);
    return result;
}

// Research (KH2COOP_FX_STOP_TRACE=1, TODO 1.30): an AI script starts an effect with exe+0x42D540(record)
// (record+8 = effect id; the new effect's handle is written back to record+0) and stops it later with
// exe+0x41E1C0(record) (-> exe+0x2BE8F0) or exe+0x41E270(record) (record+0x10 != 0: exe+0x2BE6A0, else
// exe+0x2BE630 with record+8); both take the effect's handle at record+0. Counted per effect id
// (counts named 'at once' / 'fades' / 'timed' after those three; what each does isn't checked),
// logged every 10 s. Bench 2026-10-13:
// in Final Xemnas the looping laser effects (ids 28-40) lived ~10 s in the game that overflowed, <1 s
// in the other.
constexpr std::uintptr_t kAiFxStart = 0x42D540, kAiFxKill = 0x41E1C0, kAiFxStop = 0x41E270;
constexpr std::uint8_t kAiFxStartBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10,
                                            0x48, 0x89, 0x7C, 0x24, 0x18, 0x41, 0x56};
constexpr std::uint8_t kAiFxKillBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9};
constexpr std::uint8_t kAiFxStopBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x8B, 0x59, 0x10};
using PFN_AiFx = void(__fastcall*)(std::uint32_t*);
PFN_AiFx g_realAiFxStart = nullptr, g_realAiFxKill = nullptr, g_realAiFxStop = nullptr;
struct AiFxCount {
    std::uint32_t starts, kills, fades, timed;
};
AiFxCount g_aiFx[128];
std::uint32_t g_aiFxHandle[1024];
std::uint16_t g_aiFxId[1024];
int g_aiFxNext = 0;
std::uint32_t g_aiFxUnknown = 0;
std::uint64_t g_aiFxLastDump = 0;

AiFxCount* AiFxFor(std::uint32_t handle) {
    if (!handle) return nullptr;
    for (int i = 0; i < 1024; ++i)
        if (g_aiFxHandle[i] == handle) return g_aiFxId[i] < 128 ? &g_aiFx[g_aiFxId[i]] : nullptr;
    return nullptr;
}

void AiFxDump() {
    std::uint64_t now = GetTickCount64();
    if (now - g_aiFxLastDump < 10000) return;
    g_aiFxLastDump = now;
    char line[640] = {};
    int n = 0;
    for (int id = 0; id < 128 && n < 600; ++id) {
        const AiFxCount& c = g_aiFx[id];
        if (c.starts || c.kills || c.fades || c.timed)
            n += std::snprintf(line + n, sizeof(line) - n, " %d:%u/%u/%u/%u", id, c.starts, c.kills, c.fades,
                               c.timed);
    }
    Log("fx stop trace: last 10 s, effect id: AI starts/stops at once/fades/timed stops:%s; stops of effects not "
        "seen starting %u", line, g_aiFxUnknown);
    std::memset(g_aiFx, 0, sizeof(g_aiFx));
    g_aiFxUnknown = 0;
}

void __fastcall HookAiFxStart(std::uint32_t* record) {
    std::uint32_t id = record[2];
    g_realAiFxStart(record);
    if (id < 128) ++g_aiFx[id].starts;
    g_aiFxHandle[g_aiFxNext] = record[0];
    g_aiFxId[g_aiFxNext] = static_cast<std::uint16_t>(id);
    g_aiFxNext = (g_aiFxNext + 1) % 1024;
    AiFxDump();
}

void __fastcall HookAiFxKill(std::uint32_t* record) {
    if (AiFxCount* c = AiFxFor(record[0])) ++c->kills;
    else ++g_aiFxUnknown;
    g_realAiFxKill(record);
}

void __fastcall HookAiFxStop(std::uint32_t* record) {
    if (AiFxCount* c = AiFxFor(record[0])) ++(record[4] ? c->fades : c->timed);
    else ++g_aiFxUnknown;
    g_realAiFxStop(record);
}

std::uint64_t __fastcall HookEffectStart(std::uintptr_t actor, std::uint64_t id, std::uint64_t a3, std::uint32_t a4,
                                        std::uintptr_t a5) {
    if (g_copyHeld.at && reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == ExeBase() + kReshowFlashReturn &&
        (actor == g_copyBlades[0] || actor == g_copyBlades[1])) {
        ++g_flashesSkipped;  // the copy's held Keyblade (TODO 1.407): the caller ignores the result
        return 0;
    }
    if (g_fxTrace)
        FxTrace(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase()), actor,
                static_cast<std::uint32_t>(id));
    if (g_weaponHold && g_actor &&
        reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == ExeBase() + kReshowFlashReturn &&
        // The list head this frame, compared through ReadAt: no stamp here. Our Sora's own update hides the Keyblade
        // each frame even with the stamp refused, and each re-show would start this flash (MODLOG 640; review 2026-12-06).
        g_actor == Sora() &&  // else the effect starts as usual
        (actor == ReadAt<std::uintptr_t>(g_actor + game::kActorWeapons) || actor == ReadAt<std::uintptr_t>(g_actor + game::kActorWeapons + 8))) {
        ++g_flashesSkipped;
        return 0;  // the caller ignores the result
    }
    return g_realEffectStart(actor, id, a3, a4, a5);
}

// The MP recharge stands still while we're down (your pick 2026-12-31, issue 12, TODO 1.560): what our Sora's own update counted
// on goes back. Only that: an Ether during a recharge lowers this same float, outside that update.
float g_mpLeft = 0.0f;  // as this update began; 0: not recharging
bool g_mpHeld = false;  // logged for this down
void HoldMpRecharge(std::uintptr_t actor) {
    std::uintptr_t sheet = 0;
    float left = 0.0f;
    if (!(g_mpLeft > 0.0f) || !ReadAny(actor + game::kActorStats, &sheet) || !sheet || !ReadAny(sheet + game::kSheetMpLeft, &left) ||
        !(left > 0.0f) || left >= g_mpLeft)  // 0: it just ended, the MP is back
        return;
    *reinterpret_cast<float*>(sheet + game::kSheetMpLeft) = g_mpLeft;
    if (!g_mpHeld) Log("downed: MP recharge held at %.0f", g_mpLeft);
    g_mpHeld = true;
}

void GoUp(const char* why) {
    g_state = State::Up;
    g_mpHeld = false;
    g_mpLeft = 0.0f;
    g_mickeyHold = false;
    g_fullGetUp = false;
    g_weaponHold = false;
    g_actor = 0;
    g_actorHeld = {};
    g_retakeOk = true;  // each down logs its own refusal
    InputBlock(0);
    Log("downed: %s", why);
}

// Effects keep running off-screen (KH2COOP_FX_OFFSCREEN_RUN=1, default; TODO 1.30). The effect update
// exe+0x2BD190 asks exe+0x1702C0 whether each effect is off-screen (outside the camera's view, exe+0x186130,
// or behind an occluder) and steps it with exe+0x2C28E0(system, offscreen); an effect whose data (system+0xA0)
// has +0xF8 set then pauses without aging, so a looping one never ends. Solo, a boss stays near the camera; in
// co-op it can fight the other player away from it. Bench 2026-10-13: Final Xemnas's looping lasers (ids 28-40,
// a new set every second, never stopped by his script) paused in the game whose camera didn't see him, ~11 of
// each piled up and filled the effect pool (crash exe+0x4B00DA).
constexpr std::uintptr_t kFxStep = 0x2C28E0;
constexpr std::uint8_t kFxStepBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30};
constexpr std::uintptr_t kFxSystemData = 0xA0, kFxPausesOffscreen = 0xF8;
using PFN_FxStep = std::uint64_t(__fastcall*)(std::uintptr_t, int);
PFN_FxStep g_realFxStep = nullptr;
std::uint32_t g_fxKeptRunning = 0;

std::uint64_t __fastcall HookFxStep(std::uintptr_t system, int offscreen) {
    if (offscreen) {
        __try {
            auto data = *reinterpret_cast<const std::uintptr_t*>(system + kFxSystemData);
            if (data && *reinterpret_cast<const std::uint8_t*>(data + kFxPausesOffscreen)) {
                offscreen = 0;
                if (++g_fxKeptRunning == 1 || g_fxKeptRunning % 100000 == 0)
                    Log("effects: off-screen effects kept running %u times (they would pause there)", g_fxKeptRunning);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return g_realFxStep(system, offscreen);
}

}  // namespace

void DownedInit() {
    if (EnvInt("KH2COOP_FX_OFFSCREEN_RUN", 1) == 1)
        HookFunction(kFxStep, kFxStepBytes, sizeof(kFxStepBytes), reinterpret_cast<void*>(HookFxStep),
                     reinterpret_cast<void**>(&g_realFxStep), "effect step (off-screen effects keep running)");
    g_on = EnvInt("KH2COOP_DOWNED", 1) == 1;
    if (!g_on) return;
    g_downFrames = EnvInt("KH2COOP_DOWN_SECONDS", 30) * 60;
    g_fxTrace = EnvInt("KH2COOP_FX_TRACE", 0) == 1;
    if (g_fxTrace)
        HookFunction(kPoolAlloc, kPoolAllocBytes, sizeof(kPoolAllocBytes), reinterpret_cast<void*>(HookPoolAlloc),
                     reinterpret_cast<void**>(&g_realPoolAlloc), "effect pool allocator (research trace)");
    if (EnvInt("KH2COOP_FX_STOP_TRACE", 0) == 1) {
        HookFunction(kAiFxStart, kAiFxStartBytes, sizeof(kAiFxStartBytes), reinterpret_cast<void*>(HookAiFxStart),
                     reinterpret_cast<void**>(&g_realAiFxStart), "AI effect start (research trace)");
        HookFunction(kAiFxKill, kAiFxKillBytes, sizeof(kAiFxKillBytes), reinterpret_cast<void*>(HookAiFxKill),
                     reinterpret_cast<void**>(&g_realAiFxKill), "AI effect stop at once (research trace)");
        HookFunction(kAiFxStop, kAiFxStopBytes, sizeof(kAiFxStopBytes), reinterpret_cast<void*>(HookAiFxStop),
                     reinterpret_cast<void**>(&g_realAiFxStop), "AI effect fade/timed stop (research trace)");
    }
    g_weaponCalls =
        std::memcmp(reinterpret_cast<const void*>(ExeBase() + game::kDecodeHandle), kDecodeHandleBytes,
                    sizeof(kDecodeHandleBytes)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(ExeBase() + kWeaponAppearFx), kWeaponAppearFxBytes,
                    sizeof(kWeaponAppearFxBytes)) == 0;
    if (g_weaponCalls &&
        !HookFunction(kEffectStart, kEffectStartBytes, sizeof(kEffectStartBytes), reinterpret_cast<void*>(HookEffectStart),
                      reinterpret_cast<void**>(&g_realEffectStart), "effect start (Keyblade flash while downed)"))
        g_weaponCalls = false;  // hiding it every frame without the hook fills the effect pool
    if (!g_weaponCalls) Log("downed: weapon function bytes differ (other game build?); the Keyblade stays as the game has it");
    if (!InputInjectEnable()) Log("downed: input hook missing; a downed player could still move");
    Log("downed: on (a lethal hit with the other player in the room = down for up to %d s; both down = Game Over)",
        g_downFrames / 60);
}

bool DownedIsDown() { return g_on && g_state != State::Up; }

void DownedReviveNow(const char* why) {
    if (!g_on || g_state == State::Up || !g_actor || g_actor != Sora() || g_dieWanted) return;
    std::uintptr_t actor = g_actor;
    SetHpAtLeast(actor, ReviveHp(static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot + 4))), why);
    WeaponsOut(actor, false);
    g_reviveWanted = false;
    ++g_revives;
    GoUp(why);
    // Straight to idle: only our get-up steps end these motions, and the game counts 253 as protected ('star'), which
    // the move's script waits out (bench 2026-11-29: the friend's move never started from a get-up).
    int motion = *reinterpret_cast<const volatile std::int32_t*>(actor + game::kActorMotion);
    if (motion == kMotionLying || motion == kMotionRescueGetUp || motion == kMotionKnockedOut)
        PuppetSetMotion(actor, kMotionIdle);
}
// Getting up counts as up for the other game: we already have HP back and can't be hurt. Sending "down"
// for it made the other game's lethal hit a real death (bench 2026-10-06 23:27:57: friend hit for 18 at HP 2
// while the host was in its get-up motion -> the friend alone at Game Over).
bool DownedIsLying() { return g_on && g_state == State::Down; }

bool DownedInterceptDamage(std::uintptr_t actor, int delta, int react, int* hpOut) {
    if (!g_on || delta >= 0 || actor == 0 || actor != Sora()) return false;
    int hp = static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot));
    if (g_state != State::Up || g_wallGuard) {  // down or getting up: nothing hurts
        ++g_hitsDropped;
        *hpOut = hp;
        return true;
    }
    if (hp + delta > 0 || hp <= 0 || !PartnerUp()) return false;  // not lethal, already dead, or alone
    *hpOut = hp > 1 ? PuppetApplyHp(actor, -(hp - 1), react) : hp;  // the hit lands, but leaves 1 HP
    // TODO 1.320 (your pick 2026-11-29): a boss move holding our Sora carries on with it (Final Xemnas's desperation
    // move, shared_move.cpp): a down there would block its capture's motions and the move never ends (white screen).
    if (SharedMoveHoldsOurSora()) {
        if (g_moveSaves++ < 20)
            Log("downed: a lethal hit (%d at HP %d) while a boss move holds our Sora: left at 1 HP, not down", -delta, hp);
        return true;
    }
    g_state = State::Down;
    g_actor = actor;
    g_actorHeld = live::TakeActor(actor);  // our Sora, being hit: in the list
    g_since = g_frame;
    g_calmSince = 0;
    g_reviveWanted = g_dieWanted = g_standDone = false;
    g_reviveHp = 0;
    g_rescueMotions = PuppetHasMotion(actor, kMotionLying) && PuppetHasMotion(actor, kMotionRescueGetUp);
    int form = PuppetDriveForm();
    g_captureEnd = StandInWeAreCaptured();  // the die / a card (the form byte stays 0 then)
    g_revertWanted = form != 0 || g_captureEnd;
    g_formEnding = false;
    InputBlock(static_cast<std::uint16_t>(~kStart));  // all but Start (shared combat pause) and the camera stick
    ++g_downs;
    if (g_captureEnd)
        Log("downed: our Sora took a lethal hit (%d at HP %d) while a boss's capture (die / card) has it; down "
            "instead of dead, the other player is still up; ending the capture first", -delta, hp);
    else if (form)
        Log("downed: our Sora took a lethal hit (%d at HP %d) in Drive Form %d; down instead of dead, the other "
            "player is still up; ending the form first", -delta, hp, form);
    else
        Log("downed: our Sora took a lethal hit (%d at HP %d); down instead of dead, the other player is still up "
            "(%s)", -delta, hp, g_rescueMotions ? "lying, motion 252" : "motion set without 252/253: collapse pose");
    return true;
}

bool DownedInterceptHeal(std::uintptr_t actor, int amount, bool revives, const char* what) {
    if (!g_on || g_state != State::Down || actor == 0 || actor != g_actor || amount <= 0) return false;
    if (g_mickeyHold) {
        if (g_healsDropped++ < 20) Log("downed: %s (+%d) does nothing: only the other player's Mickey gets us up", what, amount);
        return true;
    }
    if (!revives) {
        if (g_healsDropped++ < 20) Log("downed: %s (+%d) does nothing while down", what, amount);
        return true;
    }
    if (g_reviveWanted || g_dieWanted || PartnerOut()) return true;  // both out: no one gets up from a heal still on its way (TODO 1.539)
    int maxHp = static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot + 4));
    int healed = 1 + amount < maxHp ? 1 + amount : maxHp;
    g_reviveHp = healed > ReviveHp(maxHp) ? healed : ReviveHp(maxHp);
    g_reviveWanted = true;
    ++g_healRevives;
    Log("downed: %s (+%d) reached our Sora: getting up now with HP %d", what, amount, g_reviveHp);
    return true;
}

// Not while the form ends: the game's own Revert must run as usual.
bool DownedBlocksMotion(std::uintptr_t actor) {
    return g_on && g_state != State::Up && actor == g_actor && !g_revertWanted && !g_formEnding;
}

void DownedBeforeUpdate(std::uintptr_t actor) {
    if (!g_on || g_state == State::Up || !g_actor || actor != g_actor) return;
    std::uintptr_t sheet = 0;
    g_mpLeft = 0.0f;
    if (ReadAny(actor + game::kActorStats, &sheet) && sheet) ReadAny(sheet + game::kSheetMpLeft, &g_mpLeft);
}

void DownedAfterUpdate(std::uintptr_t actor) {
    if (!g_on) return;
    if (g_copyHeld.at && (actor == g_copyBlades[0] || actor == g_copyBlades[1]) && live::Same(g_copyHeld)) {
        WeaponsOut(g_copyHeld.at, true);  // after the Keyblade's own re-show, as for ours below (TODO 1.407)
        return;
    }
    if (g_state == State::Up || !g_actor) return;
    if (actor != g_actor) {
        // A weapon's own update shows it again while it has the owner's motion (253 in W_EX010.mset):
        // putting it away after that update is what the frame shows (bench 2026-10-06 19:28). Its Keyblades are read
        // through our Sora, so only while it's the list head with its stamp (TODO 8.15); the down's own steps below
        // run in our Sora's own update, on the game's own argument.
        if (g_weaponHold && g_weaponCalls && g_actor == Sora() && live::Same(g_actorHeld) &&
            (actor == ReadAt<std::uintptr_t>(g_actor + game::kActorWeapons) || actor == ReadAt<std::uintptr_t>(g_actor + game::kActorWeapons + 8)))
            WeaponsOut(g_actor, true);
        return;
    }
    HoldMpRecharge(actor);
    if (g_revertWanted && !g_dieWanted && g_captureEnd) {
        g_revertWanted = false;
        using PFN_Trap = void(__fastcall*)(std::uint64_t*);
        auto end = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 243));  // trap_player_capture_form_end
        std::uint64_t args[16] = {};
        if (end) end(args);
        g_formEnding = end != nullptr;
        g_formSince = g_frame;
        Log("downed: %s", end ? "capture end sent (the game's trap_player_capture_form_end)"
                              : "can't end the capture (no such call): collapse pose");
        return;
    }
    if (g_revertWanted && !g_dieWanted) {
        g_revertWanted = false;
        if (PuppetRevertForm(actor)) {
            g_formEnding = true;
            g_formSince = g_frame;
            Log("downed: Revert sent for the Drive Form");
        } else {
            Log("downed: can't end the Drive Form (no command hook): collapse pose");
        }
        return;
    }
    if (g_formEnding) return;  // DownedFrame moves us to the new normal Sora
    if (g_dieWanted) {
        g_dieWanted = false;
        GoUp("both players are down: Game Over");
        ++g_bothDown;
        int hp = static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot));
        if (hp > 0) PuppetApplyHp(actor, -hp, 0);  // the game's own death
        return;
    }
    if (g_reviveWanted && !StopHolds(actor)) {  // a stop holds it (TODO 1.355)
        g_reviveWanted = false;
        int hp = static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot));
        int maxHp = static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot + 4));
        int target = g_reviveHp > 0 ? g_reviveHp : ReviveHp(maxHp);
        g_reviveHp = 0;
        SetHpAtLeast(actor, target, "getting up");
        g_state = State::GettingUp;
        g_since = g_frame;
        g_lastClock = 0.0f;
        g_weaponBack = false;
        ++g_revives;
        if (g_rescueMotions) {
            if (g_fullGetUp) PuppetSetMotion(actor, kMotionRescueGetUp);
            else PuppetSetMotion(actor, kMotionRescueGetUp, kGetUpBlend, kGetUpFrom);
            g_getUpCap = kRescueGetUpMaxFrames - (g_fullGetUp ? 0 : static_cast<int>(kGetUpFrom));
        } else {
            // Still in the flight of its last hit (action 4, L2488; TODO 1.263). Only that one: a Light Cycle's action
            // (0x17) drives it, and its rider has no get-up motion either.
            if (GrabSyncActionId(actor) == 4) GrabSyncIdleAction(actor, "our Sora getting up");
            PuppetSetMotion(actor, kMotionIdle);
            g_standDone = true;
        }
        Log("downed: getting up with HP %d/%d (%s)", target > hp ? target : hp, maxHp,
            !g_rescueMotions ? "a plain stand-up" : g_fullGetUp ? "the whole get-up, after a Healing Light"
                                                                : "the get-up from frame 119");
        return;
    }
    int motion = *reinterpret_cast<const volatile std::int32_t*>(actor + game::kActorMotion);
    if (g_state == State::GettingUp) {
        if (g_standDone) return;
        float clock = *reinterpret_cast<const volatile float*>(actor + game::kActorMotionClock);
        g_weaponHold = g_rescueMotions && motion == kMotionRescueGetUp && !g_weaponBack && clock < kWeaponBackFrame;
        if (g_rescueMotions && motion == kMotionRescueGetUp && !g_weaponBack) {
            if (clock < kWeaponBackFrame) {
                WeaponsOut(actor, true);  // still put away until 253's own trigger
            } else if (WeaponsOut(actor, false)) {
                g_weaponBack = true;      // the trigger brought it back
            } else if (clock >= kWeaponBackFrame + 6.0f) {
                using PFN_AppearFx = void(__fastcall*)(std::uintptr_t);
                reinterpret_cast<PFN_AppearFx>(ExeBase() + kWeaponAppearFx)(actor);  // the trigger's own call
                g_weaponBack = true;
                Log("downed: Keyblade brought back at frame %.0f of the get-up", clock);
            }
        }
        // 253 finished: it moved on, wrapped back to its start, reached its last frame, or ran too long.
        if (motion != kMotionRescueGetUp || clock + 1.0f < g_lastClock || clock >= kGetUpLast ||
            g_frame - g_since > static_cast<std::uint64_t>(g_getUpCap)) {
            PuppetSetMotion(actor, kMotionIdle);  // the game sets nothing itself after these motions
            g_standDone = true;
        }
        g_lastClock = clock;
        return;
    }
    // A ground dash (Quick Run, Dodge Roll) is an action with a speed of its own: it went on under the down, sliding us along,
    // and after the get-up the stick did nothing until a jump (issue 12, L2640, TODO 1.548).
    if (GrabSyncActionId(actor) == kActionDash) {
        Log("downed: knocked out in a dash: its action ended");
        GrabSyncIdleAction(actor, "our Sora down");
    }
    if (g_rescueMotions) {
        // Ours; the game's own changes stay blocked. From its own set: a claymore's ride is a 252 too, of the claymore's
        // set, and Sora stayed in the riding pose (TODO 1.364).
        if (motion != kMotionLying || ReadAt<std::uintptr_t>(actor + game::kActorMotionBank)) PuppetSetMotion(actor, kMotionLying);
        g_weaponHold = true;
        WeaponsOut(actor, true);  // put away while down (the game draws it in a fight)
        return;
    }
    if (motion != kMotionKnockedOut) {
        PuppetSetMotion(actor, kMotionKnockedOut);  // our own call; the game's own changes stay blocked
        return;
    }
    auto* clock = reinterpret_cast<float*>(actor + game::kActorMotionClock);
    if (*clock >= kHoldFrame) *clock = kHoldFrame - 1.0f;  // the next update shows ~kHoldFrame again
}

void DownedMickeyHold() {
    if (!g_on) return;
    std::uintptr_t actor = Sora();
    if (!actor) return;
    // As a normal down: alive at 1 HP (the game left it dead at 0, movement off).
    if (std::memcmp(reinterpret_cast<const void*>(ExeBase() + game::kSoraRevive), kSoraReviveBytes, sizeof(kSoraReviveBytes)) == 0) {
        reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kSoraRevive)(actor);
        int hp = static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot));
        if (hp > 1) PuppetApplyHp(actor, 1 - hp, 0);
        Log("downed: the game's revive (exe+0x3AA8D0) on our Sora, then HP %d -> 1", hp);
    } else {
        Log("downed: the game's revive doesn't match this build: dead flag only (no jump after the get-up)");
    }
    ClearDead(actor);
    SetHpAtLeast(actor, 1, "down after the other player's Mickey");
    g_state = State::Down;
    g_actor = actor;
    g_actorHeld = live::TakeActor(actor);
    g_since = g_frame;
    g_calmSince = 0;
    g_reviveWanted = g_dieWanted = g_standDone = false;
    g_revertWanted = g_formEnding = g_captureEnd = false;
    g_reviveHp = 0;
    g_rescueMotions = PuppetHasMotion(actor, kMotionLying) && PuppetHasMotion(actor, kMotionRescueGetUp);
    g_mickeyHold = true;
    InputBlock(static_cast<std::uint16_t>(~kStart));
    ++g_downs;
    Log("downed: down while the other player's Mickey is out (no time limit; %s)",
        g_rescueMotions ? "lying, motion 252" : "motion set without 252/253: collapse pose");
}

void DownedMickeyRevive() {
    if (!g_on || g_state != State::Down || !g_mickeyHold) return;
    g_mickeyHold = false;
    g_reviveHp = static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot + 4));
    g_reviveWanted = true;
    g_fullGetUp = true;
    Log("downed: the other player's Healing Light: getting up with full HP");
}

// Their Mickey's last HP got their Sora up with half HP (bench 2026-10-18): your rule, for balance, we stay down as in
// a normal down: the timer starts now, a heal (theirs too) gets us up.
void DownedMickeyRelease() {
    if (!g_on || g_state != State::Down || !g_mickeyHold) return;
    g_mickeyHold = false;
    g_since = g_frame;
    g_calmSince = 0;
    Log("downed: the other player's Mickey got their Sora up with half HP: we stay down, the usual timer starts (%d s)",
        g_downFrames / 60);
}

void DownedMickeyEnd() {
    if (!g_on || g_state != State::Down || !g_mickeyHold) return;
    g_mickeyHold = false;
    g_dieWanted = true;
}

// Whether the copy is down or in its get-up before 253's trigger: the copy (and its two Keyblades), else none.
live::Held CopyToHold(int down) {
    if (down < 0 || !g_weaponCalls) return {};
    const live::Held h = PuppetCloneHeld();
    float clock = 0.0f;
    int motion = -1;
    std::uintptr_t bank = 1;
    if (!h.at || !live::Same(h) || !ReadAny(h.at + game::kActorMotionClock, &clock)) return {};
    // The copy itself still plays that motion from its own set: a flag left behind never holds a fighting copy's Keyblade.
    if (!ReadAny(h.at + game::kActorMotion, &motion) || motion != down ||
        !ReadAny(h.at + game::kActorMotionBank, &bank) || bank)
        return {};
    if (down != kMotionLying && clock >= (down == kMotionHalfGetUp ? kHalfGetUpWeaponFrame : kWeaponBackFrame)) return {};
    for (int i = 0; i < 2; ++i)
        if (!ReadAny(h.at + game::kActorWeapons + 8 * i, &g_copyBlades[i])) return {};
    return h;
}

// Once a frame (TODO 1.407).
void CopyHoldFrame() {
    const bool was = g_copyHeld.at != 0;
    const int down = PuppetCopyDown();
    g_copyHeld = CopyToHold(down);
    if (was != (g_copyHeld.at != 0))
        Log(was ? "downed: the copy's Keyblade back to its own rule" : "downed: the copy %s: its Keyblade held away",
            down == kMotionLying ? "lies" : "gets up");
}

// Once a frame while the wall guard is on (TODO 1.507). No actor kept: our Sora is asked for each time, and a room load or
// the ride's end (another action) ends it.
void WallGuardFrame() {
    if (ReadExe<std::uint8_t>(game::kOpenMenu) != 0xFF) {  // a pause doesn't run it out
        ++g_wallGuard;
        return;
    }
    const std::uintptr_t sora = ReadExe<std::uint8_t>(game::kInField) ? Sora() : 0;
    std::int32_t motion = -1;
    const bool riding = sora && GrabSyncActionId(sora) == kActionCycle && ReadAny(sora + game::kActorMotion, &motion);
    if (riding && motion == kMotionCrash) g_wallCrash = true;
    else if (!riding || g_wallCrash || g_frame - g_wallGuard >= kWallGuardFrames) {
        Log("downed: hits cost HP again %llu frames after the get-up (%s)", static_cast<unsigned long long>(g_frame - g_wallGuard),
            !riding ? "off the cycle" : g_wallCrash ? "the wall's bounce has played" : "no wall hit");
        g_wallGuard = 0;
    }
}

void DownedFrame() {
    if (!g_on) return;
    ++g_frame;
    CopyHoldFrame();
    if (g_frame % 600 == 0 && g_downs)
        Log("downed: downs %u, revives %u (by a heal %u), both down %u, hits dropped while down %u, heals dropped %u, "
            "Keyblade flashes skipped %u", g_downs, g_revives, g_healRevives, g_bothDown, g_hitsDropped, g_healsDropped,
            g_flashesSkipped);
    if (g_wallGuard) WallGuardFrame();
    if (g_state == State::Up) return;
    __try {
        // The Drive Form ended: the game made a new normal Sora the player. The down continues on it.
        if (g_formEnding && ReadExe<std::uint8_t>(game::kInField) && Sora() && Sora() != g_actor) {
            g_formEnding = false;
            g_actor = Sora();
            g_actorHeld = live::TakeActor(g_actor);
            g_rescueMotions = PuppetHasMotion(g_actor, kMotionLying) && PuppetHasMotion(g_actor, kMotionRescueGetUp);
            Log("downed: the %s ended after %llu frames; down on the normal Sora (%s)",
                g_captureEnd ? "capture" : "Drive Form", static_cast<unsigned long long>(g_frame - g_formSince),
                g_rescueMotions ? "lying, motion 252" : "motion set without 252/253: collapse pose");
        } else if (g_formEnding && g_frame - g_formSince > kFormEndFrames) {
            g_formEnding = false;
            Log("downed: the %s didn't end within %d frames: collapse pose", g_captureEnd ? "capture" : "Drive Form",
                kFormEndFrames);
        }
        // Room change, Continue or title: our Sora is a new actor; nothing to hold.
        if (Sora() != g_actor || !ReadExe<std::uint8_t>(game::kInField) || ReadExe<std::uint8_t>(game::kNow) == 0xFF) {
            GoUp("our Sora changed (room load); up again");
            return;
        }
        // Our Sora's stamp is refused (TODO 8.15: a full address map, no free hook, the dev fake), yet it's still the
        // list head, the game's player: taken again, the down goes on; only the Keyblade reads wait for a stamp (your
        // pick 2026-12-06: ending the down here left a Sora that was still there lying with nothing to get it up).
        if (!live::Same(g_actorHeld)) {
            g_actorHeld = live::TakeActor(g_actor);
            const bool ok = g_actorHeld.at != 0;
            if (ok != g_retakeOk && g_retakeLines++ < 40)
                Log(ok ? "downed: our Sora taken again (liveness): the down goes on, the Keyblade reads too"
                       : "downed: our Sora's stamp refused (liveness: a full map, no free hook, a fake): the down goes "
                         "on, the Keyblade reads wait");
            g_retakeOk = ok;
        }
        // A stop set on our Sora (an RC's stop-all, the Samurai's Duel, F823, F981) holds its down and get-up motions:
        // their timers wait with them, so no revive or get-up passes unseen in the freeze (your rule 2026-12-01, TODO
        // 1.355). An open menu (the combat pause, the Start menu) waits the same: a pause never runs a down out (your
        // rule 2026-12-07, TODO 1.391).
        static std::uint64_t stopFrames = 0;
        const bool menu = ReadExe<std::uint8_t>(game::kOpenMenu) != 0xFF;
        if (menu || StopHolds(g_actor)) {
            ++g_since;
            if (g_calmSince) ++g_calmSince;
            if (stopFrames++ == 0)
                Log(menu ? "downed: a menu is open (0x%02X): our down and get-up wait"
                         : "downed: a stop holds our downed Sora: its down and get-up wait",
                    ReadExe<std::uint8_t>(game::kOpenMenu));
            return;
        }
        if (stopFrames) {
            Log("downed: the wait ended after %llu frames: the down goes on", static_cast<unsigned long long>(stopFrames));
            stopFrames = 0;
        }
        if (g_state == State::GettingUp) {
            if (g_standDone && g_frame - g_since >= kGetUpFrames) {
                if (GrabSyncActionId(g_actor) == kActionCycle) {
                    g_wallGuard = g_frame;
                    g_wallCrash = false;
                    Log("downed: on a Light Cycle: no HP lost until a wall's bounce has played (TODO 1.507)");
                }
                GoUp("control is back");
            }
            return;
        }
        if (g_mickeyHold) return;  // the other player's Mickey decides (mickey_sync.cpp)
        if (PartnerOut()) {
            // The Host's roll for Mickey can come a moment after the news that it is down: without it our Game Over rolls alone, and
            // Mickey came for one player only (TODO 1.539).
            static std::uint64_t waitDown = 0, waitSince = 0;
            if (waitDown != g_since) waitDown = g_since, waitSince = g_frame;
            if (g_frame - waitSince < kRollWaitFrames && MickeyRollComing()) return;
            if (g_frame != waitSince && !g_dieWanted)
                Log("downed: our Game Over waited %llu frames for the host's roll for Mickey", static_cast<unsigned long long>(g_frame - waitSince));
            g_dieWanted = true;
            return;
        }
        bool battle = ReadExe<std::uint32_t>(game::kBattle) != 0;
        g_calmSince = battle ? 0 : (g_calmSince ? g_calmSince : g_frame);
        if (g_frame - g_since >= static_cast<std::uint64_t>(g_downFrames) ||
            (g_calmSince && g_frame - g_calmSince >= kAfterBattleFrames))
            g_reviveWanted = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        GoUp("exception; up again");
    }
}

}  // namespace kh2coop
