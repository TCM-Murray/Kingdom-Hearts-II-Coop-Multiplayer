// The host's story progress counts in the friend's game (TODO 5.1; your picks 2026-10-25, DECISIONS 'Story,
// cutscenes, rooms': the core areas and the ones the progress script also writes, a byte copy at room loads, an
// exact copy of the host, a chest the host opens is opened and its item given in the friend's game; Q2 / TODO 4.6,
// asked again 2026-10-25: the friend's chests the same way in the host's game).
//
// The save in memory (exe+0x9A98B0, "KH2J") holds the story in these areas (VERIFIED_OFFSETS section 3 and L133):
//   +0x10..0x1C90   each room's programs (map, btl, evt), which the room load picks from
//   +0x1C90..0x1EF0 story flags, 0x20 bytes per world
//   +0x1EF0..0x22F8 bits, then u16 pairs, that the flags' scripts write (00progress.bin ops 2-5): a room's pair shuts it
//   +0x22F8..0x2390 rooms visited, 8 bytes per world
//   +0x2390..0x23AC bits of ops 8/9
//   +0x23AC..0x23E0 chests opened, one bit each
//   +0x23EC..0x23FF a byte per world (op 6)
//   +0x3FEC..0x4038 a 4-byte record per world (op 0xD)
//   +0x3724..0x3728 the battle-level bits (TODO 1.284, your word 2026-11-25; L2059): each room load sums the world's
//                   level from them after CommitLocation, so the friend's enemies get the host's HP and EXP
//   +0x24A0..0x24F0 Puzzle Pieces, one bit each (TODO 5.43, L2096): shared both ways, never removed (below)
//   +0x4038..0x419C the world flags (TODO 5.32, your picks 2026-11-25 and 2026-12-21): their bits, the queue of flags
//                   the World Map still has to run (+0x4058, count +0x4157: it plays their talks, e.g. Chip and
//                   Dale's), and what they wrote. +0x419C on is per save (L2092). Bits and queue go together: with
//                   the bit set, the game's own setter never queues the flag again (L2078).
// Left out: the room puzzles' save flags +0x2400 (TODO 5.32), and everything per player (characters, items, munny, EXP).
// Here:
//   host:   while in a room or in a load up to 30 s after one, compares these areas with what it sent last, every 10
//           frames. On a change it sends the whole block (9703 bytes) in 10 parts of up to 1024
//           ("KH2U", one generation number for the block), and again every 3 s, as Steam may drop a part.
//   friend: keeps the last complete block. Just before each of our room loads (CommitLocation, exe+0x152BE0, which
//           every load path calls and which reads the programs from +0x10) it writes the block over our save's
//           areas, byte for byte, without running any of the flags' scripts; logged with what differed. A chest
//           bit the host's new block has and its last one didn't, and that ours doesn't have yet: the chest's item
//           (the treasure table, L134) goes into our bag through the game's own item add, exe+0x3C3F00(item, 100,
//           0), and the bit is set at once. More than 3 new chests in one block is a different save (the host
//           loaded another one): no items then. An ability (a randomizer's chest) is learned instead: GiveItem.
//   A chest the friend opens: our hook on the chest take (exe+0x3A1B60, every chest's item and bit) tells the host
//           ("KH2U" kind 1), again every second until the host's block has the bit (30 s at most). The host, in a
//           room, gives itself the item and sets the bit unless it opened that chest too; its next block carries the
//           bit back. A chest either player opened never closes again (your pick 2026-12-24, TODO 5.34): our copy before
//           a room load keeps ours set, and one the host still lacks after all that (opened before the session, or the
//           30 s are over) goes with the pieces below until its block has it; the host gets its item too.
//   Puzzle Pieces (your picks 2026-11-25 and 2026-12-21): the copy adds the host's to ours instead of replacing them;
//           after 'Continue Playing' the host's replace ours, as another playthrough's must not reach the host's save.
//           The friend sends its pieces ("KH2U" kind 3) every second while the host's block lacks one, with the number
//           of the host's block its save was checked against; the host adds them only while that is still its block (it
//           may have loaded another save), and its next block carries them. A crown already standing stays until the
//           next load: picking it again gives nothing. Solving a picture and its reward stay each player's (L2097).
// The other player's chest in our room (your picks 2026-10-25, DECISIONS 'A chest the other player opens'): with its
//           item, our chest object of that treasure row (actor+0xC00) plays its opening motion 0x99 and loses its
//           'Open' (the chest's own steps of the game's open, exe+0x4025C0, L135), and the item goes into the game's
//           item window (exe+0x159550). The safety net, both games: 'Open' on a chest whose bit is already set (the
//           other player took it and our object missed it) only opens it: no item, no window.
// The block counts only while it is fresh (10 s): the host stopped sending at the title or in a load over 30 s.
// A different save (your picks 2026-10-25): when our save has more than 4 story flags (+0x1C90) the host's
//           lacks, it is ahead of the host's or another playthrough, and the copy would erase that story. Then the
//           copy waits and the 'different save' screen opens (link_watch.cpp): Continue Playing = the host's story
//           from the next room load, Load = the title screen. A save that is only behind the host's (a rejoin from
//           an older save) is copied over without asking. In the 66 saves of one co-op file a later save lacks at
//           most 2 of an earlier one's flags (VERIFIED_OFFSETS `save+0x1C90`). Checked every half second in a
//           room and before each room load. The host is told ("KH2U" kind 2) and shows it in its information bar
//           (exe+0x17B710, L135). Only the first check after a save load opens the screen at once; later (mid-session)
//           our save must stay ahead for 5 s (your pick 2026-10-25): at a boss's end our game set 6 flags a second
//           before the host's block had them and the screen flashed up for half a second.
// Our own game's fresh progress (TODO 5.46, F1555): a flag our game set in the last 5 s that the host's block lacks
//           means that block is from before it (both games end a fight in the same moment, the block comes after the
//           load): that room load keeps our story, the next one copies as usual.
// Gummi missions (TODO 5.47, F1558): after the areas comes a byte per mission record, cleared and open; the copy adds the
//           host's marks to ours and never removes one (gummi_menu.cpp). Score, rank and treasure stay each player's.
// What the story gives (TODO 5.56, your pick 2026-12-28: the host never waits for the friend's menu, the friend gets it
//           afterwards): a scene only the host played left its flag in our save, and no Report, Drive Form, Keyblade or
//           ally. The block ends with the host's party of each world, what it has of each story reward (kGifts) and its
//           bonuses. In a quiet room we're given the rewards whose flag we have, that the host has and we never had
//           (GiveStory), and the bonuses of the fights we missed (GiveBonus); an ally joins with the copy before a room
//           load (TakeParty). The Struggle's prize stays each player's.

#include "story_sync.hpp"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "avatar_link.hpp"
#include "common.hpp"
#include "follow.hpp"
#include "game.hpp"
#include "load_barrier.hpp"
#include "game_over.hpp"
#include "gummi_menu.hpp"
#include "link_menu.hpp"
#include "liveness.hpp"
#include "scene_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uint32_t kMagic = 0x5532484B;  // "KH2U"
constexpr std::uint16_t kVersion = 1;
constexpr std::uintptr_t kCommitLocation = 0x152BE0;
constexpr std::uint8_t kCommitLocationBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x44,
                                                 0x0F, 0xB6, 0x11, 0x4C, 0x8B, 0xC1};
using PFN_CommitLocation = void(__fastcall*)(void*);
// Treasure table (L134): pointer; u16 count at +2, rows of 0xC from +4: +2 u16 item, +4 type (0 = chest), +5 world,
// +6 room, +0xA u16 chest bit.
constexpr std::uintptr_t kTreasures = 0x2A0F7A0;
// (item, 100 = to the bag, 0): false when it didn't fit; the game may move it on into a free item slot (Hi-Potion,
// bench 2026-10-25: Sora's record +0x3A)
constexpr std::uintptr_t kItemAdd = 0x3C3F00;
constexpr std::uint8_t kItemAddBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10,
                                          0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20};
using PFN_ItemAdd = bool(__fastcall*)(std::uint32_t, std::uint32_t, std::uint8_t);
constexpr std::uint32_t kToBag = 100;
constexpr std::uint32_t kToSora = 1;         // a character id; the prologue's Roxas shares Sora's record
constexpr std::uint8_t kKeyItemType = 0x11, kMagicType = 0x12, kAbilityType = 0x13, kMapType = 0x16;  // the item row's +2
// (): the minimap shows if our room's map is owned; the game runs it at each scene's end (L2599)
constexpr std::uintptr_t kMapCheck = 0x3A5840;
constexpr std::uint8_t kMapCheckBytes[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x15, 0x0D, 0xAD,
                                           0x66, 0x02, 0x0F, 0xB6, 0x05, 0xB6, 0x17, 0x37, 0x00};
using PFN_MapCheck = void(__fastcall*)();
constexpr std::uintptr_t kMapShown = 0x2A10560;  // u8: what it writes (F1728)
constexpr std::uintptr_t kChestTake = 0x3A1B60;  // (treasure row): the item into the bag, the chest bit set
constexpr std::uint8_t kChestTakeBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
                                            0x74, 0x24, 0x18, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20};
using PFN_ChestTake = std::uint32_t(__fastcall*)(std::uintptr_t);
constexpr std::uint8_t kInfoBarBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9};
using PFN_InfoBar = void(__fastcall*)(const std::uint8_t*);
// A chest object's own open, from the reaction command 'Open' (0x20): (chest, user) (L135)
constexpr std::uintptr_t kOpenChest = 0x4025C0;
constexpr std::uint8_t kOpenChestBytes[] = {0x48, 0x83, 0xEC, 0x48, 0x80, 0xB9, 0xF8, 0x0B, 0x00, 0x00, 0x00, 0x0F, 0x57, 0xDB};
using PFN_OpenChest = void(__fastcall*)(std::uintptr_t, std::uintptr_t);
constexpr std::uint8_t kSetMotionBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x40};
using PFN_SetMotion = void(__fastcall*)(std::uintptr_t, int, float, float);
constexpr std::uintptr_t kBlend = 0x623BAC;      // float: the blend the open passes
constexpr std::uintptr_t kChestState = 0x40A500;  // (actor+0x540, 0x20, -1): the open's 'done' entry
constexpr std::uint8_t kChestStateBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x45, 0x33, 0xD2, 0x44, 0x8B, 0xDA};
using PFN_ChestState = void(__fastcall*)(std::uintptr_t, int, int);
constexpr std::uintptr_t kItemWindow = 0x159550;  // (name text, n): one box of the item window
constexpr std::uint8_t kItemWindowBytes[] = {0x4C, 0x8B, 0x05, 0x69, 0x2E, 0x96, 0x00, 0x4C, 0x8B, 0xD1};
using PFN_ItemWindow = void(__fastcall*)(std::uintptr_t, std::uint32_t);
constexpr std::uintptr_t kIconLoad = 0x3B0CC0;  // (n): loads the box's icon; a box waits until it's in (exe+0x3B0BF0)
constexpr std::uint8_t kIconLoadBytes[] = {0x83, 0xF9, 0xFF, 0x74, 0x4D, 0x53, 0x48, 0x83, 0xEC, 0x40};
using PFN_IconLoad = void(__fastcall*)(std::uint32_t);
constexpr std::uint8_t kItemRecordBytes[] = {0x48, 0x8B, 0x15, 0xC9, 0x19, 0x64, 0x02, 0x45, 0x33, 0xC0};
using PFN_ItemRecord = std::uintptr_t(__fastcall*)(std::uint32_t);
using PFN_Message = std::uintptr_t(__fastcall*)(std::uint32_t);
// (class, crown): every frame for a standing Puzzle Piece crown; with our Sora at it, the pickup (from exe+0x41ADD6 on).
constexpr std::uintptr_t kCrownUpdate = 0x41AD30;
constexpr std::uint8_t kCrownUpdateBytes[] = {0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x8B, 0x35};
using PFN_CrownUpdate = void(__fastcall*)(std::uintptr_t, std::uintptr_t);
constexpr std::uintptr_t kInfoLine = 0x1595D0;    // (text): a line into the item window's queue
constexpr std::uintptr_t kEffectFade = 0x2BE6A0;  // (effect, frames): ends it
constexpr std::uintptr_t kCrownShine = 0xBF8, kCrownPiece = 0xC00;  // effect*; row*: u8 picture, u8 piece, u16 message
constexpr std::uintptr_t kChestRow = 0xC00, kChestFlags = 0x120, kChestStateList = 0x540;
constexpr std::uint32_t kChestOpened = 0x20;
constexpr int kMotionOpening = 0x99;

// Which event rewards (treasure rows of type 1) a story flag means you have, from the game's room scripts.
struct Gift {
    std::uint16_t flag, row;
};
constexpr Gift kGifts[] = {
#include "story_gifts.inc"
};
constexpr int kGiftCount = sizeof(kGifts) / sizeof(kGifts[0]);
// Save bits by the item row's +0x12 (Ghidra; each flag of kGifts had its item's bit in 263 of our saves): items the game
// only marks as owned (row +3 bit 0), and whether any other item was ever ours. The bonuses given, by id (L2597).
constexpr std::uint32_t kOwnedMarks = 0x36C0, kEverOurs = 0x3D88, kItemBits = 0x140, kBonusBits = 0x3704;
constexpr std::uintptr_t kBonusTable = 0x2AE58F8;  // ptr: s32 count at +4, rows of 0x10 from +8: u8 id, .., u16 items at +8, +0xA
// (id): a fight's or mission's bonus (HP, magic, abilities) with its GET BONUS window, once per id. An id without a row in
// the table would read address 0.
constexpr std::uintptr_t kGiveBonus = 0x3EDCA0;
constexpr std::uint8_t kGiveBonusBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x48, 0x83, 0xEC,
                                            0x20, 0x4C, 0x8B, 0x05, 0x47, 0x7C, 0x6F, 0x02};
using PFN_GiveBonus = void(__fastcall*)(std::uint32_t);
constexpr std::uint32_t kPartySize = 4 * 0x13;     // game::kPartyEntry's 4 bytes, for every world
constexpr std::uint8_t kNoMember = 0x12;

struct Area {
    std::uint32_t offset, size;
    const char* name;
};
constexpr Area kAreas[] = {
    {0x10, 0x1C80, "room programs"},     {0x1C90, 0x260, "story flags"},  {0x1EF0, 0x408, "script bits and pairs"},
    {0x22F8, 0x98, "rooms visited"},     {0x2390, 0x1C, "script bits"},   {0x23AC, 0x34, "chests"},
    {0x23EC, 0x13, "world bytes"},       {0x3FEC, 0x4C, "world records"}, {0x3724, 4, "battle levels"},
    {0x24A0, 0x50, "puzzle pieces"},     {0x4038, 0x164, "world flags"},
};
constexpr int kAreaCount = sizeof(kAreas) / sizeof(kAreas[0]);
constexpr std::uint32_t kChestsOffset = 0x23AC, kChestsSize = 0x34;
constexpr std::uint32_t kPiecesOffset = 0x24A0, kPiecesSize = 0x50;
constexpr std::uint32_t kRecordsOffset = 0x3FEC;
constexpr std::uint32_t kWorldOffset = 0x4038, kQueue = 0x20, kQueueMax = 0xFF, kQueueCount = 0x11F;  // from kWorldOffset
constexpr std::uintptr_t kWorldTable = 0x2A24F48;  // ptr: s32 count at +4, rows of 0x10 from +8, u8 flag id at +0 (L2081)
constexpr std::uint32_t kHudRow = 0x161;           // from kWorldOffset: save+0x4199, the HUD parts' row (0 = none)
constexpr std::uintptr_t kHudTable = 0x2AE5B58;    // ptr: s32 count at +4, rows of 0x18 from +8, s32 id at +0
constexpr std::uint32_t kFlagsOffset = 0x1C90, kFlagsSize = 0x260, kWorldFlags = 0x20;

constexpr std::uint32_t AreasSize() {
    std::uint32_t n = 0;
    for (const Area& a : kAreas) n += a.size;
    return n;
}
constexpr std::uint32_t kGummiInBlock = AreasSize();  // the Gummi marks, after the areas
constexpr std::uint32_t kPartyInBlock = kGummiInBlock + kGummiRecords;  // from here on only looked at, never copied whole
constexpr std::uint32_t kGiftsInBlock = kPartyInBlock + kPartySize;     // a byte per kGifts row: what the host has of it
constexpr std::uint32_t kBonusInBlock = kGiftsInBlock + kGiftCount, kBonusSize = 0x20;  // the host's kBonusBits
constexpr std::uint32_t kBlockSize = kBonusInBlock + kBonusSize;
constexpr std::uint32_t kPartSize = 1024;
constexpr std::uint32_t kParts = (kBlockSize + kPartSize - 1) / kPartSize;
static_assert(kParts <= 32, "one bit per part");

constexpr int kCompareFrames = 10, kResendFrames = 180;
constexpr ULONGLONG kFreshMs = 10000;
constexpr ULONGLONG kLoadSendMs = 30000;  // host: sends on through a load this long (a barrier hold is 15 s at most)
constexpr int kMaxNewChests = 3;
constexpr int kChestResendFrames = 60;
constexpr ULONGLONG kChestGiveUpMs = 30000;
constexpr int kExtraFlags = 4;  // more of our story flags than this that the host's lacks: a different save
constexpr ULONGLONG kAheadMs = 5000;  // mid-session, ahead this long before the screen opens
constexpr int kCheckFrames = 30;
constexpr int kNoteResendFrames = 60, kNoteSendFrames = 300;
constexpr ULONGLONG kPartyWaitMs = 25000;  // the oldest block we copy (kFreshMs) and the longest load barrier hold (15 s)
// shortcut: 2 s guessed for a scene that follows another without a load to have started. Real state: the game's own jump
// request. Upgrade if a log shows a story reward given twice.
constexpr std::uint64_t kSettledFrames = 120;

#pragma pack(push, 1)
struct Header {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint8_t kind;  // 0 a part of the host's block, 1 a chest the friend opened (ChestPacket)
    std::uint32_t generation;
    std::uint16_t part, parts, offset, size;
};
struct ChestPacket {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint8_t kind;
    std::uint16_t bit;
};
struct NotePacket {  // kind 2: the friend's save check, for the host's information bar
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint8_t kind;
    std::uint8_t seq;    // one per change
    std::uint8_t state;  // 0 no longer differs, 1 differs (the screen is up), 2 Continue Playing, 3 Load
    std::uint16_t ours, theirs;  // story flags only the friend's save / only the host's has
};
struct PiecesPacket {  // kind 3: the friend's Puzzle Pieces, and its chests and Gummi mission the host lacks
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint8_t kind;
    std::uint32_t generation;  // the host's block our save was checked against
    std::uint8_t bits[kPiecesSize];
    std::uint8_t chests[kChestsSize];
    std::uint8_t gummi;  // a Gummi mission our game cleared: its record + 1, 0 = none
};
struct Packet {
    Header h;
    std::uint8_t data[kPartSize];
};
#pragma pack(pop)

bool g_on = false, g_host = false;
PFN_CommitLocation g_commit = nullptr;
PFN_ItemAdd g_itemAdd = nullptr;
PFN_ChestTake g_chestTake = nullptr;
PFN_InfoBar g_infoBar = nullptr;
PFN_CrownUpdate g_crownUpdate = nullptr;
PFN_OpenChest g_openChest = nullptr;
PFN_SetMotion g_setMotion = nullptr;
PFN_ChestState g_chestState = nullptr;
PFN_ItemWindow g_itemWindow = nullptr;
PFN_IconLoad g_iconLoad = nullptr;
PFN_ItemRecord g_itemRecord = nullptr;
PFN_MapCheck g_mapCheck = nullptr;
PFN_GiveBonus g_giveBonus = nullptr;
PFN_Message g_message = nullptr;
std::uint64_t g_frame = 0;

bool MayGive();
void GiveLate();
int Held(std::uint16_t item, bool gone);
void GiftItems(std::uint16_t (&items)[kGiftCount]);

// Host.
std::uint8_t g_sent[kBlockSize];
bool g_sentValid = false;
std::uint32_t g_generation = GetTickCount();  // not from 1: a restarted host's first block looked like one the friend had
std::uint64_t g_lastSendFrame = 0;
int g_changeLogs = 0;
std::uint16_t g_friendChests[16];  // chests the friend opened, given here once we're in a room
int g_friendChestCount = 0;
PiecesPacket g_friendPieces {};    // the friend's last pieces, taken in HostFrame
bool g_friendPiecesNew = false;
bool g_noteSeen = false;
std::uint8_t g_noteSeq = 0;  // the friend's last note
int g_noteShow = -1;         // its state, to show once we're in a room

// Friend.
std::uint8_t g_parts[kBlockSize];  // the generation being put together
std::uint32_t g_partsGeneration = 0, g_partsHave = 0;
std::uint8_t g_hostBlock[kBlockSize];  // the last complete block
bool g_haveHost = false;
std::uint32_t g_hostGeneration = 0;
ULONGLONG g_hostAt = 0;
std::uint8_t g_lastChests[kChestsSize];  // the chests of the host's block before
bool g_lastChestsValid = false;
std::uint16_t g_owed[16];  // chest bits whose item we still give, once in a room (our own bit wasn't set when the
                           // block came; a room load's copy may set it before)
int g_owedCount = 0;
std::uint8_t g_late[kChestsSize];  // chests the host's save had open and ours didn't when its story was copied over ours:
bool g_lateAny = false;            // opened while we weren't there, or lost with our unsaved game; items still to give
std::uint32_t g_copies = 0, g_given = 0;
struct Mine {
    std::uint16_t bit;
    ULONGLONG at;
};
Mine g_mine[16];  // chests we opened that the host's block doesn't have yet
int g_mineCount = 0;
bool g_differs = false;   // our save has story the host's lacks: the copy waits for the player's pick
bool g_accepted = false;  // Continue Playing picked: the next copy goes ahead anyway
bool g_checkedSinceLoad = false;  // a check since this save's load (or our start): later ones are mid-session
ULONGLONG g_aheadSince = 0;       // mid-session, our save went ahead then: the screen waits kAheadMs
std::uint8_t g_acceptedFlags[kFlagsSize];  // our story flags at that pick: another save loaded since doesn't count
bool g_leftToLoad = false;  // Load picked: no check until the next room load (the other save's first)
NotePacket g_note {};     // our last note, resent for a while
std::uint64_t g_noteUntil = 0;

std::uint8_t g_flagsSeen[kFlagsSize];  // our story flags at the last look
bool g_flagsSeenValid = false;
std::uint8_t g_gained[kFlagsSize];  // those our own game set since; they count for kAheadMs after the last one
ULONGLONG g_gainedAt = 0;
ULONGLONG g_partyAt = 0;   // our own game last changed who is in a world's party
bool g_storyDue = false;   // a room load or a new host's block: GiveStory looks again

std::uintptr_t Save() { return ExeBase() + game::kSave; }

bool SaveReady() { return std::memcmp(reinterpret_cast<const void*>(Save()), "KH2J", 4) == 0; }

bool InRoom() {
    std::uintptr_t now = ExeBase() + game::kNow;
    return ReadAt<std::uint8_t>(ExeBase() + game::kInField) != 0 && ReadAt<std::uint8_t>(now) < 0x13 && SaveReady();
}

// The block's place of an area.
std::uint32_t InBlock(std::uint32_t offset) {
    std::uint32_t at = 0;
    for (const Area& a : kAreas) {
        if (a.offset == offset) return at;
        at += a.size;
    }
    return 0;
}

std::uint32_t ChestsInBlock() { return InBlock(kChestsOffset); }

bool HostPastVersion(std::uint8_t world, std::uint8_t room) {
    if (!g_on || g_host || !g_haveHost || world >= 0x13 || room >= 0x40) return false;
    const std::uint32_t at = 0x180u * world + 6u * room + 4;  // map, btl, evt programs of each room
    return std::memcmp(g_hostBlock + InBlock(kAreas[0].offset) + at, reinterpret_cast<const void*>(Save() + kAreas[0].offset + at), 2) != 0;
}

std::uint8_t* Party() {
    return reinterpret_cast<std::uint8_t*(__fastcall*)(int)>(ExeBase() + game::kPartyEntry)(0);
}

void Gather(std::uint8_t* out) {
    std::uint32_t at = 0;
    for (const Area& a : kAreas) {
        std::memcpy(out + at, reinterpret_cast<const void*>(Save() + a.offset), a.size);
        at += a.size;
    }
    GummiMenuMarks(out + kGummiInBlock);
    std::memcpy(out + kPartyInBlock, Party(), kPartySize);
    std::uint16_t items[kGiftCount];
    GiftItems(items);
    for (int i = 0; i < kGiftCount; ++i) {
        const int held = items[i] ? Held(items[i], true) : 0;
        out[kGiftsInBlock + i] = static_cast<std::uint8_t>(held > 0 ? held : 0);
    }
    std::memcpy(out + kBonusInBlock, reinterpret_cast<const void*>(Save() + kBonusBits), kBonusSize);
}

// Bytes that differ between two blocks, per area; returns the total.
std::uint32_t Differ(const std::uint8_t* x, const std::uint8_t* y, std::uint32_t (&perArea)[kAreaCount]) {
    std::uint32_t at = 0, total = 0;
    for (int i = 0; i < kAreaCount; ++i) {
        perArea[i] = 0;
        for (std::uint32_t k = 0; k < kAreas[i].size; ++k)
            if (x[at + k] != y[at + k]) ++perArea[i];
        total += perArea[i];
        at += kAreas[i].size;
    }
    return total;
}

void DifferText(const std::uint32_t (&perArea)[kAreaCount], char* out, int size) {
    int n = 0;
    out[0] = 0;
    for (int i = 0; i < kAreaCount && n < size; ++i) {
        if (!perArea[i]) continue;
        int w = std::snprintf(out + n, size - n, "%s%s %u", n ? ", " : "", kAreas[i].name, perArea[i]);
        if (w < 0) break;
        n += w;
    }
    if (!n) std::snprintf(out, size, "nothing");
}

void SendBlock() {
    Packet p {};
    p.h.magic = kMagic;
    p.h.version = kVersion;
    p.h.build = AvatarLinkBuild();
    p.h.generation = g_generation;
    p.h.parts = static_cast<std::uint16_t>(kParts);
    for (std::uint32_t i = 0; i < kParts; ++i) {
        std::uint32_t offset = i * kPartSize, size = kBlockSize - offset < kPartSize ? kBlockSize - offset : kPartSize;
        p.h.part = static_cast<std::uint16_t>(i);
        p.h.offset = static_cast<std::uint16_t>(offset);
        p.h.size = static_cast<std::uint16_t>(size);
        std::memcpy(p.data, g_sent + offset, size);
        AvatarLinkSendRaw(&p, static_cast<int>(sizeof(Header) + size));
    }
    g_lastSendFrame = g_frame;
}

// Host: in a room, or in a load up to kLoadSendMs after one: the load barrier may hold ours up to 15 s for the
// friend's cutscene (load_barrier.cpp), and the friend's own load then needs a fresh block (session 87, TODO 1.284).
// Bounded in time: nothing here tells a load from the title (after a soft reset its world byte isn't 0xFF, logs).
ULONGLONG g_roomAt = 0;  // our last frame in a room
bool HostSends() {
    if (InRoom()) {
        g_roomAt = GetTickCount64();
        return true;
    }
    return g_roomAt && GetTickCount64() - g_roomAt < kLoadSendMs && SaveReady() &&
           ReadAt<std::uint8_t>(ExeBase() + game::kInField) == 0;
}

int Bits(std::uint32_t b) {
    int n = 0;
    for (; b; b &= b - 1) ++n;
    return n;
}

// Host: the friend's pieces and chests into our save. Only right after the compare below, so g_generation is the save we
// have now. Nothing waits here for later: the friend sends again, and by then we may have loaded another save.
void TakeFriendPieces() {
    g_friendPiecesNew = false;
    if (g_friendPieces.generation != g_generation || !MayGive()) return;  // the friend sends again
    std::uint8_t* ours = reinterpret_cast<std::uint8_t*>(Save() + kPiecesOffset);
    int added = 0;
    for (std::uint32_t i = 0; i < kPiecesSize; ++i) {
        added += Bits(g_friendPieces.bits[i] & ~ours[i] & 0xFFu);
        ours[i] |= g_friendPieces.bits[i];
    }
    if (added) Log("story sync: %d puzzle piece(s) of the friend's added to our save", added);
    if (const int gummi = g_friendPieces.gummi; gummi && gummi <= kGummiRecords) {
        std::uint8_t marks[kGummiRecords];
        GummiMenuMarks(marks);
        if (!(marks[gummi - 1] & 1)) GummiMenuCountClear(gummi - 1);
    }
    const auto* chests = reinterpret_cast<const std::uint8_t*>(Save() + kChestsOffset);
    g_lateAny = false;
    for (std::uint32_t i = 0; i < kChestsSize; ++i) {
        g_late[i] = static_cast<std::uint8_t>(g_friendPieces.chests[i] & ~chests[i]);
        g_lateAny |= g_late[i] != 0;
    }
    GiveLate();
}

void HostFrame() {
    if (!HostSends()) return;
    if (g_sentValid && g_frame % kCompareFrames != 0 && g_frame - g_lastSendFrame < kResendFrames) return;
    static std::uint8_t now[kBlockSize];
    Gather(now);
    if (g_sentValid && !InRoom()) {  // at the title the game's save is blank: never the friend's story
        const std::uint32_t at = InBlock(kFlagsOffset);
        int lost = 0, left = 0;
        for (std::uint32_t i = 0; i < kFlagsSize; ++i) {
            lost += Bits(g_sent[at + i] & ~now[at + i] & 0xFFu);
            left += Bits(now[at + i]);
        }
        if (lost > kExtraFlags && left < lost) {  // a Continue's older save keeps most of them
            Log("story sync: %d story flags fewer than in our last block, outside a room: nothing sent until we're in one", lost);
            g_roomAt = 0;
            return;
        }
    }
    if (!g_sentValid || std::memcmp(now, g_sent, kBlockSize) != 0) {
        std::uint32_t perArea[kAreaCount];
        std::uint32_t total = g_sentValid ? Differ(g_sent, now, perArea) : kBlockSize;
        std::memcpy(g_sent, now, kBlockSize);
        ++g_generation;
        if (g_changeLogs < 200) {
            ++g_changeLogs;
            char text[200];
            if (g_sentValid && !total) std::snprintf(text, sizeof(text), "only our party, bonuses or story rewards");
            else if (g_sentValid) DifferText(perArea, text, sizeof(text));
            else std::snprintf(text, sizeof(text), "the first block");
            std::uintptr_t at = ExeBase() + game::kNow;
            Log("story sync: our story changed in %02X/%02X (%u bytes: %s); sent as block %u", ReadAt<std::uint8_t>(at),
                ReadAt<std::uint8_t>(at + 1), total, text, g_generation);
        }
        g_sentValid = true;
        SendBlock();
    } else if (g_frame - g_lastSendFrame >= kResendFrames) {
        SendBlock();
    }
    if (g_friendPiecesNew) TakeFriendPieces();
}

// The treasure row with this chest bit, or 0; *unreadable tells a table we couldn't read from a chest with no row.
std::uintptr_t ChestRow(std::uint16_t bit, bool* unreadable = nullptr) {
    std::uintptr_t table = ReadAt<std::uintptr_t>(ExeBase() + kTreasures);
    if (!table) return 0;
    std::uint16_t count = 0;
    bool read = ReadAny(table + 2, &count);
    for (std::uint16_t i = 0; read && count <= 4000 && i < count; ++i) {
        std::uintptr_t row = table + 4 + 0xC * static_cast<std::uintptr_t>(i);
        std::uint8_t type = 0;
        std::uint16_t rowBit = 0;
        read = ReadAny(row + 4, &type) && ReadAny(row + 0xA, &rowBit);
        if (read && type == 0 && rowBit == bit) return row;
    }
    if (unreadable) *unreadable = !read;
    return 0;
}

bool OurChest(std::uint16_t bit) {
    return (ReadAt<std::uint8_t>(Save() + kChestsOffset + bit / 8) >> (bit % 8)) & 1;
}

void MarkChest(std::uint16_t bit) {
    std::uint8_t* b = reinterpret_cast<std::uint8_t*>(Save() + kChestsOffset + bit / 8);
    *b = static_cast<std::uint8_t>(*b | 1 << (bit % 8));
}

std::uintptr_t Decode(std::uint32_t handle) {
    return reinterpret_cast<std::uintptr_t(__fastcall*)(std::uint32_t)>(ExeBase() + game::kDecodeHandle)(handle);
}

// Our chest object of this treasure row in the room we're in, or 0.
std::uintptr_t ChestActor(std::uintptr_t row) {
    std::uintptr_t now = ExeBase() + game::kNow;
    if (!row || ReadAt<std::uint8_t>(row + 5) != ReadAt<std::uint8_t>(now) ||
        ReadAt<std::uint8_t>(row + 6) != ReadAt<std::uint8_t>(now + 1))
        return 0;
    std::uintptr_t a = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    for (int n = 0; a && n < 512; ++n, a = Decode(ReadAt<std::uint32_t>(a + game::kNextActor)))
        if (ReadAt<std::uintptr_t>(a + kChestRow) == row) return a;
    return 0;
}

// The chest's own steps of the game's open: its opening motion, 'Open' gone. False when it was open already.
bool PlayOpening(std::uintptr_t chest) {
    std::uint32_t flags = 0;
    if (!g_setMotion || !g_chestState || !ReadAny(chest + kChestFlags, &flags) || (flags & kChestOpened)) return false;
    g_setMotion(chest + 0x158, kMotionOpening, ReadAt<float>(ExeBase() + kBlend), 0.0f);
    g_chestState(chest + kChestStateList, 0x20, -1);
    *reinterpret_cast<std::uint32_t*>(chest + kChestFlags) |= kChestOpened;
    return true;
}

// The item's box in the game's item window, as a chest of ours shows it.
bool ShowItem(std::uint16_t item) {
    if (!g_itemWindow || !g_iconLoad || !g_itemRecord || !g_message) return false;
    std::uintptr_t rec = g_itemRecord(item);
    if (!rec) return false;
    std::uint16_t message = 0, icon = 0;
    if (!ReadAny(rec + 8, &message) || !ReadAny(rec + 0x14, &icon)) return false;
    std::uintptr_t name = g_message(message);
    if (!name) return false;
    g_iconLoad(icon);  // as the game's chest take does
    g_itemWindow(name, icon);
    return true;
}

// The item row's type; 0 without a row.
std::uint8_t ItemType(std::uint16_t item) {
    const std::uintptr_t rec = g_itemRecord ? g_itemRecord(item) : 0;
    std::uint8_t type = 0;
    return rec && ReadAny(rec + 2, &type) ? type : 0;
}

// Only a randomizer or another mod puts an ability in a chest (TODO 1.488).
bool IsAbility(std::uint16_t item) { return ItemType(item) == kAbilityType; }

// A chest's item to us. The item add teaches an ability, unequipped, only with a character as its owner, as the chest take
// calls it; to the bag it would count as a Potion (F1710). Anything else goes to the bag. It reads the item's row unchecked,
// so an item without one (a broken mod's chest) isn't given. In a room only (MayGive): the map check reads the room's row.
bool GiveItem(std::uint16_t item) {
    if (!g_itemAdd || (g_itemRecord && !g_itemRecord(item))) return false;
    if (!g_itemAdd(item, IsAbility(item) ? kToSora : kToBag, 0)) return false;
    if (g_mapCheck && ItemType(item) == kMapType) {
        g_mapCheck();  // a chest's scene does it at its end; without one the minimap came with the next room (TODO 1.491)
        Log("story sync: map 0x%X is ours: the minimap %s here", item, ReadExe<std::uint8_t>(kMapShown) ? "shows" : "stays off");
    }
    return true;
}

// A chest the other player opened: its item into our bag, its bit set; in our room, our chest object opens too.
void GiveChest(std::uint16_t bit, const char* who) {
    bool unreadable = false;
    std::uintptr_t row = ChestRow(bit, &unreadable);
    std::uint16_t item = 0;
    if (unreadable || (row && !ReadAny(row + 2, &item))) {
        Log("story sync: %s opened chest %u, but our treasure table can't be read: neither given nor marked", who, bit);
        return;
    }
    if (!row) {
        Log("story sync: %s opened chest %u, which has no treasure row here: only marked", who, bit);
    } else {
        bool added = GiveItem(item);
        if (added) ++g_given;
        bool shown = added && ShowItem(item);
        std::uintptr_t chest = ChestActor(row);
        bool opened = chest && PlayOpening(chest);
        Log("story sync: %s opened chest %u (%02X/%02X): its item 0x%X %s%s; %s", who, bit, ReadAt<std::uint8_t>(row + 5),
            ReadAt<std::uint8_t>(row + 6), item,
            !added ? "did NOT fit" : IsAbility(item) ? "is ours (an ability, learned)" : "is ours (bag or an item slot)",
            shown ? ", in the item window" : added ? ", NOT in the item window" : "",
            opened ? "our chest object opens" : chest ? "our chest object was open already" : "not in our room");
    }
    MarkChest(bit);
}

// The ids (0-255) of one of the game's tables: a pointer at `table`, s32 count at +4, rows from +8, the id first.
template <typename Id>
bool TableIds(std::uintptr_t table, std::uintptr_t rowSize, bool (&known)[256]) {
    std::uintptr_t at = ReadAt<std::uintptr_t>(ExeBase() + table);
    std::int32_t rows = 0;
    if (!at || !ReadAny(at + 4, &rows) || rows <= 0 || rows > 256) return false;
    for (std::int32_t i = 0; i < rows; ++i) {
        Id id {};
        if (!ReadAny(at + 8 + rowSize * static_cast<std::uintptr_t>(i), &id)) return false;
        if (id >= 0 && id < 256) known[id] = true;
    }
    return true;
}

// Every id in the host's world flags is in our tables: the World Map (a queued flag) and the HUD's setup
// (exe+0x3F0B70) read the row they look up without a null check.
bool WorldKnown(const std::uint8_t* world) {
    bool flags[256] = {}, huds[256] = {};
    if (world[kHudRow] && (!TableIds<std::int32_t>(kHudTable, 0x18, huds) || !huds[world[kHudRow]])) return false;
    if (world[kQueueCount] && !TableIds<std::uint8_t>(kWorldTable, 0x10, flags)) return false;
    for (std::uint32_t i = 0; i < world[kQueueCount]; ++i)
        if (!flags[world[kQueue + i]]) return false;
    return true;
}

// After the copy: the flags our own game queued that the host's block doesn't have yet (both games run the same event,
// ours a moment earlier) keep their bit and their place in the queue, or the World Map would never play their talk.
void KeepOwnQueued(const std::uint8_t* before) {
    std::uint8_t* world = reinterpret_cast<std::uint8_t*>(Save() + kWorldOffset);
    for (std::uint32_t i = 0; i < before[kQueueCount]; ++i) {
        std::uint8_t id = before[kQueue + i];
        std::uint8_t mask = static_cast<std::uint8_t>(1 << (id % 8));
        if ((world[id / 8] & mask) || world[kQueueCount] >= kQueueMax) continue;
        world[id / 8] |= mask;
        world[kQueue + world[kQueueCount]++] = id;
        Log("story sync: our world flag %u, which the host's block doesn't have yet, still waits for the World Map", id);
    }
}

// The host's World Map has played something that still waits in our own queue: with its lists copied, our map had nothing
// left to play, and the Client missed the world's completion and the talk after it (TODO 5.68).
bool HostPlayedOurs(const std::uint8_t* ours, const std::uint8_t* host) {
    for (std::uint32_t i = 0; i < ours[kQueueCount]; ++i) {
        const std::uint8_t id = ours[kQueue + i];
        if ((host[id / 8] >> (id % 8) & 1) && !std::memchr(host + kQueue, id, host[kQueueCount])) return true;
    }
    return false;
}

int FindMine(std::uint16_t bit) {
    for (int i = 0; i < g_mineCount; ++i)
        if (g_mine[i].bit == bit) return i;
    return -1;
}

void DropMine(int i) { g_mine[i] = g_mine[--g_mineCount]; }

bool Has(const std::uint8_t* chests, std::uint32_t bit) { return (chests[bit / 8] >> (bit % 8)) & 1; }

// A complete block from the host: the chests it opened since its last one, which we haven't, are owed; ours that it
// now has are done.
void OnBlock() {
    const std::uint8_t* chests = g_hostBlock + ChestsInBlock();
    if (g_lastChestsValid && SaveReady()) {
        std::uint16_t fresh[kMaxNewChests + 1];
        int n = 0;
        for (std::uint32_t bit = 1; bit < kChestsSize * 8; ++bit)
            if (Has(chests, bit) && !Has(g_lastChests, bit) && FindMine(static_cast<std::uint16_t>(bit)) < 0 &&
                n <= kMaxNewChests)
                fresh[n++] = static_cast<std::uint16_t>(bit);
        if (n > kMaxNewChests) {
            Log("story sync: the host's block %u has more than %d new chests (another save?): their items come at our next room load",
                g_hostGeneration, kMaxNewChests);
        } else {
            for (int i = 0; i < n; ++i) {
                if (OurChest(fresh[i])) {
                    Log("story sync: the host opened chest %u, which we opened too: no second item", fresh[i]);
                } else if (g_owedCount < static_cast<int>(sizeof(g_owed) / sizeof(g_owed[0]))) {
                    g_owed[g_owedCount++] = fresh[i];
                }
            }
        }
    }
    for (int i = g_mineCount - 1; i >= 0; --i) {
        if (!Has(chests, g_mine[i].bit)) continue;
        Log("story sync: the host's block %u has our chest %u", g_hostGeneration, g_mine[i].bit);
        DropMine(i);
    }
    std::memcpy(g_lastChests, chests, kChestsSize);
    g_lastChestsValid = true;
    g_storyDue = true;
}

// Nothing is given into our game under an open menu, or in the half second after one (TODO 1.237): a chest of the
// friend's put its item in the host's bag, loaded its icon and queued its item window under the host's save
// menu, and the host's game crashed in its own save code 0.15 s after the save file was written (F686). The
// chests wait in their lists, as they do through a room load.
// shortcut: 30 frames guessed for a closed menu's teardown to end. Real state: the menu's own close step. TODO 8.11.
constexpr std::uint64_t kMenuSettleFrames = 30;
std::uint64_t g_menuFrame = 0;  // the last frame a menu was open or a scene ran

// A scene of ours counts as an open menu: a large chest's scene waits in its 'Obtained' window for the one icon place,
// which a gift's box took and never let go (both games froze, TODO 1.490, F1727).
bool MayGive() {
    static bool waits = false;
    const bool scene = ReadExe<std::uintptr_t>(game::kCurrentEvent) != 0;
    if (scene || ReadAt<std::uint8_t>(ExeBase() + game::kOpenMenu) != 0xFF) g_menuFrame = g_frame;
    const bool gift = scene && (g_owedCount || g_friendChestCount || g_lateAny);
    if (gift && !waits) Log("story sync: the other player's chest item waits for our scene to end (TODO 1.490)");
    waits = gift;
    return InRoom() && g_frame - g_menuFrame > kMenuSettleFrames;
}

// A box of the item window left waiting for an icon the slot no longer holds (TODO 1.222, F710): the game keeps one
// item icon at a time and each icon load frees the one in it, so a second box's load before the first box took its
// icon (two chests within about 0.5 s, either player's) leaves that box, and every box after it, waiting for good.
// We ask for its icon again; the window then shows its boxes one after the other, each for its own time. Only the
// window's current box is looked at, read again each frame; the box and icon kept are a key, never read.
// shortcut: 20 frames guessed so the gap between a box's end and the next load's start isn't taken for a lost icon.
// Real state: the load task's own queue. TODO 8.11.
// The event treasure window shares the slot (L1557): no ask while its box lives (game::kEventTreasureBox). It runs
// after the frame's chest gives, so a gift's icon load made this frame doesn't free the icon we ask for.
// shortcut: the event box check is from Ghidra only, never benched with an event box. Upgrade if a run shows both.
constexpr std::uintptr_t kFirstBox = 0x40, kBoxSize = 0x560;           // the window's 8 boxes (F711)
constexpr std::uintptr_t kBoxDelay = 0x220, kBoxIcon = 0x224, kBoxImage = 0x548;
constexpr float kShownDelay = -20000.0f;  // a box's delay once its icon is in
constexpr std::uint64_t kLostIconFrames = 20;
constexpr int kAsksPerBox = 3;
std::uintptr_t g_lostBox = 0;
std::int32_t g_lostIcon = -1;
std::uint64_t g_lostSince = 0;
int g_asks = 0;
std::uint32_t g_iconAsks = 0;

void AskLostIcon() {
    bool may = MayGive();  // every frame, so a menu opened and closed inside the wait still counts (TODO 1.237)
    std::uintptr_t exe = ExeBase(), window = 0, image = 1;
    std::uint32_t state = 1, write = 0, read = 0, slot = 1;
    std::int32_t loaded = -1, icon = -1;
    float delay = 1.0f;
    bool running = ReadAny(exe + game::kTreasureInfo, &window) && window && ReadAny(window + 0x20, &state) &&
                   ReadAny(window + 0x30, &write) && ReadAny(window + 0x34, &read) && (state & 1) == 0 &&
                   write != read;
    std::uintptr_t box = running ? window + kFirstBox + kBoxSize * (read & 7) : 0;
    running = running && ReadAny(box + kBoxDelay, &delay) && ReadAny(box + kBoxIcon, &icon) &&
              ReadAny(box + kBoxImage, &image) && ReadAny(exe + game::kIconState, &slot) &&
              ReadAny(exe + game::kIconLoaded, &loaded);
    if (!running) {  // no box running (idle, a room load): forget the last one
        g_lostBox = 0;
        return;
    }
    if (box != g_lostBox || icon != g_lostIcon)  // a new current box: its own wait and its own asks
        g_lostBox = box, g_lostIcon = icon, g_lostSince = g_frame, g_asks = 0;
    bool lost = delay <= 0.0f && delay != kShownDelay && icon != -1 && !image && slot == 0 && loaded != icon;
    if (!lost) {  // in its delay, its icon loading or shown: the wait starts again, the asks stay counted
        g_lostSince = g_frame;
        return;
    }
    std::uintptr_t eventBox = 0;
    if (g_frame - g_lostSince < kLostIconFrames || !g_iconLoad || !may ||
        !ReadAny(exe + game::kEventTreasureBox, &eventBox) || eventBox)
        return;
    if (g_asks >= kAsksPerBox) {
        if (g_asks++ == kAsksPerBox)  // once per box
            Log("story sync: the item window's box %u still waits for icon %d after %d asks: given up", read & 7, icon,
                kAsksPerBox);
        return;
    }
    g_iconLoad(static_cast<std::uint32_t>(icon));
    g_lostSince = g_frame;
    ++g_asks;
    if (g_iconAsks++ < 30)
        Log("story sync: the item window's box %u waited for icon %d, which the slot no longer holds (it holds %d): "
            "asked for it again (%d for this box)", read & 7, icon, loaded, g_asks);
}

void GiveOwed() {
    if (!g_owedCount || !MayGive()) return;
    for (int i = 0; i < g_owedCount; ++i) {
        // Opened by us too while it waited (a menu was open). The story copy leaves an owed chest shut (ShutUngiven).
        if (OurChest(g_owed[i])) Log("story sync: the host opened chest %u, which we opened too: no second item", g_owed[i]);
        else GiveChest(g_owed[i], "the host");
    }
    g_owedCount = 0;
}

// Before the host's chests are copied over ours (your pick 2026-12-23, TODO 1.440).
void OweLate(const std::uint8_t* ours) {
    const std::uint8_t* chests = g_hostBlock + ChestsInBlock();
    for (std::uint32_t bit = 1; bit < kChestsSize * 8; ++bit) {
        if (!Has(chests, bit) || Has(ours, bit)) continue;
        bool owed = false;
        for (int i = 0; i < g_owedCount; ++i) owed |= g_owed[i] == bit;
        if (owed) continue;
        g_late[bit / 8] |= static_cast<std::uint8_t>(1 << (bit % 8));
        g_lateAny = true;
    }
}

// After the copy: a chest whose item is still to come stays shut in our save until it's given. The game keeps a copy of the
// save at each room's start, and a Continue puts it back (L2093): with the chest open there and the item not, it was gone.
void ShutUngiven() {
    auto* chests = reinterpret_cast<std::uint8_t*>(Save() + kChestsOffset);
    for (std::uint32_t i = 0; i < kChestsSize; ++i) chests[i] &= static_cast<std::uint8_t>(~g_late[i]);
    for (int i = 0; i < g_owedCount; ++i) chests[g_owed[i] / 8] &= static_cast<std::uint8_t>(~(1 << (g_owed[i] % 8)));
}

// All at once into the bag, with one line: an item window each would take seconds per chest.
void GiveLate() {
    if (!g_lateAny || !MayGive() || !SceneSyncHudTakesBar()) return;
    int given = 0, full = 0, abilities = 0;
    for (std::uint32_t bit = 1; bit < kChestsSize * 8; ++bit) {
        if (!Has(g_late, bit)) continue;
        bool unreadable = false;
        std::uint16_t item = 0;
        const std::uintptr_t row = ChestRow(static_cast<std::uint16_t>(bit), &unreadable);
        if (unreadable || (row && !ReadAny(row + 2, &item))) return;  // next frame; those given are taken off below
        g_late[bit / 8] &= static_cast<std::uint8_t>(~(1 << (bit % 8)));
        if (OurChest(static_cast<std::uint16_t>(bit))) continue;  // another save of ours is loaded by now
        MarkChest(static_cast<std::uint16_t>(bit));
        if (!row) continue;  // no chest has this bit
        const bool added = GiveItem(item);
        if (added && IsAbility(item)) ++abilities;
        if (const std::uintptr_t chest = ChestActor(row)) PlayOpening(chest);
        ++(added ? given : full);
        Log("story sync: chest %u, opened without us: its item 0x%X %s", bit, item, added ? "is ours" : "did NOT fit");
    }
    g_lateAny = false;
    g_given += given;
    if (!given || !g_infoBar) return;
    static std::uint8_t text[64];
    char line[64];
    if (given == 1) std::snprintf(line, sizeof(line), "You got an %s from a chest you missed.", abilities ? "ability" : "item");
    else std::snprintf(line, sizeof(line), "You got %d %s from chests you missed.", given,
                       !abilities ? "items" : abilities == given ? "abilities" : "items and abilities");
    LinkMenuEncode(line, text, sizeof(text));
    g_infoBar(text);
}

void SendChest(std::uint16_t bit) {
    ChestPacket c {kMagic, kVersion, AvatarLinkBuild(), 1, bit};
    AvatarLinkSendRaw(&c, sizeof(c));
}

// Friend: our chests the host hasn't confirmed yet, again every second.
void ResendMine() {
    if (!g_mineCount || g_frame % kChestResendFrames != 0) return;
    ULONGLONG now = GetTickCount64();
    for (int i = g_mineCount - 1; i >= 0; --i) {
        if (g_haveHost && Has(g_hostBlock + ChestsInBlock(), g_mine[i].bit)) {  // it had opened that chest itself
            Log("story sync: the host's block %u has our chest %u", g_hostGeneration, g_mine[i].bit);
            DropMine(i);
        } else if (now - g_mine[i].at > kChestGiveUpMs) {
            Log("story sync: the host never confirmed our chest %u (30 s): it goes with the puzzle pieces from now on",
                g_mine[i].bit);
            DropMine(i);
        } else {
            SendChest(g_mine[i].bit);
        }
    }
}

// Host: the chests the friend opened, once we're in a room.
void GiveFriendChests() {
    if (!g_friendChestCount || !MayGive()) return;
    for (int i = 0; i < g_friendChestCount; ++i) {
        std::uint16_t bit = g_friendChests[i];
        if (OurChest(bit)) Log("story sync: the friend opened chest %u, which we opened too: no second item", bit);
        else GiveChest(bit, "the friend");
    }
    g_friendChestCount = 0;
}

// Story flags only our save has / only the host's has, and in how many worlds.
struct Gap {
    int ours, theirs, oursWorlds, theirsWorlds;
};
Gap CompareFlags() {
    Gap g {};
    const std::uint8_t* host = g_hostBlock + InBlock(kFlagsOffset);
    const std::uint8_t* ours = reinterpret_cast<const std::uint8_t*>(Save() + kFlagsOffset);
    for (std::uint32_t w = 0; w < kFlagsSize / kWorldFlags; ++w) {
        int a = 0, b = 0;
        for (std::uint32_t i = w * kWorldFlags; i < (w + 1) * kWorldFlags; ++i) {
            a += Bits(ours[i] & ~host[i] & 0xFFu);
            b += Bits(host[i] & ~ours[i] & 0xFFu);
        }
        g.ours += a;
        g.theirs += b;
        g.oursWorlds += a != 0;
        g.theirsWorlds += b != 0;
    }
    return g;
}

bool SaveBit(std::uint32_t at, std::uint32_t n) { return ReadAt<std::uint8_t>(Save() + at + n / 8) >> (n % 8) & 1; }

// What our save has of an item: a magic's level, else 1 if it was ever ours; -1 = can't tell. gone: a key item the story
// took again counts as not there.
// shortcut: an ability a randomizer put on a story reward can't be told, abilities have no bit of their own; read Sora's
// ability list if a randomizer player reports one missing.
int Held(std::uint16_t item, bool gone) {
    const std::uintptr_t rec = g_itemRecord ? g_itemRecord(item) : 0;
    std::uint8_t type = 0, flags = 0;
    std::uint16_t index = 0;
    if (!rec || !ReadAny(rec + 2, &type) || !ReadAny(rec + 3, &flags) || !ReadAny(rec + 0x12, &index) ||
        index >= kItemBits || type == kAbilityType)
        return -1;
    if (flags & 1) return SaveBit(kOwnedMarks, index);
    if (type == kMagicType || (gone && type == kKeyItemType)) return ReadExe<std::uint8_t>(game::kBag + index);
    return SaveBit(kEverOurs, index);
}

// The item of each of kGifts from the live treasure table (a randomizer's too), 0 = none.
void GiftItems(std::uint16_t (&items)[kGiftCount]) {
    std::memset(items, 0, sizeof(items));
    const std::uintptr_t table = ReadExe<std::uintptr_t>(kTreasures);
    std::uint16_t count = 0;
    if (!table || !ReadAny(table + 2, &count) || count > 4000) return;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uintptr_t row = table + 4 + 0xC * static_cast<std::uintptr_t>(i);
        if (ReadAt<std::uint8_t>(row + 4) != 1) continue;
        const std::uint16_t id = ReadAt<std::uint16_t>(row);
        for (int g = 0; g < kGiftCount; ++g)
            if (kGifts[g].row == id) items[g] = ReadAt<std::uint16_t>(row + 2);
    }
}

bool StoryFlag(std::uint16_t flag) { return SaveBit(kFlagsOffset + kWorldFlags * (flag >> 10), flag & 0x3FF); }

// The level of a magic that our story flags and bonuses give (in 263 of our saves its count in the bag was always this).
int MagicDue(std::uint16_t item, const std::uint16_t (&items)[kGiftCount]) {
    int n = 0;
    for (int i = 0; i < kGiftCount; ++i) n += items[i] == item && StoryFlag(kGifts[i].flag);
    const std::uintptr_t table = ReadExe<std::uintptr_t>(kBonusTable);
    std::int32_t rows = 0;
    if (!table || !ReadAny(table + 4, &rows) || rows > 1000) return n;
    for (std::int32_t i = 0; i < rows; ++i) {
        const std::uintptr_t row = table + 8 + 0x10 * static_cast<std::uintptr_t>(i);
        if (SaveBit(kBonusBits, ReadAt<std::uint8_t>(row)))
            n += (ReadAt<std::uint16_t>(row + 8) == item) + (ReadAt<std::uint16_t>(row + 0xA) == item);
    }
    return n;
}

// Friend: a bonus the host has and we don't, for a fight or mission we missed (TODO 5.56); true if one was given. The game
// keeps a bit per id, so none comes twice, whoever gives it first. A row names its character (+1), and the prologue's bosses
// name Roxas (14): with Sora (1) here the game would put that max HP in a sheet it drops at once, so those rows name our own
// player for the call.
bool GiveBonus() {
    bool known[256] = {};
    std::uintptr_t sora = ReadExe<std::uintptr_t>(game::kListHead), sheet = 0;
    std::int32_t who = 0;
    if (!g_giveBonus || !TableIds<std::uint8_t>(kBonusTable, 0x10, known) || !sora ||
        !ReadAny(sora + game::kActorStats, &sheet) || !sheet || !ReadAny(sheet + game::kSheetChar, &who) || (who != 1 && who != 14))
        return false;
    for (std::uint32_t id = 0; id < kBonusSize * 8; ++id) {
        if (!known[id] || !Has(g_hostBlock + kBonusInBlock, id) || SaveBit(kBonusBits, id)) continue;
        const std::uintptr_t table = ReadExe<std::uintptr_t>(kBonusTable);
        const std::int32_t rows = ReadAt<std::int32_t>(table + 4);
        const auto name = [&](std::int32_t from, std::int32_t to) {  // no id has rows for both
            bool any = false;
            for (std::int32_t i = 0; i < rows; ++i) {
                auto* row = reinterpret_cast<std::uint8_t*>(table + 8 + 0x10 * static_cast<std::uintptr_t>(i));
                if (row[0] != id || row[1] != from) continue;
                row[1] = static_cast<std::uint8_t>(to);
                any = true;
            }
            return any;
        };
        const std::int32_t me = who, other = 15 - who;
        const bool theirs = name(other, me);
        g_giveBonus(id);
        if (theirs) name(me, other);
        Log("story sync: bonus %u of a fight or mission we missed is ours (TODO 5.56)", id);
        return true;
    }
    return false;
}

// Friend: the rewards of the story flags in our save that the host has and we never had (TODO 5.56). Only in a quiet room:
// no scene, menu, forced fight or room change, none for kSettledFrames, as our own game may be about to give the same one.
// A Continue takes them back with our save; the next room gives them again.
// shortcut: an item that comes more than once (a boost, an Orichalcum+, a Lost Illusion) only if we never had any: the save
// keeps no count of those given. Upgrade if a player misses one.
void GiveStory() {
    static std::uint64_t unsettled = 0;
    if (!g_storyDue || !MayGive() || FollowNotSafeNow() || FollowOwesReload() || SceneSyncMissionRunning() ||
        ReadExe<std::uint32_t>(game::kBattle) == 2) {
        unsettled = g_frame;
        return;
    }
    if (g_frame - unsettled < kSettledFrames || !g_haveHost || GetTickCount64() - g_hostAt >= kFreshMs || g_leftToLoad ||
        CompareFlags().ours > kExtraFlags || !SceneSyncHudTakesBar())
        return;
    g_storyDue = false;
    std::uint16_t items[kGiftCount], got[kGiftCount];
    GiftItems(items);
    int given = 0;
    for (int i = 0; i < kGiftCount; ++i) {
        const Gift& gift = kGifts[i];
        const int host = g_hostBlock[kGiftsInBlock + i], ours = items[i] ? Held(items[i], false) : -1;
        if (!host || ours < 0 || !StoryFlag(gift.flag)) continue;
        if (ItemType(items[i]) == kMagicType ? ours >= host || ours >= MagicDue(items[i], items) : ours > 0) continue;
        if (SceneSyncRoomGives(gift.row)) continue;  // this room's own scene still has it to give
        const bool added = GiveItem(items[i]);
        static int logged = 0;
        if (logged++ < 200)
            Log("story sync: item 0x%X of the story (flag 0x%04X, reward %u), which we missed, %s (TODO 5.56)", items[i],
                gift.flag, gift.row, added ? "is ours" : "did NOT fit");
        if (added) got[given++] = items[i];
    }
    g_given += given;
    if (given <= kMaxNewChests) {
        for (int i = 0; i < given; ++i) ShowItem(got[i]);
    } else if (g_infoBar) {
        static std::uint8_t text[64];
        char line[64];
        std::snprintf(line, sizeof(line), "You got %d items you missed in the story.", given);
        LinkMenuEncode(line, text, sizeof(text));
        g_infoBar(text);
    }
    if (given || GiveBonus()) {  // the bonuses after the items, one at a time: each has its own windows
        g_storyDue = true;
        unsettled = g_frame;
    }
}

// A standing crown whose piece the other player just took goes as if our Sora had touched it: message, burst, gone (your
// pick 2026-12-23, TODO 5.43). The game itself looks at the piece's bit only when it places the crown (F1511).
void __fastcall HookCrownUpdate(std::uintptr_t cls, std::uintptr_t crown) {
    std::uintptr_t row = 0, shine = 0;
    std::uint8_t picture = 0, piece = 0;
    std::uint16_t message = 0;
    std::uint32_t handle = 0;
    const bool read = g_on && CoopActive() && ReadAny(crown + kCrownPiece, &row) && row && ReadAny(row, &picture) &&
                      ReadAny(row + 1, &piece) && ReadAny(row + 2, &message) && ReadAny(crown, &handle);
    const std::uint32_t bit = picture * 64u + piece;
    if (!read || bit >= kPiecesSize * 8 || !Has(reinterpret_cast<const std::uint8_t*>(Save() + kPiecesOffset), bit) ||
        !live::ActorStaying(crown)) {
        g_crownUpdate(cls, crown);
        return;
    }
    const std::uintptr_t object = Decode(handle);
    if (!object) return;
    if (const std::uintptr_t text = reinterpret_cast<PFN_Message>(ExeBase() + game::kMessage)(message))
        reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(ExeBase() + kInfoLine)(text);
    if (ReadAny(crown + kCrownShine, &shine) && shine)
        reinterpret_cast<void(__fastcall*)(std::uintptr_t, float)>(ExeBase() + kEffectFade)(shine, ReadExe<float>(kBlend));
    *reinterpret_cast<std::uintptr_t*>(crown + kCrownShine) = 0;
    reinterpret_cast<std::uintptr_t(__fastcall*)(std::uintptr_t, std::uint32_t, std::uint8_t, std::uint32_t, std::uintptr_t)>(
        ExeBase() + game::kEffectStart)(crown, 1, 1, 0, 0);
    (*reinterpret_cast<void(__fastcall***)(std::uintptr_t, std::uintptr_t)>(object))[7](object, crown);  // its removal
    Log("story sync: the crown of puzzle piece %u/%u here is gone: the other player took it", picture, piece);
}

// Friend: our chests the host's block lacks and that no ChestPacket is under way for; returns how many. Not at once: after
// a Game Over the host's Continue puts its save back a moment before ours does, and a chest of the lost fight is shut in
// both (TODO 1.342).
// shortcut: kAheadMs guessed for our own Continue to follow the host's. Real state: the host's 'loaded back' mark in its block.
int ChestsAhead(std::uint8_t (&out)[kChestsSize]) {
    static ULONGLONG since = 0;
    const std::uint8_t* host = g_hostBlock + ChestsInBlock();
    const auto* ours = reinterpret_cast<const std::uint8_t*>(Save() + kChestsOffset);
    int n = 0;
    for (std::uint32_t i = 0; i < kChestsSize; ++i) out[i] = static_cast<std::uint8_t>(ours[i] & ~host[i]);
    for (int i = 0; i < g_mineCount; ++i) out[g_mine[i].bit / 8] &= static_cast<std::uint8_t>(~(1 << (g_mine[i].bit % 8)));
    for (const std::uint8_t b : out) n += Bits(b);
    const ULONGLONG now = GetTickCount64();
    if (!n || ReadExe<std::uintptr_t>(game::kGameOver)) since = 0;
    else if (!since) since = now;
    if (since && now - since >= kAheadMs) return n;
    std::memset(out, 0, sizeof(out));
    return 0;
}

// Friend: the Gummi missions our game cleared since our save was loaded, a bit per record, until the host's block has them.
// Not the save's other marks: they may be another playthrough's ('Continue Playing' leaves them).
std::uint64_t g_gummiClears = 0;

// Friend: the host's pieces into our save as they come, and ours to the host while its block lacks one of them; our chests
// and Gummi clears the same way. Not while our save may be another playthrough's.
void SharePieces() {
    static int lastLacks = 0, lastChests = 0;
    if (g_frame % kCompareFrames != 0 || !InRoom() || !g_haveHost || GetTickCount64() - g_hostAt >= kFreshMs ||
        !SaveReady() || g_leftToLoad || CompareFlags().ours > kExtraFlags)  // compared now: CheckSave's answer is older
        return;
    const std::uint8_t* host = g_hostBlock + InBlock(kPiecesOffset);
    std::uint8_t* ours = reinterpret_cast<std::uint8_t*>(Save() + kPiecesOffset);
    int lacks = 0, added = 0;
    for (std::uint32_t i = 0; i < kPiecesSize; ++i) {
        added += Bits(host[i] & ~ours[i] & 0xFFu);
        ours[i] |= host[i];
    }
    if (added) Log("story sync: %d puzzle piece(s) of the host's added to our save", added);
    PiecesPacket p {kMagic, kVersion, AvatarLinkBuild(), 3, g_hostGeneration, {}, {}, 0};
    const int chests = ChestsAhead(p.chests);
    std::memcpy(p.bits, ours, kPiecesSize);
    for (std::uint32_t i = 0; i < kPiecesSize; ++i) lacks += Bits(p.bits[i] & ~host[i] & 0xFFu);
    for (int i = 0; i < kGummiRecords; ++i) {
        if (!(g_gummiClears >> i & 1)) continue;
        if (g_hostBlock[kGummiInBlock + i] & 1) {
            g_gummiClears &= ~(1ull << i);
            Log("story sync: the host's save has our Gummi clear (record %d)", i);
        } else {
            p.gummi = static_cast<std::uint8_t>(i + 1);
        }
    }
    if (lacks || chests || p.gummi) AvatarLinkSendRaw(&p, sizeof(p));
    if (chests != lastChests)
        Log(chests ? "story sync: the host lacks %d chest(s) we opened: sent until its block has them"
                   : "story sync: the host has all our chests (%d missing)", chests);
    lastChests = chests;
    if (lacks != lastLacks)
        Log(lacks ? "story sync: the host lacks %d of our puzzle pieces: sent until its block has them"
                  : "story sync: the host has all our puzzle pieces (%d missing)", lacks);
    lastLacks = lacks;
}

// Who is in each world's party: 3 bits a world, Donald, Goofy and the world's ally.
std::uint64_t Members(const std::uint8_t* party) {
    std::uint64_t bits = 0;
    for (std::uint32_t i = 0; i < kPartySize; ++i)
        if (const int m = party[i] & 0x1F; i % 4 && m >= 1 && m <= 3) bits |= 1ull << (i / 4 * 3 + m - 1);
    return bits;
}

// The party of each world where the host has somebody we lack: his scene was the host's alone (TODO 5.56). After our story
// copy, so that load brings him. Not soon after our own game changed a party: the block may be from before the scene that
// took him from us; a later load looks again.
// shortcut: nobody is taken away: leaving, the game puts his armor and accessories in the bag, and we wouldn't. Upgrade if
// a run shows an ally who should have left.
void TakeParty() {
    const std::uint8_t* host = g_hostBlock + kPartyInBlock;
    std::uint8_t* ours = Party();
    const std::uint64_t lacks = Members(host) & ~Members(ours);
    if (lacks && g_partyAt && GetTickCount64() - g_partyAt < kPartyWaitMs) {
        static int logged = 0;
        if (logged++ < 20) Log("story sync: the host's party has somebody ours just changed without: a later load looks again");
        return;
    }
    for (std::uint32_t w = 0; w < kPartySize / 4; ++w) {
        const std::uint8_t *from = host + 4 * w, *was = ours + 4 * w;
        bool known = (from[0] & 0x1F) == 0;  // an old co-op save can hold a second Sora in it (F117)
        for (int k = 1; k < 4; ++k) known &= (from[k] & 0x1F) == kNoMember || ((from[k] & 0x1F) >= 1 && (from[k] & 0x1F) <= 3);
        if (!known || !(lacks >> (3 * w) & 7)) continue;
        Log("story sync: world %02X's party was %02X %02X %02X %02X, the host's is %02X %02X %02X %02X: ours now (TODO 5.56)", w,
            was[0], was[1], was[2], was[3], from[0], from[1], from[2], from[3]);
        for (int k = 0; k < 4; ++k) ours[4 * w + k] = from[k] & 0x9F;  // the game's own mask: 0x80 = can't be swapped out
    }
}

// Friend: the flags our own game set since the last look, and when it last changed a party. Not across a save load
// (StorySyncOnLeave) or our own copy.
void NoteGains() {
    const std::uint8_t* now = reinterpret_cast<const std::uint8_t*>(Save() + kFlagsOffset);
    const ULONGLONG t = GetTickCount64();
    static std::uint64_t members = 0;
    const std::uint64_t with = Members(Party());
    if (!g_flagsSeenValid) g_partyAt = 0;
    else if (with != members) g_partyAt = t;
    members = with;
    if (!g_flagsSeenValid || t - g_gainedAt >= kAheadMs) std::memset(g_gained, 0, kFlagsSize);
    for (std::uint32_t i = 0; g_flagsSeenValid && i < kFlagsSize; ++i) {
        const std::uint8_t set = static_cast<std::uint8_t>(now[i] & ~g_flagsSeen[i]);
        g_gained[i] |= set;
        if (set) g_gainedAt = t;
    }
    std::memcpy(g_flagsSeen, now, kFlagsSize);
    g_flagsSeenValid = true;
}

// Of those, how many the host's block lacks: it is from before our own game's progress.
int GainedAhead() {
    if (GetTickCount64() - g_gainedAt >= kAheadMs) return 0;
    const std::uint8_t* host = g_hostBlock + InBlock(kFlagsOffset);
    int n = 0;
    for (std::uint32_t i = 0; i < kFlagsSize; ++i) n += Bits(g_gained[i] & g_flagsSeen[i] & ~host[i] & 0xFFu);
    return n;
}

void SendNote() { AvatarLinkSendRaw(&g_note, sizeof(g_note)); }

void Note(std::uint8_t state, const Gap& g) {
    g_note = {kMagic, kVersion, AvatarLinkBuild(), 2, static_cast<std::uint8_t>(g_note.seq + 1), state,
              static_cast<std::uint16_t>(g.ours), static_cast<std::uint16_t>(g.theirs)};
    g_noteUntil = g_frame + kNoteSendFrames;
    SendNote();
}

// Friend: does our save have story the host's lacks? With a fresh block and the save there only.
void CheckSave() {
    if (g_leftToLoad || !g_haveHost || GetTickCount64() - g_hostAt >= kFreshMs || !SaveReady()) return;
    Gap g = CompareFlags();
    bool differs = g.ours > kExtraFlags && !g_accepted;
    bool first = !g_checkedSinceLoad;
    g_checkedSinceLoad = true;
    if (differs && !g_differs && !first) {
        ULONGLONG now = GetTickCount64();
        if (!g_aheadSince) {
            g_aheadSince = now;
            Log("story sync: mid-session our save went %d story flags ahead of the host's: the screen waits %llu s",
                g.ours, kAheadMs / 1000);
        }
        if (now - g_aheadSince < kAheadMs) return;
    }
    if (!differs && g_aheadSince)
        Log("story sync: the host's block caught up within %llu s (%d flags ahead now): no screen", kAheadMs / 1000,
            g.ours);
    g_aheadSince = 0;
    if (differs == g_differs) return;
    g_differs = differs;
    if (differs) {
        Log("story sync: our save has %d story flags the host's lacks (in %d worlds; the host's has %d we lack, in %d): "
            "ahead of the host or another playthrough: the copy waits for the player's pick ('different save' screen)",
            g.ours, g.oursWorlds, g.theirs, g.theirsWorlds);
        Note(1, g);
    } else {
        Log("story sync: our save no longer has more than %d story flags the host's lacks (%d): the copy goes on",
            kExtraFlags, g.ours);
        Note(0, g);
    }
}

std::uint32_t __fastcall HookChestTake(std::uintptr_t row) {
    std::uint32_t result = g_chestTake(row);
    if (g_on && !g_host && CoopActive()) {
        __try {
            std::uint16_t bit = ReadAt<std::uint16_t>(row + 0xA);
            if (ReadAt<std::uint8_t>(row + 4) == 0 && bit && bit < kChestsSize * 8 && FindMine(bit) < 0 &&
                g_mineCount < static_cast<int>(sizeof(g_mine) / sizeof(g_mine[0]))) {
                g_mine[g_mineCount++] = {bit, GetTickCount64()};
                SendChest(bit);
                Log("story sync: we opened chest %u (%02X/%02X, item 0x%X): sent to the host", bit,
                    ReadAt<std::uint8_t>(row + 5), ReadAt<std::uint8_t>(row + 6), ReadAt<std::uint16_t>(row + 2));
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            static int logged = 0;
            if (logged++ < 5) Log("story sync: exception reading a chest we opened");
        }
    }
    return result;
}

// 'Open' on a chest: one whose bit is already set (the other player took it; our object was set up before) only
// opens, without the chest take (no second item, no window).
void __fastcall HookOpenChest(std::uintptr_t chest, std::uintptr_t user) {
    if (g_on && CoopActive()) {
        __try {
            std::uintptr_t row = ReadAt<std::uintptr_t>(chest + kChestRow);
            std::uint16_t bit = row ? ReadAt<std::uint16_t>(row + 0xA) : 0;
            if (bit && bit < kChestsSize * 8 && OurChest(bit)) {
                bool opened = PlayOpening(chest);
                Log("story sync: 'Open' on chest %u, which the other player took already: %s, no item", bit,
                    opened ? "it only opens" : "it was open already");
                return;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            static int logged = 0;
            if (logged++ < 5) Log("story sync: exception checking a chest's 'Open'");
        }
    }
    g_openChest(chest, user);
}

// The load task (exe+0x152A90) has just put a save back (its +0x20, the request's 4th argument): the room's start's (a Game
// Over's Continue or Retry), or one picked at the Game Over (L2491).
bool SavePutBack() {
    const auto task = ReadExe<std::uintptr_t>(game::kLoadTask);
    std::uint8_t back = 0;
    return task && ReadAny(task + 0x20, &back) && back;
}
// Not a save picked at the Game Over: that one asks for the save's own programs (F278).
bool ContinueLoad(const void* packet) { return SavePutBack() && static_cast<const std::uint16_t*>(packet)[2] != 0xFFFF; }

// The chests on their way were for the save we had: kept, one was given again to the next save, or left shut-and-lost in it
// (TODO 1.475). What the new save lacks, OweLate finds again from the host's block.
void DropChests() {
    if (g_owedCount || g_mineCount || g_lateAny)
        Log("story sync: our save was replaced: %d chest(s) owed, %d unconfirmed%s: forgotten", g_owedCount, g_mineCount,
            g_lateAny ? ", some late ones" : "");
    g_owedCount = g_mineCount = 0;
    g_lateAny = false;
    std::memset(g_late, 0, sizeof(g_late));
}

void __fastcall HookCommitLocation(void* packet) {
    if (g_on && !g_host && CoopActive()) {
        __try {
            g_storyDue = true;
            if (g_leftToLoad) g_flagsSeenValid = false;  // another save: its flags aren't our game's progress
            NoteGains();
            if (g_leftToLoad || SavePutBack()) DropChests();  // before OweLate below
            g_leftToLoad = false;
            if (g_accepted) {
                const std::uint8_t* now = reinterpret_cast<const std::uint8_t*>(Save() + kFlagsOffset);
                int changed = 0;
                for (std::uint32_t i = 0; i < kFlagsSize; ++i) changed += Bits(now[i] ^ g_acceptedFlags[i]);
                if (changed > kExtraFlags) {
                    g_accepted = false;
                    Log("story sync: our story differs by %d flags from the one Continue Playing was picked on "
                        "(another save loaded): the pick no longer counts", changed);
                }
            }
            CheckSave();
            const std::uint8_t* to = static_cast<const std::uint8_t*>(packet);
            bool hostThere = false;
            const bool passed = FollowTakeOwnStory(to[0], to[1], &hostThere) && (!hostThere || HostPastVersion(to[0], to[1]));
            if (!g_accepted && !GameOverAlone() && ContinueLoad(packet)) {
                // Our save has the story of the room's start, as the host's now; its last block may be from before its
                // own Continue, with a chest of the lost fight open (TODO 1.342). Alone, the host didn't go back.
                Log("story sync: a Continue put our save back: nothing copied, chests of the lost fight are shut again");
            } else if (g_differs || g_aheadSince) {  // waiting out the 5 s too: the copy would erase our new flags
                static int logged = 0;
                if (logged++ < 10)
                    Log("story sync: room load while our save differs from the host's: our story stays (the player's "
                        "pick first)");
            } else if (const int ahead = g_haveHost && !g_accepted ? GainedAhead() : 0) {
                static int logged = 0;
                if (logged++ < 40)
                    Log("story sync: room load with %d story flag(s) our own game just set and the host's block %u lacks: "
                        "that block is older, our story stays (TODO 5.46)", ahead, g_hostGeneration);
            } else if (passed && !g_accepted) {
                static int logged = 0;
                if (logged++ < 40)
                    Log("story sync: our scene leads to %02X/%02X, %s: our story stays, so that room's own scene still runs "
                        "(TODO %s)", to[0], to[1], hostThere ? "and the host's story is past the version of it ours leads to"
                                                             : "which the host has left already", hostThere ? "1.485" : "5.51");
            } else if (g_haveHost && GetTickCount64() - g_hostAt < kFreshMs && SaveReady()) {
                static std::uint8_t ours[kBlockSize];
                Gather(ours);
                std::uint32_t perArea[kAreaCount];
                std::uint32_t total = Differ(ours, g_hostBlock, perArea);
                if (!g_accepted) OweLate(ours + ChestsInBlock());
                std::uint32_t at = 0;
                bool worldOk = WorldKnown(g_hostBlock + InBlock(kWorldOffset));
                if (!worldOk) {
                    static int logged = 0;
                    if (logged++ < 10)
                        Log("story sync: an id in the host's world flags isn't in our tables: our world flags stay");
                }
                // Then our map runs its own queue and ends where the host's did. The records stay with it: an entry can add 1
                // to one, which the host's already have (L2091).
                const bool keepQueue = to[0] == game::kWorldMap && !g_accepted &&
                                       HostPlayedOurs(ours + InBlock(kWorldOffset), g_hostBlock + InBlock(kWorldOffset));
                if (keepQueue)
                    Log("story sync: the host's World Map has played what still waits for ours: our world flags and records stay "
                        "(TODO 5.68)");
                for (const Area& a : kAreas) {
                    if (a.offset == kWorldOffset ? worldOk && !keepQueue : a.offset != kRecordsOffset || !keepQueue)
                        std::memcpy(reinterpret_cast<void*>(Save() + a.offset), g_hostBlock + at, a.size);
                    at += a.size;
                }
                if (worldOk && !g_accepted) KeepOwnQueued(ours + InBlock(kWorldOffset));
                if (!g_accepted) {  // Continue Playing: the host's pieces and chests replace ours (your pick 2026-12-21)
                    std::uint8_t* pieces = reinterpret_cast<std::uint8_t*>(Save() + kPiecesOffset);
                    for (std::uint32_t i = 0; i < kPiecesSize; ++i) pieces[i] |= ours[InBlock(kPiecesOffset) + i];
                    std::uint8_t* chests = reinterpret_cast<std::uint8_t*>(Save() + kChestsOffset);  // the same (TODO 5.34)
                    for (std::uint32_t i = 0; i < kChestsSize; ++i) chests[i] |= ours[ChestsInBlock() + i];
                }
                if (const int marks = GummiMenuAddMarks(g_hostBlock + kGummiInBlock))
                    Log("story sync: %d Gummi mission mark(s) of the host's added to our save", marks);
                for (int i = 0; i < g_mineCount; ++i) MarkChest(g_mine[i].bit);  // not in the host's block yet
                ShutUngiven();
                TakeParty();
                std::memcpy(g_flagsSeen, reinterpret_cast<const void*>(Save() + kFlagsOffset), kFlagsSize);
                g_gainedAt = 0;  // the host's flags, not our game's
                ++g_copies;
                if (g_accepted) Log("story sync: Continue Playing: the host's story is ours now");
                g_accepted = false;
                const std::uint8_t* p = static_cast<const std::uint8_t*>(packet);
                if (total || g_copies <= 3) {
                    char text[200];
                    DifferText(perArea, text, sizeof(text));
                    Log("story sync: the host's block %u copied before our load of %02X/%02X (%u bytes differed: %s%s)",
                        g_hostGeneration, p[0], p[1], total, text,
                        g_mineCount ? "; our chests the host hasn't confirmed kept" : "");
                }
            } else if (g_haveHost) {
                static int logged = 0;
                if (logged++ < 10) Log("story sync: room load with no fresh block from the host: our story stays");
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            static int logged = 0;
            if (logged++ < 5) Log("story sync: exception in the copy before a room load");
        }
    }
    LoadBarrierRoomPicked();
    g_commit(packet);
}

void OnNotePacket(const char* buf, int n) {
    if (!g_host || n != static_cast<int>(sizeof(NotePacket))) return;
    NotePacket c;
    std::memcpy(&c, buf, sizeof(c));
    if (c.version != kVersion || c.build != AvatarLinkBuild() || (g_noteSeen && c.seq == g_noteSeq)) return;
    g_noteSeen = true;
    g_noteSeq = c.seq;
    static const char* const kWhat[] = {"no longer differs from ours: it gets our story",
                                        "differs from ours (ahead or another playthrough): the friend picks",
                                        "differs from ours: the friend picked Continue Playing (our story)",
                                        "differs from ours: the friend picked Load (back to the title)"};
    Log("story sync: the friend's save %s; story flags only theirs %u, only ours %u",
        c.state < 4 ? kWhat[c.state] : "?", c.ours, c.theirs);
    if (c.state >= 1 && c.state <= 3) g_noteShow = c.state;
}

// Host: the friend's note in our information bar, once we're in a room.
void ShowNote() {
    if (g_noteShow < 0 || !InRoom()) return;
    static std::uint8_t text[3][64];
    static const char* const kText[] = {"The friend's save differs from yours.", "The friend plays on with your story.",
                                        "The friend is loading another save."};
    int i = g_noteShow - 1;
    g_noteShow = -1;
    if (!g_infoBar) return;
    LinkMenuEncode(kText[i], text[i], sizeof(text[i]));
    g_infoBar(text[i]);
}

void OnChestPacket(const char* buf, int n) {
    if (!g_host || n != static_cast<int>(sizeof(ChestPacket))) return;
    ChestPacket c;
    std::memcpy(&c, buf, sizeof(c));
    if (c.version != kVersion || c.build != AvatarLinkBuild() || !c.bit || c.bit >= kChestsSize * 8) return;
    for (int i = 0; i < g_friendChestCount; ++i)
        if (g_friendChests[i] == c.bit) return;  // a resend
    if (g_friendChestCount < static_cast<int>(sizeof(g_friendChests) / sizeof(g_friendChests[0])))
        g_friendChests[g_friendChestCount++] = c.bit;
}

void OnPiecesPacket(const char* buf, int n) {
    if (!g_host || n != static_cast<int>(sizeof(PiecesPacket))) return;
    PiecesPacket p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.version != kVersion || p.build != AvatarLinkBuild()) return;
    g_friendPieces = p;
    g_friendPiecesNew = true;
}

}  // namespace

bool StorySyncAddToBag(std::uint32_t item) { return g_itemAdd && g_itemAdd(item, kToBag, 0); }

void StorySyncInit(bool host) {
    g_host = host;
    g_on = EnvInt("KH2COOP_STORY_SYNC", 1) == 1;
    // Before the setting: gear sharing's refunds use it too (StorySyncAddToBag).
    if (std::memcmp(reinterpret_cast<const void*>(ExeBase() + kItemAdd), kItemAddBytes, sizeof(kItemAddBytes)) == 0)
        g_itemAdd = reinterpret_cast<PFN_ItemAdd>(ExeBase() + kItemAdd);
    else
        Log("story sync: the item add's bytes differ (different game build?): the other player's chests give no items");
    if (!g_on) {
        Log("story sync: off (STORY_SYNC=0)");
        return;
    }
    if (std::memcmp(reinterpret_cast<const void*>(ExeBase() + game::kInfoBar), kInfoBarBytes, sizeof(kInfoBarBytes)) == 0)
        g_infoBar = reinterpret_cast<PFN_InfoBar>(ExeBase() + game::kInfoBar);
    else if (host)
        Log("story sync: the information bar's bytes differ (different game build?): the friend's save notes only "
            "in this log");
    auto bytesMatch = [](std::uintptr_t rva, const std::uint8_t* bytes, std::size_t size) {
        return std::memcmp(reinterpret_cast<const void*>(ExeBase() + rva), bytes, size) == 0;
    };
    if (bytesMatch(game::kSetMotion, kSetMotionBytes, sizeof(kSetMotionBytes)) &&
        bytesMatch(kChestState, kChestStateBytes, sizeof(kChestStateBytes))) {
        g_setMotion = reinterpret_cast<PFN_SetMotion>(ExeBase() + game::kSetMotion);
        g_chestState = reinterpret_cast<PFN_ChestState>(ExeBase() + kChestState);
    } else {
        Log("story sync: the chest motion's bytes differ (different game build?): the other player's chests don't "
            "open in our room");
    }
    if (bytesMatch(game::kItemRecord, kItemRecordBytes, sizeof(kItemRecordBytes)))
        g_itemRecord = reinterpret_cast<PFN_ItemRecord>(ExeBase() + game::kItemRecord);
    else
        Log("story sync: the item lookup's bytes differ (different game build?): an ability in the other player's chest isn't learned");
    if (bytesMatch(kMapCheck, kMapCheckBytes, sizeof(kMapCheckBytes)))
        g_mapCheck = reinterpret_cast<PFN_MapCheck>(ExeBase() + kMapCheck);
    else
        Log("story sync: the map check's bytes differ (different game build?): a map we're given shows from the next room on");
    if (bytesMatch(kGiveBonus, kGiveBonusBytes, sizeof(kGiveBonusBytes)))
        g_giveBonus = reinterpret_cast<PFN_GiveBonus>(ExeBase() + kGiveBonus);
    else
        Log("story sync: the bonus's bytes differ (different game build?): bonuses of fights we missed aren't given");
    if (bytesMatch(kItemWindow, kItemWindowBytes, sizeof(kItemWindowBytes)) &&
        bytesMatch(kIconLoad, kIconLoadBytes, sizeof(kIconLoadBytes)) && g_itemRecord &&
        LinkMenuOn()) {  // it checked the message lookup's bytes and hooked it before us
        g_itemWindow = reinterpret_cast<PFN_ItemWindow>(ExeBase() + kItemWindow);
        g_iconLoad = reinterpret_cast<PFN_IconLoad>(ExeBase() + kIconLoad);
        g_message = reinterpret_cast<PFN_Message>(ExeBase() + game::kMessage);
    } else {
        Log("story sync: the item window's bytes differ (different game build?): the other player's items show no box");
    }
    if (!HookFunction(kOpenChest, kOpenChestBytes, sizeof(kOpenChestBytes), reinterpret_cast<void*>(HookOpenChest),
                      reinterpret_cast<void**>(&g_openChest), "OpenChest (story sync)"))
        Log("story sync: the chest open could not be hooked: a chest the other player took can give a second item");
    if (!HookFunction(kCrownUpdate, kCrownUpdateBytes, sizeof(kCrownUpdateBytes), reinterpret_cast<void*>(HookCrownUpdate),
                      reinterpret_cast<void**>(&g_crownUpdate), "puzzle crown update (story sync)"))
        Log("story sync: the puzzle crowns could not be hooked: one the other player took stays until the next room load");
    // The host too: it tells load_barrier.cpp that the title is over (TODO 5.66).
    const bool commit = HookFunction(kCommitLocation, kCommitLocationBytes, sizeof(kCommitLocationBytes),
                                     reinterpret_cast<void*>(HookCommitLocation), reinterpret_cast<void**>(&g_commit),
                                     "CommitLocation (story sync)");
    if (host) {
        Log("story sync: on (host): our story progress (%u bytes, %u parts) is sent to the friend's game; the friend's "
            "chests are opened here too", kBlockSize, kParts);
        return;
    }
    g_on = commit;
    if (g_on && !HookFunction(kChestTake, kChestTakeBytes, sizeof(kChestTakeBytes),
                              reinterpret_cast<void*>(HookChestTake), reinterpret_cast<void**>(&g_chestTake),
                              "ChestTake (story sync)"))
        Log("story sync: the chest take could not be hooked: our chests stay ours (the host's copy closes them again)");
    Log("story sync: %s", g_on ? "on (friend): the host's story progress is copied over ours before each room load"
                               : "OFF: CommitLocation could not be hooked");
}

void StorySyncFrame() {
    if (!g_on) return;
    ++g_frame;
    __try {
        if (g_host) {
            GiveFriendChests();
            HostFrame();
            ShowNote();
        } else {
            GiveOwed();
            GiveLate();
            GiveStory();
            ResendMine();
            SharePieces();
            if (g_frame % kCompareFrames == 0 && InRoom() && !g_leftToLoad) NoteGains();
            if (g_frame % kCheckFrames == 0 && InRoom()) CheckSave();
            if (g_frame < g_noteUntil && g_frame % kNoteResendFrames == 0) SendNote();
        }
        AskLostIcon();  // after the gives: our load is this frame's last, so it's the one the slot keeps
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int logged = 0;
        if (logged++ < 5) Log("story sync: exception in the frame update");
    }
    if (g_frame % 36000 == 0 && (g_copies || g_given || g_iconAsks))
        Log("story sync: copies before room loads %u, chest items given %u, item window icons asked again %u", g_copies,
            g_given, g_iconAsks);
}

void StorySyncOnPacket(const char* buf, int n) {
    if (!g_on || n < 11) return;
    if (static_cast<std::uint8_t>(buf[10]) == 1) {  // the kind byte, after magic, version and build
        OnChestPacket(buf, n);
        return;
    }
    if (static_cast<std::uint8_t>(buf[10]) == 2) {
        OnNotePacket(buf, n);
        return;
    }
    if (static_cast<std::uint8_t>(buf[10]) == 3) {
        OnPiecesPacket(buf, n);
        return;
    }
    if (g_host || n < static_cast<int>(sizeof(Header))) return;
    Header h;
    std::memcpy(&h, buf, sizeof(h));
    if (h.version != kVersion || h.build != AvatarLinkBuild() || h.kind != 0 || h.parts != kParts || h.part >= kParts)
        return;
    if (h.offset != h.part * kPartSize || h.offset + h.size > kBlockSize ||
        n != static_cast<int>(sizeof(Header) + h.size))
        return;
    if (g_haveHost && h.generation == g_hostGeneration) {  // a resend of the block we have
        g_hostAt = GetTickCount64();
        return;
    }
    if (h.generation != g_partsGeneration) {
        g_partsGeneration = h.generation;
        g_partsHave = 0;
    }
    std::memcpy(g_parts + h.offset, buf + sizeof(Header), h.size);
    g_partsHave |= 1u << h.part;
    if (g_partsHave != (1u << kParts) - 1) return;
    std::memcpy(g_hostBlock, g_parts, kBlockSize);
    bool first = !g_haveHost;
    g_haveHost = true;
    g_hostGeneration = h.generation;
    g_hostAt = GetTickCount64();
    g_partsHave = 0;
    if (first) Log("story sync: the host's first block (%u) is here", h.generation);
    __try {
        OnBlock();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int logged = 0;
        if (logged++ < 5) Log("story sync: exception reading the host's chests");
    }
}

bool StorySyncSaveDiffers() { return g_on && !g_host && g_differs; }

const char* StorySyncScreenLine() {
    return "Your save differs from the Host's.\nContinue Playing uses the Host's story.";
}

void StorySyncChoose(bool hostStory) {
    if (!g_differs) return;
    g_differs = false;
    Gap g {};
    __try {
        g = CompareFlags();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (hostStory) {
        g_accepted = true;
        g_gummiClears = 0;  // cleared in the other playthrough: the host's story replaces that one
        std::memcpy(g_acceptedFlags, reinterpret_cast<const void*>(Save() + kFlagsOffset), kFlagsSize);
        Log("story sync: Continue Playing: the host's story is copied over ours at the next room load");
        Note(2, g);
    } else {
        g_leftToLoad = true;
        Log("story sync: Load: our save is left as it is; to the title screen");
        Note(3, g);
    }
}

void StorySyncNoteGummiClear(int record) {
    if (g_on && !g_host && record >= 0 && record < kGummiRecords) g_gummiClears |= 1ull << record;
}

bool StorySyncHostPast(std::uint8_t world, std::uint8_t room) { return HostPastVersion(world, room); }

void StorySyncOnLeave() {
    if (!g_on || g_host) return;
    g_gummiClears = 0;
    if (g_accepted || g_differs) Log("story sync: to the title screen: the 'different save' pick is dropped");
    g_accepted = g_differs = false;
    g_checkedSinceLoad = false;
    g_aheadSince = 0;
    g_leftToLoad = true;  // until the next room load, the next save's first
}

void StorySyncDebugChest(int bit) {
    if (!g_on || g_host || !g_chestTake) {
        Log("story sync: test chest %d: only in the friend's game with its chest hook", bit);
        return;
    }
    __try {
        if (bit < 0) {
            int shown = 0;
            for (int i = 0; i > bit; --i) shown += ShowItem(1);
            Log("story sync: test: %d item boxes queued", shown);
            return;
        }
        std::uintptr_t row = ChestRow(static_cast<std::uint16_t>(bit));
        if (!row) {
            Log("story sync: test chest %d: no treasure row", bit);
            return;
        }
        Log("story sync: test chest %d: opened through the game's chest take", bit);
        HookChestTake(row);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("story sync: test chest %d: exception", bit);
    }
}

void StorySyncDebugOpen(int bit) {
    if (!g_on || !g_openChest) {
        Log("story sync: test open %d: no chest open hook", bit);
        return;
    }
    __try {
        std::uintptr_t chest = ChestActor(ChestRow(static_cast<std::uint16_t>(bit)));
        std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
        if (!chest || !sora) {
            Log("story sync: test open %d: no chest object of it in this room", bit);
            return;
        }
        Log("story sync: test open %d: 'Open' on our chest object %p (flags 0x%X)", bit, reinterpret_cast<void*>(chest),
            ReadAt<std::uint32_t>(chest + kChestFlags));
        HookOpenChest(chest, sora);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("story sync: test open %d: exception", bit);
    }
}

}  // namespace kh2coop
