// The co-op save file (TODO 5.7; user picks session 25, 2026-10-10): LOAD
// (CO-OP) and a NEW GAME with Play Style Co-op (TODO 5.40) list and save to
// "<game exe folder>\KH2 Coop saves\KHIIFM_WW.png", NEW GAME and LOAD to the
// player's normal Steam save, on both PCs. A missing co-op file starts empty
// (your word 2026-12-21; until then the first LOAD (CO-OP) copied the Steam save):
// the game's own new-save path makes it, as on a first launch (L2439).
//
// How the game keeps its save (VERIFIED_OFFSETS 'Save container'): the KH2
// save file is read once at start-up into a "container" (exe+0xFEF80, made by
// exe+0x101000), pointer exe+0x79CB10. The save list and every save read or
// write go through that pointer each time, and a save writes the whole
// container back to the file whose path is stored in it (exe+0x100810). So we
// open a second container on our file and swap the pointer when the title's
// LOAD (CO-OP) is confirmed, and swap it back for NEW GAME / LOAD.
// exe+0xFEF80 builds the file path with exe+0x103E40 (always under
// Documents\My Games\...\<Steam ID>); our hook on it gives our folder instead
// while we open ours. Given no name and no file, exe+0xFEF80 makes a new save
// from the game data's template and writes it (exe+0x100810), the way the
// first launch makes the Steam save; given a name and no file it makes nothing
// a save could be written with, so an existing file takes a named open and a
// missing one the no-name path. The file stays encrypted with the player's
// own Steam key, so a copy only opens for the same Steam account.
// A save the file has no entry left for crashed the game (F686): its write step doesn't check. We fail that step
// before anything is stored, so the game shows its own 'save failed' and the file stays as it was (TODO 1.237).
// KH2COOP_COOP_SAVE_DIR=<folder> uses another folder (our tests, two copies on one PC).

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "common.hpp"
#include "coop_save.hpp"
#include "game.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kSavePath = 0x103E40;  // void(name, dir out, file out)
constexpr std::uint8_t kSavePathBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x56, 0x57,
                                           0x48, 0x81, 0xEC, 0x60, 0x01, 0x00, 0x00};
constexpr std::uintptr_t kSaveWrite = 0x100810;  // i32(container): writes the container to its file
constexpr std::uint8_t kSaveWriteBytes[] = {0x48, 0x8B, 0xC4, 0x56, 0x57, 0x41, 0x56,
                                            0x48, 0x81, 0xEC, 0xB0, 0x05, 0x00, 0x00};
constexpr std::uintptr_t kOpen = 0xFEF80;  // container*(memory, slot size, slot count, name; null = the Steam save)
constexpr std::uint8_t kOpenBytes[] = {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57};
constexpr std::uint8_t kNewBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9};  // game::kNew
constexpr std::uintptr_t kCardWrite = 0x100340;  // i64(i32 fd, void* data, u32 size): stores one entry, writes the file
constexpr std::uint8_t kCardWriteBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x3D};
constexpr std::uintptr_t kFindEntry = 0x100E50;  // i32(container, name): its entry, else the first empty one, else -1
constexpr std::uint8_t kFindEntryBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57};
constexpr std::uintptr_t kCardMode = 0x713398, kCardLoose = 0x79CC28;  // i32: 1 = a save entry; not 0 = loose files
constexpr std::uintptr_t kCardPath = 0x79CD40, kCardResult = 0x79CC20;  // char[0x104]; i32: the size, negative = failed
constexpr std::uintptr_t kContainer = 0x79CB10;                         // container*: the KH2 save in use
constexpr std::uintptr_t kSlotSize = 0x79CC2C, kSlotCount = 0x79CD34;  // i32, set by exe+0x101000

// Container layout (exe+0xFEF80): +0x00 16-byte header (the Steam key check), +0x10 data*,
// +0x3C status (0 read; after the game's writer exe+0x100810 the size it wrote; -1 file missing/empty or the write
// failed, -2 locked), +0x40 folder, +0x144 "\<file name>".
constexpr std::size_t kContainerSize = 0x178, kHeaderSize = 16, kDataOff = 0x10, kStatusOff = 0x3C,
                      kDirOff = 0x40, kDirSize = 0x104, kFileOff = 0x144, kFileSize = 0x20;

using PFN_SavePath = void(__fastcall*)(const char*, char*, char*);
using PFN_SaveWrite = std::int32_t(__fastcall*)(void*);
using PFN_CardWrite = std::int64_t(__fastcall*)(std::int32_t, void*, std::uint32_t);
using PFN_FindEntry = std::int32_t(__fastcall*)(void*, const char*);
using PFN_Open = void*(__fastcall*)(void*, std::int32_t, std::int32_t, const char*);
using PFN_New = void*(__fastcall*)(std::size_t);
PFN_SavePath g_realSavePath = nullptr;
PFN_SaveWrite g_realSaveWrite = nullptr;
PFN_CardWrite g_realCardWrite = nullptr;

bool g_on = false;
char g_dir[MAX_PATH] = {};  // our folder (ANSI, as the game's paths), no trailing backslash
bool g_opening = false;     // our exe+0xFEF80 call is running
char g_file[kFileSize] = {};  // the Steam save's file name ("\KHIIFM_WW.png"): ours has the same
void* g_real = nullptr;     // the game's own container (the Steam save)
void* g_coop = nullptr;     // ours

const char* Str(void* container, std::size_t off) { return static_cast<const char*>(container) + off; }

bool SameBytes(std::uintptr_t rva, const std::uint8_t* bytes, std::size_t size) {
    return std::memcmp(reinterpret_cast<const void*>(ExeBase() + rva), bytes, size) == 0;
}

void __fastcall HookSavePath(const char* name, char* dir, char* file) {
    if (!g_opening || !file) {
        g_realSavePath(name, dir, file);
        return;
    }
    strcpy_s(dir, kDirSize, g_dir);
    strcpy_s(file, kFileSize, g_file);  // also for no name (a new file), where the game passes its folder's name
}

std::int32_t __fastcall HookSaveWrite(void* container) {
    std::int32_t result = g_realSaveWrite(container);
    const char* which = container == g_coop                                  ? "the CO-OP save file"
                        : container == (g_real ? g_real : ReadExe<void*>(kContainer)) ? "the Steam save"
                                                                             : "another save file";
    Log("save: the game wrote %s (%s), result %d, co-op %s", which, container == g_coop ? g_dir : Str(container, kFileOff),
        result, CoopActive() ? "on" : "off");
    return result;
}

// Refused here and not in the store or the file write: after a failed file write the game takes the entry out again,
// and with no entry that moves the whole table (exe+0x1004D0, Ghidra).
std::int64_t __fastcall HookCardWrite(std::int32_t fd, void* data, std::uint32_t size) {
    void* container = ReadExe<void*>(kContainer);
    if (data && container && ReadExe<std::int32_t>(kCardMode) == 1 && ReadExe<std::int32_t>(kCardLoose) == 0) {
        const char* path = reinterpret_cast<const char*>(ExeBase() + kCardPath);
        const char* slash = std::strrchr(path, '/');
        const char* name = slash ? slash + 1 : path;  // as exe+0x101590 names the entry
        if (reinterpret_cast<PFN_FindEntry>(ExeBase() + kFindEntry)(container, name) < 0) {
            Log("save: REFUSED %s: the save file has no entry left for it; nothing written. Save over another slot", name);
            *reinterpret_cast<std::int32_t volatile*>(ExeBase() + kCardResult) = -1;
            return 0;
        }
    }
    return g_realCardWrite(fd, data, size);
}

// Opens our container the first time; a missing file starts empty (see the top).
bool OpenCoop() {
    if (g_coop) return true;
    void* real = ReadExe<void*>(kContainer);
    if (!real) {
        Log("co-op save: the game has no save file open (no Steam save yet?); LOAD (CO-OP) can't be used");
        return false;
    }
    char coopPath[2 * MAX_PATH], name[64];
    std::snprintf(coopPath, sizeof(coopPath), "%s%s", g_dir, Str(real, kFileOff));
    const bool fresh = GetFileAttributesA(coopPath) == INVALID_FILE_ATTRIBUTES;
    const DWORD error = fresh ? GetLastError() : 0;
    if (fresh && error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) {  // never an empty file over real saves
        Log("co-op save: %s can't be checked (error %lu); LOAD (CO-OP) can't be used now", coopPath, error);
        return false;
    }
    if (fresh) {
        char part[MAX_PATH];  // the folder and any missing parents
        strcpy_s(part, g_dir);
        for (char* p = part + 3; *p; ++p)
            if (*p == '\\' || *p == '/') {
                char c = *p;
                *p = 0;
                CreateDirectoryA(part, nullptr);
                *p = c;
            }
        CreateDirectoryA(part, nullptr);
    } else {
        // The game's open hands any non-empty file to its PNG reader, which froze on a cut-short one (F1495). A save
        // file holds the data raw, so one smaller than the data (the game's own size, exe+0xFEF80) is refused first.
        // shortcut: a full-size file with damaged bytes still reaches the reader; a deeper check if one is ever seen.
        const std::int64_t need =
            ((std::int64_t{ReadExe<std::int32_t>(kSlotSize)} + 0x158) * ReadExe<std::int32_t>(kSlotCount) + 0x40F) &
            ~std::int64_t{0x3FF};
        WIN32_FILE_ATTRIBUTE_DATA info{};
        const bool file = GetFileAttributesExA(coopPath, GetFileExInfoStandard, &info) &&
                          !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
        const std::int64_t size = file ? std::int64_t{info.nFileSizeHigh} << 32 | info.nFileSizeLow : -1;
        if (size < need) {
            if (file)
                Log("co-op save: %s is too small to hold a save (%lld bytes, a save needs %lld): damaged or cut short; "
                    "LOAD (CO-OP) can't be used. Delete it: the next LOAD (CO-OP) starts a new, empty one",
                    coopPath, size, need);
            else
                Log("co-op save: %s is not a file; LOAD (CO-OP) can't be used. Remove it: the next LOAD (CO-OP) "
                    "starts a new, empty one", coopPath);
            return false;
        }
    }
    void* memory = reinterpret_cast<PFN_New>(ExeBase() + game::kNew)(kContainerSize);
    if (!memory) return false;
    std::snprintf(name, sizeof(name), "KH2 Coop saves%s", Str(real, kFileOff));
    strcpy_s(g_file, Str(real, kFileOff));
    g_opening = true;
    void* coop = reinterpret_cast<PFN_Open>(ExeBase() + kOpen)(memory, ReadExe<std::int32_t>(kSlotSize),
                                                               ReadExe<std::int32_t>(kSlotCount), fresh ? nullptr : name);
    g_opening = false;
    // A copy for another Steam account leaves the data empty or the header wrong. A cut-short file was refused
    // above; a full-size one with damaged bytes may still freeze the game's PNG reader inside kOpen (F1495).
    auto data = *reinterpret_cast<void* const*>(static_cast<char*>(coop) + kDataOff);
    std::int32_t status = *reinterpret_cast<const std::int32_t*>(static_cast<char*>(coop) + kStatusOff);
    if (status < 0 || std::strcmp(Str(coop, kDirOff), g_dir) != 0 || !data ||
        std::memcmp(coop, real, kHeaderSize) != 0 || std::memcmp(data, coop, kHeaderSize) != 0) {
        Log("co-op save: could not read %s (status %d, folder \"%s\", %s); LOAD (CO-OP) can't be used. If it was "
            "copied from another PC or Steam account, delete it: the next LOAD (CO-OP) starts a new, empty one",
            coopPath, status, Str(coop, kDirOff),
            std::memcmp(coop, real, kHeaderSize) != 0 ? "not this Steam account's save" : "no save data");
        return false;  // the container stays allocated: freeing it needs more of the game's code
    }
    g_real = real;
    g_coop = coop;
    Log("co-op save: %s %s (slot size %d, %d slots)%s", fresh ? "started an empty" : "opened", coopPath,
        ReadExe<std::int32_t>(kSlotSize), ReadExe<std::int32_t>(kSlotCount),
        !fresh ? "" : GetFileAttributesA(coopPath) != INVALID_FILE_ATTRIBUTES ? ", written now" : ", written at the first save");
    return true;
}

}  // namespace

void CoopSaveInit() {
    if (SameBytes(kFindEntry, kFindEntryBytes, sizeof(kFindEntryBytes)))
        HookFunctionAlways(kCardWrite, kCardWriteBytes, sizeof(kCardWriteBytes), reinterpret_cast<void*>(HookCardWrite),
                           reinterpret_cast<void**>(&g_realCardWrite), "save entry write (full save file)");
    char custom[MAX_PATH];
    if (EnvStr("KH2COOP_COOP_SAVE_DIR", custom, sizeof(custom))) {
        wchar_t wide[MAX_PATH];
        MultiByteToWideChar(CP_UTF8, 0, custom, -1, wide, MAX_PATH);
        WideCharToMultiByte(CP_ACP, 0, wide, -1, g_dir, sizeof(g_dir), nullptr, nullptr);
    } else {
        DWORD len = GetModuleFileNameA(nullptr, g_dir, sizeof(g_dir));
        char* slash = len && len < sizeof(g_dir) ? std::strrchr(g_dir, '\\') : nullptr;
        if (slash) strcpy_s(slash, sizeof(g_dir) - (slash - g_dir), "\\KH2 Coop saves");
        else g_dir[0] = 0;
    }
    std::size_t len = std::strlen(g_dir);
    while (len && (g_dir[len - 1] == '\\' || g_dir[len - 1] == '/')) g_dir[--len] = 0;
    if (!len || len + kFileSize >= kDirSize) {
        Log("co-op save: OFF: the co-op save folder \"%s\" is empty or too long", g_dir);
        return;
    }
    if (!SameBytes(kOpen, kOpenBytes, sizeof(kOpenBytes)) || !SameBytes(game::kNew, kNewBytes, sizeof(kNewBytes))) {
        Log("co-op save: OFF: the game's save code differs (different game build?)");
        return;
    }
    g_on = HookFunctionAlways(kSavePath, kSavePathBytes, sizeof(kSavePathBytes), reinterpret_cast<void*>(HookSavePath),
                              reinterpret_cast<void**>(&g_realSavePath), "save path (co-op save)") &&
           HookFunctionAlways(kSaveWrite, kSaveWriteBytes, sizeof(kSaveWriteBytes),
                              reinterpret_cast<void*>(HookSaveWrite), reinterpret_cast<void**>(&g_realSaveWrite),
                              "save write (co-op save)");
    Log("co-op save: %s%s", g_on ? "LOAD (CO-OP) uses the co-op save file in " : "OFF (hooks failed)",
        g_on ? g_dir : "");
}

bool CoopSavePrepare() { return g_on && OpenCoop(); }

bool CoopSaveSelect(bool coop) {
    void* now = ReadExe<void*>(kContainer);
    if (!coop) {
        if (g_coop && now == g_coop) {
            *reinterpret_cast<void* volatile*>(ExeBase() + kContainer) = g_real;
            Log("co-op save: back to your Steam save");
        }
        return true;
    }
    if (!g_on || !OpenCoop()) return false;
    if (now != g_coop) {
        if (now != g_real) {
            Log("co-op save: the game's own save container changed since we opened ours; keeping the new one as the "
                "Steam save");
            g_real = now;
        }
        *reinterpret_cast<void* volatile*>(ExeBase() + kContainer) = g_coop;
        Log("co-op save: the save list and saves now use the co-op save file");
    }
    return true;
}

}  // namespace kh2coop
