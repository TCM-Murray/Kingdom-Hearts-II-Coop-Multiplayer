// The liveness registry's game side (TODO 8.15 step 2, docs/LIVENESS_REGISTRY.md section 2): the hooks' address events
// and the frame's epoch go into one Book; takes and checks read it. No consumer yet: only the dev command holds a value.
#include "liveness.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "common.hpp"
#include "game.hpp"
#include "mickey_sync.hpp"
#include "puppet.hpp"

namespace kh2coop::live {
namespace {

constexpr std::uintptr_t kFxPart = 0x30;  // an effect's part (F1155)

Book<13> g_book;  // 8192 slots: in step 1's benches a room's frees and makes reused a few thousand addresses at most
bool g_freeHooked = false, g_makerHooked = false;
std::uint32_t g_epochLines = 0, g_floorLines = 0;
Held g_test;  // the dev command's held value ('live hold')
std::uintptr_t g_fakeAt = 0;  // 'live fake <who> <frames>': a fake free event there at each frame's start, until 0
int g_fakeLeft = 0;

bool InField() { return ReadExe<std::uint8_t>(game::kInField) != 0; }
bool Taking() { return g_freeHooked && CoopActive() && InField(); }

void Floor() {
    if (g_floorLines++ < 20)
        Log("live: the address map filled (%d of %d): every value held so far is refused (floor %u, epoch %u)",
            g_book.Full(), Book<13>::kSlots, g_book.Floor(), g_book.Epoch());
}

// "copy" (our copy of the other player's Sora), "sora" (the actor list's head), "loser" (our lying Sora while our
// Mickey stands in), or an address in hex.
std::uintptr_t Who(const char* s, const char** name) {
    while (*s == ' ') ++s;
    *name = s;
    if (std::strncmp(s, "copy", 4) == 0) return PuppetCloneActor();
    if (std::strncmp(s, "sora", 4) == 0) return ReadExe<std::uintptr_t>(game::kListHead);
    if (std::strncmp(s, "loser", 5) == 0) return MickeyRescueSora();
    return std::strtoull(s, nullptr, 16);
}

void FakeOnce() {
    OnActorFree(g_fakeAt);
    if (--g_fakeLeft == 0) Log("live: the fake free events at %p ended", reinterpret_cast<void*>(g_fakeAt));
}

}  // namespace

void FreeHooked(bool ok) {
    g_freeHooked = ok;
    if (!ok) Log("live: the actor free hook didn't go in: nothing is taken, every held object is refused");
}

void MakerHooked(bool ok) {
    g_makerHooked = ok;
    if (!ok) Log("live: the effect maker hook didn't go in: no effect is taken");
}

void OnActorFree(std::uintptr_t actor) {
    if (g_book.Event(actor, true)) Floor();
}

void OnMade(std::uintptr_t at) {
    if (g_book.Event(at, false)) Floor();
}

void Frame() {
    const int peak = g_book.Peak();
    const std::uint8_t world = ReadExe<std::uint8_t>(game::kNow), room = ReadExe<std::uint8_t>(game::kNow + 1);
    const bool coop = CoopActive();
    const char* why = g_book.Frame(InField(), static_cast<std::uint32_t>(world << 8 | room), coop);
    if (why && (coop || !std::strcmp(why, "co-op off")) && g_epochLines++ < 200)  // solo play's loads unlogged
        Log("live: room epoch %u (%s, %02X/%02X); the last one's map peaked at %d of %d addresses; %u events so far; "
            "free hook %d, maker hook %d", g_book.Epoch(), why, world, room, peak, Book<13>::kSlots, g_book.Seq(),
            g_freeHooked, g_makerHooked);
    if (g_fakeLeft) FakeOnce();  // after the epoch: every take of the frame to come sees it
}

std::uint32_t RoomEpoch() { return g_book.Epoch(); }

bool Same(const Held& h) { return InField() && g_book.Same(h); }
bool Unmoved(const Held& h) { return g_book.Unmoved(h); }

bool TestGone(int test) {
    static const int bits = [] {
        const int v = EnvInt("KH2COOP_TEST_HELD_GONE", 0);
        if (v) Log("live: TEST (KH2COOP_TEST_HELD_GONE=%d): these kept objects are always refused as gone", v);
        return v;
    }();
    return (bits & test) != 0;
}

bool Kept(const Held& h, std::uintptr_t actor, int test) {
    return actor && !TestGone(test) && (h.at ? h.at == actor && Unmoved(h) : Listed(actor));
}

bool ActorValid(std::uintptr_t actor) {
    // It walks the list for the address and reads the actor only once found: any value is safe to pass (the section 1
    // row of exe+0x3BA720; step 1's benches called it on 545 freed addresses, F1153).
    return actor && reinterpret_cast<bool(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kIsActorValid)(actor);
}

bool ActorStaying(std::uintptr_t actor) {
    std::uint32_t flags = 0;
    return ActorValid(actor) && ReadAny(actor + game::kActorFlags, &flags) && !(flags & 0x10);
}

bool Listed(std::uintptr_t actor) {
    if (!actor) return false;
    std::uintptr_t a = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    for (int n = 0; a && n < 512; ++n, a = DecodeHandle(ReadAt<std::uint32_t>(a + game::kNextActor)))
        if (a == actor) return true;
    return false;
}

namespace {
// With `record`, only that record counts; without, any record that holds `fx`.
bool HolderWalk(std::uintptr_t holder, std::uintptr_t fx, std::uintptr_t record, std::uint32_t* steps) {
    std::uintptr_t r = 0, f = 0;
    if (!ReadAny(holder + 0x18, &r)) return false;
    for (std::uint32_t n = 0; r && n < 512; ++n) {
        if (steps) *steps = n;
        if (!record || r == record) {
            if (ReadAny(r + 0x40, &f) && f == fx) return true;
            if (record) return false;
        }
        std::uint32_t next = 0;
        if (!ReadAny(r + 0x74, &next)) return false;
        r = DecodeHandle(next);
    }
    return false;
}
}  // namespace

bool HolderHolds(std::uintptr_t holder, std::uintptr_t fx) { return HolderWalk(holder, fx, 0, nullptr); }
bool HolderKeeps(std::uintptr_t holder, std::uintptr_t record, std::uintptr_t fx, std::uint32_t* steps) {
    return record && HolderWalk(holder, fx, record, steps);
}

Held TakeActor(std::uintptr_t actor) { return Taking() && ActorValid(actor) ? g_book.Take(actor, 0) : Held{}; }

Held TakeSeen(std::uintptr_t actor) { return Taking() ? g_book.Take(actor, 0) : Held{}; }

Held TakeEffect(std::uintptr_t fx) {
    std::uintptr_t part = 0;
    if (!fx || !g_makerHooked || !Taking() || !ReadAny(fx + kFxPart, &part)) return {};
    return g_book.Take(fx, part);
}

bool SameEffect(const Held& h) {
    std::uintptr_t part = 0;
    return Unmoved(h) && ReadAny(h.at + kFxPart, &part) && part == h.id;
}

void Debug(const char* args, void (*line)(const char* text, void* ctx), void* ctx) {
    char text[200];
    while (*args == ' ') ++args;
    const char* name = "";
    if (std::strncmp(args, "hold", 4) == 0) {
        std::uintptr_t at = Who(args + 4, &name);
        g_test = TakeActor(at);
        std::snprintf(text, sizeof(text), "hold %s %p: %s", name, reinterpret_cast<void*>(at),
                      g_test.at ? "taken" : "not taken (co-op off, not in the field, no free hook, or not a live actor)");
        line(text, ctx);
    } else if (std::strncmp(args, "fake", 4) == 0) {  // a free event the game never sent: what a held value's owner sees
        // 'fake <who> [frames]': the who always comes first (a lone number is an address); frames 1 to 600.
        std::uintptr_t at = Who(args + 4, &name);
        const char* count = *name ? std::strchr(name, ' ') : nullptr;
        if (!*name) at = g_test.at, name = "the held value";
        if (!at) {
            line("error: live fake <copy|sora|loser|address hex> [frames], or a held value first (live hold ...)", ctx);
            return;
        }
        int frames = count ? std::atoi(count) : 1;
        frames = frames < 1 ? 1 : frames > 600 ? 600 : frames;
        const bool before = Same(g_test);
        g_fakeAt = at;
        g_fakeLeft = frames;
        Log("live: fake free events at %p for %d frame(s) (dev command)", reinterpret_cast<void*>(at), frames);
        FakeOnce();
        std::snprintf(text, sizeof(text), "fake free events at %.20s %p for %d frame(s): held value same %d -> %d", name,
                      reinterpret_cast<void*>(at), frames, before, Same(g_test));
        line(text, ctx);
    } else if (*args) {
        line("error: live | live hold <copy|sora|loser|address hex> | live fake [<copy|sora|loser|address hex> [frames]]",
             ctx);
        return;
    }
    static const char* const kLast[] = {"none", "made", "freed"};
    std::snprintf(text, sizeof(text),
                  "epoch %u, events %u, floor %u, map %d (peak %d) of %d, free hook %d, maker hook %d, in field %d; "
                  "held %p same %d, valid %d, last event %s, copy %p",
                  g_book.Epoch(), g_book.Seq(), g_book.Floor(), g_book.Used(), g_book.Peak(), Book<13>::kSlots,
                  g_freeHooked, g_makerHooked, InField(), reinterpret_cast<void*>(g_test.at), Same(g_test),
                  ActorValid(g_test.at), kLast[g_book.Last(g_test.at)],
                  reinterpret_cast<void*>(PuppetCloneActor()));
    line(text, ctx);
}

}  // namespace kh2coop::live
