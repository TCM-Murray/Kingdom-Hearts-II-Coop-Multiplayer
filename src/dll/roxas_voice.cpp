// Roxas's battle voice (Roxas branch, session R3: F1483-F1485, L2422-L2428; your pick B 2026-12-20). Prologue Roxas's
// voice file goes into voice bank 3, which the game never fills (its party slots are banks 0-2, L2423), and each line
// a Roxas body asks (its row's model name ends "_RX": the copy in the host's game, the client's own bodies) plays his
// own line for the same moment from bank 3. A moment he has no line for, or a raw line number, stays silent; while
// bank 3 isn't loaded, his body speaks with Sora's voice as before.
#include "roxas_voice.hpp"

#include <intrin.h>
#include <malloc.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "common.hpp"
#include "game.hpp"

namespace kh2coop {
namespace {

constexpr std::uint32_t kRoxasBank = 3;
constexpr std::uintptr_t kVoiceObjectAt = 0xD78;     // the voice object the body's spawn makes inside it (L2424)
constexpr std::uintptr_t kMomentCallerSize = 0xB0;   // both kMomentVoice callers are shorter (Ghidra)
constexpr std::uint32_t kRoxasCharacter = 14;        // his rows in the voice table (L2425)
constexpr std::uint32_t kTwinBase = 0x5A5A;          // Roxas's base twin row (solo_copy.cpp kTwins): none, no Roxas body
constexpr int kReadTimeout = 600;                    // frames: kReadFile skips silently when exe+0x154B40() is set (L2422)
constexpr int kReadTries = 3;                        // reads asked before giving up for the session
constexpr std::uint8_t kRoomVoicesBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20};
constexpr std::uint8_t kVoiceMomentBytes[] = {0x40, 0x53, 0x56, 0x48, 0x83, 0xEC, 0x58};
constexpr std::uint8_t kBodyVoiceBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74,
                                            0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20};

using PFN_RoomVoices = void(__fastcall*)(std::uint64_t);
using PFN_VoiceMoment = std::int32_t(__fastcall*)(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t*);
using PFN_BodyVoice = void(__fastcall*)(std::uintptr_t, std::int32_t, std::int32_t);
using PFN_ReadDone = void(__fastcall*)(void*, std::uint64_t, std::uint64_t);
using PFN_ReadFile = void(__fastcall*)(const char*, void*, PFN_ReadDone, std::uint64_t);
using PFN_FileSize = std::int64_t(__fastcall*)(const char*);
using PFN_BankDone = void(__fastcall*)(std::uint64_t);
using PFN_AddVoiceBank = void(__fastcall*)(std::uint32_t, void*, std::uint32_t, PFN_BankDone, std::uint64_t);
using PFN_ObjectEntry = std::uintptr_t(__fastcall*)(std::uint32_t);

PFN_RoomVoices g_realRoomVoices = nullptr;
PFN_VoiceMoment g_realMoment = nullptr;
PFN_BodyVoice g_realBodyVoice = nullptr;

enum : int { kNotRead, kReading, kRead, kFailed };
bool g_on = false, g_debug = false;
char g_path[64] = {};
// The file, read once and kept for the session: bank 3 is added again from it when the bank list loses it. The engine
// keeps its own copy (the game frees its read buffer right after its adds, L2428), so this is only for those re-adds.
void* g_buffer = nullptr;
std::uint32_t g_bufferSize = 0;
// Set on the game's loader and sound threads, read on the game thread.
std::atomic<int> g_load{kNotRead};
std::atomic<std::uint32_t> g_fileSize{0};
std::atomic<bool> g_adding{false}, g_added{false};
int g_tries = 0, g_readFrame = 0, g_frame = 0;
int g_loggedLoad = kNotRead;
bool g_loggedAdded = false;
// The last voice-table pick (game thread): a line asked from a moment caller right after it carries its moment.
std::uint32_t g_pickMoment = 0, g_pickOther = 0;
// Counts: his lines, silent (no line for the moment), raw numbers dropped, Sora's voice (bank 3 not loaded).
int g_his = 0, g_silent = 0, g_raw = 0, g_sora = 0, g_loggedTotal = 0;
int g_askLogs = 0, g_channelLogs = 0, g_bankFrames[5] = {};  // debug only
std::uint64_t g_lastChannels[16] = {};
int g_lastChannelCount = 0;

bool RoxasRow(std::uintptr_t row) {  // the look's rows: Sora's model name + "_RX" (solo_copy.cpp RoxasName)
    char name[33] = {};
    for (int i = 0; i < 32; ++i)
        if (!ReadAny(row + 8 + i, &name[i]) || !name[i]) break;
    std::size_t n = std::strlen(name);
    return n > 3 && std::strcmp(name + n - 3, "_RX") == 0;
}

// Bank 3 of the voice kind (-1) in the sound banks' list; a capped walk, safe reads.
bool BankListed() {
    std::uintptr_t n = ReadExe<std::uintptr_t>(game::kSoundBanks);
    for (int i = 0; n && i < 512; ++i) {
        std::int32_t number = -2, kind = 0;
        if (ReadAny(n + 0x48, &number) && ReadAny(n + 0x4C, &kind) && number == static_cast<std::int32_t>(kRoxasBank) &&
            kind == -1)
            return true;
        if (!ReadAny(n + 8, &n)) return false;
    }
    return false;
}

// The party voice slot holding this character: its index is its bank (L2423); -1 none.
int SlotBank(std::uint16_t character) {
    for (int k = 0; k < 3; ++k) {
        std::uint32_t flags = 0, who = 0;
        std::uintptr_t at = ExeBase() + game::kVoiceSlots + 12 * k;
        if (ReadAny(at, &flags) && ReadAny(at + 4, &who) && (flags & 1) && who == character) return k;
    }
    return -1;
}

void __fastcall OnBankAdded(std::uint64_t) {
    g_added = true;
    g_adding = false;
}

void AddBank() {
    g_adding = true;
    reinterpret_cast<PFN_AddVoiceBank>(ExeBase() + game::kAddVoiceBank)(kRoxasBank, g_buffer, g_fileSize, OnBankAdded, 0);
}

// The game's loader calls this with the file's data and size (as exe+0x3CDDF0, the party voices' own).
void __fastcall OnRead(void* data, std::uint64_t size, std::uint64_t) {
    if (!data || !size || size > g_bufferSize) {
        g_load = kFailed;
        return;
    }
    g_fileSize = static_cast<std::uint32_t>(size);
    g_load = kRead;
    AddBank();
}

void AskRead() {
    std::int32_t lang = ReadExe<std::int32_t>(game::kVoiceLanguage);
    std::snprintf(g_path, sizeof(g_path), "voice/%s/battle/%s.win32.scd", lang == 0 || lang == 7 ? "jp" : "us",
                  EnvInt("KH2COOP_TEST_VOICE_MISSING", 0) == 1 ? "tt0_roxas_missing" : "tt0_roxas");
    std::int64_t size = reinterpret_cast<PFN_FileSize>(ExeBase() + game::kFileSize)(g_path);
    ++g_tries;
    if (size <= 0 || size > 0x1000000) {
        Log("roxas voice: %s not there (size %lld): his body speaks with Sora's voice", g_path,
            static_cast<long long>(size));
        g_tries = kReadTries;  // a missing file stays missing
        g_load = kFailed;
        return;
    }
    std::uint32_t need = (static_cast<std::uint32_t>(size) + 0x7FF) & ~0x7FFu;  // reads go in 2 KB sectors
    if (!g_buffer) {
        g_buffer = _aligned_malloc(need, 64);
        g_bufferSize = g_buffer ? need : 0;
    }
    if (need > g_bufferSize) {
        Log("roxas voice: %s needs %u bytes, the buffer has %u: not read", g_path, need, g_bufferSize);
        g_load = kFailed;
        return;
    }
    g_readFrame = g_frame;
    g_load = kReading;
    reinterpret_cast<PFN_ReadFile>(ExeBase() + game::kReadFile)(g_path, g_buffer, OnRead, kRoxasBank);
    Log("roxas voice: %s (%lld bytes) asked (try %d)", g_path, static_cast<long long>(size), g_tries);
}

// After each room's own voices: bank 3 read once, and added again whenever the bank list lost it.
void __fastcall HookRoomVoices(std::uint64_t task) {
    g_realRoomVoices(task);
    if (!g_on || !reinterpret_cast<PFN_ObjectEntry>(ExeBase() + game::kObjectEntry)(kTwinBase)) return;
    int load = g_load;
    if (load == kRead && !g_adding && !BankListed()) {
        if (g_added) Log("roxas voice: bank %u left the bank list: added again", kRoxasBank);
        g_added = false;
        AddBank();
    } else if ((load == kNotRead || load == kFailed) && g_tries < kReadTries) {
        AskRead();
    }
}

std::int32_t __fastcall HookMoment(std::uint32_t character, std::uint32_t moment, std::uint32_t other,
                                   std::uint32_t* priority) {
    g_pickMoment = moment;
    g_pickOther = other;
    return g_realMoment(character, moment, other, priority);
}

void __fastcall HookBodyVoice(std::uintptr_t body, std::int32_t line, std::int32_t priority) {
    std::uintptr_t row = g_on ? DecodeHandle(ReadAt<std::uint32_t>(body + 8)) : 0;
    std::uintptr_t voice = row && RoxasRow(row) ? DecodeHandle(ReadAt<std::uint32_t>(body + game::kBodyVoiceObject)) : 0;
    if (!voice || voice != body + kVoiceObjectAt) {  // not a Roxas body, or a voice object its spawn didn't make
        g_realBodyVoice(body, line, priority);
        return;
    }
    std::uintptr_t from = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - ExeBase();
    bool viaMoment = from - game::kMomentVoiceA < kMomentCallerSize || from - game::kMomentVoiceB < kMomentCallerSize;
    auto* bank = reinterpret_cast<volatile std::int32_t*>(voice + 0x20);
    std::int32_t was = *bank, soraLine = line;
    const char* what = nullptr;
    if (g_added) {
        *bank = static_cast<std::int32_t>(kRoxasBank);
        std::uint32_t mine = static_cast<std::uint32_t>(priority);
        line = viaMoment ? g_realMoment(kRoxasCharacter, g_pickMoment, g_pickOther, &mine) : -1;
        if (line >= 0) {
            priority = static_cast<std::int32_t>(mine);
            ++g_his, what = "his line";
        } else if (viaMoment) {
            ++g_silent, what = "silent (no line of his)";
        } else {
            ++g_raw, what = "silent (raw number)";
        }
    } else {  // bank 3 not loaded: Sora's voice, from the slot holding the body's character
        std::uint16_t character = 0;
        int slot = was == static_cast<std::int32_t>(kRoxasBank) && ReadAny(row + 0x4C, &character) ? SlotBank(character)
                                                                                                    : -1;
        if (slot >= 0) *bank = slot;
        ++g_sora, what = "Sora's voice (bank 3 not loaded)";
    }
    if (g_debug && g_askLogs < 300) {
        ++g_askLogs;
        char via[40];
        if (viaMoment) std::snprintf(via, sizeof(via), "moment %u", g_pickMoment);
        else std::snprintf(via, sizeof(via), "raw from exe+0x%llX", static_cast<unsigned long long>(from));
        Log("voice ask: body %llX row %.32s: line %d %s, bank %d -> %d: %s %d", static_cast<unsigned long long>(body),
            reinterpret_cast<const char*>(row + 8), soraLine, via, was, static_cast<int>(*bank), what, line);
    }
    if (line >= 0) g_realBodyVoice(body, line, priority);
}

// Debug: each voice channel the engine starts (bank, line), once, and per bank the frames one plays in (F1484).
void LogChannels() {
    std::uint64_t now[16] = {};
    int count = 0;
    bool seen[5] = {};
    std::uintptr_t ch = ReadExe<std::uintptr_t>(game::kVoiceChannels);
    for (int i = 0; ch && i < 128; ++i) {
        std::uint8_t type = 0;
        std::int64_t chBank = -1;
        std::int32_t chLine = -1;
        if (ReadAny(ch + 0x35, &type) && type == 5 && ReadAny(ch + 0x18, &chBank) && ReadAny(ch + 0x10, &chLine)) {
            seen[chBank >= 0 && chBank <= 3 ? chBank : 4] = true;
            std::uint64_t key = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chLine)) << 32 |
                                static_cast<std::uint32_t>(chBank);
            bool was = false;
            for (int k = 0; k < g_lastChannelCount; ++k) was |= g_lastChannels[k] == key;
            if (!was && g_channelLogs < 400) {
                ++g_channelLogs;
                Log("voice channel: bank %lld line %d playing", static_cast<long long>(chBank), chLine);
            }
            if (count < 16) now[count++] = key;
        }
        std::uint32_t next = 0;
        if (!ReadAny(ch + 0x20, &next)) break;
        ch = DecodeHandle(next);
    }
    std::memcpy(g_lastChannels, now, sizeof(now));
    g_lastChannelCount = count;
    for (int b = 0; b < 5; ++b) g_bankFrames[b] += seen[b];
    if (g_frame % 600 == 0)
        Log("roxas voice: frames with a voice playing: bank 0 %d, 1 %d, 2 %d, 3 %d, other %d", g_bankFrames[0],
            g_bankFrames[1], g_bankFrames[2], g_bankFrames[3], g_bankFrames[4]);
}

}  // namespace

void RoxasVoiceInit() {
    if (EnvInt("KH2COOP_ROXAS_VOICE", 1) == 0) {
        Log("roxas voice: off (KH2COOP_ROXAS_VOICE=0): a Roxas body speaks with Sora's voice");
        return;
    }
    g_debug = EnvInt("KH2COOP_DEBUG", 0) == 1;
    bool room = HookFunction(game::kRoomVoices, kRoomVoicesBytes, sizeof(kRoomVoicesBytes),
                             reinterpret_cast<void*>(HookRoomVoices), reinterpret_cast<void**>(&g_realRoomVoices),
                             "room voices (Roxas's voice into bank 3)");
    bool pick = HookFunction(game::kVoiceMoment, kVoiceMomentBytes, sizeof(kVoiceMomentBytes),
                             reinterpret_cast<void*>(HookMoment), reinterpret_cast<void**>(&g_realMoment),
                             "voice moment (Roxas's voice)");
    bool ask = HookFunction(game::kBodyVoice, kBodyVoiceBytes, sizeof(kBodyVoiceBytes),
                            reinterpret_cast<void*>(HookBodyVoice), reinterpret_cast<void**>(&g_realBodyVoice),
                            "body voice (Roxas's voice)");
    g_on = room && pick && ask;  // all three or none: a half-hooked voice would mix banks and line numbers
    Log("roxas voice: %s", g_on ? "on: a Roxas body's lines are his, from bank 3 (KH2COOP_ROXAS_VOICE=0 turns it off)"
                                : "a hook FAILED: off, a Roxas body speaks with Sora's voice");
}

void RoxasVoiceFrame() {
    if (!g_on) return;
    ++g_frame;
    if (g_load == kReading && g_frame - g_readFrame > kReadTimeout) {  // the read never came back: try at the next room
        g_load = kFailed;
        Log("roxas voice: %s not read after %d frames: asked again at the next room (try %d of %d)", g_path,
            kReadTimeout, g_tries, kReadTries);
    }
    int load = g_load;
    if (load != g_loggedLoad && load != kReading) {
        if (load == kRead) Log("roxas voice: %s read (%u bytes)", g_path, g_fileSize.load());
        else if (load == kFailed && g_tries >= kReadTries) Log("roxas voice: not read: his body speaks with Sora's voice");
        g_loggedLoad = load;
    }
    if (g_added != g_loggedAdded) {
        g_loggedAdded = g_added;
        Log("roxas voice: bank %u %s", kRoxasBank, g_loggedAdded ? "added: his lines play from it" : "gone");
    }
    int total = g_his + g_silent + g_raw + g_sora;
    if (total != g_loggedTotal && g_frame % 1800 == 0) {
        g_loggedTotal = total;
        Log("roxas voice: lines asked by a Roxas body: his %d, silent (no line of his) %d, raw numbers dropped %d, "
            "Sora's voice (bank 3 not loaded) %d", g_his, g_silent, g_raw, g_sora);
    }
    if (g_debug) LogChannels();
}

}  // namespace kh2coop
