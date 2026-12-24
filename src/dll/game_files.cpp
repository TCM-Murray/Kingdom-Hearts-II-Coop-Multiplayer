// The files that hold something of the game (Roxas, the co-op labels, two motion sets) aren't in the download. A tool in the
// mod's folder (coop_prepare, made from tools/make_roxas; Prepare.cs says how) makes them on this PC from the player's own copy of the
// game, at the first start, and puts them back when a Mods Manager Build has emptied the folder (TODO 7.9).
// Panacea calls OnInit while Windows still loads the game, before its first line, its window and Panacea's own list of the
// mod's files (F1619): what's made here is used in this same start. But no window, thread or library of ours may start
// here (the loader lock), so the tool shows its own window and the game only waits for it to end.
#include <windows.h>

#include <share.h>
#include <tlhelp32.h>

#include <cstdio>
#include <string>

#include "common.hpp"

namespace {
// ready.txt: "<size> <name under mod\kh2>" a line, written last. How many of them aren't there with that size; -1 = no list.
int FilesMissing(const std::wstring& mod, int& listed) {
    std::FILE* f = _wfsopen((mod + L"\\coop_prepare\\ready.txt").c_str(), L"r", _SH_DENYNO);
    if (!f) return -1;
    int missing = 0;
    char line[512];
    listed = 0;
    while (std::fgets(line, sizeof(line), f)) {
        unsigned long long size = 0;
        char name[400];
        if (sscanf_s(line, "%llu %399[^\r\n]", &size, name, static_cast<unsigned>(sizeof(name))) != 2) continue;
        ++listed;
        std::wstring path = mod + L"\\";
        for (const char* c = name; *c; ++c) path += static_cast<wchar_t>(static_cast<unsigned char>(*c));  // names are plain ASCII
        WIN32_FILE_ATTRIBUTE_DATA d;
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d) ||
            ((static_cast<unsigned long long>(d.nFileSizeHigh) << 32) | d.nFileSizeLow) != size)
            ++missing;
    }
    std::fclose(f);
    return listed ? missing : -1;
}

// The launcher covers the screen with a black, always-on-top 'please wait' program until the game's title, where the game ends
// it (exe+0x1046E0, Ghidra). Our window and messages come before that, so it ends here. All kernel32: allowed at this point.
void EndLauncherWaitScreen() {
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W p{};
    p.dwSize = sizeof(p);
    for (BOOL more = Process32FirstW(list, &p); more; more = Process32NextW(list, &p)) {
        if (_wcsicmp(p.szExeFile, L"WaitTitleProject.exe") != 0) continue;
        if (const HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, p.th32ProcessID)) {
            kh2coop::Log("game files: the launcher's wait screen %s", TerminateProcess(h, 0) ? "ended" : "didn't end");
            CloseHandle(h);
        }
    }
    CloseHandle(list);
}

[[noreturn]] void CloseGame() {
    TerminateProcess(GetCurrentProcess(), 1);  // ExitProcess would run every DLL's exit code while Windows still loads them
    __assume(0);
}
}  // namespace

void kh2coop::PrepareGameFiles(const wchar_t* modFolder) {
    wchar_t off[4];
    if (GetEnvironmentVariableW(L"KH2COOP_PREPARE", off, 4) == 1 && off[0] == L'0') {  // the benches: some take files out on purpose
        Log("game files: not checked (KH2COOP_PREPARE=0)");
        return;
    }
    const std::wstring mod = modFolder;
    int listed = 0, missing = FilesMissing(mod, listed);
    if (missing == 0) {
        Log("game files: all %d in place", listed);
        return;
    }
    if (missing < 0)
        Log("game files: not made yet, or a Build emptied the mod's folder; the game waits for the tool");
    else
        Log("game files: %d of %d missing or changed; the game waits for the tool", missing, listed);

    EndLauncherWaitScreen();
    wchar_t programs[MAX_PATH] = L"C:\\Program Files";
    GetEnvironmentVariableW(L"ProgramFiles", programs, MAX_PATH);
    std::wstring command = std::wstring(L"\"") + programs + L"\\dotnet\\dotnet.exe\" \"" + mod +
                           L"\\coop_prepare\\PrepareFiles.dll\" prepare \"" + mod + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    const ULONGLONG start = GetTickCount64();
    DWORD code = 0xFFFFFFFF;
    if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, INFINITE);  // its window is on screen; closing that ends it
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        Log("game files: the tool didn't start (error %lu)", GetLastError());
    }
    missing = FilesMissing(mod, listed);
    Log("game files: the tool ended with %ld after %llu ms; %s", static_cast<long>(code), GetTickCount64() - start,
        missing == 0 ? "all in place, the game goes on" : "still missing, the game closes");
    if (missing == 0) return;
    // On 1 the tool has said why, on 2 the player closed its window. Without the tool's file the .NET SDK's dotnet.exe ends with 1 too.
    if ((code != 1 && code != 2) || GetFileAttributesW((mod + L"\\coop_prepare\\PrepareFiles.dll").c_str()) == INVALID_FILE_ATTRIBUTES)
        MessageBoxW(nullptr,
                    code == 0 ? L"KH2 Coop made its files, but something took them away again. An antivirus may have done it: allow "
                                L"OpenKH's \"mod\" folder there, then start the game again."
                              : L"KH2 Coop couldn't start the tool that prepares its files.\n\nIt needs the .NET Desktop Runtime 8 (x64), the "
                                L"same one OpenKH's Mods Manager needs:\nhttps://dotnet.microsoft.com/download/dotnet/8.0\n\nIf you have it, "
                                L"copy the KH2 Coop folder again and click Build in Mods Manager.",
                    L"KH2 Coop", MB_OK | MB_ICONERROR | MB_SERVICE_NOTIFICATION);  // Windows itself shows it: no window of ours here
    CloseGame();
}
