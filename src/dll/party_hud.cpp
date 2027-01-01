// Party HUD widget for the Sora copy (TODO 3.11).
//
// The HUD's party widgets (dk::GAUGE_FRIEND, two of them) show the actors in a
// three-entry list: {player, friend gauge 0, friend gauge 1}. AI party members
// add themselves when they're set up (exe+0x3C27F0, exe+0x3C35C0); the copy is
// a player-class actor and never does, so its widget stays hidden. Only HUD
// code reads the list (Ghidra 2026-10-09), so we add the copy to the empty
// entry ourselves while it's alive and take it out again when it goes.
//
// Its HP bar would read the copy's stat block (actor+0x5C0), which is our own
// Sora's. With COPY_HUD_HP the widget's per-frame update runs with the copy's
// stat pointer swapped to a stand-in block holding the peer's HP and max HP
// (from their packets) and full MP; game code outside the widget never sees it.
//
// While the peer is downed the widget shows the knocked-out look (face group 2, like Goofy's KO): the
// widget's state is re-read every frame from actor+0x9B8 bit 2 ("dead", exe+0x18E940), so that bit is
// set on the copy for the length of the widget's update only, with HP 0 in the stand-in block.
//
// The copy is only listed while the game has the HUD up for this room (our own Sora in entry 0) and the
// copy has a stat block: in the Cerberus cutscene room (Olympus 06/07) the game leaves the whole list
// empty and the copy's +0x5C0 is null; listing it there crashed both PCs at exe+0x182481 (the widget's
// refresh exe+0x182400 reads **(actor+0x5C0); two-PC test 2026-10-09).
//
// A third friend gauge (COPY_HUD_THIRD, default on; for the extra copy, which stands beside Donald and Goofy, so
// both of the game's friend gauges are taken): the HUD's own gauge class built once more right after the game
// builds its HUD (exe+0x16C3A0), in our memory, with the game's set-up call at index 2. That index puts it one
// gauge height above friend gauge 1 (the set-up moves a gauge up by height x index). Its 'group' (the id the HUD
// shows and hides parts by, gauge+0x34 + 3 + index) would be 6, the boss HP bar's, so the set-up runs with the
// base +0x34 = 2 instead of 1: group 7, flag word 4, list entry 3. The game's list has 3 entries and its flag
// words follow it, so the list getter and the flag test / clear hand out our own entry and flag word for those
// indexes. The HUD's global hide / pause bits (set per group for 3..6 only) are copied from friend gauge 1 to
// group 7 every frame. Destroyed (no free: our memory) right before the game takes its HUD down (exe+0x16C2B0).
// The copy always uses it (your pick 2026-11-14; before, it moved into a friend gauge a leaving companion freed, a
// jump). The stack stays packed the game's own way: friend gauge 1 slides down when gauge 0 empties and back up when
// it fills (exe+0x182730: sequence 0x49 / 0x4A on its root part +0x370, then the part's offset = height x place), so
// the third gauge does the same for the place it should have, the number of friend gauges in use (SlideThird).
// Hit shakes (TODO 3.18; L1499, L1500): the game's hit handler raises a gauge's hit events by the hit's kind, not by
// HP (bit 1 the common hit, sequence 0x46 on a friend gauge; bit 2, 0x45; bit 3, 0x44, the heaviest kind or a hit
// on a KO'd member), searching the 3-entry list for the victim. The game where a hit lands is the one that knows:
// each game notes the events its own gauges play (the gauge's flag clear, called once the test passed) and sends
// them: our Sora's with the pose, for the other game's gauge of our copy; the host's companions' with their status,
// for the friend's gauges of its copies of them, where the friend's own game's events (the same attack landing there
// too, or not) are dropped. A change of the peer's HP still raises 'HP changed' (bit 4: the bar and the face).

#include <windows.h>

#include <cstdint>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <intrin.h>

#include "avatar_link.hpp"
#include "common.hpp"
#include "downed.hpp"
#include "game.hpp"
#include "mickey_sync.hpp"
#include "party_hud.hpp"
#include "puppet.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

// Leads (VERIFIED_OFFSETS.md, Ghidra 2026-10-09).
constexpr std::uintptr_t kHudFlags = 0xABD000;  // u32[3]; bit 0 = entry changed (the widget re-reads it)
// Bit 4 = HP changed: ApplyStatDelta raises it (exe+0x168870 from exe+0x3D2F55); the widget then re-reads
// the HP and switches its face to the low-HP look or back (vtable +0x48, exe+0x182360). The copy's HP
// never changes in our game, so we raise it when the peer's HP does.
constexpr std::uint32_t kFlagHpChanged = 0x10;
constexpr std::uint8_t kHudSetBytes[] = {0x48, 0x63, 0xC1, 0x48, 0x8D, 0x0D, 0x8E, 0x47, 0x95, 0x00};
constexpr std::uintptr_t kHudClear = 0x168970;  // (i): entry 0 + changed bit
constexpr std::uint8_t kHudClearBytes[] = {0x48, 0x63, 0xC1, 0x48, 0x8D, 0x0D, 0x6E, 0x46, 0x95, 0x00};
// dk::GAUGE_FRIEND vtable +8: per-frame update. It first handles the entry's event bits (refresh,
// damage...), then fills the HP/MP bars from the shown actor (gauge+0x40) -> +0x5C0 stat block.
constexpr std::uintptr_t kGaugeUpdate = 0x182730;
constexpr std::uint8_t kGaugeUpdateBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9};
constexpr std::uintptr_t kGaugeActor = 0x40, kGaugeHp = 0x30;  // the HP it read last (+0x2C: the one before a hit)
// shortcut: the gauge's hit animation is taken as over after 30 frames; read the gauge's own state if a number still lags.
constexpr int kHitFrames = 30;
// The player's own gauge (vtable exe+0x5B2100) +8 update (lead 'The player's own gauge, its KO face and the low-HP
// beep', disasm 2026-10-18): KO state from actor+0x9B8 bit 2 first, then the beep: dead -> stopped, else low HP ->
// started. Our downed Sora gets the bit for this update only (your pick: red face, no beep; the game sees it alive).
constexpr std::uintptr_t kPlayerGaugeUpdate = 0x181270;
constexpr std::uint8_t kPlayerGaugeUpdateBytes[] = {0x40, 0x53, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x48, 0x4C, 0x8B, 0xF1};
constexpr std::uint32_t kStatBlock = 0x278;     // party stat slot stride
constexpr std::uint32_t kStatMp = 0x180, kStatMaxMp = 0x184;
constexpr std::uint32_t kFlagDead = 0x4;
// Face picture lookup (actor, &image, &layout): the actor's file (+0x928) entries named "face", type 0x18
// image and 0x19 2D layout (SEQD, used in place: offsets from its start). Called by the friend widget
// (exe+0x17E980, call at exe+0x17E9A7), the player gauge and party member setup. Sora's layout draws a
// 70x95 quad for the player gauge (Goofy's: 47x47), so the copy's friend widget gets a scaled copy.
constexpr std::uintptr_t kFaceLookup = 0x3B57B0;
constexpr std::uint8_t kFaceLookupBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10};
constexpr std::uintptr_t kFaceLookupFromFriendWidget = 0x17E9AC;  // return address
constexpr std::uintptr_t kActorFaceFile = 0x928;                  // the file the lookup reads (the set's .a.us)
constexpr std::uint32_t kSeqdMagic = 0x44514553;                  // "SEQD"
// SEQD header (u32): +0x10 part count, +0x14 part offset (parts: s32 left, top, right, bottom, u32
// sprite), +0x20 animation count, +0x24 offset (0x90 each), +0x28 animation group count, +0x2C offset
// (0x24 each, last section: 4 groups end exactly at the file entry size 0x4EC for Sora and Goofy).
constexpr std::uint32_t kSeqdPart = 0x14, kSeqdAnimGroup = 0x24;
constexpr std::uint32_t kSeqdAnim = 0x90, kSeqdAnimMove = 0x10;  // an animation's s32 move X start, end, Y start, end

// Third gauge (Ghidra 2026-10-13, session 30; VERIFIED_OFFSETS 'A third party gauge').
constexpr std::uintptr_t kHudInit = 0x16C3A0;      // builds the HUD's gauges (from exe+0x168B30)
constexpr std::uint8_t kHudInitBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x56};
constexpr std::uintptr_t kHudTeardown = 0x16C2B0;  // destroys them (from exe+0x168B10)
constexpr std::uint8_t kHudTeardownBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x0D, 0xA3, 0x0F, 0x95, 0x00};
constexpr std::uintptr_t kListGet = 0x1689A0;      // (i) -> list[i]
constexpr std::uint8_t kListGetBytes[] = {0x48, 0x63, 0xC1, 0x48, 0x8D, 0x0D, 0x3E, 0x46, 0x95, 0x00, 0x48, 0x8B, 0x04, 0xC1, 0xC3};
constexpr std::uintptr_t kFlagTest = 0x1687F0;     // (i, bit) -> flags[i] bit set
constexpr std::uint8_t kFlagTestBytes[] = {0x48, 0x63, 0xC1, 0x44, 0x8B, 0xCA, 0x44, 0x8B, 0xC2, 0x41, 0x83, 0xE1, 0x1F};
constexpr std::uintptr_t kFlagClear = 0x168AE0;    // (i, bit): clear it
constexpr std::uint8_t kFlagClearBytes[] = {0x48, 0x63, 0xC1, 0x4C, 0x8D, 0x0D, 0x16, 0x45, 0x95, 0x00, 0x44, 0x8B, 0xC2};
constexpr std::uintptr_t kFriendCtor = 0x16B5A0;   // dk::GAUGE_FRIEND constructor (0x1710 bytes, zeroed first)
constexpr std::uint8_t kFriendCtorBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
constexpr std::uintptr_t kFriendSetup = 0x181D20;  // (gauge, actor, index): parts, face, position
constexpr std::uint8_t kFriendSetupBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20};
constexpr std::uintptr_t kSetupBase = 0x181D41;    // mov r9d, 1: the set-up's gauge+0x34 (the group base)
constexpr std::uint8_t kSetupBaseBytes[] = {0x41, 0xB9, 0x01, 0x00, 0x00, 0x00};
constexpr std::uint8_t kDecodeHandleBytes[] = {0x85, 0xC9, 0x75, 0x03, 0x33, 0xC0, 0xC3, 0xE9};
constexpr std::uintptr_t kFriendGauge1 = 0xABD258; // -> friend gauge 1 (list entry 2)
constexpr std::uint32_t kGaugeSize = 0x1710;
constexpr std::uintptr_t kElemNext = 0x8, kElemFlags = 0x10, kElemGroup = 0x14;
constexpr std::uint32_t kElemHudBits = 0x2 | 0x100;  // set per group by the HUD's hide / pause calls (exe+0x166BD0 / 0x167310)
constexpr int kThirdIndex = 2;                          // position: one height above friend gauge 1 (index 1)
constexpr int kThirdBase = 2;                           // gauge+0x34 (the game's friend gauges: 1)
constexpr int kThirdList = kThirdIndex + 1;             // 3: the list entry its refresh reads
constexpr int kThirdFlags = kThirdBase + kThirdIndex;   // 4: its flag word
constexpr int kThirdGroup = kThirdBase + 3 + kThirdIndex;  // 7
// A gauge's root part (the ring; its other parts hang from it) and its sequences, as exe+0x182730 uses them.
constexpr std::uintptr_t kPlaySeq = 0x16B270;      // (part, sequence): starts it
constexpr std::uint8_t kPlaySeqBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x89, 0x91, 0xD4, 0x01};
constexpr std::uintptr_t kGaugeRoot = 0x370, kPartOffsetY = 0x1C4, kPartNextSeq = 0x1D8;  // next: played after
constexpr std::uintptr_t kGaugeState = 0x20, kGaugeAppeared = 0x28;  // 0 normal / 1 low HP / 2 KO; its first show ran
constexpr std::uint32_t kSeqLowHp = 0x43, kSeqEnter = 0x47, kSeqIdle = 0x48, kSeqSlideDown = 0x49, kSeqSlideUp = 0x4A;
constexpr std::uintptr_t kPartSeq = 0x1D4;  // a part's sequence now (kPlaySeq writes it)

// The other Sora's Drive gauge beside the third gauge (TODO 3.24; leads L2187-L2190, Ghidra 2026-12-02): a block
// shaped like the player's own gauge (dk::GAUGE_PLAYER) that only gets its Drive part, set up and stepped by the game's
// own functions. They read only *(gauge+0x40)+0x5C0 +0x1AF..+0x1BB (+0x1C0: MP recharging): our fake actor and its
// sheet, filled from the peer's pose. The block isn't listed, so the game never runs its update (exe+0x181270: HP,
// the low-HP beep, the summon's task); the third gauge's update steps it. Its base hangs from the third gauge's root.
constexpr std::uintptr_t kPlayerGaugeCtor = 0x16B6F0;  // dk::GAUGE_PLAYER constructor (0x45E0 bytes, zeroed first)
constexpr std::uint8_t kPlayerGaugeCtorBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
                                                  0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x54, 0x41, 0x56};
constexpr std::uintptr_t kDriveSetup = 0x17F9B0;  // (gauge, sequence file, image, group, x): lists the Drive sprites
constexpr std::uint8_t kDriveSetupBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
                                             0x74, 0x24, 0x18, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57};
constexpr std::uintptr_t kDriveStep = 0x1816C0;  // (gauge): each frame, every mode: shows, hides, fills, numbers
constexpr std::uint8_t kDriveStepBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48};
constexpr std::uintptr_t kDriveRefresh = 0x180B00;  // (gauge): the base's and bar's sequences for modes 0 / 1
constexpr std::uint8_t kDriveRefreshBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
                                               0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x56, 0x48, 0x83};
constexpr std::uintptr_t kDriveBaseSeq = 0x180640;  // (gauge) -> the base's sequence for the mode
constexpr std::uint8_t kDriveBaseSeqBytes[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x41, 0x40, 0x48, 0x85, 0xC0, 0x74};
constexpr std::uintptr_t kDriveBarSeq = 0x1806B0;   // (gauge) -> the bar's
constexpr std::uint8_t kDriveBarSeqBytes[] = {0x48, 0x8B, 0x41, 0x40, 0x48, 0x85, 0xC0, 0x74, 0x24, 0x48, 0x8B, 0x80};
constexpr std::uintptr_t kHudSeqFile = 0x153C20;    // (1) -> the HUD's sequence file (the friend gauges' set-up's too)
constexpr std::uint8_t kHudSeqFileBytes[] = {0x48, 0x63, 0xC1, 0x48, 0x8D, 0x0D, 0xDE, 0x6E, 0x86, 0x00, 0x48, 0x03};
constexpr std::uintptr_t kHudImage = 0x16C390;      // () -> the HUD's image
constexpr std::uint8_t kHudImageBytes[] = {0x48, 0x8B, 0x05, 0xA9, 0x0E, 0x95, 0x00, 0x48, 0x83, 0xC0, 0x20, 0xC3};
constexpr std::uintptr_t kSetParent = 0x159650;     // (sprite, parent): drawn at its parent's point (+0x1E0)
constexpr std::uint8_t kSetParentBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x89, 0x91};
constexpr std::uintptr_t kSeqColour = 0x1931B0;  // (sequence, r, g, b, a): its colour multipliers (L2198)
constexpr std::uint8_t kSeqColourBytes[] = {0xF3, 0x0F, 0x10, 0x05, 0xC8, 0x08, 0x49, 0x00, 0x48, 0x8B, 0xD1, 0x0F};
constexpr std::uintptr_t kSpriteSeq = 0x20;     // a sprite's sequence
// A sequence's last drawn parts (L2199, exe+0x1969A0): +0x28 -> 5 x s32 each (left, top, right, bottom, sprite), +0x30
// their count, s32 +0xB8 / +0xBC the pivot; each corner is (rect + pivot) x size around the sequence's point.
constexpr std::uintptr_t kSeqParts = 0x28, kSeqPartCount = 0x30, kSeqPivotX = 0xB8, kSeqPivotY = 0xBC;
constexpr std::uint32_t kSpriteOwnRgb = 0x400;  // at +0x10: with 0x200 (its parent's colour) keeps its own RGB (L2198)
constexpr std::uint32_t kPlayerGaugeSize = 0x45E0;
constexpr std::uintptr_t kDriveBase = 0x3540, kDriveBar = 0x3740, kDriveNumber = 0x3940, kDriveMax = 0x370;  // sprites
constexpr std::uintptr_t kDriveSprites[] = {kDriveBase, kDriveBar, kDriveNumber, kDriveMax};
// +0x45D4 the number last shown (+0x45D5 the time's), +0x45D6 / +0x45D7 they changed, +0x45D8 the number went up
// (a level-up: sound 0x20 or 0x21 and a flash, read only in mode 1).
constexpr std::uintptr_t kDriveLastNumber = 0x45D4, kDriveNumberChanged = 0x45D6, kDriveTimeChanged = 0x45D7;
constexpr std::uintptr_t kDriveWentUp = 0x45D8;
constexpr std::uint32_t kSpriteHidden = 0x40;  // at +0x10 (exe+0x167010 sets it, exe+0x167060 clears it)
constexpr std::uint32_t kHudPaused = 0x100;    // the HUD's pause bit at +0x10 (one of kElemHudBits)
constexpr std::uintptr_t kSpriteOffsetX = 0x1C8, kSpriteOffsetY = 0x1CC;  // added to its parent's point (L2189)
// f32: its size, 1 = the art's own; its update hands it to its sequence each frame (exe+0x16B3C0 -> exe+0x1932B0).
constexpr std::uintptr_t kSpriteScale = 0x1D0;
constexpr int kDriveX = 0x55;  // what the player gauge's own set-up passes (exe+0x17F270)

using PFN_HudSet = void(__fastcall*)(int index, std::uintptr_t actor);
using PFN_HudClear = void(__fastcall*)(int index);
using PFN_GaugeUpdate = void(__fastcall*)(void* gauge);
using PFN_FaceLookup = std::uint8_t(__fastcall*)(std::uintptr_t actor, void** image, void** layout);
using PFN_Void = void(__fastcall*)();
using PFN_ListGet = std::uintptr_t(__fastcall*)(int index);
using PFN_FlagTest = std::uint8_t(__fastcall*)(int index, int bit);
using PFN_FlagClear = void(__fastcall*)(int index, int bit);
using PFN_FriendCtor = void*(__fastcall*)(void* gauge);
using PFN_FriendSetup = void(__fastcall*)(void* gauge, std::uintptr_t actor, int index);
using PFN_Dtor = void*(__fastcall*)(void* gauge, unsigned flags);
using PFN_Decode = std::uintptr_t(__fastcall*)(std::uint32_t handle);

bool g_on = false, g_hpOn = false;
PFN_HudSet g_hudSet = nullptr;
PFN_HudClear g_hudClear = nullptr;
PFN_GaugeUpdate g_realGaugeUpdate = nullptr;
std::uintptr_t g_listed = 0;  // the copy we put in the list (0 = none)
std::uintptr_t g_lastSeen[3] = {};
bool g_noRoomLogged = false;
int g_replacedLogs = 0;
alignas(16) std::uint8_t g_stand[kStatBlock];  // stand-in stat block for the copy's widget
std::uint32_t g_hpFrames = 0;
std::int32_t g_peerHp = -1;
int g_peerDowned = -1;          // the downed state the copy's widget last showed (-1 = none yet)
PFN_FaceLookup g_realFaceLookup = nullptr;
int g_faceScale = 50;                              // percent of Sora's own face size
alignas(16) std::uint8_t g_smallFace[0x1000];      // the copy's scaled face layout (the widget keeps using it)
std::uint32_t g_faceSwaps = 0;  // the peer HP the copy's widget last showed
// The copy's gauge keeps the face it looked up until its next refresh (F804): the file the lookup read (the copy's
// +0x928 then) and the picture. Compared as numbers only, never read through. A look change of the copy (a Drive
// Form, the Revert) raises a refresh (faceEvent in PartyHudFrame), and the form look's let-go waits while they lie in
// its files.
bool g_faceLooked = false;  // the gauge looked the copy's face up (found or not) since the HUD was built
std::uintptr_t g_faceFile = 0, g_facePicture = 0, g_faceAsked = 0;

void ForgetFace() {
    g_faceLooked = false;
    g_faceFile = g_facePicture = g_faceAsked = 0;
}

PFN_Void g_realHudInit = nullptr, g_realHudTeardown = nullptr;
PFN_ListGet g_realListGet = nullptr;
PFN_FlagTest g_realFlagTest = nullptr;
PFN_FlagClear g_realFlagClear = nullptr;
alignas(16) std::uint8_t g_third[kGaugeSize];  // the third gauge
void* g_thirdVtable[12];                       // its vtable: the friend gauge's, update (+8) ours
bool g_thirdBuilt = false;
std::uintptr_t g_thirdActor = 0;   // whom it should show (PartyHudFrame); 0 = nobody, hidden
// The copy's stamp from puppet, each frame (TODO 8.15): the HUD hooks check it before any read or write of the copy.
live::Held g_copyHeld;
std::uintptr_t g_thirdGiven = 0;   // what its refresh was last handed
volatile std::uint32_t g_thirdFlagWord = 0;  // its list flags (bit 0 = refresh, bit 4 = HP changed)
std::uint32_t g_thirdHudBits = ~0u;          // the hide / pause bits last copied to its parts
// Hit events. A 'hit byte' = a count << 2 | the event's flag bit (1-3): it changes with every event played.
std::uint8_t g_ownHit = 0;         // our Sora's gauge (list entry 0), for the pose packet
std::uint8_t g_memberHit[2] = {};  // friend gauges 0 and 1 (list entries 1, 2): the host sends them
std::uint8_t g_peerHit = 0;        // the other Sora's as last seen
bool g_peerHitKnown = false;
std::uintptr_t g_netActor[2] = {};  // friend: our copy of a host's companion in list entry 1 / 2, as last told
std::uint8_t g_netHit[2] = {};      // friend: its hit byte from the host as last seen
std::uint32_t g_netBits[2] = {};    // friend: the host's events waiting for that gauge (flag bits)
std::uint32_t g_hitsOwn = 0, g_hitsPeer = 0, g_hitsMembers = 0, g_hitsFromHost = 0, g_hitsLocalDropped = 0;
int g_thirdPlace = kThirdIndex;              // its place in the stack now (0 = lowest)
std::int32_t g_thirdStep = 0;                // one place's offset (the set-up's, per index)
std::uint32_t g_thirdSlides = 0;
int g_hudInits = 0, g_hudTeardowns = 0;
// The other Sora's Drive gauge (TODO 3.24), two blocks of the game's player gauge: [1] the gauge, [0] its number's black
// copy, drawn under it (your idea 2026-12-02: the number's black box is the label's art). Both read one fake actor.
constexpr int kDriveShadow = 0, kDriveReal = 1, kDriveBlocks = 2;
alignas(16) std::uint8_t g_drive[kDriveBlocks][kPlayerGaugeSize];
alignas(16) std::uint8_t g_driveActor[game::kActorStats + 8];   // its fake actor: +0x5C0 -> g_driveSheet
alignas(16) std::uint8_t g_driveSheet[kStatBlock];        // its sheet: only the Drive bytes are ever set
bool g_driveOn = false;        // KH2COOP_COPY_HUD_DRIVE, and the game's functions match this build
bool g_driveBuilt = false;     // built in this HUD (cleared at the HUD's build and teardown, as g_thirdBuilt)
bool g_driveStepping = false;  // in the game's Drive code: a fault there hides the gauge until the next HUD
int g_driveScale = 100, g_driveDx = 32, g_driveDy = 4;  // its size (percent) and place (KH2COOP_COPY_HUD_DRIVE_*)
// The black copy's size (percent of the number's; 0 = none: drawn at size 0), an offset on top of its centring, and MAX's
// own offset to the right
// (KH2COOP_COPY_HUD_DRIVE_SHADOW / _SHADOW_X / _SHADOW_Y / _MAX_X, or debug command 30).
int g_shadowScale = 140, g_shadowDx = 0, g_shadowDy = 0, g_maxDx = 8;  // bench hud_drive runs 5-7
bool g_shadowOk = false;  // the colour setter matches this build; without it the copy is drawn at size 0
std::uint32_t g_driveModes = 0;

volatile std::uintptr_t* Party() { return reinterpret_cast<volatile std::uintptr_t*>(ExeBase() + game::kHudParty); }

const char* Who(std::uintptr_t a, std::uintptr_t copy) {
    if (!a) return "empty";
    if (a == copy || a == g_listed) return "Sora copy";
    if (a == *reinterpret_cast<const volatile std::uintptr_t*>(ExeBase() + game::kListHead)) return "our Sora";
    return "party member";
}

void LogListChanges(std::uintptr_t copy) {
    volatile std::uintptr_t* party = Party();
    bool changed = false;
    for (int i = 0; i < 3; ++i) changed |= party[i] != g_lastSeen[i];
    if (!changed) return;
    const volatile std::uint32_t* flags = reinterpret_cast<const volatile std::uint32_t*>(ExeBase() + kHudFlags);
    std::uintptr_t base = ExeBase();
    auto rva = [base](std::uintptr_t a) { return static_cast<unsigned long long>(a ? a - base : 0); };
    Log("hud: party list = [0] %s exe+0x%llX, [1] %s exe+0x%llX, [2] %s exe+0x%llX (flags 0x%X 0x%X 0x%X)",
        Who(party[0], copy), rva(party[0]), Who(party[1], copy), rva(party[1]), Who(party[2], copy), rva(party[2]),
        flags[0], flags[1], flags[2]);
    for (int i = 0; i < 3; ++i) g_lastSeen[i] = party[i];
}

bool HasStats(std::uintptr_t actor) { return ReadAt<std::uintptr_t>(actor + game::kActorStats) != 0; }

bool CopyHeld(std::uintptr_t actor) { return actor && g_copyHeld.at == actor && live::Same(g_copyHeld); }

// The friend gauge update, with the copy's stand-in stat block while it shows the copy. `real` = the game's
// update (MinHook's trampoline once hooked).
void GaugeUpdateFor(void* gauge, PFN_GaugeUpdate real) {
    std::uintptr_t actor = *reinterpret_cast<const std::uintptr_t*>(reinterpret_cast<std::uintptr_t>(gauge) + kGaugeActor);
    if (!actor || actor != g_listed) {
        real(gauge);
        return;
    }
    if (!CopyHeld(actor)) return;  // the copy isn't the one taken (TODO 8.15): no swap, nothing read off it
    auto* slot = reinterpret_cast<std::uintptr_t*>(actor + game::kActorStats);
    std::uintptr_t own = *slot;
    if (!own) return;  // no stat block (cutscene room): the widget would read through null
    PeerPose peer;
    if (!g_hpOn || !AvatarLinkPeerNow(peer) || peer.maxHp <= 0) {
        real(gauge);
        return;
    }
    std::memcpy(g_stand, reinterpret_cast<const void*>(own), sizeof(g_stand));
    std::int32_t hp = peer.hp < 0 ? 0 : (peer.hp > peer.maxHp ? peer.maxHp : peer.hp);
    if (peer.downed) hp = 0;  // KO look: empty ring
    std::memcpy(g_stand + 0, &hp, 4);
    std::memcpy(g_stand + 4, &peer.maxHp, 4);
    if (peer.maxMp > 0) {  // the peer's live MP (your pick 2026-11-22; this gauge draws no recharge bar, L2019)
        std::int32_t mp = peer.mp < 0 ? 0 : (peer.mp > peer.maxMp ? peer.maxMp : peer.mp);
        std::memcpy(g_stand + kStatMp, &mp, 4);
        std::memcpy(g_stand + kStatMaxMp, &peer.maxMp, 4);
    } else {
        std::memcpy(g_stand + kStatMp, g_stand + kStatMaxMp, 4);  // no MP sent: shown full
    }
    if (g_hpFrames++ == 0) Log("hud: the copy's widget shows the peer's HP (%d/%d)", hp, peer.maxHp);
    auto* flags = reinterpret_cast<volatile std::uint32_t*>(actor + game::kActorFlags);
    bool wasDead = (*flags & kFlagDead) != 0;
    *slot = reinterpret_cast<std::uintptr_t>(g_stand);
    if (peer.downed) *flags |= kFlagDead;
    __try {
        real(gauge);
    } __finally {
        *slot = own;
        if (peer.downed && !wasDead) *flags &= ~kFlagDead;
    }
}

bool HostsCopy(int index);

// The gauge slides in with the HUD now. 'HP changed' starts the idle at once: told meanwhile, it cut the entrance (TODO 3.52).
bool Entering(std::uintptr_t gauge) { return ReadAt<std::uint32_t>(gauge + kGaugeRoot + kPartSeq) == kSeqEnter; }

// Friend: a gauge draws its own copy of the HP, read again only on an event, and world_sync.cpp writes the host's HP
// straight into the companion: after a Cure its gauge kept the old HP until the next room (TODO 3.23). A gain is told
// at once, as the game does; a loss once the hit's own animation has played, which the event would cut.
void TellHostHp(std::uintptr_t gauge) {
    static int behind[2] = {};
    std::uintptr_t actor = ReadAt<std::uintptr_t>(gauge + kGaugeActor), stats = 0;
    for (int i = 0; i < 2; ++i) {
        if (!actor || Party()[i + 1] != actor || !HostsCopy(i + 1) || Entering(gauge)) continue;
        std::int32_t hp = 0, shown = ReadAt<std::int32_t>(gauge + kGaugeHp);
        if (!ReadAny(actor + game::kActorStats, &stats) || !stats || !ReadAny(stats, &hp) || hp == shown) {
            behind[i] = 0;
        } else if (hp > shown || ++behind[i] >= kHitFrames) {
            behind[i] = 0;
            reinterpret_cast<volatile std::uint32_t*>(ExeBase() + kHudFlags)[i + 1] |= kFlagHpChanged;
            static int logged = 0;
            if (logged++ < 20) Log("hud: companion gauge %d told of the host's HP: %d -> %d", i, shown, hp);
        }
    }
}

void __fastcall HookGaugeUpdate(void* gauge) {
    TellHostHp(reinterpret_cast<std::uintptr_t>(gauge));
    GaugeUpdateFor(gauge, g_realGaugeUpdate);
}

PFN_GaugeUpdate g_realPlayerGaugeUpdate = nullptr;
bool g_downFace = false;

void __fastcall HookPlayerGaugeUpdate(void* gauge) {
    std::uintptr_t actor = *reinterpret_cast<const std::uintptr_t*>(reinterpret_cast<std::uintptr_t>(gauge) + kGaugeActor);
    bool lying = actor && (DownedIsLying() || MickeyStandIn(actor));  // kept lying until the down takes over (TODO 1.461)
    if (lying != g_downFace) {
        g_downFace = lying;
        // The face is picked again on the HP-changed event (as for the copy's widget): raise it for entry 0.
        reinterpret_cast<volatile std::uint32_t*>(ExeBase() + kHudFlags)[0] |= kFlagHpChanged;
        Log("hud: our gauge %s", lying ? "shows the KO face while we are down (no low-HP beep)" : "is back to normal");
    }
    if (!lying) {
        g_realPlayerGaugeUpdate(gauge);
        return;
    }
    auto* flags = reinterpret_cast<volatile std::uint32_t*>(actor + game::kActorFlags);
    bool wasDead = (*flags & kFlagDead) != 0;
    *flags |= kFlagDead;
    __try {
        g_realPlayerGaugeUpdate(gauge);
    } __finally {
        if (!wasDead) *flags &= ~kFlagDead;
    }
}

// ---- Third gauge ----

std::uintptr_t ThirdWanted() {
    return CoopActive() && CopyHeld(g_thirdActor) && HasStats(g_thirdActor) ? g_thirdActor : 0;
}

std::uintptr_t __fastcall HookListGet(int index) {
    if (index == kThirdList && g_thirdBuilt) return g_thirdGiven = ThirdWanted();
    return g_realListGet(index);
}

// Friend: list entry 1 or 2 shows our copy of a host's companion (world sync drives it).
bool HostsCopy(int index) {
    if (AvatarLinkIsHost() || !CoopActive()) return false;
    std::uintptr_t actor = reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kHudParty)[index];
    return actor && WorldSyncSkipAi(actor);
}

std::uint8_t __fastcall HookFlagTest(int index, int bit) {
    if (index == kThirdFlags && g_thirdBuilt && bit >= 0 && bit < 32) return (g_thirdFlagWord >> bit) & 1;
    if ((index == 1 || index == 2) && bit >= 1 && bit <= 3 && HostsCopy(index)) {
        // The host's game says when this companion is hit; our own game's event for it is dropped.
        auto* flags = reinterpret_cast<volatile std::uint32_t*>(ExeBase() + kHudFlags);
        std::uint32_t mask = 1u << bit;
        if (flags[index] & mask) {
            flags[index] &= ~mask;
            ++g_hitsLocalDropped;
        }
        bool fromHost = (g_netBits[index - 1] & mask) != 0;
        g_netBits[index - 1] &= ~mask;
        return fromHost;
    }
    return g_realFlagTest(index, bit);
}

void __fastcall HookFlagClear(int index, int bit) {
    if (index == kThirdFlags && g_thirdBuilt && bit >= 0 && bit < 32) {
        g_thirdFlagWord &= ~(1u << bit);
        return;
    }
    if (index >= 0 && index <= 2 && bit >= 1 && bit <= 3) {  // a hit event this gauge plays now
        std::uint8_t& hit = index == 0 ? g_ownHit : g_memberHit[index - 1];
        hit = static_cast<std::uint8_t>(((hit >> 2) + 1) << 2 | bit);
        ++(index == 0 ? g_hitsOwn : g_hitsMembers);
    }
    g_realFlagClear(index, bit);
}

// The HUD hides / pauses its gauges per group (3..6); group 7 follows friend gauge 1.
void CopyHudBits() {
    std::uintptr_t exe = ExeBase();
    std::uintptr_t g1 = *reinterpret_cast<const std::uintptr_t*>(exe + kFriendGauge1);
    std::uintptr_t hud = *reinterpret_cast<const std::uintptr_t*>(exe + game::kHudSystem);
    if (!g1 || !hud) return;
    std::uint32_t bits = *reinterpret_cast<const std::uint32_t*>(g1 + kElemFlags) & kElemHudBits;
    if (bits == g_thirdHudBits) return;
    auto decode = reinterpret_cast<PFN_Decode>(exe + game::kDecodeHandle);
    int parts = 0;
    std::uintptr_t e = *reinterpret_cast<const std::uintptr_t*>(hud + 8);
    for (int n = 0; e && n < 4096; ++n) {
        if (*reinterpret_cast<const std::int32_t*>(e + kElemGroup) == kThirdGroup) {
            auto* f = reinterpret_cast<std::uint32_t*>(e + kElemFlags);
            *f = (*f & ~kElemHudBits) | bits;
            ++parts;
        }
        e = decode(*reinterpret_cast<const std::uint32_t*>(e + kElemNext));
    }
    static int changes = 0;
    if (g_thirdHudBits == ~0u || parts == 0 || changes++ < 40)
        Log("hud: third gauge: %d parts in group %d, HUD bits 0x%X (from friend gauge 1)", parts, kThirdGroup, bits);
    g_thirdHudBits = bits;
}

// The third gauge's place: above the friend gauges in use. A change slides it one place the way the game slides
// friend gauge 1 (sequence, the sequence to go back to, then the offset of the new place); not on screen yet, or
// before its first show, it is only put there. Two places at once (both companions leave) jump one and slide one:
// the game has no longer slide.
void SlideThird(std::uintptr_t gauge, bool onScreen) {
    volatile std::uintptr_t* party = Party();
    int place = (party[1] != 0) + (party[2] != 0);
    if (place == g_thirdPlace) return;
    std::uintptr_t root = gauge + kGaugeRoot;
    bool slide = onScreen && *reinterpret_cast<const std::uint8_t*>(gauge + kGaugeAppeared);
    if (slide) {
        reinterpret_cast<void(__fastcall*)(std::uintptr_t, std::uint32_t)>(ExeBase() + kPlaySeq)(
            root, place < g_thirdPlace ? kSeqSlideDown : kSeqSlideUp);
        *reinterpret_cast<std::uint32_t*>(root + kPartNextSeq) =
            *reinterpret_cast<const std::int32_t*>(gauge + kGaugeState) == 1 ? kSeqLowHp : kSeqIdle;
    }
    *reinterpret_cast<std::int32_t*>(root + kPartOffsetY) = g_thirdStep * place;
    if (g_thirdSlides++ < 40)
        Log("hud: third gauge: place %d -> %d (%d friend gauges in use): %s", g_thirdPlace, place, place,
            slide ? (place < g_thirdPlace ? "slides down" : "slides up") : "put there (not on screen)");
    g_thirdPlace = place;
}

// The peer's Drive bytes reach the game's draw code, which indexes 10-entry digit tables with them and divides by them
// unchecked (exe+0x180490, exe+0x1816C0): kept only while the game's own integer maths stays in range.
bool DriveValid(const std::uint8_t* d) {
    const std::uint8_t mode = d[0], fill = d[1], bars = d[2], timeBars = d[4];
    float left = 0.0f, total = 0.0f;
    std::memcpy(&left, d + 5, 4);
    std::memcpy(&total, d + 9, 4);
    if (mode > 4 || fill > 100 || bars > 9) return false;
    if (mode != 2 && mode != 3) return true;
    if (timeBars < 1 || timeBars > 10 || !std::isfinite(left) || !std::isfinite(total) || total > 1e6f || left < 0.0f ||
        left > total)
        return false;
    const int per = static_cast<int>(total / timeBars);  // as the game: 0 would divide by 0
    return per >= 1 && static_cast<int>(left) / per <= timeBars;
}

// Its size and place (KH2COOP_COPY_HUD_DRIVE_SCALE / _X / _Y, or debug command 29): the base's offset moves the number
// and MAX, which hang from it. Your pick 2026-12-02: only the number and MAX, so the label and the bar are drawn at size
// 0: hiding them hides their children too (bench hud_drive run 3), and a child keeps its own size (F1055).
// The real number's art centre at size 1, from its last draw (L2199): false before its first draw. Its parts are in the
// HUD's file, alive while this HUD's blocks are built (only stepped then).
bool NumberCentre(float& cx, float& cy) {
    const std::uintptr_t seq = reinterpret_cast<std::uintptr_t>(g_drive[kDriveReal]) + kDriveNumber + kSpriteSeq;
    const auto* part = *reinterpret_cast<const std::int32_t* const*>(seq + kSeqParts);
    const int n = *reinterpret_cast<const std::int32_t*>(seq + kSeqPartCount);
    if (!part || n < 1 || n > 16) return false;
    int left = part[0], top = part[1], right = part[2], bottom = part[3];
    for (int i = 1; i < n; ++i) {
        left = (std::min)(left, part[i * 5]);
        top = (std::min)(top, part[i * 5 + 1]);
        right = (std::max)(right, part[i * 5 + 2]);
        bottom = (std::max)(bottom, part[i * 5 + 3]);
    }
    cx = (left + right) / 2.0f + *reinterpret_cast<const std::int32_t*>(seq + kSeqPivotX);
    cy = (top + bottom) / 2.0f + *reinterpret_cast<const std::int32_t*>(seq + kSeqPivotY);
    return true;
}

// The black copy: only its number, black (RGB 0, its own alpha), g_shadowScale of the number's size, grown around the
// real number's centre (your ask 2026-12-02): the game sizes a sprite around its own point, so the copy moves by
// size x (1 - copy) x centre; g_shadowDx / Dy on top.
void PlaceDrive(std::uintptr_t g, bool shadow) {
    const float s = g_driveScale / 100.0f;
    *reinterpret_cast<float*>(g + kDriveBase + kSpriteScale) = 0.0f;
    *reinterpret_cast<float*>(g + kDriveBar + kSpriteScale) = 0.0f;
    const int copy = g_shadowOk ? g_shadowScale : 0;
    *reinterpret_cast<float*>(g + kDriveNumber + kSpriteScale) = shadow ? s * copy / 100.0f : s;
    *reinterpret_cast<float*>(g + kDriveMax + kSpriteScale) = shadow ? 0.0f : s;
    int dx = 0, dy = 0;
    float cx, cy;
    if (shadow && copy && NumberCentre(cx, cy)) {
        const float k = s * (1.0f - copy / 100.0f);
        dx = static_cast<int>(std::lround(k * cx)) + g_shadowDx;
        dy = static_cast<int>(std::lround(k * cy)) + g_shadowDy;
    }
    *reinterpret_cast<std::int32_t*>(g + kDriveBase + kSpriteOffsetX) = g_driveDx + dx;
    *reinterpret_cast<std::int32_t*>(g + kDriveBase + kSpriteOffsetY) = g_driveDy + dy;
    *reinterpret_cast<std::int32_t*>(g + kDriveMax + kSpriteOffsetX) = g_maxDx;  // no Drive code writes it (L2197)
    if (!shadow || !copy) return;
    *reinterpret_cast<std::uint32_t*>(g + kDriveNumber + kElemFlags) |= kSpriteOwnRgb;
    reinterpret_cast<void(__fastcall*)(std::uintptr_t, float, float, float, float)>(ExeBase() + kSeqColour)(
        g + kDriveNumber + kSpriteSeq, 0.0f, 0.0f, 0.0f, 1.0f);
}

void DriveStepBlock(int block, std::uint8_t was, std::uint8_t mode);

// Each frame from the third gauge's update, after the gauge's own (whose group show un-hides every group 7 sprite): the
// peer's Drive bytes in our sheet (mode 0, hidden, while the third gauge shows nobody or the pose is stale or out of
// range), a mode change as the game's own update and refresh do it (exe+0x181270, exe+0x180900; not the summon's task
// or face flash), then the game's step with the level-up sound and flash off (your pick 2026-12-02), then its place.
// Not while the HUD is paused, as the game's own update.
void DriveStep(std::uintptr_t third) {
    if (!g_driveBuilt || (*reinterpret_cast<const std::uint32_t*>(third + kElemFlags) & kHudPaused)) return;
    std::uint8_t want[game::kSheetDriveBytes] = {};
    PeerPose peer;
    if (*reinterpret_cast<const std::uintptr_t*>(third + kGaugeActor) && AvatarLinkPeerNow(peer) && DriveValid(peer.drive))
        std::memcpy(want, peer.drive, sizeof(want));
    std::uint8_t* sheet = g_driveSheet + game::kSheetDrive;
    const std::uint8_t was = sheet[0], mode = want[0];
    std::memcpy(sheet, want, sizeof(want));
    if (mode != was && g_driveModes++ < 40) Log("hud: the other Sora's Drive gauge: mode %u -> %u", was, mode);
    for (int b = 0; b < kDriveBlocks; ++b) DriveStepBlock(b, was, mode);
}

// One block's step (the black copy's too, even at size 0: one sheet, the same mode changes).
void DriveStepBlock(int block, std::uint8_t was, std::uint8_t mode) {
    const std::uintptr_t exe = ExeBase(), g = reinterpret_cast<std::uintptr_t>(g_drive[block]);
    using PFN_Gauge = void(__fastcall*)(std::uintptr_t);
    using PFN_Seq = std::uint32_t(__fastcall*)(std::uintptr_t);
    const auto play = reinterpret_cast<void(__fastcall*)(std::uintptr_t, std::uint32_t)>(exe + kPlaySeq);
    const auto flags = [g](std::uintptr_t sprite) -> std::uint32_t& {
        return *reinterpret_cast<std::uint32_t*>(g + sprite + kElemFlags);
    };
    const std::uint8_t* sheet = g_driveSheet + game::kSheetDrive;
    g_driveStepping = true;
    if (mode != was) {
        if (was == 0) flags(kDriveBase) &= ~kSpriteHidden;  // mode 0 hid it (exe+0x17F100); only the set-up shows it
        if (mode == 2 || mode == 3) {
            play(g + kDriveBase, reinterpret_cast<PFN_Seq>(exe + kDriveBaseSeq)(g));
            play(g + kDriveBar, reinterpret_cast<PFN_Seq>(exe + kDriveBarSeq)(g));
            *reinterpret_cast<std::uint8_t*>(g + kDriveTimeChanged) = 1;
        } else if (mode == 4) {
            play(g + kDriveBase, reinterpret_cast<PFN_Seq>(exe + kDriveBaseSeq)(g));
        } else {
            reinterpret_cast<PFN_Gauge>(exe + kDriveRefresh)(g);
        }
    }
    auto* last = reinterpret_cast<std::uint8_t*>(g + kDriveLastNumber);
    if (mode == 1 && *last != sheet[2]) {  // a new number, never 'went up': no sound or flash
        *last = sheet[2];
        *reinterpret_cast<std::uint8_t*>(g + kDriveNumberChanged) = 1;
    }
    *reinterpret_cast<std::uint8_t*>(g + kDriveWentUp) = 0;
    reinterpret_cast<PFN_Gauge>(exe + kDriveStep)(g);
    *reinterpret_cast<std::uint8_t*>(g + kDriveWentUp) = 0;
    g_driveStepping = false;
    if (mode == 0) flags(kDriveMax) |= kSpriteHidden;  // the step leaves MAX as it was in mode 0
    PlaceDrive(g, block == kDriveShadow);
}

// The game's Drive code faulted on our block: hidden and never stepped again until the HUD is built again.
void DriveFaulted() {
    g_driveStepping = false;
    g_driveBuilt = false;
    for (auto& block : g_drive)
        for (std::uintptr_t sprite : kDriveSprites)
            *reinterpret_cast<std::uint32_t*>(reinterpret_cast<std::uintptr_t>(block) + sprite + kElemFlags) |= kSpriteHidden;
    Log("hud: the other Sora's Drive gauge: the game's Drive code faulted on it; hidden until the next HUD");
}

// Its update (vtable +8, every frame from the HUD's task for it): never with an actor it shouldn't show (a
// stale one may have lost its stat block); a change of actor goes through the gauge's own refresh event.
void __fastcall ThirdGaugeUpdate(void* gauge) {
    __try {
        CopyHudBits();
        std::uintptr_t want = ThirdWanted();
        auto* shown = reinterpret_cast<std::uintptr_t*>(reinterpret_cast<std::uintptr_t>(gauge) + kGaugeActor);
        SlideThird(reinterpret_cast<std::uintptr_t>(gauge), *shown != 0 && want != 0);
        if (*shown != want || g_thirdGiven != want) {
            *shown = want;
            g_thirdFlagWord |= 1;
        }
        GaugeUpdateFor(gauge, g_realGaugeUpdate ? g_realGaugeUpdate
                                                : reinterpret_cast<PFN_GaugeUpdate>(ExeBase() + kGaugeUpdate));
        DriveStep(reinterpret_cast<std::uintptr_t>(gauge));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_driveStepping) DriveFaulted();
    }
}

bool SetSetupBase(std::uint32_t value) {
    auto* imm = reinterpret_cast<std::uint32_t*>(ExeBase() + kSetupBase + 2);
    DWORD old = 0;
    if (!VirtualProtect(imm, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    *reinterpret_cast<volatile std::uint32_t*>(imm) = value;
    VirtualProtect(imm, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), imm, 4);
    return true;
}

void BuildThird() {
    std::uintptr_t exe = ExeBase();
    __try {
        std::memset(g_third, 0, sizeof(g_third));
        reinterpret_cast<PFN_FriendCtor>(exe + kFriendCtor)(g_third);
        std::memcpy(g_thirdVtable, *reinterpret_cast<void* const*>(g_third), sizeof(g_thirdVtable));
        g_thirdVtable[1] = reinterpret_cast<void*>(ThirdGaugeUpdate);
        *reinterpret_cast<void**>(g_third) = g_thirdVtable;
        if (!SetSetupBase(kThirdBase)) {
            Log("hud: third gauge: the set-up call couldn't be adjusted; none this time");
            return;
        }
        reinterpret_cast<PFN_FriendSetup>(exe + kFriendSetup)(g_third, 0, kThirdIndex);
        SetSetupBase(1);
        g_thirdBuilt = true;
        g_thirdHudBits = ~0u;
        g_thirdPlace = kThirdIndex;  // where the set-up put it
        g_thirdStep = *reinterpret_cast<const std::int32_t*>(g_third + kGaugeRoot + kPartOffsetY) / kThirdIndex;
        Log("hud: third gauge built (HUD build %d): index %d, group %d, offset (%d, %d)", g_hudInits, kThirdIndex,
            *reinterpret_cast<const std::int32_t*>(g_third + 0x14),
            *reinterpret_cast<const std::int32_t*>(g_third + 0x370 + 0x1C0),
            *reinterpret_cast<const std::int32_t*>(g_third + 0x370 + 0x1C4));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        SetSetupBase(1);
        g_thirdBuilt = false;
        Log("hud: third gauge: building it faulted; none this time");
    }
}

// The other Sora's Drive gauge, after the third gauge (its base hangs from that gauge's root), in the player gauge's
// own set-up order (exe+0x17F270): the numbers unknown, the Drive sprites, then the base's parent, before any draw.
void BuildDrive() {
    const std::uintptr_t exe = ExeBase();
    __try {
        std::memset(g_drive, 0, sizeof(g_drive));
        std::memset(g_driveActor, 0, sizeof(g_driveActor));
        std::memset(g_driveSheet, 0, sizeof(g_driveSheet));
        *reinterpret_cast<std::uintptr_t*>(g_driveActor + game::kActorStats) = reinterpret_cast<std::uintptr_t>(g_driveSheet);
        void* file = reinterpret_cast<void*(__fastcall*)(int)>(exe + kHudSeqFile)(1);
        void* image = reinterpret_cast<void*(__fastcall*)()>(exe + kHudImage)();
        for (auto& block : g_drive) {  // the black copy first: listed first, drawn under the gauge
            const std::uintptr_t g = reinterpret_cast<std::uintptr_t>(block);
            reinterpret_cast<PFN_FriendCtor>(exe + kPlayerGaugeCtor)(block);
            *reinterpret_cast<std::int32_t*>(g + 0x34) = kThirdBase;  // its group, exe+0x17EDF0: +0x34 + 3 + +0x38 = 7
            *reinterpret_cast<std::int32_t*>(g + 0x38) = kThirdIndex;
            *reinterpret_cast<std::uintptr_t*>(g + kGaugeActor) = reinterpret_cast<std::uintptr_t>(g_driveActor);
            *reinterpret_cast<std::uint16_t*>(g + kDriveLastNumber) = 0xFFFF;
            reinterpret_cast<void(__fastcall*)(void*, void*, void*, int, int)>(exe + kDriveSetup)(block, file, image,
                                                                                                kThirdGroup, kDriveX);
            reinterpret_cast<void(__fastcall*)(std::uintptr_t, std::uintptr_t)>(exe + kSetParent)(
                g + kDriveBase, reinterpret_cast<std::uintptr_t>(g_third) + kGaugeRoot);
        }
        g_driveBuilt = true;
        Log("hud: the other Sora's Drive gauge built (HUD build %d): group %d, size %d%%, offset (%d, %d), black copy "
            "%d%% (%d, %d), MAX %+d", g_hudInits, kThirdGroup, g_driveScale, g_driveDx, g_driveDy, g_shadowScale,
            g_shadowDx, g_shadowDy, g_maxDx);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_driveBuilt = false;
        Log("hud: the other Sora's Drive gauge: building it faulted; none this time");
    }
}

void __fastcall HookHudInit() {
    g_realHudInit();
    ++g_hudInits;
    g_thirdBuilt = false;
    g_driveBuilt = false;
    g_thirdActor = g_thirdGiven = 0;
    g_thirdFlagWord = 0;
    if (g_hudInits <= 20)
        Log("hud: the game built its HUD (%d)%s", g_hudInits, CoopActive() ? "" : ", co-op off: no third gauge");
    if (CoopActive()) BuildThird();
    if (g_thirdBuilt && g_driveOn) BuildDrive();
}

void __fastcall HookHudTeardown() {
    ++g_hudTeardowns;
    if (g_thirdBuilt) {
        g_thirdBuilt = false;
        __try {
            if (g_driveBuilt)  // built only with the third gauge; the player gauge's destructor (vtable slot 3)
                for (auto& block : g_drive) reinterpret_cast<PFN_Dtor>((*reinterpret_cast<void***>(block))[3])(block, 0);
            reinterpret_cast<PFN_Dtor>(g_thirdVtable[3])(g_third, 0);  // no free bit: our memory
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    g_driveBuilt = false;
    g_thirdActor = g_thirdGiven = 0;
    ForgetFace();  // the gauges go
    if (g_hudTeardowns <= 20) Log("hud: the game takes its HUD down (%d)", g_hudTeardowns);
    g_realHudTeardown();
}

void ThirdInit() {
    if (EnvInt("KH2COOP_COPY_HUD_THIRD", 1) != 1) return;
    std::uintptr_t exe = ExeBase();
    struct Check {
        std::uintptr_t rva;
        const std::uint8_t* bytes;
        std::size_t n;
    };
    const Check checks[] = {
        {kFriendCtor, kFriendCtorBytes, sizeof(kFriendCtorBytes)},
        {kFriendSetup, kFriendSetupBytes, sizeof(kFriendSetupBytes)},
        {kSetupBase, kSetupBaseBytes, sizeof(kSetupBaseBytes)},
        {game::kDecodeHandle, kDecodeHandleBytes, sizeof(kDecodeHandleBytes)},
        {kPlaySeq, kPlaySeqBytes, sizeof(kPlaySeqBytes)},
    };
    for (const auto& c : checks) {
        if (std::memcmp(reinterpret_cast<void*>(exe + c.rva), c.bytes, c.n) != 0) {
            Log("hud: third gauge: exe+0x%llX doesn't match this build; no third gauge",
                static_cast<unsigned long long>(c.rva));
            return;
        }
    }
    // Always on (not only during co-op): a gauge built during co-op must be answered and taken down after.
    bool ok = HookFunctionAlways(kListGet, kListGetBytes, sizeof(kListGetBytes), reinterpret_cast<void*>(HookListGet),
                                 reinterpret_cast<void**>(&g_realListGet), "HUD party list getter (third gauge)") &&
              HookFunctionAlways(kFlagTest, kFlagTestBytes, sizeof(kFlagTestBytes), reinterpret_cast<void*>(HookFlagTest),
                                 reinterpret_cast<void**>(&g_realFlagTest), "HUD party flag test (third gauge)") &&
              HookFunctionAlways(kFlagClear, kFlagClearBytes, sizeof(kFlagClearBytes),
                                 reinterpret_cast<void*>(HookFlagClear), reinterpret_cast<void**>(&g_realFlagClear),
                                 "HUD party flag clear (third gauge)") &&
              HookFunctionAlways(kHudTeardown, kHudTeardownBytes, sizeof(kHudTeardownBytes),
                                 reinterpret_cast<void*>(HookHudTeardown), reinterpret_cast<void**>(&g_realHudTeardown),
                                 "HUD teardown (third gauge)") &&
              HookFunctionAlways(kHudInit, kHudInitBytes, sizeof(kHudInitBytes), reinterpret_cast<void*>(HookHudInit),
                                 reinterpret_cast<void**>(&g_realHudInit), "HUD build (third gauge)");
    Log("hud: third party gauge %s", ok ? "on (shows the Sora copy when both friend gauges are taken)"
                                        : "off: a hook failed");
    if (!ok) return;  // shortcut: no Drive gauge without the third gauge
    // Off by default (your word 2026-12-02): a personal switch in kh2coop_player.ini until its custom sprites (3.24a).
    if (EnvInt("KH2COOP_COPY_HUD_DRIVE", 0) != 1) {
        Log("hud: the other Sora's Drive gauge: off (COPY_HUD_DRIVE=1 in kh2coop_player.ini turns it on)");
        return;
    }
    const Check drive[] = {
        {kPlayerGaugeCtor, kPlayerGaugeCtorBytes, sizeof(kPlayerGaugeCtorBytes)},
        {kDriveSetup, kDriveSetupBytes, sizeof(kDriveSetupBytes)},
        {kDriveStep, kDriveStepBytes, sizeof(kDriveStepBytes)},
        {kDriveRefresh, kDriveRefreshBytes, sizeof(kDriveRefreshBytes)},
        {kDriveBaseSeq, kDriveBaseSeqBytes, sizeof(kDriveBaseSeqBytes)},
        {kDriveBarSeq, kDriveBarSeqBytes, sizeof(kDriveBarSeqBytes)},
        {kHudSeqFile, kHudSeqFileBytes, sizeof(kHudSeqFileBytes)},
        {kHudImage, kHudImageBytes, sizeof(kHudImageBytes)},
        {kSetParent, kSetParentBytes, sizeof(kSetParentBytes)},
    };
    for (const auto& c : drive) {
        if (std::memcmp(reinterpret_cast<void*>(exe + c.rva), c.bytes, c.n) != 0) {
            Log("hud: the other Sora's Drive gauge: exe+0x%llX doesn't match this build; none",
                static_cast<unsigned long long>(c.rva));
            return;
        }
    }
    g_driveScale = EnvInt("KH2COOP_COPY_HUD_DRIVE_SCALE", 100);
    if (g_driveScale < 1 || g_driveScale > 255) g_driveScale = 100;
    g_driveDx = EnvInt("KH2COOP_COPY_HUD_DRIVE_X", 32);  // under the face, your mock 2026-12-02 (bench hud_drive)
    g_driveDy = EnvInt("KH2COOP_COPY_HUD_DRIVE_Y", 4);
    g_shadowOk = std::memcmp(reinterpret_cast<void*>(exe + kSeqColour), kSeqColourBytes, sizeof(kSeqColourBytes)) == 0;
    if (!g_shadowOk) Log("hud: the Drive number's black copy: exe+0x%llX doesn't match this build; none",
                         static_cast<unsigned long long>(kSeqColour));
    g_shadowScale = EnvInt("KH2COOP_COPY_HUD_DRIVE_SHADOW", 140);
    if (g_shadowScale < 0 || g_shadowScale > 255) g_shadowScale = 140;
    g_shadowDx = EnvInt("KH2COOP_COPY_HUD_DRIVE_SHADOW_X", 0);
    g_shadowDy = EnvInt("KH2COOP_COPY_HUD_DRIVE_SHADOW_Y", 0);
    g_maxDx = EnvInt("KH2COOP_COPY_HUD_DRIVE_MAX_X", 8);
    g_driveOn = true;
    Log("hud: the other Sora's Drive gauge on (beside the third gauge), size %d%%, offset (%d, %d)", g_driveScale,
        g_driveDx, g_driveDy);
}

// Copies a SEQD layout into g_smallFace with every part's quad scaled by g_faceScale (around the
// layout's origin, which the widget places in its ring) and its animations' moves left out, so every face sits where
// Sora's does (his are 0; the prologue Roxas's 6 down, made for the big gauge, sank him into the ring: F1449). Null if
// it doesn't look like one.
void* ScaledFace(const std::uint8_t* src) {
    std::uint32_t h[12];
    std::memcpy(h, src, sizeof(h));
    if (h[0] != kSeqdMagic) return nullptr;
    std::uint64_t size = static_cast<std::uint64_t>(h[11]) + static_cast<std::uint64_t>(h[10]) * kSeqdAnimGroup;
    std::uint64_t partsEnd = static_cast<std::uint64_t>(h[5]) + static_cast<std::uint64_t>(h[4]) * kSeqdPart;
    std::uint64_t animsEnd = static_cast<std::uint64_t>(h[9]) + static_cast<std::uint64_t>(h[8]) * kSeqdAnim;
    if (size > sizeof(g_smallFace) || partsEnd > size || animsEnd > size) return nullptr;
    std::memcpy(g_smallFace, src, static_cast<std::size_t>(size));
    for (std::uint32_t i = 0; i < h[4]; ++i) {
        auto* quad = reinterpret_cast<std::int32_t*>(g_smallFace + h[5] + i * kSeqdPart);
        for (int k = 0; k < 4; ++k) quad[k] = quad[k] * g_faceScale / 100;
    }
    for (std::uint32_t i = 0; i < h[8]; ++i)
        std::memset(g_smallFace + h[9] + i * kSeqdAnim + kSeqdAnimMove, 0, 4 * sizeof(std::int32_t));
    return g_smallFace;
}

std::uint8_t __fastcall HookFaceLookup(std::uintptr_t actor, void** image, void** layout) {
    std::uint8_t found = g_realFaceLookup(actor, image, layout);
    auto from = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase();
    if (!actor || actor != g_listed || from != kFaceLookupFromFriendWidget) return found;
    g_faceLooked = true;
    g_faceFile = *reinterpret_cast<const std::uintptr_t*>(actor + kActorFaceFile);  // read by the lookup just now
    g_facePicture = found ? reinterpret_cast<std::uintptr_t>(*image) : 0;
    if (found && *layout && g_faceScale > 0 && g_faceScale < 100) {
        __try {
            if (void* small = ScaledFace(static_cast<const std::uint8_t*>(*layout))) {
                *layout = small;
                if (g_faceSwaps++ < 5) Log("hud: the copy's widget face drawn at %d%% size", g_faceScale);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return found;
}

}  // namespace

void PartyHudInit() {
    if (EnvInt("KH2COOP_DOWNED_FACE", 1) == 1)
        HookFunction(kPlayerGaugeUpdate, kPlayerGaugeUpdateBytes, sizeof(kPlayerGaugeUpdateBytes),
                     reinterpret_cast<void*>(HookPlayerGaugeUpdate), reinterpret_cast<void**>(&g_realPlayerGaugeUpdate),
                     "our gauge update (KO face, no low-HP beep while down)");
    if (EnvInt("KH2COOP_COPY_HUD", 1) != 1) return;
    std::uintptr_t exe = ExeBase();
    if (std::memcmp(reinterpret_cast<void*>(exe + game::kHudSet), kHudSetBytes, sizeof(kHudSetBytes)) != 0 ||
        std::memcmp(reinterpret_cast<void*>(exe + kHudClear), kHudClearBytes, sizeof(kHudClearBytes)) != 0) {
        Log("hud: party list functions don't match this build; the copy gets no widget");
        return;
    }
    g_hudSet = reinterpret_cast<PFN_HudSet>(exe + game::kHudSet);
    g_hudClear = reinterpret_cast<PFN_HudClear>(exe + kHudClear);
    g_on = true;
    if (EnvInt("KH2COOP_COPY_HUD_HP", 1) == 1)
        g_hpOn = HookFunction(kGaugeUpdate, kGaugeUpdateBytes, sizeof(kGaugeUpdateBytes),
                              reinterpret_cast<void*>(HookGaugeUpdate), reinterpret_cast<void**>(&g_realGaugeUpdate),
                              "party widget update (copy shows the peer's HP)");
    g_faceScale = EnvInt("KH2COOP_COPY_HUD_FACE_SCALE", 50);
    // Hooked at any scale: the copy's gauge notes the file its face came from (F804).
    HookFunction(kFaceLookup, kFaceLookupBytes, sizeof(kFaceLookupBytes), reinterpret_cast<void*>(HookFaceLookup),
                 reinterpret_cast<void**>(&g_realFaceLookup), "face picture lookup (the copy's: smaller, its file noted)");
    Log("hud: the Sora copy gets a party widget%s", g_hpOn ? " with the peer's HP" : " (our own HP: COPY_HUD_HP off)");
    ThirdInit();
}

std::uint8_t PartyHudOwnHit() { return g_ownHit; }

std::uint8_t PartyHudMemberHit(std::uintptr_t actor) {
    auto* party = reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kHudParty);
    for (int i = 1; i <= 2; ++i)
        if (actor && party[i] == actor) return g_memberHit[i - 1];
    return 0;
}

void PartyHudHostHit(std::uintptr_t actor, std::uint8_t hit) {
    auto* party = reinterpret_cast<const std::uintptr_t*>(ExeBase() + game::kHudParty);
    for (int i = 0; i < 2; ++i) {
        if (!actor || party[i + 1] != actor) continue;
        if (g_netActor[i] != actor) {  // a new member in this gauge: its count starts here
            g_netActor[i] = actor;
            g_netBits[i] = 0;
        } else if (hit != g_netHit[i] && (hit & 3)) {
            g_netBits[i] |= 1u << (hit & 3);
            ++g_hitsFromHost;
        }
        g_netHit[i] = hit;
        return;
    }
}

void PartyHudOwnDrive(std::uint8_t* out) {
    std::memset(out, 0, game::kSheetDriveBytes);
    // Our player (the list head: alive while it is), the actor our own gauge shows (the HUD list's entry 0).
    const auto actor = *reinterpret_cast<const volatile std::uintptr_t*>(ExeBase() + game::kListHead);
    const auto sheet = actor ? *reinterpret_cast<const std::uintptr_t*>(actor + game::kActorStats) : 0;
    if (sheet) std::memcpy(out, reinterpret_cast<const void*>(sheet + game::kSheetDrive), game::kSheetDriveBytes);
}

void PartyHudDebugDriveShadow(int packed) {
    const auto u = static_cast<std::uint32_t>(packed);
    g_shadowScale = static_cast<int>(u & 0xFF);
    g_shadowDx = static_cast<int>((u >> 8) & 0xFF) - 128;
    g_shadowDy = static_cast<int>((u >> 16) & 0xFF) - 128;
    g_maxDx = static_cast<int>(u >> 24) - 128;
    Log("debug command: the Drive number's black copy at %d%%, offset (%d, %d); MAX %+d", g_shadowScale, g_shadowDx,
        g_shadowDy, g_maxDx);
}

void PartyHudDebugDrive(int packed) {
    g_driveScale = packed & 0xFF ? packed & 0xFF : 100;
    g_driveDx = ((packed >> 8) & 0xFFF) - 2048;
    g_driveDy = ((packed >> 20) & 0xFFF) - 2048;
    Log("debug command: the other Sora's Drive gauge at %d%%, offset (%d, %d)", g_driveScale, g_driveDx, g_driveDy);
}

bool PartyHudFaceIn(std::uintptr_t from, std::uintptr_t to) {
    auto in = [from, to](std::uintptr_t p) { return p >= from && p < to; };
    return g_listed && (in(g_faceFile) || in(g_facePicture));
}

void PartyHudFrame() {
    static std::uint32_t frames = 0;
    if (++frames % 600 == 0 && (g_hitsOwn || g_hitsPeer || g_hitsMembers || g_hitsFromHost || g_hitsLocalDropped))
        Log("hud: hit events so far: our Sora's gauge %u, the other Sora's gauge %u, our companions' gauges %u (from "
            "the host %u, our own game's dropped %u)", g_hitsOwn, g_hitsPeer, g_hitsMembers, g_hitsFromHost,
            g_hitsLocalDropped);
    if (!g_on) return;
    __try {
        std::uintptr_t copy = PuppetCloneActor();  // 0 while loading, after a room change, or with no copy
        // Not the one its last update stamped (TODO 8.15): as no copy, so the take-outs below run; taken again when it is.
        const live::Held held = PuppetCloneHeld();
        const bool refused = copy && !live::Same(held);
        static bool wasRefused = false;
        static std::uint32_t refusedLines = 0;
        if (refused ? !wasRefused : copy && wasRefused) {
            if (refusedLines++ < 40)
                Log(refused ? "hud: the Sora copy isn't the one taken (liveness): out of the HUD until it is"
                            : "hud: the Sora copy is held again (liveness): back in the HUD");
            wasRefused = refused;
        }
        if (refused) copy = 0;
        g_copyHeld = copy ? held : live::Held{};
        volatile std::uintptr_t* party = Party();
        if (g_listed && copy != g_listed) {
            for (int i = 1; i < 3; ++i) {
                if (party[i] == g_listed) {
                    g_hudClear(i);
                    Log("hud: Sora copy taken out of the party list (entry %d)", i);
                }
            }
            g_listed = 0;
            g_thirdActor = 0;
            g_hpFrames = 0;
            g_peerHp = -1;
            g_peerDowned = -1;
            ForgetFace();
        }
        // The HUD is up for this room once the game has listed our own Sora; the copy needs a stat block.
        bool hudUp = party[0] != 0, ready = copy && hudUp && HasStats(copy);
        int at = !copy ? -1 : party[1] == copy ? 1 : party[2] == copy ? 2 : -1;
        if (at > 0 && !ready) {
            g_hudClear(at);
            Log("hud: Sora copy taken out of the party list (entry %d): %s", at,
                !hudUp ? "the HUD isn't up in this room" : "the copy has no stat block");
            g_listed = 0;
            at = -1;
        }
        if (!ready) {
            if (g_thirdActor) {
                Log("hud: Sora copy taken out of the third gauge: %s", refused ? "not the one taken (liveness)"
                    : !copy ? "no copy"
                    : !hudUp ? "the HUD isn't up in this room" : "the copy has no stat block");
                g_thirdActor = 0;
                g_listed = 0;
            }
            LogListChanges(copy);
            return;
        }
        // The peer's HP or downed state changed: the gauge's event for it, as the game raises them (a drop = a hit,
        // anything else = 'HP changed', which also picks the face again), or 0.
        auto peerEvent = [] {
            PeerPose peer;
            if (!AvatarLinkPeerNow(peer)) {
                g_peerHitKnown = false;  // its count may start again
                return 0u;
            }
            std::uint32_t events = 0;
            // While its room loads, a pose has no Sora and a count of 0: the real count's return played a hit on the gauge's
            // first show, in place of the game's own entrance (your report 2026-12-31, TODO 3.51).
            if (peer.hasActor && (peer.hudHit != g_peerHit || !g_peerHitKnown)) {  // its own gauge played a hit event: the same here
                if (g_peerHitKnown && (peer.hudHit & 3)) {
                    events |= 1u << (peer.hudHit & 3);
                    static int hitLogs = 0;
                    ++g_hitsPeer;
                    if (hitLogs++ < 20)
                        Log("hud: the other Sora's gauge played hit event %u in its game: its gauge here too",
                            peer.hudHit & 3u);
                }
                g_peerHit = peer.hudHit;
                g_peerHitKnown = true;
            }
            // A loss waits for the hit's own animation (the old HP in red), as TellHostHp does for a companion: told at once,
            // the bar jumped and nothing was red (issue 12, TODO 3.48).
            static int lossFrames = 0;
            const bool same = static_cast<int>(peer.downed) == g_peerDowned;
            const bool enters = g_thirdBuilt && Entering(reinterpret_cast<std::uintptr_t>(g_third));  // its first refresh read the HP
            if (peer.hp == g_peerHp && same) lossFrames = 0;
            else if (g_hpOn && !enters && (!same || peer.hp > g_peerHp || ++lossFrames >= kHitFrames)) {
                lossFrames = 0;
                g_peerHp = peer.hp;
                g_peerDowned = peer.downed;
                events |= kFlagHpChanged;
            }
            return events;
        };
        // The copy's look changed (a Drive Form, the Revert): its gauge's refresh (bit 0) picks the face again from
        // the new file, once per change; before its first refresh there is nothing to pick again (F804).
        auto faceEvent = [copy] {
            std::uintptr_t file = *reinterpret_cast<const std::uintptr_t*>(copy + kActorFaceFile);
            if (!g_faceLooked || file == g_faceFile || file == g_faceAsked) return 0u;
            g_faceAsked = file;
            static int logs = 0;
            if (logs++ < 20) Log("hud: the Sora copy's look changed: its gauge picks its face again");
            return 1u;
        };
        if (g_thirdBuilt) {  // its own gauge, always (SlideThird keeps the stack packed)
            if (at > 0) {
                g_hudClear(at);
                Log("hud: Sora copy taken out of the party list (entry %d): it has its own gauge", at);
            }
            if (g_thirdActor != copy) {
                Log("hud: the Sora copy (actor exe+0x%llX) shown in the third gauge",
                    static_cast<unsigned long long>(copy - ExeBase()));
                g_peerHitKnown = false;  // hits taken while it wasn't shown are over
            }
            g_thirdActor = copy;
            g_listed = copy;
            g_noRoomLogged = false;
            g_thirdFlagWord |= peerEvent() | faceEvent();
            LogListChanges(copy);
            return;
        }
        // No third gauge (COPY_HUD_THIRD=0, or it couldn't be built): a free friend gauge, if any.
        if (at > 0) {
            g_listed = copy;
            reinterpret_cast<volatile std::uint32_t*>(ExeBase() + kHudFlags)[at] |= peerEvent() | faceEvent();
            LogListChanges(copy);
            return;
        }
        if (g_listed == copy && g_replacedLogs++ < 5)
            Log("hud: the game replaced the Sora copy in the party list; adding it again");
        g_listed = 0;
        int entry = party[2] == 0 ? 2 : (party[1] == 0 ? 1 : -1);
        if (entry > 0) {
            g_hudSet(entry, copy);
            g_listed = copy;
            g_noRoomLogged = false;
            Log("hud: Sora copy (actor exe+0x%llX) added to the party list, entry %d",
                static_cast<unsigned long long>(copy - ExeBase()), entry);
        } else {
            if (!g_noRoomLogged) Log("hud: no empty party list entry for the Sora copy");
            g_noRoomLogged = true;
        }
        LogListChanges(copy);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

}  // namespace kh2coop
