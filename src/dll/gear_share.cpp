// Donald's and Goofy's gear, one set shared by both players (TODO 3.26; docs/GEAR_SHARE_PLAN.md; DECISIONS row
// 'Donald's and Goofy's weapons, armor and accessories are one set').
//
// The block: a companion's weapon (record +0), armor and accessory counts (+0x10, +0x11) and slots (+0x14, +0x24,
// 8 u16 each). Item slots and abilities stay each save's own. Only the player whose own menu makes a change pays: the
// game's menu moves the old piece into that player's bag and the new one out at the confirm (F1277); the other game
// only writes the slots.
//
// One editor at a time, decided by the host (rules 1-3 of the plan):
//   - "KH2e", both ways, raw, on any change and every second: which companions this player is editing (its slot
//     screen or a pick list of it, F1276, held 0.5 s after it closes so the compaction lands inside, L2314), each
//     companion's block, the client's edit counters, the host's owner, echo and epoch per companion, the client's
//     synced epochs, a packet counter. Nothing is sent or applied unless our save is in play (kInField 1 for half a
//     second: at the title the records hold the new-game defaults while kNow keeps the last room, F1286).
//   - Host: its own player editing takes the companion at once; a client editing it takes it when nobody has it and
//     the client has synced to our epoch. While the client has it, its block's slots (never the counts) go into our
//     record at each new edit, which we echo; it lets go once it stops editing and its last edit is echoed. A change
//     to our block while nobody has it (a Game Over reload, a Continue, the story's strip) starts a new epoch.
//   - Client: the host's block is the shared set; we write it (slots and counts) whenever we don't hold that
//     companion. A resync, the only time our bag gets anything from us: the first host block, a new host epoch, our
//     block changed with nobody of ours editing (our own reload), or edits of ours the host never echoed (a link lost
//     mid-edit). Then each piece of ours the host's block lacks goes into our bag (one that doesn't fit is lost, your
//     pick), then the host's block is written. Without the per-player tags (step C) every piece of ours counts as
//     ours, so a resync can leave a piece twice; never none.
//   - What comes from the other PC is checked first: each item exists and fits its slot (a staff for Donald's weapon,
//     a shield for Goofy's, armor, accessory), the counts at most 8, and the client's counts equal ours.
// The guards (step A1, F1283-F1285): in this game's Start menu a companion the other player has can't be picked
// (exe+0x34EE00) or switched onto (exe+0x356760, RT / LT), its pick lists' confirms are refused unless we hold it,
// and its slot screen or pick list steps back (-2 from the list input, gummi_flight.cpp's hook): a slot screen shows
// the record as it was on entry and a swap pays the record's live piece (F1278).
// Step B, the look (your picks 2026-12-11): on our member list a companion the other player has draws dimmed and,
// with the cursor on him, the help bar says who is changing his gear. Step D, the other player's change shows here:
// stats at our menu's close (the game's own rebuild, F1291) or at once with none open, the weapon model at our menu's
// close, and a companion left over his AP loses his last abilities (your pick).
// Step C1, per-player tags (rule 10, your pick 2026-12-10): each companion's record +0x100..+0x102 holds one bit per
// piece (the weapon, 8 armors, 8 accessories), set = the other player's from this save's point of view, and +0x103 a
// check of the gear they describe (F1280: saved and loaded with the slot); a check that doesn't match (an older build,
// GEAR_SHARE=0, a save from before co-op) makes every piece the save's own. Our menu's pieces are ours, the other
// game's come with their tags flipped, and a change by anything else keeps each piece's tag by slot, then by item
// id, the rest ours (any doubt: ours, so a resync can only refund a piece twice, never lose one). A resync refunds
// only our own pieces the host's set lacks: the host's went back with the host's own revert.
// Step C2, the story's strip (rule 9, your picks 2026-12-12): each game strips its own Goofy at the jump after Demyx
// (F1299, F1300) and banks every piece, the other player's too; found by its effect, each game takes the other
// player's pieces back out of its bag (their owner's game banks them), and the client waits for the host's strip.
// Nothing here is kept across frames but our own values: the party list, the screen and the records are read anew.
// TODO 3.27 (docs/ABILITY_SHARE_PLAN.md): each companion's kit (companion_kit.hpp: his abilities' equipped bits by id,
// Customize, Auto-Reload by item) rides the same packet and lock. The lock covers his Abilities (16-19) and Customize
// (26-33) screens too; the host grants him only to a client whose kit is the same as ours, the host alone trims abilities
// over his AP, and a kit either side refuses turns kit sharing off for him (both games, until that game's next load)
// while his gear stays shared.
// TODO 3.29 (docs/WORLD_COMPANION_SHARE_PLAN.md): the nine world companions (records 5-13) too, by the same rules, each
// only while both games list him: this world's companion, read from its party entry every frame. A world companion's
// weapon never changes (F1339): a block with another one is refused, and his weapon is never anyone's piece (tag 0).
// GEAR_SHARE=0 in kh2coop.ini turns it off (both PCs).

#include "gear_share.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdio>
#include <cstring>

#include "avatar_link.hpp"
#include "common.hpp"
#include "companion_kit.hpp"
#include "game.hpp"
#include "link_menu.hpp"
#include "story_sync.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kMemberPick = 0x34EE00;  // (row) -> bool: the member list's pick allowed (F1283)
constexpr std::uint8_t kMemberPickBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0xD9};
constexpr std::uintptr_t kSlotCheck = 0x356760;  // (code) -> bool: screen 2's RT / LT (-10, -11), a pick list's confirm (F1284)
constexpr std::uint8_t kSlotCheckBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74};
constexpr int kBack = -2;                            // the list input's back (F1285)
constexpr int kNextMember = -10, kPrevMember = -11;  // RT / LT on screen 2: the next / previous row, wrapping (F1284)
constexpr int kMaxMembers = 8;
constexpr int kItemList = 9;  // a member's item-slot pick list (F1276)

constexpr std::uint32_t kMagic = 0x6532484B;  // "KH2e"
constexpr std::uint16_t kVersion = 4;  // 2: the tags (step C1); 3: the kits (3.27); 4: entries by record (3.29)
constexpr std::uint64_t kResendMs = 1000, kFreshMs = 3000;
constexpr int kHoldFrames = 30;   // 'editing' holds this long after the member's screens close (the compaction, L2314)
constexpr int kKickFrames = 60;   // the back step after our write into the member whose screens are up (F1278)
constexpr int kCompanions = 12;  // per-companion state, kept across worlds: records 2-13 at c - 2 (4 has no slots)
constexpr std::uintptr_t kRecordSize = 0x114;
constexpr std::uintptr_t kArmorCount = 0x10, kAccCount = 0x11, kArmors = 0x14, kAccs = 0x24;
constexpr int kSlots = 8;
constexpr std::uint8_t kStaff = 3, kShield = 4, kArmor = 14, kAccessory = 15;  // an item row's +2 type (OpenKH Item.Type)
enum Owner : std::uint8_t { kNobody = 0, kHostHas = 1, kClientHas = 2 };

#pragma pack(push, 1)
struct Block {
    std::uint16_t weapon;
    std::uint8_t armorCount, accCount;
    std::uint16_t armor[kSlots], acc[kSlots];
};
constexpr int kEntries = 3;  // Donald, Goofy, this game's ally or empty (TODO 3.29)
// One companion the sender lists (docs/WORLD_COMPANION_SHARE_PLAN.md 'The packet').
struct Entry {
    std::uint8_t record;   // 0 an empty entry, else 2, 3 or 5-13
    std::uint8_t flags;    // kFlagEditing, kFlagKitOff
    Block block;
    std::uint16_t edits;   // client: its edit counter
    std::uint16_t echo;    // host: the client's edit counter applied
    std::uint16_t epoch;   // host
    std::uint16_t synced;  // client: the host epoch it resynced to
    std::uint8_t owner;    // host: Owner
    std::uint32_t tags;    // the tags of block from the sender's point of view (bit set = the receiver's piece)
    kit::Kit kit;          // 3.27
};
struct Packet {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint32_t seq;
    std::uint8_t fromHost, valid;
    Entry entry[kEntries];
};
#pragma pack(pop)
static_assert(sizeof(Entry) == 259 && sizeof(Packet) == 793, "packet v4's size (WORLD_COMPANION_SHARE_PLAN.md)");
constexpr std::uint8_t kFlagEditing = 1;  // we're in his screens
constexpr std::uint8_t kFlagKitOff = 2;   // we turned his kit sharing off (our own reasons only)

using PFN_Check = bool(__fastcall*)(int);
PFN_Check g_realMemberPick = nullptr;
PFN_Check g_realSlotCheck = nullptr;
bool g_on = false, g_host = false;
int g_testStrip = 0;  // debug command 33: the record whose strip's effect our next frame makes (+ 0x100: late drop)
int g_testDrop = 0;   // ... a world companion's entry drop still due (FORCED FAILURE CASE), at g_testDropAt
std::uint64_t g_testDropAt = 0;
int g_testHoldMs = 0;
std::uint64_t g_holdingSince = 0;  // KH2COOP_TEST_GEAR_EPOCH_HOLD_MS (client): a new host epoch taken late
int g_testLock = 0;  // debug command 32: the record id the bench treats as the other player's
bool g_testNoBack = false;
int g_logs = 0;
int g_backScreen = -1;  // the screen we last stepped back from (one log line each)

// Ours.
int g_hold[kCompanions] = {};          // frames 'editing' still holds for each companion
int g_kick[kCompanions] = {};          // frames the back step still runs after our write
Block g_last[kCompanions] = {};        // each block as we last saw or wrote it
bool g_lastKnown[kCompanions] = {};
std::uint32_t g_seq = 0;
Packet g_sent{};
std::uint64_t g_sentAt = 0;
// Host.
std::uint8_t g_owner[kCompanions] = {};
// The epochs start from the clock (GearShareInit): a restarted host's differ.
std::uint16_t g_echo[kCompanions] = {}, g_epoch[kCompanions] = {};
// Client.
std::uint16_t g_edits[kCompanions] = {}, g_synced[kCompanions] = {};
bool g_syncedKnown[kCompanions] = {}, g_resync[kCompanions] = {};
bool g_syncedOnce[kCompanions] = {};  // since our game started: a restarted host clears g_syncedKnown, not this
Block g_refused[kCompanions] = {};  // the host's block last refused (one log line each)
// 3.27, the kits. Ours.
kit::Kit g_lastKit[kCompanions] = {};  // each kit as we last saw or wrote it
bool g_lastKitKnown[kCompanions] = {};
bool g_kitOff[kCompanions] = {};       // we refused a kit: not shared until our next load
bool g_kitOffSeen[kCompanions] = {};   // the state last logged
bool g_kitHooks = false;     // the Abilities and Customize checks hooked: no lock, no kit sharing
bool g_testKitOff = false;   // KH2COOP_TEST_KIT_OFF=1: the bench's forced case
bool g_kitKick[kCompanions] = {};      // a kit write into the member our kit screens show: back out until 15 / 25
std::uint32_t g_kitWroteFor[kCompanions] = {};  // client: the host kit we last wrote, how often in a row, and when last
int g_kitWrites[kCompanions] = {};
std::uint64_t g_kitWroteAt[kCompanions] = {};
constexpr std::uint64_t kKitRewriteMs = 3000;  // writes of one host set further apart are a new change here, not a loop
std::uint64_t g_grantWait[kCompanions] = {};    // host: since when the client asks with a kit unlike ours
constexpr std::uint64_t kKitWaitMs = 5000;
// 3.27 step C: free AP and the cap (docs/ABILITY_SHARE_PLAN.md 'Free AP, the cap and the host's trim').
std::uint16_t g_ourFree[kCompanions] = {};    // this frame's, as sent (unknown until the first in play: GearShareInit)
std::uint16_t g_theirFree[kCompanions] = {};  // the other game's, when it may count
bool g_maxApStale[kCompanions] = {};         // we wrote his gear: his sheet's max AP waits for our rebuild
// No sheet of his out: his record up to the abilities his max AP was read with.
std::uint8_t g_reserveKey[kCompanions][0x54] = {};
int g_reserveMax[kCompanions] = {};
bool g_reserveKnown[kCompanions] = {};
bool g_testApUnknown = false;      // KH2COOP_TEST_AP_UNKNOWN=1: ours sent unknown (the bench's forced case)
std::uint64_t g_stampOff[kCompanions] = {};  // since when the other game's free AP comes with pieces unlike ours
bool g_stampSaid[kCompanions] = {};
std::uint16_t g_capAbility = 0;    // the ability whose row a confirm on 16 opened 17-19 for, its record word and member
int g_capIndex = -1;
int g_capFor = 0;
kit::Kit g_fitsFor[kCompanions] = {};        // the other game's kit last checked, and the answer
const char* g_fitsWhy[kCompanions] = {};
bool g_fitsKnown[kCompanions] = {};
kit::Kit g_trimOurs[kCompanions] = {}, g_trimTheirs[kCompanions] = {};  // host: what its trim last looked at
int g_trimCap[kCompanions] = {};
bool g_trimKnown[kCompanions] = {};
int g_apLogs = 0, g_kitOffLogs = 0;
// The other game's newest packet.
Packet g_peer{};
bool g_peerKnown = false;
std::uint64_t g_peerAt = 0;

std::uintptr_t Exe(std::uintptr_t rva) { return ExeBase() + rva; }

template <class... A>
void Note(const char* fmt, A... a) {
    if (g_logs++ < 300) Log(fmt, a...);
}

const char* Name(int c) {
    static const char* const kNames[] = {"Sora",  "Donald", "Goofy",            "Mickey", "Auron", "Mulan", "Aladdin",
                                         "Jack Sparrow", "Beast", "Jack Skellington", "Simba", "Tron", "Riku"};
    return c >= 1 && c <= 13 ? kNames[c - 1] : "?";
}

// The companions whose gear and kit are shared, the one test for them: Donald, Goofy and the nine world companions
// (records 5-13, TODO 3.29); Mickey (4) has no slots. Each is shared only while both games list him (Listed).
bool HasSlots(int c) { return c == 2 || c == 3 || (c >= 5 && c <= 13); }

// The open camp screen, -1 with no party list (the screen's value is stale then, L2300).
int Screen() {
    std::uintptr_t list = 0;
    std::int32_t s = -1;
    return ReadAny(Exe(game::kPartyList), &list) && list && ReadAny(Exe(game::kCampScreen), &s) ? s : -1;
}

int MemberCount() {
    std::uintptr_t list = 0;
    std::int32_t n = 0;
    return ReadAny(Exe(game::kPartyList), &list) && list && ReadAny(list, &n) && n > 0 && n <= kMaxMembers ? n : 0;
}

// The record id of party list row `row` (F799, L2316: entry k at +8 + 0x20 k, its record id at +2), 0 if none.
int RecordOfRow(int row) {
    std::uintptr_t list = 0;
    std::int16_t id = 0;
    if (row < 0 || row >= MemberCount() || !ReadAny(Exe(game::kPartyList), &list)) return 0;
    return ReadAny(list + 0xA + 0x20 * row, &id) ? id : 0;
}

int MemberRow() {
    std::int16_t row = -1;
    return ReadAny(Exe(game::kCampMember), &row) ? row : -1;
}

bool OnMemberScreens(int s) { return s == 2 || (s >= 5 && s <= 9); }

// TODO 3.27: a companion's Abilities screens (16-19) and Customize screens (26-33), whose member lists are 15 and 25.
bool OnKitScreens(int s) { return (s >= 16 && s <= 19) || (s >= 26 && s <= 33); }

constexpr std::uint16_t kFormBits = 0x1 | 0x2 | 0x4 | 0x8 | 0x10 | 0x20 | 0x80;  // list +0: Sora's form rows (exe+0x35EE10)

// Camp screen `s`'s saved row plus its scroll, -1 unread (F1309).
int SavedRow(int s) {
    std::int16_t row = 0, scroll = 0;
    return ReadAny(Exe(game::kCampCursors + 2 * s), &row) && ReadAny(Exe(game::kCampScrolls + 2 * s), &scroll) ? row + scroll
                                                                                                              : -1;
}

// Sora's form rows in the Abilities lists (the list's +0 bits, F1308), -1 with no list.
int FormRows() {
    std::uintptr_t list = 0;
    std::uint16_t bits = 0;
    if (!ReadAny(Exe(game::kAbilityList), &list) || !list || !ReadAny(list, &bits)) return -1;
    int n = 0;
    for (std::uint32_t b = bits & kFormBits; b; b &= b - 1) ++n;
    return n;
}

// The party row (0 Sora) that row `row` of member list `list` stands for, -1 none: Abilities' (15) counts Sora, his form
// rows, then the others; Customize's (25) is the party row (F1309).
int PartyRowOfList(int list, int row) {
    if (row < 0) return -1;
    if (list == 25) return row;
    const int forms = FormRows();
    if (forms < 0) return -1;
    return row == 0 ? 0 : row <= forms ? -1 : row - forms;
}

// The party row camp screen `s` is on: 2-9 screen 1's saved row, 16-19 15's, 26-33 25's (they follow RT / LT, F1314).
int PartyRowNow(int s) {
    if (s >= 2 && s <= 9) return MemberRow();
    if (s >= 16 && s <= 19) return PartyRowOfList(15, SavedRow(15));
    if (s >= 26 && s <= 33) return PartyRowOfList(25, SavedRow(25));
    return -1;
}

int MemberNow(int s) { return RecordOfRow(PartyRowNow(s)); }

// The companion (2, 3) whose slot screen, pick list, Abilities or Customize screen is open in our menu now, else 0
// (F1276, 3.27). Screens 2-9: a pick list's INFORMATION dialog is 4 (F1287), 3 and 6 aren't known, so they hold the
// claim too (the back step and the confirm refusal stay on the benched screens). The member lists (1, 15, 25) never
// claim. Square on the slots opens 16 with 15's saved row on the same member (F1322).
int EditingNow() {
    const int s = Screen();
    if ((s < 2 || s > 9) && !OnKitScreens(s)) return 0;
    const int id = MemberNow(s);
    return HasSlots(id) ? id : 0;
}

// Our save is in play: in the field for half a second in a row (world_sync.cpp; F1286), so a load's first frames never
// count (one sample can't tell whether the records or the in-field byte come first).
bool InPlay() { return WorldSyncSaveInPlay(); }

bool PeerFresh() { return g_peerKnown && GetTickCount64() - g_peerAt < kFreshMs && g_peer.valid; }

// ---- TODO 3.29: who is listed. A companion is shared in a frame only when both games' packets list him. ----
bool g_listed[kCompanions] = {};      // this game lists him: set at the start of each in-play frame, sent as is
bool g_listedLast[kCompanions] = {};  // ... in the in-play frame before
bool g_peerKitOff[kCompanions] = {};  // the other game's kit-off flag for him, from its last packet listing him
int g_testUnlist = 0;                 // debug command 32 + 0x200 (bench): the record this game doesn't list
int g_ally = 0;                       // this world's companion this in-play frame (AllyHere), 0 none: never kept
int g_testAllyRead = 0;               // KH2COOP_TEST_ALLY_READ=1|2 (bench): his place reads as -1 / -2 (RecordInPlace)

// The record id in place `slot` of a party entry, found as the game's exe+0x3E3680 does (L2354) but with each 'none'
// its own answer: 0 an empty place (0x12), -1 no member object, -2 no object row.
int RecordInPlace(std::uint32_t entry, int slot) {
    const int member = entry >> (8 * slot) & 0x1F;
    if (member == 0x12) return 0;
    std::uint16_t obj = 0, id = 0;
    if (!ReadAny(Exe(game::kCharObjects) + 2 * member, &obj) || !obj) return -1;
    const std::uintptr_t row = reinterpret_cast<std::uintptr_t(__fastcall*)(std::uint32_t)>(Exe(game::kObjectEntry))(obj);
    return row && ReadAny(row + 0x4C, &id) ? id : -2;  // the row's +0x4C (OpenKH 'Neo Status')
}

// This world's companion: the first of places 1-3 of this world's party entry (in the party or on the bench) holding
// a record 5-13 (F1341), 0 with none. A place that can't be read (no member object, no object row) lists nobody from
// it, said once per kind.
int AllyHere() {
    const auto* at = reinterpret_cast<const std::uint8_t*(__fastcall*)(int)>(Exe(game::kPartyEntry))(-1);
    std::uint32_t entry = 0;
    if (!at || !ReadAny(reinterpret_cast<std::uintptr_t>(at), &entry)) return 0;
    for (int k = 1; k < 4; ++k) {
        int c = RecordInPlace(entry, k);
        if (g_testAllyRead && c >= 5 && c <= 13) c = -g_testAllyRead;
        if (c == -1 || c == -2) {
            static bool s_said[2] = {};
            if (!s_said[-c - 1])
                Log("gear share: this world's party place %d has %s: nobody listed from it", k,
                    c == -1 ? "no member object" : "no object row");
            s_said[-c - 1] = true;
        } else if (c >= 5 && c <= 13) {
            return c;
        }
    }
    return 0;
}

// This game lists companion c this in-play frame: Donald and Goofy always, a world companion while he is this
// world's (g_ally, read at the frame's start).
bool ListedNow(int c) { return HasSlots(c) && (c == 2 || c == 3 || c == g_ally) && c != g_testUnlist; }
bool Listed(int c) { return HasSlots(c) && g_listed[c - 2]; }
// Our own tracking of him (last block and epoch bump, tags, the strip snapshot): listed now or in the in-play frame
// before, so a change on the frame he leaves the listing is still seen (F1345).
bool Tracked(int c) { return HasSlots(c) && (g_listed[c - 2] || g_listedLast[c - 2]); }

const Entry* EntryOf(const Packet& p, int c) {
    for (const Entry& e : p.entry)
        if (e.record == c) return &e;
    return nullptr;
}

// The other game's entry for companion c in its newest packet, null unless both games list him: every read of the
// other game goes through here. Whether it is fresh is the link's (PeerFresh).
const Entry* PeerOf(int c) { return g_peerKnown && Listed(c) ? EntryOf(g_peer, c) : nullptr; }

// One game lists a companion and the other not for 5 s on a fresh link (a door or a strip a frame apart is normal,
// F1300): said once until they agree again (the plan's Known limits).
std::uint64_t g_apartSince[kCompanions] = {};
bool g_apartSaid[kCompanions] = {};

void ApartFrame() {
    const std::uint64_t now = GetTickCount64();
    for (int i = 0; i < kCompanions; ++i) {
        if (!HasSlots(2 + i) || !PeerFresh() || g_listed[i] == (EntryOf(g_peer, 2 + i) != nullptr)) {
            g_apartSince[i] = 0;
            g_apartSaid[i] = false;
            continue;
        }
        if (!g_apartSince[i]) g_apartSince[i] = now;
        if (now - g_apartSince[i] > 5000 && !g_apartSaid[i]) {
            g_apartSaid[i] = true;
            Log("gear share: %s listed by %s game only for 5 s: not shared until both list him", Name(2 + i),
                g_listed[i] ? "our" : "the other");
        }
    }
}

// Companion i's kit isn't shared: no hooks, the bench's forced case, or either game refused one since its last load.
bool KitOff(int i) {
    return !g_kitHooks || g_testKitOff || g_kitOff[i] || g_peerKitOff[i];
}

// The other player has companion `c` (2, 3, 5-13): this game's player may not open it.
bool OtherHas(int c) {
    if (!HasSlots(c)) return false;
    if (c == g_testLock) return true;
    const Entry* e = PeerOf(c);
    if (!e) return false;  // not listed by both: nobody else has him
    const int i = c - 2;
    if (g_host) return g_owner[i] == kClientHas;
    return PeerFresh() && g_peer.fromHost && e->owner == kHostHas;
}

// This game's player may change companion `c`'s gear now. The client only once the host names it as the editor and
// it has synced to the host's set.
bool MayEdit(int c) {
    if (!HasSlots(c)) return true;
    if (c == g_testLock) return false;
    const int i = c - 2;
    if (g_host) return g_owner[i] != kClientHas;
    const Entry* e = PeerOf(c);  // not listed by both: our confirms on him buzz until he is
    return e && PeerFresh() && g_peer.fromHost && e->owner == kClientHas && g_syncedKnown[i] && g_synced[i] == e->epoch;
}

std::uint8_t* Rec(int c) { return reinterpret_cast<std::uint8_t*>(Exe(game::kSoraRecord + kRecordSize * (c - 1))); }

// The records are in the exe image's data, always mapped (peer_sora.cpp).
Block ReadBlock(int c) {
    const std::uint8_t* r = Rec(c);
    Block b{};
    std::memcpy(&b.weapon, r, 2);
    b.armorCount = r[kArmorCount];
    b.accCount = r[kAccCount];
    std::memcpy(b.armor, r + kArmors, sizeof(b.armor));
    std::memcpy(b.acc, r + kAccs, sizeof(b.acc));
    return b;
}

// ---- Step C1: the tags ----
constexpr std::uintptr_t kTags = 0x100, kTagCheck = 0x103;  // u24 tag bits, u16 check (F1280, L2321)
constexpr int kPieces = 1 + 2 * kSlots;                     // bit 0 the weapon, 1-8 the armors, 9-16 the accessories
constexpr std::uint32_t kTagMask = (1u << kPieces) - 1;
std::uint32_t g_tags[kCompanions] = {};
Block g_tagBlock[kCompanions] = {};  // the block g_tags describe
bool g_tagKnown[kCompanions] = {};   // false after a load: tags come only from the record then

// Piece k of a block within its counts, 0 for none.
std::uint16_t Piece(const Block& b, int k) {
    if (k == 0) return b.weapon;
    if (k <= kSlots) return k - 1 < b.armorCount ? b.armor[k - 1] : 0;
    return k - 1 - kSlots < b.accCount ? b.acc[k - 1 - kSlots] : 0;
}

std::uint32_t Occupied(const Block& b) {
    std::uint32_t m = 0;
    for (int k = 0; k < kPieces; ++k)
        if (Piece(b, k)) m |= 1u << k;
    return m;
}

// The check stored with the tags: the block's bytes hashed (FNV-1a) to 16 bits, never 0 (a record from before co-op
// holds 0 there).
std::uint16_t Check(const Block& b) {
    std::uint32_t h = 2166136261u;
    const auto* p = reinterpret_cast<const std::uint8_t*>(&b);
    for (std::size_t k = 0; k < sizeof(Block); ++k) h = (h ^ p[k]) * 16777619u;
    const auto c = static_cast<std::uint16_t>(h ^ (h >> 16));
    return c ? c : 1;
}

// The record's tags of block `b`, 0 when its check doesn't match (all ours).
std::uint32_t StoredTags(int c, const Block& b) {
    const std::uint8_t* r = Rec(c);
    std::uint16_t k = 0;
    std::memcpy(&k, r + kTagCheck, 2);
    if (k != Check(b)) return 0;
    return (r[kTags] | r[kTags + 1] << 8 | r[kTags + 2] << 16) & Occupied(b);
}

// The tags of `now` from `was` and its `tags`: the same item in the same slot keeps its tag, then an item matched by
// id to a piece of `was` not yet matched takes that one's (an own one first), the rest are ours (clear). `matched`
// gets the pieces of `now` matched to one of `was`.
std::uint32_t Retag(const Block& was, std::uint32_t tags, const Block& now, std::uint32_t* matched = nullptr) {
    bool used[kPieces] = {}, done[kPieces] = {};
    std::uint32_t out = 0;
    for (int k = 0; k < kPieces; ++k)
        if (Piece(now, k) && Piece(now, k) == Piece(was, k)) {
            out |= tags & (1u << k);
            used[k] = done[k] = true;
            if (matched) *matched |= 1u << k;
        }
    for (int own = 1; own >= 0; --own)  // own matches first: a doubt stays ours
        for (int k = 0; k < kPieces; ++k) {
            if (done[k] || !Piece(now, k)) continue;
            for (int j = 0; j < kPieces; ++j)
                if (!used[j] && Piece(was, j) == Piece(now, k) && ((tags >> j & 1) == 0) == (own == 1)) {
                    out |= (tags >> j & 1) << k;
                    used[j] = done[k] = true;
                    if (matched) *matched |= 1u << k;
                    break;
                }
        }
    return out;
}

// The other game's tags as ours: its pieces are ours and ours its (the same slots: the blocks are the same).
std::uint32_t Flip(std::uint32_t theirs, const Block& b) { return ~theirs & Occupied(b) & kTagMask; }

// The tags of the other game's block `now` written here over ours (`was`, `tags`): its tags flipped, except that a
// piece we held as ours and still there (matched as Retag does) stays ours. A game whose tags fell back to all its own
// (a check that didn't match) must not make our pieces its own: at its revert we would refund nothing.
std::uint32_t Merge(const Block& was, std::uint32_t tags, const Block& now, std::uint32_t theirTags) {
    std::uint32_t matched = 0;
    const std::uint32_t carried = Retag(was, tags, now, &matched);
    return Flip(theirTags, now) & ~(matched & ~carried);
}

bool RetagSelfCheck() {
    Block a{}, b{};
    a.weapon = b.weapon = 0x4B;
    a.armorCount = b.armorCount = 2;
    a.accCount = b.accCount = 3;
    a.armor[0] = 0x10, a.armor[1] = 0x11;  // armor 0x10 ours, 0x11 theirs (bit 2)
    a.acc[1] = 0x30, a.acc[2] = 0x31;      // accessory 0x30 theirs (bit 10), 0x31 ours
    const std::uint32_t t = 1u << 2 | 1u << 10;
    b.armor[0] = 0x11, b.armor[1] = 0x10;  // swapped
    b.acc[0] = 0x30, b.acc[1] = 0x31;      // compacted
    const bool one = Retag(a, t, b) == (1u << 1 | 1u << 9);
    b.acc[2] = 0x32;  // a new piece: ours
    const bool two = Retag(a, t, b) == (1u << 1 | 1u << 9);
    Block c = a, d = a;
    c.acc[1] = 0x31;  // 0x31 twice: slot 1 theirs, slot 2 ours
    d.acc[1] = 0, d.acc[2] = 0x31;  // one taken off: the one left in slot 2 keeps its own tag
    const bool three = Retag(c, 1u << 10, d) == 0;
    Block e = a;
    e.acc[0] = 0x32;  // the other game's new piece in an empty slot
    const bool four = Merge(a, t, a, 0) == t &&                  // it says all its own: ours stay ours
                      Merge(a, t, e, 0) == (t | 1u << 9) &&      // its new piece is its
                      Merge(a, t, a, 1u << 2) == (1u << 10);     // a piece we held as its, it says ours: ours
    return one && two && three && four;
}

void WriteTags(int c, const Block& b, std::uint32_t t) {
    std::uint8_t* r = Rec(c) + kTags;
    t &= Occupied(b);
    if (c >= 5) t &= ~1u;  // a world companion's weapon never changes (F1339): never the other player's piece
    r[0] = static_cast<std::uint8_t>(t), r[1] = static_cast<std::uint8_t>(t >> 8), r[2] = static_cast<std::uint8_t>(t >> 16);
    const std::uint16_t k = Check(b);
    std::memcpy(Rec(c) + kTagCheck, &k, 2);
    g_tags[c - 2] = t;
    g_tagBlock[c - 2] = b;
    g_tagKnown[c - 2] = true;
}

// Each frame in play: the tags kept up with the record. Stored tags whose check matches stand (a load brings its
// own); else the block changed since: retag from what we last knew (nothing after a load: all ours).
void TagsFrame() {
    for (int c = 2; c < 2 + kCompanions; ++c) {
        if (!Tracked(c)) continue;
        const int i = c - 2;
        const Block b = ReadBlock(c);
        std::uint16_t k = 0;
        std::memcpy(&k, Rec(c) + kTagCheck, 2);
        if (k == Check(b)) {
            g_tags[i] = StoredTags(c, b);
            g_tagBlock[i] = b;
            g_tagKnown[i] = true;
            continue;
        }
        const std::uint32_t t = g_tagKnown[i] ? Retag(g_tagBlock[i], g_tags[i], b) : 0;
        if (t) Note("gear share: %s's gear changed here: tags carried by slot and item (%05X)", Name(c), t);
        WriteTags(c, b, t);
    }
}

struct HexText {
    char s[2 * sizeof(Block) + 1];
};
HexText Hex(const Block& b) {
    HexText t{};
    const auto* p = reinterpret_cast<const std::uint8_t*>(&b);
    for (std::size_t k = 0; k < sizeof(Block); ++k) std::snprintf(t.s + 2 * k, 3, "%02x", p[k]);
    return t;
}

bool Same(const Block& a, const Block& b) { return std::memcmp(&a, &b, sizeof(Block)) == 0; }

bool SameSlots(const Block& a, const Block& b) {
    return a.weapon == b.weapon && std::memcmp(a.armor, b.armor, sizeof(a.armor)) == 0 &&
           std::memcmp(a.acc, b.acc, sizeof(a.acc)) == 0;
}

std::uintptr_t ItemRow(std::uint16_t item) {
    return item ? reinterpret_cast<std::uintptr_t(__fastcall*)(int)>(Exe(game::kItemRecord))(item) : 0;
}

std::uint8_t ItemType(std::uint16_t item) {
    const std::uintptr_t row = ItemRow(item);
    std::uint8_t type = 0xFF;
    return row && ReadAny(row + 2, &type) ? type : 0xFF;
}

// A block from the other PC fits companion `c`: real items of the right type, within the counts.
bool Fits(const Block& b, int c, const char** why) {
    *why = nullptr;
    if (b.armorCount > kSlots || b.accCount > kSlots) *why = "a count over 8";
    else if (c >= 5 && b.weapon != ReadBlock(c).weapon) *why = "the weapon isn't his own: it never changes, F1339";
    else if (c < 5 && ItemType(b.weapon) != (c == 2 ? kStaff : kShield)) *why = "the weapon isn't its kind";
    for (int k = 0; k < kSlots && !*why; ++k) {
        if (b.armor[k] && (k >= b.armorCount || ItemType(b.armor[k]) != kArmor)) *why = "an armor slot";
        else if (b.acc[k] && (k >= b.accCount || ItemType(b.acc[k]) != kAccessory)) *why = "an accessory slot";
    }
    return !*why;
}

// ---- Step D: the other player's change shows here (rule 7) ----
// The stats: the camp menu's close rebuilds a field companion's sheet from his record (F1291); after it, or at once
// with no menu open, we rebuild it once more the way an item use does (L2337) and read his max AP there. The weapon
// model: a pending swap row in our open menu (L2010), made at its close; with none open it changes at the next room
// load (3.22's pick builds the record's). The AP trim (your pick 2026-12-11): a companion we wrote with more
// abilities on than his max AP (sheet +0x18E, L2336) loses his last ones until he fits, once the other player is done
// with him and our menu is closed (so a swap made in two steps costs nothing).
constexpr std::uintptr_t kSheetMaxAp = 0x18E;
constexpr std::uintptr_t kAbilities = 0x54;  // 80 u16, top bit = equipped
constexpr int kAbilityCount = 80;
constexpr std::uint16_t kEquipped = 0x8000, kAutoLimit = 0x1A1;
constexpr std::uintptr_t kAbilityCost = 7;  // an ability's item row: its AP cost (L2336)
bool g_rebuild[kCompanions] = {};                    // we wrote that companion: rebuild his sheet, trim his abilities
bool g_sheetWait[kCompanions] = {};                  // that rebuild waits for the fight's end (SheetWaits): said once

bool MenuOpen() { return ReadAt<std::uint8_t>(Exe(game::kOpenMenu)) != 0xFF; }

void AddWeaponRow(int c, std::uint16_t item) {
    std::uintptr_t swaps = 0, snap = 0;  // both live only while a camp menu is open; the add reads them unchecked
    if (!MenuOpen() || !ReadAny(Exe(game::kWeaponSwaps), &swaps) || !swaps || !ReadAny(Exe(game::kWeaponSnapshot), &snap) ||
        !snap) {
        Note("gear share: %s's new weapon 0x%X: no menu open, his model changes at the next room", Name(c), item);
        return;
    }
    reinterpret_cast<void(__fastcall*)(int, int, std::int16_t, void*)>(Exe(game::kWeaponSwapAdd))(
        c, 0, static_cast<std::int16_t>(item), nullptr);
    Note("gear share: %s's new weapon 0x%X: his model swaps at our menu's close", Name(c), item);
}

// Rebuilds companion `c`'s sheet from his record (L2337): his max AP, or -1 with no sheet to be had.
int RebuildSheet(int c) {
    std::int32_t free = 0;
    // The acquire takes a free sheet when he has none: never with the pool empty (it would index below it).
    if (!ReadAny(Exe(game::kSheetsFree), &free) || free < 1) return -1;
    const std::uintptr_t sheet = reinterpret_cast<std::uintptr_t(__fastcall*)(int)>(Exe(game::kSheetAcquire))(c);
    std::uint16_t ap = 0;
    const bool read = sheet && ReadAny(sheet + kSheetMaxAp, &ap);
    if (sheet) reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(Exe(game::kSheetRelease))(sheet);
    return read ? ap : -1;
}

int AbilityCost(std::uint16_t a) {
    const std::uintptr_t row = ItemRow(static_cast<std::uint16_t>(a & ~kEquipped));
    std::uint8_t cost = 0;
    return row && ReadAny(row + kAbilityCost, &cost) ? cost : 0;
}

bool On(std::uint16_t a) { return (a & kEquipped) && (a & ~kEquipped); }

// ---- 3.27 step C: free AP and the host's trim (docs/ABILITY_SHARE_PLAN.md 'Free AP, the cap and the host's trim') ----
constexpr std::uint8_t kAbilityType = 19;  // an item row's +2 for an ability (OpenKH Item.Type)

bool IsAbility(std::uint16_t id) { return ItemType(id) == kAbilityType; }

// The other game's kit is safe to apply (nullptr), else why not; checked again only when its bytes change.
const char* PeerKitBad(int i, const kit::Kit& k) {
    if (!g_fitsKnown[i] || std::memcmp(&g_fitsFor[i], &k, offsetof(kit::Kit, freeAp)) != 0) {
        g_fitsFor[i] = k;
        g_fitsWhy[i] = kit::Fits(k, IsAbility);
        g_fitsKnown[i] = true;
    }
    return g_fitsWhy[i];
}

bool KitShared(int i) {
    const Entry* e = PeerOf(2 + i);
    return e && !KitOff(i) && PeerFresh() && !PeerKitBad(i, e->kit);
}

// Companion c's own stat sheet, read only (no rebuild, no user taken): the pool's in-use sheet with his id, the one the
// game's find takes (L1977, F308); 0 with none.
std::uintptr_t OwnSheet(int c) {
    constexpr int kPoolSheets = 80;
    constexpr std::uintptr_t kSheetSize = 0x278;
    static_assert((game::kSheetPoolEnd - game::kSheetPool) / kSheetSize == kPoolSheets, "the pool's 80 sheets");
    std::int32_t freeCount = 0;
    if (!ReadAny(Exe(game::kSheetsFree), &freeCount) || freeCount < 0 || freeCount > kPoolSheets) return 0;
    bool isFree[kPoolSheets] = {};
    for (int k = 0; k < freeCount; ++k) {  // the free indices (i32) start at the pool's end
        std::int32_t at = -1;
        if (!ReadAny(Exe(game::kSheetPoolEnd) + 4 * k, &at)) return 0;
        if (at >= 0 && at < kPoolSheets) isFree[at] = true;
    }
    for (int k = 0; k < kPoolSheets; ++k) {
        const std::uintptr_t sheet = Exe(game::kSheetPool) + kSheetSize * k;
        std::int32_t id = 0, users = 0;
        if (!isFree[k] && ReadAny(sheet + game::kSheetChar, &id) && id == c && ReadAny(sheet + game::kSheetUsers, &users) && users > 0)
            return sheet;
    }
    return 0;
}

// In a fight a companion with no sheet of his own gets none built: the pool is the enemies' too (F652). A rebuild
// waiting on this stays in g_rebuild, so AfterWrites does it whole once the fight is over.
bool SheetWaits(int c) { return ReadExe<std::uint32_t>(game::kBattle) && !OwnSheet(c); }

// Max AP of companion i with no sheet out (in reserve he has none outside the menu, F1325): a sheet built from his
// record and given back (RebuildSheet, F1296), again only when his record before the abilities (level, AP Boost,
// pieces) changes; never in a fight (the pool is the enemies' too, F652) nor with a menu open. -1 when not to be had.
int ReserveMaxAp(int i) {
    static_assert(sizeof g_reserveKey[0] == kAbilities, "his record up to the abilities");
    const std::uint8_t* rec = Rec(2 + i);
    if (g_reserveKnown[i] && !std::memcmp(rec, g_reserveKey[i], kAbilities)) return g_reserveMax[i];
    if (MenuOpen() || ReadExe<std::uint32_t>(game::kBattle)) return -1;
    const int max = RebuildSheet(2 + i);
    if (max <= 0) return -1;
    std::memcpy(g_reserveKey[i], rec, kAbilities);  // taken after the build: a write of its own is never a change
    g_reserveMax[i] = max;
    g_reserveKnown[i] = true;
    return max;
}

// A free AP's stamp: the worn pieces it was read with (never the counts: two saves' can differ), to 16 bits.
std::uint16_t SlotStamp(const Block& b) {
    std::uint32_t h = 2166136261u;
    const auto mix = [&h](const void* p, std::size_t n) {
        for (std::size_t k = 0; k < n; ++k) h = (h ^ static_cast<const std::uint8_t*>(p)[k]) * 16777619u;
    };
    mix(&b.weapon, sizeof(b.weapon));
    mix(b.armor, sizeof(b.armor));
    mix(b.acc, sizeof(b.acc));
    return static_cast<std::uint16_t>(h ^ (h >> 16));
}

// Our free AP for companion i: his max AP (his own sheet's +0x18E, F1296, or ReserveMaxAp's with none) less what his equipped abilities only we have
// cost (0x1A1, any the other kit lacks), at least 0. Unknown on any doubt: the host never trims on it. A kit write
// leaves his max AP as it was (it follows his level and pieces, L2336); only a gear write of ours makes it wait.
std::uint16_t OurFreeAp(int i, int* maxAp) {
    const int c = 2 + i;
    if (g_testApUnknown || !KitShared(i) || g_maxApStale[i]) return kit::kUnknownAp;
    const std::uintptr_t sheet = OwnSheet(c);
    std::uint16_t onSheet = 0;
    const int max = sheet ? (ReadAny(sheet + kSheetMaxAp, &onSheet) ? onSheet : 0) : ReserveMaxAp(i);
    if (max <= 0) return kit::kUnknownAp;
    *maxAp = max;
    const int own = kit::Cost(Rec(c), PeerOf(c)->kit, false, AbilityCost);  // KitShared: listed by both
    return static_cast<std::uint16_t>(max > own ? max - own : 0);
}

// The other game's free AP for companion i when it may count: from a game synced to the host's epoch, read with the
// pieces he wears here. Pieces unlike ours for 5 s are logged once.
std::uint16_t TheirFreeAp(int i) {
    if (!KitShared(i)) return kit::kUnknownAp;
    const Entry& e = *PeerOf(2 + i);
    const kit::Kit& k = e.kit;
    const bool synced = g_host ? e.synced == g_epoch[i] : g_syncedKnown[i] && g_synced[i] == e.epoch;
    if (k.freeAp == kit::kUnknownAp || !synced) return kit::kUnknownAp;
    if (k.apStamp == SlotStamp(ReadBlock(2 + i))) {
        g_stampOff[i] = 0;
        g_stampSaid[i] = false;
        return k.freeAp;
    }
    const std::uint64_t now = GetTickCount64();
    if (!g_stampOff[i]) g_stampOff[i] = now;
    if (now - g_stampOff[i] > 5000 && !g_stampSaid[i]) {
        g_stampSaid[i] = true;
        Log("gear share: %s: the other game's free AP comes with pieces unlike his here for 5 s: not counted", Name(2 + i));
    }
    return kit::kUnknownAp;
}

// The lower known free AP of companion i, -1 with neither known.
int Cap(int i) {
    const std::uint16_t a = g_ourFree[i], b = g_theirFree[i];
    if (a == kit::kUnknownAp) return b == kit::kUnknownAp ? -1 : b;
    return b == kit::kUnknownAp || a < b ? a : b;
}

int ApOrUnknown(std::uint16_t v) { return v == kit::kUnknownAp ? -1 : v; }

// Once a frame in play: both free AP values, a change logged (the bench reads them).
void ApFrame() {
    for (int c = 2; c < 2 + kCompanions; ++c) {
        if (!HasSlots(c)) continue;
        const int i = c - 2;
        int max = 0;
        const std::uint16_t ours = OurFreeAp(i, &max), theirs = TheirFreeAp(i);
        if ((ours != g_ourFree[i] || theirs != g_theirFree[i]) && g_apLogs++ < 300)
            Log("gear share: %s's free AP: ours %d (max AP %d), the other game's %d (-1 unknown)", Name(2 + i),
                ApOrUnknown(ours), max, ApOrUnknown(theirs));
        g_ourFree[i] = ours;
        g_theirFree[i] = theirs;
    }
}

// Host, his kit shared, nobody on him and our menu closed: shared abilities costing more than the lower known free AP
// lose the last ones (your pick: the host trims, both follow; never on an unknown value). Looked at again only when his
// kit, the other kit or the cap changed.
void HostTrim(int i) {
    const int c = 2 + i;
    const int cap = Cap(i);
    if (cap < 0) {
        g_trimKnown[i] = false;
        return;
    }
    const Entry* e = PeerOf(c);
    if (!e) return;  // a known cap comes only with his kit shared: listed by both
    const kit::Kit& theirs = e->kit;
    const kit::Kit ours = kit::Read(Rec(c));
    constexpr std::size_t kBytes = offsetof(kit::Kit, freeAp);
    if (g_trimKnown[i] && g_trimCap[i] == cap && !std::memcmp(&g_trimOurs[i], &ours, kBytes) &&
        !std::memcmp(&g_trimTheirs[i], &theirs, kBytes))
        return;
    g_trimKnown[i] = true;
    g_trimCap[i] = cap;
    g_trimOurs[i] = ours;
    g_trimTheirs[i] = theirs;
    const int used = kit::Cost(Rec(c), theirs, true, AbilityCost);
    if (used <= cap) return;
    std::uint16_t off[kit::kAbilities];
    const int n = kit::Trim(Rec(c), theirs, cap, AbilityCost, off);
    for (int k = 0; k < n; ++k)
        Note("gear share: %s's shared abilities are over the lower free AP (%d of %d; ours %d, the other game's %d): his "
             "ability 0x%X turned off", Name(c), used, cap, ApOrUnknown(g_ourFree[i]), ApOrUnknown(g_theirFree[i]), off[k]);
    if (!n) return;
    if (SheetWaits(c))
        g_rebuild[i] = true;  // AfterWrites builds it after the fight
    else
        RebuildSheet(c);  // the sheet's abilities follow the record (L2337)
    g_lastKit[i] = g_trimOurs[i] = kit::Read(Rec(c));  // our own write: never a change
    Note("gear share: %s trimmed: his shared abilities' AP %d of %d", Name(c),
         kit::Cost(Rec(c), theirs, true, AbilityCost), cap);
}

void AfterWrites() {
    if (MenuOpen()) return;  // its close rebuilds first (F1291)
    for (int c = 2; c < 2 + kCompanions; ++c) {
        if (!Listed(c)) continue;  // a write in his last listed frame keeps his rebuild for when he is listed again
        const int i = c - 2;
        if (OtherHas(c) || g_hold[i]) continue;
        const bool shared = KitShared(i);
        if (!g_rebuild[i]) {
            if (g_host && shared) HostTrim(i);  // a free AP changed with no write of ours (step C)
            continue;
        }
        if (SheetWaits(c)) {
            if (!g_sheetWait[i])
                Log("gear share: %s's sheet waits for the fight's end (none of his own; the pool is the enemies' too)",
                    Name(c));
            g_sheetWait[i] = true;
            if (g_host && shared) HostTrim(i);  // the record's trim needs no sheet
            continue;
        }
        g_rebuild[i] = false;
        const bool late = g_sheetWait[i];
        g_sheetWait[i] = false;  // cleared even when no sheet is to be had: a later rebuild is no longer the fight's
        const int maxAp = RebuildSheet(c);
        if (maxAp <= 0) {
            Note("gear share: %s's sheet not rebuilt (none to be had): his stats wait for the next room", Name(c));
            continue;
        }
        if (late) Log("gear share: %s's sheet rebuilt after the fight: max AP %d", Name(c), maxAp);
        g_maxApStale[i] = false;
        auto* ab = reinterpret_cast<std::uint16_t*>(Rec(c) + kAbilities);
        int used = 0;
        for (int k = 0; k < kAbilityCount; ++k)
            if (On(ab[k])) used += AbilityCost(ab[k]);
        const int was = used;
        // With his kit shared (3.27) only the host trims, against both games' free AP (HostTrim, from the next frame).
        if (shared) {
            Note("gear share: %s's sheet rebuilt from the shared set: max AP %d, his abilities' AP %d%s", Name(c), maxAp,
                 used, g_host ? "" : " (the host trims)");
            continue;
        }
        for (int k = kAbilityCount - 1; k >= 0 && used > maxAp; --k) {
            if (!On(ab[k])) continue;
            used -= AbilityCost(ab[k]);
            Note("gear share: %s is over his AP (%d of %d): his ability 0x%X turned off", Name(c), was, maxAp,
                 ab[k] & ~kEquipped);
            ab[k] = static_cast<std::uint16_t>(ab[k] & ~kEquipped);
        }
        if (used != was) {
            RebuildSheet(c);  // the sheet's abilities follow the record (L2337)
            g_lastKit[i] = kit::Read(Rec(c));  // our own write: never a change
        }
        Note("gear share: %s's sheet rebuilt from the shared set: max AP %d, his abilities' AP %d", Name(c), maxAp, used);
    }
}

// ---- 3.27: the kits (docs/ABILITY_SHARE_PLAN.md 'The lock') ----
void TurnKitOff(int i, const char* whose, const char* why) {
    if (g_kitOff[i]) return;
    g_kitOff[i] = true;  // once per companion and load: its own line, never lost under Note's cap
    Log("gear share: %s's abilities and Customize are no longer shared until our next load: %s kit refused (%s); his "
        "gear still is", Name(2 + i), whose, why);
}

// After any kit write of ours: his sheet follows (L2337), the write is never a change of ours, and a kit screen of his
// open here shows a copy made on entry: back out of it.
void KitWritten(int c) {
    const int i = c - 2;
    g_rebuild[i] = true;
    g_lastKit[i] = kit::Read(Rec(c));
    g_lastKitKnown[i] = true;
    if (EditingNow() == c && OnKitScreens(Screen())) g_kitKick[i] = true;
}

// A slot our menu just refilled: the game cleared its Auto-Reload (F1316); it takes the shared setting of its item and
// place from the other game's kit instead, so the clear is never an edit.
void KitRefill(int c) {
    const int i = c - 2;
    const Entry* e = PeerOf(c);
    if (!e || KitOff(i) || !g_lastKitKnown[i] || !PeerFresh() || PeerKitBad(i, e->kit)) return;
    const kit::Kit now = kit::Read(Rec(c));
    std::uint32_t slots = 0;
    for (int k = 0; k < kit::kSlots; ++k)
        if (now.item[k] && now.item[k] != g_lastKit[i].item[k]) slots |= 1u << k;
    if (slots && kit::ApplyReload(Rec(c), e->kit, slots))
        Note("gear share: %s's refilled item slots (%02X) take the shared Auto-Reload", Name(c), slots);
}

// Host: a client edit's kit, whatever its gear did (kit twin 1).
void TakeClientKit(int c, const Entry& e) {
    const int i = c - 2;
    if (KitOff(i)) return;
    if (const char* bad = PeerKitBad(i, e.kit)) return TurnKitOff(i, "the client's", bad);
    if (kit::Same(Rec(c), c, e.kit)) return;
    kit::Apply(Rec(c), c, e.kit);
    KitWritten(c);
    Note("gear share: the client's change to %s's abilities or Customize applied (edit %u)", Name(c), e.edits);
}

// Host: the client may have companion c only with the same kit as ours (or none shared); it waits 5 s at most.
bool KitReady(int c, const Entry& e) {
    const int i = c - 2;
    if (KitOff(i)) return true;
    if (const char* bad = PeerKitBad(i, e.kit)) {
        TurnKitOff(i, "the client's", bad);
        return true;
    }
    if (kit::Same(Rec(c), c, e.kit)) {
        g_grantWait[i] = 0;
        return true;
    }
    const std::uint64_t now = GetTickCount64();
    if (!g_grantWait[i]) {
        g_grantWait[i] = now;
        Note("gear share: the client asks for %s with abilities or Customize unlike ours: the grant waits for its kit", Name(c));
    } else if (now - g_grantWait[i] > kKitWaitMs) {
        TurnKitOff(i, "the client's", "still unlike ours 5 s after its ask");
        return true;
    }
    return false;
}

// Client, with nobody of ours on him: the host's kit when ours isn't the same (kit twin 2); a write that doesn't stick
// twice within 3 s turns it off (no write loop; a level-up's new ability later under the same host set is no loop).
void FollowHostKit(int c, const Entry& e) {
    const int i = c - 2;
    if (KitOff(i)) return;
    const kit::Kit& h = e.kit;
    if (const char* bad = PeerKitBad(i, h)) return TurnKitOff(i, "the host's", bad);
    if (kit::Same(Rec(c), c, h)) return;
    const std::uint32_t hash = kit::Hash(h);
    const std::uint64_t now = GetTickCount64();
    if (hash != g_kitWroteFor[i] || now - g_kitWroteAt[i] > kKitRewriteMs) {
        g_kitWroteFor[i] = hash;
        g_kitWrites[i] = 0;
    }
    g_kitWroteAt[i] = now;
    if (g_kitWrites[i] >= 2) return TurnKitOff(i, "the host's", "written twice and it didn't stick");
    ++g_kitWrites[i];
    kit::Apply(Rec(c), c, h);
    KitWritten(c);
    Note("gear share: %s takes the host's abilities and Customize (write %d of this set)", Name(c), g_kitWrites[i]);
}

// Writes `b` into companion `c`'s record: the slots, and the counts when `counts`, its tags from the other game's
// `theirTags` flipped, our own pieces still there kept ours (step C1). Only the other game's set comes here: the stats and the model follow (step D).
void WriteBlock(int c, const Block& b, bool counts, std::uint32_t theirTags) {
    std::uint8_t* r = Rec(c);
    std::uint16_t weapon = 0;
    std::memcpy(&weapon, r, 2);
    if (weapon != b.weapon && b.weapon) AddWeaponRow(c, b.weapon);
    g_rebuild[c - 2] = true;
    g_maxApStale[c - 2] = true;  // his max AP follows the pieces at our rebuild (AfterWrites)
    if (EditingNow() == c && OnKitScreens(Screen())) g_kitKick[c - 2] = true;  // their lists show the old max AP
    std::memcpy(r, &b.weapon, 2);
    std::memcpy(r + kArmors, b.armor, sizeof(b.armor));
    std::memcpy(r + kAccs, b.acc, sizeof(b.acc));
    if (counts) {
        r[kArmorCount] = b.armorCount;
        r[kAccCount] = b.accCount;
    }
    g_last[c - 2] = ReadBlock(c);
    WriteTags(c, g_last[c - 2], g_tagKnown[c - 2] ? Merge(g_tagBlock[c - 2], g_tags[c - 2], g_last[c - 2], theirTags)
                                                  : Flip(theirTags, g_last[c - 2]));
    if (EditingNow() == c) g_kick[c - 2] = kKickFrames;  // its screen shows the old record: out of it (F1278)
}

// Our own pieces in `ours` (within its counts, tags `tags`) that `theirs` lacks, as a multiset: into our bag. The
// shared set's pieces are matched against our pieces of the other player first, so a doubt refunds ours. The other
// player's piece is refunded only when it's our save that was just loaded: we may have swapped it out into a bag that
// load threw away (your pick 2026-12-23: never lost, a doubled piece is accepted). Else the host took it back itself.
void Refund(int c, const Block& ours, std::uint32_t tags, const Block& theirs, bool ourLoad) {
    std::uint16_t keep[kPieces];
    bool matched[kPieces] = {};
    for (int k = 0; k < kPieces; ++k) keep[k] = Piece(theirs, k);
    for (int other = 1; other >= 0; --other)
        for (int k = 0; k < kPieces; ++k) {
            if (!Piece(ours, k) || ((tags >> k & 1) != 0) != (other == 1)) continue;
            for (int j = 0; j < kPieces; ++j)
                if (keep[j] == Piece(ours, k)) {
                    keep[j] = 0;  // the shared set has it too
                    matched[k] = true;
                    break;
                }
        }
    for (int k = 0; k < kPieces; ++k) {
        if (!Piece(ours, k) || matched[k]) continue;
        if ((tags >> k & 1) && !ourLoad) {
            Note("gear share: %s's 0x%X isn't in the host's set: the host's piece, gone with its revert", Name(c),
                 Piece(ours, k));
            continue;
        }
        const bool added = StorySyncAddToBag(Piece(ours, k));
        Note("gear share: %s's 0x%X isn't in the host's set: %s", Name(c), Piece(ours, k),
             added ? "into our bag" : "LOST (our bag can't take it: 99 already, or no item add)");
    }
}

// ---- Step C2: the story's strip (rule 9) ----
// Only on a frame that changed a companion's gear with nobody of ours editing and no write of ours, against the last
// in-play frame (across a jump only if he left the party: a reload's bag may rise too): every slot emptied, the weapon
// and the counts kept, and each gone item's bag count up by its pieces (or stopped at 99). Then the other player's pieces
// come back out of our bag, our own first counted against what the bag got (a doubt stays ours).
constexpr std::uint8_t kItemTakeBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0xDA, 0xE8};
constexpr std::uint64_t kStripWaitMs = 15000;
bool g_takeOk = false;     // the take's bytes as expected (init)
std::uint32_t g_frame = 0;  // GearShareFrame's calls, from 1: the snapshots' stamps
std::uint32_t g_snapFrame[kCompanions] = {};  // the frame each companion's snapshot below was taken in play, 0 none
int g_snapWorld[kCompanions] = {};             // ... its world, and whether he was in that world's party then
bool g_snapInParty[kCompanions] = {};
std::uint32_t g_playFrame = 0, g_prevPlay = 0;  // this in-play frame's g_frame, and the one before it
Block g_snapBlock[kCompanions] = {};
std::uint32_t g_snapTags[kCompanions] = {};
int g_snapBag[kCompanions][kPieces] = {};  // the bag count of each piece of g_snapBlock
bool g_stripWait[kCompanions] = {};        // client: our strip seen, the host's set not taken until its epoch moves on
std::uint64_t g_stripAt[kCompanions] = {};

int BagCount(std::uint16_t item) {
    const std::uintptr_t row = ItemRow(item);
    std::uint16_t at = 0;
    std::uint8_t n = 0;
    return row && ReadAny(row + 0x12, &at) && ReadAny(Exe(game::kBag) + at, &n) ? n : -1;
}

// Pure: the pieces of `was` (bit k = piece k) to take back when the gear became `now`, with each piece's bag count
// before (`bagWas`) and now (`bagNow`); `*strip` says whether it looked like the strip at all.
std::uint32_t StripTakes(const Block& was, std::uint32_t tags, const int* bagWas, const int* bagNow, const Block& now,
                         bool* strip) {
    *strip = false;
    if (was.weapon != now.weapon || was.armorCount != now.armorCount || was.accCount != now.accCount) return 0;
    bool any = false;
    for (int k = 1; k < kPieces; ++k) {
        if (Piece(now, k)) return 0;  // a piece left on: not the strip
        any = any || Piece(was, k);
    }
    if (!any) return 0;
    std::uint32_t take = 0, seen = 0;
    for (int k = 1; k < kPieces; ++k) {
        const std::uint16_t item = Piece(was, k);
        if (!item || (seen >> k & 1)) continue;
        int own = 0, theirs = 0;
        std::uint32_t mine = 0;  // the other player's pieces of this item
        for (int j = k; j < kPieces; ++j)
            if (Piece(was, j) == item) {
                seen |= 1u << j;
                if (tags >> j & 1) ++theirs, mine |= 1u << j;
                else ++own;
            }
        if (bagWas[k] < 0 || bagNow[k] < 0) return 0;
        const int rose = bagNow[k] - bagWas[k];
        if (rose != own + theirs && !(bagNow[k] == 99 && rose >= 0 && rose < own + theirs)) return 0;
        for (int left = rose - own, j = k; left > 0 && j < kPieces; ++j)  // what the bag got beyond our own pieces
            if (mine >> j & 1) take |= 1u << j, --left;
    }
    *strip = true;
    return take;
}

bool StripSelfCheck() {
    Block w{}, e{};
    w.weapon = e.weapon = 0x8C;
    w.armorCount = e.armorCount = 3;
    w.accCount = e.accCount = 1;
    w.armor[0] = 0x45, w.armor[1] = 0x11C, w.armor[2] = 0x11C;  // 0x11C twice: slot 2 ours, slot 3 theirs
    w.acc[0] = 0x26;                                           // theirs (bit 9)
    const std::uint32_t t = 1u << 3 | 1u << 9;
    int was[kPieces] = {}, now[kPieces] = {};
    auto counts = [&](int a45, int a11c, int a26) {
        now[1] = was[1] + a45, now[2] = now[3] = was[2] + a11c, now[9] = was[9] + a26;
    };
    bool s = false;
    counts(1, 2, 1);
    const bool one = StripTakes(w, t, was, now, e, &s) == (1u << 3 | 1u << 9) && s;  // all banked: theirs back
    was[2] = was[3] = 98;
    counts(1, 1, 1);  // 98 -> 99: one 0x11C banked, the other lost at the cap: the doubt stays ours
    const bool two = StripTakes(w, t, was, now, e, &s) == 1u << 9 && s;
    was[2] = was[3] = 0;
    Block p = e;
    p.armor[0] = 0x45;  // one piece left on: not the strip
    counts(0, 2, 1);
    const bool three = StripTakes(w, t, was, now, p, &s) == 0 && !s;
    Block q = e;
    q.weapon = 0x8D;  // the weapon changed: not the strip
    counts(1, 2, 1);
    const bool four = StripTakes(w, t, was, now, q, &s) == 0 && !s;
    counts(1, 2, 0);  // a gone piece whose count didn't rise (a reload's bag): not the strip
    const bool five = StripTakes(w, t, was, now, e, &s) == 0 && !s;
    return one && two && three && four && five;
}

// Companion c in this world's party entry (a place 1-3): 1 yes, 0 no, -1 unread.
int InParty(int c) {
    const auto* at = reinterpret_cast<const std::uint8_t*(__fastcall*)(int)>(Exe(game::kPartyEntry))(-1);
    std::uint32_t entry = 0;
    if (!at || !ReadAny(reinterpret_cast<std::uintptr_t>(at), &entry)) return -1;
    for (int k = 1; k < 4; ++k)
        if (RecordInPlace(entry, k) == c) return 1;
    return 0;
}

// At a change nobody of ours made: the strip's effect? Then the other player's pieces come back out of our bag.
bool StripSeen(int c, const Block& now) {
    const int i = c - 2;
    // Only the last in-play frame's snapshot: never one from a past visit.
    if (!g_snapFrame[i] || g_snapFrame[i] != g_prevPlay) return false;
    int bagNow[kPieces];
    for (int k = 0; k < kPieces; ++k) bagNow[k] = Piece(g_snapBlock[i], k) ? BagCount(Piece(g_snapBlock[i], k)) : -1;
    bool strip = false;
    const std::uint32_t take = StripTakes(g_snapBlock[i], g_snapTags[i], g_snapBag[i], bagNow, now, &strip);
    if (!strip) return false;
    // Across out-of-play frames (a jump, a scene) only when he left this world's party meanwhile: the game strips only
    // a leaving member (L2318, F1351); a reload or a Continue that keeps him in it, or an unread entry, never counts.
    const bool gap = g_prevPlay + 1 != g_frame;
    const int world = ReadExe<std::uint8_t>(game::kNow), here = InParty(c);
    if (gap && !(g_snapInParty[i] && world == g_snapWorld[i] && here == 0)) {
        Note("gear share: %s's gear went to our bag across out-of-play frames, but he didn't leave this world's party: "
             "nothing taken (in it then %d, now %d; world 0x%02X then, 0x%02X now)", Name(c), g_snapInParty[i], here,
             g_snapWorld[i], world);
        return false;
    }
    int n = 0;
    for (std::uint32_t t = take; t; t &= t - 1) ++n;
    Note("gear share: %s's armors and accessories went to our bag with nobody on him (the story's strip, F1299%s); the "
         "other player's pieces to take back: %d", Name(c), gap ? ", across a jump: he left the party" : "", n);
    for (int k = 0; k < kPieces; ++k) {
        if (!(take >> k & 1)) continue;
        const std::uint16_t item = Piece(g_snapBlock[i], k);
        if (g_takeOk && ItemRow(item)) {
            reinterpret_cast<void(__fastcall*)(std::uint32_t, int)>(Exe(game::kItemTake))(item, 1);
            Note("gear share: %s's 0x%X is the other player's: out of our bag again (its game banks it): %d left",
                 Name(c), item, BagCount(item));
        } else {
            Note("gear share: %s's 0x%X is the other player's: left in our bag (the item take's bytes differ)", Name(c), item);
        }
    }
    return true;
}

// End of an in-play frame: what the next one's strip check compares with.
void Snapshot() {
    const int world = ReadExe<std::uint8_t>(game::kNow);
    for (int c = 2; c < 2 + kCompanions; ++c) {
        if (!Tracked(c)) continue;
        const int i = c - 2;
        g_snapWorld[i] = world;
        g_snapInParty[i] = InParty(c) == 1;
        g_snapBlock[i] = ReadBlock(c);
        g_snapTags[i] = StoredTags(c, g_snapBlock[i]);
        for (int k = 0; k < kPieces; ++k)
            g_snapBag[i][k] = Piece(g_snapBlock[i], k) ? BagCount(Piece(g_snapBlock[i], k)) : -1;
        g_snapFrame[i] = g_frame;
    }
}

// A world companion out of this world's party entry as the story's strip does it (F1345: (0,3,1,2) -> (0,1,2,18)):
// his place gone, the later places one up, the bench place empty (0x12).
void DropFromEntry(int c) {
    auto* at = reinterpret_cast<std::uint8_t*(__fastcall*)(int)>(Exe(game::kPartyEntry))(-1);
    std::uint32_t entry = 0;
    if (!at || !ReadAny(reinterpret_cast<std::uintptr_t>(at), &entry)) return Note("gear share: TEST strip: no party entry here");
    for (int k = 1; k < 4; ++k) {
        if (RecordInPlace(entry, k) != c) continue;
        for (int j = k; j < 3; ++j) at[j] = at[j + 1];
        at[3] = 0x12;
        return Note("gear share: TEST strip: %s out of this world's party (place %d)", Name(c), k);
    }
    Note("gear share: TEST strip: %s isn't in this world's party: nobody dropped", Name(c));
}

// Debug command 33: the strip's effect on record `c` (its armors and accessories banked, their slots emptied); a world
// companion's abilities unequipped and his entry place dropped too, as the story's (F1338), the drop 3 s late with
// `lateDrop` (FORCED FAILURE CASE: the known limit's record-first order).
void TestStrip(int c, bool lateDrop) {
    std::uint8_t* r = Rec(c);
    const Block b = ReadBlock(c);
    for (int k = 1; k < kPieces; ++k) {
        const std::uint16_t item = Piece(b, k);
        if (!item) continue;
        const bool added = StorySyncAddToBag(item);
        const std::uintptr_t at = k <= kSlots ? kArmors + 2 * (k - 1) : kAccs + 2 * (k - 1 - kSlots);
        std::memset(r + at, 0, 2);
        Note("gear share: TEST strip: %s's 0x%X %s", Name(c), item, added ? "into our bag" : "lost (no add)");
    }
    if (c < 5) return;  // Donald's and Goofy's benches turn their abilities off first themselves
    kit::Kit k = kit::Read(r);
    int off = 0;
    for (std::uint16_t& w : k.ability) off += (w & 0x8000) != 0, w &= 0x7FFF;
    std::memcpy(r + 0x54, k.ability, sizeof(k.ability));  // record +0x54, as the game's strip (no rebuild of ours)
    Note("gear share: TEST strip: %s's %d abilities unequipped", Name(c), off);
    if (!lateDrop) return DropFromEntry(c);
    g_testDrop = c;
    g_testDropAt = GetTickCount64() + 3000;
    Note("gear share: TEST strip: %s leaves the party 3 s late (FORCED FAILURE CASE)", Name(c));
}

void HostFrame() {
    for (int c = 2; c < 2 + kCompanions; ++c) {
        if (!Tracked(c)) continue;
        const int i = c - 2;
        const Entry* e = PeerOf(c);
        const bool fresh = PeerFresh() && !g_peer.fromHost && e;
        KitRefill(c);
        const std::uint8_t was = g_owner[i];
        Block b = ReadBlock(c);
        const bool changed = g_lastKnown[i] && !Same(b, g_last[i]);
        g_last[i] = b;
        g_lastKnown[i] = true;
        std::uint8_t& o = g_owner[i];
        if (changed && was != kHostHas) {  // not our menu nor our write: a reload, a Continue, the story
            StripSeen(c, b);
            ++g_epoch[i];
            Note("gear share: %s's gear changed here with neither menu on it: epoch %u%s", Name(c), g_epoch[i],
                 was == kClientHas ? ", the client lets go and resyncs" : "");
            o = kNobody;
        }
        if (o == kClientHas) {
            if (!fresh) {
                o = kNobody;
                if (e) Note("gear share: the client went quiet: %s is free", Name(c));
                else Note("gear share: %s isn't listed by both games now: he is free", Name(c));
            } else if (e->edits != g_echo[i]) {
                const Block& in = e->block;
                const char* why = nullptr;
                if (in.armorCount != b.armorCount || in.accCount != b.accCount) why = "its counts differ from ours";
                if (!why && Fits(in, c, &why) && !SameSlots(in, b)) {
                    WriteBlock(c, in, false, e->tags);
                    Note("gear share: the client's change to %s applied (edit %u)", Name(c), e->edits);
                } else if (why) {
                    ++g_epoch[i];  // the client resyncs: what it gave comes back to its bag
                    Note("gear share: the client's %s refused (%s): epoch %u", Name(c), why, g_epoch[i]);
                }
                TakeClientKit(c, *e);
                g_echo[i] = e->edits;
            }
            if (o == kClientHas && !(e->flags & kFlagEditing) && g_echo[i] == e->edits) {  // still fresh: e is there
                o = kNobody;
                Note("gear share: the client is done with %s", Name(c));
            }
        } else if (o == kHostHas && !g_hold[i]) {
            o = kNobody;
            Note("gear share: we're done with %s", Name(c));
        }
        if (o == kNobody && g_hold[i]) {
            o = kHostHas;
            Note("gear share: we edit %s", Name(c));
        } else if (o == kNobody && fresh && (e->flags & kFlagEditing) && e->synced == g_epoch[i] && KitReady(c, *e)) {
            o = kClientHas;
            g_echo[i] = e->edits;
            Note("gear share: the client edits %s (its edit %u)", Name(c), g_echo[i]);
        }
        if (!fresh || !(e->flags & kFlagEditing) || o == kClientHas) g_grantWait[i] = 0;
        g_lastKit[i] = kit::Read(Rec(c));
        g_lastKitKnown[i] = true;
    }
}

void ClientFrame() {
    for (int c = 2; c < 2 + kCompanions; ++c) {
        if (!Tracked(c)) continue;
        const int i = c - 2;
        const Entry* e = PeerOf(c);
        const bool fresh = PeerFresh() && g_peer.fromHost && e;
        KitRefill(c);
        const Block b = ReadBlock(c);
        const bool mine = fresh && e->owner == kClientHas;
        // A kit change is an edit only while the host has named us his editor (the item-slot confirms pass ungranted).
        if (g_lastKitKnown[i] && mine && !kit::Same(Rec(c), c, g_lastKit[i])) {
            ++g_edits[i];
            Note("gear share: our menu changed %s's abilities or Customize (edit %u)", Name(c), g_edits[i]);
        }
        g_lastKit[i] = kit::Read(Rec(c));
        g_lastKitKnown[i] = true;
        if (g_lastKnown[i] && !Same(b, g_last[i])) {
            if (mine || g_hold[i]) {
                ++g_edits[i];
                Note("gear share: our menu changed %s's gear (edit %u)", Name(c), g_edits[i]);
            } else {
                g_resync[i] = true;
                Note("gear share: %s's gear changed here with nobody of ours editing: resync", Name(c));
                if (StripSeen(c, b) && g_syncedKnown[i] && e && e->epoch == g_synced[i]) {
                    g_stripWait[i] = true;  // the host's old set still holds the pieces we just banked
                    g_stripAt[i] = GetTickCount64();
                    Note("gear share: %s: we take the host's set only after its own strip (its next epoch), 15 s at most",
                         Name(c));
                }
            }
        }
        g_last[i] = b;
        g_lastKnown[i] = true;
        if (!fresh || mine) continue;  // not listed by both: unechoed edits of ours resync when he is (rule 4)
        if (g_stripWait[i]) {
            const bool moved = e->epoch != g_synced[i];
            if (!moved && GetTickCount64() - g_stripAt[i] < kStripWaitMs) continue;
            g_stripWait[i] = false;
            Note(moved ? "gear share: the host's %s changed too: we take its set"
                       : "gear share: the host's %s didn't change within 15 s of our strip: we take its set (our own "
                         "pieces may now be twice: in our bag and on him)", Name(c));
        }
        FollowHostKit(c, *e);  // apart from the gear: a gear refusal or skip below never holds the kit back
        const Block& h = e->block;
        const bool lost = g_edits[i] != e->echo;  // ours the host never took (a link lost mid-edit)
        const bool resync = !g_syncedKnown[i] || g_synced[i] != e->epoch || g_resync[i] || lost;
        if (!resync && Same(b, h)) continue;
        const char* why = nullptr;
        if (!Fits(h, c, &why)) {
            if (!Same(h, g_refused[i])) Note("gear share: the host's %s refused (%s)", Name(c), why);
            g_refused[i] = h;
            continue;
        }
        if (resync) {
            const std::uint32_t tags = StoredTags(c, b);
            Note("gear share: %s resyncs to the host's set (epoch %u%s%s%s): ours %s, the host's %s; tags ours %05X, "
                 "the host's %05X", Name(c), e->epoch, g_syncedKnown[i] ? "" : ", the first",
                 g_resync[i] ? ", changed here" : "", lost ? ", our edits not taken" : "", Hex(b).s, Hex(h).s, tags,
                 e->tags);
            Refund(c, b, tags, h, !g_syncedOnce[i] || g_resync[i]);
            g_synced[i] = e->epoch;
            g_syncedKnown[i] = g_syncedOnce[i] = true;
            g_resync[i] = false;
            g_edits[i] = e->echo;
        } else {
            Note("gear share: %s takes the host's set", Name(c));
        }
        WriteBlock(c, h, true, e->tags);
    }
}

std::uint16_t g_testVersion = 0;  // KH2COOP_TEST_GEAR_VERSION (bench): the version we send and take instead of kVersion
std::uint16_t Version() { return g_testVersion ? g_testVersion : kVersion; }

// Each frame: the companions we listed at our last in-play frame (the listing and the kits one snapshot: with no
// play, no block nor kit goes).
void Send(bool valid) {
    Packet p{};
    p.magic = kMagic;
    p.version = Version();
    p.build = AvatarLinkBuild();
    p.fromHost = g_host ? 1 : 0;
    p.valid = valid ? 1 : 0;
    int n = 0;
    for (int c = 2; c < 2 + kCompanions && n < kEntries; ++c) {  // Listed: at most 3
        if (!Listed(c)) continue;
        const int i = c - 2;
        Entry& e = p.entry[n++];
        e.record = static_cast<std::uint8_t>(c);
        const Entry* peer = PeerOf(c);
        // The client asks only in step with the host: its resync settles any edit of ours the host didn't take first.
        const bool inStep = g_host || (peer && (peer->owner == kClientHas ||
                                                (g_syncedKnown[i] && !g_resync[i] && g_edits[i] == peer->echo)));
        if (g_hold[i] && inStep) e.flags |= kFlagEditing;
        if (g_testKitOff || g_kitOff[i]) e.flags |= kFlagKitOff;
        if (valid) {
            e.block = ReadBlock(c);
            e.tags = StoredTags(c, e.block);
            e.kit = kit::Read(Rec(c));
            e.kit.freeAp = g_ourFree[i];
            e.kit.apStamp = SlotStamp(e.block);
        }
        e.edits = g_edits[i];
        e.echo = g_echo[i];
        e.epoch = g_epoch[i];
        e.synced = g_synced[i];
        e.owner = g_owner[i];
    }
    const std::uint64_t now = GetTickCount64();
    p.seq = g_sent.seq;
    if (std::memcmp(&p, &g_sent, sizeof(p)) == 0 && now - g_sentAt < kResendMs) return;
    p.seq = ++g_seq;
    g_sent = p;
    g_sentAt = now;
    AvatarLinkSendRaw(&p, static_cast<int>(sizeof(p)));
}

// ---- Step B: the look of a companion the other player has (your picks 2026-12-11) ----
// On our member lists (Items' 1, and TODO 3.27 step D: Abilities' 15 and Customize's 25, the same list widget, L2347)
// his name is dimmed (his row's colour multipliers, F1292, set again after each rebuild of the rows, which makes new
// ones), and with the cursor on him the help bar says who is editing him (our message id through link_menu.cpp's
// lookup; one line on all three, your pick 2026-12-13); the game's own line comes back once he is free, through each
// screen's own setter (L2348). A pick of him buzzes (steps A1, 3.27 A). The rows are read anew each frame, never kept.
constexpr int kMsgGear = 0x7F46;
constexpr std::uintptr_t kRowItems = 0x28, kListRows = 0x16, kRowMult = 0x17C, kBarText = 0x1F8;
constexpr float kDim = 0.5f;
std::uint8_t g_helpText[96];
int g_helpFor = 0;  // the companion our help text names, 0 none

void SetRowMult(std::uintptr_t item, float want) {
    float now = 0;
    // 1.0 only over our own 0.5: never undo another writer's value.
    if (!ReadAny(item + kRowMult, &now) || now == want || (want == 1.0f && now != kDim)) return;
    auto* f = reinterpret_cast<float*>(item + kRowMult);
    f[0] = f[1] = f[2] = want;
}

// The party row that row `row` of member list `s` (1, 15, 25) stands for, -1 none (a form row on 15).
int ListPartyRow(int s, int row) { return s == 1 ? row : PartyRowOfList(s, row); }

void LookFrame() {
    const int s = Screen();
    std::int32_t phase = 0;
    std::uintptr_t widget = 0, rows = 0;
    std::int16_t n = 0;
    if ((s != 1 && s != 15 && s != 25) || !ReadAny(Exe(game::kCampPhase), &phase) || phase != 1 ||
        !ReadAny(Exe(game::kCampList), &widget) || !widget || !ReadAny(widget + kRowItems, &rows) || !rows ||
        !ReadAny(widget + kListRows, &n))
        return;
    // Every camp screen shares the widget: its rows are this list's only when their count is: the party, plus 15's form
    // rows after Sora, plus 1's Stock row last (its help line is the last row's own, exe+0x3508C0).
    const int forms = s == 15 ? FormRows() : 0;
    if (forms < 0 || n != MemberCount() + forms + (s == 1)) {
        static int s_skipped = -1;
        if (s_skipped != s * 100 + n) Note("gear share: the look skips screen %d: %d rows, not its list's", s, n);
        s_skipped = s * 100 + n;
        return;
    }
    for (int k = 0; k < n; ++k) {
        const int id = RecordOfRow(ListPartyRow(s, k));
        std::uintptr_t item = 0;
        if (HasSlots(id) && ReadAny(rows + 8 * k, &item) && item) SetRowMult(item, OtherHas(id) ? kDim : 1.0f);
    }
    std::int16_t cur = 0, scroll = 0;
    std::uintptr_t bar = 0, text = 0;
    if (!ReadAny(widget, &cur) || !ReadAny(widget + 0x12, &scroll) || !ReadAny(Exe(game::kHelpBar), &bar) || !bar ||
        !ReadAny(bar + kBarText, &text))
        return;
    const int id = RecordOfRow(ListPartyRow(s, cur + scroll));
    const int want = OtherHas(id) ? id : 0;
    const bool ours = text == reinterpret_cast<std::uintptr_t>(g_helpText);
    if (want && (!ours || want != g_helpFor)) {
        char line[80];
        std::snprintf(line, sizeof(line), "The %s is editing %s.", g_host ? "Client" : "Host", Name(want));
        LinkMenuEncode(line, g_helpText, sizeof(g_helpText));
        g_helpFor = want;
        reinterpret_cast<void(__fastcall*)(int, char)>(Exe(game::kHelpText))(kMsgGear, 1);
        Note("gear share: the help bar names %s's editor", Name(want));
    } else if (!want && ours) {
        g_helpFor = 0;
        if (s == 1) reinterpret_cast<void(__fastcall*)()>(Exe(game::kMemberHelp))();  // the game's own line for the row
        else if (s == 15) reinterpret_cast<void(__fastcall*)()>(Exe(game::kAbilityHelp))();
        else reinterpret_cast<void(__fastcall*)(int)>(Exe(game::kCustomizeHelp))(1);  // 25's own call passes 1
    }
}

bool __fastcall HookMemberPick(int code) {
    const int s = Screen();
    if (s == 1) {
        const int id = RecordOfRow(code);
        if (OtherHas(id)) {
            Note("gear share: the member list's pick of row %d (record %d) refused: the other player is changing its "
                 "gear (screen %d)", code, id, s);
            return false;
        }
        Note("gear share: the member list's pick of row %d (record %d) on screen %d: the game's check", code, id, s);
    }
    return g_realMemberPick(code);
}

// A confirm on companion item slots: their pick list, or their rows on the slot screen, which follow the weapon, the
// armors and the accessories (the check's code is the row there). Item slots aren't shared (your pick 2026-12-11).
bool ItemSlot(int s, int code) {
    if (s == kItemList) return true;
    const int c = RecordOfRow(MemberRow());
    if (s != 2 || !HasSlots(c)) return false;
    const std::uint8_t* r = Rec(c);
    return code >= 1 + r[kArmorCount] + r[kAccCount];
}

bool __fastcall HookSlotCheck(int code) {
    const int s = Screen();
    if (s == 2 && (code == kNextMember || code == kPrevMember)) {
        const int n = MemberCount(), row = MemberRow();
        const int to = n > 0 && row >= 0 ? (row + (code == kNextMember ? 1 : n - 1)) % n : -1;
        const int id = to >= 0 ? RecordOfRow(to) : 0;
        if (OtherHas(id)) {
            Note("gear share: RT / LT (code %d) from row %d onto row %d (record %d) refused", code, row, to, id);
            return false;
        }
    } else if (OnMemberScreens(s) && code >= 0 && !ItemSlot(s, code) && !MayEdit(RecordOfRow(MemberRow()))) {
        Note("gear share: a confirm on screen %d (code %d) for record %d refused: not ours to edit now", s, code,
             RecordOfRow(MemberRow()));
        return false;
    }
    return g_realSlotCheck(code);
}

// ---- TODO 3.27 (docs/ABILITY_SHARE_PLAN.md): the Abilities and Customize row checks ----
// The kit lock refuses a member list's pick of a companion the other player has, RT / LT onto him, and a confirm or -6
// on his screens unless we may edit him (OtherHas / MayEdit, as the gear's; the debug lock drives both); every other
// code (back -2, -5, -7) passes untouched. With
// KH2COOP_TEST_KIT_HOOKS=1: each new (check, screen, code, answer, member) is logged (every call on 16 and 17, with the
// cursor row's on and cost on 16), RT / LT's target, the calls per screen, and each entry into a companion's Abilities
// list dumps its rows with both costs. The lists are copies the game makes on entry, read only while their screens run.
constexpr std::uintptr_t kAbilityCheck = 0x361620;  // (code) -> bool: the Abilities screens' row check (L2345)
constexpr std::uint8_t kAbilityCheckBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24,
                                               0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x63, 0xF9};
constexpr std::uintptr_t kCustomizeCheck = 0x35C180;  // (code) -> bool: the Customize screens' row check (L2345)
constexpr std::uint8_t kCustomizeCheckBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24,
                                                 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0xF9};
constexpr int kQuickToggle = -6;  // 16's direct toggle, 26 / 27's quick change (L2340, L2341)
PFN_Check g_realAbilityCheck = nullptr;
PFN_Check g_realCustomizeCheck = nullptr;
bool g_kitLog = false;
int g_kitLogs = 0, g_lockLogs = 0;
std::uint64_t g_kitSeen[128] = {};
int g_kitSeenCount = 0;
int g_kitCalls[2] = {};
int g_kitScreen = -1;
int g_kitDumped = 0;  // the record whose Abilities rows this entry dumped

template <class... A>
void KitNote(const char* fmt, A... a) {
    if (g_kitLogs++ < 400) Log(fmt, a...);
}

template <class... A>
void LockNote(const char* fmt, A... a) {  // the lock's own lines: the row dumps never use them up
    if (g_lockLogs++ < 200) Log(fmt, a...);
}

// The record word of companion c the cap is about: `index`, the list row's own, while that word still holds `id` (the
// list is a copy made on entry), else the first copy of `id`; -1 none.
int AbilityWord(int c, std::uint16_t id, int index) {
    const auto* ab = reinterpret_cast<const std::uint16_t*>(Rec(c) + kAbilities);
    if (index >= 0 && index < kAbilityCount && (ab[index] & ~kEquipped) == id) return index;
    for (int k = 0; k < kAbilityCount; ++k)
        if ((ab[k] & ~kEquipped) == id) {
            LockNote("kit cap: %s's row word %d doesn't hold 0x%X: its first copy, word %d, taken", Name(c), index, id,
                     k);
            return k;
        }
    return -1;
}

// The cap (your pick): turning on an ability both saves have is refused when the shared abilities' AP plus its cost
// would pass the lower known free AP. Turning one off, a style, and an ability only we have never are. With an id
// twice (Sparrow's 0x195, F1340) it's about the copy the row stands for, matched with the other game's same copy.
bool OverCap(int c, std::uint16_t id, int index, const char* how) {
    const int i = c - 2;
    const int cap = Cap(i);
    if (cap < 0 || !KitShared(i) || id == kAutoLimit) return false;
    const kit::Kit& theirs = PeerOf(c)->kit;  // KitShared: listed by both
    const int k = AbilityWord(c, id, index);
    const bool on = k >= 0 && On(reinterpret_cast<const std::uint16_t*>(Rec(c) + kAbilities)[k]);
    if (on || !kit::Has(theirs, id, k >= 0 ? kit::Occurrence(Rec(c), k) : 0)) return false;
    const int cost = AbilityCost(id), used = kit::Cost(Rec(c), theirs, true, AbilityCost);
    if (used + cost <= cap) return false;
    LockNote("kit cap: %s's ability 0x%X (%d AP) refused (%s): the shared abilities' AP %d would pass %d (free AP ours "
             "%d, the other game's %d)", Name(c), id, cost, how, used, cap, ApOrUnknown(g_ourFree[i]),
             ApOrUnknown(g_theirFree[i]));
    return true;
}

// The ability of the Abilities list's row under the cursor on 16 (a copy made on entry, read only while 16 runs) and
// its record word; false for none or a row outside the record (index -1: the worn piece's own ability, F1317, never
// shared).
bool CursorAbility(std::uint16_t* id, int* index) {
    std::uintptr_t widget = 0, list = 0;
    std::int16_t cur = 0, scroll = 0;
    std::uint8_t rows = 0;
    std::uint64_t row = 0;
    if (!ReadAny(Exe(game::kCampList), &widget) || !widget || !ReadAny(widget, &cur) || !ReadAny(widget + 0x12, &scroll))
        return false;
    const int r = cur + scroll;
    if (r < 0 || !ReadAny(Exe(game::kAbilityList), &list) || !list || !ReadAny(list + 7, &rows) || r >= rows ||
        !ReadAny(list + 0xC + 8 * r, &row) || static_cast<std::int8_t>(row >> 24) < 0)
        return false;
    *id = static_cast<std::uint16_t>(row);
    *index = static_cast<std::int8_t>(row >> 24);
    return true;
}

// The cap on the Abilities screens of companion c, whose editor we are: triangle's quick change on 16, and any confirm
// on 17-19, the sub-choice a confirm on 16 opened for its row (F1315, F1318; any option there may turn it on).
bool CapRefused(int s, int code, int c) {
    if (s == 16) {
        std::uint16_t id = 0;
        int index = -1;
        const bool known = CursorAbility(&id, &index);
        if (code >= 0) {
            g_capAbility = known ? id : 0;
            g_capIndex = index;
            g_capFor = c;
            return false;
        }
        return code == kQuickToggle && known && OverCap(c, id, index, "triangle on 16");
    }
    return s >= 17 && s <= 19 && code >= 0 && g_capFor == c && g_capAbility &&
           OverCap(c, g_capAbility, g_capIndex, "a confirm on 17-19");
}

// The kit lock's answer to check `check` (0 Abilities, 1 Customize) on screen `s` with `code`: true refuses it.
bool KitRefused(int check, int s, int code) {
    const char* what = check ? "Customize" : "Abilities";
    if (s == 15 || s == 25) {  // a member list's pick: the code is its row
        if (code < 0) return false;
        if (g_kitLog && s == 15 && FormRows() < 0)
            LockNote("kit lock: screen 15's pick of row %d: no Abilities list to count the form rows (the back step "
                     "guards it)", code);
        const int id = RecordOfRow(PartyRowOfList(s, code));
        if (!OtherHas(id)) return false;
        LockNote("kit lock: the %s list's pick of row %d (record %d) refused", what, code, id);
        return true;
    }
    if (!OnKitScreens(s)) return false;
    if (code == kNextMember || code == kPrevMember) {
        if (s != 16 && s != 26 && s != 27) return false;
        // RT / LT step screen 15's rows, Sora's forms included (the list's +6 counts them, F1308), or 25's party rows.
        const int list = s == 16 ? 15 : 25;
        int n = 0;
        if (s == 16) {
            std::uintptr_t rows = 0;
            std::uint8_t count = 0;
            n = ReadAny(Exe(game::kAbilityList), &rows) && rows && ReadAny(rows + 6, &count) ? count : 0;
        } else {
            n = MemberCount();
        }
        const int row = SavedRow(list);
        const int to = n > 0 && row >= 0 && row < n ? (row + (code == kNextMember ? 1 : n - 1)) % n : -1;
        const int id = RecordOfRow(PartyRowOfList(list, to));
        const bool refused = OtherHas(id);
        if (g_kitLog || refused)
            LockNote("kit lock: %s on screen %d from row %d of %d: to row %d (record %d)%s",
                     code == kNextMember ? "RT" : "LT", s, row, n, to, id, refused ? " refused" : "");
        return refused;
    }
    const int id = MemberNow(s);
    if (code < 0 && code != kQuickToggle) return false;
    if (MayEdit(id)) return check == 0 && HasSlots(id) && CapRefused(s, code, id);
    LockNote("kit lock: %s check, a confirm on screen %d (code %d) for record %d refused: not ours to edit now", what, s,
             code, id);
    return true;
}

void KitSeen(int check, bool allowed, int code) {
    const int s = Screen();
    ++g_kitCalls[check];
    if (!g_kitLog) return;
    const int member = MemberNow(s);
    if (s != 16 && s != 17) {  // 16 and 17 log every call (the cap's paths, plan step A)
        const std::uint64_t key = static_cast<std::uint64_t>(check) << 48 | static_cast<std::uint64_t>(s & 0xFF) << 40 |
                                  static_cast<std::uint64_t>(static_cast<std::uint32_t>(code)) << 8 |
                                  static_cast<std::uint64_t>(member & 0x7F) << 1 | (allowed ? 1u : 0u);
        for (int k = 0; k < g_kitSeenCount; ++k)
            if (g_kitSeen[k] == key) return;
        if (g_kitSeenCount < 128) g_kitSeen[g_kitSeenCount++] = key;
    }
    std::uintptr_t widget = 0, list = 0;
    std::int16_t cur = 0, scroll = 0;
    const int rowNow =
        ReadAny(Exe(game::kCampList), &widget) && widget && ReadAny(widget, &cur) && ReadAny(widget + 0x12, &scroll) ? cur + scroll : -1;
    char extra[64] = "";
    std::uint8_t rows = 0;
    std::uint64_t row = 0;
    if (s == 16 && rowNow >= 0 && ReadAny(Exe(game::kAbilityList), &list) && list && ReadAny(list + 7, &rows) &&
        rowNow < rows && ReadAny(list + 0xC + 8 * rowNow, &row))
        std::snprintf(extra, sizeof(extra), "; its id 0x%X on %u cost %u", static_cast<unsigned>(row & 0xFFFF),
                      static_cast<unsigned>(row >> 16 & 0xFF), static_cast<unsigned>(row >> 40 & 0xFF));
    KitNote("kit hooks: %s check, screen %d, code %d: %s (member record %d; saved rows 15 %d, 25 %d; list row %d%s; "
            "forms %d)", check ? "Customize" : "Abilities", s, code, allowed ? "allowed" : "refused", member, SavedRow(15),
            SavedRow(25), rowNow, extra, FormRows());
}

bool __fastcall HookAbilityCheck(int code) {
    if (KitRefused(0, Screen(), code)) {
        KitSeen(0, false, code);
        return false;
    }
    const bool r = g_realAbilityCheck(code);
    KitSeen(0, r, code);
    return r;
}

bool __fastcall HookCustomizeCheck(int code) {
    if (KitRefused(1, Screen(), code)) {
        KitSeen(1, false, code);
        return false;
    }
    const bool r = g_realCustomizeCheck(code);
    KitSeen(1, r, code);
    return r;
}

// Each entry into a member's Abilities list (screen 16 running): its rows, the list's cost (+5) beside the item row's
// (+7, the trim's), and the worn weapon (the rows of record index -1: likely its own ability, plan 'One cost function').
void DumpAbilityRows(int record) {
    std::uintptr_t list = 0;
    std::uint64_t head = 0;
    std::uint32_t counts = 0;
    if (!ReadAny(Exe(game::kAbilityList), &list) || !list || !ReadAny(list, &head) || !ReadAny(list + 8, &counts)) return;
    const int n = (counts & 0xFF) + (counts >> 8 & 0xFF) + (counts >> 16 & 0xFF) + (counts >> 24);
    std::uint16_t weapon = 0;
    if (record >= 1 && record <= 13) ReadAny(Exe(game::kSoraRecord + kRecordSize * (record - 1)), &weapon);
    KitNote("kit hooks: record %d's Abilities list: max AP %u, used %u, %d rows; weapon 0x%X", record,
            static_cast<unsigned>(head >> 16 & 0xFFFF), static_cast<unsigned>(head >> 32 & 0xFFFF), n, weapon);
    for (int r = 0; r < n && r < 100; ++r) {
        std::uint64_t row = 0;
        if (!ReadAny(list + 0xC + 8 * r, &row)) break;
        const auto id = static_cast<std::uint16_t>(row);
        KitNote("kit hooks:   row %d: id 0x%X on %u index %d category %u cost %u (item row +7: %d) style %d", r, id,
                static_cast<unsigned>(row >> 16 & 0xFF), static_cast<std::int8_t>(row >> 24), static_cast<unsigned>(row >> 32 & 0xFF),
                static_cast<unsigned>(row >> 40 & 0xFF), AbilityCost(id), static_cast<std::int8_t>(row >> 48));
    }
}

// Once a frame: the calls per screen, and the dump on entering a member's Abilities list.
void KitLogFrame() {
    if (!g_kitLog) return;
    const int s = Screen();
    if (s != g_kitScreen) {
        if (g_kitCalls[0] || g_kitCalls[1])
            KitNote("kit hooks: screen %d ran %d Abilities and %d Customize checks", g_kitScreen, g_kitCalls[0], g_kitCalls[1]);
        g_kitCalls[0] = g_kitCalls[1] = 0;
        g_kitScreen = s;
    }
    std::int32_t phase = 0;
    if (s == 16 && ReadAny(Exe(game::kCampPhase), &phase) && phase == 1) {
        const int m = MemberNow(16);
        if (m && m != g_kitDumped) DumpAbilityRows(m);
        g_kitDumped = m;
    } else if (s < 16 || s > 19) {
        g_kitDumped = 0;
    }
}

// ---- 3.29 step 0: the ally probe (KH2COOP_TEST_ALLY_PROBE=1, test only; docs/WORLD_COMPANION_SHARE_PLAN.md) ----
bool g_allyProbe = false;

// In play, with our frame count: this world's entry and each place's record when either changes; each world
// companion's equipped abilities and items when they change; a world companion's own sheet once per party entry; one
// on the bench with no sheet, outside a menu and a fight, gets one built and given back (F1326's way), logged.
void AllyProbeFrame() {
    static unsigned frame = 0, lines = 0;
    static std::uint32_t lastEntry = 0xFFFFFFFF;
    static int lastRec[4] = {}, lastWorld = -1, lastOn[14] = {}, lastItems[14] = {}, built = 0, ownSaid = 0;
    static bool counted = false;
    ++frame;
    const auto log = [](const char* fmt, auto... a) { if (lines++ < 400) Log(fmt, a...); };
    const auto* at = reinterpret_cast<const std::uint8_t*(__fastcall*)(int)>(Exe(game::kPartyEntry))(-1);
    std::uint32_t entry = 0;
    std::uint8_t now[3] = {};
    if (!at || !ReadAny(reinterpret_cast<std::uintptr_t>(at), &entry) || !ReadAny(Exe(game::kNow), &now[0]) ||
        !ReadAny(Exe(game::kNow) + 1, &now[1]))
        return;
    int rec[4];
    for (int k = 0; k < 4; ++k) rec[k] = RecordInPlace(entry, k);
    if (entry != lastEntry || now[0] != lastWorld || std::memcmp(rec, lastRec, sizeof rec)) {  // same bytes, other world
        log("ally probe: frame %u, %02X/%02X, entry %02X %02X %02X %02X -> records %d %d %d %d", frame, now[0], now[1],
            entry & 0xFF, entry >> 8 & 0xFF, entry >> 16 & 0xFF, entry >> 24, rec[0], rec[1], rec[2], rec[3]);
        lastEntry = entry, lastWorld = now[0];
        std::memcpy(lastRec, rec, sizeof rec);
        built = ownSaid = 0;
    }
    for (int c = 5; c <= 13; ++c) {  // the equipped abilities (record +0x54) and items (+0x34, under the count +0x12)
        const std::uint8_t* r = Rec(c);
        int on = 0, items = 0;
        for (int k = 0; k < 80; ++k) {
            std::uint16_t w;
            std::memcpy(&w, r + kAbilities + 2 * k, 2);
            on += On(w);
        }
        for (int k = 0; k < r[0x12] && k < kSlots; ++k) items += r[0x34 + 2 * k] || r[0x35 + 2 * k];
        if (counted && (on != lastOn[c] || items != lastItems[c]))
            log("ally probe: frame %u, %02X/%02X, record %d: %d abilities on -> %d, %d items -> %d", frame, now[0], now[1], c,
                lastOn[c], on, lastItems[c], items);
        lastOn[c] = on, lastItems[c] = items;
    }
    counted = true;
    for (int k = 1; k < 4; ++k) {
        const int c = rec[k];
        if (c < 5 || c > 13) continue;
        const std::uintptr_t own = OwnSheet(c);
        if (own && ownSaid != c) {
            std::int32_t id = 0;
            std::uint16_t ap = 0;
            ReadAny(own + 0x260, &id), ReadAny(own + kSheetMaxAp, &ap);
            log("ally probe: record %d in place %d: his own sheet, +0x260 %d, max AP %d", c, k, id, ap);
            ownSaid = c;
        } else if (!own && k == 3 && built != c && !MenuOpen() && !ReadExe<std::uint32_t>(game::kBattle)) {
            const std::int32_t before = ReadExe<std::int32_t>(game::kSheetsFree);
            std::uint8_t was[0x114];
            std::memcpy(was, Rec(c), sizeof was);  // the release writes the sheet back: his record must come out the same
            std::int32_t id = -1, users = -1;
            std::uint16_t ap = 0;
            const std::uintptr_t sheet =
                before < 1 ? 0 : reinterpret_cast<std::uintptr_t(__fastcall*)(int)>(Exe(game::kSheetAcquire))(c);
            if (sheet) {
                ReadAny(sheet + 0x260, &id), ReadAny(sheet + 0x264, &users), ReadAny(sheet + kSheetMaxAp, &ap);
                reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(Exe(game::kSheetRelease))(sheet);
            }
            int diffs = 0, first = -1;
            for (int b = 0; b < static_cast<int>(sizeof was); ++b)
                if (was[b] != Rec(c)[b]) diffs++, first = first < 0 ? b : first;
            log("ally probe: record %d on the bench, no sheet: one built and given back: %s, +0x260 %d, users %d, "
                "max AP %d; the pool's free count %d -> %d; his record: %d bytes changed (first +0x%X)", c,
                sheet ? "built" : "none to be had", id, users, ap, before, ReadExe<std::int32_t>(game::kSheetsFree), diffs,
                first < 0 ? 0 : first);
            built = c;
        }
    }
}

}  // namespace

void GearShareInit(bool host) {
    g_host = host;
    for (int i = 0; i < kCompanions; ++i) {  // all from the clock: a restarted host's differ even when unseen
        g_epoch[i] = static_cast<std::uint16_t>((GetTickCount64() >> 4) | 1);
        g_ourFree[i] = g_theirFree[i] = kit::kUnknownAp;
    }
    g_allyProbe = EnvInt("KH2COOP_TEST_ALLY_PROBE", 0) == 1;
    g_testAllyRead = EnvInt("KH2COOP_TEST_ALLY_READ", 0);
    if (g_testAllyRead != 1 && g_testAllyRead != 2) g_testAllyRead = 0;
    if (g_testAllyRead)
        Log("gear share: TEST setting: this world's companion's place reads as %s (ALLY_READ)",
            g_testAllyRead == 1 ? "no member object" : "no object row");
    if (EnvInt("KH2COOP_GEAR_SHARE", 1) != 1) {
        Log("gear share: off (GEAR_SHARE=0)");
        return;
    }
    g_on = HookFunction(kMemberPick, kMemberPickBytes, sizeof(kMemberPickBytes), reinterpret_cast<void*>(HookMemberPick),
                        reinterpret_cast<void**>(&g_realMemberPick), "gear share: member pick check") &&
           HookFunction(kSlotCheck, kSlotCheckBytes, sizeof(kSlotCheckBytes), reinterpret_cast<void*>(HookSlotCheck),
                        reinterpret_cast<void**>(&g_realSlotCheck), "gear share: slot screen check");
    if (g_on) {  // 3.27 step A: the kit lock (the debug lock alone until step B); gear sharing runs without it
        g_kitLog = EnvInt("KH2COOP_TEST_KIT_HOOKS", 0) == 1;
        const bool kit =
            HookFunction(kAbilityCheck, kAbilityCheckBytes, sizeof(kAbilityCheckBytes), reinterpret_cast<void*>(HookAbilityCheck),
                         reinterpret_cast<void**>(&g_realAbilityCheck), "gear share: Abilities row check") &&
            HookFunction(kCustomizeCheck, kCustomizeCheckBytes, sizeof(kCustomizeCheckBytes),
                         reinterpret_cast<void*>(HookCustomizeCheck), reinterpret_cast<void**>(&g_realCustomizeCheck),
                         "gear share: Customize row check");
        if (g_kitLog || !kit)
            Log("gear share: the Abilities and Customize checks%s%s", g_kitLog ? " logged (TEST setting KIT_HOOKS)" : "",
                kit ? "" : ": a hook FAILED, the kit lock and kit sharing are off");
        g_kitHooks = kit && kit::SelfCheck();
        if (kit && !g_kitHooks) Log("gear share: the kit's self-check FAILED: kit sharing off");
        g_testKitOff = EnvInt("KH2COOP_TEST_KIT_OFF", 0) == 1;
        if (g_testKitOff) Log("gear share: TEST setting: kit sharing off here (KIT_OFF)");
        g_testApUnknown = EnvInt("KH2COOP_TEST_AP_UNKNOWN", 0) == 1;
        g_testVersion = static_cast<std::uint16_t>(EnvInt("KH2COOP_TEST_GEAR_VERSION", 0));
        if (g_testVersion) Log("gear share: TEST setting: our packets say version %u (GEAR_VERSION)", g_testVersion);
        if (g_testApUnknown) Log("gear share: TEST setting: our free AP sent unknown (AP_UNKNOWN)");
    }
    g_takeOk = std::memcmp(reinterpret_cast<const void*>(Exe(game::kItemTake)), kItemTakeBytes, sizeof(kItemTakeBytes)) == 0;
    g_testHoldMs = EnvInt("KH2COOP_TEST_GEAR_EPOCH_HOLD_MS", 0);
    Log("gear share: %s (%s)%s%s%s", g_on ? "on" : "OFF, a hook failed", host ? "host: our set is the shared one" : "client",
        RetagSelfCheck() ? "" : "; the tags' self-check FAILED", StripSelfCheck() ? "" : "; the strip's self-check FAILED",
        g_takeOk ? "" : "; the item take's bytes differ: the strip's pieces stay in our bag");
    if (g_testHoldMs) Log("gear share: TEST setting: a new host epoch is taken %d ms late (GEAR_EPOCH_HOLD_MS)", g_testHoldMs);
}

void GearShareDebugStrip(int record) {
    g_testStrip = record;
    Log("gear share: debug strip: record %d at our next frame%s", record & 0xFF, record & 0x100 ? ", his drop 3 s late" : "");
}

bool GearShareOn() { return g_on; }

void GearShareFrame() {
    if (!g_on) return;
    ++g_frame;
    const int editing = EditingNow();
    const bool kitScreens = OnKitScreens(Screen());
    for (int i = 0; i < kCompanions; ++i) {  // all twelve, shared or not: they wind down while he is away
        if (editing == 2 + i) g_hold[i] = kHoldFrames;
        else if (g_hold[i]) --g_hold[i];
        if (g_kick[i]) --g_kick[i];
        if (!kitScreens) g_kitKick[i] = false;  // out of his kit screens: the kick is done
    }
    const bool valid = InPlay();
    static bool wasValid = false;
    if (valid && !wasValid) {  // a load: its records' own tags only; the kits taken afresh, a refused one tried again
        for (int i = 0; i < kCompanions; ++i) {
            g_tagKnown[i] = g_lastKitKnown[i] = g_kitOff[i] = false;
            g_kitWrites[i] = 0;
            g_kitWroteFor[i] = 0;
            g_grantWait[i] = 0;
            g_maxApStale[i] = g_trimKnown[i] = g_fitsKnown[i] = g_stampSaid[i] = g_reserveKnown[i] = false;
            g_sheetWait[i] = false;  // a rebuild still due after the load is no longer the fight's
            g_stampOff[i] = 0;
        }
        g_capAbility = 0;
    }
    wasValid = valid;
    for (int i = 0; i < kCompanions; ++i)
        if (Listed(2 + i) && KitOff(i) != g_kitOffSeen[i]) {  // said for a companion we list: an absent one waits
            g_kitOffSeen[i] = KitOff(i);
            if (g_kitOffLogs++ < 100)
                Log("gear share: %s's abilities and Customize %s", Name(2 + i),
                 g_kitOffSeen[i] ? (g_kitOff[i] ? "not shared (we refused a kit)"
                                    : g_kitHooks && !g_testKitOff ? "not shared (the other game turned it off)"
                                                                  : "not shared (no hooks, or the TEST setting KIT_OFF)")
                                 : "shared");
        }
    if (valid) {
        g_prevPlay = g_playFrame;  // the strip check's 'last in-play frame'
        g_playFrame = g_frame;
        // Debug 33 before the listing: an ally's record and entry change on one frame, as the story's (F1345).
        if (HasSlots(g_testStrip & 0xFF)) TestStrip(g_testStrip & 0xFF, (g_testStrip & 0x100) != 0);
        g_testStrip = 0;
        if (g_testDrop && GetTickCount64() >= g_testDropAt) DropFromEntry(g_testDrop), g_testDrop = 0;
        g_ally = AllyHere();
        for (int i = 0; i < kCompanions; ++i) {  // one listing per in-play frame: every use this frame and the send
            g_listedLast[i] = g_listed[i];
            g_listed[i] = ListedNow(2 + i);
            if (g_listed[i] != g_listedLast[i])
                Note("gear share: we %s %s", g_listed[i] ? "list" : "no longer list", Name(2 + i));
        }
        ApartFrame();
        TagsFrame();
        if (g_host) HostFrame();
        else ClientFrame();
        ApFrame();
        AfterWrites();
        Snapshot();
        if (g_allyProbe) AllyProbeFrame();
    } else {
        for (int i = 0; i < kCompanions; ++i) g_ourFree[i] = g_theirFree[i] = kit::kUnknownAp;  // no snapshot this
        // frame either: a change seen after it is the strip's only if he left the party (StripSeen)
    }
    LookFrame();
    KitLogFrame();
    Send(valid);
}

// The entries' records: each 0 or a companion with slots in some build (2, 3, 5-13), none twice; nullptr when so.
const char* EntriesBad(const Packet& p) {
    for (int k = 0; k < kEntries; ++k) {
        const int r = p.entry[k].record;
        if (r && (r < 2 || r > 13 || r == 4)) return "a record no companion's";
        for (int j = 0; j < k && r; ++j)
            if (p.entry[j].record == r) return "a record twice";
    }
    return nullptr;
}

void GearShareOnPacket(const char* buf, int n) {
    if (!g_on || n < 6) return;
    std::uint16_t version = 0;
    std::memcpy(&version, buf + 4, 2);
    if (version != Version()) {  // read before the size: another version's packets differ in size too
        static int s_said = -1;
        if (s_said != version)
            Log("gear share: the other game's packets are version %u, ours %u: nothing shared (both PCs need the same "
                "kh2coop.dll)", version, Version());
        s_said = version;
        return;
    }
    if (n != static_cast<int>(sizeof(Packet))) return;
    Packet p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.build != AvatarLinkBuild() || (p.fromHost != 0) == g_host) return;
    if (const char* bad = EntriesBad(p)) {
        static int s_bad = 0;
        if (s_bad++ < 3) Log("gear share: the other game's packet refused: %s", bad);
        return;
    }
    // Older than the newest (raw packets can come late), unless far older: the other game restarted.
    if (g_peerKnown && p.seq <= g_peer.seq && g_peer.seq - p.seq < 64) return;
    if (!g_peerKnown || p.seq < g_peer.seq) {
        Log("gear share: the other game's %s packet (%s)", g_peerKnown ? "first since a restart" : "first",
            p.fromHost ? "the host" : "the client");
        for (bool& known : g_syncedKnown) known = false;  // a restarted host: resync to its set (never take it unpaid)
    }
    if (g_testHoldMs > 0 && g_peerKnown && !g_host) {
        bool moved = false;
        for (const Entry& e : p.entry)
            if (const Entry* was = e.record ? EntryOf(g_peer, e.record) : nullptr)
                moved = moved || was->epoch != e.epoch;
        const std::uint64_t now = GetTickCount64();
        if (moved && !g_holdingSince) {
            g_holdingSince = now;
            Log("gear share: TEST: the host's new epoch held %d ms (GEAR_EPOCH_HOLD_MS)", g_testHoldMs);
        }
        if (moved && now - g_holdingSince < static_cast<std::uint64_t>(g_testHoldMs)) return;
    }
    g_holdingSince = 0;
    for (int c = 2; c < 2 + kCompanions; ++c) {
        const Entry* now = EntryOf(p, c);
        if (now) g_peerKitOff[c - 2] = (now->flags & kFlagKitOff) != 0;  // else the last one received for him
        if (g_peerKnown && HasSlots(c) && !now != !EntryOf(g_peer, c))
            Note("gear share: the other game %s %s", now ? "lists" : "no longer lists", Name(c));
    }
    g_peer = p;
    g_peerKnown = true;
    g_peerAt = GetTickCount64();
}

int GearShareListInput(std::uintptr_t /*list*/, int r) {
    const int s = Screen();
    const bool kit = OnKitScreens(s);
    if (!g_on || g_testNoBack || (!OnMemberScreens(s) && !kit)) {
        g_backScreen = -1;
        return r;
    }
    std::int32_t phase = 0;
    const int id = MemberNow(s);
    const bool kicked = HasSlots(id) && (kit ? g_kitKick[id - 2] : g_kick[id - 2] != 0);
    const bool theirs = OtherHas(id);
    if ((!theirs && !kicked) || !ReadAny(Exe(game::kCampPhase), &phase) || phase != 1) return r;
    if (g_backScreen != s)
        Note("gear share: back from screen %d (%s, %s)", s, Name(id), kicked ? "its record just changed" : "the other player's");
    g_backScreen = s;
    return kBack;
}

const std::uint8_t* GearShareText(int id) { return id == kMsgGear && g_helpFor ? g_helpText : nullptr; }

void GearShareDebugLock(int packed) {
    if (packed & 0x200) {
        g_testUnlist = packed & 0xFF;
        Log("gear share: debug unlist: %s", g_testUnlist ? Name(g_testUnlist) : "none, all listed again");
        return;
    }
    g_testLock = packed & 0xFF;
    g_testNoBack = (packed & 0x100) != 0;
    g_backScreen = -1;
    Log("gear share: debug lock: record %d is the other player's%s", g_testLock, g_testNoBack ? ", no back step" : "");
}

}  // namespace kh2coop
