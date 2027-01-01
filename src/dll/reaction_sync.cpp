// Reaction commands for one player at a time, with one brain (TODO 1.62; you, 2026-10-13: "a global function so
// all those reaction commands only focus one character at a time", bosses going for the nearest player).
//
// Each game has one command menu (YS::FIELD_COMMAND exe+0x2A10620), its own player's. A boss offers a reaction
// command with one of two script calls, both into the menu of the player pointer exe+0x2A105D0, whichever Sora the
// boss holds (VERIFIED_OFFSETS 'Data Roxas's Keyblade-steal reaction command'):
//   trap_command_override_top (1/237, exe+0x4300A0): the four top commands (Data Roxas's 'The End' among three '?',
//     Data Saix, B_EX370), called every frame while it lasts;
//   trap_command_override (1/165, exe+0x430010 -> exe+0x3B2850(menu, slot, command, source)): one slot, e.g. the
//     triangle reaction command (Shan-Yu's Takedown 270 in slot 1, Data Xigbar 647, B_EX370 714), called once.
// With two brains each game's boss did that to its own player, so both players got it at once. With one brain only
// the host's boss runs, and its "player" while its script runs is the nearer Sora (aggro.cpp: the host's Sora, or
// the friend's copy in the host's game). The same rule for every boss and both calls:
//   Host:   such a call while the boss's player is the friend's copy is held back (the host's menu doesn't get it)
//           and sent to the friend ("KH2C" offer: the boss's number, the call and its numbers). Only one player gets
//           an offer, the one linked to its source (your pick 2026-10-22, TODO 1.107), whoever its script sees as the
//           player now: the player it holds now (grab_sync.cpp), else the one who used a reaction command on it in
//           the last kFollowFrames (the latest one; Data Xaldin's Jump 647 after that player's Learn 649), else its
//           player. Before, a player it had hooked once in the room got all its offers (two-PC run 2026-10-22: after
//           the friend's Jump, the host's Learn gave the friend the Jump). Exception: Armored Xemnas II's shield-break
//           buildings (F_EH060) keep that rule: the one that carried the host's Sora offered the shield break 646
//           ~5 s later while its "player" was the copy (two-PC run 2026-10-14; whether it still held that Sora then
//           isn't known).
//   Friend: every live offer (one per boss, call and 1/165 slot) goes into our menu every frame (the same call, with
//           our copy of the boss) while the host keeps sending it (1/237 is called every frame, the menu doesn't keep
//           it), and for a moment after. A press names the offer that listed it, which the host counts even after the
//           boss's offer changed, within a round trip + 0.25 s (TODO 1.376).
//   Friend: pressing it carries the command out as usual (exe+0x405440 -> exe+0x3A8B10). Its last step,
//           exe+0x3B5FA0(boss, user, command, target) = script event 0xB to the boss's script, is held back for our
//           brain-off boss and sent to the host instead ("KH2C" use).
//   Host:   exe+0x3B5FA0(boss, the friend's copy, command, target) on its boss, so its script goes on with the copy
//           as the one who used it (once: each use has a number).
//   Friend: a field object's command (model F_...) that the host didn't offer us came from our game's own per-enemy
//           list (VERIFIED_OFFSETS 'Some boss reaction commands come from the game's per-enemy list'). It goes to the
//           host marked as such, like an enemy's below, and the host's object runs it with the copy; grab sync shows
//           it on our Sora (your pick 2026-10-24, TODO 1.49). Before, our object got its own brain back and ran it on
//           our Sora alone (DECISIONS Q8, your pick 2026-10-14, for the TWTNW cylinder jumps F_EH080 612 / F_EH100
//           643), but Armored Xemnas II's buildings (F_EH060 645 / 646) break the host's boss's shield, which then
//           never broke (F324), and an object handed back to the host's brain mid-command left our Sora held (F325).
//           KH2COOP_FIELD_RC_LOCAL=1 brings that back: the object runs its own brain until kOwnQuietFrames after its
//           last 're_<model>' scene (or the press), after kOwnMaxFrames, or when it is no longer bound.
//   Friend: an enemy's command from our game's own per-enemy list (the Blizzard Lord's 506 against his ice breath,
//           Data Xaldin's 649, Data Luxord's 458; each game offers those to its own Sora) goes to the host marked as
//           such (your pick 2026-10-15: 'the friend's offer counts'; before, the host refused it, 'not offered to the
//           friend lately', and the friend's press did nothing).
//   Host:   runs such a use like an offered one. Both players can get these commands: the first press wins while
//           a script holds that player after it (actor +0xD48, the hook thread) and kUseFrames more (your
//           pick 2026-10-24, TODO 1.122: Dark Thorn's Step Vault 148, a press 1.25 s after the friend's ran too, so
//           both Soras did the whole 148 -> 150 -> 151; F330). While a script holds that player, the other's press
//           of any command on that boss is dropped (two-PC run 2026-10-31: the friend's Sparkle Ray had replaced
//           its Snag as its last command, the host's Snag got through and the robot flew off with the host; F414).
//           A command that holds no one works for both players at once (your pick 2026-10-31, TODO 1.142: a Large
//           Body's Guard 35, each Sora's own counter stance; before, the same command within kUseFrames of the
//           other's was dropped too); Data Xaldin's Learn holds no one either (DECISIONS Q8).
//   Host:   a friend's press its Sora's motion offered (+0x18C bit 17, sent in the use) waits up to
//           kTriggerWaitFrames for the copy's same motion to offer it here (WaitForCopyOffer; F415).
//   Host:   an attack can carry its own command (trap_attack_set_rc, 2/51; VERIFIED_OFFSETS lead 'Attacks can carry a
//           reaction command'): the game offers it to its player from its list of attacks (exe+0x407B40), with the
//           attack as the target info's second handle, which the boss's script then reads (trap_attack_rc_receiver,
//           2/52). Data Xigbar's sniper round gets its third command (598, a chain after 491) that way, and the
//           friend's game has no such attack (TODO 1.85). So every frame the host runs the same checks for the copy
//           (OfferAttackCommands) and offers what passes to the friend as a slot 1 offer (1/165's form), and a
//           friend's press runs with our matching attack in the second handle (TODO 1.83: without it his script read
//           nothing and the game faulted at exe+0x432810).
// REACTION_SYNC=0 in kh2coop.ini turns it off (both PCs).

#include <windows.h>

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "aggro.hpp"
#include "avatar_link.hpp"
#include "game.hpp"
#include "common.hpp"
#include "downed.hpp"
#include "grab_sync.hpp"
#include "limit_sync.hpp"
#include "liveness.hpp"
#include "motion_mirror.hpp"
#include "puppet.hpp"
#include "reaction_sync.hpp"
#include "scene_sync.hpp"
#include "spawn_sync.hpp"
#include "world_census.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uint32_t kMagic = 0x4332484B;  // "KH2C" ("KH2R" is avatar_link.cpp's heal packet)
constexpr std::uint16_t kVersion = 8;  // v8: an attack's offer carries its place (at, TODO 1.300); v7: offers numbered per source, an attack's too (165 cmds[3] = 1), an end names its offer; v6: an own-list use whose target info names an attack (cmds[1] = 2); v5: the offer's number (Packet::offer); v4: a use our Sora's motion offered (cmds[3]); v3: a use from the friend's own list (cmds[1]); v2: the call (1/237 or 1/165)
constexpr std::uintptr_t kReactionEvent = 0x3B5FA0;  // (target, user, command, target info): script event 0xB
// The attack list and the checks exe+0x407B40 makes for each attack with a command (see the top of this file).
constexpr std::uintptr_t kCmdEntry = 0x3B68B0;     // (command) -> its table entry: +0xC flags, +0x22 chain command
constexpr std::uintptr_t kCmdUsable = 0x3B6A10;    // (entry, player): the player can use it now
constexpr std::uintptr_t kCollision = 0x3B5650;    // (actor, 1, -1): its first body shape of kind 1
constexpr std::uintptr_t kShapeOf = 0x3C9C00;      // (shape, actor, body shape): the actor's reach shape
constexpr std::uintptr_t kShapesMeet = 0x3C94C0;   // (shape, shape): they overlap
constexpr std::uint8_t kReactionEventBytes[] = {0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x60};
// (trigger, motion step): a motion's trigger; type 0x14 (byte +4) offers command +6 into the player's menu slot 1 and
// sets the player's chain (+0x638) and +0x18C bit 17, whichever actor (step +0x10) plays the motion (F366).
constexpr std::uintptr_t kMotionTrigger = 0x40D810;
constexpr std::uint8_t kMotionTriggerBytes[] = {0x40, 0x53, 0x57, 0x48, 0x83, 0xEC, 0x58};
constexpr std::uint64_t kTagAddr = 0x52444140ull << 32;  // "@ADR"
constexpr std::uint64_t kTagInt = 0x544E4940ull << 32;   // "@INT"
// The time windows below are frames of this game (60 a second) and were each set once on the bench or a run.
// Host: an offer the boss (or an attack) hasn't made for this long in our game is over: its end goes to the friend once,
// reliably, and the friend keeps the offer until then (it flickered off when the friend judged it by its packets).
constexpr std::uint64_t kOfferFrames = 15;
constexpr std::uint64_t kOfferCapFrames = 60;  // friend: an offer with no packet and no end this long is over (logged)
// A friend's press of a boss's offer counts while that offer is up here, or, if the press names that offer's number,
// up to one measured round trip (at most 1 s) + kPressLateFrames after it was last shown here, even after the boss's
// offer changed (the friend's menu showed it until our change or end reached it): your pick 2026-11-05 for 1/237,
// extended 2026-12-07 to older offers and to 1/165 (TODO 1.376). kUseFrames is now only the first-press rule's window.
constexpr std::uint64_t kUseFrames = 60;
constexpr int kLateMaxMs = 1000;
constexpr std::uint64_t kPressLateFrames = 15;  // 0.25 s
constexpr std::uint64_t kUseFramesOnce = 600;  // the same for a one-time offer (1/165)
// shortcut: the friend's press goes reliably but is dropped if still unconfirmed 1 s after it first went, a guess
// that its RC moment is over by then (a press from the friend's own list has no other time check on the host).
// Real state: for a boss's offer, its number, which a press names since TODO 1.376 (d2030f3, the check above); a
// press from the friend's own list still has none. TODO 8.11; lag-sensitive.
constexpr std::uint32_t kUseGiveUpMs = 1000;
// shortcut: after a boss's script makes an RC call (1/237, 1/165) it keeps its target player 1 s, a guess that the
// RC's setup is over by then (host only, no lag in it). Real state: the boss's script holding a player (the hook
// thread, actor +0xD48) or its offer still up. TODO 8.11.
constexpr std::uint64_t kBusyFrames = 60;
// shortcut: whom a follow-up offer goes to (OfferTo, after a grab hold) is guessed from which player used a command on
// that source in the last 5 s, the latest if both did; the friend's use arrives late, so under lag a quick host use
// can win a follow-up that was the friend's. Real state: the player the source's script holds or aims the follow-up
// at. TODO 8.11; lag-sensitive, and 6.3 closed without a bench of a chained RC.
constexpr std::uint64_t kFollowFrames = 300;  // host: an offer this soon after a player's command on its source is theirs
// shortcut: a friend's press of an offer its copy's motion made waits 30 frames for the copy's motion to offer it here
// too; the copy plays the friend's poses after the playback delay plus the network delay, so under lag it may come too
// late and the press runs without it. Real state: the friend's motion and frame sent with the press. TODO 8.11; 6.3.
constexpr std::uint64_t kTriggerWaitFrames = 30;    // host: a press of a motion's offer waits this long for the copy's
// shortcut: the same guess the other way: the copy's offer ended up to 60 frames ago = a late press, run at once.
constexpr std::uint64_t kTriggerRecentFrames = 60;  // and runs at once if the copy's offer of it was this recent
// shortcut: (KH2COOP_FIELD_RC_LOCAL=1 only) the object's RC is guessed over 5 s after its last scene. Real state: the
// object's script back in its idle step (not found yet). TODO 8.11.
constexpr std::uint64_t kOwnQuietFrames = 300;  // friend: own brain until 5 s after the object's last scene
constexpr std::uint64_t kOwnMaxFrames = 1800;   // at most 30 s
// Talk and Examine on an NPC stay in the talker's game (your pick 2026-11-01, TODO 1.163; F174). They never reach the
// reaction event (bench 2026-11-01 15:39): the NPC they name runs its own brain from the press (ReactionSyncOurTalk),
// so its talk motions play, and isn't removed until the Talk's own end (TODO 1.504).
constexpr std::uint32_t kExamineType = 0x1E, kTalkType = 0x1F;  // the command's type: a sign or an NPC, an NPC
// shortcut: after a Talk an NPC may run its own after_talk; 2 s are left for it, not its real end. Upgrade: its script
// back in its idle step, if one is seen cut short.
constexpr std::uint64_t kAfterTalkFrames = 120;

// kLock: the friend's lock-on target. kBook: the book's look on the friend's menu (cmds[0]: 1 on, 0 off; TODO 1.502)
enum Kind : std::uint8_t { kOffer = 1, kUse = 2, kOfferEnd = 3, kLock = 4, kBook = 5 };
#pragma pack(push, 1)
struct Packet {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint8_t kind;
    std::uint32_t seq;
    std::uint16_t netId;     // the host's number for the boss (world_sync.cpp)
    std::uint16_t instance;  // the host's room instance
    std::uint16_t call;      // offer and end: 237 (cmds = the four top commands) or 165 (cmds = slot, command, flag, 1 = an attack's; kStock)
    std::uint16_t cmds[4];   // offer: as above; use: [0] = the command used, [1] = 1 from the friend's own list (2: and its target info names an attack of its game), [3] = 1 its Sora's motion offered it
    std::uint32_t offer;     // offer and end: its number (new when its source starts or changes it); use: the number of the offer that listed the command (0 = none)
    float at[3];             // offer: the place of the attack carrying it (its +0xE4), else 0
};
#pragma pack(pop)

using PFN_Trap = void(__fastcall*)(std::uint64_t* args);
using PFN_ReactionEvent = void(__fastcall*)(std::uintptr_t target, std::uintptr_t user, std::uint32_t command,
                                            void* info);
using PFN_TargetInit = void(__fastcall*)(void* info);
using PFN_TargetSet = void(__fastcall*)(void* info, std::uintptr_t actor, std::uint32_t zero);
using PFN_Encode = std::uint32_t(__fastcall*)(std::uintptr_t);
using PFN_CmdEntry = std::uintptr_t(__fastcall*)(int command);
using PFN_CmdUsable = std::uint8_t(__fastcall*)(std::uintptr_t entry, std::uintptr_t player);
using PFN_Collision = std::uintptr_t(__fastcall*)(std::uintptr_t actor, int kind, int which);
using PFN_ShapeOf = void(__fastcall*)(void* shape, std::uintptr_t actor, std::uintptr_t body);
using PFN_ShapesMeet = std::uint8_t(__fastcall*)(const void* a, const void* b);
PFN_ReactionEvent g_realReactionEvent = nullptr;
using PFN_MotionTrigger = void(__fastcall*)(const std::uint8_t* trigger, std::uintptr_t step);
PFN_MotionTrigger g_realMotionTrigger = nullptr;
std::uint32_t g_copyTriggers = 0;  // reaction offers from the copy's motions kept out of our menu
struct CopyOffer {  // host: the copy's motion's latest reaction offer (HookMotionTrigger), for WaitForCopyOffer
    std::uint16_t cmd;
    std::uint64_t frame;
    std::uint64_t opened;  // the first frame of this run of offers of `cmd` (a trigger offers each frame of its range)
} g_copyOffer{};
std::uint32_t g_triggerWaits = 0, g_triggerTimeouts = 0;

bool g_on = false, g_host = false;
std::uint64_t g_frame = 0;
std::uint32_t g_seq = 0;

// An offer of one source: a boss's call (1/237, or 1/165 and its slot); an attack's offer (OfferAttackCommands) is a
// 1/165 slot 1 one of its boss. Each source has one current offer; Zexion's Turn (1/165 slot 1) and his page (1/237)
// come in the same frame and are two (TODO 1.376: one offer for all renumbered them at each call).
struct Offer {
    std::uint16_t netId, instance, call;
    std::uint16_t cmds[4];   // as in the packet (1/165: slot, command, flag, 1 = an attack's)
    std::uint64_t frame;     // host: when its source last offered it (0: taken by a run); friend: when it last came
    std::uint32_t no;        // its number (host: new when its source starts, changes or takes it again); 0: unused
    std::uint32_t attack;    // host: the attack carrying it (an attack's offer), else 0
    std::uint64_t sent;      // host: its last packet
    std::uint64_t replaced;  // host: the frame its source's next offer replaced it; 0 while current
    bool out;                // host: the friend has it, its end not sent
    bool ended;              // friend: the host sent its end
    float at[3];             // friend: an attack's offer: where the attack is in the host's game (PlaceRcIcon)
    // Friend: we pressed this one-time (1/165) offer. The host takes it at the run, so it is neither put into our menu
    // nor counted as the host's again; a later press is our own list's (the Berserker's claymore: Eclipse 528's first
    // press is a 1/165 offer, the next ones its list's, F783). A new 1/165 call by the host has a new number.
    // The frame of our press, 0 = not pressed. A run gives the host's next call a new number, so the same number still
    // coming a round trip + kPressLateFrames later means our press didn't run: the offer comes back (TODO 1.502).
    // shortcut: a call its script makes only once sends nothing more, so a lost press still loses it. Upgrade: the
    // host's run confirmed back to us. TODO 8.11.
    std::uint64_t used;
};
// Host: the offers of the last seconds, each source's current one among them, so a friend's press that names a
// replaced one still counts (FindOffer); friend: the current offer of each source the host sent.
constexpr int kOffers = 64;
Offer g_offers[kOffers]{};
std::uint32_t g_offerNo = 0;  // host: the last offer number given
std::uint32_t g_lateRuns = 0, g_lateRefused = 0;  // host: presses run on an offer over here, refused as too old
std::uintptr_t g_busy[4] = {};
std::uint64_t g_busyFrame[4] = {};
struct Use {
    std::uint16_t netId, instance, cmd;
    bool pending;
    bool ownList;  // the friend's game offered it from its own per-enemy list, not the host
    std::uint16_t part;  // the boss's part in the friend's target info (+1; 0 = not sent)
    bool trigger;        // the friend's Sora's motion offered it (+0x18C bit 17 at the press)
    std::uint64_t since; // the frame it came
    std::uint32_t offer; // the offer's number the friend's menu showed (0 = none)
    std::uint32_t epoch; // WorldSyncEpoch() as it came: a press by spawn serial is for that room only
    bool namesAttack;    // own list, and the friend's target info named an attack of its game (TODO 1.381)
    std::uint32_t seq;   // its packet's number, the friend's count of what it sends (TODO 1.395: the hit mark)
};
Use g_use{};                 // host: the friend's latest use, run in our next frame
std::uint32_t g_friendRanSeq = 0;  // host: the number of the friend's last use our game ran (ReactionSyncHitMark)
struct Used {  // host: the last use of a command on a boss by each player, for 'the first press wins'
    std::uintptr_t boss;
    std::uint32_t cmd;
    std::uint64_t frame;  // the use, or the last frame a script held that player after it
    std::uint64_t pressed;  // the use's own frame (`frame` moves on while held)
    bool held;            // a script has held that player since (logged once)
};
Used g_hostUsed{}, g_friendUsed{};
void KeepUseWhileHeld(Used& u, std::uintptr_t player, const char* who);
std::uint32_t g_ownListRun = 0, g_firstPressDrops = 0;
std::uint32_t g_heldRepeats = 0, g_heldWaits = 0, g_anewRuns = 0;  // host: the friend's repeats refused while held, waited a frame, offered anew
struct LastOwn {  // host: the friend's last own-list command run (RunUse; the chain rule's 'after the last run')
    std::uint16_t netId, instance;
    std::uint32_t cmd;
    std::uint64_t frame;
};
LastOwn g_lastOwn{};
alignas(16) std::uint32_t g_info[8];  // host: the target info a use passes (its handle is read by the script later)
struct AttackOffer {  // host: the latest attack command offered to the copy (OfferAttackCommands; also in g_offers)
    std::uint16_t netId, instance, cmd;
    std::uint32_t attack;  // its handle
};
AttackOffer g_atk{};
// An attack's command runs for the friend as long as an attack of that boss still carries it and the game would
// still offer it to the copy (your pick 2026-11-17, TODO 1.230, replacing 'taken once' of TODO 1.191): a mash RC
// (Vexen's Struggle 718) counts every press, and a press whose attack is gone runs nothing (the second Urninator).
std::uint32_t g_atkOffers = 0, g_atkLogs = 0, g_atkSecond = 0, g_atkFaults = 0;
std::uint32_t g_held = 0, g_offersSent = 0, g_offersApplied = 0, g_usesSent = 0, g_usesRun = 0, g_usesRefused = 0;
std::uint32_t g_logs = 0, g_hookedLogs = 0;
// Friend: the field object running its own brain for our reaction command, or 0 (only with KH2COOP_FIELD_RC_LOCAL=1).
bool g_fieldLocal = false;
std::uintptr_t g_own = 0;
std::uint64_t g_ownSince = 0, g_ownLast = 0;
char g_ownScene[24] = {};  // "re_" + its model in lower case: the scenes its command plays
struct OurTalk {  // friend: the actor our Sora talks to or examines (TODO 1.504); live::Kept proves it is still that one
    live::Held with;
    bool npc;             // a bound NPC: its own brain runs until kAfterTalkFrames after the Talk
    bool open;            // the game's Talk or Examine task runs: it holds bit 0 of the frozen groups, press to end
    std::uint64_t frame;  // the press, then the Talk's end
} g_talk{};
bool TalkedTo(std::uintptr_t actor) { return g_talk.with.at && live::Kept(g_talk.with, actor); }
std::uint64_t g_statsFrame = 0;

// A script's actor argument as exe+0x4300A0 reads it: a handle to an object whose +4 is the actor's handle.
std::uintptr_t ActorArg(std::uint64_t arg) {
    __try {
        std::uintptr_t x = DecodeHandle(static_cast<std::uint32_t>(arg));
        return x ? DecodeHandle(ReadAt<std::uint32_t>(x + 4)) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

const char* Model(std::uintptr_t a) {
    std::uintptr_t row = 0;  // ReadAny, not a try block: a kept boss may be gone (F335)
    return a && ReadAny(a + game::kObjRow, &row) && row > ExeBase() && row < ExeBase() + 0x3000000
               ? reinterpret_cast<const char*>(row + 8) : "?";
}

// A reaction command's target info for the log (TODO 1.83 / 1.85): {actor handle, part, handle, -1, ?}, each handle
// with the model it names now.
void InfoText(const void* info, char* buf, int len) {
    buf[0] = 0;
    if (!info) return;
    __try {
        const std::uint32_t* v = reinterpret_cast<const std::uint32_t*>(info);
        std::uintptr_t a = DecodeHandle(v[0]), b = DecodeHandle(v[2]);
        std::snprintf(buf, len, "actor %08X (%s), part %u, second %08X (%s), then %08X %08X", v[0], a ? Model(a) : "-",
                      v[1], v[2], b ? Model(b) : "-", v[3], v[4]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::snprintf(buf, len, "unreadable");
    }
}

// The command an offer gives the player (1/165: its second number).
bool Offers(const Offer& o, std::uint16_t cmd) {
    if (o.call == 165) return cmd && o.cmds[1] == cmd;
    for (std::uint16_t c : o.cmds)
        if (c && c == cmd) return true;
    return false;
}

// cmds[3] of a kSoraStocks boss's spending RC. Its button stays up while the friend has a count, as in the one-player game
// (F1761; your word 2026-12-29, TODO 1.517).
constexpr std::uint16_t kStock = 2;

void Send(Kind kind, std::uint16_t netId, std::uint16_t instance, std::uint16_t call, const std::uint16_t* cmds,
          std::uint32_t offer = 0, const float* at = nullptr) {
    Packet p{kMagic, kVersion, AvatarLinkBuild(), kind, ++g_seq, netId, instance, call, {}, offer, {}};
    std::memcpy(p.cmds, cmds, sizeof(p.cmds));
    if (at) std::memcpy(p.at, at, sizeof(p.at));
    if (kind == kLock) return AvatarLinkSendRaw(&p, sizeof(p));  // a state, sent again on a timer: the newest counts
    if (kind == kUse) {  // a press runs once: the reliable channel drops repeats (reordered copies ran it twice)
        AvatarLinkSendReliable(&p, sizeof(p), kUseGiveUpMs);
        return;
    }
    if (kind == kOfferEnd || kind == kBook) return AvatarLinkSendReliable(&p, sizeof(p));
    for (int i = 0; i < 2; ++i) AvatarLinkSendRaw(&p, sizeof(p));  // an offer: twice; the newest counts
}

// One measured round trip in frames (at most kLateMaxMs; that cap while none is measured yet).
std::uint64_t LateFrames() {
    LinkDiag d{};
    AvatarLinkDiag(d);
    int ms = d.rttMs < 0 || d.rttMs > kLateMaxMs ? kLateMaxMs : d.rttMs;
    return static_cast<std::uint64_t>(ms) * 60 / 1000;
}

// Host: the last frame our game showed this offer (0 once a run took it): a 1/237 one while its boss calls it, a 1/165
// slot until its source's next offer, else kUseFramesOnce (the menu keeps it a while).
std::uint64_t ShownUntil(const Offer& o) {
    if (!o.frame) return 0;
    if (o.call != 165) return o.frame;
    return o.replaced ? o.replaced : o.frame + kUseFramesOnce;
}

// The current offer of a source (a boss's call, and its slot for 1/165), or null.
Offer* CurrentOffer(std::uint16_t netId, std::uint16_t instance, std::uint16_t call, std::uint16_t slot) {
    for (Offer& o : g_offers)
        if (o.no && !o.replaced && o.netId == netId && o.instance == instance && o.call == call &&
            (call != 165 || o.cmds[0] == slot))
            return &o;
    return nullptr;
}

Offer* FindOffer(std::uint32_t no) {
    for (Offer& o : g_offers)
        if (no && o.no == no) return &o;
    return nullptr;
}

// An entry for a new offer, cleared: an unused one, or one no press can name now (host: shown here longer ago than a
// round trip + 0.25 s, its end sent; friend: no packet for kUseFramesOnce), else the oldest.
// shortcut: with all 64 in use the oldest is overwritten, and a late press of it is refused as no longer kept (logged).
// Upgrade: a bigger ring, if that line shows up.
Offer* FreeOffer() {
    const std::uint64_t late = LateFrames() + kPressLateFrames;
    Offer* pick = nullptr;
    for (Offer& o : g_offers) {
        if (!o.no || (g_host ? !o.out && g_frame > ShownUntil(o) + late : g_frame - o.frame > kUseFramesOnce)) {
            pick = &o;
            break;
        }
        if (!pick || (pick->out && !o.out) || (pick->out == o.out && o.no < pick->no)) pick = &o;
    }
    *pick = Offer{};
    return pick;
}

// Host: a source offers `cmds` this frame (carried by `attack`, or 0: a script's). A change, a pause over kOfferFrames
// or a run that took it gives a new number; the replaced offer stays in g_offers (TODO 1.376). Sent to the friend when
// new and every 6 frames (`sends` counts them); true when new.
bool NoteOffer(std::uint16_t netId, std::uint16_t instance, std::uint16_t call, const std::uint16_t* cmds,
               std::uint32_t attack, std::uint32_t& sends, const float* at = nullptr) {
    Offer* o = CurrentOffer(netId, instance, call, cmds[0]);
    const bool changed = !o || std::memcmp(o->cmds, cmds, sizeof(o->cmds)) != 0 || o->attack != attack ||
                         g_frame - o->frame > kOfferFrames;
    if (changed) {
        if (o) o->replaced = g_frame, o->out = false;  // the friend's record of this source takes the new one
        o = FreeOffer();
        o->netId = netId, o->instance = instance, o->call = call, o->no = ++g_offerNo, o->attack = attack;
        std::memcpy(o->cmds, cmds, sizeof(o->cmds));
    }
    o->frame = g_frame;
    if (changed || g_frame - o->sent >= 6) {
        Send(kOffer, netId, instance, call, cmds, o->no, at);
        o->out = true;
        o->sent = g_frame;
        ++sends;
    }
    return changed;
}

void NoteBusy(std::uintptr_t boss) {
    int slot = 0;
    for (int i = 0; i < 4; ++i) {
        if (g_busy[i] == boss) {
            slot = i;
            break;
        }
        if (g_busyFrame[i] < g_busyFrame[slot]) slot = i;
    }
    g_busy[slot] = boss;
    g_busyFrame[slot] = g_frame;
}

// ---- The copy's lock-on is the friend's (TODO 1.199, F596) ----
// Every player-class actor's +0xDC8 points at the one lock-on object (game::kPlayerLockOn), so a host script asking
// for the lock-on target of the friend's copy (trap_obj_lockon_target 1/191, trap_btlobj_lockon_target 2/56: both
// answer with the handle of *(actor+0xDC8)+4) got the host player's: the friend's Air Slash, Rising Sun, Air Twister
// ... turned toward the host's target (L344). The friend sends its own lock-on target as the host's number for that
// enemy; the host answers those two calls for the copy with a target info of its own holding it, or an empty one (a
// script then searches from the copy, as it does for a player with no lock-on). KH2COOP_COPY_LOCKON=0: as before.
// Nothing of the game's is kept across frames: the friend's target is a number, looked up at each call.
struct PeerLock {
    std::uint16_t netId, instance, part;  // the host's number of the friend's target, 0 = none
    std::uint32_t seq;
    std::uint64_t frame;  // host: when it last came; friend: when we last sent it
};
PeerLock g_peerLock{};   // host: the friend's lock-on
PeerLock g_ourLock{};    // friend: what we last sent
alignas(16) std::uint32_t g_copyLock[4];  // host: the target info the two calls answer with for the copy
int g_copyLockOn = -1;
std::uint32_t g_lockAsks = 0, g_lockGiven = 0, g_lockLogs = 0, g_lockSends = 0;
constexpr std::uint64_t kLockResendFrames = 30;   // friend: the same lock-on goes again this often (a lost packet)
constexpr std::uint64_t kLockStaleFrames = 180;   // host: none heard for this long = none

bool CopyLockOn() {
    if (g_copyLockOn < 0) {
        g_copyLockOn = EnvInt("KH2COOP_COPY_LOCKON", 1) == 1;
        Log("reaction sync: a script asking for the copy's lock-on target gets %s (KH2COOP_COPY_LOCKON)",
            g_copyLockOn ? "the friend's" : "the host player's, as the game has it");
    }
    return g_copyLockOn == 1;
}

// Friend, each frame: our lock-on target, as the host's number for it (an enemy not bound to a host's = none).
void SendOurLock() {
    std::uint32_t handle = 0, part = 0;
    std::uintptr_t slot = ExeBase() + game::kPlayerLockOn + 4;
    if (!ReadAny(slot, &handle) || !ReadAny(slot + 4, &part)) return;
    std::uintptr_t target = handle ? DecodeHandle(handle) : 0;
    std::uint16_t instance = 0;
    std::uint16_t netId = target ? WorldSyncBoundTo(target, &instance) : std::uint16_t{0};
    if (!netId) instance = 0, part = 0;
    bool changed = netId != g_ourLock.netId || instance != g_ourLock.instance || part != g_ourLock.part;
    if (!changed && g_frame - g_ourLock.frame < kLockResendFrames) return;
    if (changed && g_lockLogs++ < 40)
        Log("reaction sync: our lock-on target is now %s (host#%u, part %u): told to the host",
            netId ? Model(target) : "none", netId, part);
    g_ourLock = {netId, instance, static_cast<std::uint16_t>(part), 0, g_frame};
    std::uint16_t cmds[4] = {static_cast<std::uint16_t>(part)};
    Send(kLock, netId, instance, 0, cmds);
    ++g_lockSends;
}

// Both: a reaction offer from a motion the other player's copy plays (Data Xemnas's skyscraper grab motions 252 / 255
// offer the chain 562-564) went into our player's menu: the host saw the friend's prompts and couldn't use them (your
// dual bench 2026-10-28). The other player's own game offers them to its own Sora, so the copy's stay out of ours.
void __fastcall HookMotionTrigger(const std::uint8_t* trigger, std::uintptr_t step) {
    if (g_on && trigger[4] == 0x14 && CoopActive()) {
        __try {
            std::uintptr_t copy = PuppetCloneActor();
            if (copy && ReadAt<std::uintptr_t>(step + 0x10) == copy) {
                std::uint16_t cmd = *reinterpret_cast<const std::uint16_t*>(trigger + 6);
                bool again = cmd == g_copyOffer.cmd && g_frame - g_copyOffer.frame <= 1;
                g_copyOffer = {cmd, g_frame, again ? g_copyOffer.opened : g_frame};
                if (g_copyTriggers++ < 40)
                    Log("reaction sync: the copy's motion offers command %u: kept out of our menu (the other player's "
                        "game offers it to its Sora)", *reinterpret_cast<const std::uint16_t*>(trigger + 6));
                return;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    g_realMotionTrigger(trigger, step);
}

// EXCEPTION TABLE of 'the first press wins' (the gates: memory 'exceptions-to-general-rules'; DECISIONS Q8). The rule
// drops a player's press on an object while that object's script holds the other player after theirs: right for a
// boss that takes one Sora, wrong for a command each Sora does for itself. A row lets both players use that command
// on that object at once. Nothing else may name an object for this: add a row, with why the rule fails there and
// its TODO number. At 28 rows (10% of the game's ~280 RCs, L2002; your pick 2026-11-21), stop and rethink the rule.
struct BothRc {
    const char* model;  // the object the command is used on, by its model name
    std::uint32_t cmd;  // the command
};
constexpr BothRc kBothRcs[] = {
    {"F_WI360", 364},  // Air Slash off Timeless River's shaking scaffold: each launched Sora slashes itself (TODO 1.212)
    // Final Xemnas's Reversal: each Sora counters the attack aimed at it; the one dropped got hit (TODO 1.242).
    {"B_EX170_LAST", 635},       // the story fight
    {"B_EX170_LAST_LV99", 635},  // the Limit Cut / data one
    // Groundshaker's climb onto its back (Leap, then Leap): each Sora climbs at once (your pick 2026-11-29, TODO 1.338).
    {"B_LK120", 366},
    {"B_LK120", 520},
    // Groundshaker's Leap in its grab's chase: each held Sora leaps the stomp for itself (TODO 1.338 step 3, F1022).
    {"B_LK120", 495},
    // Xaldin's Learn: each Sora earns its own Jumps (kSoraStocks), also while the other's Jump holds it (TODO 1.393).
    {"B_EX130", 649},
    {"B_EX130_LV99", 649},
    // His Jump: both may be in one at once, each from its own count (your pick 2026-12-29, TODO 1.528; before, one at a time).
    // His script runs each on its user's own hook thread (F1218). With one waiting, that one had no Attack either (F1216).
    {"B_EX130", 647},
    {"B_EX130_LV99", 647},
};
bool ForBothPlayers(std::uintptr_t on, std::uint32_t cmd) {
    for (const BothRc& row : kBothRcs)
        if (cmd == row.cmd && !std::strcmp(Model(on), row.model)) return true;
    return false;
}

// EXCEPTION TABLE of 'one player per offer' (TODO 1.107; the gates: memory 'exceptions-to-general-rules';
// docs/DECISIONS.md). A boss whose script keeps one count in a team block (trap_teamwork_alloc) that one RC fills and
// another spends, and offers the spending RC to 'the player' with that count (1/165's 4th argument): with two Soras
// one player's fills went to the other (F1215). A row: each Sora keeps its own count, the block holds their sum (its
// thread offers while that is above 0; its own +1 / -1 per run keep it), and each Sora is offered the spending RC with
// its own count; a spend with none is refused. Nothing else may name a boss for this: add a row, with why and its TODO
// number. At 5 rows, stop and rethink.
struct SoraStockRow {
    const char* model;
    std::uint16_t earn, spend;  // the RC that adds 1, the one that takes 1
    std::int32_t cap;           // each Sora's most
    std::int32_t team;          // its team block's id; the count is the block's int at +4
};
constexpr SoraStockRow kSoraStocks[] = {
    // Xaldin's Learn 649 and Jump 647, both fights (one script: L2285, L2286, F1212; your pick 2026-12-08, TODO 1.393)
    {"B_EX130", 649, 647, 9, 1},
    {"B_EX130_LV99", 649, 647, 9, 1},
};
const SoraStockRow* SoraStockRowOf(std::uintptr_t boss) {
    if (!boss) return nullptr;
    for (const SoraStockRow& row : kSoraStocks)
        if (!std::strcmp(Model(boss), row.model)) return &row;
    return nullptr;
}

// Host: the counts of the one such boss fighting now, kept by its netId and the room epoch, never its address; its
// team block is looked up each time, never kept (the room's teardown frees it, L1577).
struct SoraStock {
    std::uint16_t netId, instance;
    std::uint32_t epoch;
    std::int32_t mine[2];   // [0] our Sora's, [1] the friend's copy's
    std::uint64_t lastRun;  // the frame of the last earn or spend posted to its script
    std::uint32_t fixes, logs;
};
SoraStock g_stock{};

SoraStock* StockOf(std::uintptr_t boss, bool make) {
    std::uint16_t instance = 0;
    const std::uint16_t netId = boss ? WorldSyncNetIdOf(boss, &instance) : 0;
    if (!netId) return nullptr;
    if (g_stock.netId == netId && g_stock.instance == instance && g_stock.epoch == live::RoomEpoch()) return &g_stock;
    if (!make) return nullptr;
    g_stock = {netId, instance, live::RoomEpoch(), {0, 0}, 0, 0, 0};
    return &g_stock;
}

// Host: an earn or spend of a kSoraStocks boss about to be posted to its script by `who` (0 our Sora, 1 the copy).
// False: a spend with none of its own (refused). `post` false: only asks.
bool StockUse(std::uintptr_t boss, std::uint32_t cmd, int who, bool post) {
    const SoraStockRow* row = SoraStockRowOf(boss);
    if (!row || (cmd != row->earn && cmd != row->spend)) return true;
    SoraStock* s = StockOf(boss, true);
    if (!s) return true;  // not tracked by world sync: the game's own single count
    std::int32_t& m = s->mine[who];
    if (cmd == row->spend && m <= 0) return false;
    if (!post) return true;
    m = cmd == row->earn ? (m < row->cap ? m + 1 : m) : m - 1;
    s->lastRun = g_frame;
    if (s->logs++ < 400)
        Log("reaction sync: %s's %s by %s: counts ours %d, the friend's %d (kSoraStocks)", Model(boss),
            cmd == row->earn ? "earn" : "spend", who ? "the friend" : "our Sora", s->mine[0], s->mine[1]);
    return true;
}

// Host, each frame: the block of the boss being counted holds the two counts' sum. Its own +1 / -1 per run keep it,
// so it's written only where it differs two frames after the last run: a Sora already at its cap, or the pair over
// the script's own cap. Never while 0: a run at 0 starts its offering thread. 0 with counts left, two frames after the
// last run: its thread emptied it (its player not Sora, or in Anti Form, L2286).
// shortcut: that empties both Soras' counts, not only the one its player check was about; upgrade if Anti Form or a
// non-Sora player in this fight ever matters.
void SoraStockFrame() {
    if (!g_stock.netId) return;
    const std::uintptr_t boss = WorldSyncHostActor(g_stock.netId, g_stock.instance);
    const SoraStockRow* row = SoraStockRowOf(boss);
    if (!row || g_stock.epoch != live::RoomEpoch()) {
        g_stock = {};
        return;
    }
    if (g_frame - g_stock.lastRun < 2) return;
    const std::uintptr_t block = TeamBlock(row->team);
    std::int32_t real = 0;
    if (!block || !ReadAny(block + 4, &real)) return;
    const std::int32_t sum = g_stock.mine[0] + g_stock.mine[1];
    if (real == sum) return;
    if (real == 0) {
        Log("reaction sync: %s's count went to 0 with ours %d and the friend's %d left: its thread emptied it; both "
            "go to 0", Model(boss), g_stock.mine[0], g_stock.mine[1]);
        g_stock.mine[0] = g_stock.mine[1] = 0;
        return;
    }
    if (!KnownArea(block + 4, 4)) return;  // the table's own block, read just now, and mapped: then written
    *reinterpret_cast<volatile std::int32_t*>(block + 4) = sum;
    if (g_stock.fixes++ < 40)
        Log("reaction sync: %s's count was %d, set to %d (ours %d + the friend's %d; %u so far)", Model(boss), real, sum,
            g_stock.mine[0], g_stock.mine[1], g_stock.fixes);
}

// EXCEPTION TABLE of 'a command on an object the host's game doesn't list runs in the presser's game' (the gates:
// memory 'exceptions-to-general-rules'; docs/DECISIONS.md 'Exceptions to the general rules'). Right for what each
// player does for itself (a chest, a save point, a talk); wrong where the object's script moves what the host's game
// owns. A row sends the friend's press to the host by the object's spawn serial (the same in both games), and the
// host's game runs it with the Sora copy as the user, as for a bound enemy. Nothing else may name an object for this:
// add a row, with why and its TODO number. At 28 rows (10% of the game's ~280 RCs, L2002; your pick 2026-11-21), stop and rethink the rule.
struct HostRc {
    const char* model;
    std::uint32_t cmd;
};
constexpr HostRc kHostRcs[] = {
    // Port Royal's burning barrels (10/03, CA03_MS106): the throw moves the host's mission count and enables its
    // next groups; the host lists a barrel only once thrown, so the friend's own throw ran alone, and world sync
    // parked the barrel in the middle of it (TODO 1.225, F667).
    {"F_CA050", 273},
};
bool HostRunsRc(std::uintptr_t on, std::uint32_t cmd) {
    for (const HostRc& row : kHostRcs)
        if (cmd == row.cmd && !std::strcmp(Model(on), row.model)) return true;
    return false;
}

// EXCEPTION TABLE of 'an RC on an object no game lists as an enemy runs in the presser's game' (the gates: memory
// 'exceptions-to-general-rules'; docs/DECISIONS.md 'Exceptions to the general rules'). These RCs start a challenge both
// players play: held until both pressed one (scene_sync.cpp), then the host's game presses it for real and the friend's
// follows (TODO 1.462, your ask 2026-12-25). Nothing else may name an object for this: add a row, with why and its TODO
// number. At 5 rows, stop and rethink the rule.
struct BothStart {
    const char* model;  // the start of the model's name
    std::uint32_t cmd;
};
constexpr BothStart kBothStarts[] = {
    // Mushroom XIII, 1 to 12: RC 668 starts the challenge in place, with no room change (F1625).
    // The last one (Roxas's) is no challenge: each game runs its own (world_sync.cpp OwnScenery).
    {"M_EX350_0", 668}, {"M_EX350_10", 668}, {"M_EX350_11", 668}, {"M_EX350_12", 668},
};
bool g_bothStarts = true;  // KH2COOP_BOTH_STARTS=0: as before (the forced failure)

// EXCEPTION TABLE of 'the game's script runs as written' (the gates: memory 'exceptions-to-general-rules';
// docs/DECISIONS.md 'Exceptions to the general rules'). A boss whose script cancels its own act (trap_obj_act_clear,
// 1/127) when a player does something the game alone never allows during some acts: in co-op the other player can.
// A row keeps those acts: the boss's act clear is skipped while one of them runs (from its trap_obj_act_start, or a
// trap_obj_act_push of it, to the next act start). Nothing else may name a boss for this: add a row, with why and its
// TODO number. At 5 rows, stop and rethink the rule.
struct KeptActs {
    const char* model;     // the boss, by its model name
    const char* acts[3];   // its acts no act clear may end
};
constexpr KeptActs kKeptActs[] = {
    // Oogie (Christmas Town 0E/09): his script clears his act while anyone is mid belt jump (L1574); alone no belt
    // jump is offered from his fall until he is back in his container (L1573), but the other player's jump can be
    // under way, and he stayed on the far belt for good (TODO 1.247, F717).
    {"B_NM000", {"fall_down", "move_escape", "move_return"}},
};
constexpr int kKeptRows = static_cast<int>(sizeof(kKeptActs) / sizeof(kKeptActs[0]));
// Per row: the boss's latest act and whether it is kept. `actor` is only compared, never read: with `epoch` (the room)
// it proves the act clear is on that same actor (the script hands us the live one).
struct KeptState {
    std::uintptr_t actor;
    std::uint32_t epoch;
    bool on;             // a kept act runs
    char act[17];        // the latest act started (or the kept one queued)
    std::uint32_t skipped;  // clears skipped while this kept act runs
    std::uint32_t logs;     // lines logged in this room (logEpoch)
    std::uint32_t logEpoch;
};
KeptState g_kept[kKeptRows] = {};
constexpr std::uint32_t kKeptLogs = 60;  // per room: a few lines per kept act and per clear that runs

// A script's act name argument (a "@ADR" handle to the name in the script) into out; false if unreadable.
bool ActName(std::uint64_t arg, char (&out)[17]) {
    out[0] = 0;
    if ((arg & 0xFFFFFFFF00000000ull) != kTagAddr) return false;
    std::uintptr_t at = DecodeHandle(static_cast<std::uint32_t>(arg));
    std::uint64_t part[2] = {};
    if (!at || !ReadAny(at, &part[0]) || !ReadAny(at + 8, &part[1])) return false;
    std::memcpy(out, part, 16);
    out[16] = 0;
    return true;
}

// 1/8 and 1/9 on a row's boss: notes whether its act is kept (the call itself runs). 1/127 on it while a kept act runs:
// true, the clear is skipped (TODO 1.247).
bool KeptActCleared(int table, int index, const std::uint64_t* args) {
    if (table != 1 || (index != 8 && index != 9 && index != 127)) return false;
    std::uintptr_t actor = ActorArg(args[0]);
    if (!actor) return false;  // no live actor: the game's own call
    int row = 0;
    while (row < kKeptRows && std::strcmp(Model(actor), kKeptActs[row].model) != 0) ++row;
    if (row == kKeptRows) return false;
    KeptState& k = g_kept[row];
    std::uint32_t epoch = WorldSyncEpoch();
    if (k.logEpoch != epoch) k.logEpoch = epoch, k.logs = 0;
    bool mine = k.actor == actor && k.epoch == epoch;  // k's notes are about this actor, in this room
    const char* model = kKeptActs[row].model;
    if (index == 127) {
        if (!mine || !k.on) {  // the game's own clear: which act it ends (an unlisted one could be the next softlock)
            if (k.logs++ < kKeptLogs)
                Log("reaction sync: %s's act clear runs (its act '%s', not kept)", model, mine ? k.act : "?");
            return false;
        }
        if (k.skipped++ == 0 && k.logs++ < kKeptLogs)
            Log("reaction sync: %s's act clear skipped: its act '%s' is kept (kKeptActs, TODO 1.247)", model, k.act);
        return true;
    }
    char name[17];
    bool kept = false;
    if (ActName(args[1], name))
        for (const char* act : kKeptActs[row].acts)
            if (act && !std::strcmp(name, act)) kept = true;
    if (index == 9 && !kept) return false;  // a push of another act: it runs after the current one, no change yet
    bool was = mine && k.on;
    if (was && !kept && k.logs++ < kKeptLogs)
        Log("reaction sync: %s starts act '%s': %u act clears skipped while '%s' was kept", model, name, k.skipped, k.act);
    if (!was && kept && k.logs++ < kKeptLogs)
        Log("reaction sync: %s %s act '%s': kept from act clears (kKeptActs, TODO 1.247)", model,
            index == 8 ? "starts" : "queues", name);
    if (!was) k.skipped = 0;
    k.on = kept;
    k.actor = actor;
    k.epoch = epoch;
    if (index == 8 || !was) std::memcpy(k.act, name, sizeof(name));  // a queued kept act names it only until one starts
    return false;
}

// Friend: when we last sent an RC use of ours to the host (GetTickCount64). In one-player play the press puts the
// user into its RC in that frame and nothing can hit it after; here the host's game learns of the press a moment
// later, and its enemy, or our own copy of it, can still land a hit in between (Storm Rider's pass 35 to 85 ms
// after the Slide press: its knock-back's landing then took over the Vertigo Toss, F871).
std::uint64_t g_ourUseMs = 0;
// shortcut: any hit by that NPC in this second counts as its answer (measured: 0.2 s, F1560); take the hit its RC's own
// script makes if another hit is ever let through.
constexpr std::uint64_t kAnswerMs = 1000;
constexpr std::uint64_t kOurUseWaitMs = 400;  // the press, the way to the host, its hit's way back, the playback delay
// Our mash (TODO 1.395, your pick 2026-12-08): presses of one command, each within kOurUseWaitMs of the last, count as
// one press for the host's hit mark; its first press's packet number.
std::uint32_t g_mashSeq = 0;
std::uint16_t g_mashCmd = 0;
std::uint16_t g_ourUseNet = 0, g_ourUseInst = 0;  // whose RC it was: the host's number, not our pointer

// Friend: a use of ours just went to the host (Send set g_seq to its number).
void NoteOurUse(std::uint32_t command, std::uint16_t netId, std::uint16_t instance) {
    const std::uint64_t now = GetTickCount64();
    if (command != g_mashCmd || now - g_ourUseMs >= kOurUseWaitMs) {
        g_mashSeq = g_seq;
        g_mashCmd = static_cast<std::uint16_t>(command);
    }
    g_ourUseMs = now;
    g_ourUseNet = netId;
    g_ourUseInst = instance;
}

std::uintptr_t NextAttack(std::uintptr_t a);  // below
int BookOwner(std::uintptr_t boss);           // below

// Friend: our brain-off boss would tell its (stopped) script that we used its reaction command: the host's does it.
void __fastcall HookReactionEvent(std::uintptr_t target, std::uintptr_t user, std::uint32_t command, void* info) {
    GrabSyncOnRcUsed(target, user, command);  // the camera at every RC use (a log only)
    if (g_on && !g_host && target && user && user == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead) &&
        WorldSyncSkipsBrain(target)) {
        std::uint16_t instance = 0;
        std::uint16_t netId = WorldSyncBoundTo(target, &instance);
        const char* model = Model(target);
        // The host's offer of this boss that lists the command, the newest if two do (Zexion's Turn and page): its
        // number goes with the press, which the host counts by that offer (TODO 1.376).
        Offer* from = nullptr;
        for (Offer& o : g_offers)
            if (o.no && o.netId == netId && !o.used && g_frame - o.frame <= kUseFramesOnce &&
                Offers(o, static_cast<std::uint16_t>(command)) && (!from || o.no > from->no))
                from = &o;
        const bool hostOffered = from != nullptr;
        if (netId && !hostOffered && g_fieldLocal && model[0] == 'F' && model[1] == '_') {
            g_own = target;
            g_ownSince = g_ownLast = g_frame;
            strcpy_s(g_ownScene, "re_");
            for (int i = 0; model[i] && i < 20; ++i)
                g_ownScene[3 + i] = static_cast<char>(std::tolower(static_cast<unsigned char>(model[i]))),
                g_ownScene[4 + i] = 0;
            Log("reaction sync: we used command %u of our %s (bound to host#%u), not offered by the host: our %s runs "
                "its own brain for it (one player at a time doesn't apply to moves)", command, model, netId, model);
            g_realReactionEvent(target, user, command, info);
            return;
        }
        if (netId) {
            // Every press goes to the host, repeats too: the host refuses a repeat only while a script holds our copy
            // after its last run (RunUse; your pick 2026-12-07 'Unless held', TODO 1.380).
            // The target info (exe+0x3BEE60: {handle, part, handle, -1}) names the boss's part that offered it. A
            // command the per-enemy list took from an object the boss carries (part command 0x83 -> boss+0x9F0, e.g.
            // Data Xigbar's 492 against his bouncing shot) needs that part in the host's run too (TODO 1.83: with
            // part 0 his script's handle named nothing and the host's game faulted at exe+0x432810).
            std::uint32_t part = 0, second = 0;
            if (info) {
                ReadAny(reinterpret_cast<std::uintptr_t>(info) + 4, &part);
                ReadAny(reinterpret_cast<std::uintptr_t>(info) + 8, &second);
            }
            // Our own list's offer of an attack's command (exe+0x407B40) names that attack as the second handle; the
            // host's run needs a live attack of its own that carries it (TODO 1.381: Data Xigbar's 492 on a shot only
            // our game had made faulted there at exe+0x432810, F1175). Only an attack in our game's list counts.
            bool namesAttack = false;
            std::uintptr_t named = hostOffered ? 0 : DecodeHandle(second);
            for (std::uintptr_t a = named ? NextAttack(0) : 0; a && !namesAttack; a = NextAttack(a))
                namesAttack = a == named;
            static int misses = 0;
            if (named && !namesAttack && misses++ < 20)  // sent as before: the host's run may lack its attack
                Log("reaction sync: our command %u's target info names %08X, not an attack in our list: sent as our "
                    "own list's (TODO 1.381)", command, second);
            std::uint16_t cmds[4] = {static_cast<std::uint16_t>(command),
                                     static_cast<std::uint16_t>(hostOffered ? 0 : namesAttack ? 2 : 1),
                                     static_cast<std::uint16_t>(part < 0xFFFF ? part + 1 : 0),
                                     static_cast<std::uint16_t>((ReadAt<std::uint32_t>(user + 0x18C) >> 17) & 1)};
            char text[200];
            InfoText(info, text, sizeof(text));
            Log("reaction sync: our target info for command %u: %s", command, text);
            Send(kUse, netId, instance, 0, cmds, hostOffered ? from->no : 0);
            NoteOurUse(command, netId, instance);
            if (hostOffered && from->call == 165 && !from->cmds[3]) from->used = g_frame;  // a script's, not an attack's
            ++g_usesSent;
            Log("reaction sync: we used command %u of our %s (bound to host#%u)%s: sent to the host, whose boss "
                "goes on with it", command, Model(target), netId,
                hostOffered   ? ""
                : namesAttack ? ", from our game's own list (its target info names our attack)"
                              : ", from our game's own list");
            return;
        }
    }
    if (g_on && !g_host && target && user && user == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead) &&
        !WorldSyncSkipsBrain(target) && HostRunsRc(target, command) && WorldSyncHostPresent()) {
        // Must exist: the host's game in our room (HostPresent), and there an actor of this serial and model: the
        // host's side looks it up when it runs the press, and answers nothing if it is gone (RunUse).
        std::uint16_t serial = WorldSyncSpawnSerial(target);
        if (serial) {
            // A repeat goes too, here and in the bound branch above (ours is bound half a round trip after the host
            // lists it): the host knows both as the same actor and refuses a repeat while its script holds our copy.
            std::uint32_t part = 0;
            if (info) ReadAny(reinterpret_cast<std::uintptr_t>(info) + 4, &part);
            std::uint16_t cmds[4] = {static_cast<std::uint16_t>(command), 1,
                                     static_cast<std::uint16_t>(part < 0xFFFF ? part + 1 : 0),
                                     static_cast<std::uint16_t>((ReadAt<std::uint32_t>(user + 0x18C) >> 17) & 1)};
            Send(kUse, 0, serial, 0, cmds, 0);  // netId 0: `instance` is the spawn serial
            NoteOurUse(command, 0, 0);
            ++g_usesSent;
            Log("reaction sync: we used command %u of our %s (serial %u, not one the host's game lists): sent to the "
                "host by its serial; its game runs it (kHostRcs), ours doesn't", command, Model(target), serial);
            return;
        }
        Log("reaction sync: our %s has no spawn serial: command %u runs in our game only", Model(target), command);
    }
    if (g_on && g_host && target && user && user == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) {
        // Our player's press: dropped while a script holds the friend after its command on this boss (first press
        // wins; F414). A command that holds no one (a Large Body's Guard) works for both at once (TODO 1.142).
        // Checked now too: the friend's press may have run earlier in this same frame (Data Luxord's 458 by both,
        // 1 ms apart: both card games ran, run 2026-11-19).
        KeepUseWhileHeld(g_friendUsed, PuppetCloneActor(), "the friend's");
        if (g_friendUsed.boss == target && g_friendUsed.held && g_frame - g_friendUsed.frame <= kUseFrames &&
            !ForBothPlayers(target, static_cast<std::uint32_t>(command)) && BookOwner(target) != 1) {
            ++g_firstPressDrops;
            Log("reaction sync: our command %u on %s dropped: a script holds the friend after its command %u on it",
                command, Model(target), g_friendUsed.cmd);
            return;
        }
        // A kSoraStocks spend with none of our own: not posted (its script would take one of the friend's, TODO 1.393).
        if (!StockUse(target, static_cast<std::uint32_t>(command), 0, true)) {
            ++g_firstPressDrops;
            Log("reaction sync: our command %u on %s dropped: our own count is 0 (kSoraStocks)", command, Model(target));
            return;
        }
        g_hostUsed = {target, command, g_frame, g_frame};
        GrabSyncLeadAgain(target, command);  // a kBothGrabs RC that starts its grab again (TODO 1.338)
        AggroBossActedOn(target, false, "took our command");  // the mirror of the friend's (TODO 1.156)
        char text[200];
        InfoText(info, text, sizeof(text));
        Log("reaction sync: our own command %u on %s: target info %s", command, Model(target), text);
        SceneSyncBothStarted(target, command);
    }
    g_realReactionEvent(target, user, command, info);
}

// The next attack in the game's list after `a` (0: the first), as exe+0x3CFE90 walks it: by the handle at +0xC4, only
// those with +8 bit 8.
std::uintptr_t NextAttack(std::uintptr_t a) {
    for (int n = 0; n < 1024; ++n) {
        a = a ? DecodeHandle(ReadAt<std::uint32_t>(a + game::kAttackNext)) : ReadAt<std::uintptr_t>(ExeBase() + game::kAttackList);
        if (!a || ((ReadAt<std::uint32_t>(a + 8) >> 8) & 1)) return a;
    }
    return 0;
}

// Why the game would not offer this attack's command to `player` (exe+0x407B40's checks, with `me` the player's reach
// shape): 0 = it would.
enum AttackCheck { kAtkOffered = 0, kAtkNoEntry, kAtkMode, kAtkChain, kAtkUnusable, kAtkReach };
const char* const kAtkCheckNames[] = {"offered", "no table entry", "not in this mode", "chain window closed",
                                      "not usable now", "out of reach"};
int CheckAttack(std::uintptr_t attack, std::uint32_t cmd, std::uintptr_t player, const void* me) {
    std::uintptr_t entry = reinterpret_cast<PFN_CmdEntry>(ExeBase() + kCmdEntry)(static_cast<int>(cmd));
    if (!entry) return kAtkNoEntry;
    std::uint32_t flags = ReadAt<std::uint32_t>(entry + 0xC);
    if (ReadAt<std::uint32_t>(ExeBase() + game::kBattle) && !(flags & 0x10)) return kAtkMode;
    if ((flags & 0x40) && (!((ReadAt<std::uint32_t>(player + 0x18C) >> 21) & 1) ||
                           ReadAt<std::uint32_t>(player + 0x638) != ReadAt<std::uint16_t>(entry + 0x22)))
        return kAtkChain;  // a chain: the player's window must be open for the command it follows
    if (!reinterpret_cast<PFN_CmdUsable>(ExeBase() + kCmdUsable)(entry, player)) return kAtkUnusable;
    // The attack's shape as exe+0x3C9B60 makes it: {kind 0, radius, height, -, no body, place}, the place being
    // the attack's +0xE4 plus its offset +0x128 (trap_attack_set_reaction_offset).
    alignas(16) std::uint32_t shape[12] = {};
    shape[1] = ReadAt<std::uint32_t>(attack + 0x120);
    shape[2] = ReadAt<std::uint32_t>(attack + 0x124);
    float* at = reinterpret_cast<float*>(&shape[6]);
    for (int i = 0; i < 4; ++i) at[i] = ReadAt<float>(attack + 0xE4 + 4 * i) + ReadAt<float>(attack + 0x128 + 4 * i);
    return reinterpret_cast<PFN_ShapesMeet>(ExeBase() + kShapesMeet)(shape, me) ? kAtkOffered : kAtkReach;
}

// Host, every frame: the first attack of a boss world sync tracks whose command the game would offer the copy now goes
// to the friend as a slot 1 offer, every 6 frames while it lasts (see the top of this file). The first attack with a
// command is logged whenever its check result changes, to see why one isn't offered.
std::uint32_t g_atkWatch = 0;
int g_atkWatchCheck = -1;
void OfferAttackCommands() {
    std::uintptr_t copy = PuppetCloneActor();
    if (!copy) return;
    __try {
        std::uintptr_t body = reinterpret_cast<PFN_Collision>(ExeBase() + kCollision)(copy, 1, -1);
        if (!body) return;
        alignas(16) std::uint32_t me[16] = {};
        reinterpret_cast<PFN_ShapeOf>(ExeBase() + kShapeOf)(me, copy, body);
        auto encode = reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle);
        bool watched = false;
        for (std::uintptr_t a = NextAttack(0); a; a = NextAttack(a)) {
            std::uint32_t cmd = ReadAt<std::uint32_t>(a + 0x11C);
            if (!cmd || cmd > 0xFFFF) continue;
            std::uintptr_t owner = DecodeHandle(ReadAt<std::uint32_t>(a + 0x118));
            std::uint16_t instance = 0;
            std::uint16_t netId = owner ? WorldSyncNetIdOf(owner, &instance) : 0;
            if (!netId) continue;
            std::uint32_t handle = encode(a);
            int check = CheckAttack(a, cmd, copy, me);
            if (!watched) {
                watched = true;
                if ((handle != g_atkWatch || check != g_atkWatchCheck) && g_atkLogs < 80) {
                    ++g_atkLogs;
                    Log("reaction sync: %s's attack %08X carries command %u: for the friend's copy %s (copy chain %u, "
                        "window %u)", Model(owner), handle, cmd, kAtkCheckNames[check],
                        ReadAt<std::uint32_t>(copy + 0x638), (ReadAt<std::uint32_t>(copy + 0x18C) >> 21) & 1);
                }
                g_atkWatch = handle;
                g_atkWatchCheck = check;
            }
            if (check != kAtkOffered) continue;
            // Slot 1, command, flag 1, and 1: an attack's (the friend keeps it only while we send it, not through our
            // grab of its Sora as a script's 1/165, TODO 1.337).
            std::uint16_t cmds[4] = {1, static_cast<std::uint16_t>(cmd), 1, 1};
            bool changed = NoteOffer(netId, instance, 165, cmds, handle, g_atkOffers, reinterpret_cast<const float*>(a + 0xE4));
            g_atk = {netId, instance, static_cast<std::uint16_t>(cmd), handle};
            if (changed && g_atkLogs < 80) {
                ++g_atkLogs;
                Log("reaction sync: %s's attack %08X offers command %u to the friend's copy: sent to the friend (as a "
                    "slot 1 offer, #%u)", Model(owner), handle, cmd, g_offerNo);
            }
            return;  // one at a time: slot 1 takes one command
        }
        if (!watched) g_atkWatch = 0, g_atkWatchCheck = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_atkFaults++ == 0) Log("reaction sync: checking the attacks' commands for the copy failed (exception)");
    }
}

// Friend: an RC carried by an attack shows its button on that attack (exe+0x3BE0F0 reads the target info's second handle);
// our info names only the boss, as our game has no such attack, so the button went to the boss (Vexen's Struggle on our
// frozen Sora, TODO 1.300). After the menu's own step the icon goes to the place the host sent with the offer. The icon is
// read from the menu each frame and checked by its class: the RC step (exe+0x408520) can end early and leave an old one.
constexpr std::uint32_t kLockOnIcon = 0x5B24F8;  // dk::LockOn's class table; slot +0x30 sets its place
constexpr std::uint32_t kMenuRc = 0xB10;         // the menu's RC record: +0x10 icon, +0x18 boss, +0x20 attack, +0x32 command
using PFN_IconPlace = void(__fastcall*)(std::uintptr_t icon, const float* at);
std::uint32_t g_iconsMoved = 0;

void PlaceRcIcon(std::uintptr_t menu) {
    const std::uintptr_t rc = menu + kMenuRc;
    std::uintptr_t icon = 0, table = 0, place = 0;
    std::uint32_t boss = 0, attack = 0;
    std::uint16_t cmd = 0;
    if (!ReadAny(rc + 0x10, &icon) || !icon || !ReadAny(icon, &table) || table != ExeBase() + kLockOnIcon ||
        !ReadAny(table + 0x30, &place) || !ReadAny(rc + 0x18, &boss) || !boss || !ReadAny(rc + 0x20, &attack) ||
        (attack && DecodeHandle(attack)) || !ReadAny(rc + 0x32, &cmd))
        return;
    for (const Offer& o : g_offers) {
        if (!o.no || o.ended || o.used || o.call != 165 || o.cmds[3] != 1 || o.cmds[1] != cmd ||
            g_frame - o.frame > kOfferCapFrames || WorldSyncBoundActor(o.netId, o.instance) != DecodeHandle(boss))
            continue;
        if (!std::isfinite(o.at[0]) || !std::isfinite(o.at[1]) || !std::isfinite(o.at[2])) return;
        alignas(16) const float at[4] = {o.at[0], o.at[1], o.at[2], 1.0f};
        reinterpret_cast<PFN_IconPlace>(place)(icon, at);
        if (g_iconsMoved++ == 0)
            Log("reaction sync: command %u's button drawn at the host's attack (%.0f, %.0f, %.0f), not on its boss (TODO 1.300)",
                cmd, at[0], at[1], at[2]);
        return;
    }
}

// Host: our attack for the friend's press of `cmd` on `boss`, from the game's attack list (a decoded handle only says
// its area is mapped; a listed attack is live): `want` (the press's offer's attack) if it still carries the command,
// else the nearest of the boss's attacks carrying it to the copy; its handle, or 0.
std::uint32_t AttackFor(std::uintptr_t boss, std::uint32_t cmd, std::uintptr_t copy, std::uint32_t want) {
    __try {
        std::uintptr_t offered = want ? DecodeHandle(want) : 0;
        const float* me = reinterpret_cast<const float*>(copy + 0x40) + 12;  // where the copy is drawn
        std::uintptr_t best = 0;
        float bestGap = 0.0f;
        for (std::uintptr_t a = NextAttack(0); a; a = NextAttack(a)) {
            if (ReadAt<std::uint32_t>(a + 0x11C) != cmd || DecodeHandle(ReadAt<std::uint32_t>(a + 0x118)) != boss) continue;
            if (a == offered) return want;
            float gap = 0.0f;
            for (int i = 0; i < 3; ++i) {
                float d = ReadAt<float>(a + 0xE4 + 4 * i) - me[i];
                gap += d * d;
            }
            if (!best || gap < bestGap) best = a, bestGap = gap;
        }
        return best ? reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(best) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Host: a friend's press of a command its Sora's motion offered waits, up to kTriggerWaitFrames, until the copy's
// same motion offers it here. The friend's Sora can land and get the offer first, and a press the boss's script gets
// before its own window opens is used up (Sparkle Ray during Snag's rise, F415). A late one (the copy's offer of it
// ended in the last kTriggerRecentFrames) runs at once, as before.
bool WaitForCopyOffer() {
    if (!g_use.trigger) return false;
    std::uint64_t waited = g_frame - g_use.since;
    bool seen = g_copyOffer.cmd == g_use.cmd && g_frame - g_copyOffer.frame <= kTriggerRecentFrames;
    if (!seen && waited < kTriggerWaitFrames) return true;
    if (waited > 1) {
        ++(seen ? g_triggerWaits : g_triggerTimeouts);
        if (g_triggerWaits + g_triggerTimeouts <= 40)
            Log("reaction sync: the friend's command %u (its motion's offer) waited %llu frames for the copy's: %s",
                g_use.cmd, static_cast<unsigned long long>(waited), seen ? "offered here now, run" : "never came, run anyway");
    }
    return false;
}

// Host, log only for now (TODO 1.255, your pick 2026-11-19): would our game's own per-enemy list offer the friend's
// own-list command now? The checks its slot update makes for each actor (exe+0x407DE0, L1605): the actor not left out,
// the command of that collision group on. Rodeo is on only while the Living Bone idles (F748); a press that came while
// it moved started the ride mid-move, out of step (F738). The plan: such a press waits until on, 1 s at most; switched
// on once the own-list RC benches show no press that works today arrives with it off. `boss` is world sync's live entry.
using PFN_ActorCheck = bool(__fastcall*)(std::uintptr_t actor);
using PFN_CommandOn = bool(__fastcall*)(std::uintptr_t actor, std::uint32_t command, std::uint32_t group);
std::uint32_t g_ownChecks = 0;

bool ListSkips(std::uintptr_t boss) { return reinterpret_cast<PFN_ActorCheck>(ExeBase() + game::kRcListSkips)(boss); }
bool ListHasOn(std::uintptr_t boss, std::uint32_t cmd, std::uint32_t group) {
    return reinterpret_cast<PFN_CommandOn>(ExeBase() + game::kRcCommandOn)(boss, cmd, group);
}

void LogOwnListCheck(std::uintptr_t boss, std::uint32_t cmd, std::uint32_t group) {
    if (g_ownChecks++ >= 200) return;
    std::uintptr_t data = 0;
    const bool skipped = ListSkips(boss), on = ListHasOn(boss, cmd, group);
    char rows[96] = "no RC row of that group";  // its kind 5 / 14 rows of that group (L1581)
    std::int32_t count = 0;
    if (ReadAny(boss + game::kActorCollision, &data) && data && ReadAny(data, &count)) {
        int n = 0;
        for (std::int32_t k = 0; k < count && k < 64 && n < static_cast<int>(sizeof(rows)) - 24; ++k) {
            std::uint8_t g = 0, kind = 0;
            std::uint16_t c = 0;
            std::uintptr_t row = data + 0x40 + 0x14 * k;
            if (!ReadAny(row, &g) || !ReadAny(row + 2, &c) || !ReadAny(row + 4, &kind)) break;
            if (g == group && (kind == 5 || kind == 14))
                n += std::snprintf(rows + n, sizeof(rows) - n, "%s(%u, %u, %u)", n ? " " : "rows ", g, c, kind);
        }
    }
    Log("reaction sync: own-list check (log only): our game's list %s command %u of %s group %u now (%s; its motion "
        "%d; %s)", !skipped && on ? "offers" : "doesn't offer", cmd, Model(boss), group,
        skipped ? "the actor left out" : on ? "on" : "off: would wait, 1 s at most", ReadAt<std::int32_t>(boss + 0x180), rows);
}

// Host: the copy's chain RC window as the game reads it before it offers a chain RC (L29): +0x18C bit 21 open, +0x638
// the command it needs. The first frame of its latest opening, its last open frame, and +0x638 then (NoteCopyWindow).
struct CopyWindow {
    std::uint64_t opened, last;
    std::uint32_t chain;
} g_copyWin{};
std::uint32_t g_chainRefused = 0, g_trigChainRuns = 0;
constexpr std::uint64_t kChainLateFrames = 15;  // the friend's window trails the copy's by the grab stream (~4 frames)

void NoteCopyWindow() {
    std::uintptr_t copy = PuppetCloneActor();
    std::uint32_t flags = 0, chain = 0;
    if (!copy || !ReadAny(copy + 0x18C, &flags) || !(flags & (1u << 21)) || !ReadAny(copy + 0x638, &chain)) return;
    if (g_copyWin.last + 1 != g_frame || chain != g_copyWin.chain) g_copyWin.opened = g_frame;  // a new opening
    g_copyWin.last = g_frame;
    g_copyWin.chain = chain;
}

// Host: our own press on this boss came first and a script still holds our Sora after it (or did a moment ago): the friend's
// isn't run ('the first press wins'), unless the command is both players' own or he is in the friend's book.
bool OurPressFirst(std::uintptr_t boss, std::uint32_t cmd) {
    return boss && g_hostUsed.boss == boss && g_hostUsed.held && g_frame - g_hostUsed.frame <= kUseFrames &&
           !ForBothPlayers(boss, cmd) && BookOwner(boss) != 2;
}

void RunUse() {
    g_use.pending = false;
    // netId 0: a press sent by spawn serial (kHostRcs). The game's own search of its actor list at this moment, and
    // the row's model again here: a serial is only the same object in the same room and programs.
    // Only in the room it came in (the epoch): its lead wait below can outlast a room change, and another room's
    // records reuse serials.
    std::uintptr_t boss = g_use.netId                        ? WorldSyncHostActor(g_use.netId, g_use.instance)
                          : g_use.epoch == WorldSyncEpoch() ? SpawnSyncActorBySerial(g_use.instance)
                                                            : 0;
    if (!g_use.netId && boss && !HostRunsRc(boss, g_use.cmd)) boss = 0;
    if (!g_use.netId && boss) {
        // The friend's game applies our script's grab steps as they arrive, with no wait for a grabber it hasn't
        // bound (grab_sync.cpp Apply). So the object is listed first (world sync sends it from this frame), and its
        // script runs once the friend's game has had time to bind its own: half a round trip and a margin.
        static std::uintptr_t listed = 0;
        static std::uint64_t listedFrame = 0;
        if (!WorldSyncNetIdOf(boss, nullptr)) {
            if (!WorldSyncTrackNow(boss)) {  // refused below
                Log("reaction sync: our %s (serial %u) can't be listed for the friend's command: the list is full",
                    Model(boss), g_use.instance);
                boss = 0;
            }
            listed = boss;
            listedFrame = g_frame;
        }
        LinkDiag d{};
        AvatarLinkDiag(d);
        std::uint64_t lead = ((d.rttMs < 0 ? 400 : d.rttMs) / 2 + 120) * 60 / 1000;
        if (boss && listed == boss && g_frame - listedFrame < lead) {
            g_use.pending = true;  // again next frame
            return;
        }
    }
    std::uintptr_t copy = PuppetCloneActor();
    // The offer a press counts under (your picks 2026-12-07, TODO 1.376): the one its number names, if it listed the
    // command and our game showed it until a round trip + 0.25 s before the press came, even after the boss's offer
    // changed or ended (the friend's menu still showed it); else this boss's current offer that lists it and is up now
    // (1/237 comes every frame while it lasts; 1/165 once, and its slot stays a while in the friend's menu): a repeat
    // after a run took the named one. A command from the friend's own list was offered by its game, not ours (see the
    // top of this file): it counts with no offer, and takes our current attack offer of it if there is one. An attack's
    // offer (OfferAttackCommands) counts like a 1/165 one (the friend's game marks a press as ours that long after it).
    const std::uint64_t late = LateFrames() + kPressLateFrames;
    Offer* named = g_use.ownList ? nullptr : FindOffer(g_use.offer);
    Offer* from = named && named->netId == g_use.netId && named->frame && Offers(*named, g_use.cmd) &&
                          g_use.since <= ShownUntil(*named) + late
                      ? named
                      : nullptr;
    for (Offer& o : g_offers)
        if (!from && o.no && !o.replaced && o.frame && o.netId == g_use.netId && Offers(o, g_use.cmd) &&
            g_frame - o.frame <= (o.call == 165 ? kUseFramesOnce : kOfferFrames) && (!g_use.ownList || o.attack))
            from = &o;
    const bool atk = from && from->attack;
    const bool offered = g_use.ownList || from;
    bool lateOffer = false;  // the press came after its offer was over here (replaced, or past its time up)
    if (from && from == named) {
        std::uint64_t over = named->replaced ? named->replaced
                                             : named->frame + (named->call == 165 ? kUseFramesOnce : kOfferFrames);
        lateOffer = g_use.since > over;
        static std::uint32_t logs = 0;
        if (lateOffer && logs++ < 40)
            Log("reaction sync: the friend's command %u came %llu frames after our offer #%u %s: it counts (that offer "
                "listed it, within a round trip + 0.25 s: %llu frames)", g_use.cmd,
                static_cast<unsigned long long>(g_use.since - over), named->no,
                named->replaced ? "was replaced" : "ended", static_cast<unsigned long long>(late));
    }
    char why[200] = "";
    if (!offered && !named)
        std::snprintf(why, sizeof(why), "its offer #%u is no longer kept here, and no offer of this boss lists it now",
                      g_use.offer);
    else if (!offered && (named->netId != g_use.netId || !Offers(*named, g_use.cmd)))
        std::snprintf(why, sizeof(why), "not one of the commands offered (its offer #%u by 1/%u: %u/%u/%u/%u)",
                      named->no, named->call, named->cmds[0], named->cmds[1], named->cmds[2], named->cmds[3]);
    else if (!offered && !named->frame)
        std::snprintf(why, sizeof(why), "its offer #%u was taken by a run or went to our Sora, and no offer of this "
                      "boss lists it now", named->no);
    const bool tooOld = !offered && named && named->netId == g_use.netId && Offers(*named, g_use.cmd) && named->frame;
    if (tooOld)
        std::snprintf(why, sizeof(why), "its offer #%u was last shown here %llu frames before the press came (more "
                      "than a round trip + 0.25 s: %llu)", named->no,
                      static_cast<unsigned long long>(g_use.since - ShownUntil(*named)),
                      static_cast<unsigned long long>(late));
    // While the copy follows our Sora through this boss's grab, the host's game plays that grab for both: only an
    // attack's RC we offer with a kBothRcs row (Groundshaker's Leap 495) is the friend's own; a late one goes on to the
    // checks below and their refusals (your pick 2026-11-30). Its Fend (660, 503) would restart or count our Sora's
    // hold (L2169), its climb (366, 520) would hook the copy and end our Sora's lead (TODO 1.338 step 3).
    const bool atkCmd = g_atk.netId == g_use.netId && g_atk.cmd == g_use.cmd;  // the attack offer's, now or lately
    if (boss && GrabSyncFollows(boss) && (g_use.ownList || !atkCmd || !ForBothPlayers(boss, g_use.cmd))) {
        static std::uint32_t refused = 0;
        ++g_usesRefused;
        if (refused++ < 40)
            Log("grab sync: follower: the friend's command %u on %s not run: our Sora leads its grab, the copy "
                "follows, only the host's presses count on it (kBothGrabs; %u so far)", g_use.cmd, Model(boss), refused);
        return;
    }
    KeepUseWhileHeld(g_hostUsed, ReadAt<std::uintptr_t>(ExeBase() + game::kListHead), "our player's");  // same frame (above)
    const bool ourFirst = OurPressFirst(boss, g_use.cmd);
    if (!boss || !copy || !offered || ourFirst) {
        if (ourFirst) ++g_firstPressDrops;
        if (boss && copy && tooOld) ++g_lateRefused;
        ++g_usesRefused;
        Log("reaction sync: the friend's command %u on %s%u not run: %s", g_use.cmd, g_use.netId ? "host#" : "serial ",
            g_use.netId ? g_use.netId : g_use.instance,
            !boss ? "no such boss now" : !copy ? "no Sora copy"
            : !offered ? why
            : "a script holds our player after its command on it");
        return;
    }
    std::int32_t motion = 0;  // read only to see the copy can be read: the run writes its target slot
    if (!ReadAny(copy + 0x180, &motion)) {
        ++g_usesRefused;
        Log("reaction sync: the friend's command %u not run: our Sora copy can't be read", g_use.cmd);
        return;
    }
    // A chain RC (entry flag 0x40) of the enemy holding the copy: the game offers it only while its user's window is
    // open with the command it needs (L29), and a run closes that window (each Eclipse restarts motion 253, F783), so
    // a stale-repeat rule refused the claymore's second Eclipse and its mashes would count twice. Such a press
    // runs while the copy's window is open (the game's rule: Bolt Reversal's mash keeps it open), or if it was open
    // within one round trip and kChainLateFrames in an opening after the last run on that enemy; else it was made in
    // a window a run already closed (your pick 2026-11-22, TODO 1.265).
    std::uintptr_t entry = reinterpret_cast<PFN_CmdEntry>(ExeBase() + kCmdEntry)(static_cast<int>(g_use.cmd));
    std::uint32_t entryFlags = 0;
    std::uint16_t need = 0;
    const bool chain = entry && ReadAny(entry + 0xC, &entryFlags) && (entryFlags & 0x40);
    // Something already leaving holds no one: the friend's game lists its chain RC until the let go reaches it, about 0.2 s
    // (Saix's claymores: an Eclipse with nothing to hit, or on the one before; TODO 1.360, 1.344).
    std::uint32_t leaving = 0;
    if (chain && g_use.ownList && ReadAny(boss + game::kActorFlags, &leaving) && (leaving & game::kActorLeaving)) {
        static std::uint32_t refused = 0;
        ++g_usesRefused;
        if (refused++ < 40)
            Log("reaction sync: the friend's chain command %u on %s not run: it is leaving already (%u so far)", g_use.cmd,
                Model(boss), refused);
        return;
    }
    bool chainHeld = g_use.ownList && chain && ReadAny(entry + 0x22, &need) && GrabSyncHolding(boss) == 2;
    if (chainHeld) {
        bool sameBoss = g_lastOwn.netId == g_use.netId && g_lastOwn.instance == g_use.instance;
        bool openNow = g_copyWin.last == g_frame;  // NoteCopyWindow ran this frame
        bool opened = !sameBoss || g_copyWin.opened > g_lastOwn.frame;
        bool recent = g_copyWin.last && g_frame - g_copyWin.last <= LateFrames() + kChainLateFrames;
        // A motion trigger 0x14 offers its command straight into the user's slot 1, with no window (F366): High
        // Counter after Backshuffle (F934, TODO 1.293). The copy's own offer of this command counts as its window,
        // under the same rule: offered lately, in an offer begun after our last run on this enemy.
        bool offerSeen = g_copyOffer.cmd == g_use.cmd;
        bool byTrigger = offerSeen && g_frame - g_copyOffer.frame <= LateFrames() + kChainLateFrames &&
                         (!sameBoss || g_copyOffer.opened > g_lastOwn.frame);
        if (!byTrigger && (!(openNow || (recent && opened)) || (need && g_copyWin.chain != need))) {
            ++g_usesRefused;
            if (g_chainRefused++ < 40)
                Log("reaction sync: the friend's chain command %u on %s not run: %s (the copy's window opened %lld "
                    "frames ago, last open %lld ago, +0x638 %u, it needs %u; its motion's offer of it last %lld ago; "
                    "the last run %lld ago; %u so far)",
                    g_use.cmd, Model(boss), need && g_copyWin.chain != need ? "the copy's window is another chain's"
                    : !recent ? "the copy's window isn't open" : "made in the window our last run closed",
                    static_cast<long long>(g_frame - g_copyWin.opened), static_cast<long long>(g_frame - g_copyWin.last),
                    g_copyWin.chain, need, offerSeen ? static_cast<long long>(g_frame - g_copyOffer.frame) : -1LL,
                    static_cast<long long>(sameBoss ? g_frame - g_lastOwn.frame : -1), g_chainRefused);
            return;
        }
        if (byTrigger && g_trigChainRuns++ < 40)
            Log("reaction sync: the friend's chain command %u on %s runs on the copy's motion offer of it (%lld frames "
                "ago, begun %lld ago), not a window", g_use.cmd, Model(boss),
                static_cast<long long>(g_frame - g_copyOffer.frame), static_cast<long long>(g_frame - g_copyOffer.opened));
    }
    // A repeat of the friend's last run (the same own-list command on the same boss; by actor, so a press by serial
    // and its repeat once bound are one) is refused while a script holds the copy after that run (+0xD48, seen by
    // KeepUseWhileHeld before us each frame): a held Sora is likely offered no such RC (the friend's menu kept 505
    // only until the host's grab reached it), and each run restarted the Volcano Lord's grab (F444). A command that holds no one (Data Xaldin's Learn 649) runs on every press. The hold
    // shows the frame after the run, so a repeat that comes then with none seen yet waits one frame. A chain RC is
    // the game's to offer a held Sora (its window, L29): on the enemy holding the copy it keeps the window rule
    // above; elsewhere (Data Saix's Eclipse 658: a hook grab sync doesn't count as holding) it runs on each press.
    // Your pick 2026-12-07 'Unless held' (TODO 1.380), in place of the friend's timed repeat drop and the 'grab
    // moved on' refusal.
    const bool repeat = !chain && g_use.ownList && g_friendUsed.boss == boss && g_friendUsed.cmd == g_use.cmd;
    // Held: by the hook after the run, or by the boss's capture of the copy, which goes on after a run that ends the
    // hook (the Volcano Lord's throw 661 stops its hook and starts capture 253: a second 661 a round trip later
    // restarted the throw, bench rc_lords 2026-12-07; grab sync counts a playing capture as holding, F749), or that
    // never had one (Data Luxord's card: a second Flip 624 6 frames on restarted its capture of a card already
    // leaving, bench luxord_cards 2026-12-07; our game's list no longer offered it).
    // Not an NPC's that our game would offer again right now: Beast's Castle's wardrobe holds its pusher and each press
    // makes the push last (TODO 1.444, F1559); its script turns the RC off itself when a press no longer counts.
    const std::uint32_t group = g_use.part ? g_use.part - 1 : 0;
    const bool mash = repeat && WorldSyncIsNpc(boss) && !ListSkips(boss) && ListHasOn(boss, g_use.cmd, group);
    // Nor one the copy's own motion offers anew since that run: Demyx's Wild Dance asks for 504 twice in one hold (TODO 1.479,
    // F1668). The two above came with no new offer: the throw's last one began before its run.
    const bool anew = repeat && g_copyOffer.cmd == g_use.cmd && g_copyOffer.opened > g_friendUsed.pressed &&
                      g_frame - g_copyOffer.frame <= LateFrames() + kChainLateFrames;
    if (anew && g_anewRuns++ < 40)
        Log("reaction sync: the friend's repeat of command %u on %s runs: the copy's motion offered it again after its last run "
            "(%llu frames after, last %llu ago; %u so far)", g_use.cmd, Model(boss),
            static_cast<unsigned long long>(g_copyOffer.opened - g_friendUsed.pressed),
            static_cast<unsigned long long>(g_frame - g_copyOffer.frame), g_anewRuns);
    const bool held = !mash && !anew && ((g_friendUsed.held && g_friendUsed.frame == g_frame) || GrabSyncHolding(boss) == 2 ||
                                GrabSyncCapturesCopy(boss));
    if (repeat && held) {
        ++g_usesRefused;
        if (g_heldRepeats++ < 40)
            Log("reaction sync: the friend's repeat of command %u on %s not run: a script still holds the copy after "
                "its last run (%llu frames ago; %u so far)", g_use.cmd, Model(boss),
                static_cast<unsigned long long>(g_frame - g_friendUsed.pressed), g_heldRepeats);
        return;
    }
    if (repeat && !held && g_frame - g_friendUsed.pressed < 2) {
        g_use.pending = true;  // again next frame
        if (g_heldWaits++ < 40)
            Log("reaction sync: the friend's repeat of command %u on %s waits a frame: its last run was the frame "
                "before, no hold seen yet (%u so far)", g_use.cmd, Model(boss), g_heldWaits);
        return;
    }
    g_lastOwn = {g_use.netId, g_use.instance, g_use.cmd, g_frame};
    // Must exist for an attack's command: an attack of this boss that carries it, now (AttackFor: the press's offer's
    // attack if it still does, else the nearest). Its script reads that attack in the event (trap_attack_rc_receiver,
    // 2/52) and faults at exe+0x432810 when the run names none (F1175), so with none the press runs nothing (your pick
    // 2026-11-17 for our offers; 2026-12-07 'Live attack or refuse' for the friend's own list's, TODO 1.381, and for
    // a late press of an older offer, TODO 1.376).
    std::uint32_t attack = AttackFor(boss, g_use.cmd, copy,
                                     atk ? from->attack : g_atk.cmd == g_use.cmd ? g_atk.attack : 0);
    if ((atk || g_use.namesAttack) && !attack) {
        ++g_usesRefused;
        Log("reaction sync: the friend's command %u on %s not run: %s", g_use.cmd, Model(boss),
            atk ? "its offer's attack is gone, and no other attack of this boss carries it"
                : "its press named an attack of its own game, and no live attack of ours carries it (TODO 1.381)");
        return;
    }
    // A Jump pressed again before the friend sees its Sora leave the ground: the script started the same leap (252) anew, two Jumps
    // for one flight (one PC 2026-12-07). In the flight (253) it chains. Refused unspent.
    if (const SoraStockRow* row = SoraStockRowOf(boss);
        row && g_use.cmd == row->spend && motion == 252 && GrabSyncCapturesCopy(boss)) {
        ++g_usesRefused;
        Log("reaction sync: the friend's command %u on %s not run: its Sora still leaps from the last one (TODO 1.517)", g_use.cmd,
            Model(boss));
        return;
    }
    if (!StockUse(boss, g_use.cmd, 1, false)) {  // a kSoraStocks spend with none of the friend's own (TODO 1.393)
        ++g_usesRefused;
        Log("reaction sync: the friend's command %u on %s not run: its own count is 0 (kSoraStocks)", g_use.cmd,
            Model(boss));
        return;
    }
    if (g_use.ownList) LogOwnListCheck(boss, g_use.cmd, group);  // TODO 1.255, before the run
    // Noted before the script event: its script makes camera calls inside it (grab_sync.cpp asks whose they are;
    // Dark Thorn's trap_camera_watch at Step Vault, F389).
    Used before = g_friendUsed;
    g_friendUsed = {boss, g_use.cmd, g_frame, g_frame};
    const std::uint32_t taken = from ? from->no : 0;  // by number: the event's own offers may reuse entries
    GrabSyncLeadAgain(boss, g_use.cmd);  // a kBothGrabs RC that starts its grab again: our Sora leads (TODO 1.338)
    __try {
        reinterpret_cast<PFN_TargetInit>(ExeBase() + game::kTargetInit)(g_info);
        reinterpret_cast<PFN_TargetSet>(ExeBase() + game::kTargetSet)(g_info, boss, g_use.part ? g_use.part - 1 : 0);
        if (attack) {  // part 0 and the attack, as the game's own offer of it (exe+0x3BEE00)
            g_info[1] = 0;
            g_info[2] = attack;
            ++g_atkSecond;
        }
        // The user's own target slot names it too, as the player's game leaves it when its Sora uses a command: a
        // Large Body's Guard copies its user's slot (trap_target_dup(user+0xBF8)) and takes its grabber from it; the
        // copy's named nothing, so its stance capture had no grabber (TODO 1.142, F416). Left set, as for a player.
        std::memcpy(reinterpret_cast<void*>(copy + game::kActorTarget), g_info, 16);
        // Its script may grab "its player" (sysobj_player, the player pointer), not the user: the Thresholder's
        // Possessor command grabbed our Sora (TODO 1.156, F418). The copy is the player for the event, and the boss
        // keeps it as its player 2 s more for the script's later steps (aggro.cpp's swap in its update).
        AggroBossActedOn(boss, true, "took the friend's command");
        auto player = reinterpret_cast<std::uintptr_t*>(ExeBase() + game::kPlayerPtr);
        std::uintptr_t ours = *player;
        *player = copy;
        GrabSyncFreeCopyForRc(copy);  // the press came first: no hit of ours holds the copy (F871)
        __try {
            g_realReactionEvent(boss, copy, g_use.cmd, g_info);
        } __finally {
            if (*player == copy) *player = ours;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_friendUsed = before;
        Log("reaction sync: running the friend's command %u on %s failed (exception)", g_use.cmd, Model(boss));
        return;
    }
    StockUse(boss, g_use.cmd, 1, true);  // posted: counted (kSoraStocks)
    g_friendRanSeq = g_use.seq;          // our hits on the copy from now on came after this press (TODO 1.395)
    ++g_usesRun;
    if (g_use.ownList) ++g_ownListRun;
    if (lateOffer) ++g_lateRuns;
    // Taken: the friend's prompt ends with the boss's next offers, and a repeat counts only by a newer offer of its
    // source (an attack's: if the game still offers it next frame, a mash RC).
    if (Offer* t = FindOffer(taken)) t->frame = 0;
    char with[48] = "";
    if (attack) std::snprintf(with, sizeof(with), " and our attack %08X", attack);
    Log("reaction sync: the friend used command %u of our %s%s, part %d%s: its script goes on with the Sora copy as the "
        "user (offer #%u)", g_use.cmd, Model(boss), g_use.namesAttack ? " (from its game's own list, naming its attack)"
        : g_use.ownList ? " (from its game's own list)" : atk ? " (an attack's, we offered)" : "",
        attack ? 0 : g_use.part ? g_use.part - 1 : 0, with, taken);
}

// Data Zexion's book (his 1/359 to his 1/360, F1176): its menu stays with the player his book hit, an exception to the
// follow rule in OfferTo (your pick 2026-12-07 'The hit player', TODO 1.382). Kept by the boss's netId and the room
// epoch, never its address. Host: the owner is the player his own hit lands on in the 1/359's frame (that hit's apply
// comes after the 1/359, the book's menu calls from the next frame); with none seen, no owner and the usual rule.
// Friend: our bound copy runs no book of its own: its 1/359 put the book's look on our menu and its threads its own
// page, with no 1/360 ever (one-PC run 2026-12-07), so its 1/359 and 1/360 are dropped, and its 1/165 and 1/237 from
// its 1/359 until its 1/360 or the room's end. The host's offers reach our menu through the real calls, not this hook.
// The two calls also change the menu's pictures in the game that runs them, so the host keeps the 1/359 back until the
// owner is known and it runs in that player's game (F1722, TODO 1.502). An owner who goes down or leaves can't end the
// book, so the host posts its own way out. Only B_EX370's script makes these calls (all 1,887 decoded scripts, 2026-12-28).
struct Book {
    std::uint16_t netId, instance;
    std::uint32_t epoch;
    std::uint64_t started;  // host: the 1/359's frame
    int owner;              // host: 0 none (yet), 1 our Sora, 2 the friend's copy
    bool look;              // host: our own menu wears it
    std::uint64_t outSince; // host: since when its owner is down or gone, 0 = isn't
};
Book g_book{};      // host: the book open now
Book g_copyBook{};  // friend: our bound copy whose own book's calls are dropped
struct BookLook {   // friend: the look the host gave our menu; its boss is looked up by number each frame, never kept
    std::uint16_t netId, instance;
    std::uint32_t seq;  // its packet's number: an older one that comes late is dropped
    bool wanted, on;
} g_look{};
constexpr std::uint32_t kBookExit = 711;  // his 711, 762, 763 and 764 all do the same: the book is over
constexpr std::uint64_t kBookOutFrames = 60;  // a copy rebuilt or late for a moment isn't gone
std::uint32_t g_bookLogs = 0, g_copyBookDrops = 0;

bool BookIs(const Book& b, std::uintptr_t boss) {
    std::uint16_t instance = 0;
    const std::uint16_t netId = !boss ? 0 : g_host ? WorldSyncNetIdOf(boss, &instance) : WorldSyncBoundTo(boss, &instance);
    return b.netId && netId == b.netId && instance == b.instance && b.epoch == live::RoomEpoch();
}

// Host: the player an open book of `boss` holds: 1 our Sora, 2 the friend's copy, 0 none.
int BookOwner(std::uintptr_t boss) { return g_host && BookIs(g_book, boss) ? g_book.owner : 0; }

// The game's own 1/359 (the book's pictures, from the file of `boss`) or 1/360 (the menu's own back) in this game.
// Must exist: for the 1/359 the boss, live, with its files; for the 1/360 the menu's drawing (none: no look either) and
// any live actor, which the call only decodes. In the field only: a room on its way out frees that drawing.
bool RunBookLook(bool on, std::uintptr_t boss) {
    const std::uintptr_t actor = on ? boss : ReadExe<std::uintptr_t>(game::kListHead);
    const auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, on ? 359 : 360));
    if (!fn || !live::ActorValid(actor) || (on ? !ReadAt<std::uintptr_t>(actor + 0x928) : !ReadExe<std::uintptr_t>(game::kCommandDraw)))
        return false;
    std::uint64_t args[16] = {kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(actor)};
    __try {
        fn(args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("reaction sync: the book's look %s our menu failed (exception)", on ? "on" : "off");
        return false;
    }
    if (g_bookLogs++ < 40) Log("reaction sync: the book's look is %s our menu", on ? "on" : "off");
    return true;
}

// Host, each frame: a book with no hit seen, one whose owner is out, one whose boss is gone.
void BookFrame() {
    if (!g_book.netId || !ReadExe<std::uint8_t>(game::kInField)) return;
    const std::uintptr_t boss = WorldSyncHostActor(g_book.netId, g_book.instance);
    if (g_book.epoch != live::RoomEpoch() || !live::ActorValid(boss)) {
        if (g_book.look) RunBookLook(false, 0);  // no 1/360 comes now, and the pictures go with his file
        g_book = {};                             // the friend's game sees its own copy go
        return;
    }
    if (!g_book.owner) {
        if (g_frame == g_book.started + 2) {
            if (g_bookLogs++ < 40)
                Log("reaction sync: no hit of the book's boss landed on a player in its 1/359's frame: its menu follows "
                    "the usual rule");
            g_book.look = g_book.look || RunBookLook(true, boss);
        }
        return;
    }
    PeerPose p;
    const bool out = g_book.owner == 1 ? DownedIsDown()
                                       : (!PuppetCloneActor() && !PuppetCopyPaused()) || (AvatarLinkPeerNow(p) && p.downed);
    if (!out) g_book.outSince = 0;
    else if (!g_book.outSince) g_book.outSince = g_frame;
    if (!out || g_frame - g_book.outSince < kBookOutFrames) return;
    g_book.outSince = g_frame;  // posted again if the book is still open by then
    if (g_bookLogs++ < 40)
        Log("reaction sync: the player %s's book holds is down or gone: command %u ends it (TODO 1.502)", Model(boss),
            kBookExit);
    reinterpret_cast<PFN_TargetInit>(ExeBase() + game::kTargetInit)(g_info);
    reinterpret_cast<PFN_TargetSet>(ExeBase() + game::kTargetSet)(g_info, boss, 0);
    g_realReactionEvent(boss, ReadExe<std::uintptr_t>(game::kListHead), kBookExit, g_info);  // his sound plays at the user
}

// Friend, each frame: the look goes on once our copy of the boss is there, and off by the host's word or with that copy.
void BookLookFrame() {
    if ((!g_look.wanted && !g_look.on) || !ReadExe<std::uint8_t>(game::kInField)) return;
    const std::uintptr_t boss = g_look.wanted ? WorldSyncBoundActor(g_look.netId, g_look.instance) : 0;
    if (boss && !g_look.on) g_look.on = RunBookLook(true, boss);
    if (!boss && g_look.on) RunBookLook(false, 0), g_look.on = false;
}

// 1/359 or 1/360 by `boss` (both games): true when not run here (the friend's bound copy's own; the host's, see Book).
bool BookCall(int index, std::uintptr_t boss) {
    if (!boss) return false;
    std::uint16_t instance = 0;
    if (g_host) {
        if (index == 360) {
            if (BookIs(g_book, boss) && g_bookLogs++ < 40)
                Log("reaction sync: %s's book ends (1/360): its menu follows the usual rule again", Model(boss));
            const int owner = BookOwner(boss);
            const std::uint16_t off[4] = {};
            if (owner == 2) Send(kBook, g_book.netId, g_book.instance, 0, off);
            if (BookIs(g_book, boss)) g_book = {};
            return owner == 2;
        }
        const std::uint16_t netId = WorldSyncNetIdOf(boss, &instance);
        if (!netId) return false;  // not one of ours to share: as the game does it
        g_book = {netId, instance, live::RoomEpoch(), g_frame, 0, !PuppetCloneActor()};
        if (g_bookLogs++ < 40)
            Log("reaction sync: %s (host#%u) opens its book (1/359): its menu goes to the player its hit lands on now",
                Model(boss), netId);
        return !g_book.look;  // alone here: as the game does it
    }
    const std::uint16_t netId = WorldSyncBoundTo(boss, &instance);
    if (!netId || !WorldSyncSkipsBrain(boss)) return false;  // not a bound copy: its own game's
    if (index == 359) g_copyBook = {netId, instance, live::RoomEpoch(), g_frame, 0};
    else if (BookIs(g_copyBook, boss)) g_copyBook = {};
    if (g_bookLogs++ < 40)
        Log("reaction sync: our copy of %s (host#%u) called %s itself: dropped, the host's book counts (TODO 1.382)",
            Model(boss), netId, index == 359 ? "1/359 (its book's start)" : "1/360 (its book's end)");
    return true;
}

// Host: which player an offer from `source` goes to (see the top of this file): 1 our Sora, 2 the friend's copy, 0 the
// one its script sees as the player. `why` names the rule for the log.
int OfferTo(std::uintptr_t source, const char** why) {
    // A kBothBlocks boss's attack landing: the Sora in its RC it touched is the player its act takes (TODO 1.387)
    if (const int touched = GrabSyncStrikePlayer(source)) {
        *why = touched == 1 ? "its attack touched our Sora in its RC" : "its attack touched the copy in its RC";
        return touched;
    }
    // The player whose command on it runs and whose capture by it still plays (hook or not), before a grab of the other
    // one: the act's calls on 'the player' belong to the user (TODO 1.392, F1203: Sephiroth's 664 clash grabbed the
    // copy in the frame it caught our Sora, its push for our Sora went to the copy, and our Sora never left 253).
    // Both: our Sora, except for a kBothBlocks boss: there the first to press stays the player (ties: our Sora), so a
    // script thread that keeps 'the player's capture id from its own run sees the same one (TODO 1.387, F1222: with
    // ours first, the friend's earlier thread saw our Sora's id and ended Sephiroth's block for both, L2291).
    // shortcut: once the first presser's capture ends the player turns to the other while it's still held (an earlier
    // thread would see a new id); per-thread players if a boss's later act needs the second one.
    bool runs[2];
    for (int i = 0; i < 2; ++i) {
        const Used& u = i ? g_friendUsed : g_hostUsed;
        runs[i] = u.boss == source && g_frame - u.frame <= kFollowFrames && GrabSyncCapturing(source, i == 1);
    }
    if (runs[0] || runs[1]) {
        const bool copy = runs[1] && (!runs[0] || (GrabSyncBothBlocks(source) && g_friendUsed.pressed < g_hostUsed.pressed));
        *why = copy ? (runs[0] ? "both commands on it run and it captures both: the friend pressed first"
                               : "the friend's command on it runs and it still captures the copy")
                    : (runs[1] ? (GrabSyncBothBlocks(source) ? "both commands on it run and it captures both: our player pressed first"
                                                             : "both commands on it run and it captures both: ours")
                               : "our command on it runs and it still captures our Sora");
        return copy ? 2 : 1;
    }
    int held = GrabSyncHolding(source);
    if (held) {
        *why = held == 1 ? "it holds our Sora" : "it holds the friend's copy";
        return held;
    }
    if (BookIs(g_book, source) && g_book.owner) {
        *why = g_book.owner == 1 ? "its book hit our Sora" : "its book hit the friend's copy";
        return g_book.owner;
    }
    // A boss's bind its script keeps on one Sora (Xemnas's mark): its offers go there, as its drain and its zone
    // check do (aggro.cpp, TODO 1.370), not to whoever used a command on it last
    if (const int marked = AggroMarkedOf(source)) {
        *why = marked == 1 ? "its bind is on our Sora" : "its bind is on the friend's copy";
        return marked;
    }
    bool ours = g_hostUsed.boss == source && g_frame - g_hostUsed.frame <= kFollowFrames;
    bool theirs = g_friendUsed.boss == source && g_frame - g_friendUsed.frame <= kFollowFrames;
    if (ours || theirs) {
        bool oursLast = ours && (!theirs || g_hostUsed.frame >= g_friendUsed.frame);
        *why = oursLast ? "our player used a command on it just before" : "the friend used a command on it just before";
        return oursLast ? 1 : 2;
    }
    if (std::strncmp(Model(source), "F_EH060", 7) == 0) {  // Armored Xemnas II's shield-break buildings
        int hooked = GrabSyncLastHooked(source);
        *why = hooked == 1   ? "it hooked our Sora in this room (shield break)"
               : hooked == 2 ? "it hooked the friend's copy in this room (shield break)"
                             : "";
        return hooked;
    }
    return 0;
}

}  // namespace

void ReactionSyncInit(bool host) {
    g_host = host;
    g_on = EnvInt("KH2COOP_REACTION_SYNC", 1) == 1;
    if (!g_on) return;
    g_fieldLocal = EnvInt("KH2COOP_FIELD_RC_LOCAL", 0) == 1;
    g_bothStarts = EnvInt("KH2COOP_BOTH_STARTS", 1) != 0;
    if (!HookFunction(kReactionEvent, kReactionEventBytes, sizeof(kReactionEventBytes),
                      reinterpret_cast<void*>(HookReactionEvent), reinterpret_cast<void**>(&g_realReactionEvent),
                      "reaction command used -> its source's script (one player at a time)")) {
        g_on = false;
        Log("reaction sync: off (the function's bytes differ on this build)");
        return;
    }
    if (!HookFunction(kMotionTrigger, kMotionTriggerBytes, sizeof(kMotionTriggerBytes),
                      reinterpret_cast<void*>(HookMotionTrigger), reinterpret_cast<void**>(&g_realMotionTrigger),
                      "motion trigger (the copy's reaction offers stay out of our menu)"))
        Log("reaction sync: the copy's motion offers still reach our menu (the trigger's bytes differ on this build)");
    Log("reaction sync: on (%s)%s", host ? "a boss's reaction command for the friend's copy goes to the friend"
                                         : "the host's offers go into our menu, our presses go to the host",
        !host && g_fieldLocal ? "; FIELD_RC_LOCAL=1: field objects' own commands run in our game only" : "");
}

bool ReactionSyncCopyLockOn(int table, int index, std::uint64_t* args) {
    if (!g_on || !g_host || !((table == 1 && index == 191) || (table == 2 && index == 56)) || !CoopActive()) return false;
    std::uintptr_t copy = PuppetCloneActor();
    if (!copy || ActorArg(args[0]) != copy || !CopyLockOn()) return false;
    ++g_lockAsks;
    std::uintptr_t target = 0;
    __try {
        reinterpret_cast<PFN_TargetInit>(ExeBase() + game::kTargetInit)(g_copyLock);
        if (g_peerLock.netId && g_frame - g_peerLock.frame <= kLockStaleFrames)
            target = WorldSyncHostActor(g_peerLock.netId, g_peerLock.instance);
        if (target) reinterpret_cast<PFN_TargetSet>(ExeBase() + game::kTargetSet)(g_copyLock, target, g_peerLock.part);
        args[0] = kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(
                                 reinterpret_cast<std::uintptr_t>(g_copyLock));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;  // the game's own answer
    }
    if (target) ++g_lockGiven;
    if (g_lockLogs++ < 40) {
        std::uint32_t own = 0;
        ReadAny(ExeBase() + game::kPlayerLockOn + 4, &own);
        std::uintptr_t ours = own ? DecodeHandle(own) : 0;
        std::uint16_t inst = 0;
        std::uint16_t ourId = ours ? WorldSyncNetIdOf(ours, &inst) : std::uint16_t{0};
        Log("reaction sync: a script asked for the copy's lock-on target (%d/%d): the friend's given, %s (host#%u); our "
            "own player's is %s (host#%u)%s", table, index,
            target ? Model(target) : "none: the script searches from the copy", target ? g_peerLock.netId : 0,
            ours ? Model(ours) : "none", ourId, ours != target ? ": another one" : ": the same");
    }
    return true;
}

// TODO 1.365: the copy's own spell asks for its caster's target (2/23 reads the actor's slot +0xBF8, L2220). A
// player's own game answers with the player itself (F1094), but the copy's slot can hold an enemy (one that grabbed
// it): the copy's Cure centred on it and its 1/83 read that enemy as a Sora (host crash 2026-12-03, L2221). Both
// games answer with a target info of our own set to the copy, as SetTarget's mode 2 sets a player's (exe+0x3BE2B0);
// the copy's slot stays as it is. Rebuilt at each call from the live copy; the spells take it at once (Bdxio).
alignas(16) std::uint32_t g_copySelf[4];
std::uint32_t g_selfAsks = 0;

// TODO 1.416 (your pick 2026-12-18, 'Caster's aim'): the copy's spell aimed at the copy, so in the other game a
// player's Thunder fell on its own Sora. A player's slot holds its target when the cast returns, R1 or Magic Lock-On
// alike, and Cure holds the caster itself (F1396): the cast event carries the enemy by world sync's number, and the
// copy's 2/23 answers with it while it is alive here, looked up at each ask (Thunder's three come ~23 frames after
// its cast, a Cure's in its cast's frame; motion mirror plays one spell a frame so an aim isn't handed on).
// Only ids are kept: the actor comes from world sync's live list each time. KH2COOP_TEST_AIM=1: no aim sent (the old
// self-aim, the forced case); =2: an enemy number no game has (the not-there case).
struct CopyAim {
    std::uint16_t netId, instance;
    std::uint32_t point, mode;
};
CopyAim g_copyAim{};
int g_testAim = -1;
std::uint32_t g_aimLogs = 0;

void ReactionSyncSpellAim(std::uintptr_t caster, std::uint16_t* netId, std::uint16_t* instance, std::uint32_t* point,
                          std::uint32_t* mode) {
    *netId = 0, *instance = 0, *point = 0, *mode = 0;
    if (g_testAim < 0) {
        g_testAim = EnvInt("KH2COOP_TEST_AIM", 0);
        if (g_testAim) Log("reaction sync: TEST setting KH2COOP_TEST_AIM=%d: %s", g_testAim,
                           g_testAim == 1 ? "our casts send no aim (TODO 1.416's forced case)"
                                          : "our casts name an enemy no game has (TODO 1.416's not-there case)");
    }
    std::uint32_t handle = 0;
    if (g_testAim == 1 || !CoopActive() || !ReadAny(caster + game::kActorTarget, &handle) || !handle) return;
    const std::uintptr_t target = DecodeHandle(handle);
    std::uint16_t inst = 0;
    const std::uint16_t id = !target || target == caster ? 0 : g_host ? WorldSyncNetIdOf(target, &inst) : WorldSyncBoundTo(target, &inst);
    if (!id) return;
    *netId = g_testAim == 2 ? 0xFFFF : id, *instance = inst;
    ReadAny(caster + game::kActorTarget + 4, point);
    ReadAny(caster + game::kActorTarget + 0xC, mode);
    if (g_aimLogs++ < 30)
        Log("reaction sync: our cast aims at %s (%s#%u, part %u, mode %u): sent with it", Model(target),
            g_host ? "our" : "host", id, *point, *mode);
}

void ReactionSyncCopyAim(std::uint16_t netId, std::uint16_t instance, std::uint32_t point, std::uint32_t mode) {
    g_copyAim = {netId, instance, point, mode};
}

bool ReactionSyncCopySpellTarget(int table, int index, std::uint64_t* args) {
    if (table != 2 || index != 23 || !CoopActive() || !MotionMirrorCopySpellRunning()) return false;
    const std::uintptr_t copy = PuppetCloneActor();
    if (!copy || ActorArg(args[0]) != copy) return false;  // about another actor: the game's own answer
    const CopyAim aim = g_copyAim;
    const std::uintptr_t enemy = !aim.netId ? 0 : g_host ? WorldSyncHostActor(aim.netId, aim.instance)
                                                         : WorldSyncBoundActor(aim.netId, aim.instance);
    __try {
        reinterpret_cast<PFN_TargetInit>(ExeBase() + game::kTargetInit)(g_copySelf);
        reinterpret_cast<PFN_TargetSet>(ExeBase() + game::kTargetSet)(g_copySelf, enemy ? enemy : copy, enemy ? aim.point : 0);
        g_copySelf[3] = enemy ? aim.mode : 2;  // the caster's mode; 2: the one SetTarget gives a player's own slot
        args[0] = kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(
                                 reinterpret_cast<std::uintptr_t>(g_copySelf));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;  // the game's own answer
    }
    if (g_selfAsks++ < 40) {
        float at[3] = {};
        if (enemy) {
            for (int i = 0; i < 3; ++i) ReadAny(enemy + game::kActorPlace + 4 * i, &at[i]);
            Log("reaction sync: the copy's spell asked for its caster's target (2/23): the caster's aim given, %s "
                "(%s#%u, part %u, mode %u) at (%.0f, %.0f, %.0f) (#%u)", Model(enemy), g_host ? "our" : "host",
                aim.netId, aim.point, aim.mode, at[0], at[1], at[2], g_selfAsks);
        } else {
            Log("reaction sync: the copy's spell asked for its caster's target (2/23): the copy given (%s) (#%u)",
                aim.netId ? "its aim isn't here: killed, gone or unknown" : "no enemy aimed: none, itself or Cure",
                g_selfAsks);
        }
    }
    return true;
}

// Host: the game's own 1/`index` call (165 or 237) with our Sora as the player, so it fills our menu. False: no real
// call or no Sora of ours (nothing done).
bool CallForOurSora(int index, std::uint64_t* args) {
    auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, index));
    const std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    if (!fn || !sora) return false;
    auto* player = reinterpret_cast<std::uintptr_t*>(ExeBase() + game::kPlayerPtr);
    const std::uintptr_t saved = *player;
    *player = sora;
    __try {
        fn(args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    *player = saved;
    return true;
}

// Host: a kSoraStocks boss's 1/165 of its spending RC (its thread's, each frame while its count is above 0): each Sora
// is offered it with its own count, a Sora with none isn't (TODO 1.393). Always handled here: never the game's own call,
// which would give its player the sum.
void SoraStockOffer(std::uintptr_t boss, const std::uint64_t* args) {
    SoraStock* s = StockOf(boss, false);
    const std::int32_t ours = s ? s->mine[0] : 0, theirs = s ? s->mine[1] : 0;
    if (ours > 0) {
        std::uint64_t a[4];
        std::memcpy(a, args, sizeof(a));  // 1/165 takes 4: slot, command, its source, the count
        a[3] = (a[3] & 0xFFFFFFFF00000000ull) | static_cast<std::uint32_t>(ours);  // its type tag kept
        CallForOurSora(165, a);
    }
    std::uint16_t instance = 0;
    const std::uint16_t netId = WorldSyncNetIdOf(boss, &instance);
    if (theirs <= 0 || !netId) return;
    const std::uint16_t cmds[4] = {static_cast<std::uint16_t>(args[0]), static_cast<std::uint16_t>(args[1]),
                                   static_cast<std::uint16_t>(theirs), kStock};
    ++g_held;
    if (NoteOffer(netId, instance, 165, cmds, 0, g_offersSent) && s->logs++ < 400)
        Log("reaction sync: %s (host#%u) offers command %u: ours with %d, the friend's with %d (kSoraStocks, offer #%u)",
            Model(boss), netId, cmds[1], ours, theirs, g_offerNo);
}

bool ReactionSyncHolds(int table, int index, const std::uint64_t* args) {
    if (g_on && CoopActive() && KeptActCleared(table, index, args)) return true;  // a boss's kept act (kKeptActs)
    if (g_on && table == 1 && (index == 359 || index == 360) && CoopActive()) return BookCall(index, ActorArg(args[0]));
    if (!g_on || table != 1 || (index != 237 && index != 165) || !CoopActive()) return false;
    std::uintptr_t boss = ActorArg(args[index == 237 ? 4 : 2]);
    if (!boss) return false;
    if (!g_host) {  // our bound copy's own book's menu (BookCall): dropped
        if (!BookIs(g_copyBook, boss)) return false;
        if (g_copyBookDrops++ < 4)
            Log("reaction sync: our copy of %s's own 1/%d in its own book: dropped (%u so far)", Model(boss), index,
                g_copyBookDrops);
        return true;
    }
    NoteBusy(boss);
    if (index == 165) {  // a kSoraStocks boss's spending RC, while we count it: each Sora's own (TODO 1.393)
        const SoraStockRow* row = SoraStockRowOf(boss);
        if (row && static_cast<std::uint16_t>(args[1]) == row->spend && StockOf(boss, false)) {
            SoraStockOffer(boss, args);
            return true;
        }
    }
    std::uintptr_t copy = PuppetCloneActor();
    if (!copy) return false;
    auto* player = reinterpret_cast<std::uintptr_t*>(ExeBase() + game::kPlayerPtr);
    const char* why = "";
    int to = BookOwner(boss);  // before the grab rules: a script of his may hold the other one (TODO 1.502)
    if (to) why = "its book holds that player";
    else to = OfferTo(boss, &why);  // 1 our Sora, 2 the friend's copy, 0 the script's player
    if (to == 0 && *player != copy) return false;  // ours: as the game does it
    std::uint16_t instance = 0;
    std::uint16_t netId = WorldSyncNetIdOf(boss, &instance);
    if (to == 1) {  // ours, in our menu with our Sora as the player
        // The friend's earlier offers from this boss no longer count (its menu may keep a 1/165 slot a while); its
        // attacks' offers go on by their own check (OfferAttackCommands).
        for (Offer& o : g_offers)
            if (netId && o.no && o.netId == netId && !o.attack) o.frame = 0;
        if (*player != copy) return false;
        if (!CallForOurSora(index, const_cast<std::uint64_t*>(args))) return false;  // the game's own call, with the copy
        if (g_hookedLogs++ < 40)
            Log("reaction sync: %s offers command %u while its script sees the friend's copy, but %s: put into our "
                "menu", Model(boss), static_cast<unsigned>(index == 237 ? args[0] : args[1]), why);
        return true;
    }
    if (!netId) return false;  // not tracked by world sync: the host's menu, as before
    std::uint16_t cmds[4] = {};
    if (index == 237)
        for (int i = 0; i < 4; ++i) cmds[i] = static_cast<std::uint16_t>(args[i]);
    else  // slot, command, flag
        cmds[0] = static_cast<std::uint16_t>(args[0]), cmds[1] = static_cast<std::uint16_t>(args[1]),
        cmds[2] = static_cast<std::uint16_t>(args[3]);
    std::uint16_t call = static_cast<std::uint16_t>(index);
    bool changed = NoteOffer(netId, instance, call, cmds, 0, g_offersSent);
    ++g_held;
    if (changed && g_logs < 40) {
        ++g_logs;
        if (call == 237)
            Log("reaction sync: %s (host#%u) offers commands %u/%u/%u/%u to the friend's copy%s%s: sent to the friend, "
                "not in our menu (offer #%u)", Model(boss), netId, cmds[0], cmds[1], cmds[2], cmds[3], *why ? ", " : "",
                why, g_offerNo);
        else
            Log("reaction sync: %s (host#%u) offers command %u in slot %u to the friend's copy%s%s: sent to the "
                "friend, not in our menu (offer #%u)", Model(boss), netId, cmds[1], cmds[0], *why ? ", " : "", why,
                g_offerNo);
    }
    return true;
}

void ReactionSyncOurTalk(std::uintptr_t sora, std::uint32_t type) {
    if (!g_on || g_host || (type != kExamineType && type != kTalkType)) return;
    std::uintptr_t menu = 0;
    std::uint32_t with = 0;  // the picked command's target, as the game's own task reads it (exe+0x401410, exe+0x4012C0)
    if (!ReadAny(sora + game::kActorMenu, &menu) || !menu || !ReadAny(menu + 0x10, &with)) return;
    const live::Held held = live::TakeActor(DecodeHandle(with));
    if (!held.at) return;
    g_talk = {held, WorldSyncIsNpc(held.at) && WorldSyncBoundTo(held.at, nullptr) != 0, true, g_frame};
    Log("reaction sync: we talk to our %s (type 0x%X): %sit isn't removed before the end", Model(held.at), type,
        g_talk.npc ? "it runs its own brain for it, in our game only; " : "");
}

bool ReactionSyncOwnBrain(std::uintptr_t actor) {
    return g_on && !g_host && actor && (actor == g_own || (g_talk.npc && TalkedTo(actor)));
}

bool ReactionSyncTalkHolds(std::uintptr_t actor) { return g_on && !g_host && g_talk.open && TalkedTo(actor); }

bool ReactionSyncHoldsUs(std::uint16_t netId, std::uint16_t instance) {
    return g_on && !g_host && netId &&
           (GrabSyncOurSoraHeldBy(netId, instance) ||
            (netId == g_ourUseNet && instance == g_ourUseInst &&
             GetTickCount64() - g_ourUseMs < (LateFrames() + kPressLateFrames) * 1000 / 60));
}

bool ReactionSyncKeepsPress(std::uint16_t cmd) {
    if (!g_on || g_host) return false;
    // The host's game leaps in the frame of the press and refuses the next ones; our Sora leaps a round trip later. Always
    // shorter than the 1.34 s to the next Jump (F1761).
    if (g_mashCmd != cmd || GetTickCount64() - g_ourUseMs >= (LateFrames() + kPressLateFrames) * 1000 / 60) return false;
    for (const Offer& o : g_offers) {
        if (!o.no || o.call != 165 || o.cmds[3] != kStock || o.cmds[1] != cmd || g_frame - o.frame > kOfferCapFrames) continue;
        static int logs = 0;
        if (logs++ < 80)
            Log("reaction sync: our command %u refused here, its count kept: our last one is on its way (kSoraStocks, offer #%u)",
                cmd, o.no);
        return true;
    }
    return false;
}

bool ReactionSyncOurUseWaits(std::uint32_t mark) {
    if (!g_on || g_host || !g_ourUseMs || GetTickCount64() - g_ourUseMs >= kOurUseWaitMs) return false;
    // The host had run a press of our mash before its hit: its game hit our copy after our press (TODO 1.395).
    return !mark || static_cast<std::int32_t>(mark - g_mashSeq) < 0;
}

bool ReactionSyncAnswersUs(std::uintptr_t attacker) {
    std::uint16_t inst = 0;
    return g_on && !g_host && g_ourUseNet && GetTickCount64() - g_ourUseMs < kAnswerMs && WorldSyncIsNpc(attacker) &&
           WorldSyncBoundTo(attacker, &inst) == g_ourUseNet && inst == g_ourUseInst;
}

std::uint32_t ReactionSyncHitMark() {
    if (!g_on || !g_host || !g_friendRanSeq) return 0;
    // Grabs and captures keep the friend's void (your pick, TODO 1.395): no mark while one holds the copy.
    const std::uintptr_t copy = PuppetCloneActor();
    std::uintptr_t hook = 0;
    if (!copy || !ReadAny(copy + game::kActorHook, &hook) || hook || g_friendUsed.held || GrabSyncCopyHeld() ||
        GrabSyncCapturesCopy(g_friendUsed.boss))
        return 0;
    return g_friendRanSeq;
}

void ReactionSyncOnScene(const char* name) {
    if (!g_on || g_host || !g_own || !name) return;
    if (std::strncmp(name, g_ownScene, std::strlen(g_ownScene)) == 0) g_ownLast = g_frame;
}

// Host: a hit applied to a player (puppet.cpp's HookApplyHit): the first of Data Zexion's own hits on a player in his
// 1/359's frame names his book's owner (TODO 1.382).
void ReactionSyncNoteHit(std::uintptr_t victim, std::uintptr_t hit) {
    if (!g_on || !g_host || !g_book.netId || g_frame - g_book.started > 1 || !victim || !hit) return;
    std::uint32_t by = 0;
    std::uintptr_t sora = 0;
    if (!ReadAny(hit + 0x10, &by) || !ReadAny(ExeBase() + game::kListHead, &sora)) return;  // +0x10: its attacker
    const int who = victim == sora ? 1 : victim == PuppetCloneActor() ? 2 : 0;
    if (!who || !BookIs(g_book, DecodeHandle(by))) return;
    if (g_book.owner) {
        if (g_book.owner != who && g_bookLogs++ < 40)
            Log("reaction sync: the book's hit landed on both players in its frame: its menu stays with the first's");
        return;
    }
    g_book.owner = who;
    if (g_bookLogs++ < 40)
        Log("reaction sync: the book's hit landed on %s: its menu stays there until the 1/360 (your pick 'The hit "
            "player')", who == 1 ? "our Sora" : "the friend's copy");
    const std::uint16_t on[4] = {1};
    if (who == 2) Send(kBook, g_book.netId, g_book.instance, 0, on);
    else if (!g_book.look) g_book.look = RunBookLook(true, DecodeHandle(by));
}

int ReactionSyncPlayerOf(std::uintptr_t source) {
    const char* why = "";
    return g_on && g_host && source ? OfferTo(source, &why) : 0;
}

bool ReactionSyncBusy(std::uintptr_t boss) {
    for (int i = 0; i < 4; ++i)
        if (g_busy[i] == boss && g_frame - g_busyFrame[i] <= kBusyFrames) return true;
    return false;
}

void ReactionSyncOnPeerRestart() {
    g_peerLock = {};
    g_look = {0, 0, 0, false, g_look.on};  // the book of the game that ended: off next frame
}

void ReactionSyncAfterMenu(std::uintptr_t menu) {
    if (g_on && !g_host) PlaceRcIcon(menu);
}

void ReactionSyncOnPacket(const char* buf, int n) {
    if (!g_on || n != static_cast<int>(sizeof(Packet))) return;
    Packet p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.version != kVersion || p.build != AvatarLinkBuild()) return;
    if (p.kind == kOfferEnd && !g_host) {
        // An end names its offer (numbers only grow): it ends our record of its source if that is the one we have,
        // or a newer one whose offer packets haven't come (a late copy of it is dropped below).
        if (p.call != 237 && p.call != 165) return;
        Offer* o = CurrentOffer(p.netId, p.instance, p.call, p.cmds[0]);
        if (o && g_frame - o->frame > kUseFramesOnce) *o = Offer{};  // quiet that long: anew (the host may restart)
        if (o && p.offer < o->no) return;  // a replaced offer's end: we have the newer one
        if (!o) o = FreeOffer();
        if (!o->no) o->netId = p.netId, o->instance = p.instance, o->call = p.call, o->frame = g_frame;
        if (p.offer > o->no) o->no = p.offer, o->used = 0, std::memcpy(o->cmds, p.cmds, sizeof(p.cmds));
        if (!o->ended && g_logs++ < 40)
            Log("reaction sync: the host's boss host#%u offers us nothing now by 1/%u (offer #%u)", p.netId, p.call,
                p.offer);
        o->ended = true;
    } else if (p.kind == kOffer && !g_host) {
        if (p.call != 237 && p.call != 165) return;
        Offer* o = CurrentOffer(p.netId, p.instance, p.call, p.cmds[0]);
        if (o && g_frame - o->frame > kUseFramesOnce) *o = Offer{};  // quiet that long: anew (the host may restart)
        if (o && (p.offer < o->no || (p.offer == o->no && o->ended))) return;  // older, or sent before its end
        if (!o) o = FreeOffer();
        bool changed = !o->no || std::memcmp(o->cmds, p.cmds, sizeof(p.cmds)) != 0;
        const std::uint64_t pressed = g_frame - o->used;
        if (p.offer != o->no) {
            o->used = 0;  // another offer: live
        } else if (o->used && pressed > LateFrames() + kUseGiveUpMs * 60 / 1000) {
            // The one we pressed, never run (see Offer). Not before the link gives that press up: a second one would run too.
            o->used = 0;
            static int logs = 0;
            if (logs++ < 40)
                Log("reaction sync: the host still offers command %u (offer #%u) %llu frames after our press: not run "
                    "there, so it is ours to press again", p.cmds[1], p.offer, static_cast<unsigned long long>(pressed));
        }
        o->ended = false;
        o->netId = p.netId;
        o->instance = p.instance;
        o->call = p.call;
        std::memcpy(o->cmds, p.cmds, sizeof(p.cmds));
        std::memcpy(o->at, p.at, sizeof(p.at));
        o->frame = g_frame;
        o->no = p.offer;
        if (changed && g_logs < 40) {
            ++g_logs;
            if (p.call == 237)
                Log("reaction sync: the host's boss host#%u offers us commands %u/%u/%u/%u (offer #%u)", p.netId,
                    p.cmds[0], p.cmds[1], p.cmds[2], p.cmds[3], p.offer);
            else
                Log("reaction sync: the host's boss host#%u offers us command %u in slot %u (offer #%u)", p.netId,
                    p.cmds[1], p.cmds[0], p.offer);
        }
    } else if (p.kind == kBook && !g_host) {
        if (p.seq > g_look.seq || g_look.seq - p.seq > 1000000)
            g_look = {p.netId, p.instance, p.seq, p.cmds[0] == 1, g_look.on};
    } else if (p.kind == kLock && g_host) {
        if (p.seq > g_peerLock.seq || g_peerLock.seq - p.seq > 1000000)
            g_peerLock = {p.netId, p.instance, p.cmds[0], p.seq, g_frame};
    } else if (p.kind == kUse && g_host) {
        if (g_use.pending && g_use.netId == p.netId && g_use.cmd == p.cmds[0] &&
            (p.netId || g_use.instance == p.instance)) {  // the same use, again
            // shortcut: a real repeat that comes while the last press still waits (the lead, the motion offer, the
            // hold's frame) is taken as that press, not queued. Upgrade: a queue of uses, if these lines show up.
            static std::uint32_t merged = 0;
            if (merged++ < 40)
                Log("reaction sync: the friend's command %u came again while its last press waits: taken as that press "
                    "(%u so far)", p.cmds[0], merged);
            return;
        }
        g_use = {p.netId, p.instance, p.cmds[0], true, p.cmds[1] == 1 || p.cmds[1] == 2, p.cmds[2], p.cmds[3] == 1,
                 g_frame, p.offer, WorldSyncEpoch(), p.cmds[1] == 2, p.seq};
        if (p.seq < g_friendRanSeq) g_friendRanSeq = 0;  // the friend's game started again: its numbers start over
    }
}

// Research trace (TODO 1.85, Data Xigbar's second 598 never offered in the friend's game): our Sora's reaction chain
// (+0x638 = the command a chained one needs, +0x18C bit 21 its window, bit 17 an offer from a motion trigger,
// exe+0x40D810 types 0x14 / 0x1A) and the command in its menu's slot 1 override record (menu = Sora+0xDD0, slot 1 at
// +0x9D4, command at +2; exe+0x3B2850, what 1/165 and a trigger 0x14 fill; the per-frame offers of exe+0x4081C0 are
// kept elsewhere, so it reads 0 for them), logged when they change, with the motion (and each motion change during a
// grab, +0x18C bit 14). KH2COOP_RC_TRACE=0 turns it off.
namespace {
// A player-class actor's command menu (+0xDD0), else 0 (TODO 1.209): in a cutscene's first frames the player's place
// can hold a scene object (`F_EX000`, `PRIZE`) or nothing, and the menu code reads +0xDD0 off it (L1521).
std::uintptr_t PlayerMenu(std::uintptr_t player) {
    std::uintptr_t exe = ExeBase(), row = 0, menu = 0;
    std::uint8_t type = 0xFF;  // the object table row's +4: 0 = player class (puppet.cpp kObjType)
    if (!player || !ReadAny(player + 0x918, &row) || row <= exe || row >= exe + 0x3000000 || !ReadAny(row + 4, &type) ||
        type != 0 || !ReadAny(player + 0xDD0, &menu) || !Readable(menu + 0x9D4, 4))
        return 0;
    return menu;
}
}  // namespace

int g_rcTrace = -1;
std::uint32_t g_rcTraceLines = 0, g_rcTraceFaults = 0;
struct RcState {
    std::uint32_t chain, flags, motion;
    std::uint16_t slot;
} g_rcLast{};

// In our Sora's grab (TODO 1.376): the checks the game's per-frame RC update makes for our Sora (exe+0x4081C0's own
// gates, then each actor's collision rows of kind 5 / 14 in exe+0x407DE0), logged when they change, to see why a
// prompt the other game shows is missing here (Data Roxas's Reversal 675 on his part 14, F1138). Log only.
char g_rowsLast[700] = "";  // room for a boss's several RC rows
std::uint32_t g_rowsLines = 0;
void RcRowsTrace(std::uintptr_t sora) {
    if (g_rowsLines >= 300) return;
    const std::uintptr_t exe = ExeBase();
    const std::uintptr_t body = reinterpret_cast<PFN_Collision>(exe + kCollision)(sora, 1, -1);
    alignas(16) std::uint32_t me[16] = {};
    if (body) reinterpret_cast<PFN_ShapeOf>(exe + kShapeOf)(me, sora, body);
    std::uintptr_t limit = 0;
    std::uint32_t flags = 0, window = 0, chain = 0, kindAt = 0, e14 = 0;
    std::uint8_t state = 0xFF;
    ReadAny(exe + game::kRunningLimit, &limit);
    ReadAny(sora + 0x6C8, &flags);
    ReadAny(sora + 0x18C, &window);
    ReadAny(sora + 0x638, &chain);
    ReadAny(sora + 0xE14, &e14);
    // The state exe+0x3B6A10 (kCmdUsable) reads: byte +7 of the object at handle +8; 1 / 0xE / 0x14 / 0x1B refuse a
    // command with flag 0x400 / 0x800 / 0x1000 / 0x2000 (+0x6C8 bit 24 with +0xE14 set: flag 0x8000). Ghidra only.
    if (ReadAny(sora + 8, &kindAt) && DecodeHandle(kindAt)) ReadAny(DecodeHandle(kindAt) + 7, &state);
    char text[sizeof(g_rowsLast)];
    int n = std::snprintf(text, sizeof(text),
                          "ours left out %d, Limit %d, +0x6C8 bit 25 %d, body %d, state 0x%X (+0x6C8 bit 24 %d, "
                          "+0xE14 %u);",
                          reinterpret_cast<PFN_ActorCheck>(exe + game::kRcListSkips)(sora) ? 1 : 0, limit ? 1 : 0,
                          (flags >> 25) & 1, body ? 1 : 0, state, (flags >> 24) & 1, e14);
    std::uint32_t next = 0;
    for (std::uintptr_t a = sora; a && n < static_cast<int>(sizeof(text)) - 80;
         a = ReadAny(a + game::kNextActor, &next) ? DecodeHandle(next) : 0) {
        std::uintptr_t data = 0;
        std::int32_t count = 0;
        if (a == sora || !WorldSyncShared(a) || !ReadAny(a + game::kActorCollision, &data) || !data ||
            !ReadAny(data, &count))
            continue;
        if (reinterpret_cast<PFN_ActorCheck>(exe + game::kRcListSkips)(a)) {  // the game doesn't ask about it: nor do we
            n += std::snprintf(text + n, sizeof(text) - n, " %s left out;", Model(a));
            continue;
        }
        for (std::int32_t k = 0; k < count && k < 64 && n < static_cast<int>(sizeof(text)) - 80; ++k) {
            const std::uintptr_t row = data + 0x40 + 0x14 * k;
            std::uint8_t group = 0, kind = 0;
            std::uint16_t c = 0;
            std::uint32_t cmd = 0;
            std::uintptr_t ride = 0;
            if (!ReadAny(row, &group) || !ReadAny(row + 2, &c) || !ReadAny(row + 4, &kind) || (kind != 5 && kind != 14))
                continue;
            if (kind != 5) ReadAny(a + 0xCF0, &cmd);
            else if (c == 0x83 && ReadAny(a + 0x9F0, &ride) && ride) cmd = ReadAt<std::uint16_t>(ride + 0x2C);
            else cmd = c;
            const std::uintptr_t entry = cmd ? reinterpret_cast<PFN_CmdEntry>(exe + kCmdEntry)(static_cast<int>(cmd)) : 0;
            if (!entry) continue;
            const std::uint32_t cf = ReadAt<std::uint32_t>(entry + 0xC);
            const bool on = reinterpret_cast<PFN_CommandOn>(exe + game::kRcCommandOn)(a, cmd, group);
            const bool chainOk = !(cf & 0x40) || (((window >> 21) & 1) && chain == ReadAt<std::uint16_t>(entry + 0x22));
            const bool mode = !ReadAt<std::uint32_t>(exe + game::kBattle) || (cf & 0x10);
            const bool usable = reinterpret_cast<PFN_CmdUsable>(exe + kCmdUsable)(entry, sora) != 0;
            alignas(16) std::uint32_t shape[16] = {};
            shape[9] = 0x3F800000;  // 1.0f, as exe+0x407DE0 sets it before the shape is made
            reinterpret_cast<PFN_ShapeOf>(exe + kShapeOf)(shape, a, row);
            const bool meets = body && reinterpret_cast<PFN_ShapesMeet>(exe + kShapesMeet)(shape, me);
            n += std::snprintf(text + n, sizeof(text) - n, " %s part %u cmd %u on %d chain %d mode %d usable %d reach %d;",
                               Model(a), group, cmd, on, chainOk, mode, usable, meets);
        }
    }
    if (!std::strcmp(text, g_rowsLast)) return;
    std::memcpy(g_rowsLast, text, sizeof(text));
    ++g_rowsLines;
    Log("rc trace: in our grab: %s", text);
}

void RcTrace() {
    if (g_rcTrace < 0) {
        g_rcTrace = EnvInt("KH2COOP_RC_TRACE", 1);
        Log("rc trace: %s (our Sora's reaction chain and slot 1, TODO 1.85)", g_rcTrace ? "on" : "off");
    }
    if (!g_rcTrace || g_rcTraceLines >= 600) return;
    __try {
        std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
        std::uintptr_t menu = PlayerMenu(sora);
        if (!menu) return;
        std::uint32_t flags = ReadAt<std::uint32_t>(sora + 0x18C);
        RcState now{ReadAt<std::uint32_t>(sora + 0x638), flags & ((1u << 21) | (1u << 17) | (1u << 14)),
                    ReadAt<std::uint32_t>(sora + 0x180), menu ? ReadAt<std::uint16_t>(menu + 0x9D4 + 2) : std::uint16_t{0}};
        bool grab = (flags >> 14) & 1;
        if (grab) RcRowsTrace(sora);
        if (now.chain == g_rcLast.chain && now.flags == g_rcLast.flags && now.slot == g_rcLast.slot &&
            (!grab || now.motion == g_rcLast.motion)) {
            g_rcLast.motion = now.motion;
            return;
        }
        g_rcLast = now;
        ++g_rcTraceLines;
        Log("rc trace: our Sora motion %u%s, chain +0x638 %u, window (bit 21) %d, trigger offer (bit 17) %d, slot 1 "
            "override command %u", now.motion, grab ? " (in a grab)" : "", now.chain, (flags >> 21) & 1, (flags >> 17) & 1,
            now.slot);
    } __except (EXCEPTION_EXECUTE_HANDLER) {  // e.g. during a load: this frame only (it turned the trace off for good)
        if (g_rcTraceFaults++ == 0) Log("rc trace: a read failed (skipped; later ones not logged)");
    }
}

namespace {
// Host: a player's use stays theirs while a script holds that player (see the top of this file).
void KeepUseWhileHeld(Used& u, std::uintptr_t player, const char* who) {
    if (!u.boss || !player || g_frame - u.frame > kUseFrames) return;
    // A boss's capture with no hook holds as well: Axel's Overtaker and Clear Light (F1411) ran for both players at once, and
    // twice for one (issue 12, TODO 1.551). What both may do at once is in kBothRcs.
    std::uintptr_t hook = 0;
    if (!ReadAny(player + game::kActorHook, &hook) ||
        (!hook && (Model(u.boss)[0] != 'B' || !GrabSyncCapturing(u.boss, player == PuppetCloneActor()))))
        return;
    u.frame = g_frame;
    if (!u.held) {
        u.held = true;
        Log("reaction sync: command %u on %s stays %s while a script holds them (the other player's press of any "
            "command on it is dropped until %llu frames after%s)", u.cmd, Model(u.boss), who,
            static_cast<unsigned long long>(kUseFrames),
            ForBothPlayers(u.boss, u.cmd) ? "; not this command: both players may use it, kBothRcs" : "");
    }
}
}  // namespace

bool ReactionSyncUsedLately(std::uintptr_t boss, std::uint64_t frames) {
    return boss && ((g_hostUsed.boss == boss && g_frame - g_hostUsed.pressed < frames) ||
                    (g_friendUsed.boss == boss && g_frame - g_friendUsed.pressed < frames));
}

int ReactionSyncRcUser(std::uintptr_t boss) {
    if (!g_on || !g_host || !boss) return 0;
    // A use's frame is its press, then each frame a script holds that player after it (KeepUseWhileHeld).
    bool ours = g_hostUsed.boss == boss && g_frame - g_hostUsed.frame <= 1;
    bool theirs = g_friendUsed.boss == boss && g_frame - g_friendUsed.frame <= 1;
    if (ours && theirs) return g_hostUsed.frame >= g_friendUsed.frame ? 1 : 2;
    return ours ? 1 : theirs ? 2 : 0;
}

bool ReactionSyncBothPressNow(std::uintptr_t boss, int player) {
    const Used& u = player == 2 ? g_friendUsed : g_hostUsed;
    return g_on && g_host && boss && u.boss == boss && u.pressed == g_frame && ForBothPlayers(boss, u.cmd);
}

bool ReactionSyncBothJump(std::uintptr_t boss) {
    return g_on && g_host && SoraStockRowOf(boss) && GrabSyncCapturing(boss, false) && GrabSyncCapturing(boss, true);
}

void ReactionSyncFrame() {
    if (!g_on) return;
    ++g_frame;
    RcTrace();
    if (g_host) {
        KeepUseWhileHeld(g_hostUsed, ReadAt<std::uintptr_t>(ExeBase() + game::kListHead), "our player's");
        if (PuppetCopyPaused()) ++g_friendUsed.frame;  // stands still in a pause, as the hold's own clocks do (TODO 1.547)
        KeepUseWhileHeld(g_friendUsed, PuppetCloneActor(), "the friend's");
        SoraStockFrame();
    } else if (CoopActive()) {
        SendOurLock();
    }
    if (g_own) {
        const char* why = !WorldSyncBoundTo(g_own, nullptr)          ? "no longer bound"
                          : g_frame - g_ownLast > kOwnQuietFrames   ? "its scenes are over"
                          : g_frame - g_ownSince > kOwnMaxFrames    ? "time limit"
                                                                    : nullptr;
        if (why) {
            Log("reaction sync: our %s goes back to the host's brain (%s, after %llu frames)", Model(g_own), why,
                static_cast<unsigned long long>(g_frame - g_ownSince));
            g_own = 0;
        }
    }
    if (g_talk.with.at) {
        const auto frames = static_cast<unsigned long long>(g_frame - g_talk.frame);
        if (!TalkedTo(g_talk.with.at)) {  // gone, or another room
            g_talk = {};
        } else if (g_talk.open && frames > 1 && !(ReadExe<std::uint32_t>(game::kFrozenGroups) & 1)) {
            Log("reaction sync: our talk with %s is over (%llu frames)", Model(g_talk.with.at), frames);
            g_talk.open = false;
            g_talk.frame = g_frame;
        } else if (!g_talk.open && frames > kAfterTalkFrames) {
            g_talk = {};  // the host's brain again
        }
    }
    if (g_host) {
        BookFrame();
        NoteCopyWindow();  // before RunUse below
        OfferAttackCommands();
        for (Offer& o : g_offers)  // each source's current offer the boss stopped making (a replaced one has none)
            if (o.out && g_frame - o.frame > kOfferFrames) {
                Send(kOfferEnd, o.netId, o.instance, o.call, o.cmds, o.no);
                o.out = false;
            }
        if (g_use.pending && !WaitForCopyOffer()) RunUse();
    } else {
        BookLookFrame();
        std::uintptr_t player = 0;  // the game's 1/165 and 1/237 read its menu with no check (exe+0x430067)
        const bool menu = ReadAny(ExeBase() + game::kPlayerPtr, &player) && PlayerMenu(player);
        for (Offer& o : g_offers) {  // every live offer: Zexion's Turn (1/165 slot 1) and his page (1/237) both
            if (!o.no) continue;
            // A script's one-time offer during the host's grab of us stays until the let go: it comes once per jump,
            // ~0.5 s before our Sora's own window opens (TODO 1.144, F398). Not an attack's (cmds[3]): that comes
            // again while it lives and ends with the host's end; kept, it showed Groundshaker's Leap after the host's
            // last (1.337).
            const bool onceHeld = o.call == 165 && !o.cmds[3] && GrabSyncOurSoraHeld();  // its end doesn't count
            const std::uint64_t keep = onceHeld ? kUseFramesOnce : kOfferCapFrames;
            if (!o.ended && !onceHeld && g_frame - o.frame == keep + 1)
                Log("reaction sync: no word on the host's offer #%u (host#%u) for %llu frames: taken as over", o.no,
                    o.netId, static_cast<unsigned long long>(keep));
            if (o.used || (o.ended && !onceHeld) || g_frame - o.frame > keep || !menu) continue;  // our press does
            // Not in our own Limit: the boss's script asks 10/19 (is it in a Limit?) first and offers its player none then, but for the copy it
            // hears 'no Limit' (Xemnas's Reversal took Session's button; issue 12, TODO 1.555).
            if (LimitSyncOurLimit()) continue;
            std::uintptr_t boss = WorldSyncBoundActor(o.netId, o.instance);
            auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, o.call));
            if (!boss || !fn || !WorldSyncSkipsBrain(boss)) continue;
            std::uint64_t args[16] = {};
            std::uint64_t handle = kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(boss);
            if (o.call == 237) {
                for (int i = 0; i < 4; ++i) args[i] = kTagInt | o.cmds[i];
                args[4] = handle;
            } else {  // (slot, command, source, flag)
                args[0] = kTagInt | o.cmds[0];
                args[1] = kTagInt | o.cmds[1];
                args[2] = handle;
                args[3] = kTagInt | o.cmds[2];
            }
            __try {
                // Dead in the host's game, this enemy is already being taken away there, and the menu doesn't ask such a
                // target whether it takes RCs (exe+0x408080). Ours waits with its death, so the 'no RCs' mark its script
                // set as it died (bit 6, exe+0x3BA4C0) would refuse the offer (TODO 1.492).
                if (WorldSyncDeathWaits(boss)) *reinterpret_cast<std::uint32_t*>(boss + game::kActorState) &= ~0x40u;
                fn(args);
                ++g_offersApplied;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                Log("reaction sync: putting the host's offer #%u into our menu failed (exception); dropped", o.no);
                o = Offer{};
            }
        }
    }
    if (g_frame - g_statsFrame >= 600 &&
        (g_held || g_offersApplied || g_usesSent || g_usesRun || g_usesRefused || g_atkOffers)) {
        g_statsFrame = g_frame;
        Log("reaction sync: so far %u offers held back for the friend (%u packets), %u offers put into our menu (one a "
            "frame each), uses sent %u, run %u (from the friend's own list %u, with our attack %u, on an offer over "
            "here %u), refused %u (an offer over too long %u), dropped for the other's first press %u; attack command "
            "offers sent %u; the copy's lock-on asked %u (a target given %u), our lock-on sent %u", g_held,
            g_offersSent, g_offersApplied, g_usesSent, g_usesRun, g_ownListRun, g_atkSecond, g_lateRuns, g_usesRefused,
            g_lateRefused, g_firstPressDrops, g_atkOffers, g_lockAsks, g_lockGiven, g_lockSends);
    }
}

bool ReactionSyncStartsForBoth(std::uintptr_t on, std::uint32_t cmd) {
    if (!g_on || !g_bothStarts || !on) return false;
    for (const BothStart& row : kBothStarts)
        if (cmd == row.cmd && !std::strncmp(Model(on), row.model, std::strlen(row.model))) return true;
    return false;
}

bool ReactionSyncChallenger(std::uintptr_t actor) {
    return g_on && g_bothStarts && actor && !std::strncmp(Model(actor), "M_EX350_", 8);
}

std::uint64_t ReactionSyncBindFrames() { return LateFrames() / 2 + 7; }  // as RunUse's lead: 7 frames, 120 ms

// The menu's record of the picked command: menu+8 u16 id (0: none), +0xC flags, bit 4: picked by a press; the player's
// next tick (exe+0x3A89A0) runs it and sends signal 31 first.
bool ReactionSyncPress(std::uintptr_t sora, std::uint32_t cmd, std::uintptr_t target, std::uint32_t part) {
    constexpr std::uintptr_t kPicked = 8, kPickedFlags = 0xC;
    std::uintptr_t menu = 0;
    std::uint16_t busy = 0;
    const std::uintptr_t entry = reinterpret_cast<PFN_CmdEntry>(ExeBase() + kCmdEntry)(static_cast<int>(cmd));
    if (!entry || !ReadAny(sora + game::kActorMenu, &menu) || !menu || !ReadAny(menu + kPicked, &busy) || busy) return false;
    alignas(16) std::uint32_t info[8] {};
    reinterpret_cast<PFN_TargetInit>(ExeBase() + game::kTargetInit)(info);
    reinterpret_cast<PFN_TargetSet>(ExeBase() + game::kTargetSet)(info, target, part);
    if (!PuppetExecuteCommand(menu, entry, reinterpret_cast<std::uintptr_t>(info))) return false;
    *reinterpret_cast<std::uint8_t*>(menu + kPickedFlags) |= 0x10;
    return true;
}

}  // namespace kh2coop
