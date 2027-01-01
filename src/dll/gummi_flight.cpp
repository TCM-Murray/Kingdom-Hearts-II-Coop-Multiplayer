// The Gummi flight in co-op (TODO 5.2 stage 1 items 5-6, docs/GUMMI_COOP.md). Each player flies their own copy; this keeps
// the moments around the flight together:
//   - the 'Gummi Battle Tips' window: the first to press waits for the other, so both flights start together;
//   - the pause (pause_sync.cpp opens it in both games): each player uses their own list; leaving it (Continue or a quit)
//     waits until the other has left theirs, the Continue row saying so (TODO 5.2c); a Retry from it restarts both;
//   - the Game Over and results lists: the first there waits until both are; then only the Host's list responds and the
//     Client's game takes the Host's pick;
//   - quitting through the pause counts as shot down: that player waits on the Game Over list;
//   - a clear counts in both saves; rank and rewards stay each player's own; a kill's treasure flies to both ships, once per
//     flight in each (TODO 5.2f); the game keeps it only at the results, so a player shot down keeps none, as in one-player
//     play; each game logs the treasure it took in a flight (TODO 5.2g);
// With KH2COOP_GUMMI_SHIP_TEST=1 the other player's ship flies in our mission, and the enemies are shared: each game keeps its
// own (they stay in step, F459), each enemy goes for the nearer ship, and kills and score reach the other game. A small gauge
// beside ours shows the other player's HP and lock-on pips, and their ships fire their guns and charged lasers and show their hits
// here, for show (TODO 5.2e: power 0, each shot turned by their view).
// Without the other game (no link, or it isn't in a flight) nothing is held.
//
// KH2COOP_GOD=1 (tests only, never in the friend package): the ship's HP stays full, so a bench flight reaches its goal.
//
// Kept across frames: the other player's ships, the gb::FRIEND objects we make outside the Teeny Ship slots (g_extra[], TODO
// 5.2h): each is cleared by the game's own free of that class (HookFriendFree) and at each flight's blueprints; the hooks only
// compare it with the object the game hands them, and every other use goes through OtherShip(), which checks the game's dead
// bit. The ship and the list are read each frame from the game's own pointers (gb::PLAYER's constructor sets the ship's and its
// destructor clears it). The small gauge's sprites
// are the game's own gauge code's: it makes them in our gauge's memory and deletes them when ours is deleted, in the same call
// as the real gauge's delete, and we touch them only while that gauge's state says they exist. A volley's enemy pointer lives
// at most two frames in g_volley, taken inside that enemy's own step and checked against its gone flag before use; once in the
// stand-in lock-on's sight it follows the game's rule for its own sights: the game's sight step runs on it every frame and
// drops it the frame the game marks the enemy gone. A hit effect holds their ship's matrix like the game's own effects on it do:
// it is played from the hook that was just handed that ship, and the ship lasts the whole flight. A gun of the other player's ships
// is changed only inside the aim the game just handed it to, never kept. g_spawned holds treasure rows (TODO 5.2f): pointers into
// the game's treasure table, only compared, cleared at each flight's tips; the table itself is read only at the tips, while its
// owner pointer still holds it (the teardown frees it and clears only that one).

#include "gummi_flight.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <intrin.h>
#include <iterator>
#include <windows.h>  // TEMP pick stack

#include "avatar_link.hpp"
#include "common.hpp"
#include "game.hpp"
#include "game_over.hpp"
#include "gear_share.hpp"
#include "gummi_menu.hpp"
#include "link_menu.hpp"
#include "pause_sync.hpp"
#include "spawn_sync.hpp"
#include "story_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kShip = 0xAF0540;                     // ptr: gb::PLAYER, 0 outside a flight
constexpr std::uintptr_t kShipHp = 0x578, kShipMaxHp = 0x57C;  // f32, i32
constexpr std::uintptr_t kShipState = 0x5D8;                   // i32: 1 starting, 2 flying, 3 goal, 4 shot down
constexpr std::int32_t kStarting = 1, kFlyingState = 2, kShotDown = 4;
constexpr std::uintptr_t kShipFlags = 0x140C;                  // u32: 0x10 the ship is going down, 0x80000 no rebirth
constexpr std::uint32_t kGoingDown = 0x10 | 0x80000;

// The menu byte (PauseSyncOpenMenu) during a flight.
constexpr std::uint8_t kMenuPause = 0x0B, kMenuGameOver = 0x0C, kMenuResults = 0x0D;

constexpr std::uintptr_t kList = 0xBEE478;       // ptr: the list of the menu that's up
constexpr std::uintptr_t kListInput = 0x2F9440;  // (list): the item confirmed, -1 no press, -2 cancel
constexpr std::uint8_t kListInputBytes[] = {0x40, 0x55, 0x53, 0x48, 0x8D, 0x6C, 0x24, 0xB1, 0x48, 0x81, 0xEC, 0x98,
                                            0x00, 0x00, 0x00, 0x48, 0x8B, 0x05, 0xA2, 0xFD, 0x45, 0x00, 0x48, 0x33};
constexpr std::int32_t kNoPress = -1, kCancel = -2, kPauseRetry = 1, kPauseGummiMenu = 7, kPauseWorldMap = 8;
// The pause input's other answers (L2383): item 0 and -4 (Start) close it as Continue like -2; -12 and -13 step an option.
constexpr std::int32_t kPauseContinue = 0, kStartClose = -4, kOptionStep1 = -13, kOptionStep2 = -12;
// shortcut: a frame count for the other's pause to open (pause_sync's 3 Start presses of 45 frames); upgrade: pause_sync
// telling us its match took or gave up.
constexpr int kFollowFrames = 150;
constexpr std::uintptr_t kListRows = 0x28, kRowText = 0x1F8;  // the list's row windows; a row's label, drawn from here (L2385)
constexpr int kMsgContinue = 0x36FB;                          // row 0's label
constexpr std::int32_t kEndRetry = 0, kLastListItem = 2;  // the Game Over and results lists: 0 Retry, 1 Gummi Menu, 2 World Map

constexpr std::uintptr_t kStartEvent = 0x20FF40;  // (event): gb::START_EVENT's update, the tips window and the count-in
constexpr std::uint8_t kStartEventBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
                                             0x83, 0xEC, 0x30, 0x40, 0x32, 0xFF, 0x48, 0x8B, 0xD9, 0x48, 0x83, 0x79};
constexpr std::uintptr_t kEventTimer = 0x8;   // float: frames in this state
constexpr std::int32_t kEventWhite = 7;       // the white light is up; past kWhiteFrames the flight itself starts and the white fades
constexpr float kWhiteFrames = 40.0f;
constexpr std::uintptr_t kEventState = 0x10;  // i32: 3 the tips wait for a press; 2 and 5 a press skips the count-in
constexpr std::uint64_t kConfirm = 0x04;      // the bit START_EVENT reads in the pad's pressed bits

// The other player's ships in our flight (stage 2, a test so far: KH2COOP_GUMMI_SHIP_TEST=1): their chosen ship's data and
// their Teeny Ships' go into blueprint objects of ours, and one gb::FRIEND outside the game's two Teeny Ship slots is built
// from each (TODO 5.2h, F1352). Both slots stay the local player's.
constexpr std::uintptr_t kShipChosen = 0x9A8824;  // u8: a ship is chosen
constexpr std::uintptr_t kShipData = 0x9A8880;    // the chosen ship's data
constexpr std::uintptr_t kTeenyChosen = 0x9A8825;  // u8 each: Teeny Ship n is brought (L228)
constexpr std::uintptr_t kTeenyData = 0x9A9080;    // Teeny Ship n's data at n x kTeenyBytes (L228)
constexpr std::size_t kTeenyBytes = 0x400;
constexpr int kTeenies = 2;
constexpr std::size_t kShipBytes = 0x800;
constexpr int kShipChunks = 2;
constexpr std::size_t kChunkBytes = kShipBytes / kShipChunks;
static_assert(kTeenyBytes == kChunkBytes, "a Teeny Ship goes in one ship packet");
constexpr std::uintptr_t kShipParts = 10;  // u16 in the ship data: its part count
constexpr std::uintptr_t kBlueprintData = 8;                         // ptr: the ship data, 0 = empty
constexpr std::uintptr_t kFillBlueprints = 0x1FA590;                 // (heap): fills the blueprints for a flight
constexpr std::uint8_t kFillBlueprintsBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
                                                 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8};
constexpr std::uintptr_t kLoadBlueprint = 0x2061D0;  // (blueprint, ship data, heap)
constexpr std::uint8_t kLoadBlueprintBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24,
                                                0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x49, 0x8B, 0xF0};
// It flies where the other player flies: these three gb::OBJ vectors are what the game draws a ship from.
constexpr std::uintptr_t kObjVectors[] = {0x08, 0x28, 0x38};  // position on the rail's plane; the two directions that turn it
constexpr int kVectors = 3;
constexpr std::uintptr_t kRail = 0xAEA1A0;  // the rail object (exe+0x1E8ED0 returns it, L2360)
constexpr std::uintptr_t kPlaceAcrossRail = kRail + 0x80;  // f32 x, then y: our ship's place; the stick only adds to it
constexpr float kStartApart = 50.0f;                          // the Host starts this far left of the rail's centre, the Client right
constexpr std::uintptr_t kFriendSlot = 0x438;       // i32: gb::FRIEND's Teeny Ship slot
constexpr std::uintptr_t kFriendMatrix = 0x22B4B0;  // (its VTABLE object, friend): builds what's drawn from those vectors
constexpr std::uint8_t kFriendMatrixBytes[] = {0x48, 0x8B, 0xCA, 0xE9, 0x38, 0x9F, 0xFB, 0xFF};
constexpr float kPoseLimit = 100000.0f;  // the farthest a value in a pose from the network may be
constexpr float kMapLimit = 1000000.0f;  // the same for a place on the mission's map: routes go past 280,000 (F1695)
constexpr float kHiddenY = 30000.0f;     // an extra ship with nowhere to be goes this far below the rail (y points down)
// A friend's stats add to the player's: the other player's go to a state of their own.
constexpr std::uintptr_t kShipStats = 0x1FB8B0;  // (gumiship, gb::PLAYER_STATE)
constexpr std::uint8_t kShipStatsBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
                                            0x74, 0x24, 0x18, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57};
constexpr std::uintptr_t kGumishipBlueprint = 0x90;   // i32: 0 the player's blueprint, slot + 1 a friend's
constexpr std::uintptr_t kNewPlayerState = 0x225C30;  // (state): gb::PLAYER_STATE's constructor
constexpr std::uint8_t kNewPlayerStateBytes[] = {0x48, 0x8D, 0x05, 0x39, 0x02, 0x39, 0x00, 0x48,
                                                 0xC7, 0x41, 0x3C, 0x64, 0x00, 0x00, 0x00};
constexpr std::size_t kPlayerStateBytes = 0x68;
// The extra ships (F1352): a gb::FRIEND each, made after the game's own ships, built from a blueprint object of ours (L2363-L2367).
constexpr std::uintptr_t kShipsMade = 0x1FCF00;  // (): makes gb::PLAYER and its two gb::FRIEND
constexpr std::uint8_t kShipsMadeBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
constexpr std::uintptr_t kPartPlace = 0x1FAFE0;  // (gumiship, matrix): places a ship's parts, every frame, from its blueprint
constexpr std::uint8_t kPartPlaceBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41, 0x56};
constexpr std::uintptr_t kFriendFree = 0x22B410;  // (its VTABLE object, friend): frees its parts and itself
constexpr std::uint8_t kFriendFreeBytes[] = {0x48, 0x85, 0xD2, 0x74, 0x29, 0x53, 0x48, 0x83, 0xEC, 0x20};
constexpr std::uintptr_t kGummiAlloc = 0x1E1FA0;  // (size): the flight heap's allocator
constexpr std::uint8_t kGummiAllocBytes[] = {0x48, 0x8B, 0xD1, 0x45, 0x33, 0xC0, 0x48, 0x8B, 0x0D};
constexpr std::uintptr_t kFriendNew = 0x22B500;  // (memory, place, angles, slot): gb::FRIEND's constructor; slot 0 / 1 builds its parts
constexpr std::uint8_t kFriendNewBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
constexpr std::uintptr_t kPlayerBlueprint = 0xAEF488;  // the player's blueprint object: what any index but 1 and 2 reads
constexpr std::uintptr_t kGumishipParts = 0x98, kPartNext = 0x540;  // the first part; a part's next (handle)
constexpr std::size_t kFriendBytes = 0x5A0, kBlueprintBytes = 0x28;
constexpr std::int32_t kExtraSlot = 2, kExtraIndex = 3;  // the first extra's; the k-th takes + k (any but 0 to 2 reads kPlayerBlueprint)
constexpr int kExtras = 1 + kTeenies;  // the other player's ship, then their Teeny Ship 0 and 1
constexpr std::uintptr_t kFriendDrawn = 0x298 + 0x30;  // the matrix part placement takes (exe+0x22B470): its translation
// Shared enemies. For an enemy's step our ship's place is the other ship's when theirs is nearer; what it does there is only
// for show here, because the other game's copy of that enemy does it to them for real.
constexpr std::uintptr_t kObjectStep = 0x1E7880;  // (gb::OBJ): one object's step for this frame
constexpr std::uint8_t kObjectStepBytes[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0x60, 0x0F, 0xB6,
                                             0x81, 0xFC, 0x01, 0x00, 0x00, 0x48, 0x8B, 0xF9};
constexpr std::uintptr_t kMotionSet = 0x217390;  // (motion player, motion, blend, start): every motion an object starts goes through here (F466)
constexpr std::uint8_t kMotionSetBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74,
                                            0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x0F};
constexpr std::uintptr_t kShotAim = 0x1F1B20;  // (enemy gun, out start, out direction): every enemy shot and beam is aimed here (L247)
constexpr std::uint8_t kShotAimBytes[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x70, 0x18, 0x4C,
                                          0x89, 0x70, 0x20, 0x55, 0x48, 0x8D, 0x68, 0xD8};
constexpr std::uintptr_t kEnemyGunOwner = 0x38, kEnemyGunKind = 0x92, kEnemyGunFlags = 0x9C;  // its object; u8 what it fires (L253); u32
constexpr std::uint32_t kGunReadsShip = (1u << 6) | (1u << 13);                                // flags: aims at our ship, starts at it
constexpr std::uintptr_t kGunFire = 0x1F0C50;  // (enemy gun, start, direction): makes one shot of the gun's kind (L253)
constexpr std::uint8_t kGunFireBytes[] = {0x40, 0x55, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x70};
constexpr std::uintptr_t kHomingStep = 0x221450;  // (gb::ENEMY_HOMING) -> still flying: steers toward its target's place (L253)
constexpr std::uint8_t kHomingStepBytes[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18, 0x55, 0x48, 0x8D, 0x68, 0xA1};
constexpr std::uintptr_t kHomingHit = 0x221650;  // (gb::ENEMY_HOMING, ?, its centre) -> hit: hurts our ship, or stops the missile steering near it (L253)
constexpr std::uint8_t kHomingHitBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x50};
constexpr std::uintptr_t kNewestHoming = 0xAF8410, kHomingVtable = 0x5B5CE0;  // ptr: the last one made; gb::ENEMY_HOMING's vtable
constexpr std::uintptr_t kHomingTarget = 0x98, kHomingDone = 0xA4;           // the object it steers to; u8: it stopped steering
constexpr std::uint8_t kHomingKind = 0x25;
constexpr float kHomingNear = 400.0f;  // the game stops a missile steering this near the ship's own sphere (exe+0x221650)
constexpr float kShipBlock = 10.0f;    // a ship's sides in blocks times this (exe+0x623BB4) give its size (exe+0x52E520)
constexpr std::uintptr_t kObjMotionPlayer = 0xB8, kObjMotion = 0xD4;  // the player; i32: the motion it's on
constexpr std::uintptr_t kObjPlace = 0x1E6BA0;  // (gb::OBJ, out vec4): its place in the world
constexpr std::uint8_t kObjPlaceBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83,
                                           0xEC, 0x20, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xD9};
constexpr std::uintptr_t kObjType = 0xAC;                  // i32: 2 and 3 are enemies
constexpr std::int32_t kEnemyTypeA = 2, kEnemyTypeB = 3;
constexpr std::uintptr_t kObjRow = 0x238;                  // ptr: the row it was built from, +0 i32 its kind
constexpr std::uintptr_t kEnemyFlags = 0x470;              // u32: bit 0 going down
constexpr std::uint32_t kEnemyGoingDown = 1;
constexpr std::uint32_t kEnemyNoDown = 0x200;  // exe+0x214350 does nothing for such an enemy
constexpr std::uintptr_t kEnemyContact = 0x213D70;  // (enemy): it touches our ship
constexpr std::uint8_t kEnemyContactBytes[] = {0x40, 0x56, 0x48, 0x83, 0xEC, 0x50, 0x8B, 0x91,
                                               0x70, 0x04, 0x00, 0x00, 0x48, 0x8B, 0xF1, 0x8B};
constexpr std::uintptr_t kEnemyDown = 0x214350;  // (enemy, award): 1 adds its score, 0 only blows it up and removes it
constexpr std::uint8_t kEnemyDownBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x48, 0x83,
                                            0xEC, 0x40, 0x8B, 0x81, 0x70, 0x04, 0x00, 0x00};
constexpr std::uintptr_t kAddScore = 0x207A50;  // (points)
constexpr std::uint8_t kAddScoreBytes[] = {0x80, 0x3D, 0xDD, 0x36, 0x52, 0x00, 0x00, 0x75,
                                           0x31, 0x03, 0x0D, 0xD1, 0x36, 0x52, 0x00, 0x89};
constexpr std::uintptr_t kScore = 0x72B130;         // i32
// A kill's score and heal orbs (L238). The game drops them only for a kill that awards, so the other player's kills need this call.
constexpr std::uintptr_t kDropOrbs = 0x214570;  // (enemy)
constexpr std::uint8_t kDropOrbsBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0x81, 0x70, 0x04, 0x00, 0x00, 0x48, 0x8B, 0xD9, 0xC1};
constexpr std::uintptr_t kEnemyHit = 0x214190;  // (enemy, attack): what every player shot calls; the enemy reacts in its own step
constexpr std::uint8_t kEnemyHitBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9};
constexpr std::uintptr_t kEnemyHp = 0x450;       // i32: -1 once shot down
constexpr std::uintptr_t kEnemyFlash = 0x454;    // f32: frames of the white hit flash left
constexpr std::uintptr_t kObjTint = 0xA8;        // u32: its colour during the flash
constexpr std::uintptr_t kObjAge = 0xB0;         // f32: frames since it was made, advanced by its own step
constexpr float kHitFlash = 8.0f;                // the values exe+0x214190 writes
constexpr std::uint32_t kHitTint = 0x80FFFFFF;
constexpr std::uintptr_t kAttackPower = 0x18;    // i32 in the attack exe+0x214190 takes: 0 costs no HP but still marks the enemy
constexpr std::uint32_t kEnemyFlashed = 0x20, kEnemyNoFlash = 0x0A;
constexpr std::uint32_t kEnemyTouched = 0x400;  // in kEnemyFlags: it touched our ship; its script reads both marks in its step (L2589)
// ptr: an enemy's own path through the map, 0 = none; how far along it is: +0x1C, eased from +0x20 (L2589).
constexpr std::uintptr_t kEnemyPath = 0x460, kPathAlong = 0x1C, kPathRaw = 0x20;
constexpr float kPathLimit = 1e8f;  // the farthest along from the network: 950,000 seen halfway through route 2
constexpr std::uintptr_t kScriptRandom = 0x7535C0;  // u32: what scripts roll (L243); not the flight's number
constexpr std::uintptr_t kScriptRoll = 0x41DBF0;     // trap_random_get: its first instruction names kScriptRandom
constexpr std::uint8_t kScriptRollBytes[] = {0x69, 0x05, 0xC6, 0x59, 0x33, 0x00, 0xCD, 0x0D, 0x01, 0x00};
// A kill's treasure (L2361, TODO 5.2f): what exe+0x214350 gives for an awarding kill, run for the other player's kills too.
constexpr std::uint32_t kEnemyNoTreasure = 0x800;  // in kEnemyFlags: that kill gives neither treasure nor orbs
constexpr std::uintptr_t kTreasureRow = 0x208240;  // (u32 carrier index) -> its row on this route and mission, 0 none
constexpr std::uint8_t kTreasureRowBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x8B};
constexpr std::uintptr_t kTreasureGot = 0x2087C0;  // (row) -> this save has it: its bit in kTreasureBits
constexpr std::uint8_t kTreasureGotBytes[] = {0x8B, 0x11, 0x8B, 0xC2, 0x8B, 0xCA, 0x48, 0xC1, 0xE8, 0x05, 0x48, 0x8D, 0x15, 0x3F, 0x20, 0x7B};
constexpr std::uintptr_t kTreasureSpawn = 0x208A70;  // (obj, row): the item that flies to our ship from the obj's place
constexpr std::uint8_t kTreasureSpawnBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
constexpr std::uintptr_t kTreasureBits = 0x9BA810;  // u32[]: a bit per row this save has; set only at the results (L2371)
constexpr int kTreasureWords = 18;                  // rows' bits go up to 552 (L2362)
constexpr std::uintptr_t kTreasureTable = 0xAF5318;  // ptr to treasure.bin: i32 row count at +4, 0x20-byte rows from +8
constexpr std::uintptr_t kTreasureOwner = 0xAF5328;  // the same block's owner: the teardown frees it and clears this one only
constexpr std::uintptr_t kTreasureRows = 8, kRowBytes = 0x20, kRowItem = 4, kRowWhere = 8;  // +0 bit, +4 item, +8 route, mission, carrier
constexpr int kMaxTreasureRows = 1024, kMaxSpawned = 64, kMaxTreasureLogs = 24;
constexpr std::int32_t kMaxCarrier = 0xFF;  // the row's carrier index is a byte (L2362)
// What exe+0x1E66A0 reads of the object the spawn is handed: +0x08 place, +0x1F8 bit 1 (on the rail's plane), +0x418 hit list.
constexpr std::uintptr_t kObjFlags = 0x1F8, kObjHitList = 0x418;
constexpr std::uint32_t kOnRailPlane = 2;
constexpr float kTreasureRise = 120.0f;  // a lost carrier's treasure starts this far above our ship (y down) and flies in
constexpr std::uintptr_t kEnemyTreasure = 0x21C;  // i32: non-zero, it drops a treasure instead, in the game that made the kill
constexpr std::uintptr_t kOrbScoreReturns[] = {0x20E56C, 0x20E5E9};  // the orb pickup's two calls of exe+0x2339B0, which jumps to kAddScore
// The other player's small gauge: the game's gb::MENU_GAUGE built a second time in our memory (L233, L234). It reads every
// value through the ship global, so for its step that global points at a stand-in holding the other player's numbers.
constexpr std::uintptr_t kGauge = 0x72C388;      // the game's gauge
constexpr std::uintptr_t kGaugeCtor = 0x235610;  // (gauge)
constexpr std::uint8_t kGaugeCtorBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D, 0x05, 0xF3, 0x0B, 0x38, 0x00, 0x48, 0x8B, 0xD9};
constexpr std::uintptr_t kGaugeClear = 0x236590;  // (gauge): zeroes its pointers and state
constexpr std::uint8_t kGaugeClearBytes[] = {0x33, 0xC0, 0x48, 0xC7, 0x81, 0x8C, 0x01, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3F, 0x48, 0x89, 0x41};
constexpr std::uintptr_t kGaugeStep = 0x235A10;  // (gauge): each frame
constexpr std::uint8_t kGaugeStepBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x8B, 0x89, 0x88, 0x01, 0x00, 0x00, 0x83};
constexpr std::uintptr_t kGaugeDelete = 0x2358C0;  // (gauge): deletes its sprites
constexpr std::uint8_t kGaugeDeleteBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
constexpr std::size_t kGaugeBytes = 0x1A0;
constexpr std::uintptr_t kGaugeState = 0x188, kGaugeFadeDone = 0x198;  // i32: 0 none, 1 build, 2 running, 3 fading; u8
constexpr std::int32_t kGaugeNone = 0, kGaugeBuild = 1, kGaugeRunning = 2, kGaugeFading = 3;
constexpr std::uintptr_t kGaugeOnceSprites[] = {0x08, 0x10, 0x18};               // the game offsets these once, by kGaugeBaseX
constexpr std::uintptr_t kGaugeFrameSprites[] = {0x20, 0x30, 0x40, 0x148};       // the step places these every frame
constexpr std::uintptr_t kGaugeMasks[] = {0x158, 0x170};                         // gb::CIRCLE_MASK: the HP ring
constexpr std::uintptr_t kGaugeOtherSprites[] = {0x28, 0x38, 0x150};             // scaled, not moved
constexpr std::uintptr_t kGaugePips = 0x48;                                      // sprite pointers, one per pip
constexpr std::int32_t kGaugeBaseX = 0x55;
constexpr std::uintptr_t kSpriteX = 0x1B4, kSpriteY = 0x1B8;                     // i32
constexpr std::uintptr_t kSpriteSeqFlags = 0xF8, kSpriteScale = 0x188;           // u32 (bit 1 turns the scale on); f32 uniform, x, y
constexpr std::uint32_t kSeqScaled = 2;
constexpr std::uintptr_t kMaskX = 0x8, kMaskY = 0xC, kMaskRadius = 0x14;         // i32 each
constexpr std::int32_t kMaskRadiusFull = 100;
constexpr float kOtherGaugeScale = 0.6f;
constexpr std::int32_t kOtherGaugeDx = -90, kOtherGaugeDy = 20;                  // from the game's gauge, bottom right: just left of it
// Every laser part adds its pips to our player's gb::LOCKON, whichever ship it's on (L235): the other player's ship must not.
constexpr std::uintptr_t kBuildParts = 0x1FAB30;  // (gumiship, blueprint): builds a ship's parts
constexpr std::uint8_t kBuildPartsBytes[] = {0x40, 0x53, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0x6C, 0x24, 0x40, 0x48, 0x8B, 0xF9, 0x48};
constexpr std::size_t kShipBytesAll = 0x1410;
constexpr std::uintptr_t kLockon = 0xB90, kLockonState = kLockon + 0x708, kPips = kLockon + 0x71C;  // gb::LOCKON in gb::PLAYER
constexpr std::uintptr_t kSights = kLockon + 8, kSightBytes = 0x38, kSightState = 0x34;
constexpr std::uintptr_t kPipCounts = kLockon + 0x70C;  // one count per laser kind (4), then the total the gauge draws
constexpr int kPipCountFields = 5;
// The other player's charged lasers (L236): their ship's own guns, told to fire at a second gb::LOCKON in our memory.
constexpr std::uintptr_t kPlayerFire = 0x1FE6C0;  // (gb::PLAYER): the lock-on's release; fires the ship's guns, then both Teeny Ships'
constexpr std::uint8_t kPlayerFireBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
constexpr std::uintptr_t kGunTake = 0x2326C0;     // (gb::LOCKON_GUN, gb::LOCKON, sound): takes the next locked sight to fire at
constexpr std::uint8_t kGunTakeBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x89, 0x9C, 0x00, 0x00, 0x00, 0x01, 0x48, 0x8B, 0xC2};
constexpr std::uintptr_t kGunPower = 0x68;        // i32: what its laser's hit takes off
constexpr std::uintptr_t kFriendFire = 0x22B7C0;  // (gb::FRIEND, gb::LOCKON): its guns take one sight each
constexpr std::uint8_t kFriendFireBytes[] = {0x48, 0x81, 0xC1, 0x40, 0x04, 0x00, 0x00, 0xE9, 0x44, 0xFE, 0xFC, 0xFF};
constexpr std::uintptr_t kFriendFireMore = 0x22B7D0;  // the same for the group 2 guns, called until group 2 has no sights left
constexpr std::uint8_t kFriendFireMoreBytes[] = {0x48, 0x81, 0xC1, 0x40, 0x04, 0x00, 0x00, 0xE9, 0xC4, 0xFE, 0xFC, 0xFF};
// The other player's guns (L2359, TODO 5.2e): their ships' own gun parts, asked to fire while their fire is held, for show.
constexpr std::uintptr_t kShipGuns = 0x1FBBD0;  // (gumiship): asks each gun part to fire; the game calls it while fire is held
constexpr std::uint8_t kShipGunsBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF9, 0x33, 0xDB, 0x90};
constexpr std::uint32_t kGunAlongView = 0x100, kGunAlongOwner = 0x400;  // what turns a shot: the rail's view, or its owner (L2372)
constexpr int kFireFresh = 3;  // a "fire held" older than kFireFresh frames is let go
constexpr float kSameView = 0.001f, kTurnSlack = 0.05f;
constexpr std::uintptr_t kLockonStep = 0x1F7900;  // (gb::LOCKON): runs each sight's states
constexpr std::uint8_t kLockonStepBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x81, 0xEC, 0x80, 0x00};
constexpr std::uintptr_t kTeenyShips = 0x688;     // two gb::FRIEND* in gb::PLAYER
constexpr std::uintptr_t kPlayerGumi = 0x488, kFriendGumi = 0x440, kPartGumi = 0x548;  // TEMP gun aim: the gumiship in gb::PLAYER, gb::FRIEND, a part (L2357)
constexpr std::uintptr_t kGunGroup = 0x90, kRailView = kRail + 0x94;  // TEMP gun aim: u16 its group; i32 the view 0-3 (L2360)
constexpr std::uintptr_t kObjDead = 0x1FC;        // u8, bit 0: the game's own "this object is gone"
constexpr std::size_t kLockonBytes = 0x780;
constexpr std::uintptr_t kSightPlace = 8, kSightTarget = 0x18, kSightPart = 0x20, kSightGroup = 0x30;
constexpr std::int32_t kSightFree = 0, kSightFiring = 4, kSightFlying = 5, kGroupMore = 2, kMaxGroup = 3;
constexpr int kVolleyMatchFrames = 2;  // one whole frame of enemy steps, so each sight has met every enemy
// The hit effect the player's step plays on its own ship (L237), played on the other player's ship when they're hit.
constexpr std::uintptr_t kEffects = 0xAEA388;     // the manager exe+0x1F00A0 returns
constexpr std::uintptr_t kPlayEffect = 0x2C6E00;  // (manager, id, description, attached, 0, 0)
constexpr std::uint8_t kPlayEffectBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x56, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B};
constexpr std::uintptr_t kObjMatrix = 0x240;
constexpr std::int32_t kEffectHit = 1;
constexpr std::uint32_t kShipHitFrame = 2;  // in kShipFlags: set for the one step that played the hit effect
constexpr std::int32_t kSightLocked = 1, kMaxPips = 32, kMaxShipHp = 100000;
constexpr float kKillRange = 80.0f;       // on each axis: two games' copies of one enemy were at most about 70 apart
constexpr int kMaxKills = 64;             // a laser volley can down a whole screen at once (44 enemies seen on one)
constexpr int kKillFrames = 90;           // how long a kill waits for an enemy the other game hasn't made yet
constexpr int kMaxLostKillLogs = 40;      // a session
constexpr int kOwnKillFrames = 120;       // how long a kill of ours can still turn out to be the other game's too
constexpr int kMaxTracked = 512, kMaxKindIds = 0x1000;  // the most seen at once is about 75; kinds reach 0x593
constexpr int kLiveFrames = 2;            // for compares of an enemy's address only: to read or write it, LiveEnemy
constexpr int kTrackStaleFrames = 120;    // then its entry can be given to a new enemy
constexpr int kMaxHits = 24;              // enemies hit in one message
constexpr int kHitEvery = 6;              // frames between hit messages
constexpr std::int32_t kMaxHitDamage = 1000000;  // the most one message from the network may take
// Each game's strong enemy plays its own moves on the same dice (L243); the Host corrects its place, HP and target.
// Below this HP the two copies stay within 20 units of each other anyway, and a fast one that followed would only lag (F466).
constexpr std::int32_t kStrongHp = 3000;
constexpr int kMaxStrong = 8;             // in one message; two bosses at once so far, arms aren't sent (they ride on the body)
constexpr int kStrongEvery = 3;           // frames between the Host's messages: a damaged boss covers hundreds of units in half a second
constexpr int kStrongStale = 30;          // with no message for this long the Client's copy acts for itself again
constexpr float kStrongEase = 0.5f;       // share of the way to the Host's place moved each frame
constexpr float kStrongSnap = 200.0f;     // further off than this it jumps there
constexpr float kPathEase = 0.25f;        // share of the way to the Host's place on its path, once per message
constexpr std::int32_t kMaxMotionId = 0xFFFF;
constexpr float kMaxBlend = 120.0f;       // frames; the game asks for 0 or 8
constexpr int kScoreEvery = 6;            // frames between score messages
constexpr std::int32_t kScoreLimit = 1000000;  // the most one message from the network may add
constexpr int kStatsEvery = 300;          // frames between the log's counts

constexpr int kStatusEvery = 10;         // frames
constexpr int kLoadGraceFrames = 1800;   // the tips wait this long for a game that hasn't reached its flight

constexpr std::uint32_t kMagic = 0x6632484B;  // "KH2f"
constexpr std::uint8_t kVersion = 6;  // 6: kReady (5.64); 5: a strong enemy's marks and path, a hit's touch (5.55); 2: Teeny Ships in the ship and pose packets (TODO 5.2h); 3: their fire and view, a kill's treasure (5.2e, 5.2f); 4: kWaiting (5.2c)

enum Phase : std::uint8_t { kOutside, kTips, kTipsPressed, kFlying, kPaused, kDown, kBusy, kAtList, kWaiting, kReady, kPhaseCount };
const char* const kPhaseName[kPhaseCount] = {"outside a flight", "at the tips",       "at the tips, pressed",
                                             "flying",           "paused",            "shot down",
                                             "at the goal",      "at the end list",   "paused, waiting for the other player",
                                             "at the white light"};
bool InPause(std::uint8_t phase) { return phase == kPaused || phase == kWaiting; }
bool AtStart(std::uint8_t phase) { return phase == kTips || phase == kTipsPressed || phase == kReady; }
bool ShipOut(std::uint8_t phase) { return AtStart(phase) || phase == kFlying; }
enum Kind : std::uint8_t { kStatus, kPick, kRestart, kCleared, kShipChunk, kShipPose, kKill, kScoreAdd, kShipGauge, kShipVolley, kHit, kStrong };

#pragma pack(push, 1)
struct Packet {
    std::uint32_t magic, build;
    std::uint8_t version, kind, arg;  // kStatus: our Phase; kPick: the list item the Host confirmed
};
struct ShipPacket {
    std::uint32_t magic, build;
    std::uint8_t version, kind, index;  // index 0, 1: the ship's halves; kShipChunks + n: Teeny Ship n, whole
    std::uint8_t brings;                // bit n: the sender brings Teeny Ship n
    std::uint32_t sum;  // of the whole ship: the two halves of one ship carry the same
    std::uint8_t data[kChunkBytes];
};
struct PosePacket {
    std::uint32_t magic, build;
    std::uint8_t version, kind;
    float pose[kVectors * 3];  // kObjVectors' x, y, z in order
    std::uint8_t teenyOut;     // bit n: teeny[n] holds Teeny Ship n's this frame
    float teeny[kTeenies][kVectors * 3];
    std::uint8_t firing;  // our game asked our guns to fire this frame or the last
    float view[3][3];     // the rail's turn this frame (kRail rows 0-2): what turns our shots
};
struct KillPacket {
    std::uint32_t magic, build;
    std::uint8_t version, kind;
    std::uint32_t id;        // Tracked::id, 0 = the sender has none
    std::int32_t enemyKind;  // its row's id
    float place[3];
    std::int32_t points;    // what it gave the sender
    std::int32_t treasure;  // its carrier index (kEnemyTreasure), 0 none: each game finds its own row and bit
};
struct HitEntry {
    std::uint32_t id;
    std::int32_t damage;   // 0: only a touch
    std::uint8_t touched;  // the Client's: this strong enemy touched its ship
    std::uint8_t flashes;  // the Client's: a strong enemy's steps that its shots marked
};
struct HitPacket {
    std::uint32_t magic, build;
    std::uint8_t version, kind, count;
    HitEntry hits[kMaxHits];
};
struct StrongState {
    std::uint32_t id;
    std::int32_t motion, hp;
    float blend;
    float at[3];  // kObjVectors[0]
    std::uint8_t aimsAtClient;  // which ship it's after: both games must agree, or a hit lands on both players or neither
    std::uint8_t flashes, touches;  // its steps so far with each mark, counted round
    float along;                    // how far along its own path, -1 = it has none
};
struct StrongPacket {
    std::uint32_t magic, build;
    std::uint8_t version, kind, count;
    std::uint16_t seq;  // counts up all session: a late older one is dropped
    StrongState list[kMaxStrong];
};
struct ScorePacket {
    std::uint32_t magic, build;
    std::uint8_t version, kind;
    std::int32_t points;
};
struct GaugePacket {
    std::uint32_t magic, build;
    std::uint8_t version, kind;
    float hp;
    std::int32_t maxHp;
    std::uint8_t lockonState, pips;
    std::uint32_t lit;  // bit per pip
    std::uint8_t hits;  // counts up per hit taken, so a lost packet can't lose one
};
struct VolleySight {
    float place[3];
    std::int32_t enemyKind;
    std::uint8_t part, group;
};
struct VolleyPacket {
    std::uint32_t magic, build;
    std::uint8_t version, kind, count;
    VolleySight sights[kMaxPips];
};
#pragma pack(pop)

using PFN_ListInput = std::int32_t(__fastcall*)(std::uintptr_t);
using PFN_StartEvent = std::uintptr_t(__fastcall*)(std::uintptr_t);
using PFN_FillBlueprints = void(__fastcall*)(std::uintptr_t);
using PFN_LoadBlueprint = void(__fastcall*)(std::uintptr_t, const void*, std::uintptr_t);
using PFN_FriendMatrix = void(__fastcall*)(std::uintptr_t, std::uintptr_t);
using PFN_ShipStats = void(__fastcall*)(std::uintptr_t, std::uintptr_t);
using PFN_NewPlayerState = void(__fastcall*)(void*);
using PFN_ObjectStep = void(__fastcall*)(std::uintptr_t);
using PFN_MotionSet = void(__fastcall*)(std::uintptr_t, std::int32_t, float, float);
using PFN_ShotAim = void(__fastcall*)(std::uintptr_t, float*, float*);
using PFN_HomingStep = bool(__fastcall*)(std::uintptr_t);
using PFN_HomingHit = bool(__fastcall*)(std::uintptr_t, std::uintptr_t, const float*);
using PFN_ObjPlace = void(__fastcall*)(std::uintptr_t, float*);
using PFN_EnemyContact = void(__fastcall*)(std::uintptr_t);
using PFN_EnemyDown = void(__fastcall*)(std::uintptr_t, std::uint8_t);
using PFN_EnemyHit = std::int32_t(__fastcall*)(std::uintptr_t, std::uintptr_t);
using PFN_AddScore = void(__fastcall*)(std::int32_t);
using PFN_Gauge = void(__fastcall*)(std::uintptr_t);

bool g_on = false;
PFN_Gauge g_realGaugeStep = nullptr, g_realGaugeDelete = nullptr, g_gaugeClear = nullptr;
void(__fastcall* g_buildParts)(std::uintptr_t, std::int32_t) = nullptr;
alignas(16) std::uint8_t g_otherGauge[kGaugeBytes] = {};  // stays put: the game keeps pointers into it for its ring's draw
alignas(16) std::uint8_t g_standShip[kShipBytesAll] = {};  // only the fields the gauge reads are ever set
GaugePacket g_peerGauge = {};
bool g_peerGaugeReady = false;
void(__fastcall* g_realPlayerFire)(std::uintptr_t) = nullptr;
void(__fastcall* g_realGunTake)(std::uintptr_t, std::uintptr_t, std::uint8_t) = nullptr;
void(__fastcall* g_friendFire)(std::uintptr_t, std::uintptr_t) = nullptr;
void(__fastcall* g_friendFireMore)(std::uintptr_t, std::uintptr_t) = nullptr;
PFN_Gauge g_lockonStep = nullptr;
alignas(16) std::uint8_t g_standLockon[kLockonBytes] = {};  // stays put: their guns and lasers keep pointers to its sights
struct VolleyAim {
    float place[3];
    std::int32_t enemyKind, part, group;
    std::uintptr_t enemy;  // our copy of their target; only between MatchVolley and FireVolley
    float best;
};
VolleyAim g_volley[kMaxPips] = {};
int g_volleyCount = 0, g_volleyFrames = 0;
struct EffectDescription {  // as the game builds one on the stack
    float offset[4], angle[4], scale[4];
    std::uintptr_t matrix;
    std::uint64_t unused;
    std::uint16_t attached;
};
std::uintptr_t(__fastcall* g_playEffect)(std::uintptr_t, std::int32_t, const EffectDescription*, std::int32_t, std::uintptr_t, std::uintptr_t) = nullptr;
std::uint8_t g_hitsOut = 0;
bool g_showOtherHit = false;
PFN_ListInput g_realListInput = nullptr;
PFN_StartEvent g_realStartEvent = nullptr;
PFN_FillBlueprints g_realFillBlueprints = nullptr;
PFN_LoadBlueprint g_loadBlueprint = nullptr;
std::uint8_t g_shipSent[kShipBytes] = {};       // the ship we last told the other game about
std::uint8_t g_teenySent[kTeenies][kTeenyBytes] = {};
std::uint8_t g_bringsSent = 0;
bool g_shipSentValid = false;
std::uint8_t g_peerShipIn[kShipBytes] = {};     // the other's ship as its halves arrive
std::uint32_t g_peerShipInSum = 0;
int g_peerShipInHave = 0;                       // bit per half
// What has arrived, whole and checked; a flight takes it at its start (HookFillBlueprints), so what the game reads never
// changes under a flight.
std::uint8_t g_peerShipNext[kShipBytes] = {};
bool g_peerShipNextReady = false;
std::uint8_t g_peerTeenyNext[kTeenies][kTeenyBytes] = {};
bool g_peerTeenyNextReady[kTeenies] = {};
std::uint8_t g_peerBrings = 0;                  // bit n: they bring Teeny Ship n
std::uint8_t g_peerShip[kShipBytes] = {};       // stays put: the game keeps a pointer to it for the flight
std::uint8_t g_peerTeeny[kTeenies][kTeenyBytes] = {};  // likewise
bool g_peerShipReady = false;
PFN_FriendMatrix g_realFriendMatrix = nullptr;
PFN_ShipStats g_realShipStats = nullptr;
PFN_NewPlayerState g_newPlayerState = nullptr;
// KH2COOP_GUMMI_EXTRA_FAIL, forced failure cases for the bench: 1 no memory for extra ship 0 (their ship), 2 their Teeny Ships'
// data never arrived.
int ExtraFail() {
    static const int fail = EnvInt("KH2COOP_GUMMI_EXTRA_FAIL", 0);
    return fail;
}
alignas(16) std::uint8_t g_extraBlueprint[kExtras][kBlueprintBytes] = {};  // stay put while the extra ships live
alignas(16) std::uint8_t g_extraState[kExtras][kPlayerStateBytes] = {};    // their gumiships keep pointers to them
bool g_extraBlueprintReady[kExtras] = {};
int g_makingExtra = -1;  // the extra being made, -1 none
// The extra gb::FRIEND objects. Kept across frames: each cleared by the game's free of that class (HookFriendFree) and at each
// flight's blueprints. The hooks compare them with the object the game hands them; OtherShip() also checks the dead bit, since
// the game kills its objects a little before it frees them.
std::uintptr_t g_extra[kExtras] = {};
int g_extraPlaced[kExtras] = {}, g_extraFrames = 0;
bool g_extraSeen[kExtras] = {};  // it has had a place from the other game since it was made
int ExtraOf(std::uintptr_t friendObj) {
    for (int k = 0; k < kExtras; ++k)
        if (friendObj && g_extra[k] == friendObj) return k;
    return -1;
}
// Extra ship k while the game hasn't killed it.
std::uintptr_t LiveExtra(int k) {
    std::uint8_t dead = 1;
    return g_extra[k] && ReadAny(g_extra[k] + kObjDead, &dead) && !(dead & 1) ? g_extra[k] : 0;
}
// The other player's ship in our flight: extra ship 0.
std::uintptr_t OtherShip() { return LiveExtra(0); }
// The extra ship a gun belongs to, -1 none: its owner is one of the extra's parts (L2367), whose gumiship is the extra's.
int ExtraOfGun(std::uintptr_t gun);
bool Sharing();
bool ReadView(float (*view)[3]);
// Their fire and view (TODO 5.2e), from their pose packets.
bool g_peerFiring = false, g_peerViewReady = false;
float g_peerView[3][3] = {};
int g_peerPoseFrame = 0, g_fireFrame = -100;
void(__fastcall* g_realShipGuns)(std::uintptr_t) = nullptr;
// A kill's treasure (TODO 5.2f, 5.2g).
std::uintptr_t(__fastcall* g_treasureRow)(std::uint32_t) = nullptr;
bool(__fastcall* g_treasureGot)(std::uintptr_t) = nullptr;
void(__fastcall* g_treasureSpawn)(std::uintptr_t, std::uintptr_t) = nullptr;
std::uintptr_t g_spawned[kMaxSpawned] = {};  // rows whose item this game spawned this flight; compared only
int g_spawnedCount = 0;
std::uint32_t g_treasureStart[kTreasureWords] = {};
bool g_treasureStartReady = false;
struct MissionRow {
    std::uint32_t bit, item;
    std::uint8_t carrier;
};
MissionRow g_missionRows[kMaxSpawned] = {};  // this mission's treasure rows, noted at the tips: the log can't read the table later
int g_missionRowCount = 0;
alignas(16) std::uint8_t g_standObj[kObjHitList + 0x10] = {};  // a place for a lost carrier's treasure: what exe+0x1E66A0 reads
int TreasureFail() {  // KH2COOP_GUMMI_TREASURE_FAIL=1, a forced failure case for the bench: no carrier of theirs matches here
    static const int fail = EnvInt("KH2COOP_GUMMI_TREASURE_FAIL", 0);
    return fail;
}
void(__fastcall* g_realShipsMade)() = nullptr;
void(__fastcall* g_realPartPlace)(std::uintptr_t, std::uintptr_t) = nullptr;
void(__fastcall* g_realFriendFree)(std::uintptr_t, std::uintptr_t) = nullptr;
std::uintptr_t(__fastcall* g_gummiAlloc)(std::size_t) = nullptr;
std::uintptr_t(__fastcall* g_friendNew)(std::uintptr_t, const float*, const float*, std::int32_t) = nullptr;
float g_peerPose[kVectors * 3] = {};
float g_peerTeenyPose[kTeenies][kVectors * 3] = {};
std::uint8_t g_peerTeenyOut = 0;  // bit n: their Teeny Ship n was out in their last pose
bool g_peerPoseReady = false;
PFN_ObjectStep g_realObjectStep = nullptr;
PFN_MotionSet g_realMotionSet = nullptr;
PFN_ShotAim g_realShotAim = nullptr;
PFN_ShotAim g_realGunFire = nullptr;
PFN_HomingStep g_realHomingStep = nullptr;
PFN_HomingHit g_realHomingHit = nullptr;
PFN_ObjPlace g_objPlace = nullptr;
PFN_EnemyContact g_realEnemyContact = nullptr;
PFN_EnemyDown g_realEnemyDown = nullptr;
PFN_EnemyHit g_realEnemyHit = nullptr;
PFN_AddScore g_realAddScore = nullptr;
void(__fastcall* g_dropOrbs)(std::uintptr_t) = nullptr;
std::int32_t g_statOrbPoints = 0;
std::uint32_t* g_scriptRandom = nullptr;  // null unless this build's code names it
bool g_aimingAtOther = false;  // this enemy's step sees the other ship as ours
struct PendingKill {
    std::uint32_t id;
    std::int32_t enemyKind;
    float place[3];
    int frames;
    std::int32_t points;
    std::int32_t treasure;
};
PendingKill g_kills[kMaxKills] = {};
int g_killCount = 0;
std::int32_t g_scoreOut = 0;  // points of ours the other game hasn't heard about
int g_scoreFrames = 0;
PendingKill g_own[kMaxKills] = {};  // kills we just told the other game about, with the points each gave
int g_ownCount = 0;
int g_statEnemies = 0, g_statAimed = 0, g_statSent = 0, g_statDone = 0, g_statBoth = 0, g_statLost = 0, g_statFull = 0, g_statPeak = 0, g_statDiffer = 0, g_statHitsSent = 0, g_statHitsDone = 0, g_statHitsLost = 0, g_statHitsLate = 0, g_statFollowMotion = 0;
HitEntry g_hits[kMaxHits] = {};
int g_hitCount = 0, g_hitFrames = 0;
Phase g_mine = kOutside;
std::uint8_t g_peer = kOutside;  // the other game's Phase
bool g_tipsPressed = false;      // our player pressed at the tips window
std::uint32_t g_tipsGoAt = 0;    // our clock: not before this, the other game hears of our press then (TODO 1.503)
bool g_ready = false;            // our game is at the end of its count-in, behind the white light
std::uint32_t g_readyGoAt = 0;   // AvatarLinkNowMs: not before this, so that the other game has heard of us too
int g_readyFrames = 0;
int g_tipsFrames = 0;            // frames at the tips window while the other game was outside its flight
int g_pick = -1;                 // the Client: the Host's pick, kept until the list closes
bool g_restart = false;          // the other player's Retry from their pause, for when we're not in the pause
bool g_quit = false;             // our player quit through the pause: the ship goes down once the pause has closed
// TODO 5.2c (your picks 2026-12-16): our player's Continue or quit waits while the other player is still in their pause.
enum Held : std::uint8_t { kHeldNone, kHeldContinue, kHeldQuit };
Held g_held = kHeldNone;
bool g_peerSeenPaused = false;   // since our pause opened
int g_pauseFrames = 0;           // frames our pause has been open
bool g_testNoHold = false;       // KH2COOP_TEST_NO_FLIGHT_HOLD=1 (bench only): leaving never waits
bool g_clearSent = false, g_peerCleared = false;  // this flight's clear: ours told; theirs waiting for our end list
int g_frame = 0;
const char* g_note = nullptr;

void Note(const char* text) {
    if (text == g_note) return;
    g_note = text;
    Log("gummi flight: %s", text);
}

void Send(Kind kind, std::uint8_t arg) {
    Packet p {kMagic, AvatarLinkBuild(), kVersion, kind, arg};
    if (kind == kStatus) AvatarLinkSendRaw(&p, sizeof(p));
    else AvatarLinkSendReliable(&p, sizeof(p));
}

std::uintptr_t Ship() {
    std::uintptr_t ship = 0;
    return ReadAny(ExeBase() + kShip, &ship) ? ship : 0;
}

std::int32_t ShipState(std::uintptr_t ship) {
    std::int32_t state = 0;
    ReadAny(ship + kShipState, &state);
    return state;
}

Phase Mine() {
    const std::uintptr_t ship = Ship();
    if (!ship) return kOutside;
    const std::uint8_t menu = PauseSyncOpenMenu();
    if (menu == kMenuGameOver || menu == kMenuResults) return kAtList;
    if (menu == kMenuPause) return g_held ? kWaiting : kPaused;
    const std::int32_t state = ShipState(ship);
    if (state == kStarting) return g_ready ? kReady : g_tipsPressed ? kTipsPressed : kTips;
    if (state == kFlyingState) return kFlying;
    return state == kShotDown ? kDown : kBusy;
}

// The other player is still in their pause, or their pause is on its way: our leaving waits (TODO 5.2c). Out of it (they
// left, or can't pause: shot down, at the tips or a list, gone) or waiting too, it doesn't.
bool OtherStillPaused() {
    if (g_testNoHold || !GummiMenuLinked()) return false;
    if (g_peer == kPaused) return true;
    // Shown at the tips while we fly is their 'flying' still on its way: the two flights start together (answer 24).
    return ShipOut(g_peer) && !g_peerSeenPaused && g_pauseFrames < kFollowFrames;
}

// While our pick waits, the Continue row reads 'Waiting for the Client.' / '... Host.' (your pick 2026-12-16). The row is
// found again from the list on each call (only from PauseInput, so the list is the live one) and given back its label
// before the pause can close: no window is kept, and none of the pool's windows is left pointing at our text.
void WaitLine(std::uintptr_t list, bool on) {
    static std::uint8_t text[64];
    std::uintptr_t rows = 0, row = 0, now = 0;
    if (!ReadAny(list + kListRows, &rows) || !rows || !ReadAny(rows, &row) || !row || !ReadAny(row + kRowText, &now)) return;
    const auto ours = reinterpret_cast<std::uintptr_t>(text);
    if (on == (now == ours)) return;
    if (on) LinkMenuEncode(AvatarLinkIsHost() ? "Waiting for the Client." : "Waiting for the Host.", text, sizeof(text));
    const std::uintptr_t label = on ? ours : reinterpret_cast<std::uintptr_t>(
        reinterpret_cast<const std::uint8_t*(__fastcall*)(int)>(ExeBase() + game::kMessage)(kMsgContinue));
    if (!label) return;
    *reinterpret_cast<std::uintptr_t*>(row + kRowText) = label;
    Log("gummi flight: the Continue row %s", on ? "reads our waiting line" : "has its label back");
}

// Our held pick goes ahead: a quit counts as shot down (GUMMI_COOP answer 15); either closes the pause as Continue.
std::int32_t Release(std::uintptr_t list, const char* why) {
    WaitLine(list, false);
    Log("gummi flight: our %s goes ahead: %s", g_held == kHeldQuit ? "quit" : "Continue", why);
    if (g_held == kHeldQuit) g_quit = true;
    g_held = kHeldNone;
    return kCancel;
}

void OurRetry(std::uintptr_t list) {
    Note("our Retry from the pause: both restart");
    WaitLine(list, false);
    g_held = kHeldNone;
    PauseSyncRetryOnClose();
    if (GummiMenuLinked()) Send(kRestart, 0);
}

// Each player uses their own pause list (TODO 5.2c, your word 2026-12-14): the game stays paused until both have left it.
std::int32_t PauseInput(std::uintptr_t list) {
    const int close = PauseSyncTakeClose();
    if (close == 2) {
        WaitLine(list, false);
        g_held = kHeldNone;
        return kPauseRetry;  // their Retry restarts both (answer 14)
    }
    // Their close: they left while we waited, or our pause came after they had (a safety net: both run then).
    if (close) return g_held ? Release(list, "the other player left their pause") : kCancel;
    if (g_held) {
        if (!OtherStillPaused())
            return Release(list, g_peer == kWaiting ? "the other player left too" : "the other player is out of their pause");
        WaitLine(list, true);
        // Locked (your pick): the options and Retry still work, nothing else.
        const std::int32_t r = g_realListInput(list);
        if (r == kOptionStep1 || r == kOptionStep2) return r;
        if (r == kPauseRetry) {
            OurRetry(list);
            return r;
        }
        return kNoPress;
    }
    const std::int32_t r = g_realListInput(list);
    if (r >= 0) Log("gummi flight: our pause list: item %d", r);
    if (r == kPauseRetry) {
        OurRetry(list);
        return r;
    }
    const bool quit = r == kPauseGummiMenu || r == kPauseWorldMap;
    if (!(quit || r == kPauseContinue || r == kCancel || r == kStartClose) || !GummiMenuLinked() || g_peer == kOutside)
        return r;
    if (OtherStillPaused()) {
        g_held = quit ? kHeldQuit : kHeldContinue;
        Log("gummi flight: our %s waits: the other player is %s", quit ? "quit" : "Continue",
            g_peer == kPaused ? "still in their pause" : "about to pause");
        WaitLine(list, true);
        return kNoPress;
    }
    if (!quit) return r;
    Note("our quit from the pause counts as shot down");
    g_quit = true;
    return kCancel;  // closes the pause as Continue
}

// Never answers anything but -1 or a real item: the game indexes its table with whatever isn't -1.
std::int32_t EndListInput(std::uintptr_t list) {
    if (g_restart) return kEndRetry;
    if (!AvatarLinkIsHost() && g_pick >= 0) return g_pick;  // first: the Host may have left the list by now
    if (!GummiMenuLinked() || g_peer == kOutside) return g_realListInput(list);
    // Their flight is back at its tips: a Retry of theirs we were never told of (sent once; the link was gone for a while).
    if (AtStart(g_peer)) {
        Log("gummi flight: the other player's flight started over while we are at the end list: ours does too");
        return kEndRetry;
    }
    if (g_peer != kAtList) {
        Note("at the end list first: held until the other player is there too");
        return kNoPress;
    }
    if (!AvatarLinkIsHost()) {
        Note("at the end list, both there: waiting for the Host's pick");
        return kNoPress;
    }
    Note("at the end list, both there: the Host picks");
    const std::int32_t r = g_realListInput(list);
    if (r >= 0 && r <= kLastListItem) {
        Log("gummi flight: the Host's pick is item %d, sent", r);
        Send(kPick, static_cast<std::uint8_t>(r));
    }
    return r;
}

// The flight's enemies are freed (a Retry, or leaving it) before anything of ours steps again: nothing kept may point at them.
// The blueprints aren't filled again at a Retry (F1355), so this can't wait for HookFillBlueprints.
void ForgetFlight() {
    g_killCount = g_volleyCount = 0;
    std::memset(g_standLockon, 0, sizeof(g_standLockon));  // a sight in it holds its enemy; their lasers then fly straight
}

std::int32_t __fastcall HookListInput(std::uintptr_t list) {
    const std::uint8_t menu = PauseSyncOpenMenu();
    std::uintptr_t current = 0;
    if ((menu != kMenuPause && menu != kMenuGameOver && menu != kMenuResults) || !Ship() ||
        !ReadAny(ExeBase() + kList, &current) || current != list)
        return GearShareListInput(list, GameOverSyncListInput(list, g_realListInput(list)));  // not a flight's list: a Game
        // Over pick may wait; a member whose gear the other player changes steps back (gear_share.cpp)
    const std::int32_t r = menu == kMenuPause ? PauseInput(list) : EndListInput(list);
    // A pick that ends the flight (a Retry, ours or theirs, or leaving it): the game frees its orbs' pool and enemies, then steps
    // its objects once more. A kill of theirs that waited out the pause replayed there crashed, so did a sight's freed enemy (MODLOG 105).
    if (menu == kMenuPause ? r == kPauseRetry || r == kPauseGummiMenu || r == kPauseWorldMap : r >= 0) ForgetFlight();
    return r;
}

// The two games meet again behind the white light, the last moment before the flight moves: a Treasure List opened in the
// count-in, a save with no tips left or a slow load splits the two count-ins (TODO 5.64). At most kLoadGraceFrames.
void WhiteLight(std::uintptr_t event) {
    float at = 0;
    if (!ReadAny(event + kEventTimer, &at) || at <= kWhiteFrames) return;
    if (!g_ready) {
        g_ready = true;
        g_readyFrames = 0;
        g_readyGoAt = AvatarLinkNowMs() + (g_peer == kReady ? AvatarLinkTripMs() : 0);
    }
    if (g_peer == kFlying || (g_peer == kReady && static_cast<std::int32_t>(AvatarLinkNowMs() - g_readyGoAt) >= 0) ||
        ++g_readyFrames > kLoadGraceFrames) {
        Log("gummi flight: the flight starts after %d frames more at the white light (the other player: %s)", g_readyFrames, kPhaseName[g_peer]);
        return;
    }
    *reinterpret_cast<float*>(event + kEventTimer) = kWhiteFrames;
}

std::uintptr_t __fastcall HookStartEvent(std::uintptr_t event) {
    std::int32_t state = 0;
    std::uint64_t* const pressed = GummiMenuPressed();
    if (!pressed || !ReadAny(event + kEventState, &state)) return g_realStartEvent(event);
    if (state != kEventWhite) g_ready = false;
    if (state == 2 || state == 5) g_tipsPressed = true;  // also with no tips window: the other's press must not wait for one
    if ((state != 3 && state != 2 && state != 5 && state != kEventWhite) || !GummiMenuLinked() || (g_peer == kOutside && ++g_tipsFrames > kLoadGraceFrames))
        return g_realStartEvent(event);
    if (state == kEventWhite) {
        WhiteLight(event);
        return g_realStartEvent(event);
    }
    const std::uint64_t saved = *pressed;
    bool go = false;  // the count-in's presses (states 2 and 5) stay masked: a skip would split the two starts
    if (state == 3) {
        if ((saved & kConfirm) && !g_tipsPressed) {
            g_tipsPressed = true;
            g_tipsGoAt = AvatarLinkNowMs() + (g_peer == kTipsPressed ? AvatarLinkTripMs() : 0);
        }
        go = g_tipsPressed && (g_peer == kFlying || g_peer == kReady || (g_peer == kTipsPressed &&
                                                     static_cast<std::int32_t>(AvatarLinkNowMs() - g_tipsGoAt) >= 0));
        if (go) Note("both pressed at the tips: the flight starts");
        else if (g_tipsPressed) Note("our press at the tips is held for the other player");
    }
    *pressed = go ? saved | kConfirm : saved & ~kConfirm;
    const std::uintptr_t result = g_realStartEvent(event);
    *pressed = saved;
    return result;
}

std::uint32_t ShipSum(const std::uint8_t* data, std::size_t bytes) {
    std::uint32_t h = 2166136261u;
    for (std::size_t i = 0; i < bytes; ++i) h = (h ^ data[i]) * 16777619u;
    return h;
}

std::uint16_t PartCount(const std::uint8_t* data) {
    std::uint16_t parts = 0;
    std::memcpy(&parts, data + kShipParts, sizeof(parts));
    return parts;
}

// Our ship and the Teeny Ships we bring, sent again whenever any of them changes (the Teeny Ships are picked after the ship).
void ShipFrame() {
    std::uint8_t chosen = 0;
    if (!ReadAny(ExeBase() + kShipChosen, &chosen) || !chosen || !GummiMenuLinked()) return;
    const auto* const ship = reinterpret_cast<const std::uint8_t*>(ExeBase() + kShipData);
    const auto* const teeny = reinterpret_cast<const std::uint8_t*>(ExeBase() + kTeenyData);
    std::uint8_t brings = 0;
    for (int n = 0; n < kTeenies; ++n) {
        std::uint8_t on = 0;
        if (ReadAny(ExeBase() + kTeenyChosen + n, &on) && on) brings |= 1 << n;
    }
    bool same = g_shipSentValid && brings == g_bringsSent && std::memcmp(ship, g_shipSent, kShipBytes) == 0;
    for (int n = 0; same && n < kTeenies; ++n) same = !(brings >> n & 1) || std::memcmp(teeny + n * kTeenyBytes, g_teenySent[n], kTeenyBytes) == 0;
    if (same) return;
    std::memcpy(g_shipSent, ship, kShipBytes);
    for (int n = 0; n < kTeenies; ++n)
        if (brings >> n & 1) std::memcpy(g_teenySent[n], teeny + n * kTeenyBytes, kTeenyBytes);
    g_bringsSent = brings;
    g_shipSentValid = true;
    ShipPacket p {kMagic, AvatarLinkBuild(), kVersion, kShipChunk, 0, brings, ShipSum(ship, kShipBytes), {}};
    for (int i = 0; i < kShipChunks; ++i) {
        p.index = static_cast<std::uint8_t>(i);
        std::memcpy(p.data, ship + i * kChunkBytes, kChunkBytes);
        AvatarLinkSendReliable(&p, sizeof(p));
    }
    for (int n = 0; n < kTeenies; ++n) {
        if (!(brings >> n & 1)) continue;
        p.index = static_cast<std::uint8_t>(kShipChunks + n);
        p.sum = ShipSum(teeny + n * kTeenyBytes, kTeenyBytes);
        std::memcpy(p.data, teeny + n * kTeenyBytes, kTeenyBytes);
        AvatarLinkSendReliable(&p, sizeof(p));
    }
    Log("gummi flight: our ships sent to the other game (sum %08X, %u parts; Teeny Ship 0: %u parts, 1: %u parts, 0 = not brought)", ShipSum(ship, kShipBytes),
        PartCount(ship), brings & 1 ? PartCount(teeny) : 0, brings & 2 ? PartCount(teeny + kTeenyBytes) : 0);
}

void OnShipPacket(const char* buf) {
    ShipPacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.magic != kMagic || p.version != kVersion || p.build != AvatarLinkBuild() || p.kind != kShipChunk || p.index >= kShipChunks + kTeenies)
        return;
    g_peerBrings = p.brings & ((1 << kTeenies) - 1);
    if (p.index >= kShipChunks) {  // a Teeny Ship, whole
        const int n = p.index - kShipChunks;
        const std::uint16_t parts = PartCount(p.data);
        if (ShipSum(p.data, kTeenyBytes) != p.sum || parts == 0 || parts >= kTeenyBytes) {  // the game walks these parts: only a whole ship
            Log("gummi flight: the other player's Teeny Ship %d refused (sum %08X, %u parts)", n, p.sum, parts);
            return;
        }
        std::memcpy(g_peerTeenyNext[n], p.data, kTeenyBytes);
        g_peerTeenyNextReady[n] = true;
        Log("gummi flight: the other player's Teeny Ship %d arrived (sum %08X, %u parts)", n, p.sum, parts);
        return;
    }
    if (p.sum != g_peerShipInSum) {
        g_peerShipInSum = p.sum;
        g_peerShipInHave = 0;
    }
    std::memcpy(g_peerShipIn + p.index * kChunkBytes, p.data, kChunkBytes);
    g_peerShipInHave |= 1 << p.index;
    if (g_peerShipInHave != (1 << kShipChunks) - 1) return;
    const std::uint16_t parts = PartCount(g_peerShipIn);
    if (ShipSum(g_peerShipIn, kShipBytes) != p.sum || parts == 0 || parts >= kShipBytes) {  // the game walks these parts: only a whole ship
        Log("gummi flight: the other player's ship refused (sum %08X, %u parts)", p.sum, parts);
        return;
    }
    std::memcpy(g_peerShipNext, g_peerShipIn, kShipBytes);
    g_peerShipNextReady = true;
    Log("gummi flight: the other player's ship arrived (sum %08X, %u parts; Teeny Ships brought %X)", p.sum, parts, g_peerBrings);
}

bool ShipTest() {
    static const bool test = EnvInt("KH2COOP_GUMMI_SHIP_TEST", 0) == 1;
    return test;
}

void __fastcall HookFillBlueprints(std::uintptr_t heap) {
    g_realFillBlueprints(heap);
    for (int k = 0; k < kExtras; ++k) {
        if (g_extra[k]) Log("gummi flight: the last flight's extra ship %d (%p) was never freed; dropped", k, reinterpret_cast<void*>(g_extra[k]));
        g_extra[k] = 0;
        g_extraBlueprintReady[k] = false;
    }
    g_peerPoseReady = g_peerGaugeReady = false;
    g_peerTeenyOut = 0;
    g_volleyCount = g_volleyFrames = 0;
    g_showOtherHit = false;
    g_peerFiring = g_peerViewReady = false;
    std::memset(g_standLockon, 0, sizeof(g_standLockon));
    if (!ShipTest() || !GummiMenuLinked()) return;
    // The ships that have arrived by now are this flight's: the game reads them until it ends.
    if (g_peerShipNextReady) {
        std::memcpy(g_peerShip, g_peerShipNext, kShipBytes);
        g_peerShipReady = true;
    }
    if (!g_peerShipReady) return;
    const bool forced = ExtraFail() == 2;
    for (int k = 0; k < kExtras; ++k) {
        const std::uint8_t* data = g_peerShip;
        if (k) {
            const int n = k - 1;
            if (!(g_peerBrings >> n & 1)) continue;
            if (!g_peerTeenyNextReady[n] || forced) {
                Log("gummi flight: %sthe other player's Teeny Ship %d hasn't arrived; this flight doesn't show it", forced ? "[FORCED] " : "", n);
                continue;
            }
            std::memcpy(g_peerTeeny[n], g_peerTeenyNext[n], kTeenyBytes);
            data = g_peerTeeny[n];
        }
        std::memset(g_extraBlueprint[k], 0, kBlueprintBytes);
        g_loadBlueprint(reinterpret_cast<std::uintptr_t>(g_extraBlueprint[k]), data, heap);
        g_extraBlueprintReady[k] = true;
    }
    Log("gummi flight: the other player's ships loaded for this flight (their ship sum %08X, Teeny Ships %d %d)", ShipSum(g_peerShip, kShipBytes),
        g_extraBlueprintReady[1], g_extraBlueprintReady[2]);
}

void __fastcall HookShipStats(std::uintptr_t gumiship, std::uintptr_t state) {
    if (g_makingExtra >= 0) {  // a friend's constructor hands it the player's state, and a friend's stats add to it: an extra gets its own
        g_newPlayerState(g_extraState[g_makingExtra]);
        state = reinterpret_cast<std::uintptr_t>(g_extraState[g_makingExtra]);
    }
    g_realShipStats(gumiship, state);
}

std::uintptr_t StandSight(int i) { return reinterpret_cast<std::uintptr_t>(g_standLockon) + (kSights - kLockon) + i * kSightBytes; }
std::int32_t& SightState(std::uintptr_t sight) { return *reinterpret_cast<std::int32_t*>(sight + kSightState); }

bool GroupLocked(std::int32_t group) {
    for (int i = 0; i < kMaxPips; ++i)
        if (SightState(StandSight(i)) == kSightLocked && *reinterpret_cast<std::int32_t*>(StandSight(i) + kSightGroup) == group) return true;
    return false;
}

// Their volley, from their ship's own guns: the same calls the game makes on the player's release, at our stand-in lock-on.
// For show (TODO 5.2e): a gun of the other player's ships takes no HP off our enemies (a hit that did would reach their game
// too, through HookEnemyHit), and its shot is turned by the rail's view like their own guns' (L2358); HookShotAim then turns it
// into their view. The parts and guns are walked through the game's handles from a ship the caller just checked.
// Their Teeny Ships shown here: extras 1 and 2, while their game lists them.
std::uintptr_t ShownTeeny(int k) { return g_peerTeenyOut >> (k - 1) & 1 ? LiveExtra(k) : 0; }

void FireVolley(std::uintptr_t other) {
    const auto lockon = reinterpret_cast<std::uintptr_t>(g_standLockon);
    *reinterpret_cast<std::int32_t*>(lockon + (kPips - kLockon)) = kMaxPips;
    int free = 0, onEnemy = 0;
    for (int v = 0; v < g_volleyCount; ++v) {
        while (free < kMaxPips && SightState(StandSight(free)) != kSightFree) ++free;  // earlier sights stay until their lasers are done
        if (free == kMaxPips) break;
        const std::uintptr_t sight = StandSight(free);
        const VolleyAim& aim = g_volley[v];
        std::uint8_t gone = 1;
        const bool alive = aim.enemy && ReadAny(aim.enemy + kObjDead, &gone) && !(gone & 1);
        std::memcpy(reinterpret_cast<void*>(sight + kSightPlace), aim.place, sizeof(aim.place));
        *reinterpret_cast<std::uintptr_t*>(sight + kSightTarget) = alive ? aim.enemy : 0;  // none: the laser flies straight
        *reinterpret_cast<std::int32_t*>(sight + kSightPart) = aim.part;
        *reinterpret_cast<std::int32_t*>(sight + kSightGroup) = aim.group;
        SightState(sight) = kSightLocked;
        onEnemy += alive;
    }
    // As their game does (kPlayerFire): their ship's guns first, then each Teeny Ship's take the sights left.
    for (int k = 0; k < kExtras; ++k) {
        const std::uintptr_t ship = k ? ShownTeeny(k) : other;
        if (!ship) continue;
        g_friendFire(ship, lockon);
        for (int i = 0; i < kMaxPips && GroupLocked(kGroupMore); ++i) g_friendFireMore(ship, lockon);
    }
    int fired = 0;
    for (int i = 0; i < kMaxPips; ++i) {
        const std::uintptr_t sight = StandSight(i);
        if (SightState(sight) == kSightFiring) {
            SightState(sight) = kSightFlying;  // the game's step at 4 animates the sight's reticle, and these have none
            ++fired;
        } else if (SightState(sight) == kSightLocked) {  // no gun of theirs took it
            *reinterpret_cast<std::uintptr_t*>(sight + kSightTarget) = 0;
            SightState(sight) = kSightFree;
        }
    }
    Log("gummi flight: the other player's ship fired %d lasers (of %d sights, %d on an enemy here)", fired, g_volleyCount, onEnemy);
    g_volleyCount = 0;
}

bool ReadPlace(std::uintptr_t obj, float* out);

// shortcut: uses the newest pose with no smoothing; add it if the ships look jittery.
void __fastcall HookFriendMatrix(std::uintptr_t table, std::uintptr_t ship) {
    const int k = ExtraOf(ship);
    if (k < 0) return g_realFriendMatrix(table, ship);
    // The other player's ships fly where theirs fly. While their game is paused or at the goal they stay where they were;
    // otherwise one with no place from it (their game outside a flight or shot down, or that Teeny Ship gone) is hidden.
    const bool flying = g_peerPoseReady && ShipOut(g_peer);
    const float* const pose = k == 0 ? g_peerPose : (g_peerTeenyOut >> (k - 1) & 1 ? g_peerTeenyPose[k - 1] : nullptr);
    if (pose && flying) {
        for (int i = 0; i < kVectors; ++i) std::memcpy(reinterpret_cast<void*>(ship + kObjVectors[i]), pose + i * 3, 3 * sizeof(float));
        g_extraSeen[k] = true;
    } else if (flying || !g_extraSeen[k] || (!InPause(g_peer) && g_peer != kBusy)) {
        *reinterpret_cast<float*>(ship + kObjVectors[0] + sizeof(float)) = kHiddenY;
    }
    g_realFriendMatrix(table, ship);
    // Their fire held: this ship's guns fire as theirs do (each gun's own cooldown sets the rate); HookShotAim makes each shot harmless.
    if (pose && flying && g_peerFiring && g_frame - g_peerPoseFrame <= kFireFresh && g_realShipGuns && g_realShotAim && Sharing())
        g_realShipGuns(ship + kFriendGumi);
    if (k == 0 && g_volleyCount && g_volleyFrames <= 0) FireVolley(ship);
    if (k == 0 && g_showOtherHit && g_playEffect) {
        g_showOtherHit = false;
        alignas(16) const EffectDescription hit {{0, 0, 0, 1}, {0, 0, 0, 0}, {1, 1, 1, 0}, ship + kObjMatrix, 0, 1};
        const std::uintptr_t effect = g_playEffect(ExeBase() + kEffects, kEffectHit, &hit, 1, 0, 0);
        Log("gummi flight: the other player's ship took a hit (effect %s)", effect ? "played" : "refused");
    }
    if (k == 0 && g_extraFrames++ % 300 == 0)
        for (int e = 0; e < kExtras; ++e) {
            if (!g_extra[e]) continue;
            float at[3] = {}, drawn[3] = {};
            std::uint8_t dead = 0;
            ReadPlace(g_extra[e], at);
            for (int i = 0; i < 3; ++i) ReadAny(g_extra[e] + kFriendDrawn + i * sizeof(float), &drawn[i]);
            ReadAny(g_extra[e] + kObjDead, &dead);
            Log("gummi flight: extra ship %d at %.0f %.0f %.0f, drawn at %.0f %.0f %.0f, dead %u, parts placed %d", e, at[0], at[1], at[2], drawn[0], drawn[1], drawn[2], dead & 1,
                g_extraPlaced[e]);
        }
}

// The player's blueprint object holds an extra ship's while the game reads it for that ship (its index 3 or more reads the
// player's, L2366); put back at once. The game's reads all run on its frame thread (checked once in HookPartPlace's log).
struct ExtraBlueprintIn {
    std::uint8_t saved[kBlueprintBytes];
    explicit ExtraBlueprintIn(int k) {
        std::memcpy(saved, Player(), sizeof(saved));
        std::memcpy(Player(), g_extraBlueprint[k], sizeof(saved));
    }
    ~ExtraBlueprintIn() { std::memcpy(Player(), saved, sizeof(saved)); }
    static void* Player() { return reinterpret_cast<void*>(ExeBase() + kPlayerBlueprint); }
};

void __fastcall HookPartPlace(std::uintptr_t gumiship, std::uintptr_t matrix) {
    const int k = ExtraOf(gumiship - kFriendGumi);
    if (k < 0) return g_realPartPlace(gumiship, matrix);
    static bool told = false;
    if (!told && (told = true)) Log("gummi flight: extra ships' parts placed on thread %lu", GetCurrentThreadId());
    ExtraBlueprintIn in(k);
    ++g_extraPlaced[k];
    g_realPartPlace(gumiship, matrix);
}

void __fastcall HookFriendFree(std::uintptr_t table, std::uintptr_t ship) {
    if (const int k = ExtraOf(ship); k >= 0) {
        Log("gummi flight: the game frees the extra ship %d (%p; parts placed %d)", k, reinterpret_cast<void*>(ship), g_extraPlaced[k]);
        g_extra[k] = 0;
    }
    g_realFriendFree(table, ship);
}

// One gb::FRIEND per ship of theirs once the game has made its own, the way it makes its own (exe+0x1FCF00), with no slot of the
// player's: its parts from its blueprint, its stats into a state of its own, the player's lock-on counts kept.
void __fastcall HookShipsMade() {
    g_realShipsMade();
    const std::uintptr_t ship = Ship();
    if (!ship) return;
    const auto decode = reinterpret_cast<std::uintptr_t(__fastcall*)(std::uint32_t)>(ExeBase() + game::kDecodeHandle);
    std::uint16_t playerParts = 0;
    std::uintptr_t playerData = 0;
    if (ReadAny(ExeBase() + kPlayerBlueprint + kBlueprintData, &playerData) && playerData) ReadAny(playerData + kShipParts, &playerParts);
    g_extraFrames = 0;
    for (int k = 0; k < kExtras; ++k) {
        if (!g_extraBlueprintReady[k]) continue;
        const bool forced = k == 0 && ExtraFail() == 1;
        const std::uintptr_t mem = forced ? 0 : g_gummiAlloc(kFriendBytes);
        if (!mem) {
            Log("gummi flight: %sno memory for extra ship %d; the flight goes on without it", forced ? "[FORCED] " : "", k);
            continue;
        }
        std::int32_t counts[kPipCountFields] = {};
        for (int i = 0; i < kPipCountFields; ++i) ReadAny(ship + kPipCounts + i * sizeof(std::int32_t), &counts[i]);
        alignas(16) const float place[4] = {0, 0, 0, 1}, angles[4] = {};
        g_makingExtra = k;
        g_friendNew(mem, place, angles, kExtraSlot + k);
        g_makingExtra = -1;
        {
            ExtraBlueprintIn in(k);
            g_buildParts(mem + kFriendGumi, kExtraIndex + k);
            g_newPlayerState(g_extraState[k]);
            g_realShipStats(mem + kFriendGumi, reinterpret_cast<std::uintptr_t>(g_extraState[k]));
        }
        std::memcpy(reinterpret_cast<void*>(ship + kPipCounts), counts, sizeof(counts));  // the game adds every friend's lasers to the player's lock-on
        g_extra[k] = mem;
        g_extraPlaced[k] = 0;
        g_extraSeen[k] = false;
        int parts = 0;
        std::uint32_t next = 0;
        std::uintptr_t part = 0, data = 0;
        if (ReadAny(mem + kFriendGumi + kGumishipParts, &part))
            while (part && parts < 200 && ++parts && ReadAny(part + kPartNext, &next)) part = decode(next);
        std::uint16_t dataParts = 0;
        if (ReadAny(reinterpret_cast<std::uintptr_t>(g_extraBlueprint[k]) + kBlueprintData, &data) && data) ReadAny(data + kShipParts, &dataParts);
        std::int32_t index = -1;
        ReadAny(mem + kFriendGumi + kGumishipBlueprint, &index);
        Log("gummi flight: extra ship %d %p made: slot %d, blueprint index %d, %d parts (its ship data %u, the player's %u)", k, reinterpret_cast<void*>(mem),
            kExtraSlot + k, index, parts, dataParts, playerParts);
    }
}

bool ReadVectors(std::uintptr_t obj, float* out) {
    for (int i = 0; i < kVectors * 3; ++i)
        if (!ReadAny(obj + kObjVectors[i / 3] + (i % 3) * sizeof(float), &out[i])) return false;
    return true;
}

void SendPose(std::uintptr_t ship) {
    PosePacket p {kMagic, AvatarLinkBuild(), kVersion, kShipPose, {}, 0, {}, 0, {}};
    if (!ReadVectors(ship, p.pose)) return;
    if (!ReadView(p.view)) p.view[0][0] = NAN;  // their game then keeps its own view for our shots
    p.firing = g_frame - g_fireFrame <= 1;
    for (int i = 0; i < kTeenies; ++i) {  // our Teeny Ships, as the game lists them this frame
        std::uintptr_t teeny = 0;
        std::int32_t slot = -1;
        std::uint8_t dead = 1;
        if (ReadAny(ship + kTeenyShips + i * sizeof(std::uintptr_t), &teeny) && teeny && ReadAny(teeny + kFriendSlot, &slot) && slot >= 0 && slot < kTeenies &&
            ReadAny(teeny + kObjDead, &dead) && !(dead & 1) && ReadVectors(teeny, p.teeny[slot]))
            p.teenyOut |= 1 << slot;
    }
    AvatarLinkSendRaw(&p, sizeof(p));
}

bool PoseOk(const float* pose) {
    for (int i = 0; i < kVectors * 3; ++i)
        if (!std::isfinite(pose[i]) || std::fabs(pose[i]) > kPoseLimit) return false;  // the game draws from these
    return true;
}

void OnPosePacket(const char* buf) {
    PosePacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.magic != kMagic || p.version != kVersion || p.build != AvatarLinkBuild() || p.kind != kShipPose || !PoseOk(p.pose)) return;
    std::memcpy(g_peerPose, p.pose, sizeof(g_peerPose));
    g_peerViewReady = true;  // a turn: each row of length 1 (AimLikeTheirs undoes ours with its rows)
    for (int r = 0; r < 3; ++r) {
        const float len = p.view[r][0] * p.view[r][0] + p.view[r][1] * p.view[r][1] + p.view[r][2] * p.view[r][2];
        g_peerViewReady &= std::isfinite(len) && std::fabs(len - 1.0f) < kTurnSlack;
    }
    if (g_peerViewReady) std::memcpy(g_peerView, p.view, sizeof(g_peerView));
    g_peerFiring = p.firing != 0;
    g_peerPoseFrame = g_frame;
    g_peerTeenyOut = 0;
    for (int n = 0; n < kTeenies; ++n)
        if (p.teenyOut >> n & 1 && PoseOk(p.teeny[n])) {
            std::memcpy(g_peerTeenyPose[n], p.teeny[n], sizeof(g_peerTeenyPose[n]));
            g_peerTeenyOut |= 1 << n;
        }
    g_peerPoseReady = true;
}

bool Sharing() { return ShipTest() && GummiMenuLinked() && OtherShip() && g_peerPoseReady && ShipOut(g_peer); }

// A bit per pip that's locked on an enemy.
std::uint32_t LitSights(std::uintptr_t ship) {
    std::int32_t pips = 0, sight = 0;
    std::uint32_t lit = 0;
    if (!ReadAny(ship + kPips, &pips)) return 0;
    for (int i = 0; i < pips && i < kMaxPips; ++i)
        if (ReadAny(ship + kSights + i * kSightBytes + kSightState, &sight) && sight == kSightLocked) lit |= 1u << i;
    return lit;
}

void SendGauge(std::uintptr_t ship) {
    GaugePacket p {kMagic, AvatarLinkBuild(), kVersion, kShipGauge, 0.0f, 0, 0, 0, 0};
    std::int32_t state = 0, pips = 0, maxHp = 0;
    float hp = 0.0f;
    if (!ReadAny(ship + kShipHp, &hp) || !ReadAny(ship + kShipMaxHp, &maxHp) || !ReadAny(ship + kLockonState, &state) ||
        !ReadAny(ship + kPips, &pips) || pips < 0 || pips > kMaxPips)
        return;
    p.hp = hp;
    p.maxHp = maxHp;
    p.lockonState = static_cast<std::uint8_t>(state);
    p.pips = static_cast<std::uint8_t>(pips);
    p.lit = LitSights(ship);
    std::uint32_t flags = 0;
    if (ReadAny(ship + kShipFlags, &flags) && (flags & kShipHitFrame)) ++g_hitsOut;
    p.hits = g_hitsOut;
    AvatarLinkSendRaw(&p, sizeof(p));
}

void OnGaugePacket(const char* buf) {
    GaugePacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.magic != kMagic || p.version != kVersion || p.build != AvatarLinkBuild() || p.kind != kShipGauge) return;
    if (!std::isfinite(p.hp) || p.hp < 0.0f || p.maxHp <= 0 || p.maxHp > kMaxShipHp || p.pips > kMaxPips) return;  // the game draws from these
    if (g_peerGaugeReady && p.hits != g_peerGauge.hits) g_showOtherHit = true;
    g_peerGauge = p;
    g_peerGaugeReady = true;
}

// Our gauge's sprites, once it has been built: smaller, and to the left of the game's.
void PlaceOtherGauge(std::uintptr_t gauge) {
    const auto scale = [](std::uintptr_t sprite) {
        *reinterpret_cast<std::uint32_t*>(sprite + kSpriteSeqFlags) |= kSeqScaled;
        auto* const s = reinterpret_cast<float*>(sprite + kSpriteScale);
        s[0] = kOtherGaugeScale;
        s[1] = s[2] = 1.0f;
    };
    const auto at = [gauge](std::uintptr_t offset) { return *reinterpret_cast<std::uintptr_t*>(gauge + offset); };
    const auto x = [](std::uintptr_t sprite) -> std::int32_t& { return *reinterpret_cast<std::int32_t*>(sprite + kSpriteX); };
    const auto y = [](std::uintptr_t sprite) -> std::int32_t& { return *reinterpret_cast<std::int32_t*>(sprite + kSpriteY); };
    const auto moved = [&](std::uintptr_t sprite) { x(sprite) += kOtherGaugeDx; y(sprite) += kOtherGaugeDy; };
    for (const std::uintptr_t o : kGaugeOnceSprites)
        if (const std::uintptr_t s = at(o)) { x(s) = kGaugeBaseX + kOtherGaugeDx; y(s) = kOtherGaugeDy; scale(s); }
    for (const std::uintptr_t o : kGaugeFrameSprites)
        if (const std::uintptr_t s = at(o)) { moved(s); scale(s); }
    for (const std::uintptr_t o : kGaugeOtherSprites)
        if (const std::uintptr_t s = at(o)) scale(s);
    for (int i = 0; i < kMaxPips; ++i)
        if (const std::uintptr_t s = at(kGaugePips + i * sizeof(std::uintptr_t))) { moved(s); scale(s); }
    for (const std::uintptr_t o : kGaugeMasks) {
        *reinterpret_cast<std::int32_t*>(gauge + o + kMaskX) += kOtherGaugeDx;
        *reinterpret_cast<std::int32_t*>(gauge + o + kMaskY) += kOtherGaugeDy;
        *reinterpret_cast<std::int32_t*>(gauge + o + kMaskRadius) = static_cast<std::int32_t>(kMaskRadiusFull * kOtherGaugeScale);
    }
}

void StepOtherGauge() {
    const auto gauge = reinterpret_cast<std::uintptr_t>(g_otherGauge);
    const auto stand = reinterpret_cast<std::uintptr_t>(g_standShip);
    auto& state = *reinterpret_cast<std::int32_t*>(gauge + kGaugeState);
    auto* const shipGlobal = reinterpret_cast<std::uintptr_t*>(ExeBase() + kShip);
    const std::uintptr_t ship = *shipGlobal;
    std::int32_t real = kGaugeNone;
    if (!ship || !ReadAny(ExeBase() + kGauge + kGaugeState, &real)) return;
    if (state == kGaugeNone) {
        if (real != kGaugeRunning || !g_peerGaugeReady || !Sharing()) return;
        // Once: the game makes one sprite per pip here and then walks that many, so the count can't change after this.
        *reinterpret_cast<std::int32_t*>(stand + kPips) = g_peerGauge.pips;
        *reinterpret_cast<std::uint8_t*>(gauge + kGaugeFadeDone) = 0;
        state = kGaugeBuild;
        Log("gummi flight: the other player's gauge built (max HP %d, %u pips)", g_peerGauge.maxHp, g_peerGauge.pips);
    } else if (state == kGaugeRunning && real == kGaugeFading) {
        state = kGaugeFading;
    }
    *reinterpret_cast<float*>(stand + kShipHp) = g_peerGauge.hp;
    *reinterpret_cast<std::int32_t*>(stand + kShipMaxHp) = g_peerGauge.maxHp;
    *reinterpret_cast<std::int32_t*>(stand + kLockonState) = g_peerGauge.lockonState;
    for (int i = 0; i < kMaxPips; ++i)
        *reinterpret_cast<std::int32_t*>(stand + kSights + i * kSightBytes + kSightState) = (g_peerGauge.lit >> i & 1) ? kSightLocked : 0;
    *shipGlobal = stand;
    g_realGaugeStep(gauge);
    *shipGlobal = ship;
    if (state == kGaugeRunning) PlaceOtherGauge(gauge);
}

void __fastcall HookGaugeStep(std::uintptr_t gauge) {
    g_realGaugeStep(gauge);
    if (gauge != ExeBase() + kGauge) return;
    StepOtherGauge();
    // The game's own sight step, as for its own lock-on: it drops a sight's enemy the frame the game marks that enemy gone.
    if (g_lockonStep) g_lockonStep(reinterpret_cast<std::uintptr_t>(g_standLockon));
}

void __fastcall HookGaugeDelete(std::uintptr_t gauge) {
    g_realGaugeDelete(gauge);
    if (gauge != ExeBase() + kGauge) return;
    const auto other = reinterpret_cast<std::uintptr_t>(g_otherGauge);
    g_realGaugeDelete(other);
    g_gaugeClear(other);
}

bool ReadPlace(std::uintptr_t obj, float* out) {
    for (int i = 0; i < 3; ++i)
        if (!ReadAny(obj + kObjVectors[0] + i * sizeof(float), &out[i])) return false;
    return true;
}

float Dist2(const float* a, const float* b) {
    return (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]);
}

// True when the other ship is nearer: the ship's place is then theirs and `mine` holds ours, to put back after the step.
bool OtherNearer(std::uintptr_t enemy, std::uintptr_t ship, float* mine) {
    alignas(16) float at[4] = {0, 0, 0, 1}, us[4] = {0, 0, 0, 1}, them[4] = {0, 0, 0, 1};
    if (!ReadPlace(ship, mine)) return false;
    void* const place = reinterpret_cast<void*>(ship + kObjVectors[0]);
    g_objPlace(enemy, at);
    g_objPlace(ship, us);
    std::memcpy(place, g_peerPose, 3 * sizeof(float));
    g_objPlace(ship, them);
    if (Dist2(at, them) < Dist2(at, us)) return true;
    std::memcpy(place, mine, 3 * sizeof(float));
    return false;
}

bool Near(const float* a, const float* b) {
    return std::fabs(a[0] - b[0]) <= kKillRange && std::fabs(a[1] - b[1]) <= kKillRange && std::fabs(a[2] - b[2]) <= kKillRange;
}

bool EnemyKind(std::uintptr_t obj, std::int32_t* kind) {
    std::uintptr_t row = 0;
    return ReadAny(obj + kObjRow, &row) && row && ReadAny(row, kind);
}

// ---- one enemy, the same in both games ----

// Each game makes a mission's enemies in the same order, so its kind and its place in that kind's order name the same enemy in both.
// Kept across frames: an entry's object is read or written only while it ran in the game's last step (LiveEnemy) and isn't going
// down; the object's own age going backwards, or another kind at that address, means a new enemy took the address over.
struct Tracked {
    std::uintptr_t obj;
    std::uint32_t id;  // kind << 16 | place in that kind's order
    int frame;         // g_frame of its last step
    float age;
    bool strong;       // from its HP when first seen
    bool aimedAtOther; // in its last step
    float blend;       // Host: how its last motion was blended in
    std::uint32_t scriptDice;  // its script's number between its steps (0: not started): by roll order, so frame pacing can't part the games
    std::uint8_t flashes, touches;  // a strong one's steps that had each mark: the Client's follow the Host's (FollowMarks)
    bool theirTouch;                // Host: it touched the Client's ship; its next step has the mark
    std::uint8_t theirFlashes;      // Host: steps the Client's shots marked, to come, one a step
    bool ourShot;                   // Client: a shot of ours marked it since its last step
};
Tracked g_tracked[kMaxTracked] = {};
int g_trackedCount = 0;
std::uint16_t g_kindCount[kMaxKindIds] = {};

Tracked* Track(std::uintptr_t obj, std::int32_t kind) {
    float age = 0;
    if (kind < 0 || kind >= kMaxKindIds || !ReadAny(obj + kObjAge, &age)) return nullptr;
    const std::uint32_t top = static_cast<std::uint32_t>(kind) << 16;
    Tracked* slot = nullptr;
    for (int i = 0; i < g_trackedCount; ++i) {
        Tracked& t = g_tracked[i];
        if (t.obj == obj) {
            if (age >= t.age && (t.id & 0xFFFF0000u) == top) {
                t.age = age;
                t.frame = g_frame;
                return &t;
            }
            slot = &t;
            break;
        }
        // Only with the list full: after a stall of the link (g_frame runs on, nothing is tracked) every enemy alive looks stale.
        if (!slot && g_trackedCount == kMaxTracked && g_frame - t.frame > kTrackStaleFrames) slot = &t;
    }
    if (!slot) {
        if (g_trackedCount == kMaxTracked) return nullptr;
        slot = &g_tracked[g_trackedCount++];
    }
    std::int32_t hp = 0;
    ReadAny(obj + kEnemyHp, &hp);
    *slot = {obj, top | g_kindCount[kind]++, g_frame, age, hp >= kStrongHp, false, 0.0f};
    return slot;
}

std::uint32_t IdOf(std::uintptr_t obj) {
    for (int i = 0; i < g_trackedCount; ++i)
        if (g_tracked[i].obj == obj) return g_tracked[i].id;
    return 0;
}

// The enemy that id names here, if the game's last step still ran it. One step later its memory can be another's already: a hit
// written there one or two frames late broke a new model's draw list (the likely crash of TODO 5.53).
std::uintptr_t LiveEnemy(std::uint32_t id) {
    static const int late = EnvInt("KH2COOP_TEST_GUMMI_LATE_HIT", 0) == 2 ? kLiveFrames : 0;  // bench only: 2 = the old rule
    for (int i = 0; i < g_trackedCount; ++i) {
        const Tracked& t = g_tracked[i];
        std::uint32_t flags = kEnemyGoingDown;
        if (t.id == id && g_frame - t.frame <= late && ReadAny(t.obj + kEnemyFlags, &flags) && !(flags & kEnemyGoingDown)) return t.obj;
    }
    return 0;
}

// The same enemy at the same age rolls the same numbers in both games, even when one game is a few frames behind (exe+0x783CA0 only multiplies: it must stay odd).
std::uint32_t Dice(std::uint32_t id, float age) {
    return ((id * 0x9E3779B1u) ^ (static_cast<std::uint32_t>(age) * 0x85EBCA6Bu)) | 1u;
}

// TEMP attack diag: new objects by class
struct NewObj { std::uintptr_t vtable; std::int32_t type; int count; };
NewObj g_newObjs[48] = {};
int g_newObjCount = 0;
void CountNew(std::uintptr_t obj, std::int32_t type) {
    float age = 1.0f;
    std::uint32_t handle = 0;
    std::uintptr_t vt = 0;
    if (!GummiMenuLinked() || !ReadAny(obj + kObjAge, &age) || age != 0.0f || !ReadAny(obj, &handle)) return;
    const std::uintptr_t cls = reinterpret_cast<std::uintptr_t(__fastcall*)(std::uint32_t)>(ExeBase() + game::kDecodeHandle)(handle);
    if (!cls || !ReadAny(cls, &vt)) return;
    for (int i = 0; i < g_newObjCount; ++i)
        if (g_newObjs[i].vtable == vt && g_newObjs[i].type == type) {
            ++g_newObjs[i].count;
            return;
        }
    if (g_newObjCount < 48) g_newObjs[g_newObjCount++] = {vt, type, 1};
}

// What the Host last said about a strong enemy, by Tracked::id: no pointer into the game is kept here.
struct Follow {
    std::uint32_t id;
    std::int32_t motion, hp;
    float blend;
    float target[3];
    float along;  // -1: nothing new since it was used
    std::uint8_t flashes, touches;
    int frame;
    float at[3];  // where the Client's copy was put last
    bool placed;
    bool aimsAtClient;
};
Follow g_follow[kMaxStrong] = {};
int g_followCount = 0;

Follow* FreshFollow(std::uint32_t id) {
    for (int i = 0; i < g_followCount; ++i)
        if (g_follow[i].id == id) return g_frame - g_follow[i].frame <= kStrongStale ? &g_follow[i] : nullptr;
    return nullptr;
}

void __fastcall HookMotionSet(std::uintptr_t player, std::int32_t motion, float blend, float start) {
    for (int i = 0; i < g_trackedCount; ++i) {
        Tracked& t = g_tracked[i];
        if (!t.strong || t.obj + kObjMotionPlayer != player || g_frame - t.frame > kLiveFrames) continue;  // the address is only compared here
        static int stackLogs = 0;  // TEMP pick stack
        if (stackLogs < 80 && ++stackLogs) {
            void* frames[16];
            const USHORT got = RtlCaptureStackBackTrace(0, 16, frames, nullptr);
            char line[400] = {};
            int used = 0;
            for (USHORT k = 0; k < got && used < 360; ++k) {
                const std::uintptr_t rva = reinterpret_cast<std::uintptr_t>(frames[k]) - ExeBase();
                if (rva < 0x3000000) used += snprintf(line + used, sizeof(line) - used, " %llX", static_cast<unsigned long long>(rva));
            }
            Log("gummi pick %08X motion %d age %.0f stack%s", t.id, motion, t.age, line);
        }
        if (AvatarLinkIsHost()) t.blend = blend;
        break;
    }
    g_realMotionSet(player, motion, blend, start);
}

void SendHits() {
    if (!g_hitCount) return;
    HitPacket p {kMagic, AvatarLinkBuild(), kVersion, kHit, static_cast<std::uint8_t>(g_hitCount), {}};
    std::memcpy(p.hits, g_hits, g_hitCount * sizeof(HitEntry));
    AvatarLinkSendReliable(&p, sizeof(p));
    g_hitCount = g_hitFrames = 0;
}

// The entry for an enemy in the hit message going out next.
HitEntry* HitFor(std::uint32_t id) {
    for (int i = 0; i < g_hitCount; ++i)
        if (g_hits[i].id == id) return &g_hits[i];
    if (g_hitCount == kMaxHits) SendHits();
    g_hits[g_hitCount] = {id, 0, 0, 0};
    return &g_hits[g_hitCount++];
}

// TODO 5.55: a big enemy's script ends an attack on its own count of hits, or once it touched a ship. Each game counted only
// what it saw, so the two copies went separate ways and the Client's left the mission early. The Host's steps decide now: a
// step here has a mark only when one of the Host's had it that ours hasn't had yet.
bool TakeMark(std::uint8_t* mine, std::uint8_t host) {
    const std::uint8_t behind = static_cast<std::uint8_t>(host - *mine);
    if (behind > kStrongStale) *mine = host;  // ahead of it, or too far behind (a gap in the link): count from here
    if (*mine == host) return false;
    ++*mine;
    return true;
}

// Just before a strong enemy's step: f = what the Host said, null on the Host or with no word from it.
void FollowMarks(std::uintptr_t obj, Tracked* t, const Follow* f) {
    std::uint32_t flags = 0;
    if (!ReadAny(obj + kEnemyFlags, &flags)) return;
    if (t->theirTouch) flags |= kEnemyTouched;
    if (t->theirFlashes) {
        flags |= kEnemyFlashed;
        --t->theirFlashes;
    }
    if (t->ourShot) ++HitFor(t->id)->flashes;
    t->theirTouch = t->ourShot = false;
    if (f) {
        if (flags & kEnemyTouched) HitFor(t->id)->touched = 1;  // the Host's copy ends its attack, then ours does
        flags &= ~(kEnemyFlashed | kEnemyTouched);
        if (TakeMark(&t->flashes, f->flashes)) flags |= kEnemyFlashed;
        if (TakeMark(&t->touches, f->touches)) flags |= kEnemyTouched;
    } else {
        if (flags & kEnemyFlashed) ++t->flashes;
        if (flags & kEnemyTouched) ++t->touches;
    }
    *reinterpret_cast<std::uint32_t*>(obj + kEnemyFlags) = flags;
}

// How far along its own path a strong enemy is, -1 without one.
float PathAlong(std::uintptr_t obj) {
    std::uintptr_t path = 0;
    float along = -1.0f;
    return ReadAny(obj + kEnemyPath, &path) && path && ReadAny(path + kPathAlong, &along) && std::isfinite(along) ? along : -1.0f;
}

// On the Client, right after a strong enemy's own step; before = PathAlong just before it.
void FollowHost(std::uintptr_t obj, std::uint32_t id, float before) {
    Follow* const f = FreshFollow(id);
    if (!f) return;
    // The marks are for that one step: the game clears the hit's only while the flash runs.
    *reinterpret_cast<std::uint32_t*>(obj + kEnemyFlags) &= ~(kEnemyFlashed | kEnemyTouched);
    const float along = PathAlong(obj);
    const bool onPath = along >= 0.0f && along != before;  // its step moved it along its path, which places it
    if (along >= 0.0f && f->along >= 0.0f) {
        const std::uintptr_t path = ReadAt<std::uintptr_t>(obj + kEnemyPath);
        const float by = (f->along - along) * kPathEase;
        *reinterpret_cast<float*>(path + kPathAlong) += by;
        *reinterpret_cast<float*>(path + kPathRaw) += by;
    }
    f->along = -1.0f;
    std::int32_t motion = -1, hp = 0;
    if (ReadAny(obj + kObjMotion, &motion) && motion != f->motion) ++g_statFollowMotion;  // a count only: setting it here would restart the clock a queued motion waits on (L249)
    if (onPath) {
        f->placed = false;
    } else {
        if (!f->placed || Dist2(f->at, f->target) > kStrongSnap * kStrongSnap) {
            std::memcpy(f->at, f->target, sizeof(f->at));
        } else {
            for (int i = 0; i < 3; ++i) f->at[i] += (f->target[i] - f->at[i]) * kStrongEase;
        }
        f->placed = true;
        std::memcpy(reinterpret_cast<void*>(obj + kObjVectors[0]), f->at, sizeof(f->at));
    }
    if (ReadAny(obj + kEnemyHp, &hp) && hp > 0 && hp != f->hp) *reinterpret_cast<std::int32_t*>(obj + kEnemyHp) = f->hp;  // not once it's shot down: the kill comes as its own message
}

// Once a second, in both games: what a two-PC log needs to tell whether the two copies agree (TODO 5.55).
void LogStrong(std::uintptr_t obj, const Tracked& t) {
    static int logs = 0;
    if (static_cast<int>(t.age) % 60 || logs >= 3000) return;
    ++logs;
    std::int32_t motion = -1, hp = 0;
    float at[3] = {};
    ReadAny(obj + kObjMotion, &motion);
    ReadAny(obj + kEnemyHp, &hp);
    ReadPlace(obj, at);
    Log("gummi strong %08X age %.0f motion %d hp %d along %.0f hits %u touches %u at %.0f %.0f %.0f", t.id, t.age, motion, hp,
        PathAlong(obj), t.flashes, t.touches, at[0], at[1], at[2]);
}

void SendStrong() {
    static std::uint16_t seq = 0;
    StrongPacket p {kMagic, AvatarLinkBuild(), kVersion, kStrong, 0, ++seq, {}};
    for (int i = 0; i < g_trackedCount && p.count < kMaxStrong; ++i) {
        const Tracked& t = g_tracked[i];
        std::int32_t motion = -1, hp = 0;
        float at[3];
        if (!t.strong || t.frame != g_frame || !ReadAny(t.obj + kObjMotion, &motion) || motion < 0 || !ReadAny(t.obj + kEnemyHp, &hp) || !ReadPlace(t.obj, at)) continue;
        StrongState& out = p.list[p.count++];
        out.id = t.id;
        out.motion = motion;
        out.hp = hp;
        out.blend = t.blend;
        out.aimsAtClient = t.aimedAtOther ? 1 : 0;
        out.flashes = t.flashes;
        out.touches = t.touches;
        out.along = PathAlong(t.obj);
        std::memcpy(out.at, at, sizeof(at));
    }
    if (p.count) AvatarLinkSendRaw(&p, sizeof(p));
}

void OnStrongPacket(const char* buf) {
    StrongPacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.magic != kMagic || p.version != kVersion || p.build != AvatarLinkBuild() || p.kind != kStrong || p.count > kMaxStrong || AvatarLinkIsHost()) return;
    static std::uint16_t last = 0;
    static int lastFrame = -kStrongStale - 1;
    if (static_cast<std::int16_t>(p.seq - last) <= 0 && g_frame - lastFrame <= kStrongStale) return;  // older; after a silence any counts (a new Host game)
    last = p.seq;
    lastFrame = g_frame;
    for (int i = 0; i < p.count; ++i) {
        const StrongState s = p.list[i];
        bool sane = s.motion >= 0 && s.motion <= kMaxMotionId && s.hp > 0 && s.hp <= kMaxHitDamage && std::isfinite(s.blend) && s.blend >= 0.0f && s.blend <= kMaxBlend && s.aimsAtClient <= 1;
        for (const float v : s.at) sane = sane && std::isfinite(v) && std::fabs(v) <= kMapLimit;
        sane = sane && std::isfinite(s.along) && s.along <= kPathLimit;
        if (!sane) continue;
        Follow* entry = nullptr;
        Follow* old = nullptr;
        for (int j = 0; j < g_followCount && !entry; ++j) {
            if (g_follow[j].id == s.id) entry = &g_follow[j];
            else if (g_frame - g_follow[j].frame > kStrongStale) old = &g_follow[j];
        }
        if (!entry) {
            entry = old ? old : g_followCount < kMaxStrong ? &g_follow[g_followCount++] : nullptr;
            if (!entry) continue;
            entry->placed = false;
        }
        entry->id = s.id;
        entry->motion = s.motion;
        entry->hp = s.hp;
        entry->blend = s.blend;
        entry->aimsAtClient = s.aimsAtClient != 0;
        entry->flashes = s.flashes;
        entry->touches = s.touches;
        entry->along = s.along;
        std::memcpy(entry->target, s.at, sizeof(entry->target));
        entry->frame = g_frame;
    }
}

bool SameEnemy(const PendingKill& k, std::uint32_t id, std::int32_t kind, const float* at) {
    return k.id && id ? k.id == id : k.enemyKind == kind && Near(k.place, at);
}

// The row of a carrier this save still lacks, 0 if none. The save's bit is set only at the results, so through a flight the
// game would give the same row's item again: g_spawned holds every row spawned in this one, by either player's kill.
std::uintptr_t RowToGive(std::int32_t treasure) {
    if (!g_treasureRow || treasure <= 0 || treasure > kMaxCarrier) return 0;
    const std::uintptr_t row = g_treasureRow(static_cast<std::uint32_t>(treasure));
    return row && !g_treasureGot(row) ? row : 0;
}

// Notes the row; false if this flight already spawned it.
bool FirstSpawn(std::uintptr_t row) {
    for (int i = 0; i < g_spawnedCount; ++i)
        if (g_spawned[i] == row) return false;
    if (g_spawnedCount < kMaxSpawned) g_spawned[g_spawnedCount++] = row;
    return true;
}

// A treasure row's item, spawned at obj's place, unless this save has it. True: no orbs (spawned, or already flying here).
bool SpawnTreasure(std::uintptr_t obj, std::int32_t treasure) {
    const std::uintptr_t row = RowToGive(treasure);
    if (!row) return false;
    if (!FirstSpawn(row)) return true;  // its item is on its way or taken: the game gives orbs for a treasure already had
    g_treasureSpawn(obj, row);
    std::uint32_t item = 0;
    ReadAny(row + kRowItem, &item);
    Log("gummi flight: the other player's kill: its treasure (carrier %d, item %X) spawned here", treasure, item);
    return true;
}

// What exe+0x214350 gives for an awarding kill besides the score (L2361), for the other player's kill: the carrier's treasure if
// this save hasn't had it, else the orbs. So each save gets each treasure once and each player their own orbs.
void KillTreasure(std::uintptr_t enemy, std::uint32_t flags, std::int32_t treasure) {
    if (flags & kEnemyNoDown) return;  // the game's down does nothing for such an enemy
    if (treasure && (flags & kEnemyNoTreasure)) return;
    if (treasure && SpawnTreasure(enemy, treasure)) return;
    if (g_dropOrbs) g_dropOrbs(enemy);
}

// Their kill of a carrier our game never matched (gone here, or never made): the treasure flies in from just above our ship.
void TreasureAtShip(std::int32_t treasure) {
    const std::uintptr_t ship = Ship();
    std::uint32_t flags = 0;
    float at[4] = {0, 0, 0, 1};
    if (!ship || Mine() != kFlying || !ReadAny(ship + kObjFlags, &flags) || !ReadPlace(ship, at)) {
        Log("gummi flight: a lost carrier's treasure (%d) isn't given: no ship of ours flying", treasure);
        return;
    }
    at[1] -= kTreasureRise;
    std::memset(g_standObj, 0, sizeof(g_standObj));
    std::memcpy(g_standObj + kObjVectors[0], at, sizeof(at));
    *reinterpret_cast<std::uint32_t*>(g_standObj + kObjFlags) = flags & kOnRailPlane;
    if (SpawnTreasure(reinterpret_cast<std::uintptr_t>(g_standObj), treasure))
        Log("gummi flight: the other player's carrier %d never matched here: its treasure comes to our ship", treasure);
}

void DownIfKilled(std::uintptr_t enemy, std::uint32_t id) {
    std::int32_t kind = 0, treasure = 0;
    std::uint32_t flags = kEnemyGoingDown;
    float at[3];
    if (!EnemyKind(enemy, &kind) || !ReadAny(enemy + kEnemyFlags, &flags) || (flags & kEnemyGoingDown) || !ReadPlace(enemy, at)) return;
    ReadAny(enemy + kEnemyTreasure, &treasure);
    if (treasure && TreasureFail() == 1) return;  // [FORCED] their carriers never match: the kill waits, then the fallback
    for (int i = 0; i < g_killCount; ++i) {
        if (!SameEnemy(g_kills[i], id, kind, at)) continue;
        g_kills[i] = g_kills[--g_killCount];
        ++g_statDone;
        KillTreasure(enemy, flags, treasure);
        g_realEnemyDown(enemy, 0);
        return;
    }
}

// Their sight's enemy in our game: the nearest of its kind (each game has its own copies, close but not at the same place).
void MatchVolley(std::uintptr_t enemy) {
    std::int32_t kind = 0;
    float at[3];
    if (!EnemyKind(enemy, &kind) || !ReadPlace(enemy, at)) return;
    for (int i = 0; i < g_volleyCount; ++i) {
        VolleyAim& aim = g_volley[i];
        const float d = Dist2(aim.place, at);
        if (aim.enemyKind == kind && (!aim.enemy || d < aim.best)) {
            aim.enemy = enemy;
            aim.best = d;
        }
    }
}

void SendVolley(std::uintptr_t player, std::uint32_t fired) {
    VolleyPacket p {kMagic, AvatarLinkBuild(), kVersion, kShipVolley, 0, {}};
    for (int i = 0; i < kMaxPips; ++i) {
        if (!(fired & (1u << i))) continue;
        const std::uintptr_t sight = player + kSights + i * kSightBytes;
        std::uintptr_t enemy = 0;
        std::int32_t kind = 0, part = 0, group = 0;
        float place[3];
        if (!ReadAny(sight + kSightTarget, &enemy) || !enemy || !EnemyKind(enemy, &kind) || !ReadAny(sight + kSightPart, &part) ||
            !ReadAny(sight + kSightGroup, &group) || part < 0 || part > 255 || group < 0 || group > kMaxGroup)
            continue;
        bool read = true;
        for (int j = 0; j < 3; ++j) read = read && ReadAny(sight + kSightPlace + j * sizeof(float), &place[j]);
        if (!read) continue;
        VolleySight& out = p.sights[p.count++];
        std::memcpy(out.place, place, sizeof(place));
        out.enemyKind = kind;
        out.part = static_cast<std::uint8_t>(part);
        out.group = static_cast<std::uint8_t>(group);
    }
    if (p.count) AvatarLinkSendReliable(&p, sizeof(p));
}

void OnVolleyPacket(const char* buf) {
    VolleyPacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.magic != kMagic || p.version != kVersion || p.build != AvatarLinkBuild() || p.kind != kShipVolley) return;
    if (!g_lockonStep || !Sharing() || p.count > kMaxPips) return;
    for (int i = 0; i < p.count; ++i) {
        VolleySight s;
        std::memcpy(&s, &p.sights[i], sizeof(s));
        for (const float v : s.place)
            if (!std::isfinite(v) || std::fabs(v) > kMapLimit) return;  // the game flies lasers from these
        if (s.group > kMaxGroup) return;
        VolleyAim& aim = g_volley[i];
        std::memcpy(aim.place, s.place, sizeof(aim.place));
        aim.enemyKind = s.enemyKind;
        aim.part = s.part;
        aim.group = s.group;
        aim.enemy = 0;
        aim.best = 0.0f;
    }
    g_volleyCount = p.count;
    g_volleyFrames = kVolleyMatchFrames;
}

void __fastcall HookPlayerFire(std::uintptr_t player) {
    // The game fires both Teeny Ship slots on the player's release; the other player's ships are outside them and fire on theirs.
    const std::uint32_t lit = Sharing() ? LitSights(player) : 0;
    g_realPlayerFire(player);
    const std::uint32_t fired = lit & ~LitSights(player);
    if (!fired) return;
    SendVolley(player, fired);
    Log("gummi flight: we fired on sights %08X", fired);
}

// The game asks a gumiship's guns to fire (L2359): when it's our own ship's, the other game's copies of our ships fire too (TODO 5.2e).
void __fastcall HookShipGuns(std::uintptr_t gumi) {
    const std::uintptr_t ship = Ship();
    if (ship && gumi == ship + kPlayerGumi) g_fireFrame = g_frame;
    g_realShipGuns(gumi);
}

void __fastcall HookGunTake(std::uintptr_t gun, std::uintptr_t lockon, std::uint8_t sound) {
    // For show: the laser is real and hits, but this game's enemies only lose HP to its own player's shots.
    if (lockon == reinterpret_cast<std::uintptr_t>(g_standLockon)) *reinterpret_cast<std::int32_t*>(gun + kGunPower) = 0;
    g_realGunTake(gun, lockon, sound);
}

void __fastcall HookObjectStep(std::uintptr_t obj) {
    std::int32_t type = 0;
    if (!ReadAny(obj + kObjType, &type) || (type != kEnemyTypeA && type != kEnemyTypeB)) {
        CountNew(obj, type);  // TEMP attack diag
        g_realObjectStep(obj);
        return;
    }
    const std::uintptr_t ship = Ship();
    float mine[3];
    std::int32_t kind = 0;
    Tracked* const tracked = GummiMenuLinked() && EnemyKind(obj, &kind) ? Track(obj, kind) : nullptr;
    const std::uint32_t id = tracked ? tracked->id : 0;
    const Follow* const host = tracked && tracked->strong && !AvatarLinkIsHost() ? FreshFollow(id) : nullptr;
    if (host && ship && Sharing()) {
        g_aimingAtOther = !host->aimsAtClient && ReadPlace(ship, mine);
        if (g_aimingAtOther) std::memcpy(reinterpret_cast<void*>(ship + kObjVectors[0]), g_peerPose, 3 * sizeof(float));
    } else {
        g_aimingAtOther = ship && Sharing() && OtherNearer(obj, ship, mine);
    }
    if (tracked) tracked->aimedAtOther = g_aimingAtOther;
    ++g_statEnemies;
    if (g_aimingAtOther) ++g_statAimed;
    std::uint32_t* const random = SpawnSyncRandom();
    const std::uint32_t otherRolls = *random;
    if (tracked) *random = Dice(id, tracked->age);
    const bool scriptDice = tracked && g_scriptRandom;
    const std::uint32_t otherScriptRolls = scriptDice ? *g_scriptRandom : 0;
    const bool firstScriptStep = scriptDice && !tracked->scriptDice;  // TEMP script dice
    if (scriptDice) *g_scriptRandom = tracked->scriptDice ? tracked->scriptDice : Dice(id, 0.0f);
    const std::uint32_t scriptBefore = scriptDice ? *g_scriptRandom : 0;  // TEMP script dice
    const bool strong = tracked && tracked->strong;
    if (strong) FollowMarks(obj, tracked, host);
    const float along = strong ? PathAlong(obj) : -1.0f;
    g_realObjectStep(obj);
    if (tracked) *random = otherRolls;
    if (scriptDice) {
        tracked->scriptDice = *g_scriptRandom;
        *g_scriptRandom = otherScriptRolls;
        static int rollLogs = 0;  // TEMP script dice
        if (tracked->strong && (firstScriptStep || tracked->scriptDice != scriptBefore) && rollLogs < 600 && ++rollLogs)
            Log("gummi roll %08X age %.0f from %08X to %08X%s", id, tracked->age, scriptBefore, tracked->scriptDice, firstScriptStep ? " first" : "");
    }
    if (g_aimingAtOther) std::memcpy(reinterpret_cast<void*>(ship + kObjVectors[0]), mine, sizeof(mine));
    g_aimingAtOther = false;
    if (strong && !AvatarLinkIsHost()) FollowHost(obj, id, along);
    // One step's mark: the game clears it only while the flash runs, and the Client's marks can come after it.
    if (strong && AvatarLinkIsHost()) *reinterpret_cast<std::uint32_t*>(obj + kEnemyFlags) &= ~kEnemyFlashed;
    if (strong) LogStrong(obj, *tracked);
    if (g_killCount) DownIfKilled(obj, id);
    if (g_volleyCount && g_volleyFrames > 0) MatchVolley(obj);
}

const Tracked* LiveTracked(std::uintptr_t obj) {
    for (int i = 0; i < g_trackedCount; ++i)
        if (g_tracked[i].obj == obj && g_frame - g_tracked[i].frame <= kLiveFrames) return &g_tracked[i];
    return nullptr;
}

// TEMP gun aim (TODO 5.2e, the measuring bench): where our guns and the other ship's guns fire from and toward. P = a gun on one of
// our parts, C = the other ship's (its owner is the gb::FRIEND, or a part of its gumiship); enemy guns are left out.
void LogGunAim(std::uintptr_t ship, std::uintptr_t gun, const float* start, const float* dir) {
    static int logs[3] = {};
    std::uintptr_t owner = 0, partGumi = 0, teeny[kTeenies] = {};
    if (!ReadAny(gun + kEnemyGunOwner, &owner) || !owner) return;
    ReadAny(owner + kPartGumi, &partGumi);
    for (int i = 0; i < kTeenies; ++i) ReadAny(ship + kTeenyShips + i * sizeof(std::uintptr_t), &teeny[i]);
    const int slot = owner == teeny[0] ? 0 : owner == teeny[1] ? 1 : -1;  // our own Teeny Ships own their guns
    int extra = ExtraOfGun(gun);
    const int who = partGumi == ship + kPlayerGumi ? 0 : extra >= 0 ? 1 : slot >= 0 ? 2 : -1;
    if (who == 2) extra = slot;
    if (who < 0 || logs[who] >= 1500) return;
    ++logs[who];
    std::uint32_t flags = 0;
    std::uint16_t group = 0;
    std::uint8_t kind = 0;
    std::int32_t power = 0, view = -1;
    float at[3] = {};
    ReadAny(gun + kEnemyGunFlags, &flags);
    ReadAny(gun + kGunGroup, &group);
    ReadAny(gun + kEnemyGunKind, &kind);
    ReadAny(gun + kGunPower, &power);
    ReadAny(ExeBase() + kRailView, &view);
    ReadPlace(who == 1 ? LiveExtra(extra) : who == 2 ? owner : ship, at);
    const char tag[3] = {"PCT"[who], who ? static_cast<char>('0' + extra) : '\0', '\0'};  // C<k>: extra ship k's; T<slot>: our Teeny Ship's
    Log("gummi gun %s %p owner %s kind %02X group %u flags %X power %d view %d start %.0f %.0f %.0f dir %.3f %.3f %.3f ship %.0f %.0f %.0f", tag,
        reinterpret_cast<void*>(gun), who == 2 ? "ship" : who == 1 && owner == g_extra[extra] ? "friend" : "part", kind, group, flags, power, view, start[0], start[1], start[2], dir[0], dir[1], dir[2], at[0],
        at[1], at[2]);
}

// Guns tick outside their enemy's step too, so a shot or beam takes our ship's place as its target here as well: the place is
// the other ship's when the gun's owner picked it in its last step. The owner is only compared with enemies that stepped in the
// last kLiveFrames frames; the gun is the game's own argument for this call.
int ExtraOfGun(std::uintptr_t gun) {
    std::uintptr_t owner = 0, gumi = 0;
    if (!ReadAny(gun + kEnemyGunOwner, &owner) || !owner || !ReadAny(owner + kPartGumi, &gumi)) return -1;
    for (int k = 0; k < kExtras; ++k)
        if (g_extra[k] && gumi == g_extra[k] + kFriendGumi) return k;
    return -1;
}

bool ReadView(float (*view)[3]) {
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            if (!ReadAny(ExeBase() + kRail + r * 4 * sizeof(float) + c * sizeof(float), &view[r][c]) || !std::isfinite(view[r][c])) return false;
    return true;
}

// A shot of the other player's ships, aimed by the game with our view: turned into theirs (L2360: a manual turn can differ).
// The game turns a gun's direction d as x*row0 + y*row1 + z*row2 of the view (exe+0x13F900); the rows are a turn, so the
// gun's own direction is d's dot with each of our rows, and theirs is that direction through their rows.
constexpr void TurnLike(const float (&mine)[3][3], const float (&theirs)[3][3], float (&d)[3]) {
    float out[3] = {};
    for (int r = 0; r < 3; ++r) {
        const float own = d[0] * mine[r][0] + d[1] * mine[r][1] + d[2] * mine[r][2];
        for (int c = 0; c < 3; ++c) out[c] += own * theirs[r][c];
    }
    for (int c = 0; c < 3; ++c) d[c] = out[c];
}
static_assert([] {  // our view a quarter turn one way, theirs the other: the gun's forward and side follow their rows, not ours
    const float mine[3][3] = {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}, theirs[3][3] = {{0, 0, 1}, {0, 1, 0}, {-1, 0, 0}};
    float forward[3] = {1, 0, 0}, side[3] = {0, 0, -1};  // our rows 2 and 0
    TurnLike(mine, theirs, forward);
    TurnLike(mine, theirs, side);
    return forward[0] == -1 && forward[1] == 0 && forward[2] == 0 && side[0] == 0 && side[1] == 0 && side[2] == 1;
}());

void AimLikeTheirs(float* dir) {
    float mine[3][3];
    if (!g_peerViewReady || !ReadView(mine)) return;
    for (int r = 0; r < 3; ++r)
        if (std::fabs(mine[r][0] * mine[r][0] + mine[r][1] * mine[r][1] + mine[r][2] * mine[r][2] - 1.0f) >= kTurnSlack) return;
    float apart = 0;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) apart = (std::max)(apart, std::fabs(mine[r][c] - g_peerView[r][c]));
    if (apart < kSameView) return;
    TurnLike(mine, g_peerView, *reinterpret_cast<float(*)[3]>(dir));
}

void __fastcall HookShotAim(std::uintptr_t gun, float* start, float* dir) {
    if (const int extra = ExtraOfGun(gun); extra >= 0) {
        // A shot of the other player's ships is for show: power 0 before the game makes it (exe+0x1F1110 aims, then makes the
        // shot). Their own ship's guns turn by the view as on their side, where they are the player's; as a gb::FRIEND here they
        // would turn by its matrix. Their Teeny Ships' turn by the Teeny Ship's matrix, the gun's owner in the game's own (F1356);
        // built here through the player's blueprint, a part owns them, its matrix turned half round: the ship lends itself to the aim.
        *reinterpret_cast<std::int32_t*>(gun + kGunPower) = 0;
        std::uint32_t flags = 0;
        if (extra == 0 && ReadAny(gun + kEnemyGunFlags, &flags))
            *reinterpret_cast<std::uint32_t*>(gun + kEnemyGunFlags) = (flags & ~kGunAlongOwner) | kGunAlongView;
        const std::uintptr_t teeny = extra > 0 ? LiveExtra(extra) : 0;  // live: the gun's own part points at it (ExtraOfGun)
        std::uintptr_t part = 0;
        if (teeny && ReadAny(gun + kEnemyGunOwner, &part)) *reinterpret_cast<std::uintptr_t*>(gun + kEnemyGunOwner) = teeny;
        g_realShotAim(gun, start, dir);
        if (teeny && part) *reinterpret_cast<std::uintptr_t*>(gun + kEnemyGunOwner) = part;
        if (extra == 0) AimLikeTheirs(dir);
        if (Ship() && Sharing()) LogGunAim(Ship(), gun, start, dir);  // TEMP gun aim
        return;
    }
    const std::uintptr_t ship = Ship();
    std::uintptr_t owner = 0;
    std::uint32_t flags = 0;
    float mine[3];
    if (!ship || !Sharing() || !ReadAny(gun + kEnemyGunFlags, &flags) || !(flags & kGunReadsShip) || !ReadAny(gun + kEnemyGunOwner, &owner) ||
        !ReadPlace(ship, mine)) {
        g_realShotAim(gun, start, dir);
        if (ship && Sharing()) LogGunAim(ship, gun, start, dir);  // TEMP gun aim
        return;
    }
    const Tracked* const t = LiveTracked(owner);
    const bool other = !g_aimingAtOther && t && t->aimedAtOther;  // inside a step that already lent it, the place is theirs
    if (other) std::memcpy(reinterpret_cast<void*>(ship + kObjVectors[0]), g_peerPose, 3 * sizeof(float));
    g_realShotAim(gun, start, dir);
    if (other) std::memcpy(reinterpret_cast<void*>(ship + kObjVectors[0]), mine, sizeof(mine));
    static int shotLogs = 0;  // TEMP shot aim: what the game fired
    if (shotLogs < 4000 && ++shotLogs) {
        std::uint8_t kind = 0;
        ReadAny(gun + kEnemyGunKind, &kind);
        Log("gummi shot %08X age %.0f kind %02X flags %X other %d step %d apart %.0f start %.0f %.0f %.0f dir %.3f %.3f %.3f", t ? t->id : 0u, t ? t->age : -1.0f, kind,
            flags, other ? 1 : 0, g_aimingAtOther ? 1 : 0, g_aimingAtOther ? -1.0f : std::sqrt(Dist2(mine, g_peerPose)), start[0], start[1], start[2], dir[0], dir[1], dir[2]);
    }
}

// A homing missile steers toward our own ship (exe+0x1FD150). One whose owner picked the other ship gets their ship's copy as its
// target instead: a mark only, which HookHomingStep turns back into our ship lent their place before the game reads it.
void __fastcall HookGunFire(std::uintptr_t gun, float* start, float* dir) {
    g_realGunFire(gun, start, dir);
    const std::uintptr_t ship = Ship();
    std::uint8_t kind = 0;
    std::uintptr_t owner = 0, shot = 0, vtable = 0, target = 0;
    if (!ship || !ReadAny(gun + kEnemyGunKind, &kind) || kind != kHomingKind || !ReadAny(gun + kEnemyGunOwner, &owner)) return;
    const Tracked* const t = LiveTracked(owner);
    const std::uintptr_t copy = t && t->aimedAtOther && Sharing() ? OtherShip() : 0;
    const bool marked = copy && ReadAny(ExeBase() + kNewestHoming, &shot) && shot && ReadAny(shot, &vtable) && vtable == ExeBase() + kHomingVtable &&
                        ReadAny(shot + kHomingTarget, &target) && target == ship;
    if (marked) *reinterpret_cast<std::uintptr_t*>(shot + kHomingTarget) = copy;
    static int launchLogs = 0;  // TEMP homing
    if (launchLogs < 400 && ++launchLogs) Log("gummi homing %08X age %.0f other %d marked %d", t ? t->id : 0u, t ? t->age : -1.0f, t && t->aimedAtOther ? 1 : 0, marked ? 1 : 0);
}

// The radius the game gives a ship for a missile's stop (exe+0x200560): half its widest side, from the ship data of the blueprint it
// was built from (exe+0x52E520): for the other player's ship, their ship data this flight took; 0 when there's none.
float OtherShipRadius() {
    std::uint64_t head = 0;  // +2 u16 the three sides in blocks (4 bits each), +4 +5 +6 s8 what each side gives back
    if (!g_peerShipReady) return 0.0f;
    std::memcpy(&head, g_peerShip, sizeof(head));
    float side[3];
    for (int i = 0; i < 3; ++i)
        side[i] = static_cast<float>(static_cast<int>((head >> (16 + 4 * i)) & 0xF) - std::abs(static_cast<int>(static_cast<std::int8_t>(head >> (32 + 8 * i))))) * kShipBlock;
    // the game's pick, kept as it is: x when it's strictly the widest, else y when it beats x and z, else z
    const float widest = side[0] > side[1] && side[0] > side[2] ? side[0] : (side[0] < side[1] && side[2] < side[1] ? side[1] : side[2]);
    return widest * 0.5f;
}

// Kept across steps: the mark counts only while it is the other player's extra ship now (OtherShip); otherwise the missile goes
// back to our ship. The game never reads the copy through it.
void TrackHoming(std::uintptr_t shot, bool marked) {  // TEMP homing: its place, life left (+0x78) and distance to each ship after each step
    static int trackLogs = 0;
    float at[3], mine[3], life = 0;
    std::uint8_t done = 0;
    const std::uintptr_t ship = Ship();
    if (trackLogs < 6000 && ship && ReadPlace(shot, at) && ReadPlace(ship, mine) && ReadAny(shot + 0x78, &life) && ReadAny(shot + kHomingDone, &done) && ++trackLogs)
        Log("gummi track %llX %s life %.2f done %d at %.0f %.0f %.0f ours %.0f theirs %.0f apart %.0f", static_cast<unsigned long long>(shot), marked ? "other" : "own", life, done,
            at[0], at[1], at[2], std::sqrt(Dist2(at, mine)), std::sqrt(Dist2(at, g_peerPose)), std::sqrt(Dist2(mine, g_peerPose)));
}

bool __fastcall HookHomingStep(std::uintptr_t shot) {
    auto* const target = reinterpret_cast<std::uintptr_t*>(shot + kHomingTarget);
    const std::uintptr_t ship = Ship();
    const std::uintptr_t mark = *target;
    float mine[3];
    if (!ship || !mark || mark == ship) {
        const bool flying = g_realHomingStep(shot);
        if (mark) TrackHoming(shot, false);
        return flying;
    }
    *target = ship;
    if (mark != OtherShip() || !Sharing() || g_aimingAtOther || !ReadPlace(ship, mine)) return g_realHomingStep(shot);  // back on our ship
    std::memcpy(reinterpret_cast<void*>(ship + kObjVectors[0]), g_peerPose, 3 * sizeof(float));
    const bool flying = g_realHomingStep(shot);
    std::memcpy(reinterpret_cast<void*>(ship + kObjVectors[0]), mine, sizeof(mine));
    *target = mark;
    TrackHoming(shot, true);
    return flying;
}

// The game's test for a missile chasing our ship: it hurts the ship it touches, and stops steering within 400 of the ship's sphere.
// One marked for the other ship can still hurt ours (your pick, 2026-11-10), but our ship doesn't stop it: the game's 400 test is
// done again on their ship, its radius and its place as the game reads it (our ship lent their place). The mark counts only while
// it is the other player's extra ship now, as in HookHomingStep.
bool __fastcall HookHomingHit(std::uintptr_t shot, std::uintptr_t a2, const float* centre) {
    const std::uintptr_t ship = Ship();
    std::uintptr_t mark = 0;
    std::uint8_t done = 1;
    if (!ship || !centre || !Sharing() || g_aimingAtOther || !ReadAny(shot + kHomingTarget, &mark) || !mark || mark == ship || mark != OtherShip() ||
        !ReadAny(shot + kHomingDone, &done))
        return g_realHomingHit(shot, a2, centre);
    if (g_realHomingHit(shot, a2, centre)) return true;  // it hit our ship
    float mine[3], theirs[4] = {};
    if (done || !ReadPlace(ship, mine)) return false;
    *reinterpret_cast<std::uint8_t*>(shot + kHomingDone) = 0;  // our ship doesn't stop it
    std::memcpy(reinterpret_cast<void*>(ship + kObjVectors[0]), g_peerPose, 3 * sizeof(float));
    g_objPlace(ship, theirs);
    std::memcpy(reinterpret_cast<void*>(ship + kObjVectors[0]), mine, sizeof(mine));
    const float reach = kHomingNear + OtherShipRadius();
    if (Dist2(centre, theirs) < reach * reach) {
        *reinterpret_cast<std::uint8_t*>(shot + kHomingDone) = 1;
        static int otherLogs = 0;  // TEMP homing
        if (otherLogs < 400 && ++otherLogs) Log("gummi homing stop other radius %.0f", reach - kHomingNear);
    }
    return false;
}

// These are told apart by size.
constexpr std::size_t kPacketSizes[] = {sizeof(Packet),       sizeof(ShipPacket),  sizeof(PosePacket),  sizeof(KillPacket),  sizeof(HitPacket),
                                        sizeof(StrongPacket), sizeof(ScorePacket), sizeof(GaugePacket), sizeof(VolleyPacket)};
constexpr bool SizesDiffer() {
    for (std::size_t i = 0; i < std::size(kPacketSizes); ++i)
        for (std::size_t j = i + 1; j < std::size(kPacketSizes); ++j)
            if (kPacketSizes[i] == kPacketSizes[j]) return false;
    return true;
}
static_assert(SizesDiffer(), "every Gummi flight packet needs its own size");

// A hit that doesn't shoot it down also lands on the other game's copy; the last hit goes as the kill message instead.
std::int32_t __fastcall HookEnemyHit(std::uintptr_t enemy, std::uintptr_t attack) {
    std::int32_t before = 0, after = 0, power = 0;
    std::uint32_t flags = 0;
    const bool had = ReadAny(enemy + kEnemyHp, &before);
    const bool marked = ReadAny(enemy + kEnemyFlags, &flags) && (flags & kEnemyFlashed);
    const bool forShow = ReadAny(attack + kAttackPower, &power) && !power;  // the other player's shot (HookShotAim, HookGunTake)
    const std::int32_t result = g_realEnemyHit(enemy, attack);
    if (ReadAny(enemy + kEnemyFlags, &flags) && (flags & kEnemyFlashed))
        for (int i = 0; i < g_trackedCount; ++i) {
            if (g_tracked[i].obj != enemy || !g_tracked[i].strong) continue;
            if (!forShow) g_tracked[i].ourShot |= !AvatarLinkIsHost();  // the Host counts it (FollowMarks)
            else if (!marked) *reinterpret_cast<std::uint32_t*>(enemy + kEnemyFlags) = flags & ~kEnemyFlashed;  // counted by its own game
        }
    if (!had || before <= 0 || !ReadAny(enemy + kEnemyHp, &after) || after <= 0 || after >= before || !GummiMenuLinked() || Mine() != kFlying) return result;
    const std::uint32_t id = IdOf(enemy);
    if (!id) return result;
    ++g_statHitsSent;
    HitFor(id)->damage += before - after;
    return result;
}

// A hit for an enemy that no longer steps: counted when the old rule (kLiveFrames) would have written it, with what lies there now.
void NoteLateHit(std::uint32_t id, bool written) {
    for (int i = 0; i < g_trackedCount; ++i) {
        const Tracked& t = g_tracked[i];
        const int since = g_frame - t.frame;
        if (t.id != id || since < 1 || since > kLiveFrames) continue;
        std::uint32_t at[3] = {};  // its HP, flash and flags, or what took their place
        const bool read = ReadAny(t.obj + kEnemyHp, &at[0]) && ReadAny(t.obj + kEnemyFlash, &at[1]) && ReadAny(t.obj + kEnemyFlags, &at[2]);
        if (g_statHitsLate++ < 40 || written)
            Log("gummi flight: a hit on %08X %s: it last ran %d frames ago (%s there now: %08X %08X %08X; %d so far)", id,
                written ? "WRITTEN though it's gone (TEST)" : "left out", since, read ? "readable" : "not readable", at[0], at[1], at[2], g_statHitsLate);
        return;
    }
}

void TakeHit(const HitEntry& hit) {
    bool strong = false;
    for (int i = 0; i < g_trackedCount; ++i) {
        Tracked& t = g_tracked[i];
        if (t.id != hit.id || !t.strong) continue;
        strong = true;
        if (!AvatarLinkIsHost()) break;
        t.theirTouch |= hit.touched != 0;
        t.theirFlashes = static_cast<std::uint8_t>((std::min)(t.theirFlashes + hit.flashes, kStrongStale));
    }
    if (!hit.damage) return;
    const std::uintptr_t enemy = hit.damage > 0 && hit.damage <= kMaxHitDamage ? LiveEnemy(hit.id) : 0;
    std::int32_t hp = 0;
    std::uint32_t flags = 0;
    if (!enemy || !ReadAny(enemy + kEnemyHp, &hp) || hp <= 0 || !ReadAny(enemy + kEnemyFlags, &flags)) {
        ++g_statHitsLost;
        NoteLateHit(hit.id, false);
        return;
    }
    NoteLateHit(hit.id, true);  // finds none but under the bench's old rule
    *reinterpret_cast<std::int32_t*>(enemy + kEnemyHp) = hp > hit.damage ? hp - hit.damage : 1;  // never the last point: that comes as a kill
    ++g_statHitsDone;
    if (flags & kEnemyNoFlash) return;
    *reinterpret_cast<float*>(enemy + kEnemyFlash) = kHitFlash;
    *reinterpret_cast<std::uint32_t*>(enemy + kObjTint) = kHitTint;
    if (!strong) *reinterpret_cast<std::uint32_t*>(enemy + kEnemyFlags) = flags | kEnemyFlashed;  // a strong one's: FollowMarks
}

void OnHitPacket(const char* buf) {
    HitPacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.magic != kMagic || p.version != kVersion || p.build != AvatarLinkBuild() || p.kind != kHit || p.count > kMaxHits) return;
    for (int i = 0; i < p.count; ++i) TakeHit(p.hits[i]);
}

// Bench only (KH2COOP_TEST_GUMMI_LATE_HIT, TODO 5.53): each enemy that left gets one made-up hit two frames after its last step,
// as a late packet's would.
void TestLateHits() {
    static const bool test = EnvInt("KH2COOP_TEST_GUMMI_LATE_HIT", 0) != 0;
    if (!test) return;
    for (int i = 0; i < g_trackedCount; ++i)
        if (g_frame - g_tracked[i].frame == kLiveFrames) TakeHit({g_tracked[i].id, 32, 0, 0});
}

void __fastcall HookEnemyContact(std::uintptr_t enemy) {
    if (!g_aimingAtOther) g_realEnemyContact(enemy);  // touching the other ship's copy does nothing here
}

// Both games put it down and each also got the other's points: each takes off the lower of the two, so both end on the same number.
void TakeOffLower(std::int32_t a, std::int32_t b) {
    const std::int32_t lower = a < b ? a : b;
    if (a != b) ++g_statDiffer;
    if (lower > 0 && g_realAddScore) g_realAddScore(-lower);
    ++g_statBoth;
}

// Our own awarding kill of a carrier: the game spawns its item (exe+0x214350) unless this flight already did, by the other
// player's kill; then it gets the carrier index 0 and drops the orbs instead, as for a treasure the save has. Not put back: the
// down marks the enemy gone and nothing reads it again.
void OwnTreasure(std::uintptr_t enemy, std::int32_t treasure) {
    std::uint32_t flags = 0;
    if (!ReadAny(enemy + kEnemyFlags, &flags) || (flags & (kEnemyNoDown | kEnemyNoTreasure))) return;
    const std::uintptr_t row = RowToGive(treasure);
    if (!row || FirstSpawn(row)) return;
    *reinterpret_cast<std::int32_t*>(enemy + kEnemyTreasure) = 0;
    Log("gummi flight: our kill of carrier %d: its treasure is already on its way, orbs instead", treasure);
}

void __fastcall HookEnemyDown(std::uintptr_t enemy, std::uint8_t award) {
    KillPacket p {kMagic, AvatarLinkBuild(), kVersion, kKill, 0, 0, {}, 0, 0};
    std::int32_t type = 0, before = 0, after = 0;
    const bool tell = award && ShipTest() && GummiMenuLinked() && Mine() == kFlying && ReadAny(enemy + kObjType, &type) &&
                      (type == kEnemyTypeA || type == kEnemyTypeB) && EnemyKind(enemy, &p.enemyKind) && ReadPlace(enemy, p.place) &&
                      ReadAny(ExeBase() + kScore, &before);
    p.id = tell ? IdOf(enemy) : 0;
    if (tell && ReadAny(enemy + kEnemyTreasure, &p.treasure) && p.treasure) OwnTreasure(enemy, p.treasure);
    g_realEnemyDown(enemy, award);
    if (!tell || !ReadAny(ExeBase() + kScore, &after)) return;
    p.points = after - before;
    AvatarLinkSendReliable(&p, sizeof(p));
    ++g_statSent;
    for (int i = 0; i < g_killCount; ++i) {
        if (!SameEnemy(g_kills[i], p.id, p.enemyKind, p.place)) continue;
        // Their report got here first and we scored it anyway: the same correction OnKillPacket makes on their side.
        TakeOffLower(p.points, g_kills[i].points);
        g_kills[i] = g_kills[--g_killCount];
        return;
    }
    if (g_ownCount >= kMaxKills) {
        ++g_statFull;
        return;
    }
    g_own[g_ownCount++] = {p.id, p.enemyKind, {p.place[0], p.place[1], p.place[2]}, kOwnKillFrames, p.points};
    if (g_ownCount > g_statPeak) g_statPeak = g_ownCount;
}

void __fastcall HookAddScore(std::int32_t points) {
    std::int32_t before = 0, after = 0;
    const bool had = ReadAny(ExeBase() + kScore, &before);
    const std::uintptr_t from = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase();
    g_realAddScore(points);
    if (!had || !ReadAny(ExeBase() + kScore, &after) || after <= before || !ShipTest() || !GummiMenuLinked()) return;
    if (from == kOrbScoreReturns[0] || from == kOrbScoreReturns[1]) g_statOrbPoints += after - before;  // an orb's score stays with whoever took it
    else g_scoreOut += after - before;
}

void OnKillPacket(const char* buf) {
    KillPacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.magic != kMagic || p.version != kVersion || p.build != AvatarLinkBuild() || p.kind != kKill || p.points < 0 || p.points > kScoreLimit ||
        p.treasure < 0 || p.treasure > kMaxCarrier)
        return;
    for (const float v : p.place)
        if (!std::isfinite(v)) return;
    for (int i = 0; i < g_ownCount; ++i) {
        if (!SameEnemy(g_own[i], p.id, p.enemyKind, p.place)) continue;
        TakeOffLower(g_own[i].points, p.points);
        g_own[i] = g_own[--g_ownCount];
        return;
    }
    if (g_killCount >= kMaxKills) {
        ++g_statFull;
        return;
    }
    PendingKill& k = g_kills[g_killCount++];
    k.id = p.id;
    k.enemyKind = p.enemyKind;
    std::memcpy(k.place, p.place, sizeof(k.place));
    k.frames = kKillFrames;
    k.points = p.points;
    k.treasure = p.treasure;
}

void OnScorePacket(const char* buf) {
    ScorePacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.magic != kMagic || p.version != kVersion || p.build != AvatarLinkBuild() || p.kind != kScoreAdd) return;
    if (p.points > 0 && p.points <= kScoreLimit && g_realAddScore) g_realAddScore(p.points);
}

void SharedFrame(Phase now) {
    for (int i = g_ownCount - 1; i >= 0; --i)
        if (--g_own[i].frames <= 0) g_own[i] = g_own[--g_ownCount];
    for (int i = g_killCount - 1; i >= 0; --i)
        if (!InPause(now) && --g_kills[i].frames <= 0) {  // no enemy steps in a pause: the kill waits for them
            static int logged = 0;
            if (logged < kMaxLostKillLogs && ++logged) {  // one run lost 39 kills and nothing has shown why: -1 = this game never had it, 90 or more = gone before the message came
                int since = -1;
                for (int t = 0; t < g_trackedCount; ++t)
                    if (g_tracked[t].id == g_kills[i].id) since = g_frame - g_tracked[t].frame;
                Log("gummi kill lost %08X kind %X at %.0f %.0f: last step %d frames ago", g_kills[i].id, g_kills[i].enemyKind, g_kills[i].place[0], g_kills[i].place[1], since);
            }
            if (g_kills[i].treasure) TreasureAtShip(g_kills[i].treasure);
            g_kills[i] = g_kills[--g_killCount];
            ++g_statLost;
        }
    if (now == kOutside || now == kTips) {
        g_killCount = g_ownCount = g_scoreOut = g_scoreFrames = g_hitCount = g_hitFrames = 0;
        if (g_trackedCount) std::memset(g_kindCount, 0, sizeof(g_kindCount));
        g_trackedCount = g_followCount = 0;
        return;
    }
    if (g_hitCount && ++g_hitFrames >= kHitEvery) SendHits();
    if (AvatarLinkIsHost() && Sharing() && g_frame % kStrongEvery == 0) SendStrong();
    if (g_scoreOut && ++g_scoreFrames >= kScoreEvery) {
        ScorePacket p {kMagic, AvatarLinkBuild(), kVersion, kScoreAdd, g_scoreOut};
        AvatarLinkSendReliable(&p, sizeof(p));
        g_scoreOut = g_scoreFrames = 0;
    }
    static const bool attackDiag = EnvInt("KH2COOP_GUMMI_ENEMY_LOG", 0) == 1;  // TEMP attack diag
    if (attackDiag && g_frame % 30 == 0) {
        for (int i = 0; i < g_newObjCount; ++i) Log("gummi new type %d exe+%llX: %d", g_newObjs[i].type, static_cast<unsigned long long>(g_newObjs[i].vtable - ExeBase()), g_newObjs[i].count);
        g_newObjCount = 0;
    }
    if (g_frame % kStatsEvery == 0 && g_statEnemies) {
        Log("gummi flight: enemy steps aimed at the other ship %d of %d; kills sent %d, done here %d, in both %d, lost %d; list full %d, most in it %d, points differed %d; orb points kept here %d; hits sent %d, done here %d, not found %d (just gone %d); enemies known %d; strong: steps on another motion than the Host's %d", g_statAimed, g_statEnemies, g_statSent, g_statDone, g_statBoth, g_statLost, g_statFull, g_statPeak, g_statDiffer, g_statOrbPoints, g_statHitsSent, g_statHitsDone, g_statHitsLost, g_statHitsLate, g_trackedCount, g_statFollowMotion);
        g_statAimed = g_statEnemies = 0;
    }
}

void GodFrame() {
    static const bool god = EnvInt("KH2COOP_GOD", 0) == 1;
    if (!god) return;
    const std::uintptr_t ship = Ship();
    std::int32_t max = 0;
    float hp = 0.0f;
    if (!ship || !ReadAny(ship + kShipMaxHp, &max) || max <= 0 || !ReadAny(ship + kShipHp, &hp) ||
        hp >= static_cast<float>(max))
        return;
    // shortcut: topped up once a frame, so one hit above full HP would still count; hook the damage if a bench sees it.
    *reinterpret_cast<float*>(ship + kShipHp) = static_cast<float>(max);
    static int logged = 0;
    if (logged < 5 && ++logged) Log("gummi flight: GOD MODE (KH2COOP_GOD=1): a hit took the ship to %.0f of %d, topped up", hp, max);
}

}  // namespace

void GummiFlightInit() {
    g_on = HookFunction(kListInput, kListInputBytes, sizeof(kListInputBytes), reinterpret_cast<void*>(HookListInput),
                        reinterpret_cast<void**>(&g_realListInput), "Gummi flight menu list input") &&
           HookFunction(kStartEvent, kStartEventBytes, sizeof(kStartEventBytes), reinterpret_cast<void*>(HookStartEvent),
                        reinterpret_cast<void**>(&g_realStartEvent), "Gummi flight start event");
    g_testNoHold = EnvInt("KH2COOP_TEST_NO_FLIGHT_HOLD", 0) == 1;
    if (g_testNoHold) Log("gummi flight: TEST (KH2COOP_TEST_NO_FLIGHT_HOLD=1): leaving the pause never waits for the other player");
    if (g_on && std::memcmp(reinterpret_cast<const void*>(ExeBase() + kLoadBlueprint), kLoadBlueprintBytes, sizeof(kLoadBlueprintBytes)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(ExeBase() + kNewPlayerState), kNewPlayerStateBytes, sizeof(kNewPlayerStateBytes)) == 0) {
        g_loadBlueprint = reinterpret_cast<PFN_LoadBlueprint>(ExeBase() + kLoadBlueprint);
        g_newPlayerState = reinterpret_cast<PFN_NewPlayerState>(ExeBase() + kNewPlayerState);
        // The blueprints last: without the other two hooks no second ship is built at all.
        (void)(HookFunction(kShipStats, kShipStatsBytes, sizeof(kShipStatsBytes), reinterpret_cast<void*>(HookShipStats),
                            reinterpret_cast<void**>(&g_realShipStats), "Gummi flight ship stats") &&
               HookFunction(kFriendMatrix, kFriendMatrixBytes, sizeof(kFriendMatrixBytes), reinterpret_cast<void*>(HookFriendMatrix),
                            reinterpret_cast<void**>(&g_realFriendMatrix), "Gummi flight friend matrix") &&
               HookFunction(kFillBlueprints, kFillBlueprintsBytes, sizeof(kFillBlueprintsBytes), reinterpret_cast<void*>(HookFillBlueprints),
                            reinterpret_cast<void**>(&g_realFillBlueprints), "Gummi flight blueprints"));
    }
    // A test so far, like the second ship; the object step last, since aiming needs the contact guard.
    if (g_on && ShipTest() && std::memcmp(reinterpret_cast<const void*>(ExeBase() + kObjPlace), kObjPlaceBytes, sizeof(kObjPlaceBytes)) == 0) {
        g_objPlace = reinterpret_cast<PFN_ObjPlace>(ExeBase() + kObjPlace);
        (void)(HookFunction(kEnemyDown, kEnemyDownBytes, sizeof(kEnemyDownBytes), reinterpret_cast<void*>(HookEnemyDown),
                            reinterpret_cast<void**>(&g_realEnemyDown), "Gummi flight enemy down") &&
               HookFunction(kAddScore, kAddScoreBytes, sizeof(kAddScoreBytes), reinterpret_cast<void*>(HookAddScore),
                            reinterpret_cast<void**>(&g_realAddScore), "Gummi flight score") &&
               HookFunction(kEnemyContact, kEnemyContactBytes, sizeof(kEnemyContactBytes), reinterpret_cast<void*>(HookEnemyContact),
                            reinterpret_cast<void**>(&g_realEnemyContact), "Gummi flight enemy contact") &&
               HookFunction(kEnemyHit, kEnemyHitBytes, sizeof(kEnemyHitBytes), reinterpret_cast<void*>(HookEnemyHit),
                            reinterpret_cast<void**>(&g_realEnemyHit), "Gummi flight enemy hit") &&
               HookFunction(kMotionSet, kMotionSetBytes, sizeof(kMotionSetBytes), reinterpret_cast<void*>(HookMotionSet),
                            reinterpret_cast<void**>(&g_realMotionSet), "Gummi flight motion set") &&
               HookFunction(kObjectStep, kObjectStepBytes, sizeof(kObjectStepBytes), reinterpret_cast<void*>(HookObjectStep),
                            reinterpret_cast<void**>(&g_realObjectStep), "Gummi flight object step") &&
               HookFunction(kShotAim, kShotAimBytes, sizeof(kShotAimBytes), reinterpret_cast<void*>(HookShotAim),
                            reinterpret_cast<void**>(&g_realShotAim), "Gummi flight shot aim") &&
               HookFunction(kGunFire, kGunFireBytes, sizeof(kGunFireBytes), reinterpret_cast<void*>(HookGunFire),
                            reinterpret_cast<void**>(&g_realGunFire), "Gummi flight gun fire") &&
               HookFunction(kHomingStep, kHomingStepBytes, sizeof(kHomingStepBytes), reinterpret_cast<void*>(HookHomingStep),
                            reinterpret_cast<void**>(&g_realHomingStep), "Gummi flight homing step") &&
               HookFunction(kHomingHit, kHomingHitBytes, sizeof(kHomingHitBytes), reinterpret_cast<void*>(HookHomingHit),
                            reinterpret_cast<void**>(&g_realHomingHit), "Gummi flight homing hit"));
    }
    if (g_on && ShipTest() && std::memcmp(reinterpret_cast<const void*>(ExeBase() + kGaugeCtor), kGaugeCtorBytes, sizeof(kGaugeCtorBytes)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(ExeBase() + kGaugeClear), kGaugeClearBytes, sizeof(kGaugeClearBytes)) == 0) {
        reinterpret_cast<PFN_Gauge>(ExeBase() + kGaugeCtor)(reinterpret_cast<std::uintptr_t>(g_otherGauge));
        g_gaugeClear = reinterpret_cast<PFN_Gauge>(ExeBase() + kGaugeClear);
        g_gaugeClear(reinterpret_cast<std::uintptr_t>(g_otherGauge));
        // The delete first: a gauge that could be made but never deleted would outlive the flight's sprites.
        (void)(HookFunction(kGaugeDelete, kGaugeDeleteBytes, sizeof(kGaugeDeleteBytes), reinterpret_cast<void*>(HookGaugeDelete),
                            reinterpret_cast<void**>(&g_realGaugeDelete), "Gummi flight gauge delete") &&
               HookFunction(kGaugeStep, kGaugeStepBytes, sizeof(kGaugeStepBytes), reinterpret_cast<void*>(HookGaugeStep),
                            reinterpret_cast<void**>(&g_realGaugeStep), "Gummi flight gauge step"));
        // The release last: until every other piece is in, the other ship keeps firing the old way.
        if (g_realGaugeStep && g_realGaugeDelete && g_realObjectStep &&
            std::memcmp(reinterpret_cast<const void*>(ExeBase() + kFriendFire), kFriendFireBytes, sizeof(kFriendFireBytes)) == 0 &&
            std::memcmp(reinterpret_cast<const void*>(ExeBase() + kFriendFireMore), kFriendFireMoreBytes, sizeof(kFriendFireMoreBytes)) == 0 &&
            std::memcmp(reinterpret_cast<const void*>(ExeBase() + kLockonStep), kLockonStepBytes, sizeof(kLockonStepBytes)) == 0 &&
            HookFunction(kGunTake, kGunTakeBytes, sizeof(kGunTakeBytes), reinterpret_cast<void*>(HookGunTake),
                         reinterpret_cast<void**>(&g_realGunTake), "Gummi flight gun take") &&
            HookFunction(kPlayerFire, kPlayerFireBytes, sizeof(kPlayerFireBytes), reinterpret_cast<void*>(HookPlayerFire),
                         reinterpret_cast<void**>(&g_realPlayerFire), "Gummi flight player fire")) {
            g_friendFire = reinterpret_cast<decltype(g_friendFire)>(ExeBase() + kFriendFire);
            g_friendFireMore = reinterpret_cast<decltype(g_friendFireMore)>(ExeBase() + kFriendFireMore);
            g_lockonStep = reinterpret_cast<PFN_Gauge>(ExeBase() + kLockonStep);
        }
        if (std::memcmp(reinterpret_cast<const void*>(ExeBase() + kPlayEffect), kPlayEffectBytes, sizeof(kPlayEffectBytes)) == 0)
            g_playEffect = reinterpret_cast<decltype(g_playEffect)>(ExeBase() + kPlayEffect);
        if (std::memcmp(reinterpret_cast<const void*>(ExeBase() + kDropOrbs), kDropOrbsBytes, sizeof(kDropOrbsBytes)) == 0)
            g_dropOrbs = reinterpret_cast<decltype(g_dropOrbs)>(ExeBase() + kDropOrbs);
        // A kill's treasure, all three or none (TODO 5.2f): without them their kills give orbs only, as before.
        if (std::memcmp(reinterpret_cast<const void*>(ExeBase() + kTreasureRow), kTreasureRowBytes, sizeof(kTreasureRowBytes)) == 0 &&
            std::memcmp(reinterpret_cast<const void*>(ExeBase() + kTreasureGot), kTreasureGotBytes, sizeof(kTreasureGotBytes)) == 0 &&
            std::memcmp(reinterpret_cast<const void*>(ExeBase() + kTreasureSpawn), kTreasureSpawnBytes, sizeof(kTreasureSpawnBytes)) == 0) {
            g_treasureGot = reinterpret_cast<decltype(g_treasureGot)>(ExeBase() + kTreasureGot);
            g_treasureSpawn = reinterpret_cast<decltype(g_treasureSpawn)>(ExeBase() + kTreasureSpawn);
            g_treasureRow = reinterpret_cast<decltype(g_treasureRow)>(ExeBase() + kTreasureRow);  // last: SpawnTreasure tests this one
        }
        Log("gummi flight: their kills' treasure %s (forced failure case %d)", g_treasureRow ? "shared" : "off (a check failed): orbs only", TreasureFail());
        if (std::memcmp(reinterpret_cast<const void*>(ExeBase() + kScriptRoll), kScriptRollBytes, sizeof(kScriptRollBytes)) == 0)
            g_scriptRandom = reinterpret_cast<std::uint32_t*>(ExeBase() + kScriptRandom);
    }
    // The other player's ships, all or none: the free first (a made extra ship is always let go), the maker last.
    if (g_on && ShipTest() && g_realShipStats && g_realFriendMatrix && g_realFillBlueprints && g_newPlayerState && g_loadBlueprint &&
        std::memcmp(reinterpret_cast<const void*>(ExeBase() + kBuildParts), kBuildPartsBytes, sizeof(kBuildPartsBytes)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(ExeBase() + kGummiAlloc), kGummiAllocBytes, sizeof(kGummiAllocBytes)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(ExeBase() + kFriendNew), kFriendNewBytes, sizeof(kFriendNewBytes)) == 0) {
        g_buildParts = reinterpret_cast<decltype(g_buildParts)>(ExeBase() + kBuildParts);
        g_gummiAlloc = reinterpret_cast<decltype(g_gummiAlloc)>(ExeBase() + kGummiAlloc);
        g_friendNew = reinterpret_cast<decltype(g_friendNew)>(ExeBase() + kFriendNew);
        const bool made = HookFunction(kFriendFree, kFriendFreeBytes, sizeof(kFriendFreeBytes), reinterpret_cast<void*>(HookFriendFree),
                                       reinterpret_cast<void**>(&g_realFriendFree), "Gummi flight friend free") &&
                          HookFunction(kPartPlace, kPartPlaceBytes, sizeof(kPartPlaceBytes), reinterpret_cast<void*>(HookPartPlace),
                                       reinterpret_cast<void**>(&g_realPartPlace), "Gummi flight part place") &&
                          HookFunction(kShipsMade, kShipsMadeBytes, sizeof(kShipsMadeBytes), reinterpret_cast<void*>(HookShipsMade),
                                       reinterpret_cast<void**>(&g_realShipsMade), "Gummi flight ships made");
        Log("gummi flight: the other player's ships %s (forced failure case %d)", made ? "on" : "off (a hook failed): not shown", ExtraFail());
        // Their guns (TODO 5.2e) need the ships; without this hook they fire their lasers only.
        const bool guns = made && HookFunction(kShipGuns, kShipGunsBytes, sizeof(kShipGunsBytes), reinterpret_cast<void*>(HookShipGuns),
                                               reinterpret_cast<void**>(&g_realShipGuns), "Gummi flight ship guns");
        Log("gummi flight: the other player's guns %s", guns ? "on" : "off");
    }
    Log("gummi flight: %s", g_on ? "on: both players' flights start, pause and end together" : "off (a hook failed)");
}

// TODO 5.2g: the treasure this save took in the flight that just ended (carriers' items and the clear's rewards), by row bit
// and item, so both games' logs can be compared.
// At each flight's tips (a Retry's too: it doesn't fill the blueprints again, F1355): what this save has, this mission's
// treasure rows, and no treasure spawned yet. The table is read only while its owner pointer still holds it.
void TreasureStart() {
    g_spawnedCount = g_missionRowCount = 0;
    g_treasureStartReady = true;
    for (int w = 0; w < kTreasureWords; ++w) g_treasureStartReady &= ReadAny(ExeBase() + kTreasureBits + w * sizeof(std::uint32_t), &g_treasureStart[w]);
    std::int32_t route = 0, mission = 0, rows = 0;
    std::uintptr_t table = 0, owner = 0;
    if (!GummiMenuRouteMission(&route, &mission) || !ReadAny(ExeBase() + kTreasureTable, &table) || !ReadAny(ExeBase() + kTreasureOwner, &owner) ||
        !table || table != owner || !ReadAny(table + 4, &rows) || rows <= 0 || rows > kMaxTreasureRows)
        return;
    for (std::int32_t r = 0; r < rows && g_missionRowCount < kMaxSpawned; ++r) {
        const std::uintptr_t row = table + kTreasureRows + r * kRowBytes;
        std::uint32_t where = 0;
        MissionRow m {};
        if (!ReadAny(row + kRowWhere, &where) || !ReadAny(row, &m.bit) || !ReadAny(row + kRowItem, &m.item)) return;
        if ((where & 0xFF) != static_cast<std::uint32_t>(route) || (where >> 8 & 0xFF) != static_cast<std::uint32_t>(mission)) continue;
        m.carrier = static_cast<std::uint8_t>(where >> 16);
        g_missionRows[g_missionRowCount++] = m;
    }
}

void LogTreasureTaken() {
    g_treasureStartReady = false;
    char text[kMaxTreasureLogs * 24 + 1] = {};
    int count = 0, used = 0;
    for (int w = 0; w < kTreasureWords; ++w) {
        std::uint32_t now = 0;
        if (!ReadAny(ExeBase() + kTreasureBits + w * sizeof(std::uint32_t), &now)) return;
        for (std::uint32_t got = now & ~g_treasureStart[w]; got; got &= got - 1) {
            const std::uint32_t bit = w * 32 + static_cast<std::uint32_t>(std::countr_zero(got));
            const MissionRow* const m = std::find_if(g_missionRows, g_missionRows + g_missionRowCount, [bit](const MissionRow& r) { return r.bit == bit; });
            const bool known = m != g_missionRows + g_missionRowCount;
            if (count++ < kMaxTreasureLogs)
                used += std::snprintf(text + used, sizeof(text) - used, " %u/%X/%u", bit, known ? m->item : 0u, known ? m->carrier : 0u);
        }
    }
    Log("gummi flight: treasure this flight: %d new (bit/item/carrier:%s; this mission's rows %d)", count, count ? text : " none", g_missionRowCount);
}

bool GummiFlightFlying() {
    const std::uintptr_t ship = Ship();
    return ship && ShipState(ship) == kFlyingState;
}

void GummiFlightFrame() {
    GodFrame();
    if (!g_on) return;
    TestLateHits();
    ShipFrame();
    const Phase now = Mine();
    SharedFrame(now);
    if (g_volleyFrames > 0) --g_volleyFrames;
    if (now == kTips && !AtStart(g_mine) && ShipTest() && GummiMenuLinked())
        *reinterpret_cast<float*>(ExeBase() + kPlaceAcrossRail) = AvatarLinkIsHost() ? -kStartApart : kStartApart;
    if (ShipOut(now) && ShipTest() && GummiMenuLinked()) {
        static bool told = false;  // the extra ships' blueprint swap needs the game's reads on this thread (HookPartPlace logs its own)
        if (!told && (told = true)) Log("gummi flight: flight frames on thread %lu", GetCurrentThreadId());
        SendPose(Ship());
        SendGauge(Ship());
    }
    if (now != g_mine) {
        Log("gummi flight: we are %s (the other player: %s)", kPhaseName[now], kPhaseName[g_peer]);
        g_note = nullptr;
        if ((now == kOutside || now == kTips) && g_mine != kOutside && g_treasureStartReady) LogTreasureTaken();
    }
    if (now == kOutside && g_mine != kOutside) ForgetFlight();  // any other way out of a flight
    if (now == kTips && !AtStart(g_mine)) TreasureStart();
    if (!AtStart(now)) {
        g_tipsPressed = false;
        g_tipsFrames = 0;
    }
    if (now != kAtList) g_pick = -1;
    if (!InPause(now)) {
        g_held = kHeldNone;
    } else {
        if (!InPause(g_mine)) g_peerSeenPaused = false, g_pauseFrames = 0;  // our pause just opened
        ++g_pauseFrames;
        if (InPause(g_peer)) g_peerSeenPaused = true;
    }
    if (now == kAtList && PauseSyncOpenMenu() == kMenuResults) {
        StorySyncNoteGummiClear(GummiMenuRecord());  // kCleared is sent once, and a Host outside its flight drops it
        if (!g_clearSent && GummiMenuLinked()) {
            g_clearSent = true;
            Send(kCleared, 0);
        }
    }
    if (g_peerCleared && now == kAtList) {  // not before: our own tally, if any, still tells its player what it opened
        g_peerCleared = false;
        GummiMenuCountClear(GummiMenuRecord());
    }
    if (g_quit && now == kFlying) {
        g_quit = false;
        *reinterpret_cast<std::uint32_t*>(Ship() + kShipFlags) |= kGoingDown;
    }
    if (now == kTips || now == kOutside) g_restart = g_quit = g_clearSent = g_peerCleared = false;
    if (AtStart(now)) g_restart = false;  // told while we still count in: we are at the start already (TODO 5.67)
    ++g_frame;  // every frame, linked or not: an enemy's last step is told by it
    if (!GummiMenuLinked()) g_peer = kOutside;
    else if (now != g_mine || g_frame % kStatusEvery == 0) Send(kStatus, now);
    g_mine = now;
}

bool GummiFlightPeerOut() { return ShipOut(g_peer) || InPause(g_peer); }

void GummiFlightOnPeerRestart() { g_shipSentValid = false; }  // ShipFrame sends it again

void GummiFlightOnPacket(const char* buf, int n) {
    if (g_on && n == static_cast<int>(sizeof(ShipPacket))) {
        OnShipPacket(buf);
        return;
    }
    if (g_on && n == static_cast<int>(sizeof(PosePacket))) {
        OnPosePacket(buf);
        return;
    }
    if (g_on && n == static_cast<int>(sizeof(KillPacket))) {
        OnKillPacket(buf);
        return;
    }
    if (g_on && n == static_cast<int>(sizeof(ScorePacket))) {
        OnScorePacket(buf);
        return;
    }
    if (g_on && n == static_cast<int>(sizeof(GaugePacket))) {
        OnGaugePacket(buf);
        return;
    }
    if (g_on && n == static_cast<int>(sizeof(VolleyPacket))) {
        OnVolleyPacket(buf);
        return;
    }
    if (g_on && n == static_cast<int>(sizeof(HitPacket))) {
        OnHitPacket(buf);
        return;
    }
    if (g_on && n == static_cast<int>(sizeof(StrongPacket))) {
        OnStrongPacket(buf);
        return;
    }
    if (!g_on || n != static_cast<int>(sizeof(Packet))) return;
    Packet p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.magic != kMagic || p.version != kVersion || p.build != AvatarLinkBuild()) return;
    if (p.kind == kStatus) {
        if (p.arg >= kPhaseCount) return;
        if (p.arg != g_peer) Log("gummi flight: the other player is %s", kPhaseName[p.arg]);
        g_peer = p.arg;
    } else if (p.kind == kPick && !AvatarLinkIsHost() && p.arg <= kLastListItem && Mine() == kAtList) {
        Log("gummi flight: the Host picked item %d", p.arg);
        g_pick = p.arg;
    } else if (p.kind == kRestart && Mine() != kOutside) {
        Log("gummi flight: the other player's Retry restarts us");
        g_restart = true;
    } else if (p.kind == kCleared && Mine() != kOutside) {
        Log("gummi flight: the other player cleared the mission");
        g_peerCleared = true;
    }
}

}  // namespace kh2coop
