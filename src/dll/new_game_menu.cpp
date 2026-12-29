// NEW GAME's Play Style page (TODO 5.40; your design and picks 2026-12-21, DECISIONS): NEW GAME's settings window
// opens on our page, "Select play style." with Single Player / Co-op, then the game's Game Mode and Vibration pages,
// then its summary with a third line, Play Style, on top. Yes with Co-op starts the game in the co-op save file
// (coop_save.cpp) with co-op on; Single Player is the game as before (the Steam save, co-op off).
//
// How the window works (Ghidra, L2436-L2438, L2443): exe+0x2B7420 runs it all; a state block holds the page
// (0 Game Mode, 1 Vibration, 2 summary), a step (2 = the page is closing), the next page, a done and a yes byte.
// The game's page table has two entries and no room for a third, and its choices are i32[2] (difficulty,
// vibration). So our page borrows page 1, the two-row one: while it shows, the message hook answers page 1's
// texts with ours, and the vibration choice waits in g_vibration. Our step hook rewrites where a closing page goes:
//   Play Style  confirm -> Game Mode (the game: summary)     Back -> leave the window (the game: Game Mode)
//   Game Mode   Back    -> Play Style (the game: leave)
//   summary     No      -> Play Style (the game: Game Mode, its first page)
// Picking Co-op opens the co-op save file there and then (an empty one if missing); if it can't be used, the page
// comes back and its help line says why (TODO 7.12).
//
// The summary's third line is two sprites of our own (label, value) in game memory, set up after the game's two
// lines like them (L2441): init lists them in the 2D list, the value hangs on the label and the label on the window
// box, so they fade and die with it. Liveness: they're touched only inside this window's hooks while it runs
// (g_open), with its sprite block non-null, and inited only when the game says both are out of the 2D list
// (re-initing a listed sprite breaks the list). Their sequence points into the window's layout, so they are made
// again at each window open, and the window's busy check (our hook) waits for them before it frees its layout.

#include "new_game_menu.hpp"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "common.hpp"
#include "coop_save.hpp"
#include "game.hpp"
#include "link_menu.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kWindow = 0x2B7420;  // bool(title task): the whole window; 1 = Yes (L2436)
constexpr std::uint8_t kWindowBytes[] = {0x40, 0x55, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x89, 0x5C, 0x24,
                                         0x40, 0x48, 0x8B, 0xD9, 0x4C, 0x89, 0x74, 0x24, 0x28};
constexpr std::uintptr_t kWindowInit = 0x2B8520;  // (): its state, sprites and lists; choices from the save; page 0
constexpr std::uint8_t kWindowInitBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x56, 0x57,
                                             0x41, 0x56, 0x48, 0x83, 0xEC, 0x30};
constexpr std::uintptr_t kWindowStep = 0x2B7940;  // bool(): one frame of the pages; 1 = done
constexpr std::uint8_t kWindowStepBytes[] = {0x48, 0x83, 0xEC, 0x38, 0x48, 0x8B, 0x0D, 0x95,
                                             0x5E, 0x86, 0x00, 0x48, 0x89, 0x5C, 0x24, 0x40};
constexpr std::uintptr_t kSummaryBuild = 0x2B8D60;  // (): the summary page's sprites (L2438)
constexpr std::uint8_t kSummaryBuildBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x54,
                                               0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x50};
constexpr std::uintptr_t kWindowBusy = 0x2B9200;  // bool(): a sprite or list of the window still listed (L2443)
constexpr std::uint8_t kWindowBusyBytes[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x0D, 0xFD, 0x45,
                                             0x86, 0x00, 0x48, 0x81, 0xC1, 0x40, 0x04, 0x00, 0x00};

constexpr std::uintptr_t kState = 0xB1D800;     // ptr: the window's state (State below)
constexpr std::uintptr_t kSprites = 0xB1D808;   // ptr: its 7 sprites of 0x220 (+0x440 the window box)
constexpr std::uintptr_t kChoices = 0xB1D810;   // i32[2]: difficulty, vibration (0 = ON)
constexpr std::uintptr_t kLayout = 0xB1D7F0;    // ptr: its layout
constexpr std::uintptr_t kPriority = 0x743710;  // u32: its sprites' priority
constexpr std::uintptr_t kBox = 0x440, kFirstLabel = 0x660;   // in the sprite block
constexpr std::int32_t kLabelGroup = 0x1A, kValueGroup = 0xD;  // the summary's label and value layout groups

struct State {
    std::int32_t page;  // 0 Game Mode, 1 Vibration (our page while g_phase is kPlayStyle), 2 summary; < 0 = leave
    std::int32_t step;  // 2 = the page is closing
    std::int32_t next;  // the page after it
    std::uint8_t done, yes;
};

// Page 1's texts in sys.bar (the game asks with bit 15): title, rows 0 and 1, their help lines.
constexpr int kMsgTitle = 0x4337, kMsgRow0 = 0x4338, kMsgRow1 = 0x4339, kMsgHelp0 = 0x433A, kMsgHelp1 = 0x433B;

using PFN_Bool = bool(__fastcall*)();
using PFN_Window = bool(__fastcall*)(void*);
using PFN_Void = void(__fastcall*)();
using PFN_New = void*(__fastcall*)(std::size_t);
using PFN_SpriteInit = void(__fastcall*)(void*, std::uint32_t, std::uintptr_t, std::uintptr_t, void*, std::int32_t,
                                         std::int32_t, std::int32_t, std::uintptr_t, std::uintptr_t);
using PFN_Sprite = void(__fastcall*)(void*);
using PFN_Listed = std::uint8_t(__fastcall*)(void*);
using PFN_Attach = void(__fastcall*)(void*, void*);
using PFN_SetPos = void(__fastcall*)(void*, std::int32_t, std::int32_t);
using PFN_SeqInt = std::int32_t(__fastcall*)(void*);

PFN_Window g_realWindow = nullptr;
PFN_Void g_realInit = nullptr, g_realSummary = nullptr;
PFN_Bool g_realStep = nullptr, g_realBusy = nullptr;

enum class Phase { kOff, kPlayStyle, kSettings };
bool g_on = false;             // all five hooks are in
Phase g_phase = Phase::kOff;   // kOff: the window runs as the game's own
bool g_open = false;           // exe+0x2B7420 is running
bool g_used = false;           // this window opened on our page
int g_pick = 0;                // 0 Single Player, 1 Co-op: the last pick, the cursor's start next time
std::int32_t g_vibration = 0;  // the vibration choice while our page borrows its slot
std::uint8_t* g_pair = nullptr;  // our label and value sprites, game memory (2 x kSpriteSize), made once
bool g_made = false;           // constructed for this window open
bool g_wasListed = false;      // one of ours was listed at the last busy check

std::uint8_t g_title[40], g_single[24], g_coop[16], g_helpSingle[96], g_helpCoop[96], g_helpRefused[96], g_label[16];

template <typename F>
F Fn(std::uintptr_t rva) {
    return reinterpret_cast<F>(ExeBase() + rva);
}

State* St() { return ReadExe<State*>(kState); }
std::int32_t* Choices() { return reinterpret_cast<std::int32_t*>(ExeBase() + kChoices); }
const char* PickName(int pick) { return pick == 1 ? "Co-op" : "Single Player"; }

std::uint8_t* Label() { return g_pair; }
std::uint8_t* Value() { return g_pair + game::kSpriteSize; }
bool Listed(void* sprite) { return Fn<PFN_Listed>(game::kSpriteListed)(sprite) != 0; }

// Our page goes up: the vibration choice waits, the cursor starts on the last pick.
void EnterPlayStyle(std::int32_t* choices) {
    g_vibration = choices[1];
    choices[1] = g_pick;
    g_phase = Phase::kPlayStyle;
}

// Our page goes away: the pick is kept, the vibration choice comes back.
void LeavePlayStyle(std::int32_t* choices) {
    g_pick = choices[1] == 1 ? 1 : 0;
    choices[1] = g_vibration;
    g_phase = Phase::kSettings;
}

void __fastcall HookInit() {
    g_realInit();
    State* s = St();
    if (!g_on || !g_open || !s) return;
    if (!g_pair) {
        g_pair = static_cast<std::uint8_t*>(Fn<PFN_New>(game::kNew)(2 * game::kSpriteSize));
        if (!g_pair) Log("new game: no memory for the summary's Play Style line: the summary keeps two lines");
    }
    EnterPlayStyle(Choices());
    s->page = 1;
    g_used = true;
    Log("new game: the window opens on Play Style (cursor on %s)", PickName(g_pick));
}

bool __fastcall HookStep() {
    State* s = St();
    if (g_phase == Phase::kOff || !s) return g_realStep();
    const std::int32_t page = s->page, step = s->step;
    const bool done = g_realStep();
    const bool closing = step != 2 && s->step == 2;  // a page started closing in this call
    std::int32_t* choices = Choices();
    if (g_phase == Phase::kPlayStyle && page == 1 && closing && !done) {
        if (s->next == 2) {  // confirm
            if (choices[1] == 1 && !CoopSavePrepare()) {
                s->next = 1;
                char help[96];
                const CoopSaveRefusal* r = CoopSaveRefused();
                std::snprintf(help, sizeof(help), "%s\n%s", r ? r->why : "", r && r->bak ? "Its .bak is there. See F3."
                                                                                       : "The F3 panel says what to do.");
                LinkMenuEncode(help, g_helpRefused, sizeof(g_helpRefused));
                Log("new game: Play Style Co-op picked, but the co-op save file can't be used (above); the page stays");
                return false;
            }
            LeavePlayStyle(choices);
            s->next = 0;
            Log("new game: Play Style %s picked: on to Game Mode", PickName(g_pick));
        } else if (s->next == 0) {  // Back
            LeavePlayStyle(choices);
            s->next = -1;
            Log("new game: Back on Play Style: the window closes (back to the title)");
        }
    } else if (g_phase == Phase::kSettings && page == 0 && done && !s->yes) {  // Back on Game Mode
        s->done = 0;
        s->next = 1;
        EnterPlayStyle(choices);
        Log("new game: Back on Game Mode: back to Play Style");
        return false;
    } else if (g_phase == Phase::kSettings && page == 2 && closing && !done && s->next == 0) {  // the summary's No
        s->next = 1;
        EnterPlayStyle(choices);
        Log("new game: No on the summary: back to Play Style");
    }
    return done;
}

// After the game's two summary lines: ours on top, Play Style and the pick.
void __fastcall HookSummary() {
    g_realSummary();
    const auto block = ReadExe<std::uintptr_t>(kSprites);
    if (g_phase != Phase::kSettings || !g_pair || !block) return;
    void* box = reinterpret_cast<void*>(block + kBox);
    if (!Listed(box)) return;
    if (Listed(Label()) || Listed(Value())) {
        Log("new game: our Play Style line is still in the sprite list; the summary shows two lines this time");
        return;
    }
    if (!g_made) {  // as exe+0x2B8520 makes the game's own
        std::memset(g_pair, 0, 2 * game::kSpriteSize);
        for (std::uint8_t* o : {Label(), Value()}) {
            *reinterpret_cast<std::uintptr_t*>(o) = ExeBase() + game::kSpriteVtable;
            Fn<PFN_Sprite>(game::kSpriteSeqNew)(o + 0x20);
            *reinterpret_cast<std::uintptr_t*>(o) = ExeBase() + game::kSpriteMessageVtable;
        }
        g_made = true;
    }
    const auto init = Fn<PFN_SpriteInit>(game::kSpriteInit);
    const auto setPos = Fn<PFN_SetPos>(game::kSpriteSetPos);
    const auto priority = ReadExe<std::uint32_t>(kPriority);
    void* layout = ReadExe<void*>(kLayout);
    std::uint8_t* label = Label();
    std::uint8_t* value = Value();
    init(label, priority, 0, 0, layout, kLabelGroup, -1, -1, 0, 0);
    Fn<PFN_Sprite>(game::kSpriteShow)(label);
    Fn<PFN_Sprite>(game::kSpritePlay)(label);
    *reinterpret_cast<const std::uint8_t**>(label + 0x1F8) = g_label;
    Fn<PFN_Attach>(game::kSpriteAttach)(label, box);
    const std::int32_t x = Fn<PFN_SeqInt>(game::kSpriteSeqX)(label + 0x20);
    const std::int32_t y = Fn<PFN_SeqInt>(game::kSpriteSeqY)(label + 0x20);
    init(value, priority, 0, 0, layout, kValueGroup, -1, -1, 0, 0);
    Fn<PFN_Sprite>(game::kSpriteShow)(value);
    *reinterpret_cast<const std::uint8_t**>(value + 0x1F8) = g_pick == 1 ? g_coop : g_single;
    Fn<PFN_Attach>(game::kSpriteAttach)(value, label);
    setPos(value, x, y);
    // The game's lines sit at -step (Game Mode) and 0 (Vibration); ours goes above them.
    const std::int32_t lineStep =
        Fn<PFN_SeqInt>(game::kSpriteSeqStep)(reinterpret_cast<void*>(block + kFirstLabel + 0x20));
    setPos(label, 0, -2 * lineStep);
    Log("new game: summary: Play Style line added (%s; line step %d)", PickName(g_pick), lineStep);
}

// The window waits on this before it frees its layout: ours count too.
bool __fastcall HookBusy() {
    const bool busy = g_realBusy();
    const auto block = ReadExe<std::uintptr_t>(kSprites);
    if (!g_open || !g_made || !block) return busy;
    bool label = Listed(Label()), value = Listed(Value());
    if ((label || value) && !Listed(reinterpret_cast<void*>(block + kBox))) {
        // Their box is gone, so they die by themselves; killing them makes sure (vtable +0x20).
        for (std::uint8_t* o : {Label(), Value()})
            if (Listed(o)) (*reinterpret_cast<PFN_Sprite*>(*reinterpret_cast<std::uintptr_t*>(o) + 0x20))(o);
        label = Listed(Label());
        value = Listed(Value());
    }
    const bool ours = label || value;
    if (g_wasListed && !ours) Log("new game: our Play Style line left the sprite list");
    g_wasListed = ours;
    return busy || ours;
}

bool __fastcall HookWindow(void* task) {
    g_open = true;
    g_used = false;
    g_phase = Phase::kOff;
    g_made = false;
    g_wasListed = false;
    const bool yes = g_realWindow(task);
    if (g_used) {
        if (yes && g_pick == 1) {
            if (CoopSaveSelect(true)) RequestCoop(true, "NEW GAME with Play Style Co-op");
            else Log("new game: Yes with Co-op, but the co-op save file can't be used now: the Steam save, co-op off");
        } else {
            CoopSaveSelect(false);
        }
        Log("new game: the window closed: %s", !yes          ? "back to the title"
                                               : g_pick == 1 ? "Yes, Co-op (the co-op save file)"
                                                             : "Yes, Single Player (your Steam save)");
    }
    g_open = false;
    g_phase = Phase::kOff;
    return yes;
}

}  // namespace

const std::uint8_t* NewGameText(int id) {
    if (!g_open || g_phase != Phase::kPlayStyle) return nullptr;
    switch (id) {
    case kMsgTitle: return g_title;
    case kMsgRow0: return g_single;
    case kMsgRow1: return g_coop;
    case kMsgHelp0: return g_helpSingle;
    case kMsgHelp1: return CoopSaveRefused() && *g_helpRefused ? g_helpRefused : g_helpCoop;
    default: return nullptr;
    }
}

void NewGameMenuInit() {
    LinkMenuEncode("Select play style.", g_title, sizeof(g_title));
    LinkMenuEncode("Single Player", g_single, sizeof(g_single));
    LinkMenuEncode("Co-op", g_coop, sizeof(g_coop));
    LinkMenuEncode("Play alone.\nSaves go to your normal save file.", g_helpSingle, sizeof(g_helpSingle));
    LinkMenuEncode("Play with a friend.\nSaves go to the co-op save file.", g_helpCoop, sizeof(g_helpCoop));
    LinkMenuEncode("Play Style", g_label, sizeof(g_label));
    g_on = MessageHook() &&  // the page's texts; not LinkMenuOn: without a PEER the page shows too, as LOAD (CO-OP) does
           HookFunctionAlways(kWindow, kWindowBytes, sizeof(kWindowBytes), reinterpret_cast<void*>(HookWindow),
                              reinterpret_cast<void**>(&g_realWindow), "NEW GAME window") &&
           HookFunctionAlways(kWindowInit, kWindowInitBytes, sizeof(kWindowInitBytes),
                              reinterpret_cast<void*>(HookInit), reinterpret_cast<void**>(&g_realInit),
                              "NEW GAME window init") &&
           HookFunctionAlways(kWindowStep, kWindowStepBytes, sizeof(kWindowStepBytes),
                              reinterpret_cast<void*>(HookStep), reinterpret_cast<void**>(&g_realStep),
                              "NEW GAME window step") &&
           HookFunctionAlways(kSummaryBuild, kSummaryBuildBytes, sizeof(kSummaryBuildBytes),
                              reinterpret_cast<void*>(HookSummary), reinterpret_cast<void**>(&g_realSummary),
                              "NEW GAME summary") &&
           HookFunctionAlways(kWindowBusy, kWindowBusyBytes, sizeof(kWindowBusyBytes),
                              reinterpret_cast<void*>(HookBusy), reinterpret_cast<void**>(&g_realBusy),
                              "NEW GAME window busy check");
    Log("new game: Play Style page %s", g_on ? "on" : "OFF: a hook could not be installed (the game's own window)");
}

}  // namespace kh2coop
