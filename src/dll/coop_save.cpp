// The co-op save file (TODO 5.7; user picks session 25, 2026-10-10): LOAD
// (CO-OP) and a NEW GAME with Play Style Co-op (TODO 5.40) list and save to
// "Documents\My Games\KINGDOM HEARTS HD 1.5+2.5 ReMIX\KH2 Coop\KHIIFM_WW.png" (your
// pick 2026-12-23; before, "KH2 Coop saves" in the game exe's folder: MoveOldSaves), NEW GAME and
// LOAD to the player's normal Steam save, on both PCs. A missing co-op file starts empty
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
// KH2COOP_COOP_SAVE_DIR=<folder> uses another folder (our tests, two copies on one PC), and with it
// KH2COOP_COOP_SAVE_OLD=<folder> plays the old folder.

#include <windows.h>

#include <shlobj.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include "common.hpp"
#include "coop_save.hpp"
#include "diag_hud.hpp"
#include "game.hpp"

namespace kh2coop {
namespace {

constexpr char kFolder[] = "\\My Games\\KINGDOM HEARTS HD 1.5+2.5 ReMIX\\KH2 Coop";  // under Documents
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
char g_old[MAX_PATH] = {};  // where the co-op saves were until 2026-12-23; empty = nothing to move from there
char g_backup[MAX_PATH + 64] = {};  // the old folder's file once its saves were moved
bool g_opening = false;     // our exe+0xFEF80 call is running
char g_file[kFileSize] = {};  // the Steam save's file name ("\KHIIFM_WW.png"): ours has the same
void* g_real = nullptr;     // the game's own container (the Steam save)
void* g_coop = nullptr;     // ours
bool g_kept = false;        // this start of the game has made its .bak
CoopSaveRefusal g_refusal;   // why the last try to open ours failed (TODO 7.12)
bool g_refused = false;

// A path for the log: from "My Games" on, without the Windows user name.
const char* Shown(const char* path) {
    const char* from = std::strstr(path, "My Games\\");
    return from ? from : path;
}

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

bool Missing(const char* path) {  // surely not there; any other error isn't 'missing'
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return false;
    const DWORD error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

void SetBackup() {
    if (*g_old) std::snprintf(g_backup, sizeof(g_backup), "%s\\old saves, moved to Documents (backup).png", g_old);
}

void MakeFolder(const char* dir) {  // and any missing parents
    char part[MAX_PATH];
    strcpy_s(part, dir);
    for (char* p = part + 3; *p; ++p)
        if (*p == '\\' || *p == '/') {
            char c = *p;
            *p = 0;
            CreateDirectoryA(part, nullptr);
            *p = c;
        }
    CreateDirectoryA(part, nullptr);
}

bool Flush(const char* path) {  // onto the disk, before anything counts on it
    const HANDLE file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    const bool ok = FlushFileBuffers(file) != 0;
    CloseHandle(file);
    return ok;
}

std::string Beside(const char* ending) {  // our file's path with another ending
    const std::string path = std::string(g_dir) + g_file;
    return path.substr(0, path.rfind('.')) + ending;
}

bool CopyOver(const char* from, const char* to) {  // a read-only mark isn't kept: it would stop the next copy
    SetFileAttributesA(to, FILE_ATTRIBUTE_NORMAL);
    return CopyFileA(from, to, FALSE) && SetFileAttributesA(to, FILE_ATTRIBUTE_NORMAL);
}

// The .bak gets a name with the date, so that no later save replaces it. True when no .bak is left.
bool SetBakAside() {
    const std::string bak = Beside(".bak");
    if (Missing(bak.c_str())) return true;
    SYSTEMTIME now;
    GetLocalTime(&now);
    char ending[64];
    std::snprintf(ending, sizeof(ending), " until %04u-%02u-%02u %02u.%02u.%02u.bak", now.wYear, now.wMonth, now.wDay,
                  now.wHour, now.wMinute, now.wSecond);
    const bool ok = MoveFileExA(bak.c_str(), Beside(ending).c_str(), MOVEFILE_WRITE_THROUGH) != 0;
    Log("co-op save: the backup %s %s", ok ? "is kept as" : "could NOT be kept as", Shown(Beside(ending).c_str()));
    return ok;
}

// Before the first save of each start of the game, the file as it was is kept as .bak (a save writes it twice, so a copy per
// write would keep no older save). A copy keeps the file's time: a .bak newer than the file means an older file was put back.
void KeepBak() {
    const std::string file = Beside(".png"), bak = Beside(".bak");
    WIN32_FILE_ATTRIBUTE_DATA now{}, kept{};
    const bool newer = GetFileAttributesExA(file.c_str(), GetFileExInfoStandard, &now) &&
                       GetFileAttributesExA(bak.c_str(), GetFileExInfoStandard, &kept) &&
                       CompareFileTime(&kept.ftLastWriteTime, &now.ftLastWriteTime) > 0;
    if (newer && !SetBakAside()) return;
    const bool ok = CopyOver(file.c_str(), bak.c_str());
    Log("co-op save: the saves as they were %s %s", ok ? "are kept as" : "could NOT be kept as", Shown(bak.c_str()));
}

// The game writes over its one file in place (L2557), so a power cut in that moment could damage every co-op save (TODO 5.52).
// Ours is written over a copy of it, which takes the file's name once it is on the disk: the file is always the whole old one
// or the whole new one. The copy is made first because the game doesn't check that it could make a new file (exe+0x145170). It
// is called .tmp because OneDrive, which many have on Documents, leaves those alone.
bool WriteBeside(void* container, const std::string& next) {
    const std::string file = Beside(".png");
    bool ok = CopyOver(file.c_str(), next.c_str());
    if (ok) {
        char* name = static_cast<char*>(container) + kFileOff;
        strcpy_s(name, kFileSize, next.c_str() + next.rfind('\\'));
        ok = g_realSaveWrite(container) > 0;
        strcpy_s(name, kFileSize, g_file);
        ok = ok && Flush(next.c_str());
        for (int tries = 0; ok; ++tries) {  // another program may be reading the file for a moment
            if (MoveFileExA(next.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
            if (tries == 4) break;
            Sleep(50);
        }
    }
    Log("co-op save: the save couldn't be written beside the old one (error %lu): written over it, as the game does", GetLastError());
    return false;
}

std::int32_t __fastcall HookSaveWrite(void* container) {
    const bool ours = g_coop && container == g_coop;
    if (ours && !g_kept) KeepBak();
    g_kept = g_kept || ours;
    const std::string next = ours ? Beside(".tmp") : "";
    const bool beside = ours && WriteBeside(container, next);
    const std::int32_t result = beside ? *reinterpret_cast<const std::int32_t*>(static_cast<char*>(container) + kStatusOff)
                                       : g_realSaveWrite(container);
    if (ours && !beside && result > 0) DeleteFileA(next.c_str());  // only now: until here it may be the one whole new file
    const char* which = container == g_coop                                  ? "the CO-OP save file"
                        : container == (g_real ? g_real : ReadExe<void*>(kContainer)) ? "the Steam save"
                                                                             : "another save file";
    Log("save: the game wrote %s (%s), result %d, co-op %s", which, container == g_coop ? Shown(g_dir) : Str(container, kFileOff),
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

bool ReadWhole(const char* path, std::string* out) {
    std::ifstream file(path, std::ios::binary);
    out->assign(std::istreambuf_iterator<char>(file), {});
    return file.is_open() && !file.bad() && !out->empty();
}

// The first time in the new folder, the old one's file is copied there, the copy compared with it byte for byte, and the old
// file only renamed, as a backup. If any step fails the old folder stays in use this session: never an empty list instead.
void MoveOldSaves(const char* file) {
    char from[2 * MAX_PATH], to[2 * MAX_PATH], part[2 * MAX_PATH];
    std::snprintf(from, sizeof(from), "%s%s", g_old, file);
    std::snprintf(to, sizeof(to), "%s%s", g_dir, file);
    std::snprintf(part, sizeof(part), "%s.part", to);
    if (!*g_old || Missing(from)) return;
    if (!Missing(to)) {
        Log("co-op save: %s is in use; the one in the old folder is left alone", Shown(to));
        return;
    }
    std::string old, copy;
    MakeFolder(g_dir);
    if (!CopyFileA(from, part, FALSE) || !ReadWhole(from, &old) || !ReadWhole(part, &copy) || old != copy ||
        !Flush(part) || !MoveFileExA(part, to, MOVEFILE_WRITE_THROUGH)) {
        const DWORD error = GetLastError();
        DeleteFileA(part);
        if (!Missing(to)) return;  // another copy of the game moved them just now
        Log("co-op save: the saves could NOT be moved to %s (error %lu, %zu of %zu bytes): the old folder stays in use",
            Shown(g_dir), error, copy.size(), old.size());
        strcpy_s(g_dir, g_old);
        return;
    }
    const bool renamed = MoveFileExA(from, g_backup, MOVEFILE_WRITE_THROUGH) != 0;
    Log("co-op save: the saves (%zu bytes) are in %s now; the old file is %s", old.size(), Shown(g_dir),
        renamed ? "kept beside it as a backup" : "still in the old folder (it couldn't be renamed)");
}

// The file can't be used: the title shows why and what to do (TODO 7.12; the log has the details). It's never replaced here
// (your pick 2026-12-28). `fix` null = the file itself is bad: its .bak takes its place if there is one, else a new one.
bool Refuse(const char* why, const char* fix = nullptr) {
    CoopSaveRefusal& r = g_refusal;
    const std::string bak = Beside(".bak");
    const char *png = *g_file ? g_file + 1 : "", *old = bak.c_str() + bak.rfind('\\') + 1;
    r.bak = *g_file && !Missing(bak.c_str());
    std::snprintf(r.why, sizeof(r.why), "%s", why);
    if (fix) std::snprintf(r.fix, sizeof(r.fix), "%s", fix);
    else if (r.bak) std::snprintf(r.fix, sizeof(r.fix), "Move %s away, rename its backup %s to %s and try again.", png, old, png);
    else std::snprintf(r.fix, sizeof(r.fix), "Move %s to another folder: the next try starts a new, empty one.", png);
    const char* shown = Shown(g_dir);
    std::snprintf(r.folder, sizeof(r.folder), "%s%s", shown == g_dir ? "" : "Documents\\", shown);
    g_refused = true;
    DiagHudNotice(true);
    Log("co-op save: the title says: %s %s", r.why, r.fix);
    return false;
}

// Opens our container the first time; a missing file starts empty (see the top).
bool OpenCoop() {
    if (g_coop) return true;
    if (!g_on) return Refuse("Co-op saves are off.", "The start of the mod's log says why (\"co-op save: OFF\").");
    void* real = ReadExe<void*>(kContainer);
    if (!real) {
        Log("co-op save: the game has no save file open (no Steam save yet?); LOAD (CO-OP) can't be used");
        return Refuse("The game has no save file open.", "Restart the game and try again.");
    }
    strcpy_s(g_file, Str(real, kFileOff));
    MoveOldSaves(g_file);
    char coopPath[2 * MAX_PATH], name[64];
    std::snprintf(coopPath, sizeof(coopPath), "%s%s", g_dir, Str(real, kFileOff));
    const bool fresh = GetFileAttributesA(coopPath) == INVALID_FILE_ATTRIBUTES;
    const DWORD error = fresh ? GetLastError() : 0;
    if (fresh && error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) {  // never an empty file over real saves
        Log("co-op save: %s can't be checked (error %lu); LOAD (CO-OP) can't be used now", Shown(coopPath), error);
        return Refuse("Windows can't open the co-op save.", "Check that its folder opens (OneDrive, permissions) and try again.");
    }
    if (fresh && *g_backup && !Missing(g_backup)) {
        Log("co-op save: %s isn't there, but your saves were moved there before: no empty list is started. Put that file "
            "back, or the .bak beside it if there is one, or the older backup %s, under its name; to start over, delete the "
            "older backup", Shown(coopPath), g_backup);
        return Refuse("The co-op save file is missing.", Missing(Beside(".bak").c_str())
                          ? "Put it back. An older backup is in the game's own folder, under KH2 Coop saves."
                          : "Put it back, or rename its backup, the .bak file there, to .png, and try again.");
    }
    if (fresh) {
        MakeFolder(g_dir);
        if (!SetBakAside())  // never an empty list that a later save copies over the last backup
            return Refuse("The co-op save file is missing.", "Rename its backup, the .bak file there, to .png and try again.");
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
                    "LOAD (CO-OP) can't be used. If a .bak file is beside it, give that one its name. With none, delete it: the "
                    "next LOAD (CO-OP) starts a new, empty one",
                    Shown(coopPath), size, need);
            else
                Log("co-op save: %s is not a file; LOAD (CO-OP) can't be used. Remove it: the next LOAD (CO-OP) "
                    "starts a new, empty one", Shown(coopPath));
            return file ? Refuse("The co-op save file is damaged.")
                        : Refuse("A folder has the save's name.", "Move that folder away and try again.");
        }
    }
    void* memory = reinterpret_cast<PFN_New>(ExeBase() + game::kNew)(kContainerSize);
    if (!memory) return Refuse("The game is out of memory.", "Restart the game and try again.");
    std::snprintf(name, sizeof(name), "KH2 Coop saves%s", Str(real, kFileOff));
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
        Log("co-op save: could not read %s (status %d, folder \"%s\", %s); LOAD (CO-OP) can't be used. If a .bak file is "
            "beside it, give that one its name. If it was copied from another PC or Steam account, delete it: the next LOAD "
            "(CO-OP) starts a new, empty one",
            Shown(coopPath), status, Shown(Str(coop, kDirOff)),
            std::memcmp(coop, real, kHeaderSize) != 0 ? "not this Steam account's save" : "no save data");
        // The container stays allocated: freeing it needs more of the game's code.
        return Refuse(std::memcmp(coop, real, kHeaderSize) != 0 ? "Another account's co-op save."
                                                                : "The co-op save file can't be read.");
    }
    g_real = real;
    g_coop = coop;
    g_refused = false;
    DiagHudNotice(false);
    Log("co-op save: %s %s (slot size %d, %d slots)%s", fresh ? "started an empty" : "opened", Shown(coopPath),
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
        EnvStr("KH2COOP_COOP_SAVE_OLD", g_old, sizeof(g_old));
        SetBackup();
    } else {
        DWORD len = GetModuleFileNameA(nullptr, g_old, sizeof(g_old));
        char* slash = len && len < sizeof(g_old) ? std::strrchr(g_old, '\\') : nullptr;
        if (slash) strcpy_s(slash, sizeof(g_old) - (slash - g_old), "\\KH2 Coop saves");
        else g_old[0] = 0;
        SetBackup();
        char documents[MAX_PATH] = {};  // asked as the game asks for its own save folder (exe+0x103E40)
        if (SHGetFolderPathA(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, documents) == S_OK &&
            !std::strchr(documents, '?') && std::strlen(documents) + sizeof(kFolder) + kFileSize < kDirSize) {
            std::snprintf(g_dir, sizeof(g_dir), "%s%s", documents, kFolder);
        } else {
            Log("co-op save: no usable Documents folder: the co-op saves stay in the game's folder");
            strcpy_s(g_dir, g_old);
            g_old[0] = 0;
        }
    }
    std::size_t len = std::strlen(g_dir);
    while (len && (g_dir[len - 1] == '\\' || g_dir[len - 1] == '/')) g_dir[--len] = 0;
    if (!len || len + kFileSize >= kDirSize) {
        Log("co-op save: OFF: the co-op save folder \"%s\" is empty or too long", Shown(g_dir));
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
        g_on ? Shown(g_dir) : "");
}

bool CoopSavePrepare() { return OpenCoop(); }

const CoopSaveRefusal* CoopSaveRefused() { return g_refused ? &g_refusal : nullptr; }

bool CoopSaveSelect(bool coop) {
    void* now = ReadExe<void*>(kContainer);
    if (!coop) {
        DiagHudNotice(false);
        if (g_coop && now == g_coop) {
            *reinterpret_cast<void* volatile*>(ExeBase() + kContainer) = g_real;
            Log("co-op save: back to your Steam save");
        }
        return true;
    }
    if (!OpenCoop()) return false;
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
