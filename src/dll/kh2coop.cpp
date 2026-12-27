// kh2coop.dll: loaded by OpenKH Panacea from <mod_path>\kh2\dll\.
// Panacea calls OnInit(modFolder) once at startup and OnFrame() once per game
// frame on the game's own thread (see OpenKh.Research.Panacea/Panacea.cpp,
// LoadDLLs / FrameHook).
//
// Slice 1: prove we run inside the game. Read-only: logs world/room and
// Sora's HP once a second to kh2coop_<pid>.log next to this DLL.
// Slice 2a: also logs what XInput reports inside the game process (which pad
// slots are connected and button changes), so we can see how Steam Input
// presents each physical controller before filtering pads per game copy.
// Slice 2b: per-copy controller assignment for running two copies on one PC.
// Both are off unless the copy is launched with these environment variables:
//   KH2COOP_PAD=<n>          this copy is driven by XInput slot n only: after KH2's
//                            input collector runs each frame, we overwrite its raw
//                            slot 0 with that pad (PS2 layout) and clear the rest.
//                            Also filters the game's own XInputGetState calls.
//   KH2COOP_BACKGROUND=1     this copy keeps reading input while unfocused
//   KH2COOP_XINPUT_ONLY=1    Steam Input reports no controllers to the game and
//                            DirectInput lists no game controllers (keyboard and
//                            mouse untouched), so every pad goes through XInput,
//                            where KH2COOP_PAD filters it. (Refusing the whole
//                            "SteamInput006" interface crashes the game: it
//                            never null-checks.) KH2 enumerates DirectInput
//                            devices with DI8DEVCLASS_GAMECTRL at exe+0x133642.
// Done by swapping two entries in the game exe's import table: XInputGetState
// (XINPUT1_4 ordinal 2) and GetForegroundWindow. The game only acts on pad
// input while its window is the foreground window.

#include <winsock2.h>
#include <windows.h>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <xinput.h>

#include <MinHook.h>

#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <share.h>

#include "avatar_link.hpp"
#include "solo_copy.hpp"
#include "common.hpp"
#include "game.hpp"
#include "liveness.hpp"
#include "puppet.hpp"
#include "aggro.hpp"
#include "follow.hpp"
#include "gummi_flight.hpp"
#include "gummi_menu.hpp"
#include "load_barrier.hpp"
#include "scene_sync.hpp"
#include "game_over.hpp"
#include "mickey_sync.hpp"
#include "story_sync.hpp"
#include "world_sync.hpp"
#include "spawn_sync.hpp"
#include "downed.hpp"
#include "fx_pool.hpp"
#include "pause_sync.hpp"
#include "watch.hpp"
#include "party_hud.hpp"
#include "cutscene_twin.hpp"
#include "roxas_voice.hpp"
#include "spawn_step.hpp"
#include "title_menu.hpp"
#include "coop_save.hpp"
#include "crowd_sync.hpp"
#include "crown.hpp"
#include "skip_sync.hpp"
#include "link_menu.hpp"
#include "link_watch.hpp"
#include "motion_mirror.hpp"
#include "world_census.hpp"
#include "diag_hud.hpp"
#include "form_look.hpp"
#include "auto_limit.hpp"

using namespace kh2coop;

namespace {

// Verified addresses: see VERIFIED_OFFSETS.md.
constexpr std::uintptr_t kSlotStride = 0x278;      // party slots sit below Sora

constexpr char kExeName[] = "KINGDOM HEARTS II FINAL MIX.exe";

HMODULE g_self = nullptr;
std::uintptr_t g_exeBase = 0;
FILE* g_log = nullptr;
std::uint64_t g_frame = 0;
DWORD g_padConnected = 0;          // bit i = XInput slot i connected
WORD g_padButtons[XUSER_MAX_COUNT] = {};
std::uint8_t g_lastStatus[3 + 6 * 4] = {};
bool g_inputDebug = false;         // KH2COOP_INPUT_DEBUG=1: log pads and raw input slots

// KH2's own input slots (leads from Volpestyle's input RE, being verified):
// *(exe+0x79CF00) = input struct; raw slot i at +0x18 + i*0x44 (u16 buttons,
// u8 right X/Y, u8 left X/Y, 0x80 = centred); +0x14 controller count;
// +0x129C index of the controller the collector swapped into slot 0.
constexpr std::uintptr_t kInputStructPtr = 0x79CF00;
constexpr int kRawSlots = 8;
std::uint8_t g_lastRaw[kRawSlots][6] = {};
std::int32_t g_lastActive = -2, g_lastCount = -2;

// Input collector, exe+0x105810 (lead: Volpestyle INPUT_RE_SESSION "main input
// collector"); takes the input struct. Prologue checked before hooking.
constexpr std::uintptr_t kInputCollector = 0x105810;
constexpr std::uint8_t kInputCollectorBytes[] = {0x4C, 0x8B, 0xDC, 0x56, 0x48, 0x81, 0xEC, 0xF0, 0x00, 0x00, 0x00};
using PFN_InputCollector = void(__fastcall*)(void*);
PFN_InputCollector g_realInputCollector = nullptr;

// Slice 2b state.
using PFN_XInputGetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
using PFN_GetForegroundWindow = HWND(WINAPI*)();
using PFN_FindOrCreateUserInterface = void*(__cdecl*)(std::int32_t, const char*);
PFN_FindOrCreateUserInterface g_realFindOrCreateUserInterface = nullptr;
PFN_XInputGetState g_realXInputGetState = nullptr;
PFN_GetForegroundWindow g_realGetForegroundWindow = nullptr;
int g_assignedPad = -1;            // -1 = no filtering
int g_humanPad = -1;               // a virtual-pad copy's real pad while its script is silent (VPAD_HUMAN), -1 none
HWND g_gameWindow = nullptr;
void** g_xinputIatSlot = nullptr;  // where the game's XInputGetState pointer lives
volatile LONG g_hookCalls = 0;     // XInputGetState calls the game made through our hook
WORD g_hookButtons = 0;            // last buttons the game saw through the filter

}  // namespace

void kh2coop::Log(const char* fmt, ...) {
    if (!g_log) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(g_log, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, fmt);
    std::vfprintf(g_log, fmt, args);
    va_end(args);
    std::fputc('\n', g_log);
    std::fflush(g_log);
}

std::uintptr_t kh2coop::ExeBase() { return g_exeBase; }

bool kh2coop::Readable(std::uintptr_t address, std::uint32_t bytes) {
    std::uintptr_t end = address + bytes;
    if (end < address) return false;  // wrapped past 2^64: the loop below would never run and answer true
    while (address < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi))) return false;
        constexpr DWORD kReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                                    PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        if (mbi.State != MEM_COMMIT || !(mbi.Protect & kReadable) || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
            return false;
        address = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    }
    return true;
}


void kh2coop::CallerChain(char* out, unsigned size, int skip) {
    void* frames[10] = {};
    USHORT n = CaptureStackBackTrace(skip + 1, 10, frames, nullptr);
    unsigned used = 0;
    out[0] = 0;
    for (USHORT i = 0; i < n && used + 16 < size; ++i) {
        auto at = reinterpret_cast<std::uintptr_t>(frames[i]);
        int w = (at >= g_exeBase && at - g_exeBase < 0x4000000)
                    ? std::snprintf(out + used, size - used, "%s0x%llX", i ? " <- " : "",
                                    static_cast<unsigned long long>(at - g_exeBase))
                    : std::snprintf(out + used, size - used, "%s?", i ? " <- " : "");
        if (w < 0) break;
        used += static_cast<unsigned>(w);
    }
}

namespace {
// Two settings files (user decision 2026-10-08):
//   kh2coop.ini         [kh2coop]  the connection and the co-op features that must be the same on
//                                  both PCs (compared when the games connect); friend updates replace it.
//   kh2coop_player.ini  [player]   each player's own rules (kPlayerKeys); the PCs may differ, updates
//                                  never touch it, and the DLL writes it with the defaults if missing.
// A key is read from one file only: a personal key in kh2coop.ini is ignored (logged).
wchar_t g_iniPath[MAX_PATH] = {};        // empty = no kh2coop.ini
wchar_t g_playerIniPath[MAX_PATH] = {};  // empty = no kh2coop_player.ini (defaults)

constexpr const char* kPlayerKeys[] = {"DOWN_SECONDS", "ACHIEVEMENTS", "CUTSCENE_TWIN", "DIAG_HUD", "AUTO_LIMIT",
                                       "DEV_LOGS",     "REVENGE_MULT", "COPY_HUD_DRIVE"};

// The test logs (TODO 7.3, your pick 2026-11-14): log only, so each PC may differ. One left unset follows the personal
// DEV_LOGS switch (default 1 while the mod is tested); a value of its own still wins (a bench turning one on or off).
constexpr const char* kDevLogKeys[] = {"AGGRO_LOG", "PARITY",     "FX_LOG",     "TRAP_LOG", "ENEMY_TRACE",
                                       "CLAIM_LOG", "GRAB_TRACE", "HEAL_TRACE", "STAR_LOG"};

// Must match the defaults in the code (downed.cpp, InstallAchievementBlock, cutscene_twin.cpp, auto_limit.cpp, EnvInt,
// party_hud.cpp).
constexpr char kPlayerIniTemplate[] =
    "; KH2 Coop: YOUR OWN settings. Each player has their own copy of this file next to\r\n"
    "; \"KINGDOM HEARTS II FINAL MIX.exe\", and the two PCs may use different values.\r\n"
    "; Mod updates never replace it. Delete it to get the defaults back (the mod writes a new one).\r\n"
    "; The connection and the co-op features that must match on both PCs are in kh2coop.ini.\r\n"
    "[player]\r\n"
    "; seconds you stay down after a lethal hit before getting up by yourself\r\n"
    "; (you also get up 6 s after the fight ends, whichever comes first)\r\n"
    "DOWN_SECONDS=30\r\n"
    "; Steam achievements while co-op is set up: 0 = blocked, 1 = allowed\r\n"
    "ACHIEVEMENTS=0\r\n"
    "; the other player's Sora as a twin next to yours in story cutscenes (only while connected): 1 = on, 0 = off\r\n"
    "CUTSCENE_TWIN=1\r\n"
    "; diagnostic panel on the middle left (connection, ping, loss, enemies; F3 shows / hides it in game):\r\n"
    "; 1 = shown from the start, 0 = hidden until F3\r\n"
    "DIAG_HUD=0\r\n"
    "; the party members' Auto Limit: 1 = the game's own, 0 = unequipped on every character at each save load\r\n"
    "; (co-op only; equip it again in the Abilities menu and it stays until the next load)\r\n"
    "AUTO_LIMIT=1\r\n"
    "; the detailed test logs (what the host reads after a test session): 1 = on, 0 = off (play mode, small logs)\r\n"
    "DEV_LOGS=1\r\n"
    "; how much revenge each of your own Sora's hits adds to an enemy, times this number (host or friend)\r\n"
    "; (1 = the game's own, 1.2 = 1.2 times each hit's value, 0 = your hits add none)\r\n"
    "REVENGE_MULT=1\r\n"
    "; the other player's Drive gauge number by their party face (a test look, custom art to come): 1 = on, 0 = off\r\n"
    "COPY_HUD_DRIVE=0\r\n";

bool IsPlayerKey(const char* key) {
    for (const char* k : kPlayerKeys)
        if (std::strcmp(k, key) == 0) return true;
    return false;
}

// `file` next to module `m` (the game exe or this DLL).
bool PathNextTo(HMODULE m, const wchar_t* file, wchar_t* out) {
    DWORD len = GetModuleFileNameW(m, out, MAX_PATH);
    wchar_t* slash = len && len < MAX_PATH ? wcsrchr(out, L'\\') : nullptr;
    return slash && wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - out), file) == 0;
}

// The game folder first (it survives OpenKH "Build"; the DLL folder is regenerated by it), then next to the DLL.
bool FindSettingsFile(const wchar_t* file, wchar_t* out) {
    HMODULE modules[] = {GetModuleHandleW(nullptr), g_self};
    wchar_t path[MAX_PATH];
    for (HMODULE m : modules) {
        if (PathNextTo(m, file, path) && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            wcscpy_s(out, MAX_PATH, path);
            return true;
        }
    }
    return false;
}

// Co-op is set up = this game has a partner (PEER) and, unless it's over Steam, a link port (as AvatarLinkInit needs).
bool CoopSetUp() {
    char peer[64];
    return PeerSetting(peer, sizeof(peer)) && (_strnicmp(peer, "steam", 5) == 0 || ListenPort() > 0);
}
}  // namespace

void kh2coop::LoadSettingsFile() {
    if (FindSettingsFile(L"kh2coop.ini", g_iniPath)) {
        // An old or empty one next to the game would keep co-op off for good: then the mod's own counts (GitHub issue 8).
        wchar_t own[MAX_PATH];
        if (!CoopSetUp() && PathNextTo(g_self, L"kh2coop.ini", own) && _wcsicmp(own, g_iniPath) != 0 &&
            GetFileAttributesW(own) != INVALID_FILE_ATTRIBUTES) {
            Log("settings file: %ls has no usable PEER line: left out, the mod's own is used", g_iniPath);
            wcscpy_s(g_iniPath, own);
        }
        Log("settings file: %ls (environment variables override it)", g_iniPath);
    } else
        Log("settings file: none (kh2coop.ini in the game folder); using environment variables and defaults");
    if (FindSettingsFile(L"kh2coop_player.ini", g_playerIniPath)) {
        Log("personal settings: %ls", g_playerIniPath);
        return;
    }
    // First start: write the defaults into the game folder, where the player edits the file.
    wchar_t path[MAX_PATH];
    if (!PathNextTo(GetModuleHandleW(nullptr), L"kh2coop_player.ini", path)) return;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0, error = 0;
    bool ok = f != INVALID_HANDLE_VALUE &&
              WriteFile(f, kPlayerIniTemplate, sizeof(kPlayerIniTemplate) - 1, &written, nullptr) &&
              written == sizeof(kPlayerIniTemplate) - 1;
    if (!ok) error = GetLastError();
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (ok) {
        wcscpy_s(g_playerIniPath, path);
        Log("personal settings: none yet; wrote %ls with the defaults", path);
    } else {
        Log("personal settings: none, and %ls could not be written (error %lu); using the defaults", path, error);
    }
}

bool kh2coop::EnvStr(const char* name, char* out, unsigned size) {
    if (!size) return false;
    out[0] = 0;
    DWORD n = GetEnvironmentVariableA(name, out, size);
    if (n > 0 && n < size) return true;
    out[0] = 0;
    const char* key = std::strncmp(name, "KH2COOP_", 8) == 0 ? name + 8 : name;
    wchar_t wkey[64], wout[256];
    MultiByteToWideChar(CP_UTF8, 0, key, -1, wkey, 64);
    bool personal = IsPlayerKey(key);
    if (personal && g_iniPath[0] && GetPrivateProfileStringW(L"kh2coop", wkey, L"", wout, 256, g_iniPath) > 0)
        Log("settings: %s in kh2coop.ini is ignored; it's a personal setting, set it in kh2coop_player.ini", key);
    const wchar_t* file = personal ? g_playerIniPath : g_iniPath;
    if (!file[0]) return false;
    DWORD got = GetPrivateProfileStringW(personal ? L"player" : L"kh2coop", wkey, L"", wout, 256, file);
    if (got == 0) return false;
    WideCharToMultiByte(CP_UTF8, 0, wout, -1, out, static_cast<int>(size), nullptr, nullptr);
    return out[0] != 0;
}

// The UDP port this PC listens on: LISTEN, else the default one with PEER=local; 0 = none.
int kh2coop::ListenPort() {
    char peer[64];
    bool local = EnvStr("KH2COOP_PEER", peer, sizeof(peer)) && _stricmp(peer, "local") == 0;
    return EnvInt("KH2COOP_LISTEN", local ? kDefaultPort : 0);
}

bool kh2coop::PeerSetting(char* out, unsigned size) {
    if (!EnvStr("KH2COOP_PEER", out, size)) return false;
    char value[64], role[16];
    if (_stricmp(out, "steam") == 0) {
        // the host waits for its friend; a STEAM_ID meant for the friend's ini changes nothing there
        bool host = EnvStr("KH2COOP_ROLE", role, sizeof(role)) && _stricmp(role, "host") == 0;
        if (!host && EnvStr("KH2COOP_STEAM_ID", value, sizeof(value))) sprintf_s(out, size, "steam:%s", value);
    } else if (_stricmp(out, "local") == 0) {
        // no Host IP = this PC is the Host and learns the other's address (your pick 2026-12-21, TODO 7.6)
        if (!EnvStr("KH2COOP_LOCAL_IP", value, sizeof(value))) strcpy_s(out, size, "auto");
        else if (std::strchr(value, ':')) strcpy_s(out, size, value);
        else sprintf_s(out, size, "%s:%d", value, kDefaultPort);
    }
    return true;
}

int kh2coop::EnvInt(const char* name, int fallback) {
    char buf[64];
    if (EnvStr(name, buf, sizeof(buf))) return std::atoi(buf);
    const char* key = std::strncmp(name, "KH2COOP_", 8) == 0 ? name + 8 : name;
    for (const char* k : kDevLogKeys) {
        if (std::strcmp(k, key) != 0) continue;
        static const bool dev = [] {
            bool on = kh2coop::EnvInt("KH2COOP_DEV_LOGS", 1) == 1;
            Log("settings: the test logs left unset are %s (DEV_LOGS in kh2coop_player.ini)", on ? "ON" : "off");
            return on;
        }();
        return dev ? 1 : fallback;
    }
    return fallback;
}

namespace {

// Co-op on/off (common.hpp). g_coopHooks = the co-op hooks' targets, enabled only while on.
// 64 ran out in session 39 (the menu fix and companion sync dropped cutscene hooks); the friend's game reached 128 on
// 2026-11-12 (kh2coop_26812), one short of TODO 3.17's confirm hook.
constexpr int kMaxCoopHooks = 256;
void* g_coopHooks[kMaxCoopHooks];
int g_coopHookCount = 0;
bool g_coopActive = false;
bool g_coopWanted = false;
const char* g_coopWhy = "";

bool CreateHook(std::uintptr_t rva, const std::uint8_t* expected, std::size_t size, void* detour, void** original,
                const char* name, bool coop) {
    auto target = reinterpret_cast<void*>(g_exeBase + rva);
    // KH2COOP_TEST_FAIL_HOOK=<a hook's name> (benches): that one fails, as on a game version whose code moved.
    static char failing[64] = {};
    static const bool failOne = EnvStr("KH2COOP_TEST_FAIL_HOOK", failing, sizeof(failing));
    if ((failOne && std::strcmp(failing, name) == 0) || std::memcmp(target, expected, size) != 0) {
        Log("hook %s: bytes at exe+0x%llX differ (different game build?); NOT hooking", name,
            static_cast<unsigned long long>(rva));
        return false;
    }
    static bool initialized = [] {
        MH_STATUS status = MH_Initialize();  // the save guard may have initialized it first
        return status == MH_OK || status == MH_ERROR_ALREADY_INITIALIZED;
    }();
    if (coop && g_coopHookCount == kMaxCoopHooks) {
        Log("hook %s: too many co-op hooks (raise kMaxCoopHooks); NOT hooking", name);
        return false;
    }
    bool ok = initialized && MH_CreateHook(target, detour, original) == MH_OK &&
              (coop && !g_coopActive ? true : MH_EnableHook(target) == MH_OK);
    if (ok && coop) g_coopHooks[g_coopHookCount++] = target;
    Log("hook %s at exe+0x%llX: %s", name, static_cast<unsigned long long>(rva),
        !ok ? "FAILED" : !coop ? "ok (always on)" : g_coopActive ? "ok" : "ok (runs once co-op is on)");
    return ok;
}

// From OnFrame: switches co-op on or off as RequestCoop asked.
void ApplyCoopSwitch() {
    if (g_coopWanted == g_coopActive) return;
    static bool started = false;
    if (g_coopWanted && !started) {  // before the hooks go in: these add theirs
        started = true;
        AvatarLinkLockRole();
        WorldCensusInit();  // after it: scene sync checks the script table's own commands before the script log wraps them
    }
    for (int i = 0; i < g_coopHookCount; ++i)
        g_coopWanted ? MH_QueueEnableHook(g_coopHooks[i]) : MH_QueueDisableHook(g_coopHooks[i]);
    MH_STATUS status = g_coopHookCount ? MH_ApplyQueued() : MH_OK;
    if (status != MH_OK) {
        Log("co-op: switching %s FAILED (MinHook %d); staying %s", g_coopWanted ? "on" : "off", status,
            g_coopActive ? "on" : "off");
        g_coopWanted = g_coopActive;
        return;
    }
    g_coopActive = g_coopWanted;
    if (!g_coopActive) {
        kh2coop::InputBlock(0);  // a co-op wait may have been holding the controls
        kh2coop::InputBlockMenu(0);
        kh2coop::InputInject(0, 0);
    }
    Log("co-op: %s (%s): %d co-op hooks %s", g_coopActive ? "ON" : "OFF, the game plays as normal KH2", g_coopWhy,
        g_coopHookCount, g_coopActive ? "enabled" : "disabled");
}

}  // namespace

bool kh2coop::HookFunction(std::uintptr_t rva, const std::uint8_t* expected, std::size_t size, void* detour,
                           void** original, const char* name) {
    return CreateHook(rva, expected, size, detour, original, name, true);
}

bool kh2coop::HookFunctionAlways(std::uintptr_t rva, const std::uint8_t* expected, std::size_t size, void* detour,
                                 void** original, const char* name) {
    return CreateHook(rva, expected, size, detour, original, name, false);
}

bool kh2coop::CoopActive() { return g_coopActive; }

void* kh2coop::RealForegroundWindow() {
    return g_realGetForegroundWindow ? g_realGetForegroundWindow() : GetForegroundWindow();
}

void kh2coop::RequestCoop(bool on, const char* why) {
    if (on != g_coopWanted) Log("co-op: switching %s at the next frame (%s)", on ? "on" : "off", why);
    g_coopWanted = on;
    g_coopWhy = why;
}

namespace {

void OpenLogNextToDll() {
    wchar_t path[MAX_PATH];
    DWORD len = GetModuleFileNameW(g_self, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return;
    // One log per game process, so several game copies don't overwrite each other.
    swprintf_s(slash + 1, MAX_PATH - (slash + 1 - path), L"kh2coop_%lu.log", GetCurrentProcessId());
    // Share mode lets tools read the log while the game runs.
    g_log = _wfsopen(path, L"w", _SH_DENYNO);
}

DWORD WINAPI HookXInputGetState(DWORD index, XINPUT_STATE* state);
bool InstallInputOverride();
bool OpenVirtualPad(int port);
void ToKh2Stick(SHORT vx, SHORT vy, std::uint8_t* out);

// Finds `dll`'s import in the exe (by name, or by ordinal when name is null)
// and points it at `hook`. Returns the previous pointer, or null if absent.
void* PatchImport(const char* dll, const char* name, WORD ordinal, void* hook) {
    auto base = reinterpret_cast<std::uint8_t*>(g_exeBase);
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (auto desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); desc->Name; ++desc) {
        if (_stricmp(reinterpret_cast<const char*>(base + desc->Name), dll) != 0) continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + desc->OriginalFirstThunk);
        auto iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + desc->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++iat) {
            bool match = IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)
                ? (!name && IMAGE_ORDINAL64(names->u1.Ordinal) == ordinal)
                : (name && std::strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name, name) == 0);
            if (!match) continue;
            DWORD old;
            VirtualProtect(&iat->u1.Function, sizeof(void*), PAGE_READWRITE, &old);
            void* previous = reinterpret_cast<void*>(iat->u1.Function);
            iat->u1.Function = reinterpret_cast<ULONGLONG>(hook);
            if (hook == reinterpret_cast<void*>(HookXInputGetState)) g_xinputIatSlot = reinterpret_cast<void**>(&iat->u1.Function);
            VirtualProtect(&iat->u1.Function, sizeof(void*), old, &old);
            return previous;
        }
    }
    return nullptr;
}

// The game sees only the assigned physical pad, as slot 0.
DWORD WINAPI HookXInputGetState(DWORD index, XINPUT_STATE* state) {
    InterlockedIncrement(&g_hookCalls);
    if (index != 0) return ERROR_DEVICE_NOT_CONNECTED;
    return g_realXInputGetState(static_cast<DWORD>(g_assignedPad), state);
}

BOOL CALLBACK FindGameWindow(HWND hwnd, LPARAM) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER)) return TRUE;
    g_gameWindow = hwnd;
    return FALSE;
}

// The game believes its window is in front, so it keeps reading pad input.
HWND WINAPI HookGetForegroundWindow() {
    if (!g_gameWindow || !IsWindow(g_gameWindow)) {
        g_gameWindow = nullptr;
        EnumWindows(FindGameWindow, 0);
    }
    return g_gameWindow ? g_gameWindow : g_realGetForegroundWindow();
}

// ISteamInput006 vtable slots, read from the game's own steam_api64.dll flat
// wrappers (SteamAPI_ISteamInput_* = mov rax,[rcx]; jmp [rax+off]).
constexpr int kSteamInputGetConnectedControllers = 0x30 / 8;
constexpr int kSteamInputGetControllerForGamepadIndex = 0x130 / 8;
constexpr int kSteamInputVtableCopy = 64;  // > highest slot used by the 48 methods
void* g_steamInputVtable[kSteamInputVtableCopy];

int __fastcall NoConnectedControllers(void*, std::uint64_t*) { return 0; }
std::uint64_t __fastcall NoControllerForGamepadIndex(void*, int) { return 0; }

// Steam achievements (ACHIEVEMENTS, a personal setting; user decision 2026-10-08): blocked by
// default while co-op is set up in this game, ACHIEVEMENTS=1 allows them. The game asks for
// ISteamUserStats by this version string (the only one in the exe). Its vtable slots come from the
// game's own steam_api64.dll flat wrappers, like the Steam Input ones (MSVC puts each overload's
// float version first). Unlocks, progress pop-ups and stat changes are answered "done" without
// reaching Steam, so achievements tied to a stat can't unlock either; reads and StoreStats pass.
constexpr char kUserStatsVersion[] = "STEAMUSERSTATS_INTERFACE_VERSION012";
constexpr int kStatsSetStatFloat = 0x18 / 8;
constexpr int kStatsSetStatInt32 = 0x20 / 8;
constexpr int kStatsUpdateAvgRateStat = 0x28 / 8;
constexpr int kStatsSetAchievement = 0x38 / 8;
constexpr int kStatsIndicateAchievementProgress = 0x68 / 8;
constexpr int kStatsVtableCopy = 64;  // > highest slot of the 45 methods (0x160 / 8)
void* g_statsVtable[kStatsVtableCopy];
bool g_hideSteamInput = false;      // KH2COOP_XINPUT_ONLY=1
bool g_blockAchievements = false;   // see InstallAchievementBlock
bool g_statsSeen = false;           // the game asked for ISteamUserStats through our hook
volatile LONG g_blockedUnlocks = 0, g_blockedStats = 0;

void* g_realStats[kStatsVtableCopy];  // the real methods (achievements count as normal while co-op is off)

template <typename F>
F RealStat(int slot) { return reinterpret_cast<F>(g_realStats[slot]); }

bool __fastcall NoSetAchievement(void* self, const char* name) {
    if (!CoopActive()) return RealStat<bool(__fastcall*)(void*, const char*)>(kStatsSetAchievement)(self, name);
    InterlockedIncrement(&g_blockedUnlocks);
    Log("achievements: blocked the unlock of \"%s\"", name ? name : "(null)");
    return true;
}
bool __fastcall NoIndicateAchievementProgress(void* self, const char* name, std::uint32_t now, std::uint32_t max) {
    if (!CoopActive())
        return RealStat<bool(__fastcall*)(void*, const char*, std::uint32_t, std::uint32_t)>(
            kStatsIndicateAchievementProgress)(self, name, now, max);
    InterlockedIncrement(&g_blockedUnlocks);
    Log("achievements: blocked the progress pop-up of \"%s\" (%u/%u)", name ? name : "(null)", now, max);
    return true;
}
bool BlockedStat(const char* name) {
    if (InterlockedIncrement(&g_blockedStats) <= 20) Log("achievements: blocked a change of stat \"%s\"", name ? name : "(null)");
    return true;
}
bool __fastcall NoSetStatFloat(void* self, const char* name, float v) {
    if (!CoopActive()) return RealStat<bool(__fastcall*)(void*, const char*, float)>(kStatsSetStatFloat)(self, name, v);
    return BlockedStat(name);
}
bool __fastcall NoSetStatInt32(void* self, const char* name, std::int32_t v) {
    if (!CoopActive())
        return RealStat<bool(__fastcall*)(void*, const char*, std::int32_t)>(kStatsSetStatInt32)(self, name, v);
    return BlockedStat(name);
}
bool __fastcall NoUpdateAvgRateStat(void* self, const char* name, float count, double length) {
    if (!CoopActive())
        return RealStat<bool(__fastcall*)(void*, const char*, float, double)>(kStatsUpdateAvgRateStat)(self, name,
                                                                                                       count, length);
    return BlockedStat(name);
}

void BlockUserStats(void* iface, const char* version) {
    g_statsSeen = true;
    if (std::strcmp(version, kUserStatsVersion) != 0) {
        Log("%s: unknown version, achievements NOT blocked", version);
        return;
    }
    void** vtable = *static_cast<void***>(iface);
    if (vtable == g_statsVtable) return;
    std::memcpy(g_statsVtable, vtable, sizeof(g_statsVtable));
    std::memcpy(g_realStats, vtable, sizeof(g_realStats));
    g_statsVtable[kStatsSetStatFloat] = reinterpret_cast<void*>(NoSetStatFloat);
    g_statsVtable[kStatsSetStatInt32] = reinterpret_cast<void*>(NoSetStatInt32);
    g_statsVtable[kStatsUpdateAvgRateStat] = reinterpret_cast<void*>(NoUpdateAvgRateStat);
    g_statsVtable[kStatsSetAchievement] = reinterpret_cast<void*>(NoSetAchievement);
    g_statsVtable[kStatsIndicateAchievementProgress] = reinterpret_cast<void*>(NoIndicateAchievementProgress);
    *static_cast<void***>(iface) = g_statsVtable;
    Log("%s: achievements blocked while co-op is on (ACHIEVEMENTS=1 in kh2coop_player.ini allows them)", version);
}

// steam_api hands out interfaces by version string. For Steam Input, keep the
// real object but give it a copied vtable whose controller queries say "none";
// for the user stats, one whose unlocks do nothing (BlockUserStats).
void* __cdecl HookFindOrCreateUserInterface(std::int32_t user, const char* version) {
    void* iface = g_realFindOrCreateUserInterface(user, version);
    if (iface && version && g_blockAchievements && std::strncmp(version, "STEAMUSERSTATS_INTERFACE_VERSION", 32) == 0)
        BlockUserStats(iface, version);
    if (iface && version && g_hideSteamInput && std::strncmp(version, "SteamInput", 10) == 0) {
        void** vtable = *static_cast<void***>(iface);
        if (vtable != g_steamInputVtable) {
            std::memcpy(g_steamInputVtable, vtable, sizeof(g_steamInputVtable));
            g_steamInputVtable[kSteamInputGetConnectedControllers] = reinterpret_cast<void*>(NoConnectedControllers);
            g_steamInputVtable[kSteamInputGetControllerForGamepadIndex] = reinterpret_cast<void*>(NoControllerForGamepadIndex);
            *static_cast<void***>(iface) = g_steamInputVtable;
            Log("%s: controller queries now report none", version);
        }
    }
    return iface;
}

// DirectInput: IDirectInput8 vtable (dinput.h): 3 IUnknown, CreateDevice 3,
// EnumDevices 4, ... ConfigureDevices 10.
using PFN_DirectInput8Create = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
using PFN_EnumDevices = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, LPDIENUMDEVICESCALLBACKW, LPVOID, DWORD);
constexpr int kDiEnumDevices = 4;
constexpr int kDiVtableSize = 11;
PFN_DirectInput8Create g_realDirectInput8Create = nullptr;
PFN_EnumDevices g_realEnumDevices = nullptr;
void* g_diVtable[kDiVtableSize];

struct EnumFilter {
    LPDIENUMDEVICESCALLBACKW callback;
    LPVOID context;
};

// Same callback shape for the A and W interfaces; tell them apart by dwSize.
BOOL CALLBACK FilterDevice(LPCDIDEVICEINSTANCEW device, LPVOID ref) {
    auto filter = static_cast<EnumFilter*>(ref);
    bool wide = device->dwSize == sizeof(DIDEVICEINSTANCEW);
    char name[MAX_PATH];
    if (wide) {
        WideCharToMultiByte(CP_UTF8, 0, device->tszProductName, -1, name, sizeof(name), nullptr, nullptr);
    } else {
        strcpy_s(name, reinterpret_cast<LPCDIDEVICEINSTANCEA>(device)->tszProductName);
    }
    BYTE type = GET_DIDEVICE_TYPE(device->dwDevType);
    bool pad = type != DI8DEVTYPE_KEYBOARD && type != DI8DEVTYPE_MOUSE;
    Log("DirectInput device \"%s\" type 0x%02X: %s", name, type, pad ? "hidden" : "kept");
    return pad ? DIENUM_CONTINUE : filter->callback(device, filter->context);
}

HRESULT STDMETHODCALLTYPE HookEnumDevices(void* self, DWORD devType, LPDIENUMDEVICESCALLBACKW callback,
                                          LPVOID context, DWORD flags) {
    EnumFilter filter {callback, context};
    return g_realEnumDevices(self, devType, FilterDevice, &filter, flags);
}

HRESULT WINAPI HookDirectInput8Create(HINSTANCE inst, DWORD version, REFIID iid, LPVOID* out, LPUNKNOWN outer) {
    HRESULT hr = g_realDirectInput8Create(inst, version, iid, out, outer);
    if (SUCCEEDED(hr) && out && *out) {
        void** vtable = *static_cast<void***>(*out);
        if (vtable != g_diVtable) {
            std::memcpy(g_diVtable, vtable, sizeof(g_diVtable));
            g_realEnumDevices = reinterpret_cast<PFN_EnumDevices>(vtable[kDiEnumDevices]);
            g_diVtable[kDiEnumDevices] = reinterpret_cast<void*>(HookEnumDevices);
        }
        *static_cast<void***>(*out) = g_diVtable;
        Log("DirectInput8Create: game controllers will be hidden");
    }
    return hr;
}

// One import patch serves Steam Input hiding and the achievement block (patching it twice would
// hand back our own hook as the "real" function).
bool HookSteamInterfaces() {
    if (!g_realFindOrCreateUserInterface)
        g_realFindOrCreateUserInterface = reinterpret_cast<PFN_FindOrCreateUserInterface>(
            PatchImport("steam_api64.dll", "SteamInternal_FindOrCreateUserInterface", 0,
                        reinterpret_cast<void*>(HookFindOrCreateUserInterface)));
    return g_realFindOrCreateUserInterface != nullptr;
}

// Without co-op set up achievements stay as normal.
void InstallAchievementBlock() {
    if (!CoopSetUp()) {
        Log("achievements: as normal (co-op isn't set up in this game)");
        return;
    }
    if (EnvInt("KH2COOP_ACHIEVEMENTS", 0) == 1) {
        Log("achievements: allowed (ACHIEVEMENTS=1)");
        return;
    }
    g_blockAchievements = HookSteamInterfaces();
    Log("achievements: %s", g_blockAchievements ? "will be blocked while co-op is on (ACHIEVEMENTS=0)"
                                                : "NOT blocked: Steam import not found");
}

void AchievementsFrame() {
    if (!g_blockAchievements || g_frame != 3600) return;  // ~1 min in
    if (!g_statsSeen) Log("achievements: WARNING the game hasn't asked Steam for its achievements through our hook yet");
}

void InstallInputHooks() {
    int vpadPort = EnvInt("KH2COOP_VPAD", 0);
    if (vpadPort > 0) {
        bool ok = OpenVirtualPad(vpadPort);
        Log("virtual pad on 127.0.0.1:%d: %s", vpadPort, ok ? "listening" : "FAILED");
        if (ok) InstallInputOverride();
        if (int pad = EnvInt("KH2COOP_PAD", -1);
            ok && EnvInt("KH2COOP_VPAD_HUMAN", 0) == 1 && pad >= 0 && pad < static_cast<int>(XUSER_MAX_COUNT)) {
            g_humanPad = pad;
            Log("virtual pad: XInput slot %d drives this copy while the script is silent (VPAD_HUMAN=1)", pad);
        }
        return;  // real pads ignored in this copy, but for that one
    }
    int pad = EnvInt("KH2COOP_PAD", -1);
    if (pad >= 0 && pad < static_cast<int>(XUSER_MAX_COUNT)) {
        g_realXInputGetState = reinterpret_cast<PFN_XInputGetState>(
            PatchImport("XINPUT1_4.dll", nullptr, 2, reinterpret_cast<void*>(HookXInputGetState)));
        if (g_realXInputGetState) g_assignedPad = pad;
        Log("pad filter: XInput slot %d -> game slot 0 (%s)", pad, g_realXInputGetState ? "hooked" : "import NOT FOUND");
        std::uint8_t c[2], l[2], ul[2];  // self-check: centre, full left, full up-left = the corner
        ToKh2Stick(0, 0, c);
        ToKh2Stick(-32768, 0, l);
        ToKh2Stick(-23170, 23170, ul);
        bool ok = c[0] == 0x80 && c[1] == 0x80 && l[0] == 0 && l[1] == 0x80 && ul[0] == 0 && ul[1] == 0;
        Log("stick conversion check: %s", ok ? "ok" : "FAILED (centre, left or up-left wrong)");
        if (g_assignedPad >= 0) InstallInputOverride();
    }
    if (EnvInt("KH2COOP_XINPUT_ONLY", 0) == 1) {
        g_hideSteamInput = HookSteamInterfaces();
        Log("hide Steam Input: %s", g_hideSteamInput ? "hooked" : "import NOT FOUND");
        g_realDirectInput8Create = reinterpret_cast<PFN_DirectInput8Create>(
            PatchImport("DINPUT8.dll", "DirectInput8Create", 0, reinterpret_cast<void*>(HookDirectInput8Create)));
        Log("hide DirectInput pads: %s", g_realDirectInput8Create ? "hooked" : "import NOT FOUND");
    }
    if (EnvInt("KH2COOP_BACKGROUND", 0) == 1) {
        g_realGetForegroundWindow = reinterpret_cast<PFN_GetForegroundWindow>(
            PatchImport("USER32.dll", "GetForegroundWindow", 0, reinterpret_cast<void*>(HookGetForegroundWindow)));
        Log("background input: %s", g_realGetForegroundWindow ? "hooked" : "import NOT FOUND");
    }
}

// XInput -> KH2 raw buttons (PS2 DualShock bit order). Verified from paired logs
// 2026-10-04: A, B, X, D-pad down, Start, Back, LB, R3. The rest follow the same
// PS2 order and are pending a live check.
std::uint16_t ToKh2Buttons(const XINPUT_GAMEPAD& g) {
    struct { WORD xinput; std::uint16_t kh2; } map[] = {
        {XINPUT_GAMEPAD_BACK, 0x0001},           {XINPUT_GAMEPAD_LEFT_THUMB, 0x0002},
        {XINPUT_GAMEPAD_RIGHT_THUMB, 0x0004},    {XINPUT_GAMEPAD_START, 0x0008},
        {XINPUT_GAMEPAD_DPAD_UP, 0x0010},        {XINPUT_GAMEPAD_DPAD_RIGHT, 0x0020},
        {XINPUT_GAMEPAD_DPAD_DOWN, 0x0040},      {XINPUT_GAMEPAD_DPAD_LEFT, 0x0080},
        {XINPUT_GAMEPAD_LEFT_SHOULDER, 0x0400},  {XINPUT_GAMEPAD_RIGHT_SHOULDER, 0x0800},
        {XINPUT_GAMEPAD_Y, 0x1000},              {XINPUT_GAMEPAD_B, 0x2000},
        {XINPUT_GAMEPAD_A, 0x4000},              {XINPUT_GAMEPAD_X, 0x8000},
    };
    std::uint16_t out = 0;
    for (const auto& m : map)
        if (g.wButtons & m.xinput) out |= m.kh2;
    if (g.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) out |= 0x0100;   // L2
    if (g.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) out |= 0x0200;  // R2
    return out;
}

// XInput stick (-32768..32767, +Y up) -> PS2 bytes (0..255, 0x80 centre, 0 = up/left), as the game's own pad read does
// (exe+0x134D10, VERIFIED_OFFSETS L213): scale to -1..1, stretch the circle to a square (exe+0x133480), centre below 0.2.
// The game's dead zone (60 of 127.5 per axis, L214) expects the square: a plain linear map made full diagonals walk
// (PS4 report 2026-11-07).
void ToKh2Stick(SHORT vx, SHORT vy, std::uint8_t* out) {
    float s[2] = {(vx + 0.5f) / 32767.5f, -(vy + 0.5f) / 32767.5f};
    float len = std::sqrt(s[0] * s[0] + s[1] * s[1]);
    float k = len > 0.01575f ? len / std::fmax(std::fabs(s[0]), std::fabs(s[1])) : 1.0f;
    for (int i = 0; i < 2; ++i) {
        float v = std::fmax(-1.0f, std::fmin(1.0f, s[i] * k));
        out[i] = std::fabs(v) < 0.2f ? 0x80 : static_cast<std::uint8_t>(static_cast<int>(v * 127.5f + 127.5f));
    }
}

// Virtual pad (KH2COOP_VPAD=<udp port>): a test script on this PC sends
// "KH2V" + u16 KH2 buttons + u8 right X/Y, left X/Y (PS2 layout, 0x80 centre)
// to 127.0.0.1:<port>; raw slot 0 then holds that state instead of a real pad.
// Neutral if nothing arrived for 30 frames, so a dead script can't hold a button.
// KH2COOP_VPAD_HUMAN=1 with it (an interactive bench, the user's idea 2026-11-23): while the script is silent
// (30 frames), the real pad of KH2COOP_PAD drives this copy (g_humanPad): the script sets the fight up, a person
// plays it.
SOCKET g_vpadSocket = INVALID_SOCKET;
std::uint8_t g_vpadState[6] = {0, 0, 0x80, 0x80, 0x80, 0x80};
std::uint32_t g_vpadAge = 1000;  // collector calls since the last packet

void PollVirtualPad() {
    char buf[64];
    int n;
    ++g_vpadAge;
    while ((n = recv(g_vpadSocket, buf, sizeof(buf), 0)) > 0) {
        if (n < 10 || std::memcmp(buf, "KH2V", 4) != 0) continue;
        std::memcpy(g_vpadState, buf + 4, 6);
        g_vpadAge = 0;
    }
}

bool OpenVirtualPad(int port) {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    g_vpadSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_vpadSocket == INVALID_SOCKET) return false;
    u_long nonBlocking = 1;
    ioctlsocket(g_vpadSocket, FIONBIO, &nonBlocking);
    sockaddr_in local {};
    local.sin_family = AF_INET;
    local.sin_port = htons(static_cast<u_short>(port));
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(g_vpadSocket, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) == SOCKET_ERROR) {
        closesocket(g_vpadSocket);
        g_vpadSocket = INVALID_SOCKET;
        return false;
    }
    return true;
}

// Button injection (pause sync): bits OR-ed into raw slot 0 for a few frames.
// With no controller filter or virtual pad the hook is "pass-through": the
// game's own input is left alone and only injected bits are added.
bool g_passThrough = false;
std::uint16_t g_injectBits = 0;
int g_injectFrames = 0;

std::uint16_t g_blockBits = 0;  // downed: buttons cleared (left stick centred) in raw slot 0
std::uint16_t g_waitBits = 0;   // the same, scene sync's wait at a walk-in area
std::uint16_t g_menuBits = 0;   // the same, our pause screens' first moments (TODO 6.15)
std::uint16_t g_rawButtons = 0;

void ApplyInjection(void* input) {
    std::memcpy(&g_rawButtons, static_cast<std::uint8_t*>(input) + 0x18, 2);
    // Not a down's block under our own screens: 'Connection lost' couldn't be answered by a downed player, for good (the
    // down waits while a menu is open).
    const std::uint16_t block = (kh2coop::LinkMenuUp() ? 0 : g_blockBits) | g_waitBits | g_menuBits;
    if (block) {
        // Raw slot: u16 buttons, u8 right X/Y (camera), u8 left X/Y (movement). The camera stays
        // free so a downed player can look around (user request 2026-10-06).
        auto* slot = static_cast<std::uint8_t*>(input) + 0x18;
        *reinterpret_cast<std::uint16_t*>(slot) &= static_cast<std::uint16_t>(~block);
        std::memset(slot + 4, 0x80, 2);
    }
    if (g_injectFrames <= 0) return;
    --g_injectFrames;
    auto* buttons = reinterpret_cast<std::uint16_t*>(static_cast<std::uint8_t*>(input) + 0x18);
    *buttons |= g_injectBits;
}

void __fastcall HookInputCollector(void* input) {
    g_realInputCollector(input);
    if (g_passThrough) {
        ApplyInjection(input);
        return;
    }
    XINPUT_STATE state {};
    bool vpad = g_vpadSocket != INVALID_SOCKET;
    if (vpad) PollVirtualPad();
    int realPad = !vpad ? g_assignedPad : g_vpadAge < 30 ? -1 : g_humanPad;
    bool connected = realPad >= 0 && XInputGetState(static_cast<DWORD>(realPad), &state) == ERROR_SUCCESS;
    auto base = static_cast<std::uint8_t*>(input) + 0x18;
    for (int i = 0; i < kRawSlots; ++i) {
        std::uint8_t* slot = base + i * 0x44;
        std::uint16_t buttons = 0;
        std::uint8_t sticks[4] = {0x80, 0x80, 0x80, 0x80};
        if (i == 0 && vpad && g_vpadAge < 30) {
            std::memcpy(&buttons, g_vpadState, 2);
            std::memcpy(sticks, g_vpadState + 2, 4);
        } else if (i == 0 && connected) {
            const auto& g = state.Gamepad;
            buttons = ToKh2Buttons(g);
            ToKh2Stick(g.sThumbRX, g.sThumbRY, sticks);
            ToKh2Stick(g.sThumbLX, g.sThumbLY, sticks + 2);
        }
        std::memcpy(slot, &buttons, 2);
        std::memcpy(slot + 2, sticks, 4);
    }
    ApplyInjection(input);
}

bool g_collectorHooked = false;

bool InstallInputOverride() {
    if (g_collectorHooked) return true;
    g_collectorHooked = HookFunctionAlways(kInputCollector, kInputCollectorBytes, sizeof(kInputCollectorBytes),
                                     reinterpret_cast<void*>(HookInputCollector),
                                     reinterpret_cast<void**>(&g_realInputCollector), "InputCollector");
    return g_collectorHooked;
}

void LogGameInputSlots() {
    auto input = ReadExe<std::uintptr_t>(kInputStructPtr);
    if (!input) return;
    auto count = *reinterpret_cast<const volatile std::int32_t*>(input + 0x14);
    auto active = *reinterpret_cast<const volatile std::int32_t*>(input + 0x129C);
    if (count != g_lastCount || active != g_lastActive) {
        Log("game input: controller count %d, active raw index %d", count, active);
        g_lastCount = count;
        g_lastActive = active;
    }
    for (int i = 0; i < kRawSlots; ++i) {
        std::uint8_t raw[6];
        std::memcpy(raw, reinterpret_cast<const void*>(input + 0x18 + i * 0x44), sizeof(raw));
        if (std::memcmp(raw, g_lastRaw[i], sizeof(raw)) == 0) continue;
        std::memcpy(g_lastRaw[i], raw, sizeof(raw));
        Log("game raw slot %d: buttons 0x%04X right %02X,%02X left %02X,%02X", i,
            raw[0] | (raw[1] << 8), raw[2], raw[3], raw[4], raw[5]);
    }
}

void LogPads() {
    DWORD connected = 0;
    for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
        XINPUT_STATE state {};
        if (XInputGetState(i, &state) != ERROR_SUCCESS) {
            g_padButtons[i] = 0;
            continue;
        }
        connected |= 1u << i;
        if (state.Gamepad.wButtons != g_padButtons[i]) {
            Log("pad %lu buttons 0x%04X", i, state.Gamepad.wButtons);
            g_padButtons[i] = state.Gamepad.wButtons;
        }
    }
    if (connected != g_padConnected) {
        Log("pads connected: %s%s%s%s(mask 0x%lX)", connected & 1 ? "0 " : "", connected & 2 ? "1 " : "",
            connected & 4 ? "2 " : "", connected & 8 ? "3 " : "", connected);
        g_padConnected = connected;
    }
}

}  // namespace

bool kh2coop::InputInjectEnable() {
    if (!g_collectorHooked) {
        g_passThrough = true;  // no filter or virtual pad here: leave the game's own input alone
        InstallInputOverride();
    }
    return g_collectorHooked;
}

void kh2coop::InputBlock(std::uint16_t bits) { g_blockBits = bits; }
void kh2coop::InputBlockWait(std::uint16_t bits) { g_waitBits = bits; }
void kh2coop::InputBlockMenu(std::uint16_t bits) { g_menuBits = bits; }
std::uint16_t kh2coop::InputRawButtons() { return g_rawButtons; }

void kh2coop::InputInject(std::uint16_t bits, int frames) {
    g_injectBits = bits;
    g_injectFrames = frames;
}

extern "C" __declspec(dllexport) void OnInit(const wchar_t* modFolder) {
    OpenLogNextToDll();
    HMODULE exe = GetModuleHandleA(kExeName);
    g_exeBase = reinterpret_cast<std::uintptr_t>(exe);
    Log("kh2coop %s loaded (pid %lu). mod folder: %ls", kModVersion, GetCurrentProcessId(), modFolder ? modFolder : L"(null)");
    // How the game was started (Steam's Join Game on a closed game starts it with the host's connect text).
    const wchar_t* commandLine = GetCommandLineW();
    const wchar_t* args = std::wcsstr(commandLine, L".exe\"");
    args = args ? args + 5 : std::wcsstr(commandLine, L".exe") ? std::wcsstr(commandLine, L".exe") + 4 : commandLine;
    Log("started with: %ls", *args ? args : L"(no arguments)");
    if (!exe) {
        // Panacea also serves KH1/BBS/ReCoM; stay inert anywhere but KH2.
        Log("not running inside %s; staying inactive", kExeName);
        return;
    }
    Log("exe base 0x%llX", static_cast<unsigned long long>(g_exeBase));
    LoadSettingsFile();
    InstallCrashLogger();
    SafeReadInit();  // after the logger: its handler goes in front of the logger's
    PrepareGameFiles(modFolder);
    g_inputDebug = EnvInt("KH2COOP_INPUT_DEBUG", 0) == 1;
    InstallInputHooks();
    InstallAchievementBlock();
    // SAVE_GUARD=1 (all saves to the sandbox) only from the environment (our test launchers): older
    // friend packages put it in kh2coop.ini, which would keep normal saves out of the real save.
    char guard[8];
    bool forcedGuard = GetEnvironmentVariableA("KH2COOP_SAVE_GUARD", guard, sizeof(guard)) > 0 && std::atoi(guard) == 1;
    if (!forcedGuard && EnvInt("KH2COOP_SAVE_GUARD", 0) == 1)
        Log("settings: SAVE_GUARD=1 in kh2coop.ini is ignored: normal saves go to your Steam save, co-op saves to the "
            "co-op save file (you can delete that line)");
    InstallSaveGuard(forcedGuard);
    WatchInit();
    AggroInit();
    PuppetInit();
    PartyHudInit();
    AvatarLinkInit();
    CutsceneTwinInit();
    RoxasVoiceInit();  // Roxas branch: Roxas's battle voice for his body (KH2COOP_ROXAS_VOICE=0 turns it off)
    CoopSaveInit();
    TitleMenuInit();  // after CoopSaveInit: LOAD (CO-OP) opens the co-op save file
    DiagHudInit();
    AutoLimitInit();
    CrowdSyncInit();
}

extern "C" __declspec(dllexport) void OnFrame() {
    if (!g_exeBase) return;
    CrashLoggerFrame();
    ApplyCoopSwitch();
    live::Frame();     // the room epoch, before any frame code checks a held object; also sees co-op go off
    AutoLimitFrame();  // also while co-op is off: it sees the save pick, then checks co-op itself
    SoloCopyClientLookFrame();  // also while co-op is off: the client's Roxas names go back to Sora's
    if (CoopActive()) {
        AvatarLinkFrame();
        LinkWatchFrame();
        PuppetFrame();
        PartyHudFrame();
        CutsceneTwinFrame();
        RoxasVoiceFrame();
        WatchFrame();
        AggroFrame();
        CrowdSyncFrame();
        FollowFrame();
        GummiMenuFrame();
        GummiFlightFrame();
        SpawnStepFrame();
        CrownFrame();
        LoadBarrierFrame();
        SceneSyncFrame();
        SkipSyncFrame();
        MotionMirrorFrame();
        WorldSyncFrame();
        SpawnSyncFrame();
        DownedFrame();
        FxPoolFrame();
        PauseSyncFrame();
        GameOverSyncFrame();
        MickeySyncFrame();
        StorySyncFrame();
        WorldCensusFrame();
        FormLookFileCensus();
    } else {
        AvatarLinkIgnore();
    }
    AchievementsFrame();
    DiagHudFrame();
    SafeReadFrame();  // after PuppetFrame's KeepCrashLoggerFirst: the rescue stays in front of the logger
    if (g_inputDebug) {
        LogPads();
        LogGameInputSlots();
    }
    if (g_inputDebug && g_assignedPad >= 0) {
        XINPUT_STATE filtered {};
        WORD buttons = g_realXInputGetState(static_cast<DWORD>(g_assignedPad), &filtered) == ERROR_SUCCESS
            ? filtered.Gamepad.wButtons : 0;
        if (buttons != g_hookButtons) {
            Log("game slot 0 (= XInput slot %d) buttons 0x%04X", g_assignedPad, buttons);
            g_hookButtons = buttons;
        }
        if (g_frame % 300 == 0) {
            bool intact = g_xinputIatSlot && *g_xinputIatSlot == reinterpret_cast<void*>(HookXInputGetState);
            Log("filter check: game called XInputGetState %ld times so far; import swap %s",
                g_hookCalls, intact ? "still ours" : "OVERWRITTEN");
        }
    }
    if (g_frame++ % 30 != 0) return;  // check twice a second at 60 fps

    std::uint8_t world = ReadExe<std::uint8_t>(game::kNow);
    std::uint8_t room = ReadExe<std::uint8_t>(game::kNow + 1);
    std::uint8_t door = ReadExe<std::uint8_t>(game::kNow + 2);
    std::uint32_t hp[3], maxHp[3];
    for (int k = 0; k < 3; ++k) {
        hp[k] = ReadExe<std::uint32_t>(game::kSoraSlot - k * kSlotStride);
        maxHp[k] = ReadExe<std::uint32_t>(game::kSoraSlot - k * kSlotStride + 4);
    }
    std::uint8_t status[sizeof(g_lastStatus)];
    status[0] = world; status[1] = room; status[2] = door;
    std::memcpy(status + 3, hp, sizeof(hp));
    std::memcpy(status + 3 + sizeof(hp), maxHp, sizeof(maxHp));
    if (std::memcmp(status, g_lastStatus, sizeof(status)) == 0) return;
    std::memcpy(g_lastStatus, status, sizeof(status));
    // slot1/slot2: whoever holds the party slot below Sora (a boss in some fights), not always Donald and Goofy
    Log("frame %llu world 0x%02X room 0x%02X door 0x%02X | sora %u/%u slot1 %u/%u slot2 %u/%u",
        static_cast<unsigned long long>(g_frame - 1), world, room, door,
        hp[0], maxHp[0], hp[1], maxHp[1], hp[2], maxHp[2]);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = module;
        DisableThreadLibraryCalls(module);
    } else if (reason == DLL_PROCESS_DETACH && g_log) {
        std::fclose(g_log);
        g_log = nullptr;
    }
    return TRUE;
}
