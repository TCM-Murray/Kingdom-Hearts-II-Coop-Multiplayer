// Self-test of src/dll/liveness.hpp's Book, no game needed: run build/Release/liveness_test.exe (exit 0 = PASS).
// The rules of docs/LIVENESS_REGISTRY.md section 2: events against stamps, the room epoch, the floor when the map fills.
#include <cstdio>

#include "../src/dll/liveness.hpp"

using namespace kh2coop::live;

namespace {

int g_failures = 0;
void Check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failures;
}

constexpr std::uint32_t kRoomA = 0x0207, kRoomB = 0x0208;
constexpr bool kFree = true, kMade = false;

Book<13> g_big, g_fresh, g_both;  // the DLL's size (128 KB each: not on the stack)
Book<7> g_probe;

}  // namespace

int main() {
    Book<13>& b = g_big;
    Check(g_fresh.Frame(true, kRoomA, false) == nullptr && g_fresh.Epoch() == 1, "a first frame with co-op off: no new epoch");
    Check(g_both.Frame(true, kRoomA, true) && g_both.Frame(false, kRoomB, false) && g_both.Epoch() == 3,
          "co-op and the field change in one frame: one new epoch");
    Check(b.Frame(true, kRoomA, true) != nullptr, "co-op on moves the epoch");
    Check(!b.Same(Held{}), "a dropped value is refused");
    const std::uintptr_t copy = 0x2510000, other = 0x2520000;

    Held h = b.Take(copy, 0);
    Check(b.Same(h), "taken, nothing since: same");
    b.Event(other, kFree);
    Check(b.Same(h), "an event at another address: still same");
    b.Event(copy, kFree);
    Check(!b.Same(h), "a free at its address after the take: refused");
    Check(!b.Take(copy, 0).at, "taken in the frame of its own free: refused");
    b.Event(copy, kMade);
    h = b.Take(copy, 0);
    Check(h.at && b.Same(h), "made again after the free in that frame: taken, same");
    b.Event(copy, kFree);
    b.Frame(true, kRoomA, true);
    h = b.Take(copy, 0);
    Check(h.at && b.Same(h), "an event before the take, frames earlier: taken, same");
    b.Event(copy, kFree);
    b.Event(copy, kMade);
    Check(!b.Same(h), "remade at the same address (free, then make): refused");
    const std::uintptr_t fx = 0x2530000;  // an effect: reused by a new make, with no free event between (F1155)
    b.Event(fx, kMade);
    h = b.Take(fx, 0x30);
    Check(h.at && b.Same(h), "an effect taken right after its make, in that frame: taken, same");
    b.Event(fx, kMade);
    Check(!b.Same(h), "another effect made at its address (no free between): refused");
    Check(b.Last(fx) == 1 && b.Last(copy) == 1 && b.Last(0x2540000) == 0, "the last event: made / made / none");
    b.Event(0x2550000, kFree);
    Check(b.Last(0x2550000) == 2, "the last event: freed");

    h = b.Take(copy, 0);
    Check(b.Frame(true, kRoomA, true) == nullptr && b.Same(h), "a frame in the same room: no new epoch");
    Check(b.Frame(false, kRoomA, true) != nullptr && !b.Same(h), "the field flag 1 -> 0 (a load): new epoch, refused");
    const std::uint32_t e = b.Epoch();
    Check(b.Frame(false, kRoomB, true) == nullptr, "out of the field, the room changes: no new epoch");
    Check(b.Frame(true, kRoomB, true) == nullptr && b.Epoch() == e,
          "0 -> 1 into the new room: no new epoch (its first frame keeps what it took)");
    b.Frame(false, kRoomB, true);
    Check(b.Frame(true, kRoomA, true) == nullptr, "the room changes in the 0 -> 1 frame itself: no new epoch");
    h = b.Take(copy, 0);
    Check(b.Frame(true, kRoomB, true) != nullptr && !b.Same(h), "the room changes between two frames in the field");
    h = b.Take(copy, 0);
    Check(b.Frame(true, kRoomB, false) != nullptr && !b.Same(h), "co-op off: new epoch, refused");
    Check(b.Frame(true, kRoomB, false) == nullptr, "co-op stays off: no new epoch");
    const std::uint32_t before = b.Seq();
    Check(!b.Event(0, kFree) && b.Seq() == before, "address 0 is no event");

    // The floor: a map of 8 slots holds 6 addresses; the 7th empties it and refuses everything taken before.
    Book<3> s;
    s.Frame(true, kRoomA, true);
    Held early = s.Take(0x1000, 0);
    bool rose = false;
    for (std::uintptr_t a = 1; a <= 6; ++a) rose |= s.Event(0x100000 * a, kMade);
    Check(!rose && s.Used() == 6 && s.Same(early), "6 addresses in 8 slots: no floor yet");
    Held late = s.Take(0x2000, 0);
    Check(s.Event(0x100000 * 7, kMade) && !s.Same(early) && !s.Same(late),
          "the 7th address: the floor rises past every stamp so far");
    Check(s.Used() == 1 && s.Full() == 6 && s.Peak() == 6, "the map holds only the new event; full at 6, peak kept");
    Check(s.Unmoved(early) && s.Unmoved(late), "Unmoved (an effect's check) ignores the floor");
    s.Event(0x2000, kMade);
    Check(!s.Unmoved(late), "Unmoved: an event at its address after the floor rose still refuses it");
    Held after = s.Take(0x2000, 0);
    Check(s.Same(after), "taken after the floor rose: same");
    s.Event(0x2000, kFree);
    Check(!s.Same(after), "and its own free still refuses it");
    const std::uint32_t seq = s.Seq();
    const int used = s.Used();
    for (int k = 0; k < 1000; ++k) s.Event(0x100000 * 7, kMade);
    Check(used == 2 && s.Used() == used && s.Seq() == seq + 1000, "events at one address use one slot");
    s.Frame(false, kRoomA, true);
    Check(s.Peak() == 0, "a new epoch starts its peak again");

    // The probe bound: 64 addresses with one home slot fill a 128-slot map's run; the 65th raises the floor early.
    Book<7>& p = g_probe;
    p.Frame(true, kRoomA, true);
    std::uintptr_t same[65];
    int n = 0;
    for (std::uintptr_t a = 0x10; n < 65; a += 0x10)
        if (Book<7>::Home(a) == 5) same[n++] = a;
    Held first = p.Take(same[0], 0);
    rose = false;
    for (int k = 0; k < 64; ++k) rose |= p.Event(same[k], kMade);
    Check(!rose && p.Used() == 64, "64 addresses on one home slot: all in");
    p.Frame(true, kRoomA, true);
    Held last = p.Take(same[63], 0);
    Check(last.at && p.Same(last) && !p.Same(first), "the 64th is found at the end of its run; the 1st's make refuses it");
    Check(p.Event(same[64], kMade) && p.Full() == 64 && !p.Same(last),
          "the 65th is past the probe bound: the floor rises at 64 of 96");

    std::printf(g_failures ? "FAIL (%d)\n" : "PASS\n", g_failures);
    return g_failures ? 1 : 0;
}
