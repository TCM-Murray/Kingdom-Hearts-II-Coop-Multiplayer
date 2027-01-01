// World mirror: one brain, the host's (TODO 1.55 step 3, docs/WORLD_MIRROR_RESEARCH.md), for every enemy type, with
// world sync. On by default since session 34 (you, 2026-10-13: "have the one brain AI enabled by default"); the
// switch (ONE_BRAIN), the type list (ONE_BRAIN_TYPES) and two brains were removed in session 35.
//   Friend: an enemy bound to a host enemy (world_sync.cpp) no longer thinks: its brain exe+0x3B4460 (AI
//           script + action script) is skipped (aggro.cpp HookBrain asks WorldSyncSkipsBrain). Its position,
//           motion and HP already come from the host; host enemies without a stat block are bound too.
//   Host:   the script calls that change how an enemy looks (fades, hide/show, parts, stealth, flags, attack
//           patterns, collision, effects) are sent as they happen, in "KH2V" packets (reliable, in order).
//   Friend: runs the same call on its enemy bound to the host's (by the host's enemy number, sent with the call),
//           else on its actor at the same address (actors from a room load have the same address in both games,
//           VERIFIED_OFFSETS; enemies from spawn groups don't), if that actor's brain is skipped. Effects the host started
//           are paired with the friend's by the host's effect handle, so their fade-out, loop end or kill follows.
//   Strikes: a script that lands an attack on the friend's Sora copy (trap_attack_new + trap_attack_strike +
//           trap_attack_free, all in one frame) only moves the copy, which our puppet puts back where the friend is:
//           Armored Xemnas II's push (attacks 269, 1703, 1704) and the dragon's blow (286) never threw the friend's
//           Sora, so the dragon kept striking the copy and the host was kept far out (VERIFIED_OFFSETS). The host
//           sends each such strike (attacker, attack id, combo group, flags); the friend makes the same attack from
//           its copy of the attacker and lands it on its own Sora, so its game throws it the same way (your pick:
//           every strike, 2026-10-14). The damage still comes only from the host (WorldSyncBlocksDamage).
//   Vacuums: between those strikes the script pulls the struck Sora away with a vacuum (trap_vacuum_create at
//           the far end of the road, (0, -8000, -55000) in Armored Xemnas II, its speeds raised every frame,
//           trap_vacuum_destroy), then throws it. The copy can't be pulled (our puppet puts it where the friend is)
//           and the friend's game had no vacuum, so Xemnas never threw the friend's Sora (bench 2026-10-14 22:40). The host sends each vacuum call; the friend makes, changes and
//           ends the same vacuum in its own game (the game's vacuum list exe+0x2AE7DC0, VERIFIED_OFFSETS), which
//           pulls its own Sora.
//   More calls (your pick 2026-10-15, from the list of what bosses call that the friend's game never ran; each
//           checked in Ghidra: none reads the running script): an actor's tilt (trap_obj_set_rot), texture
//           animations, shadow hide/show, scissoring; effects started at a place (trap_obj_effect_start_pos, Final
//           Xemnas) and paused; the room's background parts (trap_bg_hide / show) and lights (trap_light_*) when an
//           enemy's or field object's script changes them. Calls a script repeats every frame with the same values
//           (Roxas's Keyblades hide their shadow every frame) are sent once a second at most.
//   States: what a script sets every frame goes in its own "KH2Y" packet instead, the latest value only (the
//           event queue would drown): where the host's effects are, their scale, rotation and colour
//           (trap_effect_set_pos / scale / rot / dir / color: the friend's effects stayed where they started), and
//           an actor's free rotation (trap_obj_set_xyzrot, Data Roxas every frame). The friend applies each at the
//           host's time its enemies are shown at (AvatarLinkPlaybackSenderMs), so they stay together.
//   Prizes, sheets, missions (you, 2026-10-15: "Implement 1, 2 and 4"): HP orbs, munny and drive orbs a living enemy's or
//           field object's script scatters (trap_obj_scatter_prize / _mu / _tr: the Fire and Ice Lords, Luxord's cards,
//           the Beast's castle flowers) or makes appear at a place (trap_prize_appear / _tr / _num / _xaldin), so the
//           friend gets its own; a dead enemy's script prizes too (your pick 2026-11-25, TODO 1.285: its script picks
//           them from state only the host's has, the Bulky Vendor's by its HP, L2077), and the friend's copy's own
//           are dropped, alive or dead; the kill's drops (the kill grant's, no script call) stay each game's (Q1).
//           An enemy's damage sheet (trap_btlobj_set_sheet / dup_sheet) and its element rates
//           (trap_sheet_set_element_rate: Data Roxas takes no damage from element 6 between his moves, the Twin Lords
//           none from fire / ice), so the damage the friend's game works out for its hits (its claims, world_sync.cpp)
//           follows the same rules. A boss's mission setup (show the HUD, set the timer, a counter's start and end, the
//           information messages: Data Demyx's B_EX120_HB_LV99, Luxord's B_EX150_LV99); the values themselves are
//           mission_sync.cpp's.
// The script calls come through the call log's thunks (world_census.cpp), which go in when this is on.

#include <algorithm>
#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "aggro.hpp"
#include "avatar_link.hpp"
#include "common.hpp"
#include "game.hpp"
#include "grab_sync.hpp"
#include "liveness.hpp"
#include "motion_mirror.hpp"
#include "puppet.hpp"
#include "reliable.hpp"
#include "reaction_sync.hpp"
#include "stand_in.hpp"
#include "world_census.hpp"
#include "world_mirror.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uint32_t kMagic = 0x5632484B;  // "KH2V"
constexpr std::uint16_t kVersion = 8;  // v8: a packet of calls has its host time (TODO 1.524)
constexpr std::uint64_t kTagAddr = 0x52444140ull << 32;  // "@ADR"
constexpr std::uint64_t kTagInt = 0x544E4940ull << 32;   // "@INT"
constexpr std::uint64_t kTagFloat = 0x544C4640ull << 32;  // "@FLT"
using PFN_Encode = std::uint32_t(__fastcall*)(std::uintptr_t);
using PFN_Trap = void(__fastcall*)(std::uint64_t* args);

// The calls we mirror. Actor: the first argument is the actor, the rest are numbers. EffectStart: same, returns
// an effect handle. EffectEnd: the first argument is an effect handle. EffectCall: the same, the effect goes on.
// EffectStartPos: actor, effect id, a script vector (the place), two numbers. Room: numbers only (the room's
// background), Light: a light (a fixed slot, exe+0x2AE7B98 for light 0, the same in both games) and numbers; both
// sent only when an enemy's or field object's script calls them. State: set every frame, "KH2Y" packets.
// Prize: actor and a number, sent only while the actor lives. PrizeAt: a script vector (the place) and numbers, the
// friend calls the game function behind it. SheetRate: an actor's sheet (sent as its owner) and numbers. Mission:
// numbers only, a mission setup call an enemy's or field object's script makes.
// (Decompiled: none of them reads the running script, so they can run from our frame code.)
enum Kind : std::uint8_t {
    kNone, kActor, kEffectStart, kEffectEnd, kEffectCall, kEffectStartPos, kRoom, kLight, kState,
    kPrize, kPrizeAt, kSheetRate, kMission,
    kPicture  // trap_picture_change (handle, group): the host's picture handle, paired with ours (TODO 1.82 Part 2)
};
Kind KindOf(int table, int index) {
    if (table == 1) {
        switch (index) {
            case 1:              // trap_obj_set_rot (exe+0x3B6560: actor+0x680 from an angle, +0x9B8 bit 3 off)
            case 85: case 86:    // trap_obj_texanm_start / stop (exe+0x3CD8A0 / 0x3CD8B0 on the render object)
            case 19: case 20:    // trap_sysobj_fadeout / fadein (actor+0xA08)
            case 133: case 134:  // trap_obj_hide / show
            case 108: case 109:  // trap_obj_show_part / hide_part (exe+0x3CC9B0)
            case 194: case 195:  // trap_obj_set_stealth / reset_stealth (render object actor+0x7B0)
            case 70: case 71:    // trap_obj_set_flag / reset_flag (bits of actor+0x120)
            case 211: case 212:  // trap_obj_pattern_enable / disable (bits of actor+0xD10)
            // trap_obj_pattern_reset (exe+0x42BAB0, the same code as 1/212: clears bit n of +0xD10). Groundshaker's
            // script turns its pattern 1 off with it: the friend's stayed on and its core showed inside the body,
            // out of the friend's reach (TODO 1.336); Data Luxord, B_EX400, B_HE100/110 and Willy reset theirs too.
            case 324:
            // trap_obj_motion_hook / unhook (exe+0x42F460 / 0x42F490: the nested motion set n of the actor's own file
            // into actor+0x160, looked up first; F1028). Data Saïx's Berserk moves come from it: the friend's Saïx
            // never played them (TODO 1.63, F1029); Groundshaker, Larxene and some Nobodies hook theirs too.
            // shortcut: a copy bound after the host's hook misses it; send the hook state in the samples if one does.
            case 75: case 76:
            case 52: case 53: case 54:  // method_obj_enable / disable / reset_collision (actor+0x5A8)
            case 349:            // trap_obj_effect_kill_all
            // trap_obj_shadow_move_start / end (exe+0x42FBF0 / 0x42FC10): bit 6 of actor+0x8C8, the Shadow's
            // puddle form. Not sent before 2026-10-13: the friend's Shadows never came back up (you, bench run 4).
            case 104: case 105:
            // trap_obj_motion_speed (exe+0x42FCE0: actor+0x2A8 = the speed). Armored Xemnas II's dragon B_EX180 sets 0
            // in the intro and 1 five seconds later, after its brain is skipped: its animation (Xemnas's platform)
            // stood still in the friend's game (bench 2026-10-14 22:03).
            case 107:
            // trap_obj_show_picture (actor, picture number): a full-screen picture of the actor's own; Pete's curtain
            // at each scenery change is his picture 1 (bench pete_curtain 2026-11-15: the curtain's status bit alone
            // drew nothing in the friend's game, your look)
            case 285:
            // trap_obj_tex_fade_start (actor, from, to, frames; exe+0x4305D0 -> exe+0x3B7810: actor+0xAA4 = from, its
            // step per frame). Space Paranoids' core box shows itself by it (F808): the friend's had no tell (TODO 1.269)
            case 125:
            // trap_obj_voice (actor, voice, flag; the class's +0xA0) and trap_obj_play_se (actor, sound;
            // exe+0x3DADF0): every line and sound a script makes is the host's (your pick 2026-11-24, TODO 1.280).
            // The friend's enemies and companions run no script: Xigbar made 140 such calls in a bench and the
            // friend's copy none, Donald's lines were never heard there. One the friend's copy still makes itself
            // (a callback run with its brain off) is dropped there: WorldMirrorHolds
            case 262: case 318:
            // trap_obj_set_parts_color / reset_parts_color (actor, part mask, ...; a slot at actor+0xB04, F1041): Sark
            // shows a broken boot and its repair with them (F1040); the friend's stayed whole there (TODO 1.352). Its
            // copy's own are dropped once bound: WorldMirrorHolds
            // shortcut: a copy bound or re-made after the host's colour call misses it (no repeat, no family); send the
            // colour slots (actor+0xB04, 4 x 16 bytes, F1041) with the samples if a run shows one
            case 185: case 186:
                return kActor;
            // trap_picture_change (a 1/285 picture's handle, group; L2160): Data Xigbar's scope picture only closes by
            // it (F704, F1005)
            case 290:
                return kPicture;
            // trap_obj_scatter_prize (exe+0x3B6170(actor, id)), _mu (munny, exe+0x414220 at the actor), _tr
            // (exe+0x42A980 at the actor); _tt (240) does nothing
            case 92: case 226: case 278:
                return kPrize;
            // trap_prize_appear_tr (exe+0x42A980(place, n)), _num (exe+0x3DC3D0(place, id, n)), _xaldin
            // (exe+0x42AD40(place, n))
            case 279: case 342: case 363:
                return kPrizeAt;
            case 38:  // trap_obj_set_team, only a Mushroom's: ours stayed on the friendly team, which no swing hits (F671)
                return kActor;
            case 311:  // trap_sheet_set_element_rate (exe+0x3C2650(sheet, element, rate))
                return kSheetRate;
            case 87:  // trap_obj_effect_start_bind (exe+0x3B6670)
            // trap_obj_effect_start_bind_other (actor, id, other, a, b): the actor's effect on another actor. Sent
            // only onto a player, as which player (Vexen's ice block on the Sora he froze, TODO 1.230).
            case 149:
            case 21:  // trap_obj_effect_start (exe+0x3B6630)
                return kEffectStart;
            case 22:  // trap_obj_effect_start_pos (exe+0x3B66C0(actor, id, place, a, b))
                return kEffectStartPos;
            case 36: case 37:  // trap_bg_hide / bg_show (a part number)
            // trap_status_close / open_pete_curtain (no argument; one bit of the status word exe+0x2A11400, L1524):
            // Pete's script draws the curtain around each scenery change and the friend's Pete runs none (TODO 1.215)
            case 350: case 351:
            // trap_status_secure_mode_start / _end (no argument; bit 1 of that word, F1106): story Xemnas's elevator
            // F_EH110 sets it as its room loads and clears it at the ride's end; the friend's, its brain the host's,
            // never cleared it, and its spawn gate kept the host's buildings out: no Escablade (TODO 1.368). Only
            // F_EH110 calls them among object scripts (L2235); a mission's calls have no actor and stay unsent
            case 154: case 264:
            // trap_bg_set_belt_conveyor (exe+0x42E990: a map command with the script vector it is passed) and
            // trap_bg_set_uvscroll_speed (exe+0x42EA90: one with a number): Oogie's belt activator F_NM140 starts and
            // changes the room's conveyors with them; the friend's ran only its first (speed 0), so the belts never
            // carried the friend's Sora (your pair run 2026-11-19, TODO 1.252)
            case 158: case 159:
            // trap_bg_set_animation_speed (exe+0x1626B0(2, speed), L2031): the room's own animations. Hostile Program's
            // Freeze sets 0 with its stop-all below, and 1 at its end (F821)
            case 326:
            // trap_status_set_lockon_ratio (ratio; exe+0x4308D0): the player's lock-on range. The enemy behind the dark in
            // Barbossa's fight cuts it and Barbossa puts it back as it dies; the friend's enemies run no script (TODO 1.486)
            case 250:
                return kRoom;
            // trap_light_create / set_flag / set_color / fadeout / fadein (Final Xemnas, Larxene)
            case 181: case 182: case 183: case 184: case 251:
            // trap_light_set_fog_near / far / min / max (light, value): the dark of Barbossa's fight is its
            // B_CA000's fog as much as its light (the host's log, 2026-11-16: all four unsent)
            case 257: case 258: case 259: case 260:
                return kLight;
        }
    } else if (table == 0) {
        switch (index) {
            case 51: case 52:  // trap_effect_kill / trap_effect_fadeout
            case 44: case 85:  // trap_effect_loop_end / loop_end_kill: how looping effects end (the chandelier's)
                return kEffectEnd;
            case 66:  // trap_effect_pause (exe+0x2BED00: effect+0xC bit 21)
                return kEffectCall;
            // trap_effect_set_pos / set_scale / set_rot / set_dir / set_color: 4 floats into the effect's part
            case 38: case 39: case 40: case 41: case 67:
                return kState;
        }
    } else if (table == 2) {
        // trap_btlobj_set_sheet (exe+0x411350: frees the old sheet, a new one for the id at actor+0x5C0) and
        // trap_btlobj_dup_sheet (exe+0x4112B0)
        if (index == 9 || index == 95) return kActor;
    } else if (table == 4) {
        switch (index) {
            case 4:                       // information (a message)
            case 7: case 13: case 24:     // restart_timer, pause_timer, cancel_pause_timer
            case 14: case 15:             // activate2d / deactivate2d (the mission HUD)
            case 17: case 18: case 19:    // set_timer_param / set_count_param / set_gauge_param
            case 39: case 45:             // set_watch / disable_watch
            case 44: case 49:             // disable_count / disable_timer
            case 46: case 47: case 50: case 57: case 58:  // warning sound, timer / count / gauge warnings
                return kMission;
        }
    } else if (table == 6) {
        switch (index) {
            case 1:   // trap_prize_appear (exe+0x3DC170(place, id))
                return kPrizeAt;
            case 45:  // trap_obj_hide_shadow (actor+0x124 bit 9)
            case 64:  // trap_obj_show_shadow (exe+0x3CD820)
            case 65:  // trap_obj_set_scissoring (actor+0x8C8 bit 5)
                return kActor;
        }
        // trap_obj_rc_stop_all (user, reason, f, enemy; exe+0x53EA60) and trap_obj_stop_end_all (reason; a jump to
        // 7/1's end below): an RC's stop of every actor but its user and the enemy, the Samurai's Duel. The friend's
        // game froze nothing (F979); your rule: both games as the host's (TODO 1.47, L2147, F978, F981)
        if (index == 46 || index == 47) return kRoom;
    } else if (table == 7 && (index == 0 || index == 1)) {
        // trap_enemy_stop_all_start / _end (a stop reason: exe+0x3DBAA0 puts it in each enemy's own set at actor+0x64C,
        // exe+0x3B42D0 takes it out of every actor's; L2031). Hostile Program's Freeze: unsent, the friend's boss was
        // never stopped and the action it was in kept hitting the friend's Sora for the whole Freeze (TODO 1.273, F822)
        return kRoom;
    } else if (table == 8 && index == 2) {  // trap_obj_set_xyzrot (exe+0x3B65F0: actor+0x680, +0x9B8 bit 3 on)
        return kState;
    } else if (table == 5 && index == 32) {
        // trap_eh22_path_play (dragon, stage, flag): the ship fight's dragon moves the room's path, which carries Sora
        // (L2389). Unsent, the friend's Sora stayed at the rail's start (TODO 1.50, F1099; your pick 2026-12-04).
        return kActor;
    }
    return kNone;
}

// What a state call sets, and the game's getter for that field of an effect (effect -> its 4 floats, through the
// effect's part +0x30; Ghidra, 2026-10-15).
// The scope view's (TODO 1.82 Part 2, L2162, L2163): 1/312 zoom, 1/313 close-up distance, 1/314 target place, key 1;
// 1/315 a picture's place, key = the host's picture handle. Not kState's path: that one takes an effect handle.
enum StateKind : std::uint8_t {
    kFxPos = 1, kFxScale, kFxRot, kFxColor, kActorRot, kScopeZoom, kScopeCloseup, kScopeTarget, kPicPos,
    kFxDigit  // kFxPos's of a number's digit above a Sora: v = its step to the side, its height (TODO 1.496)
};
StateKind StateOf(int table, int index) {
    if (table == 8) return kActorRot;
    switch (index) {
        case 38: return kFxPos;
        case 39: return kFxScale;
        case 67: return kFxColor;
        default: return kFxRot;  // 40 set_rot, and 41 set_dir, which the game turns into a rotation first
    }
}
constexpr std::uintptr_t kFxGetter[] = {0, 0x2BE970, 0x2BEA80, 0x2BE1B0, 0x2BE1E0};
// The kinds whose event names an actor (the friend runs them on its copy of it).
bool IsActorKind(Kind kind) {
    return kind == kActor || kind == kEffectStart || kind == kEffectStartPos || kind == kRoom || kind == kLight ||
           kind == kPrize || kind == kPrizeAt || kind == kSheetRate || kind == kMission;
}
// Friend: a room or light call whose caller, the host's enemy, has no copy here any more (killed or removed with it).
// Such a call doesn't touch its caller, so it runs without one (Barbossa's B_CA000 gives the light back as it dies).
// A prize at a place carries its place: with no copy of that host enemy left here (freed after its death, about 1.5 s
// in the rc_vendor bench, while the host's calls come about 1 s late), it is made without it (TODO 1.285).
bool CallerGone(Kind kind, std::uint16_t netId, std::uint16_t instance) {
    return ((kind == kRoom || kind == kLight) && WorldSyncGoneHere(netId, instance)) ||
           (kind == kPrizeAt && netId && WorldSyncHostInstanceNow(instance));
}
// The game functions behind the prize-at-a-place calls (Ghidra, 2026-10-15): each takes the place (4 floats) and the
// call's numbers.
constexpr std::uintptr_t kPrizeAppear = 0x3DC170;        // 6/1   (place, prize id)
constexpr std::uintptr_t kPrizeAppearTr = 0x42A980;      // 1/279 (place, n)
constexpr std::uintptr_t kPrizeAppearNum = 0x3DC3D0;     // 1/342 (place, prize id, n)
constexpr std::uintptr_t kPrizeAppearXaldin = 0x42AD40;  // 1/363 (place, n)
// An actor's damage sheet (actor+0x5C0; HP = its first int): +0x268 the owner's handle, element rates from +0x1A8.
constexpr std::uintptr_t kSetElementRate = 0x3C2650;  // (sheet, element, rate in %)
// The prize manager (exe+0x3DC3D0 makes each orb with exe+0x413F00(manager, ...)): its pool at +0xBF8, whose +0x30
// counts the free places (an orb takes one). Read before and after a replayed prize call, to log how many it made.
constexpr std::uintptr_t kPrizeManager = 0x2A24E40, kPrizePool = 0xBF8, kPrizeFree = 0x30;
int PrizeFree() {
    __try {
        std::uintptr_t m = *reinterpret_cast<const std::uintptr_t*>(ExeBase() + kPrizeManager);
        std::uintptr_t pool = m ? *reinterpret_cast<const std::uintptr_t*>(m + kPrizePool) : 0;
        return pool ? *reinterpret_cast<const std::int32_t*>(pool + kPrizeFree) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
constexpr std::uintptr_t kActorSetXyzRot = 0x3B65F0;
constexpr std::uintptr_t kEffectStartAt = 0x3B66C0;
using PFN_FxField = float*(__fastcall*)(std::uintptr_t effect);

// A fade-out or a loop end leaves the effect running for a while, and a kill can follow on the same handle; a kill
// (0/51, 0/85) is the last call, so the pairing goes.
bool EndsEffect(int table, int index) { return table == 0 && (index == 51 || index == 85); }

#pragma pack(push, 1)
struct Event {
    std::uint32_t id;
    std::uint8_t table;
    std::uint16_t index;
    std::uint8_t argc;     // arguments after the first (at most 4)
    std::uint32_t target;  // the actor as an exe offset, or (EffectEnd) the host's effect handle (0: one whose
                           // start it never sent, for the friend's own one only)
    std::uint32_t objId;   // the actor's object (EffectEnd: its effect's owner's, or 0)
    std::uint64_t args[4]; // the other arguments, as the script passed them (tagged); [3] of an EffectEnd: OwnFx::nth
    std::uint32_t result;  // EffectStart: the host's effect handle; EffectEnd: its PAX entry | its age in frames << 16
    std::uint16_t netId;   // world sync's number for the actor on the host (0 = not tracked yet; EffectEnd: its owner)
    std::uint16_t instance;  // the host's room instance that number belongs to
};
struct Packet {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t senderMs;  // the host's link clock (AvatarLinkNowMs), as its poses carry
    std::uint8_t count;
};
#pragma pack(pop)
constexpr int kPerPacket = 21;  // 15 + 21 * 56 = 1191 bytes: one reliable message
static_assert(sizeof(Packet) + kPerPacket * sizeof(Event) <= reliable::kMaxPayload, "a packet is one reliable message");

bool g_on = false, g_host = false;
bool g_rcZonesFromHost = true;  // friend: TODO 1.248's drop (KH2COOP_RC_ZONES_FROM_HOST=0 turns it off)
bool g_hideOwnEffects = true;   // friend: TODO 1.322 rule D (KH2COOP_HIDE_OWN_EFFECTS=0 shows them as before)
// Both games (TODO 1.295, 1.341): the host's end of an effect also ends the friend's own one of it, EndOwnTwin
// (KH2COOP_TWIN_END=0 turns it off).
bool g_twinEnd = true;
bool g_inRun = false;  // friend: Run is running a host call here (an effect it makes is the host's, not our own)
std::uint32_t g_ownZonesDropped = 0;
std::uint32_t g_conveyorLogs = 0;  // the room conveyor calls' lines, both sides (TODO 1.252)
std::uint32_t g_rcStopLogs = 0;    // the RC stop-all lines, both sides (TODO 1.47)
// Friend: the host's RC stop-all we ran (its reason, 0 = none), the host's room instance it came from, and when the host
// was last there with it, for the safety end.
std::uint32_t g_rcStopReason = 0;
std::uint16_t g_rcStopInstance = 0;
std::uint64_t g_rcStopAt = 0;

// Host: the events of the last frames, each sent once on the reliable channel's world stream (the friend runs them in
// our order); the frame's new events share one message.
struct Queued {
    Event e;
    int sent;
    std::uintptr_t actor;  // not sent: the actor while world sync has no number for it yet (netId 0)
    std::uint32_t frame;   // our frame it was queued in
};
Queued g_queue[128];
int g_queueNext = 0;
std::uint32_t g_queueOverwritten = 0;
// Calls queued in the last 10 s, by table and index, and the object of the last one: the stats line names the busiest
// when more than 300 a second went (a script repeating a call every frame: the MCP fight's walls, TODO 1.351).
std::uint32_t g_queuedBy[9][512], g_queuedObj[9][512];
std::uint32_t g_sentAtStats = 0;
std::uint32_t g_mirrorFrame = 0;
std::uint32_t g_nextId = 1;
// Both games: how many started effects each remembers. 64 was too few: Storm Rider's bombing run has about 78 alive
// at once, the next start took the oldest place, alive or not, and the host never sent that effect's kill (TODO
// 1.278). shortcut: with all 256 places holding live effects the next start still takes one, a list then.
constexpr int kEffectSlots = 256;
// A place for a new effect: an empty one, else one whose effect ended by itself, else the next in turn.
template <typename Empty, typename Ended>
int EffectSlot(int& next, Empty empty, Ended ended) {
    for (int i = 0; i < kEffectSlots; ++i)
        if (empty(i)) return i;
    for (int i = 0; i < kEffectSlots; ++i)
        if (ended(i)) return i;
    return next++ % kEffectSlots;
}
std::uint32_t g_hostEffects[kEffectSlots];  // effect handles we sent a start for (their end is sent too)
// Their part (+0x30) at the start: an effect that ends by itself leaves its handle here, and the game gives the
// handle to a new effect (Goofy's set_dir calls went out as Final Xemnas's effect's, bench 2026-10-15 00:53).
std::uintptr_t g_hostEffectParts[kEffectSlots];
struct BoundBy {
    std::uintptr_t actor;  // 0: not started by 1/87
    std::uint64_t id;
};
std::uint64_t g_hostEffectAt[kEffectSlots];    // the frame of its start, and the kinds of state its script gave it right then,
std::uint8_t g_hostEffectFirst[kEffectSlots];  // sent behind the start as calls (OnStateCall)
BoundBy g_hostEffectBy[kEffectSlots];  // whose they are and the effect id, for a number's second digit (Digit)
int g_hostEffectNext = 0;
std::uint32_t g_sentEvents = 0;
// Vacuums (trap_vacuum_create, exe+0x433200): a 0x34-byte record in the list head exe+0x2AE7DC0 / tail
// exe+0x2AE7DC8, linked by the handle at +0x30: +0x00 place (4 floats), +0x10 types it ignores (bits), +0x18/+0x1C/
// +0x20 speeds, +0x24 turn speed, +0x28 near range (100), +0x2C distance rate (0.01). exe+0x3F9130 adds up their
// pull on an actor as it moves. Made with exe+0x152430(0x34), unlinked with exe+0x3F8FB0, freed with exe+0x152570.
constexpr std::uintptr_t kVacuumHead = 0x2AE7DC0, kVacuumTail = 0x2AE7DC8;
constexpr std::uintptr_t kFree = 0x152570, kVacuumUnlink = 0x3F8FB0;
bool IsVacuumCall(int table, int index) { return table == 2 && index >= 77 && index <= 84; }
bool IsVoiceCall(int table, int index) { return table == 1 && (index == 262 || index == 318); }
bool IsMotionHook(int table, int index) { return table == 1 && (index == 75 || index == 76); }
bool IsCameraEye(int table, int index) { return table == 1 && index == 305; }  // trap_camera_eye: a number's digits (Digit)
// The scope view's begin (1/281: the host forgets its scope states) and its per-frame setters (1/312 to 1/315).
bool IsScopeCall(int table, int index) { return table == 1 && (index == 281 || (index >= 312 && index <= 315)); }
std::uint32_t g_hostVacuums[16];  // host: the vacuums whose making we sent
int g_hostVacuumNext = 0;
std::uint32_t g_vacuumsSent = 0;
struct VacuumPair {
    std::uint32_t host;
    std::uintptr_t ours;
};
VacuumPair g_vacuums[16];  // friend
int g_vacuumNext = 0;
std::uint32_t g_vacuumsMade = 0, g_vacuumCalls = 0;

// States ("KH2Y"): one entry per effect field or actor rotation, the latest value; the host sends each for 3
// frames after it changes (a lost packet is made up by the next one).
constexpr std::uint32_t kStateMagic = 0x5932484B;  // "KH2Y"
constexpr std::uint16_t kStateVersion = 1;
#pragma pack(push, 1)
struct StateEntry {
    std::uint8_t kind;      // StateKind
    std::uint32_t key;      // the host's effect handle, or the actor as an exe offset
    std::uint16_t netId;    // actor rotation: world sync's number for the actor, and its room instance
    std::uint16_t instance;
    std::uint32_t objId;
    float v[4];
};
struct StatePacket {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t senderMs;  // the host's link clock (AvatarLinkNowMs)
    std::uint8_t count;
};
#pragma pack(pop)
constexpr int kStatePerPacket = 44;  // 15 + 44 * 29 = 1291 bytes
struct HostState {
    StateEntry e;
    std::uint8_t sendsLeft;
};
HostState g_hostStates[128];
int g_stateNext = 0, g_stateSendFrom = 0;
std::uint32_t g_statesSent = 0;
// Host: calls a script repeats with the same values (a shadow hidden every frame): sent again after 1 s at most,
// so an actor bound late still gets it.
struct Toggle {
    std::uintptr_t actor;
    std::uint8_t family;
    std::uint32_t argKey;
    std::uint16_t index;
    std::uint64_t value;
    std::uint64_t at;
};
// 256: the MCP fight alone keeps 24 walls' flags, Sark's and the MCP's collisions and hides; with 64 a full table drops
// the oldest and its next repeat goes again (TODO 1.351)
constexpr int kToggles = 256;
Toggle g_toggles[kToggles];
int g_toggleNext = 0;
std::uint32_t g_repeatsSkipped = 0;
// Friend: state entries waiting for the host's time our enemies are shown at.
struct Pending {
    std::uint32_t senderMs;
    std::uint64_t arrived;
    StateEntry e;
};
Pending g_pending[512];
int g_pendingHead = 0, g_pendingTail = 0;
std::uint32_t g_statesApplied = 0, g_statesNoEffect = 0, g_statesNoActor = 0;

// Host: the attacks scripts made (trap_attack_new), until freed, so a strike on the copy can name its attack.
struct HostAttack {
    std::uint64_t attack;  // the script's value for it (what trap_attack_strike / free get)
    std::uintptr_t owner;
    std::uint64_t id, group, flags;  // trap_attack_new's arguments as the script passed them
    std::int32_t pc;                 // the script's pc at that call (F140), as the trap log shows it
    live::Held held;                 // the owner, taken at the make
};
HostAttack g_attacks[32];
int g_attackNext = 0;
std::uint32_t g_attacksMade = 0, g_attacksStale = 0, g_attacksOwnerGone = 0;
std::uint32_t g_strikesSent = 0;

// Friend.
// An effect handle has no check: once the effect is freed it still decodes (the freed block is filled with
// 0xEFACCAFE), and fading it out then crashed in exe+0x4B01C0 (bench 2026-10-12 18:33:56). So a pair keeps the
// effect's +0x30 part, cleared by the game when the effect is killed, and the end runs only while it is unchanged.
struct EffectPair {
    std::uint32_t host, ours;
    std::uintptr_t part;
    std::uint64_t started;  // research: GetTickCount64 at the start, for the alive checks below
    std::uint8_t checks;
    char what[40];
    live::Held held;  // ours, taken after its start: an effect made at its address since is counted (8.15)
    BoundBy by;       // friend: as g_hostEffectBy
    bool placed;      // its first place has come (the log line in ApplyState)
};
EffectPair g_effects[kEffectSlots];
int g_effectNext = 0;
std::uint32_t g_applied = 0, g_notOurs = 0, g_noEffect = 0, g_effectGone = 0, g_effectFinished = 0, g_failed = 0;
std::uint32_t g_effectRemade = 0, g_fxHeld = 0, g_fxNotHeld = 0;  // the pairs' takes (live::TakeEffect) and remakes counted
int g_testFxMiss = 0;  // KH2COOP_TEST_FX_MISS=N: a fake event at every Nth held effect of ours (the count's bench)
// The effect system's mode (game::kEffectMode; Ghidra, 2026-10-16): 1 in the field. exe+0x2C4440(mode) switches it (to
// 3 from exe+0x29B590, 0x29B600, 0x1512B0) and exe+0x2C4420 puts the old one back. A bound effect started in mode 3 takes its
// owner for another kind of object (exe+0x2C5F70 -> exe+0x2FF110 reads owner+0x30 as a model), but the game has linked
// the effect's record into the actor's list before that: the two-PC run 2026-10-15 23:30:41 started the host's
// trap_obj_effect_start_bind on our F_MU060 that way (the call failed, its record stayed half made), so the game
// couldn't remove F_MU060 and crashed on that record when the room was left 30 s later. Our effect starts wait for
// mode 1 (up to 1 s, as for a bind) and are dropped if it doesn't come.
std::uint32_t g_effectModeHeld = 0, g_effectModeDropped = 0;
std::uint32_t g_byNumber = 0;  // run on our bound enemy at another address than the host's
std::uint32_t g_appliedLogs = 0;
std::uint32_t g_strikes = 0, g_strikesFailed = 0;
struct GroupPair {
    std::uint64_t host, ours;
};
GroupPair g_groups[8];  // the host's combo groups and ours (a group's attacks hit a target once)
int g_groupNext = 0;
std::uint64_t g_statsTick = 0;

bool IsEffectStart(const Event& e) {
    Kind kind = KindOf(e.table, e.index);
    return kind == kEffectStart || kind == kEffectStartPos;
}
bool EffectModeOff() { return ReadAt<std::uint32_t>(ExeBase() + game::kEffectMode) != 1; }
bool WaitsForMode(const Event& e) { return IsEffectStart(e) && EffectModeOff(); }

std::uint32_t ObjId(std::uintptr_t a) {
    __try {
        std::uintptr_t row = ReadAt<std::uintptr_t>(a + game::kObjRow);
        return row > ExeBase() && row < ExeBase() + 0x3000000 ? ReadAt<std::uint32_t>(row) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Effect instance (exe+0x2BE630/0x2BE8A0): +0xC flags (0x10000 = killed), +0x30 its part, freed and zeroed on a kill.
constexpr std::uintptr_t kEffectFlags = 0xC, kEffectPart = 0x30;
constexpr std::uint32_t kEffectKilled = 0x10000;
constexpr std::uint32_t kEffectMotionOver = 0x2000000;  // on its actor's motion list as the next motion started (exe+0x3C7300)
constexpr std::uint32_t kFreedFill = 0xEFACCAFE;  // what a freed effect's memory reads

std::uintptr_t EffectPart(std::uint32_t h) {
    __try {
        std::uintptr_t fx = DecodeHandle(h);
        if (!fx || (ReadAt<std::uint32_t>(fx + kEffectFlags) & kEffectKilled)) return 0;
        return ReadAt<std::uintptr_t>(fx + kEffectPart);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The effect behind a script's handle still has its part (what the effect setters write into).
bool LivePart(std::uint32_t h) {
    __try {
        std::uintptr_t fx = DecodeHandle(h);
        return fx && ReadAt<std::uint32_t>(fx + kEffectFlags) != kFreedFill && ReadAt<std::uintptr_t>(fx + kEffectPart);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Ours ran out of particles before the host's kill came: the effect update (exe+0x2BD3BD) marks it killed (0x10000)
// and drops its part, but only a kill or loop end sets bit 0, and the effect sweep (exe+0x2BD730) destroys a killed
// effect only once bit 0 is set. Till then its record stays on the actor, and the game never removes an actor with
// records (exe+0x3DAC30). Twin Lords bench 2026-10-15 21:41: every fire and ice object the friend's game kept after
// the host's was gone held one such record, its effect flags 0x10000 with no part.
bool EndedNotFinished(std::uint32_t h) {
    __try {
        std::uintptr_t fx = DecodeHandle(h);
        if (!fx) return false;
        std::uint32_t flags = ReadAt<std::uint32_t>(fx + kEffectFlags);
        return flags != kFreedFill && (flags & kEffectKilled) && !(flags & 1) && !ReadAt<std::uintptr_t>(fx + kEffectPart);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const char* Model(std::uintptr_t a) {
    __try {
        std::uintptr_t row = ReadAt<std::uintptr_t>(a + game::kObjRow);
        return row > ExeBase() && row < ExeBase() + 0x3000000 ? reinterpret_cast<const char*>(row + 8) : "?";
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return "?";
    }
}

// The actor a script passed (its own handle, or an object whose +4 is the actor's handle), if in the list.
std::uintptr_t ActorArg(std::uint64_t arg) {
    if ((arg & 0xFFFFFFFF00000000ull) != kTagAddr) return 0;
    std::uintptr_t x = DecodeHandle(static_cast<std::uint32_t>(arg));
    if (live::Listed(x)) return x;
    __try {
        std::uintptr_t y = x ? DecodeHandle(ReadAt<std::uint32_t>(x + 4)) : 0;
        return live::Listed(y) ? y : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// A sheet handle's owner (the actor whose sheet it is), if in the list.
std::uintptr_t SheetOwner(std::uint64_t arg) {
    std::uintptr_t sheet = DecodeHandle(static_cast<std::uint32_t>(arg));
    if (!sheet) return 0;
    __try {
        std::uintptr_t owner = DecodeHandle(ReadAt<std::uint32_t>(sheet + game::kSheetOwner));
        return live::Listed(owner) && ReadAt<std::uintptr_t>(owner + game::kActorStats) == sheet ? owner : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void Queue(const Event& e, std::uintptr_t actor = 0) {
    Queued& q = g_queue[g_queueNext++ % 128];
    if (q.e.id && !q.sent) ++g_queueOverwritten;  // more than 128 waiting (21 go a frame): the oldest is lost
    if (e.table < 9 && e.index < 512) ++g_queuedBy[e.table][e.index], g_queuedObj[e.table][e.index] = e.objId;
    q.e = e;
    q.sent = 0;
    q.actor = e.netId ? 0 : actor;
    q.frame = g_mirrorFrame;
}

// Told once and holding until the room's next load: a room piece hidden / shown, Final Xemnas's Escablade buildings (F1103),
// a vacuum's end, the end of an RC's stop of everyone. Lost, the friend's Sora fell, was pulled or stood frozen (TODO 1.456).
// How long such a call is kept (0: the link's 10 s). The pieces leave the waiting line's last places free: Oogie's belts
// blink theirs about once a second.
std::uint32_t KeepMs(const Event& e) {
    if (e.table == 1 && (e.index == 36 || e.index == 37)) return kMustArrive - 1;
    return (e.table == 1 && e.index == 264) || (e.table == 2 && e.index == 78) || (e.table == 6 && e.index == 47) ? kMustArrive : 0;
}

bool IsBoundStart(const Event& e) { return e.table == 1 && (e.index == 87 || e.index == 21); }  // three arguments after the actor

// Host: a motion that started after this effect, in the same frame, has already ended it (Luxord's 9, then motion 202).
bool MotionEndedIt(std::uint32_t h) {
    const std::uintptr_t fx = DecodeHandle(h);
    std::uint32_t flags = 0;
    return !fx || !ReadAny(fx + kEffectFlags, &flags) || (flags & kEffectMotionOver);
}

void SendQueued() {
    char buf[sizeof(Packet) + kPerPacket * sizeof(Event)];
    Packet p{kMagic, kVersion, AvatarLinkBuild(), AvatarLinkNowMs(), 0};
    int n = 0;
    std::uint32_t keep = 0;
    bool more = false;
    for (int i = 0; i < 128 && n < kPerPacket; ++i) {  // oldest first
        Queued& q = g_queue[(g_queueNext + i) % 128];
        if (!q.e.id || q.sent) continue;
        if (q.actor) {
            // A new enemy's first calls can come before world sync has a number for it, which the friend needs to
            // find its copy: wait up to 6 frames for one. The calls after it wait too (the friend runs them in order).
            q.e.netId = WorldSyncNetIdOf(q.actor, &q.e.instance);
            if (q.e.netId) q.actor = 0;
            else if (g_mirrorFrame - q.frame < 6) break;
        }
        more = n && KeepMs(q.e) != keep;
        if (more) break;  // those go in messages of their own, in the same order
        if (IsBoundStart(q.e) && q.e.result) q.e.args[3] = MotionEndedIt(q.e.result);
        keep = KeepMs(q.e);
        std::memcpy(buf + sizeof(Packet) + n * sizeof(Event), &q.e, sizeof(Event));
        q.sent = 1;
        ++n;
    }
    if (!n) return;
    p.count = static_cast<std::uint8_t>(n);
    std::memcpy(buf, &p, sizeof(p));
    // Default give-up (the link's 10 s): an effect's end must still come late; a call for another room instance is
    // refused by the friend's number check.
    AvatarLinkSendReliable(buf, static_cast<int>(sizeof(Packet) + n * sizeof(Event)), keep, kStreamWorld);
    if (more) SendQueued();
}

// Friend: our actor at the host caller's address, for a call with no bound copy of its own (one made in the same
// order sits at the same address), or 0 when ours there copies or copied (killed, removed) another host enemy: made
// in another order, it isn't the caller (a dead Living Bone's death effect faded the live one, F793, TODO 1.267).
// shortcut: a call with no host number (an enemy's first update, or past the host's 64) still goes by the address
// alone, right only when both games made them in the same order; upgrade: hold such calls until the bind.
std::uintptr_t AtHostAddress(std::uint16_t netId, std::uint32_t target) {
    std::uintptr_t actor = ExeBase() + target;
    std::uint16_t other = WorldSyncBoundEver(actor);
    return netId && other && other != netId ? 0 : actor;
}

// Friend: the host's script struck the copy (args: attack id, combo group, flags, the strike's third argument):
// the same attack from our copy of the attacker, on our own Sora.
void ApplyStrike(const Event& e) {
    std::uintptr_t exe = ExeBase();
    std::uintptr_t bound = WorldSyncBoundActor(e.netId, e.instance);
    std::uintptr_t actor = bound ? bound : AtHostAddress(e.netId, e.target);
    bool listed = bound || live::Listed(actor);
    if (!listed || ObjId(actor) != e.objId || !WorldSyncSkipsBrain(actor)) {
        if (g_notOurs++ < 20)
            Log("world mirror: the host's strike on our copy by host#%u (obj 0x%X) not run: no enemy of ours bound to it",
                e.netId, e.objId);
        return;
    }
    std::uintptr_t sora = ReadAt<std::uintptr_t>(exe + game::kListHead);
    auto make = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(2, 10));    // trap_attack_new
    auto strike = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(2, 17));  // trap_attack_strike
    auto release = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(2, 13));  // trap_attack_free
    auto newGroup = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(2, 67));  // trap_attack_new_combo_group
    if (!sora || !make || !strike || !release) {
        ++g_strikesFailed;
        return;
    }
    auto encode = reinterpret_cast<PFN_Encode>(exe + game::kEncodeHandle);
    std::uint64_t group = e.args[1];
    __try {
        if (static_cast<std::int32_t>(group) != -1 && newGroup) {
            int i = 0;
            while (i < 8 && g_groups[i].host != group) ++i;
            if (i < 8) {
                group = g_groups[i].ours;
            } else {
                std::uint64_t a[16] = {};
                newGroup(a);
                g_groups[g_groupNext++ % 8] = {e.args[1], a[0]};
                group = a[0];
            }
        }
        std::uint64_t a[16] = {kTagAddr | encode(actor), e.args[0], group, e.args[2]};
        make(a);
        std::uint64_t attack = a[0];
        if (!attack) {
            ++g_strikesFailed;
            return;
        }
        std::uint64_t s[16] = {attack, kTagAddr | encode(sora), e.args[3], e.args[3] & 0xFFFFFFFF00000000ull};
        strike(s);
        std::uint64_t f[16] = {attack};
        release(f);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_strikesFailed++ < 5) Log("world mirror: the host's strike by %s failed here (exception)", Model(actor));
        return;
    }
    if (g_strikes++ < 60)
        Log("world mirror: the host's %s struck our copy with attack %d: the same strike on our Sora", Model(actor),
            static_cast<std::int32_t>(e.args[0]));
}

bool VacuumListed(std::uintptr_t v) {
    __try {
        std::uintptr_t p = ReadAt<std::uintptr_t>(ExeBase() + kVacuumHead);
        for (int n = 0; p && n < 64; ++n, p = DecodeHandle(ReadAt<std::uint32_t>(p + 0x30)))
            if (p == v) return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

// Friend: one of the host's vacuum calls (target = the host's vacuum handle; args as OnVacuumCall sends them).
void ApplyVacuum(const Event& e) {
    std::uintptr_t exe = ExeBase();
    auto f = [&](int i) {
        float v;
        std::uint32_t bits = static_cast<std::uint32_t>(e.args[i]);
        std::memcpy(&v, &bits, sizeof(v));
        return v;
    };
    __try {
        if (e.index == 77) {  // make it as trap_vacuum_create's exe+0x3F8F20 does, at the list's end
            std::uintptr_t v = reinterpret_cast<std::uintptr_t(__fastcall*)(std::uint64_t)>(exe + game::kAlloc)(0x34);
            if (!v) return;
            auto* w = reinterpret_cast<float*>(v);
            w[0] = f(0), w[1] = f(1), w[2] = f(2), w[3] = 1.0f;
            *reinterpret_cast<std::uint64_t*>(v + 0x10) = 0;
            w[6] = w[7] = w[8] = f(3);
            w[9] = 0.0f;
            w[10] = 100.0f;
            w[11] = 0.01f;
            auto encode = reinterpret_cast<PFN_Encode>(exe + game::kEncodeHandle);
            *reinterpret_cast<std::uint32_t*>(v + 0x30) = encode(0);
            auto* head = reinterpret_cast<std::uintptr_t*>(exe + kVacuumHead);
            auto* tail = reinterpret_cast<std::uintptr_t*>(exe + kVacuumTail);
            if (!*tail) *head = v;
            else *reinterpret_cast<std::uint32_t*>(*tail + 0x30) = encode(v);
            *tail = v;
            // A room reloaded under a vacuum never sends its destroy, and the next one can get the same handle.
            for (VacuumPair& old : g_vacuums)
                if (old.host == e.target) old = {};
            g_vacuums[g_vacuumNext++ % 16] = {e.target, v};
            if (g_vacuumsMade++ < 30)
                Log("world mirror: made the host's vacuum here at (%.0f, %.0f, %.0f), speed %.0f", f(0), f(1), f(2), f(3));
            return;
        }
        int i = 0;
        while (i < 16 && g_vacuums[i].host != e.target) ++i;
        if (i == 16 || !e.target) return;
        std::uintptr_t v = g_vacuums[i].ours;
        if (e.index == 78) g_vacuums[i] = {};
        if (!VacuumListed(v)) return;  // the game already cleared its vacuums (room change)
        ++g_vacuumCalls;
        auto* w = reinterpret_cast<float*>(v);
        switch (e.index) {
            case 78:  // trap_vacuum_destroy
                reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(exe + kVacuumUnlink)(v);
                reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(exe + kFree)(v);
                break;
            case 79: *reinterpret_cast<std::uint32_t*>(v + 0x10) |= 1u << (e.args[0] & 31); break;  // ignore type
            case 80: w[0] = f(0), w[1] = f(1), w[2] = f(2); break;                                   // place
            case 81: w[6] = f(0), w[7] = f(1), w[8] = f(2); break;                                   // speeds
            case 82: w[9] = f(0); break;
            case 83: w[10] = f(0); break;
            case 84: w[11] = f(0); break;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_failed++ < 5) Log("world mirror: the host's vacuum call 2/%u failed here (exception)", e.index);
    }
}

// Friend (TODO 1.82 Part 2): the host's script pictures (1/285, F704) paired with ours by the host's handle, so its
// change (1/290) and place (1/315) run on ours. A picture is a layout from a pool effects share (L2163), and 1/290
// writes through its handle unchecked, so ours is proven before each use (PictureAlive): the last 8 pairs, no walk
// of them each frame unless one has a change waiting for its HUD layer.
constexpr std::uintptr_t kLayoutTask = 0x18, kTaskLayer = 0x18, kTaskLayout = 0x20;  // L2164
constexpr std::uintptr_t kLayerFirst = 0x8, kElementNext = 0x8;                       // L2164, as party_hud.cpp walks
struct PicturePair {
    std::uint32_t host, ours;
    bool hasGroup, hasPos;  // a change or place that waits for its HUD layer to be the current one
    std::uint64_t group, pos[2];
};
PicturePair g_pictures[8];
int g_pictureNext = 0;
std::uint32_t g_picPaired = 0, g_picChanges = 0, g_picNotRun = 0, g_picNoPair = 0, g_picWaiting = 0, g_picPos = 0,
              g_picPosNoPair = 0, g_picDropped = 0;
std::uint32_t g_scopeStates[3] = {}, g_scopeNoView = 0, g_ownScopeDropped = 0, g_scopeKeptRun = 0;
// Friend: the latest scope state of each kind that came while no scope view ran here, and when. Our states run before
// grab sync's begin in a frame, and close-up and target are sent once a phase (review, 2026-11-29).
StateEntry g_scopeKept[3];
std::uint64_t g_scopeKeptAt[3] = {};
std::uint32_t g_picturesSent = 0, g_pictureChangesSent = 0;

// `a` is in the element list of HUD layer `layer` (its first element +0x8, each element's next handle +0x8).
bool HudElementListed(std::uintptr_t layer, std::uintptr_t a) {
    std::uintptr_t e = 0;
    if (!ReadAny(layer + kLayerFirst, &e)) return false;
    for (int n = 0; e && n < 4096; ++n) {
        if (e == a) return true;
        std::uint32_t next = 0;
        if (!ReadAny(e + kElementNext, &next)) return false;
        e = DecodeHandle(next);
    }
    return false;
}

enum PicNow { kPicGone, kPicNotNow, kPicLive };
// Our picture behind `ours` is still that picture: a layout whose task points back at it, in the current HUD layer's
// list (else 'not now': its layer isn't the current one). Reads only through ReadAny.
PicNow PictureAlive(std::uint32_t ours, const char** why) {
    const std::uintptr_t a = DecodeHandle(ours);
    std::uintptr_t task = 0, back = 0, layer = 0, vtable = 0, current = 0;
    *why = "";
    if (!a) {
        *why = "its handle decodes to nothing";
        return kPicGone;
    }
    if (!ReadAny(a + kLayoutTask, &task) || !task || !ReadAny(task + kTaskLayout, &back) || back != a ||
        !ReadAny(task + kTaskLayer, &layer) || !layer) {
        *why = "its task doesn't point back at it";
        return kPicGone;
    }
    if (!ReadAny(a, &vtable) || vtable != ExeBase() + game::kLayoutVtable) {
        *why = "not a layout any more";
        return kPicGone;
    }
    if (!ReadAny(ExeBase() + game::kHudSystem, &current) || layer != current) return kPicNotNow;
    if (!HudElementListed(layer, a)) {
        *why = "not in its HUD layer's list";
        return kPicGone;
    }
    return kPicLive;
}

// The game's 1/290 or 1/315 on our proven picture (its tagged handle, as our effect ends pass ours).
bool CallPicture(int index, std::uint32_t ours, std::uint64_t a, std::uint64_t b) {
    const auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, index));
    if (!fn) return false;
    std::uint64_t args[16] = {kTagAddr | ours, a, b};
    __try {  // the game's picture call: PictureAlive proved the handle just before
        fn(args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_failed++ < 5) Log("world mirror: the host's picture call 1/%d on our %08X failed (exception)", index, ours);
        return false;
    }
    return true;
}

void DropPicture(PicturePair& p, const char* why) {
    ++g_picDropped;
    if (g_picDropped <= 40)
        Log("world mirror: picture pair dropped (host %08X -> ours %08X): %s", p.host, p.ours, why);
    p = {};
}

// Our pair's waiting change and place, if our picture is in the current HUD layer now.
void ApplyPendingPicture(PicturePair& p) {
    const char* why = "";
    const PicNow now = PictureAlive(p.ours, &why);
    if (now == kPicGone) {
        if (p.hasGroup && g_picNotRun++ < 20) Log("world mirror: the host's picture change not run: ours %s", why);
        DropPicture(p, why);
        return;
    }
    if (now == kPicNotNow) return;
    if (p.hasGroup) {
        p.hasGroup = false;
        const bool ran = CallPicture(290, p.ours, p.group, 0);
        if (ran) ++g_picChanges;
        else ++g_picNotRun;
        if (g_picChanges + g_picNotRun <= 40)
            Log("world mirror: the host's picture change (group %u) %s on our %08X", static_cast<std::uint32_t>(p.group),
                ran ? "run" : "not run (its call failed)", p.ours);
    }
    if (p.hasPos) {
        p.hasPos = false;
        if (CallPicture(315, p.ours, p.pos[0], p.pos[1])) ++g_picPos;
    }
}

PicturePair* FindPicture(std::uint32_t host) {
    for (PicturePair& p : g_pictures)
        if (host && p.host == host) return &p;
    return nullptr;
}

// Friend: a forwarded 1/285 ran here and returned `ours` for the host's `host`.
void PairPicture(std::uint32_t host, std::uint32_t ours) {
    if (!ours) return;
    for (PicturePair& p : g_pictures)  // a handle reused on either side: its old pair is gone
        if (p.host == host || p.ours == ours) p = {};
    PicturePair* slot = nullptr;
    for (PicturePair& p : g_pictures)
        if (!slot && !p.host) slot = &p;
    if (!slot) slot = &g_pictures[g_pictureNext++ % 8];
    *slot = {host, ours, false, false, 0, {}};
    const char* why = "";
    const PicNow now = PictureAlive(ours, &why);
    if (g_picPaired++ < 40)
        Log("world mirror: picture paired (host %08X -> ours %08X, %s%s)", host, ours,
            now == kPicLive ? "listed" : now == kPicNotNow ? "in another HUD layer" : "not listed: ", why);
}

// Friend: the host's 1/290 (target = its picture handle, args[0] = the group).
void ApplyPicture(const Event& e) {
    PicturePair* p = FindPicture(e.target);
    if (!p) {
        if (g_picNoPair++ < 20) Log("world mirror: the host's picture change on %08X not run: no picture of ours paired", e.target);
        return;
    }
    p->group = e.args[0];
    p->hasGroup = true;
    ApplyPendingPicture(*p);
    if (p->hasGroup && g_picWaiting++ < 20)
        Log("world mirror: the host's picture change on our %08X waits: its HUD layer isn't the current one", p->ours);
}

// Friend: the host's 1/315 (key = its picture handle, v = its two raw arguments).
void ApplyPicPos(const StateEntry& s) {
    PicturePair* p = FindPicture(s.key);
    if (!p) {
        ++g_picPosNoPair;
        return;
    }
    std::memcpy(p->pos, s.v, sizeof(p->pos));
    p->hasPos = true;
    ApplyPendingPicture(*p);
}

// Friend, each frame: only pairs with a change or place waiting for their layer.
void PicturesFrame() {
    for (PicturePair& p : g_pictures)
        if (p.host && (p.hasGroup || p.hasPos)) ApplyPendingPicture(p);
}

// Both games (TODO 1.295, 1.341): the effects made on an enemy's own holder, for the twin end. Host: on every enemy
// world sync has a number for, so an end its script makes can name the effect's owner, PAX entry and age. Friend: only
// our own on a bound enemy whose brain is the host's (not those Run makes for the host's calls): its callbacks and
// threads (F994, F995) and its motions' effect triggers (F1070) make them, and only its skipped brain would end them.
struct OwnFx {
    std::uintptr_t fx, actor;
    std::int32_t entry;
    std::uint32_t frame;  // g_mirrorFrame at its make
    bool script;          // made inside a script call (else by the game itself: a motion's effect trigger); logs only
    bool trigger;         // made by a motion trigger's callback (game::kEffectCallback), so no script holds it
    std::uint8_t nth;     // 0 for the first its owner made of that entry in that frame, 1 for the next (Hercules's two
                          // Aura Spheres, TODO 1.298): both games make them in the same order
    bool early;           // friend: made by a script before its enemy was bound (HideEarlyTwin, TODO 1.361)
};
OwnFx g_ownFx[kEffectSlots];
int g_ownFxNext = 0;
// frames: our own one's age and the host's one's, at most this far apart. Benched twins were 0-7 apart; Xaldin
// remakes his entry 29 every ~100 frames, at the old one's address, so a wider window took the new one (2026-12-03).
constexpr std::uint32_t kTwinWindow = 30;
std::uint32_t g_ownEndsSent = 0, g_ownFxLost = 0;
std::uint32_t g_twinRan = 0, g_twinRanScript = 0, g_twinGone = 0, g_twinNoRecord = 0, g_twinFar = 0, g_twinRefused = 0,
              g_twinFailed = 0, g_twinLeft = 0;
std::uint32_t g_twinRanLogs = 0, g_twinMissLogs = 0;
// Friend: what the host's start being run just now made (0 = nothing yet), for HideEarlyTwin and NoteHostStart.
std::uintptr_t g_runActor = 0;
std::int32_t g_runEntry = 0;
std::uint32_t g_earlyHidden = 0;

// Killed, its part gone (a kill, a fade's or a loop end's end) or freed: its place may go. Not by bit 0: some are born
// with it (Roxas's pillars, L2240), and a full table then gave their places away at once, so the host had no record
// to send their end by (TODO 1.341).
bool OwnFxGone(int i) {
    std::uint32_t flags = 0;
    std::uintptr_t part = 0;
    return !ReadAny(g_ownFx[i].fx + kEffectFlags, &flags) || flags == kFreedFill || (flags & kEffectKilled) ||
           !ReadAny(g_ownFx[i].fx + kEffectPart, &part) || !part;
}

int OwnFxInUse() {
    int n = 0;
    for (int i = 0; i < kEffectSlots; ++i) n += g_ownFx[i].fx && !OwnFxGone(i);
    return n;
}

// Host: our record of the effect behind a script's handle, if it was made on an enemy world sync still numbers.
// shortcut: no holder check here (it runs after the call; a kill may unlink the record): two other effect makers
// (exe+0x2BD660, exe+0x2BD5D0; Ghidra, L2213) skip the maker hook, so one of theirs at a freed effect's address keeps
// the old record and its end would name the old owner and entry (the friend then finds none). Upgrade if a bench
// shows a wrong owner.
OwnFx* HostOwnFx(std::uint32_t h) {
    const std::uintptr_t fx = DecodeHandle(h);
    for (OwnFx& r : g_ownFx)
        if (fx && r.fx == fx) return WorldSyncNetIdOf(r.actor, nullptr) ? &r : nullptr;
    return nullptr;
}


// Friend (TODO 1.295, 1.341): the host's script ended an effect of a host-run enemy. Ours of that enemy with the same
// PAX entry and about the same age ends with it: Xaldin's barrier, which his callback's thread starts in both games
// and only his damage handler ends (F1068, F1069); Roxas's motion 206 effect, which only his act ends (F1070).
// Only by a fade (0/52 with no kill flag) or a loop end (0/44): those end it and free its part, never the effect
// (no bit 0, F268), so a handle our own scripts still hold stays good, unless it was born with bit 0 (L2240): a fade's
// end frees that one, and our own script's end on it then crashed (F1120, TODO 1.372). So one born with bit 0 is ended
// only when a motion trigger's callback made it (Roxas's floor: no script holds it); one a script made is left to it.
// shortcut: the maker is told by the effect start's caller only; a script that later gets a trigger-made effect's
// handle would still crash. Upgrade if a bench or a crash shows one (Xaldin's thread polls its barrier; the motion
// trigger hands its effects to the enemy's effect callback, exe+0x40DD70), and such a script then ends it as the host's
// did. A kill would free it under them (the review, 2026-12-03). One end per twin: the rest is its own.
// The proof it is still that effect: none made at its address since through the maker hook (WorldMirrorEffectMade
// drops it), still on its owner's holder (live::HolderHolds), not freed, its owner still ours bound to that host enemy with
// its brain off.
void EndOwnTwin(const Event& e) {
    const std::uintptr_t actor = WorldSyncBoundActor(e.netId, e.instance);
    const std::int32_t entry = static_cast<std::int32_t>(e.result & 0xFFFF);
    const std::uint32_t age = e.result >> 16;
    int best = -1;
    std::uint32_t gap = 0, nearest = 0xFFFFFFFFu;
    if (actor && ObjId(actor) == e.objId && WorldSyncSkipsBrain(actor))
        for (int i = 0; i < kEffectSlots; ++i) {
            const OwnFx& r = g_ownFx[i];
            if (!r.fx || r.actor != actor || (r.entry & 0xFFFF) != entry || r.nth != e.args[3]) continue;
            const std::uint32_t ours = g_mirrorFrame - r.frame, d = ours > age ? ours - age : age - ours;
            if (d < nearest) nearest = d;
            if (d <= kTwinWindow && (best < 0 || d < gap || (d == gap && r.frame < g_ownFx[best].frame)))
                best = i, gap = d;
        }
    if (best < 0) {
        if (nearest == 0xFFFFFFFFu) {
            ++g_twinNoRecord;  // none of ours with that entry: most ends (an effect our copy didn't make itself)
            return;
        }
        ++g_twinFar;
        if (g_twinMissLogs++ < 20)
            Log("world mirror: twin end: the host's 0/%u on host#%u %s entry %d (age %u): none of ours that age (the "
                "nearest %u frames apart)", e.index, e.netId, Model(actor), entry, age, nearest);
        return;
    }
    const OwnFx was = g_ownFx[best];
    g_ownFx[best] = {};
    const std::uint32_t h = HandleOf(was.fx);
    if (h && !LivePart(h)) {
        ++g_twinGone;  // ended already (by itself, or by our own script)
        return;
    }
    // Still on its owner's holder: the game pushes an effect's record after its maker returns (Ghidra exe+0x2C6B30,
    // L2213), so this is checked when needed, not at the make; effects other makers make are on no holder.
    if (!h || !live::HolderHolds(actor + game::kHolderAt, was.fx)) {
        if (g_twinRefused++ < 20)
            Log("world mirror: twin end: the host's 0/%u on host#%u %s entry %d: ours not ended (%s)", e.index, e.netId,
                Model(actor), entry, !h ? "no handle for it" : "not on its owner's holder any more");
        return;
    }
    std::uint32_t flags = 0;
    const char* maker = was.trigger ? "a motion trigger" : was.script ? "its script" : "a script call we didn't see";
    if (!ReadAny(was.fx + kEffectFlags, &flags) || ((flags & 1) && !was.trigger)) {
        if (g_twinLeft++ < 20)
            Log("world mirror: twin end: the host's 0/%u on host#%u %s entry %d: ours at %llX left alone (flags %X, "
                "made by %s: its end would free it under our own script, TODO 1.372)", e.index, e.netId, Model(actor),
                entry, static_cast<unsigned long long>(was.fx), flags, maker);
        return;
    }
    std::uint64_t args[16] = {kTagAddr | h};
    int run = 44;  // the host's loop end, or its loop end and kill
    if (e.index == 51 || e.index == 52) {
        run = 52;
        args[1] = e.index == 52 ? e.args[0] : kTagFloat | 0x3F800000u;  // the host's fade length (frames, f32), or 1
        args[2] = kTagInt;                                                // no kill at its end
    }
    auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(0, run));
    if (!fn) {
        ++g_twinFailed;
        return;
    }
    __try {
        fn(args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_twinFailed++ < 5) Log("world mirror: twin end 0/%d on our %s failed (exception)", run, Model(actor));
        return;
    }
    ++g_twinRan;
    if (was.script) ++g_twinRanScript;
    if (g_twinRanLogs++ < 40)
        Log("world mirror: twin end: the host's 0/%u on host#%u %s entry %d (age %u, ours %u): ran 0/%d on our own "
            "effect at %llX (flags %X, made by %s)", e.index, e.netId, Model(actor), entry, age,
            g_mirrorFrame - was.frame, run, static_cast<unsigned long long>(was.fx), flags, maker);
}

// TODO 1.50: the host's stage call 5/32 runs on our bound dragon, but the call writes into the current minigame with no
// check (L2224, L2386): only while it is the ship fight's and running. Flag 0 plays a stage backward (F1373).
constexpr std::uintptr_t kMiniGameActive = 0x54, kPathState = 0x120;  // u8, s32 (L2387)
bool g_testStageMiss = false;  // KH2COOP_TEST_STAGE_MISS=1 (bench only): each one refused, the not-there branch
std::uint32_t g_stagesRun = 0;

// Friend (TODO 1.322): a host-run enemy's own effect starts (hidden, rule D) that go on after the host's have stopped.
// Genie Jafar's rain starts from his motion in both games, but only his main script, run by the host alone, ends it: unseen
// bolts knocked the friend's Sora back for the rest of the fight. Keyed by the host's number of the enemy and the PAX entry,
// so nothing of the game's is kept; made by our own starts only (the host's many flying objects would fill it).
constexpr std::uint32_t kAloneFrames = 60;
struct OwnStart {
    std::uint16_t netId, instance;
    std::uint16_t entry;
    std::uint32_t host, alone, own;  // g_mirrorFrame: the host's last start (0 = none seen), ours alone since, our last
};
OwnStart g_ownStarts[32];
std::uint32_t g_ownStartsEnded = 0;
bool g_testOwnFx = false;  // KH2COOP_TEST_OWN_FX=1 (bench only): the old way, our own ones go on and keep their sound

OwnStart* FindOwnStart(std::uint16_t netId, std::uint16_t instance, std::uint16_t entry) {
    for (OwnStart& s : g_ownStarts)
        if (s.netId == netId && s.instance == instance && s.entry == entry) return &s;
    return nullptr;
}

// entry: the PAX entry it made, not the call's effect id (a table row turns one into the other, F1575).
void NoteHostStart(const Event& e, std::int32_t entry) {
    if (OwnStart* s = e.netId ? FindOwnStart(e.netId, e.instance, static_cast<std::uint16_t>(entry)) : nullptr)
        s->host = g_mirrorFrame, s->alone = 0;
}

// Friend (TODO 1.361): a new enemy's script runs its first step before world sync binds it, so its start effects (auras,
// winds, weapon glows) are there when the host's same starts come: two of each. The host's replaces ours: hidden as rule
// D's, never ended (our script may hold it: F1120), the oldest first, one for each host start. The proof it is still that
// effect: as EndOwnTwin's.
void HideEarlyTwin() {
    int old = -1;
    for (int i = 0; i < kEffectSlots; ++i) {
        const OwnFx& r = g_ownFx[i];
        if (!r.fx || !r.early || r.actor != g_runActor || r.entry != g_runEntry || OwnFxGone(i)) continue;
        if (old < 0 || r.frame < g_ownFx[old].frame || (r.frame == g_ownFx[old].frame && r.nth < g_ownFx[old].nth)) old = i;
    }
    if (old < 0) return;
    const OwnFx was = g_ownFx[old];
    g_ownFx[old] = {};
    const std::uint32_t h = HandleOf(was.fx);
    if (!h || !LivePart(h) || !live::HolderHolds(was.actor + game::kHolderAt, was.fx)) return;
    WorldMirrorHideEffect(was.actor, h);
    if (g_earlyHidden++ < 40)
        Log("world mirror: early twin hidden: our %s's effect entry %d, made %u frames before the host's (TODO 1.361)",
            Model(was.actor), was.entry, g_mirrorFrame - was.frame);
}

// Our own start of this entry on this enemy just now: true = the host stopped making it over a second ago.
bool OwnStartRunsAlone(std::uintptr_t actor, std::uintptr_t fx) {
    std::uint16_t instance = 0;
    const std::uint16_t netId = WorldSyncBoundTo(actor, &instance);
    const OwnFx* made = nullptr;
    for (const OwnFx& r : g_ownFx)
        if (r.fx == fx && r.actor == actor) made = &r;
    if (!netId || !made) return false;
    const auto entry = static_cast<std::uint16_t>(made->entry);
    OwnStart* s = FindOwnStart(netId, instance, entry);
    if (!s) {
        s = std::min_element(std::begin(g_ownStarts), std::end(g_ownStarts),
                             [](const OwnStart& a, const OwnStart& b) { return a.own < b.own; });
        *s = {netId, instance, entry, 0, 0, g_mirrorFrame};
        return false;
    }
    const std::uint32_t before = s->own;
    s->own = g_mirrorFrame;
    if (!s->host || g_mirrorFrame - s->host <= kAloneFrames) return false;
    if (!s->alone || g_mirrorFrame - before > kAloneFrames) s->alone = g_mirrorFrame;
    return g_mirrorFrame - s->alone > kAloneFrames;
}
}  // namespace

// The ship fight's minigame runs here: the current one is Ti::MG_EHSidecar and active. Its constructor seats the first
// listed 0x841 once (L2389), so a stand-in bike made after this can't be taken for ours (stand_in.cpp, TODO 1.50).
bool WorldMirrorShipFightRuns() {
    std::uintptr_t mg = 0, vtable = 0;
    std::uint8_t active = 0;
    return ReadAny(ExeBase() + game::kMiniGame, &mg) && mg && ReadAny(mg, &vtable) &&
           vtable == ExeBase() + game::kSidecarVtable && ReadAny(mg + kMiniGameActive, &active) && active;
}

// The ship fight's current path matrix (row vectors, the place in row 3: checked by stand_in.cpp each frame), if it runs.
bool WorldMirrorShipPath(float m[16]) {
    constexpr std::uintptr_t kPathMatrix = 0xC0;  // the current one; the previous at +0x80 (L2401)
    std::uintptr_t mg = 0;
    if (!WorldMirrorShipFightRuns() || !ReadAny(ExeBase() + game::kMiniGame, &mg) || !mg) return false;
    for (int i = 0; i < 16; ++i)
        if (!ReadAny(mg + kPathMatrix + 4 * i, &m[i])) return false;
    return true;
}

namespace {

bool StageCallTakes(const Event& e) {
    const std::uintptr_t exe = ExeBase();
    std::uintptr_t mg = 0, vtable = 0;
    std::uint8_t active = 0;
    const char* why = g_testStageMiss ? "TEST (KH2COOP_TEST_STAGE_MISS)"
                      : !ReadAny(exe + game::kMiniGame, &mg) || !mg ? "no minigame runs here"
                      : !ReadAny(mg, &vtable) || vtable != exe + game::kSidecarVtable ? "the minigame here isn't the ship fight's"
                      : !ReadAny(mg + kMiniGameActive, &active) || !active ? "the ship fight's path isn't running yet"
                            : nullptr;
    const int stage = static_cast<int>(static_cast<std::uint32_t>(e.args[0])), flag = static_cast<int>(static_cast<std::uint32_t>(e.args[1]));
    if (why) {
        Log("world mirror: the host's stage call 5/32 (stage %d, flag %d) not run: %s", stage, flag, why);
        return false;
    }
    std::int32_t state = 0;
    ReadAny(mg + kPathState, &state);
    // shortcut: one call at a time, as the game takes them: one made while our path still moves is dropped by the game
    // (L2388); the played runs leave 655+ frames between a stage's end and the next call. A queue if a run loses one.
    Log("world mirror: the host's stage call 5/32 (stage %d, flag %d) runs here%s (%u so far)", stage, flag,
        state ? ": our path still moves, the game may drop it" : "", ++g_stagesRun);
    return true;
}

// TODO 1.390 (your pick 2026-12-10, L2325): the host's 1/353 (start_mpdrive) on its copy of our Sora, run on our Sora.
// The call reads our sheet (+0x5C0) and the MP Charge time through +0x148 with no checks: each is checked first.
std::uint32_t g_mpDrivesSent = 0, g_mpDrivesRun = 0, g_mpDrivesDropped = 0;
bool g_testMpDriveMiss = false;  // KH2COOP_TEST_MPDRIVE_MISS=1 (bench only): each one dropped, the not-there branch
void ApplyMpDrive(const Event& e) {
    const std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    const auto valid = reinterpret_cast<std::uint8_t(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kIsActorValid);
    const auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 353));
    std::uint32_t flags = 0;
    std::uintptr_t sheet = 0, params = 0;
    const char* why = g_testMpDriveMiss ? "TEST (KH2COOP_TEST_MPDRIVE_MISS)"
                      : !ReadAt<std::uint8_t>(ExeBase() + game::kInField) ? "we're not in the field"
                      : !sora || !valid(sora) ? "no Sora of ours"
                      : !ReadAny(sora + 0x6C8, &flags) || !(flags & 0x80) ? "our player body isn't a Sora"
                      : !ReadAny(sora + 0x5C0, &sheet) || !sheet ? "our Sora has no sheet"
                      : !ReadAny(sora + 0x148, &params) || !params ? "our Sora has no parameters"
                      : !fn ? "no such call"
                            : nullptr;
    if (why) {
        ++g_mpDrivesDropped;
        Log("world mirror: the host's MP drain on our Sora not run: %s (%u dropped)", why, g_mpDrivesDropped);
        return;
    }
    std::uint64_t args[16] = {};
    args[0] = kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(sora);
    args[1] = e.args[0];  // its factor, tagged as the host's script passed it
    fn(args);
    ++g_mpDrivesRun;
    Log("world mirror: the host's MP drain run on our Sora (%u so far)", g_mpDrivesRun);
}

// A number a script shows above a Sora (Marluxia's count, Mushroom XI's; TODO 1.496, F1604, F1726): one effect per digit,
// its place set each frame a step to the side along its game's camera from a point above the script's target. The friend's
// game gets that step and height instead of the place, so each game lays the digits out by its own camera, and each shows
// the one number over both players (your pick): a second effect of the same digit goes over the other Sora.
struct Digit {
    std::uint32_t h;       // the digit: the script's own effect (host), ours paired with it (friend)
    std::uintptr_t part;   // the rule that it is still that effect, as EffectPair's: its part, unchanged
    std::uintptr_t actor;  // whose effect it is: used only while the digit is on its holder
    std::uint64_t id;      // the effect id its 1/87 was given
    float step, up;
    int over;              // the Sora it is over: 1 ours, 2 the copy
    std::uint32_t twin;    // the same digit over the other one, started and ended by us
    live::Held twinHeld;   // the rule that it is still that effect: not remade (live::Unmoved) and the part it had
    std::uint32_t retry;   // g_mirrorFrame of the next try, after a start that failed
};
Digit g_digits[16];
std::uint32_t g_digitLogs = 0;
constexpr float kHalfStep = 17.5f;  // both scripts put their digits 35 apart, centred: every step is a multiple of this

// A script that asks for the camera's eye (1/305): its thread (only compared, within the frame), the camera's side axis
// and both Soras' places as it asked, this time and the time before: it reads its target's place after the digits.
struct CameraAsk {
    std::uintptr_t thread;
    std::uint32_t frame;
    float side[2];
    float at[2][2][3];  // [now, before][our Sora, the copy]
    bool has[2][2];
};
CameraAsk g_cameraAsks[4];
int g_cameraAskNext = 0;

bool CameraSide(float side[2]) {
    float eye[3], look[3];
    std::int32_t mode = 0;
    if (!GrabSyncDrawnView(eye, look, &mode)) return false;
    const float x = look[0] - eye[0], z = look[2] - eye[2], len = std::sqrt(x * x + z * z);
    if (!(len > 0.01f)) return false;  // straight down
    side[0] = z / len, side[1] = -x / len;
    return true;
}

// Where trap_obj_pos (1/147) says an actor is: its place, or its matrix's while it is attached (exe+0x3B5B40).
bool PlaceOf(std::uintptr_t a, float at[3]) {
    std::uint32_t parent = 0;
    if (!a || !ReadAny(a + game::kActorParent, &parent)) return false;
    const std::uintptr_t p = a + (parent && DecodeHandle(parent) ? 0x70 : game::kActorPlace);
    return ReadAny(p, &at[0]) && ReadAny(p + 4, &at[1]) && ReadAny(p + 8, &at[2]);
}

// Host: an enemy's script asked for the camera's eye.
void OnCameraEye() {
    const std::uintptr_t thread = WorldCensusScriptThread();
    if (!thread || !WorldSyncShared(WorldCensusScriptActor())) return;
    CameraAsk* ask = nullptr;
    for (CameraAsk& c : g_cameraAsks)
        if (c.thread == thread) ask = &c;
    if (!ask) {
        ask = &g_cameraAsks[g_cameraAskNext++ % 4];
        *ask = {};
    }
    std::memcpy(ask->at[1], ask->at[0], sizeof(ask->at[0]));
    std::memcpy(ask->has[1], ask->has[0], sizeof(ask->has[0]));
    ask->has[0][0] = PlaceOf(ReadExe<std::uintptr_t>(game::kListHead), ask->at[0][0]);
    ask->has[0][1] = PlaceOf(PuppetCloneActor(), ask->at[0][1]);
    ask->thread = CameraSide(ask->side) ? thread : 0;
    ask->frame = g_mirrorFrame;
}

// Host: whether a script's place for one of its effects is a digit's: right above a Sora, a whole number of half steps
// along the camera's side axis, by the thread that asked for the camera this frame.
bool DigitPlace(const float* v, float* step, float* up, int* over) {
    const std::uintptr_t thread = WorldCensusScriptThread();
    for (const CameraAsk& c : g_cameraAsks) {
        if (!thread || c.thread != thread || c.frame != g_mirrorFrame) continue;
        for (int k = 3; k >= 0; --k) {  // before (what its loop used), then now (its first turn)
            const int when = k >> 1, who = (k & 1) ^ 1;
            if (!c.has[when][who]) continue;
            const float* p = c.at[when][who];
            const float x = v[0] - p[0], z = v[2] - p[2], along = x * c.side[0] + z * c.side[1];
            const float turns = along / kHalfStep, high = p[1] - v[1];
            if (std::fabs(x * c.side[1] - z * c.side[0]) > 0.5f || std::fabs(turns) > 4.1f ||
                std::fabs(turns - std::round(turns)) > 0.05f || high < 50.0f || high > 400.0f)
                continue;
            *step = along, *up = high, *over = who + 1;
            return true;
        }
    }
    return false;
}

// Kills our second effect of a digit if it is still ours: playing, or ended by itself but not finished (its record would
// keep its boss from being removed: EndedNotFinished).
void EndDigitTwin(Digit& d) {
    if (d.twin && live::Unmoved(d.twinHeld) && (EffectPart(d.twin) == d.twinHeld.id || EndedNotFinished(d.twin)))
        if (const auto kill = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(0, 51))) {
            std::uint64_t args[16] = {kTagAddr | d.twin};
            __try {
                kill(args);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                ++g_failed;
            }
        }
    d.twin = 0;
    d.twinHeld = {};
}

void DropDigit(std::uint32_t h) {
    for (Digit& d : g_digits)
        if (h && d.h == h) EndDigitTwin(d), d = {};
}

// The digit's own end call (0/44, 0/51, 0/52, 0/85) just ran: the same one on the second, so both go the same way.
void EndDigitLike(std::uint32_t h, int index, const std::uint64_t* args) {
    for (Digit& d : g_digits) {
        if (!h || d.h != h) continue;
        const auto end = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(0, index));
        if (end && d.twin && live::SameEffect(d.twinHeld) && EffectPart(d.twin) == d.twinHeld.id) {
            std::uint64_t a[16] = {kTagAddr | d.twin, args[1], args[2]};
            __try {
                end(a);
                if (EndsEffect(0, index)) d.twin = 0;  // the game finishes it
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                ++g_failed;
            }
        }
        d.actor = 0;  // no new second one while it goes
        if (EndsEffect(0, index)) EndDigitTwin(d), d = {};
    }
}

void NoteDigit(std::uint32_t h, std::uintptr_t part, std::uintptr_t actor, std::uint64_t id, float step, float up, int over) {
    Digit* slot = nullptr;
    for (Digit& d : g_digits)
        if (d.h == h && d.part == part) slot = &d;
    if (!slot) {
        DropDigit(h);  // the handle of a digit that is gone
        for (Digit& d : g_digits)
            if (!slot && !d.h) slot = &d;
        if (!slot) EndDigitTwin(*(slot = &g_digits[0]));  // five numbers at once: the first one's gives way
        *slot = {};
        slot->h = h, slot->part = part, slot->actor = actor, slot->id = id;
    }
    slot->step = step, slot->up = up, slot->over = over;
}

void StartDigitTwin(Digit& d) {
    if (EffectModeOff() || g_mirrorFrame < d.retry || !d.actor) return;
    d.retry = g_mirrorFrame + 30;
    // Its boss is there while the digit is on its holder: the game takes an actor's effects with it.
    const auto start = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 87));
    if (!start || !live::Listed(d.actor) || !live::HolderHolds(d.actor + game::kHolderAt, DecodeHandle(d.h))) return;
    std::uint64_t args[16] = {kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(d.actor), d.id,
                              kTagInt, kTagInt};
    __try {
        g_inRun = true;  // not an effect of the enemy's own (WorldMirrorEffectMade)
        start(args);
        g_inRun = false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_inRun = false;
        ++g_failed;
        return;
    }
    d.twin = static_cast<std::uint32_t>(args[0]);
    d.twinHeld = live::TakeEffect(DecodeHandle(d.twin));
    if (d.twin && d.twinHeld.at) d.retry = 0;
}

bool PlaceDigit(std::uint32_t h, std::uintptr_t over, const Digit& d, const float side[2]) {
    float at[3];
    float* field = PlaceOf(over, at) ? WorldMirrorFxField(38, DecodeHandle(h)) : nullptr;
    if (!field) return false;
    field[0] = at[0] + side[0] * d.step, field[1] = at[1] - d.up, field[2] = at[2] + side[1] * d.step, field[3] = 1.0f;
    return true;
}

// Both games, each frame: every digit by our own camera, over our Sora and over the copy.
void DigitsFrame() {
    float side[2];
    bool view = false, asked = false;
    for (Digit& d : g_digits) {
        if (!d.h) continue;
        if (EffectPart(d.h) != d.part) {  // the script ended it (its number changed, or is over), or its boss is gone
            EndDigitTwin(d);
            d = {};
            continue;
        }
        if (!asked) view = CameraSide(side), asked = true;
        if (g_host && g_mirrorFrame % 30 == 0)  // it holds still, so a lost packet would stay lost: again twice a second
            for (HostState& s : g_hostStates)
                if (s.e.kind == kFxDigit && s.e.key == d.h) s.sendsLeft = 1;
        const std::uintptr_t ours = ReadExe<std::uintptr_t>(game::kListHead), copy = PuppetCloneActor();
        const std::uintptr_t other = d.over == 1 ? copy : ours;
        __try {
            if (view && !g_host) PlaceDigit(d.h, ours, d, side);  // the host's own one is placed by the script
            if (!other) {
                if (!PuppetCopyPaused()) EndDigitTwin(d);
                continue;
            }
            if (d.twin && EffectPart(d.twin) != d.twinHeld.id) EndDigitTwin(d);
            const bool started = !d.twin;
            if (started) StartDigitTwin(d);
            if (!view || !d.twin || !live::SameEffect(d.twinHeld) || !PlaceDigit(d.twin, other, d, side)) continue;
            const float* color = WorldMirrorFxField(67, DecodeHandle(d.h));
            float* twinColor = WorldMirrorFxField(67, DecodeHandle(d.twin));
            if (color && twinColor) std::memcpy(twinColor, color, 4 * sizeof(float));
            if (started && g_digitLogs++ < 60) {
                float a[3] = {}, b[3] = {};
                PlaceOf(ours, a), PlaceOf(copy, b);
                Log("world mirror: %s's number, effect %d: %.1f to the side, %.0f up, by our camera (side %.2f, %.2f), over our "
                    "Sora (%.0f, %.0f, %.0f) and the copy (%.0f, %.0f, %.0f) (TODO 1.496)", Model(d.actor),
                    static_cast<int>(static_cast<std::uint32_t>(d.id)), d.step, d.up, side[0], side[1], a[0], a[1], a[2], b[0],
                    b[1], b[2]);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            if (g_failed++ < 5) Log("world mirror: a number's digit failed here (exception)");
        }
    }
}

void ApplyState(const StateEntry& s);

// Friend: a boss's line from its first frames, before it was the host's: ours has said it, so the host's same one isn't said
// over it (they cut each other off; issue 12, TODO 1.558).
struct EarlyLine {
    std::uintptr_t actor;  // compared only
    std::uint32_t line;
    std::uint16_t index;
    std::uint64_t at;
};
EarlyLine g_earlyLines[4];
int g_earlyNext = 0;

void Run(const Event& e) {
    if (e.table == 1 && e.index == 353) {
        ApplyMpDrive(e);
        return;
    }
    if (e.table == 2 && e.index == 17) {
        ApplyStrike(e);
        return;
    }
    if (IsVacuumCall(e.table, e.index)) {
        ApplyVacuum(e);
        return;
    }
    Kind kind = KindOf(e.table, e.index);
    if (kind == kPicture) {
        ApplyPicture(e);
        return;
    }
    if (kind == kState) {  // an effect's first values, sent behind its start (OnStateCall)
        StateEntry s{};
        s.kind = StateOf(e.table, e.index);
        s.key = e.target;
        std::memcpy(s.v, e.args, sizeof(s.v));
        ApplyState(s);
        return;
    }
    if (WaitsForMode(e)) {  // given up on after its wait: not run (see game::kEffectMode)
        if (g_effectModeDropped++ < 10)
            Log("world mirror: the host's effect start %u/%u not run: our effects are still in mode %u", e.table, e.index,
                ReadAt<std::uint32_t>(ExeBase() + game::kEffectMode));
        return;
    }
    std::uint64_t args[16] = {};
    std::uintptr_t actor = 0;
    bool companionHook = false;
    int index = e.index;  // the call run here
    if (kind == kEffectEnd || kind == kEffectCall) {
        // TODO 1.295, 1.341: an end names its effect's owner, and ours of that effect ends too; an end with no handle
        // (of an effect the host's game made itself, whose start it never sent) is for that alone.
        if (kind == kEffectEnd && e.netId && g_twinEnd) EndOwnTwin(e);
        if (!e.target) return;
        int i = 0;
        while (i < kEffectSlots && g_effects[i].host != e.target) ++i;
        if (i == kEffectSlots) {
            ++g_noEffect;
            return;
        }
        EffectPair pair = g_effects[i];
        if (EndsEffect(e.table, e.index)) g_effects[i] = {};
        if (!pair.part || EffectPart(pair.ours) != pair.part) {  // ours already ended (or the handle is reused)
            // Ended by itself, not finished: the host's kill finishes it, as it did the host's (see EndedNotFinished).
            if (!pair.part || !EndsEffect(e.table, e.index) || !EndedNotFinished(pair.ours)) {
                ++g_effectGone;
                return;
            }
            ++g_effectFinished;
            // 0/85 doesn't test the part (exe+0x2BE8F0 -> exe+0x2C2830 writes part+0x91, F382): 0/51 does, same finish.
            if (index == 85) index = 51;
        } else if (pair.held.at && !live::SameEffect(pair.held)) {
            // Same part, but an effect made at its address since (F1155): counted, the call still runs (your pick
            // 2026-12-06: a loop remade in place is still the one the host's call means; a refused end left one running).
            static int logged = 0;
            if (logged++ < 5)
                Log("world mirror: the host's %u/%u runs on our effect 0x%08X, made again at its address since its "
                    "start (live: counted, not refused)", e.table, e.index, pair.ours);
            ++g_effectRemade;
            if (g_effects[i].host == pair.host) g_effects[i].held = live::TakeEffect(DecodeHandle(pair.ours));  // once
        }
        args[0] = kTagAddr | pair.ours;
    } else if (IsActorKind(kind)) {
        // Enemies from spawn groups are made in a different order in each game, so a different address (bench
        // 2026-10-13: 299 of 320 Shadow calls missed and the friend's Shadows kept their 'underground' flags).
        // Room, Light, PrizeAt, Mission: the actor whose script made the call (ours runs no script, so the call is the
        // host's). SheetRate: the sheet's owner.
        std::uintptr_t bound = WorldSyncBoundActor(e.netId, e.instance);
        // A host enemy's script prizes still run on ours after it died here (your pick 2026-11-25): its brain runs
        // again, but its own prize calls are dropped (WorldMirrorHolds).
        // One at a place runs without it once ours is gone (CallerGone); a scatter (1/92, exe+0x3B6170: the prize at
        // the actor's place, exe+0x3DC170) is made where the game freed ours (WorldSyncFreedPlace).
        // shortcut: the munny and drive-orb scatters (1/226, 1/278) after the free are still lost; same way if a run
        // shows one.
        std::uintptr_t dying =
            !bound && (kind == kPrize || kind == kPrizeAt) ? WorldSyncDyingActor(e.netId, e.instance) : 0;
        if (dying) bound = dying;
        // The host's companion: ours copying it (it doesn't think, so the call is the host's only).
        std::uintptr_t mirrored = bound || e.netId ? 0 : WorldSyncMirroredCompanion(e.objId);
        // A motion set hooked on it stays for the whole part, so it's taken in our own Limit too (it runs its script then).
        for (int i = 0; i < 2 && !bound && !e.netId && !mirrored && IsMotionHook(e.table, e.index); ++i)
            if (std::uintptr_t a = ReadExe<std::uintptr_t>(game::kFriendSlots + i * 8); live::Listed(a) && ObjId(a) == e.objId) mirrored = a;
        companionHook = mirrored && IsMotionHook(e.table, e.index);
        if (!bound && !mirrored && IsEffectStart(e) && (mirrored = StandInEffectBike(e.objId))) {  // his bike's shots (TODO 1.50)
            static int logs = 0;
            if (logs++ < 20) Log("world mirror: the host's bike effect %u/%u goes on the stand-in's bike", e.table, e.index);
        }
        actor = bound ? bound : mirrored ? mirrored : AtHostAddress(e.netId, e.target);
        bool listed = bound || mirrored || live::Listed(actor);
        std::uint32_t obj = listed ? ObjId(actor) : 0;
        // A room or light call doesn't touch its caller: the host's enemy makes them as it dies (Barbossa's B_CA000
        // gives the light back and swaps room parts), and ours, killed with it a moment before the calls arrive,
        // can't make them itself: its script never filled the variables they take (the room stayed dark in the
        // friend's game, bench barbossa and your look, 2026-11-16). Run without the caller.
        // An RC stop's end (6/47) takes only its reason: always run, or ours would hold everything until the room changes
        // (TODO 1.401).
        bool gone = (e.table == 6 && e.index == 47) || (!bound && CallerGone(kind, e.netId, e.instance));
        if (gone) {
            actor = 0;
        } else if (float place[4]; kind == kPrize && e.table == 1 && e.index == 92 && !bound && !mirrored &&
                                   WorldSyncFreedPlace(e.netId, e.instance, place)) {
            int before = PrizeFree();
            reinterpret_cast<void(__fastcall*)(float*, std::uint32_t)>(ExeBase() + kPrizeAppear)(
                place, static_cast<std::uint32_t>(e.args[1]));
            static int freedLogs = 0;
            if (freedLogs++ < 20)
                Log("world mirror: the host's scatter 1/92 for host#%u came after ours was freed: made where it was, "
                    "%d prizes", e.netId, before - PrizeFree());
            return;
        } else if (!listed || obj != e.objId || (!mirrored && !dying && !WorldSyncSkipsBrain(actor))) {
            if (g_notOurs++ < 20)
                Log("world mirror: host call %u/%u for host#%u at exe+0x%X (obj 0x%X) not run: %s", e.table, e.index,
                    e.netId, e.target, e.objId, !listed ? "no actor of ours bound to it or there"
                    : obj != e.objId ? "another object there" : "ours there is not bound or is dead");
            return;
        }
        if (!gone) {
            if (actor != ExeBase() + e.target) ++g_byNumber;
            args[0] = kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(actor);
        }
    } else {
        return;
    }
    auto encode = reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle);
    if (kind == kRoom || kind == kMission) {
        for (int i = 0; i < e.argc && i < 4; ++i) args[i] = e.args[i];
        if (e.table == 6 && e.index == 46) {
            // The host's Sora is our copy of it, its copy is our Sora (as 1/149); the enemy is ours bound to the caller.
            // The call decodes both (then +4, the actor's own handle): with either missing nothing is stopped.
            std::uintptr_t user = e.args[0] == 1 ? PuppetCloneActor()
                                  : e.args[0] == 2 ? ReadAt<std::uintptr_t>(ExeBase() + game::kListHead) : 0;
            std::uint32_t hu = user ? encode(user) : 0, he = actor ? encode(actor) : 0;
            if (!hu || !he) {
                if (g_rcStopLogs++ < 40)
                    Log("world mirror: the host's RC stop-all not run: no %s here", !hu ? "user" : "enemy bound to its caller");
                return;
            }
            args[0] = kTagAddr | hu;
            args[3] = kTagAddr | he;
            g_rcStopAt = GetTickCount64();
            g_rcStopReason = static_cast<std::uint32_t>(e.args[1]);
            g_rcStopInstance = e.instance;
        }
        if (e.table == 6 && e.index == 47) g_rcStopReason = 0;
        if (e.table == 6 && g_rcStopLogs++ < 40)
            Log("world mirror: the host's RC stop %s run (reason %u%s)", e.index == 46 ? "start" : "end",
                static_cast<std::uint32_t>(e.args[e.index == 46 ? 1 : 0]),
                e.index != 46 ? "" : e.args[0] == 1 ? ", everything but the host's Sora and its enemy"
                                                    : ", everything but our Sora and its enemy");
        if (e.table == 1 && e.index == 158) {
            // The host's vector in a buffer of ours, passed by a handle the call decodes. The game's encoder may give our
            // DLL's area one of its 64 slots (HandleOf never does); a handle that doesn't decode back isn't used.
            static std::uint64_t vec[2];
            vec[0] = e.args[0];
            vec[1] = e.args[1];
            std::uintptr_t p = reinterpret_cast<std::uintptr_t>(vec);
            std::uint32_t h = HandleOf(p);
            if (!h) h = encode(p);
            if (!h || DecodeHandle(h) != p) {
                if (g_failed++ < 5) Log("world mirror: the host's belt conveyor not run: no handle for our copy of its vector");
                return;
            }
            args[0] = kTagAddr | h;
            args[1] = 0;
        }
    } else if (kind == kLight) {
        if (e.index == 181) {
            args[0] = e.args[0];
        } else {
            std::uint32_t light = encode(ExeBase() + e.result);
            if (!light) {
                ++g_failed;
                return;
            }
            args[0] = kTagAddr | light;
            for (int i = 0; i < e.argc && i < 4; ++i) args[1 + i] = e.args[i];
        }
    } else if (kind != kEffectStartPos && kind != kPrizeAt && kind != kSheetRate) {
        for (int i = 0; i < e.argc && i < 4; ++i) args[1 + i] = e.args[i];
    }
    if (e.table == 1 && e.index == 149) {
        // The host's Sora is our copy of it, its copy is our Sora. Without that one here, nothing is made.
        std::uintptr_t other = e.args[1] == 1 ? PuppetCloneActor()
                               : e.args[1] == 2 ? ReadAt<std::uintptr_t>(ExeBase() + game::kListHead) : 0;
        std::uint32_t h = other ? encode(other) : 0;
        if (!h) {
            ++g_failed;
            return;
        }
        args[2] = kTagAddr | h;
    }
    if (e.table == 5 && e.index == 32 && !StageCallTakes(e)) return;
    if (IsVoiceCall(e.table, e.index))
        for (EarlyLine& l : g_earlyLines)
            if (l.actor && l.actor == actor && l.index == e.index && l.line == static_cast<std::uint32_t>(e.args[0]) &&
                GetTickCount64() - l.at < 3000) {
                l = {};
                return;
            }
    bool direct = kind == kEffectStartPos || kind == kPrizeAt || kind == kSheetRate;  // a game function, not the call
    auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(e.table, index));
    if (!fn && !direct) {
        ++g_failed;
        return;
    }
    int freeBefore = kind == kPrize || kind == kPrizeAt ? PrizeFree() : -1;
    __try {
        if (kind == kPrizeAt) {
            // args: the place's x | y << 32, z | w << 32, then the call's numbers (OnTrap). NaN goes to 0, as the call does.
            float place[4];
            std::uint32_t bits[4] = {static_cast<std::uint32_t>(e.args[0]), static_cast<std::uint32_t>(e.args[0] >> 32),
                                     static_cast<std::uint32_t>(e.args[1]), static_cast<std::uint32_t>(e.args[1] >> 32)};
            std::memcpy(place, bits, sizeof(bits));
            for (float& f : place)
                if (f != f) f = 0.0f;
            std::uint32_t a = static_cast<std::uint32_t>(e.args[2]), b = static_cast<std::uint32_t>(e.args[3]);
            std::uintptr_t exe = ExeBase();
            using PFN_PlaceN = void(__fastcall*)(float*, std::uint32_t);
            if (e.table == 6) reinterpret_cast<PFN_PlaceN>(exe + kPrizeAppear)(place, a);
            else if (e.index == 279) reinterpret_cast<PFN_PlaceN>(exe + kPrizeAppearTr)(place, a);
            else if (e.index == 363) reinterpret_cast<PFN_PlaceN>(exe + kPrizeAppearXaldin)(place, a);
            else reinterpret_cast<void(__fastcall*)(float*, std::uint32_t, std::uint32_t)>(exe + kPrizeAppearNum)(place, a, b);
        } else if (kind == kSheetRate) {
            std::uintptr_t sheet = ReadAt<std::uintptr_t>(actor + game::kActorStats);
            if (!sheet) {
                ++g_failed;
                return;
            }
            reinterpret_cast<void(__fastcall*)(std::uintptr_t, std::int32_t, std::int32_t)>(ExeBase() + kSetElementRate)(
                sheet, static_cast<std::int32_t>(e.args[0]), static_cast<std::int32_t>(e.args[1]));
        } else if (kind == kEffectStartPos) {
            // args: id | a << 32, x | y << 32, z | b << 32 (OnTrap). The game's start with a place, as the call does.
            float place[4];
            std::uint32_t bits[3] = {static_cast<std::uint32_t>(e.args[1]), static_cast<std::uint32_t>(e.args[1] >> 32),
                                     static_cast<std::uint32_t>(e.args[2])};
            std::memcpy(place, bits, sizeof(bits));
            place[3] = 1.0f;
            auto start = reinterpret_cast<std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t, float*, std::uint32_t,
                                                                      std::uint32_t)>(ExeBase() + kEffectStartAt);
            g_inRun = true, g_runActor = 0;
            std::uintptr_t fx = start(actor, static_cast<std::uint32_t>(e.args[0]), place,
                                      static_cast<std::uint32_t>(e.args[0] >> 32), static_cast<std::uint32_t>(e.args[2] >> 32));
            g_inRun = false;
            args[0] = fx ? encode(fx) : 0;
        } else {
            g_inRun = true, g_runActor = 0;
            fn(args);
            if (companionHook) {
                // The script hooks the set on its weapon too, right after (the host doesn't send that one: a weapon has no
                // number). A slot counts only when it points at a weapon it owns (F336: junk otherwise).
                std::uintptr_t w = ReadAt<std::uintptr_t>(actor + game::kActorWeapons);
                const bool own = live::Listed(w) && ReadAt<std::uintptr_t>(w + 0xBF8) == actor;
                if (own) {
                    std::uint64_t again[16] = {kTagAddr | encode(w), e.args[0]};
                    fn(again);
                }
                Log("world mirror: the host's motion set %s on our companion %s%s (TODO 1.343)", e.index == 75 ? "hooked" : "unhooked",
                    Model(actor), own ? " and its weapon" : ", its weapon left alone (none in the list that it owns)");
            }
            g_inRun = false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_inRun = false;
        if (g_failed++ < 5) Log("world mirror: call %u/%u on %s failed (exception)", e.table, e.index, actor ? Model(actor) : "-");
        return;
    }
    ++g_applied;
    if (e.table == 1 && e.index == 285 && e.result) PairPicture(e.result, static_cast<std::uint32_t>(args[0]));
    if (e.table == 1 && (e.index == 158 || e.index == 159) && g_conveyorLogs++ < 40) {
        float f[3] = {};
        std::memcpy(f, e.args, e.index == 158 ? 12 : 4);
        Log("world mirror: ran the host's %s (%.2f %.2f %.2f) here%s", e.index == 158 ? "belt conveyor" : "scroll speed",
            f[0], f[1], f[2], actor ? "" : " (its caller gone)");
    }
    if (kind == kPrize || kind == kPrizeAt) {
        static int prizeLogs = 0;
        int freeAfter = PrizeFree();
        if (prizeLogs++ < 60)
            Log("world mirror: the host's prize call %u/%u on our %s made %d prizes here (free places %d -> %d)", e.table,
                e.index, actor ? Model(actor) : "(gone) host enemy", freeBefore - freeAfter, freeBefore, freeAfter);
    }
    if (kind == kEffectEnd) {
        EndDigitLike(static_cast<std::uint32_t>(args[0]), index, args);
        static int endLogs = 0;
        if (endLogs++ < 40) {
            std::uint32_t flags = 0;
            __try {
                std::uintptr_t fx = DecodeHandle(static_cast<std::uint32_t>(args[0]));
                if (fx) flags = ReadAt<std::uint32_t>(fx + kEffectFlags);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
            Log("world mirror: host's %u/%u ran on our effect 0x%08X, its flags now 0x%X", e.table, e.index,
                static_cast<std::uint32_t>(args[0]), flags);
        }
    }
    if ((kind == kEffectStart || kind == kEffectStartPos) && e.result) {
        if (g_runActor) {
            NoteHostStart(e, g_runEntry);
            HideEarlyTwin();
        }
        // A handle is reused once its effect is gone, on either side: drop the old pair that has it.
        std::uint32_t ours = static_cast<std::uint32_t>(args[0]);
        for (EffectPair& p : g_effects)
            if (p.host == e.result || (ours && p.ours == ours)) p = {};
        if (ours) {
            EffectPair& p = g_effects[EffectSlot(
                g_effectNext, [](int i) { return !g_effects[i].host; },
                [](int i) { return EffectPart(g_effects[i].ours) != g_effects[i].part; })];
            p = {e.result, ours, EffectPart(ours), GetTickCount64(), 0, {}};
            std::snprintf(p.what, sizeof(p.what), "%s effect %d", Model(actor),
                          static_cast<int>(static_cast<std::uint32_t>(e.args[0])));
            if (e.table == 1 && e.index == 87) p.by = {actor, e.args[0]};
            p.held = live::TakeEffect(DecodeHandle(ours));  // after the start returned: its make came first
            ++(p.held.at ? g_fxHeld : g_fxNotHeld);
            if (p.held.at && g_testFxMiss > 0 && g_fxHeld % g_testFxMiss == 0)
                live::OnActorFree(p.held.at);  // test: an event at its address, as a remake there would make
        }
    }
    // A part shown or hidden, a voice or a sound: what the benches read (their own count).
    static std::uint32_t rareLogs = 0;
    bool rare = e.table == 1 && (e.index == 108 || e.index == 109 || e.index == 154 || e.index == 264 ||
                                 IsVoiceCall(e.table, e.index)) && rareLogs++ < 200;
    if (rare || g_appliedLogs < 60) {
        if (!rare) ++g_appliedLogs;
        Log("world mirror: ran the host's call %u/%u on our %s (args %llX %llX)", e.table, e.index,
            actor ? Model(actor) : "effect", static_cast<unsigned long long>(e.args[0]),
            static_cast<unsigned long long>(e.args[1]));
    }
}

// Friend: a call for a host enemy our copy of which is not bound yet. The host makes Blizzard Lord's ice B_AL120 and
// starts its effect 19 ms later; ours was bound 30 ms after that call came, so the effect never started here and
// all its moves (5652 in a 90 s run) found no effect of ours (bench 2026-10-15 00:27). Such calls wait up to 1 s, and
// the ends and pauses of an effect whose start waits, wait behind it.
struct Held {
    Event e;
    std::uint64_t arrived;
    std::uint32_t senderMs;
};
constexpr int kHeldMax = 256;
Held g_held[kHeldMax];
int g_heldCount = 0;
std::uint32_t g_heldEvents = 0, g_heldRan = 0;

bool WaitsForBind(const Event& e) {
    Kind kind = KindOf(e.table, e.index);
    // A prize for our copy killed here runs at once: held 1 s it came at about the game's free (TODO 1.285).
    bool dying = (kind == kPrize || kind == kPrizeAt) && WorldSyncDyingActor(e.netId, e.instance);
    return IsActorKind(kind) && e.netId && !WorldSyncBoundActor(e.netId, e.instance) && !dying &&
           !(IsEffectStart(e) && StandInEffectBike(e.objId)) &&  // drawn on the stand-in's bike: no wait
           !CallerGone(kind, e.netId, e.instance);  // nothing to wait for: its copy is gone, not still to come
}
bool AfterHeldStart(const Event& e, int count) {
    Kind kind = KindOf(e.table, e.index);
    if ((kind != kEffectEnd && kind != kEffectCall && kind != kPicture) || !e.target) return false;
    for (int i = 0; i < count; ++i) {
        if (kind == kPicture) {  // a picture change waits behind its held 1/285
            if (g_held[i].e.table == 1 && g_held[i].e.index == 285 && g_held[i].e.result == e.target) return true;
            continue;
        }
        Kind k = KindOf(g_held[i].e.table, g_held[i].e.index);
        if ((k == kEffectStart || k == kEffectStartPos) && g_held[i].e.result == e.target) return true;
    }
    return false;
}

// A fade or hide of an actor, or its way back (1/19, 1/20, 1/133, 1/134): run when its place of that moment is shown, not on
// arrival, or Pete faded out before his run out of the shot was seen (TODO 1.218). The four wait alike: their order stays.
bool WaitsForPlayback(const Event& e, std::uint64_t arrived) {
    return e.table == 1 && (e.index == 19 || e.index == 20 || e.index == 133 || e.index == 134) &&
           GetTickCount64() - arrived < static_cast<std::uint64_t>(AvatarLinkInterpMs());
}

// An effect's end waits for the last of its places: those are shown at the playback time, and ended on arrival a shot was gone
// before it landed (Xigbar's, issue 12, TODO 1.556).
bool WaitsForPlaces(const Event& e, std::uint32_t senderMs) {
    if (KindOf(e.table, e.index) != kEffectEnd || !e.target) return false;
    for (int i = g_pendingHead; i != g_pendingTail; i = (i + 1) % 512)
        // Only those sent up to its own moment: a script that goes on moving it as it fades would hold its end back (17 ms: a frame).
        if (g_pending[i].e.key == e.target && static_cast<std::int32_t>(g_pending[i].senderMs - senderMs) <= 17) return true;
    return false;
}

// An effect that ends with its actor's animation (its PAX row's flags have bits 0 and 5: exe+0x2C6B30 puts it on the motion's
// list, which the next motion start empties, L2627). A host's script starts it together with the motion, but the call got here
// ahead of the pose that brings that motion, which then ended it at once: Data Roxas's Keyblades left no ribbon (TODO 1.524).
bool EndsWithMotion(const Event& e) {
    if (!IsBoundStart(e) || e.args[3]) return false;  // args[3]: a motion came after it in the host's frame, so the coming one ends it here
    const std::uintptr_t actor = WorldSyncBoundActor(e.netId, e.instance);
    std::uintptr_t file = 0, rows = 0;
    std::int32_t count = 0;
    if (!actor || !ReadAny(actor + game::kHolderAt, &file) || !file || !ReadAny(file + 8, &count) ||
        !ReadAny(actor + game::kHolderAt + 8, &rows) || !rows)
        return false;
    for (int i = 0; i < count && i < 1024; ++i) {
        const std::uintptr_t row = rows + i * 0x50;
        std::uint16_t id = 0;
        std::uint32_t flags = 0;
        if (!ReadAny(row + 2, &id)) return false;
        if (id == static_cast<std::uint32_t>(e.args[0])) return ReadAny(row + 0x10, &flags) && (flags & 0x21) == 0x21;
    }
    return false;
}
std::uint32_t g_shownMs = 0;  // the host's time our enemies were last shown at (the frame before this one's poses)
// Such an effect waits until the pose of its moment has been shown; the few ms are between one frame's calls and its poses.
bool WaitsForPose(const Event& e, std::uint32_t senderMs, std::uint64_t arrived) {
    return static_cast<std::int32_t>(g_shownMs - senderMs) < 4 && GetTickCount64() - arrived < 500 && EndsWithMotion(e);
}

// The host made a new effect in the place of one whose end still waits here: that end first, or it would end the new one.
void RunHeldEndOf(std::uint32_t key) {
    for (int i = 0; key && i < g_heldCount; ++i) {
        const Event e = g_held[i].e;
        if (e.target != key || KindOf(e.table, e.index) != kEffectEnd || AfterHeldStart(e, i)) continue;
        std::memmove(&g_held[i], &g_held[i + 1], (g_heldCount - i - 1) * sizeof(Held));
        --g_heldCount;
        --i;
        ++g_heldRan;
        Run(e);
    }
}

void Apply(const Event& e, std::uint32_t senderMs) {
    bool vacuum = IsVacuumCall(e.table, e.index);
    if (IsEffectStart(e)) RunHeldEndOf(e.result);
    if (!(e.table == 2 && e.index == 17) && !vacuum && g_heldCount < kHeldMax &&
        (WaitsForBind(e) || WaitsForMode(e) || AfterHeldStart(e, g_heldCount) || WaitsForPlayback(e, GetTickCount64()) ||
         WaitsForPlaces(e, senderMs) || WaitsForPose(e, senderMs, GetTickCount64()))) {
        if (WaitsForMode(e) && g_effectModeHeld++ < 10)
            Log("world mirror: the host's effect start %u/%u waits: our effects are in mode %u, not the field's",
                e.table, e.index, ReadAt<std::uint32_t>(ExeBase() + game::kEffectMode));
        g_held[g_heldCount++] = {e, GetTickCount64(), senderMs};
        ++g_heldEvents;
        return;
    }
    Run(e);
}

void RunHeld() {
    std::uint64_t now = GetTickCount64();
    int kept = 0;
    for (int i = 0; i < g_heldCount; ++i) {
        Held h = g_held[i];
        bool wait = WaitsForBind(h.e) || WaitsForMode(h.e) || AfterHeldStart(h.e, kept) || WaitsForPlayback(h.e, h.arrived) ||
                    WaitsForPlaces(h.e, h.senderMs) || WaitsForPose(h.e, h.senderMs, h.arrived);
        // A room's conveyor call waits longer: the belts' start is one call, and the friend's room can load seconds
        // after the host's (TODO 1.252).
        bool conveyor = h.e.table == 1 && (h.e.index == 158 || h.e.index == 159);
        if (wait && now - h.arrived < (conveyor ? 15000u : 1000u)) {
            g_held[kept++] = h;
            continue;
        }
        if (!wait) ++g_heldRan;
        Run(h.e);  // bound now, or given up on (counted as not ours)
    }
    g_heldCount = kept;
    g_shownMs = AvatarLinkPlaybackSenderMs();  // this frame's poses are shown after this, at this time or a little later
}

// Friend: one state entry, at the host's time our enemies are shown at.
// Friend (TODO 1.322, F1003, L2157): the host sends a changed effect state for 3 frames only (SetState), and an effect
// whose start waits here (for its copy's binding or the effect mode) isn't ours yet: the place a pool's script sets
// right after its start was dropped, and the pool stayed at its file's offset, the room's middle. So its states wait
// behind it, as its ends and pauses do (AfterHeldStart): the latest of each kind, 2 s at most.
struct WaitingState {
    StateEntry e;
    std::uint64_t arrived;
};
WaitingState g_waitingStates[32];
int g_waitingCount = 0;
std::uint32_t g_statesWaited = 0, g_statesLate = 0;

// Our effect for the host's handle (its pair's slot), or -1: none yet, or ours has ended or changed part.
int OurEffect(std::uint32_t host) {
    int i = 0;
    while (i < kEffectSlots && g_effects[i].host != host) ++i;
    if (i == kEffectSlots || !host || !g_effects[i].part || EffectPart(g_effects[i].ours) != g_effects[i].part) return -1;
    if (g_effects[i].held.at && !live::SameEffect(g_effects[i].held)) {  // made again at its address (F1155): counted
        static int logged = 0;
        if (logged++ < 5)
            Log("world mirror: a host state runs on our effect 0x%08X, made again at its address since its start (live: "
                "counted, not refused)", g_effects[i].ours);
        ++g_effectRemade;
        g_effects[i].held = live::TakeEffect(DecodeHandle(g_effects[i].ours));  // counted once per remake
    }
    return i;
}
bool HeldStartFor(std::uint32_t host) {
    for (int i = 0; i < g_heldCount; ++i) {
        Kind k = KindOf(g_held[i].e.table, g_held[i].e.index);
        if ((k == kEffectStart || k == kEffectStartPos) && g_held[i].e.result == host) return true;
    }
    return false;
}
bool WaitBehindStart(const StateEntry& s) {
    if (!s.key || !HeldStartFor(s.key)) return false;
    for (int k = 0; k < g_waitingCount; ++k)
        if (g_waitingStates[k].e.kind == s.kind && g_waitingStates[k].e.key == s.key) {
            g_waitingStates[k].e = s;  // the latest value; the first arrival keeps the 2 s
            return true;
        }
    if (g_waitingCount == 32) return false;
    g_waitingStates[g_waitingCount++] = {s, GetTickCount64()};
    if (g_statesWaited++ < 10)
        Log("world mirror: the host's state %u of its effect %08X waits behind that effect's held start", s.kind, s.key);
    return true;
}

void ApplyState(const StateEntry& s) {
    std::uintptr_t exe = ExeBase();
    __try {
        if (s.kind == kActorRot) {
            std::uintptr_t bound = WorldSyncBoundActor(s.netId, s.instance);
            std::uintptr_t actor = bound ? bound : AtHostAddress(s.netId, s.key);
            if ((!bound && !live::Listed(actor)) || ObjId(actor) != s.objId || !WorldSyncSkipsBrain(actor)) {
                ++g_statesNoActor;
                return;
            }
            float v[4] = {s.v[0], s.v[1], s.v[2], s.v[3]};
            reinterpret_cast<void(__fastcall*)(std::uintptr_t, float*)>(exe + kActorSetXyzRot)(actor, v);
        } else if ((s.kind >= kFxPos && s.kind <= kFxColor) || s.kind == kFxDigit) {
            const int i = OurEffect(s.key);
            if (i < 0) {
                if (!WaitBehindStart(s)) ++g_statesNoEffect;
                return;
            }
            if (s.kind == kFxDigit) {
                const EffectPair& p = g_effects[i];
                NoteDigit(p.ours, p.part, p.by.actor, p.by.id, s.v[0], s.v[1], 1);  // over ours; its twin over the copy
                ++g_statesApplied;
                return;
            }
            if (s.kind == kFxPos) DropDigit(g_effects[i].ours);
            if (s.kind == kFxPos && !g_effects[i].placed) {  // what the bench reads: how long it stood where its file puts it
                g_effects[i].placed = true;
                if (static int logs = 0; logs++ < 150)
                    Log("world mirror: %s: its first place %llu ms after its start here", g_effects[i].what, GetTickCount64() - g_effects[i].started);
            }
            float* field = reinterpret_cast<PFN_FxField>(exe + kFxGetter[s.kind])(DecodeHandle(g_effects[i].ours));
            if (!field) return;
            std::memcpy(field, s.v, sizeof(s.v));
        } else if (s.kind >= kScopeZoom && s.kind <= kScopeTarget) {
            if (!GrabSyncScopeActor()) {  // the scope's camera reads its actor: only while ours runs (grab_sync.cpp)
                g_scopeKept[s.kind - kScopeZoom] = s;
                g_scopeKeptAt[s.kind - kScopeZoom] = GetTickCount64();
                ++g_scopeNoView;
                return;
            }
            const auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 312 + (s.kind - kScopeZoom)));
            std::uint64_t args[16] = {};
            if (s.kind == kScopeTarget) {
                // The host's place in a buffer of ours, passed by a handle the call decodes (as 1/158 in Run).
                static std::uint64_t vec[2];
                static std::uint32_t h = 0;
                const std::uintptr_t p = reinterpret_cast<std::uintptr_t>(vec);
                std::memcpy(vec, s.v, sizeof(vec));
                if (!h || DecodeHandle(h) != p) {
                    h = HandleOf(p);
                    if (!h) h = reinterpret_cast<PFN_Encode>(exe + game::kEncodeHandle)(p);
                    if (h && DecodeHandle(h) != p) h = 0;
                }
                if (!h) {
                    if (g_failed++ < 5) Log("world mirror: the host's scope target not set: no handle for our copy of its place");
                    return;
                }
                args[0] = kTagAddr | h;
            } else {
                std::memcpy(&args[0], s.v, sizeof(args[0]));  // the script's raw value
            }
            if (!fn) {
                ++g_failed;
                return;
            }
            fn(args);
            ++g_scopeStates[s.kind - kScopeZoom];
        } else if (s.kind == kPicPos) {
            ApplyPicPos(s);
            return;
        } else {
            return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_failed++ < 5) Log("world mirror: the host's state %u failed here (exception)", s.kind);
        return;
    }
    ++g_statesApplied;
}

void ApplyPendingStates() {
    std::uint32_t target = AvatarLinkPlaybackSenderMs();
    std::uint64_t now = GetTickCount64();
    // The states that waited behind a held start (RunHeld ran this frame's starts first): ours now, still held, or gone.
    int kept = 0;
    for (int k = 0; k < g_waitingCount; ++k) {
        const WaitingState w = g_waitingStates[k];
        if (OurEffect(w.e.key) >= 0) {
            if (g_statesLate++ < 10)
                Log("world mirror: the host's state %u of its effect %08X ran after its start, %llu ms late", w.e.kind,
                    w.e.key, static_cast<unsigned long long>(now - w.arrived));
            ApplyState(w.e);
        } else if (HeldStartFor(w.e.key) && now - w.arrived < 2000) {
            g_waitingStates[kept++] = w;
        } else {
            ++g_statesNoEffect;
        }
    }
    g_waitingCount = kept;
    while (g_pendingHead != g_pendingTail) {
        const Pending& p = g_pending[g_pendingHead];
        // Not yet: the host's time we show is behind it (half a second at most, should the clocks be off).
        if (static_cast<std::int32_t>(target - p.senderMs) < 0 && now - p.arrived < 500) break;
        ApplyState(p.e);
        g_pendingHead = (g_pendingHead + 1) % 512;
    }
}

// Host: a state call just ran: keep its new value for the next "KH2Y" packets.
void SetState(const StateEntry& s) {
    HostState* slot = nullptr;
    for (HostState& h : g_hostStates)
        if (h.e.kind == s.kind && h.e.key == s.key) slot = &h;
    if (slot && std::memcmp(slot->e.v, s.v, sizeof(s.v)) == 0) return;  // unchanged: its sends go on as they were
    if (!slot) {
        for (int n = 0; n < 128 && !slot; ++n) {  // a free one, else the oldest
            HostState& h = g_hostStates[(g_stateNext + n) % 128];
            if (!h.sendsLeft) slot = &h;
        }
        if (!slot) slot = &g_hostStates[g_stateNext % 128];
        g_stateNext = static_cast<int>((slot - g_hostStates) + 1) % 128;
    }
    slot->e = s;
    slot->sendsLeft = 3;
}

void OnStateCall(int table, int index, const std::uint64_t* args, int argc) {
    if (argc < 2) return;
    StateEntry s{};
    s.kind = StateOf(table, index);
    __try {
        if (s.kind == kActorRot) {
            std::uintptr_t actor = ActorArg(args[0]);
            if (!actor) return;
            if (!WorldSyncShared(actor)) return;  // enemies, field objects, NPCs (1.163)
            s.key = static_cast<std::uint32_t>(actor - ExeBase());
            s.objId = ObjId(actor);
            std::uint16_t instance = 0;
            s.netId = WorldSyncNetIdOf(actor, &instance);
            s.instance = instance;
            std::memcpy(s.v, reinterpret_cast<const void*>(actor + game::kActorRotVec), sizeof(s.v));
        } else {
            std::uint32_t h = static_cast<std::uint32_t>(args[0]);
            int i = 0;
            while (i < kEffectSlots && g_hostEffects[i] != h) ++i;
            if (i == kEffectSlots || !h || EffectPart(h) != g_hostEffectParts[i]) return;  // not an effect we told the friend about
            s.key = h;
            float* field = reinterpret_cast<PFN_FxField>(ExeBase() + kFxGetter[s.kind])(DecodeHandle(h));
            if (!field) return;
            std::memcpy(s.v, field, sizeof(s.v));  // what the call left there (set_dir: the rotation)
            if (s.kind == kFxPos) {
                float step = 0, up = 0;
                int over = 0;
                if (DigitPlace(s.v, &step, &up, &over)) {
                    NoteDigit(h, g_hostEffectParts[i], g_hostEffectBy[i].actor, g_hostEffectBy[i].id, step, up, over);
                    step = std::round(step / kHalfStep) * kHalfStep, up = std::round(up);  // no new packet for a rounding
                    s = {kFxDigit, h, 0, 0, 0, {step, up, 0.0f, 0.0f}};
                } else {
                    DropDigit(h);
                }
                for (HostState& x : g_hostStates)  // the other kind's last value must not come after this one
                    if (x.e.key == h && x.e.kind != s.kind && (x.e.kind == kFxPos || x.e.kind == kFxDigit)) x = {};
            }
            // The place, size, turn and colour its script gives it right at its start go behind that start too: as states they
            // showed a playback delay later, and Sephiroth's pillars and meteors stood in the arena's middle (issue 11, TODO 1.515).
            if (s.kind <= kFxColor && g_mirrorFrame - g_hostEffectAt[i] <= 1 && !(g_hostEffectFirst[i] >> s.kind & 1)) {
                g_hostEffectFirst[i] |= 1 << s.kind;
                Event e{};
                e.id = g_nextId++;
                e.table = static_cast<std::uint8_t>(table);
                e.index = static_cast<std::uint16_t>(index);
                e.argc = 2;
                e.target = h;
                std::memcpy(e.args, s.v, sizeof(s.v));
                Queue(e);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    SetState(s);
}

// Host: the scope view's setters (TODO 1.82 Part 2) by an enemy's, field object's or NPC's script, as states; its
// begin forgets the scope values kept, so the next ones count as changed.
void OnScopeCall(int index, const std::uint64_t* args, int argc) {
    std::uintptr_t by = WorldCensusScriptActor();
    if (!by || !WorldSyncShared(by)) return;
    if (index == 281) {
        for (HostState& h : g_hostStates)
            if (h.e.kind >= kScopeZoom && h.e.kind <= kScopeTarget) h = {};
        return;
    }
    if (argc < 1) return;
    StateEntry s{};
    s.kind = index == 312 ? kScopeZoom : index == 313 ? kScopeCloseup : index == 314 ? kScopeTarget : kPicPos;
    s.key = 1;
    if (index == 314) {  // a script vector: its 16 bytes go, not our game's handle of it
        const std::uintptr_t v = DecodeHandle(static_cast<std::uint32_t>(args[0]));
        std::uint64_t xy = 0, zw = 0;
        if (!v || !ReadAny(v, &xy) || !ReadAny(v + 8, &zw)) return;
        std::memcpy(&s.v[0], &xy, sizeof(xy));
        std::memcpy(&s.v[2], &zw, sizeof(zw));
    } else if (index == 315) {  // (picture, x, y): the host's handle is the key
        s.key = static_cast<std::uint32_t>(args[0]);
        if (!s.key || argc < 3) return;
        std::memcpy(&s.v[0], &args[1], sizeof(args[1]));
        std::memcpy(&s.v[2], &args[2], sizeof(args[2]));
    } else {
        std::memcpy(&s.v[0], &args[0], sizeof(args[0]));
    }
    SetState(s);
}

void SendStates() {
    char buf[sizeof(StatePacket) + kStatePerPacket * sizeof(StateEntry)];
    for (int packet = 0; packet < 2; ++packet) {  // up to 88 a frame, the rest next frame
        int n = 0;
        for (int k = 0; k < 128 && n < kStatePerPacket; ++k) {
            HostState& h = g_hostStates[(g_stateSendFrom + k) % 128];
            if (!h.sendsLeft) continue;
            std::memcpy(buf + sizeof(StatePacket) + n * sizeof(StateEntry), &h.e, sizeof(StateEntry));
            --h.sendsLeft;
            ++n;
        }
        if (!n) return;
        g_stateSendFrom = (g_stateSendFrom + 37) % 128;  // no slot waits behind the others for long
        StatePacket p{kStateMagic, kStateVersion, AvatarLinkBuild(), AvatarLinkNowMs(), static_cast<std::uint8_t>(n)};
        std::memcpy(buf, &p, sizeof(p));
        AvatarLinkSendRaw(buf, static_cast<int>(sizeof(StatePacket) + n * sizeof(StateEntry)));
        g_statesSent += n;
    }
}

// Host: true if this call only repeats the last one of its kind on that actor, sent less than 1 s ago.
// shortcut: keyed by the actor's address, never cleared when it is freed: a new actor at that address within 1 s
// loses its first identical call (review 2026-11-30: mostly leave sequences); key by the object too, or pass whether
// a 1/70-71 call changed its bit, if a run shows a missed one.
bool RepeatedCall(std::uintptr_t actor, int table, int index, const std::uint64_t* args, int argc) {
    std::uint8_t family;
    std::uint32_t argKey = 0;
    std::uint64_t value = argc >= 2 ? args[1] : 0;
    if (table == 6 && (index == 45 || index == 64)) family = 1, value = 0;          // shadow hide / show
    else if (table == 1 && (index == 85 || index == 86)) family = 2, argKey = static_cast<std::uint32_t>(value), value = 0;
    else if (table == 6 && index == 65) family = 3;                                 // scissoring on / off
    else if (table == 1 && index == 1) family = 4;                                  // tilt angle
    // hide / show: Data Roxas's two Keyblades call obj_hide every frame, 10,800 of the 12,894 calls sent in a 90 s
    // run (bench 2026-10-15 00:28)
    else if (table == 1 && (index == 133 || index == 134)) family = 5, value = 0;
    // collision enable / disable / reset, per collision number: Final Xemnas's script disables one about every
    // frame (most of the 11,403 calls sent in a 90 s run of ex400_148, bench 2026-10-15 00:36)
    else if (table == 1 && index >= 52 && index <= 54) family = 6, argKey = static_cast<std::uint32_t>(value), value = 0;
    // the RC stop-all, every frame of a Duel, and its end: one call holds (exe+0x40A920 keeps the reason), so a
    // repeat goes once a second; the end in the family lets a new Duel right after it go at once
    else if (table == 6 && (index == 46 || index == 47)) family = 7;
    // flag set / reset, per bit (exe+0x42F350 / 0x42F390 change one bit by its number, L2180): the MCP fight's 24
    // walls reset bit 8 every frame, ~1,470 calls a second, the flood of TODO 1.351 (F1039)
    else if (table == 1 && (index == 70 || index == 71)) family = 8, argKey = static_cast<std::uint32_t>(value), value = 0;
    // show / hide part, per part: Data Luxord (B_EX150_LV99) re-hides his parts 1-5 every frame, ~300 calls a second
    // (bench luxord_cards 2026-12-01, F1042). Part -1 is every part (L2183): not filtered, its repeat alone would undo
    // the per-part ones
    else if (table == 1 && (index == 108 || index == 109) && static_cast<std::uint32_t>(value) != 0xFFFFFFFF)
        family = 9, argKey = static_cast<std::uint32_t>(value), value = 0;
    else return false;
    std::uint64_t now = GetTickCount64();
    for (Toggle& t : g_toggles) {
        if (t.actor != actor || t.family != family || t.argKey != argKey) continue;
        if (t.index == index && t.value == value && now - t.at < 1000) return true;
        t.index = static_cast<std::uint16_t>(index), t.value = value, t.at = now;
        return false;
    }
    g_toggles[g_toggleNext++ % kToggles] = {actor, family, argKey, static_cast<std::uint16_t>(index), value, now};
    return false;
}

}  // namespace

void WorldMirrorOnStatePacket(const char* buf, int n) {
    if (!g_on || g_host || n < static_cast<int>(sizeof(StatePacket))) return;
    StatePacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.version != kStateVersion || p.build != AvatarLinkBuild()) return;
    if (n != static_cast<int>(sizeof(StatePacket) + p.count * sizeof(StateEntry))) return;
    std::uint64_t now = GetTickCount64();
    for (int i = 0; i < p.count; ++i) {
        Pending& q = g_pending[g_pendingTail];
        q.senderMs = p.senderMs;
        q.arrived = now;
        std::memcpy(&q.e, buf + sizeof(StatePacket) + i * sizeof(StateEntry), sizeof(StateEntry));
        // A digit's step holds at once too: it isn't a place of that moment, and till then it hangs at its boss (TODO 1.496).
        if (q.e.kind == kFxDigit && OurEffect(q.e.key) >= 0) ApplyState(q.e);
        g_pendingTail = (g_pendingTail + 1) % 512;
        if (g_pendingTail == g_pendingHead) g_pendingHead = (g_pendingHead + 1) % 512;  // full: the oldest goes
    }
}

bool WorldMirrorWantsMaker() { return g_on && g_twinEnd && !g_host; }

void WorldMirrorEffectMade(std::uintptr_t holder, std::int32_t entry, std::uintptr_t fx, bool inCall,
                           std::uint32_t maker) {
    if (!g_on || !g_twinEnd || !fx) return;
    for (OwnFx& r : g_ownFx)
        if (r.fx == fx) r = {};  // the game made a new effect at that address: the old one is gone
    const std::uintptr_t actor = holder - game::kHolderAt;
    bool early = false;
    if (g_inRun) {
        g_runActor = actor, g_runEntry = entry;
        return;
    }
    // world sync's own lists (pointer compares) before anything is read through it
    if (g_host ? !WorldSyncNetIdOf(actor, nullptr) : !WorldSyncBoundTo(actor, nullptr)) {
        // Not bound yet: only a script's, on an actor whose starts the host would send (WorldSyncShared, as its sender asks).
        early = !g_host && inCall && g_hideOwnEffects && !WorldSyncBoundEver(actor) && !WorldSyncSkipsBrain(actor) &&
                live::Listed(actor) && WorldSyncShared(actor);
        if (!early) return;
    } else if (!g_host && !WorldSyncSkipsBrain(actor)) {
        return;
    }
    std::uint8_t nth = 0;
    for (const OwnFx& r : g_ownFx)
        if (r.fx && r.actor == actor && r.entry == entry && r.frame == g_mirrorFrame && r.nth >= nth) nth = r.nth + 1;
    const int slot = EffectSlot(g_ownFxNext, [](int i) { return !g_ownFx[i].fx; }, OwnFxGone);
    if (g_ownFx[slot].fx && !OwnFxGone(slot)) ++g_ownFxLost;  // all 256 live: the oldest in turn goes
    g_ownFx[slot] = {fx, actor, entry, g_mirrorFrame, inCall,
                     maker >= game::kEffectCallback && maker < game::kEffectCallbackEnd, nth, early};
}

float* WorldMirrorFxField(int index, std::uintptr_t effect) {
    return effect ? reinterpret_cast<PFN_FxField>(ExeBase() + kFxGetter[StateOf(0, index)])(effect) : nullptr;
}

void WorldMirrorInit(bool host) {
    g_on = true;
    g_host = host;
    g_twinEnd = EnvInt("KH2COOP_TWIN_END", 1) != 0;
    g_testFxMiss = EnvInt("KH2COOP_TEST_FX_MISS", 0);
    g_testOwnFx = EnvInt("KH2COOP_TEST_OWN_FX", 0) == 1;
    g_testMpDriveMiss = EnvInt("KH2COOP_TEST_MPDRIVE_MISS", 0) == 1;
    g_testStageMiss = EnvInt("KH2COOP_TEST_STAGE_MISS", 0) == 1;
    if (g_testStageMiss) Log("world mirror: TEST (KH2COOP_TEST_STAGE_MISS): the host's ship fight stage calls are refused");
    if (g_testMpDriveMiss) Log("world mirror: TEST (KH2COOP_TEST_MPDRIVE_MISS): the host's MP drains on our Sora are dropped");
    if (g_testFxMiss > 0)
        Log("world mirror: TEST (KH2COOP_TEST_FX_MISS=%d): a fake event at every %d-th effect of ours we hold, so the "
            "host's next call on it counts a remake (the call still runs)", g_testFxMiss, g_testFxMiss);
    Log("world mirror: the host's effect ends %s the friend's own ones of them (KH2COOP_TWIN_END on both PCs, TODO "
        "1.295, 1.341)", g_twinEnd ? "also end" : "don't end");
    g_rcZonesFromHost = EnvInt("KH2COOP_RC_ZONES_FROM_HOST", 1) != 0;
    g_hideOwnEffects = EnvInt("KH2COOP_HIDE_OWN_EFFECTS", 1) != 0;
    Log("world mirror (one brain): %s", host ? "host: sending enemies' visible script calls"
                                             : "friend: bound enemies don't think; running the host's calls");
    if (!host)
        Log("world mirror: bound objects' own RC zone calls %s (KH2COOP_RC_ZONES_FROM_HOST, TODO 1.248)",
            g_rcZonesFromHost ? "dropped" : "run as before");
    if (!host)
        Log("world mirror: host-run enemies' own effect starts %s (KH2COOP_HIDE_OWN_EFFECTS, TODO 1.322 rule D)",
            g_hideOwnEffects ? "hidden" : "shown as before");
}

// trap_attack_new / trap_attack_free / trap_attack_strike, for the strikes on the copy.
bool IsAttackCall(int table, int index) { return table == 2 && (index == 10 || index == 13 || index == 17); }

bool WorldMirrorWants(int table, int index) {
    return g_on && g_host && (KindOf(table, index) != kNone || IsAttackCall(table, index) || IsVacuumCall(table, index) ||
                              IsScopeCall(table, index) || IsCameraEye(table, index));
}

bool WorldMirrorIsPrize(int table, int index) {
    const Kind kind = KindOf(table, index);
    return kind == kPrize || kind == kPrizeAt;
}

std::uintptr_t WorldMirrorActorArg(std::uint64_t arg) { return ActorArg(arg); }

// Bench only (debug command 31 'mpdrive', TODO 1.390): 1/353 with factor 1 on our Sora (1) or the friend's Sora copy
// (2), through the call table's entry as a script's call comes (our thunk, its holds, then the game's function).
void WorldMirrorDebugMpDrive(int who) {
    const std::uintptr_t a = who == 2 ? PuppetCloneActor() : ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    const auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapEntry(1, 353));
    const auto real = reinterpret_cast<std::uintptr_t>(WorldCensusTrapReal(1, 353));
    if (!a || !fn) {
        Log("world mirror: debug mpdrive %d: no %s", who, !a ? "such Sora" : "such call");
        return;
    }
    Log("world mirror: debug mpdrive %d: the table's entry is %s, the game's call exe+0x%llX", who,
        reinterpret_cast<std::uintptr_t>(fn) == real ? "the game's own (no thunk)" : "our thunk",
        static_cast<unsigned long long>(real - ExeBase()));
    std::uint64_t args[16] = {};
    args[0] = kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(a);
    const float factor = 1.0f;
    std::uint32_t bits = 0;
    std::memcpy(&bits, &factor, sizeof(bits));
    args[1] = kTagFloat | bits;
    fn(args);
}

void WorldMirrorScopeStarted() {
    const std::uint64_t now = GetTickCount64();
    for (int k = 0; k < 3; ++k) {
        // Within a second: an older one is from before this scope (a ShotReady wait holds the begin 15 frames at most).
        if (g_scopeKeptAt[k] && now - g_scopeKeptAt[k] < 1000) {
            ++g_scopeKeptRun;
            ApplyState(g_scopeKept[k]);
        }
        g_scopeKeptAt[k] = 0;
    }
}

namespace {
// A slot of the game's target pool that is taken: in the pool, on a slot's start, not on the free list.
bool TakenTarget(std::uintptr_t target) {
    std::uintptr_t pool = ExeBase() + game::kTargetPool;
    std::int32_t count = -1;
    if (target < pool || target >= pool + game::kTargetSlots * game::kTargetSize || (target - pool) % game::kTargetSize ||
        !ReadAny(ExeBase() + game::kTargetFreeCount, &count) || count < 0 || count >= game::kTargetSlots)
        return false;
    std::int32_t slot = static_cast<std::int32_t>((target - pool) / game::kTargetSize), listed = 0;
    for (int i = 0; i < count; ++i)
        if (ReadAny(ExeBase() + game::kTargetFreeList + 4 * i, &listed) && listed == slot) return false;
    return true;
}
}  // namespace

namespace {
// The RC row (kind 5 or 14) in group of actor's collision data, or false (F727, L1581).
bool RcRowIn(std::uintptr_t actor, std::uint32_t group, std::uint8_t* kind, std::uint16_t* command) {
    std::uintptr_t data = 0;
    std::int32_t n = 0;
    if (!ReadAny(actor + game::kActorCollision, &data) || !data || !ReadAny(data, &n)) return false;
    for (std::int32_t i = 0; i < n && i < 256; ++i) {
        std::uintptr_t row = data + 0x40 + 0x14 * static_cast<std::uintptr_t>(i);
        std::uint8_t g = 0, k = 0;
        if (!ReadAny(row, &g) || !ReadAny(row + 4, &k)) return false;
        if (g == group && (k == 5 || k == 14)) {
            *kind = k;
            return ReadAny(row + 2, command);
        }
    }
    return false;
}

// Friend (TODO 1.248; DECISIONS: your picks 'General version' 2026-11-18, 'General first' and 'Only groups with an RC'
// 2026-11-19): a bound object whose brain is the host's switches none of its own RC zones. Its own 1/52-54 come from
// threads and callbacks that outlive its brain (Oogie's belts' zone thread turned 576 on every frame from their
// frozen state: F720, F725), while the host's switches of it reach it mirrored, past this hook (WorldCensusTrapReal).
// Only a call of the object on itself (an event's or another actor's call runs), only on a group holding an RC row
// (hit, guard, attack and body rows switch here as before), not while its brain is its own. Unbound: as before.
bool DropsOwnRcZoneCall(int index, const std::uint64_t* args) {
    std::uintptr_t actor = ActorArg(args[0]);
    if (!actor || actor != WorldCensusScriptActor() || !WorldSyncBoundTo(actor, nullptr) || !WorldSyncSkipsBrain(actor))
        return false;
    std::uint32_t group = static_cast<std::uint32_t>(args[1]);
    std::uint8_t kind = 0;
    std::uint16_t command = 0;
    if (!RcRowIn(actor, group, &kind, &command)) return false;
    ++g_ownZonesDropped;
    static const char* logged[32] = {};  // one line per object kind (Model points into the exe's object table)
    const char* model = Model(actor);
    int k = 0;
    while (k < 32 && logged[k] && logged[k] != model) ++k;
    if (k < 32 && !logged[k]) {
        logged[k] = model;
        std::uint32_t on = 0, off = 0;
        ReadAny(actor + game::kActorGroupsOn, &on);
        ReadAny(actor + game::kActorGroupsOff, &off);
        Log("world mirror: our %s's own zone call 1/%d (group %u: RC %u, row kind %u) dropped: its zones are the "
            "host's (bound to host#%u; its groups on 0x%X, off 0x%X) (TODO 1.248)", model, index, group, command, kind,
            WorldSyncBoundTo(actor, nullptr), on, off);
    }
    return true;
}

// Rule D's hidden effects (TODO 1.322): a count per object kind for the stats line, and a research check that the
// first few stay hidden. A check keeps a handle 1 s; the same part is its proof that it is still that effect.
constexpr std::uintptr_t kEffectFade = 0x38, kEffectFadeStep = 0x3C, kPartAlpha = 0x3C;  // L2156
constexpr std::uintptr_t kRecordSound = 0x60, kRecordFlags = 0x70;  // s32 (-1 = none started), u32 (L2501)
constexpr std::uint32_t kSoundPlayed = 0x40;
struct HiddenKind {
    const char* model;  // Model() points into the exe's object table: one pointer per kind
    std::uint32_t n;
};
HiddenKind g_hiddenKinds[16];
std::uint32_t g_ownFxHidden = 0;
struct HiddenCheck {
    std::uint32_t h;
    std::uintptr_t part, holder, record;  // its record there (0 = not found): what the game plays its sound from
    std::uint64_t at;
};
HiddenCheck g_hiddenChecks[4];
int g_hiddenCheckNext = 0;
}  // namespace

// Friend (TODO 1.322 rule D, your pick 'Hide it' 2026-11-29): a host-run enemy's own effect start (its callbacks and
// threads outlive its brain, F994, F995) doubles the host's, which world mirror runs here past this hook. It still
// starts, so its script's handle, polls, moves and kill work as before; WorldMirrorHideEffect hides it after the call.
// Only what the host sends: 1/149 only onto a player. Returns the actor, or 0.
std::uintptr_t WorldMirrorHidesOwnEffect(int table, int index, const std::uint64_t* args) {
    if (!g_on || g_host || !g_hideOwnEffects) return 0;
    Kind kind = KindOf(table, index);
    if (kind != kEffectStart && kind != kEffectStartPos) return 0;
    std::uintptr_t actor = ActorArg(args[0]);
    if (!actor || !WorldSyncSkipsBrain(actor)) return 0;
    if (table == 1 && index == 149) {
        std::uintptr_t other = ActorArg(args[2]), sora = 0;
        ReadAny(ExeBase() + game::kListHead, &sora);
        if (!other || (other != sora && other != PuppetCloneActor())) return 0;
    }
    return actor;
}

// L2156: each frame the effect update multiplies the part's alpha by the fade level while the fade step isn't 0. With
// no fade-out bit a low level never ends it, and the script's own fadeout later starts from it and ends on time.
void WorldMirrorHideEffect(std::uintptr_t actor, std::uint64_t result) {
    const std::uint32_t h = static_cast<std::uint32_t>(result);
    if (!LivePart(h)) return;  // the game made none (its 0), or it ended already: nothing to hide
    const std::uintptr_t fx = DecodeHandle(h);
    __try {
        *reinterpret_cast<volatile float*>(fx + kEffectFade) = 1e-6f;
        *reinterpret_cast<volatile float*>(fx + kEffectFadeStep) = 1e-12f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    ++g_ownFxHidden;
    const char* model = Model(actor);
    int k = 0;
    while (k < 16 && g_hiddenKinds[k].model && g_hiddenKinds[k].model != model) ++k;
    if (k < 16) {
        if (!g_hiddenKinds[k].model)
            Log("world mirror: our %s's own effect start hidden: the host's comes here (TODO 1.322 rule D)", model);
        g_hiddenKinds[k].model = model;
        ++g_hiddenKinds[k].n;
    }
    // Its sound comes from its record, not from the picture: marked as played, so only the host's is heard (L2501).
    std::uintptr_t record = 0;
    std::uint32_t recordFlags = 0;
    const std::uintptr_t holder = actor + game::kHolderAt;
    if (!ReadAny(holder + 0x18, &record) || !live::HolderKeeps(holder, record, fx) ||
        !ReadAny(record + kRecordFlags, &recordFlags))
        record = 0;
    if (record && !g_testOwnFx) *reinterpret_cast<std::uint32_t*>(record + kRecordFlags) = recordFlags | kSoundPlayed;
    if (g_hiddenCheckNext < 4) {
        std::uintptr_t part = 0;
        ReadAny(fx + kEffectPart, &part);
        g_hiddenChecks[g_hiddenCheckNext++] = {h, part, holder, record, GetTickCount64()};
    }
    std::uint32_t flags = 0;
    if (!OwnStartRunsAlone(actor, fx) || g_testOwnFx || !ReadAny(fx + kEffectFlags, &flags) || (flags & 1)) return;
    // Over 1 frame, with no kill, as EndOwnTwin's: its script finds it ended at its next look and makes no attack (one that
    // goes on making them: world_census.cpp's RefusesAttack).
    std::uint64_t args[16] = {kTagAddr | h, kTagFloat | 0x3F800000u, kTagInt};
    const auto end = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(0, 52));
    if (!end) return;
    __try {
        end(args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (g_ownStartsEnded++ < 5)
        Log("world mirror: our %s's own effect goes on after the host's stopped: ended (TODO 1.322)", model);
}

bool WorldMirrorHolds(int table, int index, const std::uint64_t* args) {
    // Either game: a target free (1/132) of what is no taken slot. The game pushes (target - pool) / 0x14 on the free
    // list unchecked: a free of 0, or of a slot freed already, puts a wild number there, and a push past the last
    // slot writes over the list's count; a later trap_target_dup then reads or writes far away. The host's game
    // crashed there (exe+0x3BDA9B) with both Soras using Air Slash on the scaffold, whose script keeps one target
    // variable for both users (bench scaffold, 2026-11-16; L318's crash too). Not run instead.
    if (table == 1 && index == 132 && !TakenTarget(DecodeHandle(static_cast<std::uint32_t>(args[0])))) {
        static std::uint32_t skipped = 0;
        if (skipped++ < 20)
            Log("world mirror: %s's target free of %08X not run: no taken target (the game would break its target "
                "pool; %u so far)", Model(WorldCensusScriptActor()), static_cast<std::uint32_t>(args[0]), skipped);
        return true;
    }
    // Either game (TODO 1.113 option B, your pick 2026-11-06): an effect setter (0/38 to 41 and 67: 4 floats into the
    // effect's part, set_pos = exe+0x41DF80) on an effect whose part is gone writes to null. The friend's crash at
    // exe+0x1A8E67 (F369): Xemnas's loop moved an effect a guard had ended. Not run instead. Only table 0's: 8/2 turns an actor,
    // and Strike Raid's thrown Keyblade was taken for an ended effect and never turned (TODO 1.513).
    if (table == 0 && KindOf(table, index) == kState && !LivePart(static_cast<std::uint32_t>(args[0]))) {
        static std::uint32_t skipped = 0;
        if (skipped++ < 20)
            Log("world mirror: %s's effect call %u/%u not run: its effect is gone (the game would write to null; %u so "
                "far)", Model(WorldCensusScriptActor()), table, index, skipped);
        return true;
    }
    // Either game (TODO 1.82 Part 2): a picture change or place (1/290, 1/315) on no picture. 1/290 writes the layout's
    // +0xE0, +0xE4, +0xEC through its handle with no check (L2163). Not run instead.
    if (table == 1 && (index == 290 || index == 315) && !DecodeHandle(static_cast<std::uint32_t>(args[0]))) {
        static std::uint32_t skipped = 0;
        if (skipped++ < 20)
            Log("world mirror: %s's picture call 1/%d not run: its picture %08X decodes to nothing (%u so far)",
                Model(WorldCensusScriptActor()), index, static_cast<std::uint32_t>(args[0]), skipped);
        return true;
    }
    // Either game: a light call on no light. A light is a fixed slot in the exe; a script variable that holds none
    // decodes to 0 and the game reads 0 + 8 (trap_light_fadeout: exe+0x3F76AA). The friend's game crashed there in
    // Barbossa's fight: its copy of the host's B_CA000 ran its 'killed' part with the light variables only the
    // host's script had filled (your pair run, 2026-11-16). Not run instead.
    if (KindOf(table, index) == kLight && index != 181) {
        std::uintptr_t light = DecodeHandle(static_cast<std::uint32_t>(args[0]));
        if (light <= ExeBase() || light >= ExeBase() + 0x3000000) {
            static std::uint32_t skipped = 0;
            if (skipped++ < 20)
                Log("world mirror: %s's light call %u/%u not run: its light %08X is no light (the game would read "
                    "null; %u so far)", Model(WorldCensusScriptActor()), table, index,
                    static_cast<std::uint32_t>(args[0]), skipped);
            return true;
        }
    }
    // Host (your pick 2026-11-20, general): an information message (4/4) a boss's script shows while running one
    // player's RC goes to that player's game only (Data Luxord's 'Begin Game', 18688, was in both). The friend's RC:
    // sent as usual, not shown here; ours: WorldMirrorOnTrap doesn't send it. Both while the copy follows our Sora
    // through that boss's grab: both players are in it (TODO 1.338 step 3).
    if (g_on && g_host && table == 4 && index == 4) {
        std::uintptr_t by = WorldCensusScriptActor();
        if (by && ReactionSyncRcUser(by) == 2 && !GrabSyncFollows(by)) {
            WorldMirrorOnTrap(table, index, args, 1, 0);
            static std::uint32_t logs = 0;
            if (logs++ < 40)
                Log("world mirror: %s's information %u is for the friend's RC: shown in its game, not ours", Model(by),
                    static_cast<std::uint32_t>(args[0]));
            return true;
        }
    }
    // Host (TODO 1.390, your pick 2026-12-10, L2325, L2326): Sephiroth's MP drain (1/353) on the friend's Sora copy is
    // run in the friend's game on its own Sora, not here: the copy's sheet may be our Sora's (KH2COOP_COPY_SHEET=0).
    // His HP part reaches the friend already (puppet.cpp HookApplyStatDelta).
    if (g_on && g_host && table == 1 && index == 353) {
        const std::uintptr_t who = ActorArg(args[0]);
        if (who && who == PuppetCloneActor()) {
            Event e{};
            e.table = 1;
            e.index = 353;
            e.argc = 1;
            e.args[0] = args[1];
            e.id = g_nextId++;
            Queue(e);
            ++g_sentEvents;
            ++g_mpDrivesSent;
            const std::uintptr_t by = WorldCensusScriptActor();  // none for the test command
            Log("world mirror: %s's MP drain on the friend's Sora copy: sent to its game, not run here (%u so far)",
                by ? Model(by) : "a test command", g_mpDrivesSent);
            return true;
        }
    }
    if (!g_on || g_host) return false;
    if (table == 1 && index >= 52 && index <= 54 && g_rcZonesFromHost && DropsOwnRcZoneCall(index, args)) return true;
    // An information message (4/4) of one we made for a host object: its script runs one step before it's bound, and each
    // of Vexen's Mushroom copies showed the text of before the challenge again (bench 2026-12-25). The host's comes here.
    if (table == 4 && index == 4) {
        const std::uintptr_t by = WorldCensusScriptActor();
        if (by && WorldSyncMadeHere(by)) {
            static std::uint32_t dropped = 0;
            if (dropped++ < 20)
                Log("world mirror: our %s's own information %u dropped: the host's comes here (%u so far)", Model(by),
                    static_cast<std::uint32_t>(args[0]), dropped);
            return true;
        }
    }
    // Our copy of a host enemy making its own scope or picture call (a callback run with its brain off): the host's
    // come through grab sync and world mirror (TODO 1.82 Part 2).
    if ((table == 1 && (index == 283 || index == 290)) || IsScopeCall(table, index)) {
        std::uintptr_t by = WorldCensusScriptActor();
        if (by && WorldSyncSkipsBrain(by)) {
            if (g_ownScopeDropped++ < 20)
                Log("world mirror: our %s's own scope or picture call 1/%d dropped: the host's comes here (%u so far)",
                    Model(by), index, g_ownScopeDropped);
            return true;
        }
    }
    // Our copy of a host enemy still runs some callbacks with its brain off: a line or sound made there would play
    // besides the host's, which comes here for every one (TODO 1.280); a part colour would undo the host's (1.352).
    if (IsVoiceCall(table, index) || (table == 1 && (index == 185 || index == 186))) {
        std::uintptr_t by = ActorArg(args[0]);
        if (!by || !WorldSyncSkipsBrain(by)) {
        if (by && IsVoiceCall(table, index) && !AvatarLinkIsHost() && WorldSyncHostPresent() && Model(by)[0] == 'B' &&
            !WorldSyncBoundEver(by))
            g_earlyLines[g_earlyNext++ % 4] = {by, static_cast<std::uint32_t>(args[1]), static_cast<std::uint16_t>(index), GetTickCount64()};
        return false;
    }
        static std::uint32_t dropped = 0;
        if (dropped++ < 20)
            Log("world mirror: our %s's own voice, sound or part colour call %u/%u dropped: the host's comes here (%u "
                "so far)", Model(by), table, index, dropped);
        return true;
    }
    Kind kind = KindOf(table, index);
    if (kind != kPrize && kind != kPrizeAt) return false;
    // A bound enemy's damage-event threads run with its brain off: the Possessor scattered drive orbs here on the
    // host's hits, besides the host's (sent: OnPacket calls the game's functions directly) (TODO 1.157, F420).
    // Also once killed here, its brain back: its death path's prizes come from the host's (your pick 2026-11-25).
    std::uintptr_t actor = kind == kPrize ? ActorArg(args[0]) : WorldCensusScriptActor();
    if (!actor || (!WorldSyncSkipsBrain(actor) && !WorldSyncBoundEver(actor))) return false;
    static std::uint32_t held = 0;
    if (held++ < 20)
        Log("world mirror: our %s's own prize call %u/%u dropped: its brain is the host's, whose prizes come here (%u "
            "so far)", Model(actor), table, index, held);
    return true;
}

namespace {
// Host: a vacuum call. Sent: create (place x, y, z, speed as float bits), set_pos (x, y, z), set_speed (3 speeds),
// the one-value setters (the value), destroy; target = the vacuum's handle.
void OnVacuumCall(int index, const std::uint64_t* args, int argc, std::uint64_t result) {
    if (argc < 1) return;
    Event e{};
    e.table = 2;
    e.index = static_cast<std::uint16_t>(index);
    auto vec = [&](std::uint64_t handle) {  // a script vector: 4 floats behind a handle
        std::uintptr_t p = DecodeHandle(static_cast<std::uint32_t>(handle));
        if (!p) return false;
        for (int i = 0; i < 3; ++i) {
            std::uint32_t v = 0;
            if (!ReadAny(p + 4 * i, &v)) return false;
            e.args[i] = v;
        }
        return true;
    };
    if (index == 77) {
        e.target = static_cast<std::uint32_t>(result);
        if (!e.target || argc < 2 || !vec(args[0])) return;
        e.args[3] = static_cast<std::uint32_t>(args[1]);
        for (std::uint32_t& h : g_hostVacuums)
            if (h == e.target) h = 0;
        g_hostVacuums[g_hostVacuumNext++ % 16] = e.target;
    } else {
        e.target = static_cast<std::uint32_t>(args[0]);
        int i = 0;
        while (i < 16 && g_hostVacuums[i] != e.target) ++i;
        if (i == 16 || !e.target) return;  // not one we told the friend about
        if (index == 78) g_hostVacuums[i] = 0;
        if (index == 80 && (argc < 2 || !vec(args[1]))) return;
        if (index == 81)
            for (int k = 0; k < 3 && k + 1 < argc; ++k) e.args[k] = static_cast<std::uint32_t>(args[k + 1]);
        if (index == 79 || index >= 82) e.args[0] = argc >= 2 ? static_cast<std::uint32_t>(args[1]) : 0;
    }
    e.argc = 4;
    e.id = g_nextId++;
    Queue(e);
    ++g_sentEvents;
    if (index == 77 && g_vacuumsSent++ < 30) Log("world mirror: a vacuum made here: sent to the friend");
}

void OnAttackCall(int index, const std::uint64_t* args, int argc, std::uint64_t result) {
    if (index == 10) {  // (actor, attack id, combo group, flags) -> the attack
        // An older entry with this value: its attack ended with no 2/13, and a strike would name its owner instead.
        for (HostAttack& h : g_attacks)
            if (result && h.attack == result) h = {}, ++g_attacksStale;
        std::uintptr_t owner = argc >= 4 ? ActorArg(args[0]) : 0;
        if (!owner || !result) return;
        // An attack a host-run enemy's or object's script makes in the friend's name (Sephiroth's blast after a blocked
        // sphere, Data Roxas's stolen Keyblades): the friend's game makes none to claim, so its hits count here.
        if (owner == PuppetCloneActor() && WorldSyncShared(WorldCensusScriptActor()) && !WorldCensusFriendRunsThis())
            MotionMirrorNoteHostOnly(DecodeHandle(static_cast<std::uint32_t>(result)), Model(WorldCensusScriptActor()),
                                     static_cast<int>(args[1]));
        if (!WorldSyncShared(owner)) return;  // enemies, field objects and NPCs only
        std::int32_t pc = -1;
        if (const std::uintptr_t thread = WorldCensusScriptThread()) ReadAny(thread + 8, &pc);
        g_attacks[g_attackNext++ % 32] = {result, owner, args[1], args[2], args[3], pc, live::TakeActor(owner)};
        ++g_attacksMade;
        return;
    }
    int i = 0;
    while (i < 32 && (!g_attacks[i].attack || g_attacks[i].attack != args[0])) ++i;
    if (i == 32) return;
    if (index == 13) {  // trap_attack_free(attack)
        g_attacks[i] = {};
        return;
    }
    // trap_attack_strike(attack, target, ?, ?)
    std::uintptr_t clone = PuppetCloneActor();
    std::uintptr_t target = argc >= 3 ? ActorArg(args[1]) : 0;
    const HostAttack a = g_attacks[i];
    if (!live::Kept(a.held, a.owner, live::kTestStrike)) {  // no enemy to name to the friend, nor to aggro
        g_attacks[i] = {};
        if (g_attacksOwnerGone++ < 20)
            Log("world mirror: a strike with attack %d not sent: the enemy that made it is gone",
                static_cast<std::int32_t>(a.id));
        return;
    }
    if (target && target == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) AggroBossActedOn(a.owner, false, "struck");
    if (!clone || target != clone) return;
    AggroBossActedOn(a.owner, true, "struck");
    Event e{};
    e.table = 2;
    e.index = 17;
    e.target = static_cast<std::uint32_t>(a.owner - ExeBase());
    e.objId = ObjId(a.owner);
    e.netId = WorldSyncNetIdOf(a.owner, &e.instance);
    e.argc = 4;
    e.args[0] = a.id;
    e.args[1] = a.group;
    e.args[2] = a.flags;
    e.args[3] = args[2];
    e.id = g_nextId++;
    Queue(e);
    ++g_sentEvents;
    if (g_strikesSent++ < 60)
        Log("world mirror: %s struck the friend's Sora copy with attack %d: sent to the friend", Model(a.owner),
            static_cast<std::int32_t>(a.id));
    if (argc >= 4 && static_cast<std::int32_t>(args[3]) != 0) {
        static int odd = 0;
        if (odd++ < 5) Log("world mirror: that strike's fourth argument was 0x%llX (not sent)",
                           static_cast<unsigned long long>(args[3]));
    }
}
}  // namespace

// Host, TODO 1.387: the owner, id and pc a live script-made attack was made with (trap_attack_new, kept until its
// trap_attack_free; the script's value is a handle), or false. `attack` is the game's attack object (the hit pass's).
bool WorldMirrorScriptAttack(std::uintptr_t attack, std::uintptr_t* owner, std::int32_t* id, std::int32_t* pc) {
    if (!g_on || !g_host || !attack) return false;
    for (const HostAttack& h : g_attacks)
        if (h.attack && DecodeHandle(static_cast<std::uint32_t>(h.attack)) == attack && live::Kept(h.held, h.owner)) {
            *owner = h.owner;  // only compared by the caller
            *id = static_cast<std::int32_t>(h.id);
            *pc = h.pc;
            return true;
        }
    return false;
}

void WorldMirrorOnTrap(int table, int index, const std::uint64_t* args, int argc, std::uint64_t result) {
    // No argument: only a mission's call or a room's (Pete's curtain, secure mode) is one of ours.
    if (!g_on || !g_host) return;
    if (IsCameraEye(table, index)) {
        OnCameraEye();
        return;
    }
    if (argc < 1 && KindOf(table, index) != kMission && KindOf(table, index) != kRoom) return;
    if (IsAttackCall(table, index)) {
        OnAttackCall(index, args, argc, result);
        return;
    }
    if (IsVacuumCall(table, index)) {
        OnVacuumCall(index, args, argc, result);
        return;
    }
    if (IsScopeCall(table, index)) {
        OnScopeCall(index, args, argc);
        return;
    }
    Kind kind = KindOf(table, index);
    if (kind == kState) {
        OnStateCall(table, index, args, argc);
        return;
    }
    if (kind == kPicture) {  // (picture, group): the host's handle, which the friend pairs with its own
        std::uintptr_t by = WorldCensusScriptActor();
        Event e{};
        e.target = static_cast<std::uint32_t>(args[0]);
        if (!by || !WorldSyncShared(by) || !e.target || argc < 2) return;
        e.table = 1;
        e.index = 290;
        e.argc = 1;
        e.args[0] = args[1];
        e.id = g_nextId++;
        Queue(e);
        ++g_sentEvents;
        if (g_pictureChangesSent++ < 40)
            Log("world mirror: %s's picture change on %08X (group %u) sent to the friend's game", Model(by), e.target,
                static_cast<std::uint32_t>(args[1]));
        return;
    }
    Event e{};
    e.table = static_cast<std::uint8_t>(table);
    e.index = static_cast<std::uint16_t>(index);
    std::uintptr_t sender = 0;
    bool companion = false;
    std::uint64_t boundOn = 0;  // 1/149: 1 = onto our Sora, 2 = onto the friend's copy
    if (kind == kEffectEnd || kind == kEffectCall) {
        std::uint32_t h = static_cast<std::uint32_t>(args[0]);
        if (kind == kEffectEnd) {
            const std::uint64_t given[3] = {args[0], argc > 1 ? args[1] : 0, argc > 2 ? args[2] : 0};
            EndDigitLike(h, index, given);
        }
        int i = 0;
        while (i < kEffectSlots && g_hostEffects[i] != h) ++i;
        // TODO 1.295, 1.341: an end names its effect's owner, PAX entry and age, for the friend's own one of it (its
        // EndOwnTwin); the end of one whose start we never sent (the game made it: a motion's effect trigger) goes
        // for that alone.
        OwnFx* own = kind == kEffectEnd && g_twinEnd && h ? HostOwnFx(h) : nullptr;
        if (i < kEffectSlots && h) {
            // An end runs after the kill cleared the part; another part = the handle went to a new effect (its own
            // end still goes for the friend's own one; the old pair keeps its place for its finishing kill).
            std::uintptr_t part = EffectPart(h);
            if (part != g_hostEffectParts[i] && (kind == kEffectCall || part)) {
                if (!own) return;
            } else {
                if (EndsEffect(table, index)) g_hostEffects[i] = 0;
                e.target = h;
            }
        } else if (!own) {
            return;  // not an effect we told the friend about
        }
        if (own) {
            const std::uint32_t age = g_mirrorFrame - own->frame;
            e.netId = WorldSyncNetIdOf(own->actor, &e.instance);
            e.objId = ObjId(own->actor);
            e.result = static_cast<std::uint32_t>(own->entry & 0xFFFF) | (age > 0xFFFF ? 0xFFFFu : age) << 16;
            e.args[3] = own->nth;  // the call itself has two at most (0/52's length and kill flag)
            if (!e.target && g_ownEndsSent++ < 40)
                Log("world mirror: %s's 0/%d on its effect entry %d (made by %s, %u frames ago, its start not sent) sent "
                    "for the friend's own one", Model(own->actor), index, own->entry, own->script ? "its script" : "the game",
                    age);
            // Only its first end names it: the friend ends its own one once, and a later end (the kill 24 frames
            // after Xaldin's fade) would match the next one it made within the window (bench 2026-12-03).
            *own = {};
        }
    } else if (IsActorKind(kind)) {
        // Room, Light, PrizeAt, Mission: the actor whose script is running (a room's own script and a mission's script
        // run in both games: not sent). SheetRate: the sheet's owner.
        std::uintptr_t actor = 0;
        if (kind == kRoom || kind == kLight || kind == kPrizeAt || kind == kMission) actor = WorldCensusScriptActor();
        else if (kind == kSheetRate) actor = SheetOwner(args[0]);
        else actor = ActorArg(args[0]);
        if (!actor) return;
        if (table == 1 && index == 38 && !ReactionSyncChallenger(actor)) return;  // TODO 1.462
        // Enemies, field objects and NPCs; of a companion only its own scripts' effects (the friend's companions run no
        // script: Donald's spells were missing there, TODO 1.128, F395) and a motion set a script hooks on it (Xemnas's
        // gives Riku his two attacks: a T-pose in the friend's game without it, TODO 1.343).
        companion = (kind == kEffectStart || kind == kEffectStartPos || IsVoiceCall(table, index) || IsMotionHook(table, index)) &&
                         (actor == ReadAt<std::uintptr_t>(ExeBase() + game::kFriendSlots) ||
                          actor == ReadAt<std::uintptr_t>(ExeBase() + game::kFriendSlots + 8));
        if (!WorldSyncShared(actor) && !companion) return;
        if (table == 4 && index == 4 && ReactionSyncRcUser(actor) && GrabSyncFollows(actor)) {  // both (above)
            static std::uint32_t logs = 0;
            if (logs++ < 40)
                Log("grab sync: follower: %s's information %u shown in both games: the copy follows our Sora's grab",
                    Model(actor), static_cast<std::uint32_t>(args[0]));
        } else if (table == 4 && index == 4 && ReactionSyncRcUser(actor) == 1) {  // our RC's information: ours only
            static std::uint32_t logs = 0;
            if (logs++ < 40)
                Log("world mirror: %s's information %u is for our RC: not sent to the friend's game", Model(actor),
                    static_cast<std::uint32_t>(args[0]));
            return;
        }
        if (table == 1 && index == 149) {
            std::uintptr_t other = argc >= 3 ? ActorArg(args[2]) : 0;
            boundOn = !other ? 0 : other == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead) ? 1
                      : other == PuppetCloneActor() ? 2 : 0;
            if (!boundOn) return;  // onto a weapon or another enemy: not sent, as before
        }
        if (kind == kActor && RepeatedCall(actor, table, index, args, argc)) {
            ++g_repeatsSkipped;
            return;
        }
        e.target = static_cast<std::uint32_t>(actor - ExeBase());
        e.objId = ObjId(actor);
        e.netId = WorldSyncNetIdOf(actor, &e.instance);
        sender = actor;
        if (kind == kRoom || kind == kMission) {
            if (table == 6 && (index == 46 || index == 47) && RepeatedCall(actor, table, index, args, argc)) {
                ++g_repeatsSkipped;
                return;
            }
            e.argc = static_cast<std::uint8_t>(argc > 4 ? 4 : argc);
            for (int i = 0; i < e.argc; ++i) e.args[i] = args[i];
            if (table == 6 && index == 46) {
                // The RC's user goes as which player (our Sora 1, the friend's copy 2: a handle of our game means
                // nothing there, as 1/149's); the enemy must be the caller, whose copy the friend's game runs it from.
                std::uintptr_t user = ActorArg(args[0]);
                e.args[0] = !user ? 0 : user == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead) ? 1
                            : user == PuppetCloneActor() ? 2 : 0;
                if (!e.args[0] || argc < 4 || ActorArg(args[3]) != actor) {
                    static int logs = 0;
                    if (logs++ < 20)
                        Log("world mirror: %s's RC stop-all not sent: its user is %s, its enemy %s", Model(actor),
                            e.args[0] ? "a Sora" : user ? Model(user) : "unreadable",
                            argc >= 4 && ActorArg(args[3]) == actor ? "the caller" : "not the caller");
                    return;
                }
                e.args[3] = 0;
            }
            if (table == 6 && g_rcStopLogs++ < 40)
                Log("world mirror: %s's RC stop %s (reason %u%s) sent to the friend's game", Model(actor),
                    index == 46 ? "start" : "end", static_cast<std::uint32_t>(args[index == 46 ? 1 : 0]),
                    index == 46 ? e.args[0] == 1 ? ", user our Sora" : ", user the friend's copy" : "");
            if (table == 1 && index == 158) {  // the vector's 4 floats go, not our game's handle of it
                std::uintptr_t v = DecodeHandle(static_cast<std::uint32_t>(args[0]));
                std::uint64_t xy = 0, zw = 0;
                if (!v || !ReadAny(v, &xy) || !ReadAny(v + 8, &zw)) {
                    if (g_conveyorLogs++ < 40) Log("world mirror: %s's belt conveyor call: its vector unreadable, not sent", Model(actor));
                    return;
                }
                e.argc = 2;
                e.args[0] = xy;
                e.args[1] = zw;
            }
            if (table == 1 && (index == 158 || index == 159) && g_conveyorLogs++ < 40) {
                float f[3] = {};
                std::memcpy(f, e.args, index == 158 ? 12 : 4);
                Log("world mirror: %s's %s (%.2f %.2f %.2f) sent to the friend's game", Model(actor),
                    index == 158 ? "belt conveyor" : "scroll speed", f[0], f[1], f[2]);
            }
        } else if (kind == kPrizeAt) {
            // (place, numbers): the place's 4 floats go with it (a script vector is a handle in our game).
            std::uintptr_t v = DecodeHandle(static_cast<std::uint32_t>(args[0]));
            if (!v || argc < 2) return;
            std::uint32_t f[4];
            for (int i = 0; i < 4; ++i)
                if (!ReadAny(v + 4 * i, &f[i])) return;
            e.argc = 4;
            e.args[0] = f[0] | (static_cast<std::uint64_t>(f[1]) << 32);
            e.args[1] = f[2] | (static_cast<std::uint64_t>(f[3]) << 32);
            e.args[2] = args[1];
            e.args[3] = argc >= 3 ? args[2] : 0;
        } else if (kind == kSheetRate) {
            if (argc < 3) return;
            e.argc = 2;
            e.args[0] = args[1];
            e.args[1] = args[2];
        } else if (kind == kLight) {
            // The light: a fixed slot in the exe (light 0 = exe+0x2AE7B98), the same place in the friend's game.
            std::uintptr_t light = DecodeHandle(static_cast<std::uint32_t>(index == 181 ? result : args[0]));
            if (light <= ExeBase() || light >= ExeBase() + 0x3000000) return;
            e.result = static_cast<std::uint32_t>(light - ExeBase());
            if (index == 181) {
                e.argc = 1;
                e.args[0] = args[0];
            } else {
                e.argc = static_cast<std::uint8_t>(argc - 1 > 4 ? 4 : argc - 1);
                for (int i = 0; i < e.argc; ++i) e.args[i] = args[1 + i];
            }
        } else if (kind == kEffectStartPos) {
            // (actor, id, place, a, b): the place's floats go with it (a script vector is a handle in our game).
            if (argc < 5) return;
            std::uintptr_t v = DecodeHandle(static_cast<std::uint32_t>(args[2]));
            if (!v) return;
            std::uint32_t x = 0, y = 0, z = 0;
            if (!ReadAny(v, &x) || !ReadAny(v + 4, &y) || !ReadAny(v + 8, &z)) return;
            e.argc = 3;
            e.args[0] = static_cast<std::uint32_t>(args[1]) | (static_cast<std::uint64_t>(static_cast<std::uint32_t>(args[3])) << 32);
            e.args[1] = x | (static_cast<std::uint64_t>(y) << 32);
            e.args[2] = z | (static_cast<std::uint64_t>(static_cast<std::uint32_t>(args[4])) << 32);
        }
        if (kind == kEffectStart || kind == kEffectStartPos) {
            e.result = static_cast<std::uint32_t>(result);
            if (e.result) {
                for (std::uint32_t& h : g_hostEffects)
                    if (h == e.result) h = 0;  // a reused handle: its old effect is gone
                int slot = EffectSlot(
                    g_hostEffectNext, [](int i) { return !g_hostEffects[i]; },
                    [](int i) { return EffectPart(g_hostEffects[i]) != g_hostEffectParts[i]; });
                g_hostEffectParts[slot] = EffectPart(e.result);
                g_hostEffects[slot] = e.result;
                g_hostEffectAt[slot] = g_mirrorFrame;
                g_hostEffectFirst[slot] = 0;
                g_hostEffectBy[slot] = index == 87 ? BoundBy{actor, args[1]} : BoundBy{};
                for (HostState& x : g_hostStates)  // the old effect's values: the same one set on this one must be sent
                    if (x.e.key == e.result) x = {};
                // Research: the same alive checks as the friend's, to compare.
                EffectPair& p = g_effects[g_effectNext++ % kEffectSlots];
                p = {e.result, e.result, EffectPart(e.result), GetTickCount64(), 0, {}};
                std::snprintf(p.what, sizeof(p.what), "%s effect %d", Model(actor),
                              static_cast<int>(static_cast<std::uint32_t>(args[1])));
            }
        }
        if (table == 1 && index == 285) {  // its picture's handle: the friend pairs its own with it
            e.result = static_cast<std::uint32_t>(result);
            if (g_picturesSent++ < 40)
                Log("world mirror: %s's picture %u (handle %08X) sent to the friend's game", Model(actor),
                    argc >= 2 ? static_cast<std::uint32_t>(args[1]) : 0, e.result);
        }
    } else {
        return;
    }
    if (kind != kRoom && kind != kLight && kind != kEffectStartPos && kind != kPrizeAt && kind != kSheetRate &&
        kind != kMission) {
        e.argc = static_cast<std::uint8_t>(argc - 1 > 4 ? 4 : argc - 1);
        for (int i = 0; i < e.argc; ++i) e.args[i] = args[1 + i];
        if (boundOn) e.args[1] = boundOn;  // a handle of our game means nothing in the friend's
    }
    if (kind == kPrize || kind == kPrizeAt || kind == kSheetRate || kind == kMission || table == 2) {
        static int logs = 0;
        if (logs++ < 200)
            Log("world mirror: %s's call %u/%u sent to the friend's game (args %llX %llX)", Model(sender), table, index,
                static_cast<unsigned long long>(e.args[0]), static_cast<unsigned long long>(e.args[1]));
    }
    if (IsVoiceCall(table, index)) {
        static std::uint32_t logs = 0;  // their own count: the benches pair these with the friend's 'ran' lines
        if (logs++ < 200)
            Log("world mirror: %s's voice or sound %u/%u (%u) sent to the friend's game", Model(sender), table, index,
                static_cast<std::uint32_t>(args[1]));
    }
    e.id = g_nextId++;
    Queue(e, companion ? 0 : sender);  // a companion gets no world sync number: nothing to wait for
    ++g_sentEvents;
}

namespace {
// Friend (TODO 1.233): the pieces of the room map the host's objects hid or showed (1/36, 1/37). The crate one sees and
// bumps into is such a piece; the object is only its hit body. In a load of ours that comes after the host's, those calls
// find no bound copy and are dropped, and the crates broken before stood there for good. So they are kept for the host's
// room instance, and 1.5 s after a call or a load of ours the pieces that differ are put right, once.
constexpr std::uintptr_t kRoomParts = 0xABCBD8;  // u64: bit n = piece n is shown; every map load sets it anew (L2508)
constexpr std::uint32_t kPartsCheckFrames = 90;  // past the 1 s a call waits for its copy
std::uint64_t g_partsHid = 0, g_partsShown = 0;
std::uint16_t g_partsInstance = 0;
std::uint32_t g_partsDue = 0, g_partsFixed = 0;  // g_mirrorFrame of the next check (0 = none)

void NoteRoomPart(const Event& e) {
    if (e.table != 1 || (e.index != 36 && e.index != 37) || !e.netId) return;  // no number: no room instance either
    const std::uint32_t part = static_cast<std::uint32_t>(e.args[0]);
    if (part > 63) return;
    if (e.instance != g_partsInstance) g_partsHid = g_partsShown = 0, g_partsInstance = e.instance;
    const std::uint64_t bit = 1ull << part;
    (e.index == 36 ? g_partsHid : g_partsShown) |= bit;
    (e.index == 36 ? g_partsShown : g_partsHid) &= ~bit;
    if (!g_partsDue) g_partsDue = g_mirrorFrame + kPartsCheckFrames;
}

void RoomPartsFrame() {
    if (!(g_partsHid | g_partsShown)) return;
    if (ReadExe<std::uint8_t>(game::kInField) == 0) g_partsDue = g_mirrorFrame + kPartsCheckFrames;  // our load
    if (!g_partsDue || g_mirrorFrame < g_partsDue) return;
    // Not beside the host yet, or its data is of another try of the room: later (its next load forgets these).
    if (!WorldSyncHostPresent() || !WorldSyncHostInstanceNow(g_partsInstance)) return;
    g_partsDue = 0;
    bool fixed = false;
    for (std::uint32_t part = 0; part < 64; ++part) {
        const std::uint64_t bit = 1ull << part, now = ReadExe<std::uint64_t>(kRoomParts);
        const bool hide = (g_partsHid & now & bit) != 0;
        if (!hide && !(g_partsShown & ~now & bit)) continue;
        std::uint64_t args[16] = {kTagInt | part};
        const auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, hide ? 36 : 37));
        if (!fn) return;
        __try {  // as every replayed call (Run)
            fn(args);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return;
        }
        fixed = true;
        if (g_partsFixed++ < 40)
            Log("world mirror: room piece %u %s, as in the host's game: its call came before our room was ready (TODO "
                "1.233)", part, hide ? "hidden" : "shown");
    }
    if (fixed) GrabSyncArenaAgain(g_partsInstance);
}
}  // namespace

// The host's room instances count from 0 again in its new run, so an old one's number can come back for another room.
void WorldMirrorOnPeerRestart() { g_partsHid = g_partsShown = 0; }

void WorldMirrorOnPacket(const char* buf, int n) {
    if (!g_on || g_host || n < static_cast<int>(sizeof(Packet))) return;
    Packet p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.version != kVersion || p.build != AvatarLinkBuild()) return;
    if (n != static_cast<int>(sizeof(Packet) + p.count * sizeof(Event))) return;
    for (int i = 0; i < p.count; ++i) {
        Event e;
        std::memcpy(&e, buf + sizeof(Packet) + i * sizeof(Event), sizeof(e));
        NoteRoomPart(e);
        Apply(e, p.senderMs);
    }
}

namespace {
const char* HiddenKindsText() {  // " (B_EX140_LV99 812, ...)" for the stats line
    static char text[400];
    int n = 0;
    text[0] = 0;
    for (int k = 0; k < 16 && g_hiddenKinds[k].model && n < 360; ++k)
        n += std::snprintf(text + n, sizeof(text) - n, "%s%s %u", n ? ", " : " (", g_hiddenKinds[k].model,
                           g_hiddenKinds[k].n);
    if (n && n < 398) text[n] = ')', text[n + 1] = 0;
    return text;
}
}  // namespace

void WorldMirrorFrame() {
    if (!g_on) return;
    ++g_mirrorFrame;
    if (g_host) {
        SendQueued();
        SendStates();
    } else {
        RunHeld();
        ApplyPendingStates();
        PicturesFrame();
        RoomPartsFrame();
    }
    DigitsFrame();
    std::uint64_t now = GetTickCount64();
    // The host's RC stop holds until its end comes (6/47, on the reliable stream): not every stop repeats (M_EX950's 16 is
    // called once, TODO 1.401). With the host gone, or its room loaded again, for 2 s that end may never come: ours ends
    // here as the host's end would (your pick A, TODO 1.47).
    if (!g_host && g_rcStopReason && WorldSyncHostPresent() && WorldSyncHostInstanceNow(g_rcStopInstance)) g_rcStopAt = now;
    if (!g_host && g_rcStopReason && now - g_rcStopAt > 2000) {
        std::uint64_t args[16] = {g_rcStopReason};
        auto end = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(6, 47));
        bool ran = false;
        __try {  // as every replayed call (Run): the game's end walks every actor
            if (end) end(args), ran = true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        Log("world mirror: the host's RC stop %u: the host gone for 2 s: %s", g_rcStopReason,
            ran ? "ended here" : "its end call failed");
        g_rcStopReason = 0;
    }
    // Research: is a started effect still there 1 s and 5 s later (alive = not killed, active = has its part)?
    for (EffectPair& p : g_effects) {
        if (!p.ours || p.checks >= 2 || now - p.started < (p.checks ? 5000u : 1000u)) continue;
        ++p.checks;
        std::uint32_t flags = 0;
        std::uintptr_t part = 0;
        if (std::uintptr_t fx = DecodeHandle(p.ours)) ReadAny(fx + kEffectFlags, &flags), ReadAny(fx + kEffectPart, &part);
        static int logs = 0;
        if (logs++ < 80)
            Log("world mirror: %s %s after %llu s: %s, %s, flags 0x%X", g_host ? "the host's" : "our", p.what,
                static_cast<unsigned long long>((now - p.started) / 1000),
                flags == kFreedFill ? "freed" : (flags & kEffectKilled) ? "killed" : "alive",
                part == p.part ? "same part" : part ? "another part" : "no part", flags);
    }
    // Research (TODO 1.322 rule D): is a hidden effect still hidden 1 s on (its fade level, its part's alpha)?
    for (HiddenCheck& c : g_hiddenChecks) {
        if (!c.h || now - c.at < 1000) continue;
        std::uintptr_t fx = DecodeHandle(c.h), part = 0;
        std::uint32_t flags = 0;
        float fade = 0, alpha = 0;
        const bool same = fx && ReadAny(fx + kEffectFlags, &flags) && flags != kFreedFill &&
                          ReadAny(fx + kEffectPart, &part) && part && part == c.part;
        if (same) ReadAny(fx + kEffectFade, &fade), ReadAny(part + kPartAlpha, &alpha);
        std::int32_t sound = -1;
        std::uint32_t recordFlags = 0;
        const bool kept = live::HolderKeeps(c.holder, c.record, fx) && ReadAny(c.record + kRecordSound, &sound) &&
                          ReadAny(c.record + kRecordFlags, &recordFlags);
        Log("world mirror: a hidden effect 1 s on: %s (fade %g, alpha %g, flags 0x%X); its record %s, sound started %d, "
            "record flags 0x%X", same ? "still playing" : part ? "another part" : "ended", fade, alpha, flags,
            kept ? "kept" : "gone", sound, recordFlags);
        c.h = 0;
    }
    if (now - g_statsTick < 10000) return;
    g_statsTick = now;
    if (g_host) {
        Log("world mirror: script calls sent so far %u (strikes on the copy %u, repeats left out %u, pictures %u, picture "
            "changes %u, lost to a full queue %u), states sent %u, ends of effects whose start wasn't sent %u (records "
            "in use %d of %d, live ones overwritten %u); script attacks made %u (over an ended one's entry %u), strikes "
            "whose maker was gone %u", g_sentEvents, g_strikesSent, g_repeatsSkipped, g_picturesSent,
            g_pictureChangesSent, g_queueOverwritten, g_statesSent, g_ownEndsSent, OwnFxInUse(), kEffectSlots,
            g_ownFxLost, g_attacksMade, g_attacksStale, g_attacksOwnerGone);
        if (g_sentEvents - g_sentAtStats > 3000) {
            int bt = 0, bi = 0;
            for (int t = 0; t < 9; ++t)
                for (int i = 0; i < 512; ++i)
                    if (g_queuedBy[t][i] > g_queuedBy[bt][bi]) bt = t, bi = i;
            Log("world mirror: %u calls in 10 s; the most were %u/%u, %u of them (the last by object 0x%X): a script "
                "repeating it every frame?", g_sentEvents - g_sentAtStats, bt, bi, g_queuedBy[bt][bi], g_queuedObj[bt][bi]);
        }
        g_sentAtStats = g_sentEvents;
        std::memset(g_queuedBy, 0, sizeof(g_queuedBy));
    } else
        Log("world mirror: host calls run %u (%u on our enemy bound to the host's at another address), not for a "
            "bound enemy of ours %u, effect not known %u, our effect already gone %u (ended by itself, finished by the "
            "host's kill %u), made again at its address %u (counted, the calls ran; ours held %u, not held %u), failed "
            "%u; strikes on our Sora "
            "%u (failed %u); vacuums made %u, vacuum calls run %u; states set %u (no effect of ours %u, no actor %u); "
            "held for our copy's binding %u (bound in time %u), states held behind their start %u (run %u); own RC "
            "zone calls dropped %u; own effects hidden %u%s, early ones %u, ended as the host's had stopped %u; twin ends run %u (on our script's own %u), gone already %u, "
            "no record %u, none that age %u, refused %u, born-bit-0 left %u, failed %u; own effect records in use %d "
            "of %d (live ones overwritten %u)",
            g_applied, g_byNumber, g_notOurs, g_noEffect, g_effectGone, g_effectFinished, g_effectRemade, g_fxHeld,
            g_fxNotHeld, g_failed, g_strikes,
            g_strikesFailed,
            g_vacuumsMade, g_vacuumCalls, g_statesApplied, g_statesNoEffect, g_statesNoActor, g_heldEvents, g_heldRan,
            g_statesWaited, g_statesLate, g_ownZonesDropped, g_ownFxHidden, HiddenKindsText(), g_earlyHidden, g_ownStartsEnded,
            g_twinRan, g_twinRanScript,
            g_twinGone, g_twinNoRecord, g_twinFar, g_twinRefused, g_twinLeft, g_twinFailed, OwnFxInUse(),
            kEffectSlots, g_ownFxLost);
    if (!g_host && (g_picPaired || g_scopeStates[0] || g_scopeStates[1] || g_scopeStates[2] || g_scopeNoView ||
                    g_ownScopeDropped || g_picNoPair || g_picPosNoPair))
        Log("world mirror: scope states run: zoom %u, close-up %u, target %u (no scope here %u, %u run at its begin); "
            "pictures paired %u, "
            "changes run %u (not run %u, no pair %u, waited for their layer %u), places set %u (no pair %u), pairs "
            "dropped %u; own scope / picture calls dropped %u",
            g_scopeStates[0], g_scopeStates[1], g_scopeStates[2], g_scopeNoView, g_scopeKeptRun, g_picPaired, g_picChanges,
            g_picNotRun,
            g_picNoPair, g_picWaiting, g_picPos, g_picPosNoPair, g_picDropped, g_ownScopeDropped);
}

}  // namespace kh2coop
