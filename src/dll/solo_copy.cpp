// The other player's Sora (the extra copy): a real Sora spawned beside the party in every room.
//
// How the game makes the party (VERIFIED_OFFSETS rows 'Party members come from spawn-file placeholders',
// '`Party` command rewrites the world party entry'): a room's spawn groups list placeholder objects,
// 0x236 = the player, 0x237 = active member 1, 0x238 = active member 2; each placeholder becomes whoever
// sits in that slot of the world party entry (save+0x3534). The copy is in none of those slots, so Donald,
// Goofy and the world allies keep their places, and forced-solo rooms (Bailey HB 04/08 program 52 and ~90
// other fights spawn the player with no member placeholder) still get the copy (TODO 5.5: both fight together).
//
// Here: our hook on the game's "spawn one entry of a group" exe+0x3FE590(record, group) watches the
// player's spawn and spawns the copy in the same spawn pass, through the same function, from a copy of the
// player's record (same spot: the spawn step moves the two apart). Not later: one frame later (bench session
// 27) the game took the new Sora as the player and left ours standing.
//
// Rooms that spawn the player's body directly, not through 0x236 (TODO 5.36; your picks 2026-11-26, DECISIONS): any
// PLAYER-type object with Sora's status (objentry NeoStatus 1): Agrabah's carpet rides P_EX100_AL_CARPET 0x4FF and
// AL14_PLAYER 0x5E9, the Light Cycle 0x5F5, the ship fight's sidecar 0x840 (L2131). With KH2COOP_DIRECT_COPY=1 the
// copy is made from that body's own record and object, before ours, as for 0x236 (off by default: F211, a second
// sidecar rider crashed; for now the carpet's two only, see DirectBody). Each such body's ride, the battle-NPC or minigame object in its spawn group, is that
// player's own (TODO 1.302): world sync leaves it out (SoloCopyOwnRide).
//
// Roxas branch (DECISIONS row 107): each Sora body row has a twin row (tools/make_roxas's table), the same row with
// its own model and .a.us (Roxas, the prologue face) and Sora's motions. The room asks the twin's two files with the
// player's, into the player's group: an actor's group is its model's listed group (F352), and the Keyblade, motions
// and effects it shares with our Sora sit in that group and the next (F378, L138). The player file area has about
// 82 KB free (F1452), so it grows by the two files' sizes in the rooms that ask them (your pick 2026-12-19; the size
// is a reservation, L2415, L2417). The copy is then spawned as the twin once both files are loaded, else as before.

#include "solo_copy.hpp"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "avatar_link.hpp"
#include "common.hpp"
#include "game.hpp"
#include "puppet.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kSpawnEntry = 0x3FE590;  // (record, group) -> actor or 0
constexpr std::uint8_t kSpawnEntryBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74,
                                             0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30};
constexpr std::uint32_t kObjPlayer = 0x236;
constexpr std::uint32_t kRecordSize = 0x40;
// game::kCharObjects: what member placeholder 0x237 resolves to when the party slot holds character 0x00
// (exe+0x3C32E0), i.e. how the copy is built. Building from the PLAYER placeholder 0x236 instead made the new Sora
// the head of the actor list (bench session 28, 03:13:48).
using game::kCharObjects;

using PFN_SpawnEntry = std::uintptr_t(__fastcall*)(std::uint32_t*, std::uintptr_t);

PFN_SpawnEntry g_real = nullptr;
// Our record for the copy stays valid for the room: the actor may keep a pointer to it.
alignas(16) std::uint8_t g_extraRecord[kRecordSize] = {};
std::uint32_t g_extraSpawned = 0;
bool g_directCopy = false;  // KH2COOP_DIRECT_COPY: a copy in rooms that spawn the player's body directly

// A spawn record (OpenKH Ard/SpawnPoint.cs Entity, 0x40 bytes): +0 object id (top 4 bits flags), +0x1E u16 serial.
constexpr std::uintptr_t kRecordSerial = 0x1E;
// An object's row (OpenKH Objentry.cs): +4 u8 type (0 PLAYER, 9 BTLNPC, 16 MINIGAME), +0x4C u16 NeoStatus.
constexpr std::uint8_t kTypePlayer = 0, kTypeBattleNpc = 9, kTypeMinigame = 16;
constexpr std::uint16_t kSoraStatus = 1;

std::uintptr_t ObjRow(std::uint32_t objId) {  // its 0x60-byte row, 0 = none
    return reinterpret_cast<std::uintptr_t(__fastcall*)(std::uint32_t)>(ExeBase() + game::kObjectEntry)(objId);
}

bool ObjectKind(std::uint32_t objId, std::uint8_t* type, std::uint16_t* status) {
    std::uintptr_t row = ObjRow(objId);
    return row && ReadAny(row + 4, type) && ReadAny(row + 0x4C, status);
}

bool DirectBody(std::uint32_t objId) {  // a Sora body the room spawns itself
    // shortcut: only the bodies benched with the switch, the carpet rides; the Light Cycle 0x5F5 and the sidecar 0x840
    // keep their stand-in (your pick 2026-11-27, TODO 1.306) until each is fixed and benched, then this check goes.
    if (objId != 0x4FF && objId != 0x5E9) return false;
    std::uint8_t type = 0xFF;
    std::uint16_t status = 0;
    return objId != kObjPlayer && ObjectKind(objId, &type, &status) && type == kTypePlayer && status == kSoraStatus;
}

bool RideObject(std::uint32_t objId) {
    std::uint8_t type = 0xFF;
    std::uint16_t status = 0;
    return ObjectKind(objId, &type, &status) && (type == kTypeBattleNpc || type == kTypeMinigame);
}

std::uint16_t RoomNow() {
    std::uint16_t room = 0xFFFF;
    ReadAny(ExeBase() + game::kNow, &room);  // world, room
    return room;
}

// The rides of this room's direct bodies, by object, serial and room: no actor kept (a room change makes them stale).
struct Ride {
    std::uint32_t objId;
    std::uint16_t serial, room;
};
Ride g_rides[16] = {};
int g_rideCount = 0;
// The twin rows: (Sora's row, its twin), as tools/make_roxas writes them. A twin is used only when its row is in the
// table. The bodies first (each world's base and Drive Forms, as make_roxas lists them), then the close-ups (base,
// Valor, Wisdom, Master, Final, Limit: F1463), which load no .a. file.
constexpr std::uint32_t kTwins[][2] = {
    {0x54, 0x5A5A}, {0x55, 0x5A5B}, {0x56, 0x5A5C}, {0x57, 0x5A5D}, {0x58, 0x5A5E}, {0x59, 0x5A5F}, {0x95D, 0x5A60},
    // the costume worlds' bodies: Halloween Town (NM), Space Paranoids (TR), Timeless River (WI), Christmas Town (XM)
    {0x2B5, 0x5A67}, {0x3E6, 0x5A68}, {0x3E7, 0x5A69}, {0x3E8, 0x5A6A}, {0x3E9, 0x5A6B}, {0x3EA, 0x5A6C}, {0x95E, 0x5A6D},
    {0x656, 0x5A6E}, {0x669, 0x5A6F}, {0x66B, 0x5A70}, {0x66D, 0x5A71}, {0x66F, 0x5A72}, {0x671, 0x5A73}, {0x960, 0x5A74},
    {0x657, 0x5A75}, {0x66A, 0x5A76}, {0x66C, 0x5A77}, {0x66E, 0x5A78}, {0x670, 0x5A79}, {0x672, 0x5A7A}, {0x961, 0x5A7B},
    {0x955, 0x5A7C}, {0x956, 0x5A7D}, {0x957, 0x5A7E}, {0x958, 0x5A7F}, {0x959, 0x5A80}, {0x95A, 0x5A81}, {0x95F, 0x5A82},
    // Pride Lands' lion: Sora's own lion recoloured (your pick 2026-12-20; Roxas has none)
    {0x28A, 0x5A95},
    // Sora in his old clothes, from his waking in Twilight Town to the fairies' tower (TODO 3.32)
    {0x6C1, 0x5A97},
    // close-ups: the base world's, then Halloween Town's, Space Paranoids' and Christmas Town's (Timeless River has none)
    {0x108, 0x5A61}, {0xC8, 0x5A62}, {0x5F9, 0x5A63}, {0x5FA, 0x5A64}, {0x5FB, 0x5A65}, {0x97F, 0x5A66},
    {0x715, 0x5A83}, {0x716, 0x5A84}, {0x717, 0x5A85}, {0x718, 0x5A86}, {0x719, 0x5A87}, {0x980, 0x5A88},
    {0x695, 0x5A89}, {0x696, 0x5A8A}, {0x697, 0x5A8B}, {0x698, 0x5A8C}, {0x69A, 0x5A8D}, {0x987, 0x5A8E},
    {0x981, 0x5A8F}, {0x982, 0x5A90}, {0x983, 0x5A91}, {0x984, 0x5A92}, {0x985, 0x5A93}, {0x986, 0x5A94},
    {0x5D1, 0x5A96},  // the lion's close-up
    // the old clothes' close-up, and the bodies the fairies dye red, green and blue (TODO 3.34: cutscene objects, which
    // load no .a. file either)
    {0x6DD, 0x5A9B}, {0x878, 0x5A98}, {0x879, 0x5A99}, {0x87A, 0x5A9A}};
constexpr int kTwinCount = static_cast<int>(std::size(kTwins)), kBodyTwins = 37;  // pairs [kBodyTwins..) are close-ups
static_assert(kTwins[kBodyTwins - 1][0] == 0x6C1 && kTwins[kBodyTwins][0] == 0x108, "kBodyTwins: the last body, then the first close-up");
constexpr std::uint32_t kTwinIdFirst = 0x5A5A, kTwinIdLast = 0x5AFF;  // make_roxas's twin ids (the drift check's range)
constexpr int kPlayerGroupFirst = 0x8FC, kPlayerGroupLast = 0x95F;  // the player file area's groups (L141)
constexpr std::uint16_t kPlayerFileKind = 4;  // the kind the room asks the player's .a.us with (L2416)
int g_twinMode = 1;  // KH2COOP_TWIN: 1 ask the twin's files and grow the area, 0 off, 2 ask without growing (bench)
std::uint32_t g_areaBase = 0, g_areaWritten = 0;  // the member table's player area size, and the one we wrote
bool g_copyTwin = false;  // the copy of this room was spawned as a twin row
std::int8_t g_twinFiles[kTwinCount] = {};  // per twin row: its files installed (1), not (-1), not checked (0)
std::int8_t g_lookFiles = 0;      // the client's Roxas files: all installed (1), one missing (-1), not checked (0)
bool g_twinListChecked = false;   // the table's twin rows compared with kTwins (once a session)
int g_lookNote = 0;               // the client look's last logged reason, so each is logged once
using PFN_ObjectPreload = void(__fastcall*)(std::uint64_t, std::uint64_t, int);
PFN_ObjectPreload g_realPreload = nullptr;

// The pass's last records: a ride may come before its rider in the group (07/0E's e_50, b_61, b_70).
struct SeenRecord {
    std::uintptr_t group;  // compared only, never read
    std::uint32_t objId;
    std::uint16_t serial, room;
};
SeenRecord g_seen[32] = {};
unsigned g_seenNext = 0;
std::uintptr_t g_riderGroup = 0;
std::uint16_t g_riderRoom = 0xFFFF;

void AddRide(std::uint32_t objId, std::uint16_t serial, std::uint16_t room) {
    if (!serial) return;  // world sync matches by serial
    if (g_rideCount && g_rides[0].room != room) g_rideCount = 0;
    for (int i = 0; i < g_rideCount; ++i)
        if (g_rides[i].objId == objId && g_rides[i].serial == serial) return;
    if (g_rideCount >= 16) return;
    g_rides[g_rideCount++] = {objId, serial, room};
    Log("extra copy: 0x%02X/0x%02X: object 0x%X (serial %u) is its rider's own ride: world sync leaves it out",
        room & 0xFF, room >> 8, objId, serial);
}

// Every record of the pass: remember it, and mark the rides of a direct body's group.
void NoteRecord(const std::uint32_t* record, std::uintptr_t group, std::uint32_t objId, bool body) {
    std::uint16_t serial = 0, room = RoomNow();
    ReadAny(reinterpret_cast<std::uintptr_t>(record) + kRecordSerial, &serial);
    g_seen[g_seenNext++ % 32] = {group, objId, serial, room};
    if (body) {
        g_riderGroup = group, g_riderRoom = room;
        for (const SeenRecord& s : g_seen)
            if (s.group == group && s.room == room && s.objId != objId && RideObject(s.objId))
                AddRide(s.objId, s.serial, room);
    } else if (group == g_riderGroup && room == g_riderRoom && RideObject(objId)) {
        AddRide(objId, serial, room);
    }
}

// The Sora copy is not in the party table, so the room spawns the party as the game has it; the copy is spawned
// in the same pass just BEFORE our Sora, from a copy of the PLAYER record
// with character 0's object (what today's copy is built from). Order matters (Ghidra + bench session 28): every
// Sora the constructor exe+0x3A7A40 builds takes the player pointer, the camera target exe+0x718CB0,
// exe+0x2A10420 and the player controller exe+0x2A10620, and goes in front of the other Soras in the actor list
// (exe+0x3BFBC0 sorts by actor+0xB91), so the Sora built last is the player. Built after ours, the copy took the
// list head and the HUD's player entry (bench 03:13:48 and 03:16:56).
// sameObject: a directly spawned body's copy keeps its record's object (the carpet rider's body and motions).
// x is y + "_RX" (32-byte name fields).
bool RoxasName(const char* x, const char* y) {
    std::size_t n = strnlen(y, 32);
    return strnlen(x, 32) == n + 3 && std::strncmp(x, y, n) == 0 && std::strncmp(x + n, "_RX", 3) == 0;
}

// The client's look is on: Sora's base row holds the Roxas name (SoloCopyClientLookFrame).
bool ClientLookOn() {
    std::uintptr_t a = ObjRow(kTwins[0][0]), b = ObjRow(kTwins[0][1]);
    return a && b && RoxasName(reinterpret_cast<const char*>(a + 8), reinterpret_cast<const char*>(b + 8));
}

std::uint32_t TwinOf(std::uint32_t objId) {  // its twin row when the table has it, else objId
    // the client's game uses the twins (Sora's names there) only with its own look on, else both players stay Sora
    if (!AvatarLinkIsHost() && !ClientLookOn()) return objId;
    for (const auto& t : kTwins)
        if (t[0] == objId) return ObjRow(t[1]) ? t[1] : objId;
    return objId;
}

std::uint32_t SoraOf(std::uint32_t objId) {  // the Sora body a twin row stands for, else objId
    for (const auto& t : kTwins)
        if (t[1] == objId) return t[0];
    return objId;
}

// The first listed entry in the player file area named `name` (or starting with it when prefix); 0 if none.
std::uintptr_t PlayerAreaFile(const char* name, bool prefix) {
    std::size_t n = std::strlen(name);
    auto decode = reinterpret_cast<std::uintptr_t(__fastcall*)(std::uint32_t)>(ExeBase() + game::kDecodeHandle);
    for (std::uintptr_t r = ReadAt<std::uintptr_t>(ExeBase() + game::kResHead); r; r = decode(ReadAt<std::uint32_t>(r + 0x70))) {
        int group = ReadAt<int>(r + 0x48);
        const char* listed = reinterpret_cast<const char*>(r + 4);
        if (group >= kPlayerGroupFirst && group <= kPlayerGroupLast &&
            (prefix ? _strnicmp(listed, name, n) : _stricmp(listed, name)) == 0)
            return r;
    }
    return 0;
}

// The player file area: the member table's size plus extra; returns the size before. A size we didn't write is the
// member table's new one (a world change, L2415).
// shortcut: a new member table size equal to the one we wrote is taken as ours (that world loses the grow: the files
// overflow the area and move, no crash, L2417); remember the world instead if it ever shows.
std::uint32_t SetPlayerArea(std::uint32_t extra) {
    auto* at = reinterpret_cast<volatile std::uint32_t*>(ExeBase() + game::kPlayerAreaSize);
    std::uint32_t now = *at;
    if (now != g_areaWritten) g_areaBase = now;
    std::uint32_t want = g_areaBase + extra;
    if (want != now) *at = want;
    g_areaWritten = want;
    return now;
}

// The game's language for .a. files: the name at *(exe+kLanguage) (exe+0x3E0660 formats "obj/%s.a.%s" with it).
// KH2COOP_TEST_LANGUAGE=sp (bench): our checks take that name, as in a Spanish game; the game's own asks don't change.
bool GameLanguage(char (&lang)[4]) {
    std::uintptr_t p = 0;
    std::uint32_t word = 0;
    lang[0] = 0;
    if (EnvStr("KH2COOP_TEST_LANGUAGE", lang, sizeof(lang))) return std::strlen(lang) == 2;
    if (ReadAny(ExeBase() + game::kLanguage, &p) && p > 0x10000 && ReadAny(p, &word)) std::memcpy(lang, &word, 3);
    lang[3] = 0;
    bool letters = std::strlen(lang) >= 2;
    for (char c : lang) letters &= !c || (c >= 'a' && c <= 'z');
    return letters;
}

// The .a. file the game asks for `name` (exe+0x3E0660, L2430, F1490): .a.fm when the language id is 0 or 7, else
// .a.<language> if that file is there, else .a.us (twins ship only .a.us, as Sora's bodies do). False: no language.
bool AusPath(const char* name, char (&path)[56]) {
    std::int32_t id = ReadExe<std::int32_t>(game::kVoiceLanguage);  // exe+0x1501D0 returns it
    char lang[4] = "fm", test[4];
    bool fm = (id == 0 || id == 7) && !EnvStr("KH2COOP_TEST_LANGUAGE", test, sizeof(test));
    if (!fm && !GameLanguage(lang)) return false;
    std::snprintf(path, sizeof(path), "obj/%.32s.a.%s", name, lang);
    if (!fm && reinterpret_cast<std::int64_t(__fastcall*)(const char*)>(ExeBase() + game::kFileSize)(path) <= 0)
        std::snprintf(path, sizeof(path), "obj/%.32s.a.us", name);
    return true;
}

// After the room asked the player's files: the twin's model and .a. file into the player's group, by the names its row
// holds now, as the game asked ours (exe+0x3E0660: find-or-add, then the .a. file with the player's kind, L2416).
// No copy this room (`copy` false: Continue Alone, the puppet off): nothing asked, and the area grows only by what the
// client's own Roxas body adds over Sora's files (Space Paranoids' is larger, F1482).
void AskTwinFiles(bool copy) {
    std::uint32_t own = ReadExe<std::uint16_t>(kCharObjects), twin = TwinOf(own);
    std::uintptr_t ownRow = ObjRow(own), twinRow = twin != own ? ObjRow(twin) : 0;
    if (!ownRow || !twinRow) {
        SetPlayerArea(0);  // no twin row (no table file): as before
        return;
    }
    char ownModel[48], ownAus[48], twinModel[48], twinAus[56];
    std::snprintf(ownModel, sizeof(ownModel), "obj/%.32s.mdlx", reinterpret_cast<const char*>(ownRow + 8));
    std::snprintf(ownAus, sizeof(ownAus), "obj/%.32s.a.", reinterpret_cast<const char*>(ownRow + 8));
    std::uintptr_t mdl = PlayerAreaFile(ownModel, false), aus = PlayerAreaFile(ownAus, true);
    std::uint32_t was = SetPlayerArea(0);
    if (!mdl || !aus) {  // the room asked another body (exe+0x3E0460's override): no twin
        Log("copy twin: %s or its .a. file not in the player area: the twin's files not asked", ownModel);
        return;
    }
    int group = ReadAt<int>(mdl + 0x48);
    std::snprintf(twinModel, sizeof(twinModel), "obj/%.32s.mdlx", reinterpret_cast<const char*>(twinRow + 8));
    if (!AusPath(reinterpret_cast<const char*>(twinRow + 8), twinAus)) {
        Log("copy twin: the game's language is unreadable: the twin's files not asked");
        return;
    }
    std::uintptr_t exe = ExeBase();
    auto size = reinterpret_cast<std::int64_t(__fastcall*)(const char*)>(exe + game::kFileSize);
    std::int64_t modelSize = size(twinModel), ausSize = size(twinAus);
    if (modelSize <= 0 || ausSize <= 0) {  // an entry for a missing file never loads (F360): ask neither
        Log("copy twin: %s (%lld bytes) or %s (%lld bytes) not installed: neither asked, the area as the game sets it",
            twinModel, modelSize, twinAus, ausSize);
        return;
    }
    std::uint64_t ownSize = ReadAt<std::uint64_t>(mdl + 0x50) + ReadAt<std::uint64_t>(aus + 0x50);
    if (!copy) {
        auto listed = [](std::int64_t n) { return static_cast<std::uint64_t>((n + 0x7FF) & ~0x7FFLL); };  // L2417
        std::uint64_t sora = listed(modelSize) + listed(ausSize);  // in the client's game the twin row holds Sora's
        std::uint64_t grow = ClientLookOn() && ownSize > sora ? ownSize - sora : 0;
        SetPlayerArea(g_twinMode == 1 ? static_cast<std::uint32_t>(grow) : 0);
        Log("copy twin: no copy this room: player area 0x%X -> 0x%X (our body 0x%llX bytes, Sora's 0x%llX%s)", was,
            g_areaWritten, static_cast<unsigned long long>(ownSize), static_cast<unsigned long long>(sora),
            ClientLookOn() ? "" : "; our body is Sora's");
        return;
    }
    reinterpret_cast<std::uintptr_t(__fastcall*)(const char*, int, std::uint64_t)>(exe + game::kFindOrAdd)(twinModel, group, 0);
    reinterpret_cast<void(__fastcall*)(const char*, int, std::uint16_t, std::uint64_t)>(exe + game::kAskFile)(
        twinAus, group, kPlayerFileKind, 0);
    std::uintptr_t m = PlayerAreaFile(twinModel, false), a = PlayerAreaFile(twinAus, false);
    std::uint64_t extra = (m ? ReadAt<std::uint64_t>(m + 0x50) : 0) + (a ? ReadAt<std::uint64_t>(a + 0x50) : 0);
    // The game sized the area for Sora's own files. In the client's game its own body is Roxas (larger, F1482) and the
    // twin Sora's, so the area needs Roxas's size more, as in the host's game: grow by the larger of the two pairs.
    if (ownSize > extra) extra = ownSize;
    SetPlayerArea(g_twinMode == 1 ? static_cast<std::uint32_t>(extra) : 0);
    Log("copy twin: asked %s and %s into group 0x%X with the player's (entries %s, %s; 0x%llX bytes); player area 0x%X "
        "-> 0x%X%s", twinModel, twinAus, group, m ? "listed" : "MISSING", a ? "listed" : "MISSING",
        static_cast<unsigned long long>(extra), was, g_areaWritten, g_twinMode == 1 ? "" : " (KH2COOP_TWIN=2: not grown)");
}

void __fastcall HookObjectPreload(std::uint64_t objId, std::uint64_t group, int kind) {
    g_realPreload(objId, group, kind);
    if (static_cast<std::uint32_t>(objId) != kObjPlayer) return;
    __try {
        AskTwinFiles(PuppetEnabled() && !PuppetSolo());
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("copy twin: asking the twin's files failed (exception)");
    }
}

// The copy's body: the twin of character 0's object once the room loaded both its files in the player's group (the
// spawn reads them there, L149, F352), else that object as before (no twin row, files missing or not read yet).
std::uint32_t CopyBody(std::uint32_t own) {
    std::uint32_t twin = TwinOf(own);
    std::uintptr_t ownRow = ObjRow(own), twinRow = twin != own ? ObjRow(twin) : 0;
    if (!ownRow || !twinRow) return own;
    char ownModel[48], twinModel[48], twinAus[48];
    std::snprintf(ownModel, sizeof(ownModel), "obj/%.32s.mdlx", reinterpret_cast<const char*>(ownRow + 8));
    std::snprintf(twinModel, sizeof(twinModel), "obj/%.32s.mdlx", reinterpret_cast<const char*>(twinRow + 8));
    std::snprintf(twinAus, sizeof(twinAus), "obj/%.32s.a.", reinterpret_cast<const char*>(twinRow + 8));
    std::uintptr_t o = PlayerAreaFile(ownModel, false), m = PlayerAreaFile(twinModel, false), a = PlayerAreaFile(twinAus, true);
    int group = o ? ReadAt<int>(o + 0x48) : -1;
    bool ready = m && a && ReadAt<std::uint8_t>(m + 1) == 3 && ReadAt<std::uint8_t>(a + 1) == 3 &&
                 ReadAt<int>(m + 0x48) == group && ReadAt<int>(a + 0x48) == group;
    if (!ready)
        Log("copy twin: %s not loaded in the player's group (model %s, .a. file %s): the copy spawns as object 0x%X",
            twinModel, m ? "listed" : "none", a ? "listed" : "none", own);
    return ready ? twin : own;
}

std::uintptr_t AddExtraCopy(const std::uint32_t* playerRecord, std::uintptr_t group, bool sameObject) {
    std::uintptr_t exe = ExeBase();
    std::memcpy(g_extraRecord, playerRecord, kRecordSize);
    auto* rec = reinterpret_cast<std::uint32_t*>(g_extraRecord);
    std::uint32_t object = sameObject ? rec[0] & 0xFFFFFFF : CopyBody(ReadExe<std::uint16_t>(kCharObjects));
    rec[0] = (rec[0] & 0xF0000000u) | object;
    g_copyTwin = !sameObject && SoraOf(object) != object;
    std::uintptr_t actor = g_real(rec, group);
    ++g_extraSpawned;
    const auto* pos = reinterpret_cast<const float*>(g_extraRecord + 4);
    std::uint8_t world = *reinterpret_cast<const volatile std::uint8_t*>(exe + game::kNow);
    std::uint8_t room = *reinterpret_cast<const volatile std::uint8_t*>(exe + game::kNow + 1);
    Log("extra copy: 0x%02X/0x%02X: Sora copy (object 0x%X%s) spawned beside the party at (%.0f, %.0f, %.0f), before "
        "our Sora: %s (actor exe+0x%llX, #%u)", world, room, object, sameObject ? ", the room's own body" : "", pos[0],
        pos[1], pos[2], actor ? "made" : "the game made nothing",
        static_cast<unsigned long long>(actor ? actor - exe : 0), g_extraSpawned);
    return actor;
}

void CheckOurSoraLast(std::uintptr_t sora, std::uintptr_t copy) {
    std::uintptr_t exe = ExeBase();
    auto read = [exe](std::uintptr_t rva) { return *reinterpret_cast<const std::uintptr_t*>(exe + rva); };
    auto name = [sora, copy](std::uintptr_t a) { return a == sora ? "our Sora" : a == copy ? "THE COPY" : "other"; };
    Log("extra copy: after our Sora: player pointer = %s, list head = %s, camera target = %s",
        name(read(game::kPlayerPtr)), name(read(game::kListHead)), name(read(game::kCameraTarget)));
}

std::uintptr_t __fastcall HookSpawnEntry(std::uint32_t* record, std::uintptr_t group) {
    std::uint32_t object = 0;
    __try {
        object = record[0] & 0xFFFFFFF;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        object = 0;
    }
    bool body = false;
    if (g_directCopy) {  // the bodies and their own rides only with the switch (the default world sync untouched)
        __try {
            body = object && object != kObjPlayer && DirectBody(object);
            NoteRecord(record, group, object, body);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            body = false;
        }
    }
    if ((object != kObjPlayer && !(body && g_directCopy)) || !PuppetEnabled() || PuppetSolo())
        return g_real(record, group);
    std::uintptr_t extra = 0;
    __try {
        extra = AddExtraCopy(record, group, body);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("extra copy: adding the Sora copy failed (exception)");
    }
    std::uintptr_t actor = g_real(record, group);
    __try {
        CheckOurSoraLast(actor, extra);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return actor;
}

// Roxas branch (TODO 3.46): an HD picture's kind sits in bits 29-30 of its entry (F1708): 1 never glows, 2 glows all over,
// 3 glows where its alpha is over 128 (128 = opaque). OpenKH's loader gives every loose picture kind 1, so Roxas's Space
// Paranoids models get Sora's kinds here for the two pictures make_roxas adds last: the glow (2) and the suit (3).
// (the file's new entry, its name, its data, size, a flag) -> the entry; it fills the table, one u32 per picture.
constexpr std::uintptr_t kPictureEntry = 0x12CD80;
constexpr std::uint8_t kPictureEntryBytes[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55,
                                               0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0xE9};
constexpr std::uintptr_t kPictureTable = 0x21C;  // u32[256] on the entry, 0 after the last
constexpr std::uint32_t kPictureKind = 0x60000000;
using PFN_PictureEntry = std::uintptr_t(__fastcall*)(std::uintptr_t, const char*, std::uintptr_t, std::uint32_t, std::uint32_t);
PFN_PictureEntry g_realPictures = nullptr;

// The entry is used inside this call only: the game has just built it.
std::uintptr_t __fastcall HookPictures(std::uintptr_t entry, const char* name, std::uintptr_t data, std::uint32_t size, std::uint32_t flag) {
    std::uintptr_t made = g_realPictures(entry, name, data, size, flag);
    if (!std::strstr(name, "_RX.mdlx")) return made;
    const bool body = std::strstr(name, "P_EX100_TR_") != nullptr;  // "_TR_": P_EX100_TRIF_RX is Master Form elsewhere
    if (!body && !std::strstr(name, "H_EX500_TR_")) return made;
    auto* table = reinterpret_cast<std::uint32_t*>(entry + kPictureTable);
    int count = 0;
    while (count < 256 && (table[count] & ~kPictureKind)) ++count;
    const bool suit = count == (body ? 6 : 5);  // else files without the suit: their last two are Roxas's own
    if (suit) {
        table[count - 2] = (table[count - 2] & ~kPictureKind) | 0x40000000;
        table[count - 1] |= kPictureKind;
    }
    Log("copy twin: %s: %d pictures, the suit's lines %s", name, count, suit ? "glow" : "NOT marked");
    return made;
}

}  // namespace

void SoloCopyInit() {
    g_directCopy = EnvInt("KH2COOP_DIRECT_COPY", 0) == 1;
    bool on = HookFunction(kSpawnEntry, kSpawnEntryBytes, sizeof(kSpawnEntryBytes),
                           reinterpret_cast<void*>(HookSpawnEntry), reinterpret_cast<void**>(&g_real), "spawn entry");
    Log("extra copy: %s; rooms that spawn the player's body directly: %s", on
        ? "on (every room that spawns our Sora also spawns the other player's Sora)" : "OFF: the hook failed (no Sora copy)",
        g_directCopy ? "a copy of that body (KH2COOP_DIRECT_COPY=1)" : "no copy (KH2COOP_DIRECT_COPY=0)");
    g_twinMode = EnvInt("KH2COOP_TWIN", 1);
    // After WorldSyncInit (avatar_link.cpp): spawn sync checks these bytes before we hook them.
    bool twin = g_twinMode && HookFunction(game::kObjectPreload, game::kObjectPreloadBytes, sizeof(game::kObjectPreloadBytes),
                                           reinterpret_cast<void*>(HookObjectPreload),
                                           reinterpret_cast<void**>(&g_realPreload), "object preload");
    Log("copy twin: %s", twin ? (g_twinMode == 1 ? "the twin's files asked with the player's, the player area grown "
                                                    "(KH2COOP_TWIN=1)" : "asked, the area NOT grown (KH2COOP_TWIN=2)")
                               : g_twinMode ? "OFF: the hook failed" : "off (KH2COOP_TWIN=0)");
    if (twin) HookFunction(kPictureEntry, kPictureEntryBytes, sizeof(kPictureEntryBytes), reinterpret_cast<void*>(HookPictures),
                           reinterpret_cast<void**>(&g_realPictures), "picture entry");
}

// The body's model and the .a. file the game would pick are installed; a close-up's model (it loads no .a. file).
bool BodyInstalled(const char* name, bool effects) {
    auto size = reinterpret_cast<std::int64_t(__fastcall*)(const char*)>(ExeBase() + game::kFileSize);
    char model[48], aus[56];
    std::snprintf(model, sizeof(model), "obj/%.32s.mdlx", name);
    return size(model) > 0 && (!effects || (AusPath(name, aus) && size(aus) > 0));
}

// A body's twin once the twin's files are found installed (checked once a session per twin, logged: a body asked
// from a missing file would wait on an entry that never loads, F360), else the body itself.
std::uint32_t TwinInstalled(std::uint32_t objId) {
    std::uint32_t twin = TwinOf(objId);
    if (twin == objId) return objId;
    int k = 0;
    while (kTwins[k][1] != twin) ++k;
    if (!g_twinFiles[k]) {
        const char* name = reinterpret_cast<const char*>(ObjRow(twin) + 8);
        g_twinFiles[k] = BodyInstalled(name, k < kBodyTwins) ? 1 : -1;
        Log("copy twin: obj/%.32s.mdlx%s %s: object 0x%X shows as %s", name, k < kBodyTwins ? " and its .a. file" : "",
            g_twinFiles[k] > 0 ? "installed" : "NOT installed", objId, g_twinFiles[k] > 0 ? "the twin" : "itself");
    }
    return g_twinFiles[k] > 0 ? twin : objId;
}

// A look's twin: only while this room's copy is a twin itself (so a costume world or missing base files keep Sora's
// forms too).
std::uint32_t SoloCopyTwinOf(std::uint32_t objId) { return g_copyTwin ? TwinInstalled(objId) : objId; }

// Roxas branch: a scene's other-player body or close-up (cutscene_twin's PeerFormObject): its twin while the base body's
// twin is installed too. One whose own twin file is missing stays Sora's, so in the host's game the other player can
// then be Roxas in wide shots and Sora in close-ups (F1466; the package ships all the files). No room copy needed: a
// scene can play before the room's copy is made.
std::uint32_t SoloCopySceneTwinOf(std::uint32_t objId) {
    return TwinInstalled(kTwins[0][0]) != kTwins[0][0] ? TwinInstalled(objId) : objId;
}
std::uint32_t SoloCopySoraOf(std::uint32_t objId) { return SoraOf(objId); }
bool SoloCopyRoxasShown() {
    return g_twinMode != 0 && (AvatarLinkIsHost() ? TwinInstalled(kTwins[0][0]) != kTwins[0][0] : ClientLookOn());
}

void LookNote(int reason, const char* text) {
    if (g_lookNote != reason) Log("client look: %s", text);
    g_lookNote = reason;
}

// Roxas branch: the client's own Roxas (your pick 2026-12-19: the client always plays Roxas, the host Sora). With co-op
// on in the client's game, each pair's model names (row +8) are swapped: the game itself then loads Roxas's files for
// the player's every body, his HUD face included (F1447, F1448), and the twins, which the host's copy wears, hold Sora's.
// Decided by the names read, so co-op going off (a plain LOAD, NEW GAME) puts Sora's back. Changed only while no file
// is listed in the player file area (the title, before a save's room asks the player's, F347): files asked by one name
// under a body built by the other would mix (F352). Every pair or none: a missing Roxas file keeps the client Sora.
void SoloCopyClientLookFrame() {
    if (ReadExe<std::uint8_t>(game::kInField)) return;  // co-op turns on or off only at the title (title_menu.cpp)
    bool want = g_twinMode != 0 && CoopActive() && !AvatarLinkIsHost();
    std::uintptr_t rows[kTwinCount][2];
    bool crossed[kTwinCount];
    int count = 0;
    for (int k = 0; k < kTwinCount; ++k) {
        rows[k][0] = ObjRow(kTwins[k][0]);
        rows[k][1] = ObjRow(kTwins[k][1]);
        if (!rows[k][0] || !rows[k][1]) {  // no table file, or at boot not filled yet (the lookup skips empty slots)
            if (want) LookNote(1, "no twin rows in the object table: the client plays Sora");
            return;
        }
        const char* a = reinterpret_cast<const char*>(rows[k][0] + 8);
        const char* b = reinterpret_cast<const char*>(rows[k][1] + 8);
        crossed[k] = RoxasName(a, b);
        if (!crossed[k] && !RoxasName(b, a)) {
            if (want) LookNote(2, "a twin row's name doesn't pair with its Sora row's: the client plays Sora");
            return;
        }
        count += crossed[k];
    }
    if (!g_twinListChecked) {  // kTwins and make_roxas's list are kept by hand: a twin row the DLL doesn't know is drift
        g_twinListChecked = true;
        int listed = 0, unknown = 0;
        for (std::uint32_t id = kTwinIdFirst; id <= kTwinIdLast; ++id) {
            if (!ObjRow(id)) continue;
            ++listed;
            bool known = false;
            for (const auto& t : kTwins) known |= t[1] == id;
            if (!known && ++unknown <= 8) Log("twin list: DRIFT: twin row 0x%X is in the table, not in the DLL's list", id);
        }
        Log("twin list: %d pairs in the DLL, %d twin rows in the table, %d of them unknown to the DLL", kTwinCount, listed,
            unknown);
    }
    if (count == (want ? kTwinCount : 0)) return;
    if (want && !g_lookFiles) {
        char aus[56];
        bool letters = AusPath(reinterpret_cast<const char*>(rows[0][crossed[0] ? 0 : 1] + 8), aus);  // the base's
        g_lookFiles = letters ? 1 : -1;
        for (int k = 0; k < kTwinCount && g_lookFiles > 0; ++k) {
            const char* roxas = reinterpret_cast<const char*>(rows[k][crossed[k] ? 0 : 1] + 8);
            bool effects = k < kBodyTwins;  // a close-up loads no .a. file
            if (!BodyInstalled(roxas, effects)) {
                Log("client look: obj/%.32s.mdlx%s is NOT installed: the client plays Sora", roxas,
                    effects ? " or its .a. file" : "");
                g_lookFiles = -1;
            }
        }
        if (!letters) Log("client look: the game's language name is unreadable: the client plays Sora");
        if (g_lookFiles > 0)
            Log("client look: the Roxas files for all %d bodies and %d close-ups are installed (base: %s)", kBodyTwins,
                kTwinCount - kBodyTwins, aus);
    }
    if (want && g_lookFiles < 0) return;
    if (PlayerAreaFile("", true)) {  // any file listed: a save's room is loading
        LookNote(3, "player files are listed: the names change at the title");
        return;
    }
    for (int k = 0; k < kTwinCount; ++k) {
        if (crossed[k] == want) continue;
        char held[32];
        std::memcpy(held, reinterpret_cast<void*>(rows[k][0] + 8), 32);
        std::memcpy(reinterpret_cast<void*>(rows[k][0] + 8), reinterpret_cast<void*>(rows[k][1] + 8), 32);
        std::memcpy(reinterpret_cast<void*>(rows[k][1] + 8), held, 32);
    }
    std::memset(g_twinFiles, 0, sizeof(g_twinFiles));  // the twins' names changed
    g_lookNote = 0;
    Log("client look: %s: object 0x54 is now %.32s, 0x5A5A %.32s", want ? "Roxas (co-op on, the client)"
        : "Sora's names back (co-op off)", reinterpret_cast<const char*>(rows[0][0] + 8),
        reinterpret_cast<const char*>(rows[0][1] + 8));
}

bool SoloCopyRideObject(std::uint32_t objId) {
    if (!objId || !g_rideCount) return false;
    std::uint16_t room = RoomNow();
    for (int i = 0; i < g_rideCount; ++i)
        if (g_rides[i].objId == objId && g_rides[i].room == room) return true;
    return false;
}

bool SoloCopyOwnRide(std::uint32_t objId, std::uint16_t serial) {
    if (!serial || !g_rideCount) return false;
    std::uint16_t room = RoomNow();
    for (int i = 0; i < g_rideCount; ++i)
        if (g_rides[i].objId == objId && g_rides[i].serial == serial && g_rides[i].room == room) return true;
    return false;
}

}  // namespace kh2coop
