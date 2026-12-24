// The files that hold something of the game (Roxas, the co-op labels, two motion sets) aren't in the download. A tool in the
// mod's folder (coop_prepare, made from tools/make_roxas; Prepare.cs says how) makes them on this PC from the player's own copy of the
// game, at the first start, and puts them back when a Mods Manager Build has emptied the folder (TODO 7.9).
// Nothing of it shows outside the game (your ask 2026-12-24). Panacea calls OnInit before the game's first line and before its
// own list of the mod's files (F1619): there the game waits, a second or two, for the few things it reads first. The rest is
// made while the game holds its own INFORMATION box open before the opening logos (F1624), with our words in it.
#include <windows.h>

#include <share.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "common.hpp"
#include "game.hpp"
#include "link_menu.hpp"

namespace {
constexpr std::uintptr_t kPadThere = 0x39C490;  // u8(pad): that controller is there; the box waits for pad 0's
constexpr std::uint8_t kPadThereBytes[] = {0x48, 0x63, 0xC1, 0x48, 0x8D, 0x0D, 0x4E, 0x6D, 0x85, 0x00, 0x48, 0x6B, 0xC0, 0x68};
constexpr int kBoxMessage = 0x4D91;             // the box's own text, 'No controller detected.'
constexpr std::uint64_t kConfirm = 0x4;         // of the buttons pressed this frame (game::kPad0 + 8)
constexpr DWORD kNoRuntime = 0x80008096;         // dotnet.exe's own exit code: no .NET of the version the tool needs
constexpr DWORD kHung = 3;                       // our exit code for a tool we ended
constexpr ULONGLONG kLongestWait = 120'000;     // ms in OnInit, for a tool that hangs: the game's window isn't there yet

using PFN_PadThere = std::uint8_t(__fastcall*)(int);
PFN_PadThere g_realPadThere = nullptr;

enum class Tool { kNone, kWorking, kFailed };
Tool g_tool = Tool::kNone;
std::wstring g_mod;
HANDLE g_process = nullptr, g_pipe = nullptr;
ULONGLONG g_started = 0;
std::string g_heard;       // of the line the tool is writing
bool g_spoke = false;      // it has said something: .NET is there
std::string g_why;         // why it can't, in its own words
std::uint8_t g_text[640];  // what the box shows; it reads it again at every frame

// ready.txt: "<size> <name under mod\kh2>" a line, written last. How many of them aren't there with that size; -1 = no list.
int FilesMissing(int& listed) {
    std::FILE* f = _wfsopen((g_mod + L"\\coop_prepare\\ready.txt").c_str(), L"r", _SH_DENYNO);
    if (!f) return -1;
    int missing = 0;
    char line[512];
    listed = 0;
    while (std::fgets(line, sizeof(line), f)) {
        unsigned long long size = 0;
        char name[400];
        if (sscanf_s(line, "%llu %399[^\r\n]", &size, name, static_cast<unsigned>(sizeof(name))) != 2) continue;
        ++listed;
        std::wstring path = g_mod + L"\\";
        for (const char* c = name; *c; ++c) path += static_cast<wchar_t>(static_cast<unsigned char>(*c));  // names are plain ASCII
        WIN32_FILE_ATTRIBUTE_DATA d;
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d) ||
            ((static_cast<unsigned long long>(d.nFileSizeHigh) << 32) | d.nFileSizeLow) != size)
            ++missing;
    }
    std::fclose(f);
    return listed ? missing : -1;
}

// The box's text: the game's own red heading, padded as in its message so the lines below keep their place, then ours.
// percent < 0: no bar.
void SetText(const std::string& what, int percent) {
    constexpr std::uint8_t kIcon[] = {0x09, 0x0A, 0x07, 0xFF, 0x00, 0x00, 0x80};  // the ! sign, then red
    std::uint8_t* p = g_text;
    std::memcpy(p, kIcon, sizeof(kIcon));
    p += sizeof(kIcon);
    auto add = [&p](const char* s) {
        kh2coop::LinkMenuEncode(s, p, g_text + sizeof(g_text) - p);
        p += std::strlen(reinterpret_cast<const char*>(p));
    };
    add("INFORMATION");
    *p++ = 0x03;  // the usual colour again
    add("                                    \n\n");
    add(what.substr(0, 400).c_str());
    if (percent < 0) return;
    add("\n\n");
    for (int i = 0; i < 20; ++i) *p++ = i * 5 < percent ? 0xF1 : 0x66;  // a block, a dash
    char number[16];
    std::snprintf(number, sizeof(number), " %d%%", percent);
    add(number);
}

void Fail(const char* why) {
    kh2coop::Log("game files: %s", why);
    g_tool = Tool::kFailed;
    SetText(std::string(why) + "\n\nPress the confirm button to close the game.", -1);
}

// The tool has ended, or the wait for it.
void End() {
    DWORD code = STILL_ACTIVE;
    WaitForSingleObject(g_process, 5000);  // its pipe closes a moment before it ends
    GetExitCodeProcess(g_process, &code);
    CloseHandle(g_process);
    CloseHandle(g_pipe);
    int listed = 0;
    const bool all = FilesMissing(listed) == 0;
    kh2coop::Log("game files: the tool ended with %ld after %llu ms; %s", static_cast<long>(code), GetTickCount64() - g_started,
                 all ? "all in place" : "still missing");
    g_tool = Tool::kNone;
    if (all) return;
    if (!g_why.empty()) return Fail(g_why.c_str());
    if (code == 0)
        return Fail("Something took KH2 Coop's files away again, maybe an\nantivirus. Allow OpenKH's 'mod' folder there, then\n"
                    "start the game again.");
    if (!g_process || code == kNoRuntime)
        return Fail("KH2 Coop needs the .NET Desktop Runtime 8 (x64), as\nOpenKH's Mods Manager does. Get it from\n"
                    "dotnet.microsoft.com/download/dotnet/8.0");
    if (!g_spoke && code != kHung)  // it couldn't even begin
        return Fail("A file of KH2 Coop seems to be missing. An antivirus\nmay have taken it. Copy the KH2 Coop folder again,\n"
                    "click Build and start the game again.");
    Fail("KH2 Coop couldn't prepare its files.\nDouble-click 'Send logs.bat' in the KH2 Coop folder:\nthe zip it makes on "
         "your Desktop says why.");
}

// What the tool has said since the last call (the lines are listed in Prepare.cs). True at "early": the game may go on.
bool Listen() {
    for (;;) {
        DWORD n = 0;
        char c = 0;
        if (PeekNamedPipe(g_pipe, nullptr, 0, nullptr, &n, nullptr) && n == 0) return false;
        if (!ReadFile(g_pipe, &c, 1, &n, nullptr) || n == 0) {
            End();
            return false;
        }
        if (c != '\n') {
            if (g_heard.size() < 500) g_heard += c;
            continue;
        }
        std::string line;
        line.swap(g_heard);
        g_spoke = true;
        int percent = 0, at = 0;
        if (line == "early") return true;
        if (line.rfind("! ", 0) == 0) {
            g_why = line.substr(2);
            for (char& w : g_why) if (w == '|') w = '\n';
        } else if (sscanf_s(line.c_str(), "%d %n", &percent, &at) == 1 && at > 0) {
            SetText("Preparing KH2 Coop from your own game files.\nOnly now, and after an update.\n\n" + line.substr(at) + "...", percent);
        }
    }
}

// Each frame while the box is open: it closes on a yes, and the logos follow. That yes is ours: the box asked for its text only
// once, so it would keep our last words if the game's own answer were no.
std::uint8_t __fastcall HookPadThere(int pad) {
    if (g_tool == Tool::kNone) return g_realPadThere(pad);
    if (g_tool == Tool::kWorking) {
        Listen();
        return g_tool == Tool::kNone;
    }
    static const std::uint64_t shown = GetTickCount64();  // a press meant to skip the wait mustn't take the text away unread
    if (GetTickCount64() - shown > 1500 && kh2coop::ReadExe<std::uint64_t>(kh2coop::game::kPad0 + 8) & kConfirm) {
        kh2coop::Log("game files: read; the game closes");
        TerminateProcess(GetCurrentProcess(), 1);
    }
    return 0;
}
}  // namespace

const std::uint8_t* kh2coop::GameFilesText(int message) {
    return message == kBoxMessage && g_tool != Tool::kNone ? g_text : nullptr;
}

void kh2coop::PrepareGameFiles(const wchar_t* modFolder) {
    if (EnvInt("KH2COOP_PREPARE", 1) == 0) {  // the benches: some take files out on purpose
        Log("game files: not checked (KH2COOP_PREPARE=0)");
        return;
    }
    g_mod = modFolder;
    int listed = 0;
    const int missing = FilesMissing(listed);
    if (missing == 0) {
        Log("game files: all %d in place", listed);
        return;
    }
    if (missing < 0)
        Log("game files: not made yet, or a Build emptied the mod's folder");
    else
        Log("game files: %d of %d missing or changed", missing, listed);

    HANDLE theirs = nullptr;
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    if (!CreatePipe(&g_pipe, &theirs, &inherit, 0)) {
        Log("game files: no pipe (error %lu)", GetLastError());
        return;
    }
    SetHandleInformation(g_pipe, HANDLE_FLAG_INHERIT, 0);
    wchar_t programs[MAX_PATH] = L"C:\\Program Files";
    GetEnvironmentVariableW(L"ProgramFiles", programs, MAX_PATH);
    std::wstring command = std::wstring(L"\"") + programs + L"\\dotnet\\dotnet.exe\" \"" + g_mod +
                           L"\\coop_prepare\\PrepareFiles.dll\" prepare \"" + g_mod + L"\" " +
                           std::to_wstring(reinterpret_cast<std::uintptr_t>(theirs));
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    g_started = GetTickCount64();
    const bool runs = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (!runs) Log("game files: the tool didn't start (error %lu)", GetLastError());
    CloseHandle(theirs);  // the tool has its own: when that one closes, it has ended
    if (runs) CloseHandle(pi.hThread);
    g_process = pi.hProcess;
    g_tool = Tool::kWorking;
    SetText("Preparing KH2 Coop...", 0);

    const bool box = MessageHook() && HookFunctionAlways(kPadThere, kPadThereBytes, sizeof(kPadThereBytes), reinterpret_cast<void*>(HookPadThere),
                                        reinterpret_cast<void**>(&g_realPadThere), "controller check");
    bool early = false, hung = false;
    while (g_tool == Tool::kWorking && !(early && box)) {
        early |= Listen();
        if (g_tool != Tool::kWorking) break;
        if (!hung && GetTickCount64() - g_started > kLongestWait) {
            Log("game files: the tool hangs");
            hung = true;
            TerminateProcess(g_process, kHung);
        }
        Sleep(5);
    }
    if (g_tool == Tool::kWorking) Log("game files: the first ones in place after %llu ms, the game goes on", GetTickCount64() - g_started);
}
