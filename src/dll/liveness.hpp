#pragma once
// The liveness registry (TODO 8.15, docs/LIVENESS_REGISTRY.md): "is the object at this address still the one I took?"
// Nothing else: which object is the right one (the copy, our Sora, a party slot) stays each file's own check.
// Step 2: the core, no consumer yet. Book is the bookkeeping without the game (tests/liveness_test.cpp); the game side
// (liveness.cpp) feeds it the hooks' address events and, once a frame, the field flag, the room and co-op on/off.
#include <cstdint>
#include <cstring>

namespace kh2coop::live {

// An object as taken: its address, a kind's own backstop (an effect's part, else 0), the address events counted at
// the take and the room epoch then. A plain value: drop it with `= {}`.
struct Held {
    std::uintptr_t at = 0, id = 0;
    std::uint32_t stamp = 0, epoch = 0;
};

// The room epoch, the address events since it began (a fixed hash map, address -> its last event's number) and a
// floor. An event numbered above a held value's stamp refuses it; one at or below it came before the take.
template <int Bits>
class Book {
    static_assert(Bits >= 2 && Bits <= 20, "a map of 4 to 1M slots");

public:
    static constexpr int kSlots = 1 << Bits;
    static constexpr int kMaxUsed = kSlots / 4 * 3;
    static constexpr int kMaxProbe = 64;  // a bounded search: this runs in the free and maker hooks

    // Once a frame. The epoch moves when co-op goes on or off, when the field flag goes 1 to 0 (a load, Continue, a
    // reload), and when the room changes between two frames in the field; never at 0 to 1, which would drop what a
    // room's first frame took. The room is tracked every frame, so a load's new room isn't seen as a second change.
    // Returns why it moved, or nullptr.
    const char* Frame(bool inField, std::uint32_t room, bool coop) {
        const char* why = nullptr;
        if (coop != coop_) why = coop ? "co-op on" : "co-op off";
        else if (inField_ && !inField) why = "left the field";
        else if (inField_ && inField && room != room_) why = "room changed in the field";
        coop_ = coop;
        inField_ = inField;
        room_ = room;
        if (why) {
            ++epoch_;
            Clear();
            peak_ = 0;
        }
        frameSeq_ = seq_;
        return why;
    }

    // The game freed (`freed`) or made something at `at`. True when the map was full: it was emptied and the floor
    // rose past every stamp so far (each held value refused; the epoch doesn't move, so no 'room changed' branch runs).
    bool Event(std::uintptr_t at, bool freed) {
        if (!at) return false;
        bool rose = false;
        Slot* s = Find(at, true);
        if (!s) {
            full_ = used_;
            Clear();
            floor_ = seq_ + 1;
            rose = true;
            s = Find(at, true);
        }
        s->seq = ++seq_;
        s->freed = freed;
        return rose;
    }

    // {} for an address freed in this frame with nothing made there since: the game's own check is only known to
    // refuse it from the next frame on (F1153), and copy_blade frees a Keyblade mid-frame (F1152).
    Held Take(std::uintptr_t at, std::uintptr_t id) {
        const Slot* s = at ? Find(at, false) : nullptr;
        if (!at || (s && s->freed && s->seq > frameSeq_)) return {};
        return {at, id, seq_, epoch_};
    }

    bool Same(const Held& h) {
        if (!h.at || h.epoch != epoch_ || h.stamp < floor_) return false;
        const Slot* s = Find(h.at, false);
        return !s || s->seq <= h.stamp;
    }

    // Same, less the floor: refused only by a new epoch or an event at its address after the take. For a value that
    // can't be taken again (an effect): after the floor rises the events before it are gone, so its own check decides.
    bool Unmoved(const Held& h) {
        if (!h.at || h.epoch != epoch_) return false;
        const Slot* s = Find(h.at, false);
        return !s || s->seq <= h.stamp;
    }

    // The last event at `at` in this epoch (since the floor last rose): 0 none, 1 made, 2 freed (the dev command 'live').
    int Last(std::uintptr_t at) {
        const Slot* s = at ? Find(at, false) : nullptr;
        return !s ? 0 : s->freed ? 2 : 1;
    }

    std::uint32_t Epoch() const { return epoch_; }
    std::uint32_t Seq() const { return seq_; }
    std::uint32_t Floor() const { return floor_; }
    int Used() const { return used_; }
    int Peak() const { return peak_; }  // the most addresses held in this epoch
    int Full() const { return full_; }  // the addresses held when the floor last rose
    static std::uint32_t Home(std::uintptr_t at) {  // an address's first slot
        return static_cast<std::uint32_t>((at >> 4) * 0x9E3779B97F4A7C15ull >> (64 - Bits));
    }

private:
    struct Slot {
        std::uintptr_t at;
        std::uint32_t seq;
        bool freed;  // the last event was a free
    };

    Slot* Find(std::uintptr_t at, bool add) {
        std::uint32_t i = Home(at);
        for (int n = 0; n < kMaxProbe; ++n, i = (i + 1) & (kSlots - 1)) {
            Slot& s = slots_[i];
            if (s.at == at) return &s;
            if (s.at) continue;
            if (!add || used_ >= kMaxUsed) return nullptr;  // not there (an add never goes past an empty slot)
            s = {at, 0, false};
            if (++used_ > peak_) peak_ = used_;
            return &s;
        }
        return nullptr;  // probe bound: not there, or (adding) treated as full
    }

    void Clear() {
        std::memset(slots_, 0, sizeof(slots_));
        used_ = 0;
    }

    Slot slots_[kSlots] = {};
    int used_ = 0, peak_ = 0, full_ = 0;
    std::uint32_t epoch_ = 1, seq_ = 0, floor_ = 0, frameSeq_ = 0;  // epoch 0 is never live: a dropped Held is refused
    std::uint32_t room_ = 0;
    bool inField_ = false, coop_ = false;
};

// ---- The game side (liveness.cpp). Hooks and frame code run on the game's one thread (F1157): no lock. ----

// Hook results, from their installs: without the free hook nothing is taken (one line says so); without the effect
// maker hook no effect is taken.
void FreeHooked(bool ok);
void MakerHooked(bool ok);
// Address events. OnActorFree goes first in the free hook, before anything else hears of the free; OnMade right
// after the factory or effect maker returns, before anything else sees the new object. Never call Same from them.
void OnActorFree(std::uintptr_t actor);
void OnMade(std::uintptr_t at);
void Frame();  // OnFrame, right after the co-op switch, whether co-op is on or off

std::uint32_t RoomEpoch();
// True while the object taken in `h` is still there: in the field, the same room epoch, and no free or make at its
// address since the take. O(1), no list walk: fit for hot hooks.
bool Same(const Held& h);
// Same less the floor, for a value kept to its end that can't be taken again (an effect, a weapon we built): after a
// full map empties, only the holder's own check decides. Refused by a new epoch or an event at its address.
bool Unmoved(const Held& h);
// An actor kept with its take: still the one taken (Unmoved), or, when nothing could be taken then ({}), one the game
// still lists. `test`: its bit in KH2COOP_TEST_HELD_GONE (benches only), which refuses it every time.
bool Kept(const Held& h, std::uintptr_t actor, int test = 0);
bool TestGone(int test);
constexpr int kTestStrike = 1, kTestCaptureSource = 2, kTestCaptureTarget = 4, kTestSharedMove = 8, kTestStandIn = 16,
              kTestCrowd = 64;
// The game's own check (exe+0x3BA720): in the actor list and not going. A list walk.
bool ActorValid(std::uintptr_t actor);
// ActorValid, and not being removed (+0x9B8 bit 4, set by the game's fade-out removal exe+0x400990): a party member
// that is here and staying. The flags read through ReadAny.
bool ActorStaying(std::uintptr_t actor);
// In the game's actor list: our walk from the list head (next handle at +0xA90), 512 steps at most, every read through
// ReadAt. Unlike ActorValid it doesn't test +0x120, so an actor on its way out is still listed.
bool Listed(std::uintptr_t actor);
// A holder's effect records (newest at +0x18, each +0x74 the handle of the one before it; L260, F479): one walk, 512
// steps at most, every read through ReadAny. HolderHolds: some record on it holds `fx` (+0x40). HolderKeeps: that
// `record` is still on it and holds `fx`; a zero record never is. `steps`, if given, gets the last step's index.
bool HolderHolds(std::uintptr_t holder, std::uintptr_t fx);
bool HolderKeeps(std::uintptr_t holder, std::uintptr_t record, std::uintptr_t fx, std::uint32_t* steps = nullptr);
// Takes give {} when nothing may be taken: co-op off, not in the field, no free hook. TakeActor walks the list
// (ActorValid): from frame code or an update hook, never from a free callback or inside the factory.
Held TakeActor(std::uintptr_t actor);
// Only inside `actor`'s own update hook, where it is live: no list walk.
Held TakeSeen(std::uintptr_t actor);
// An effect, with its part (+0x30) kept as a backstop (F1155: a looped entry remade at its own address can keep it).
// SameEffect means 'not remade', not 'still playing': an effect has no end event yet, and an ended one keeps its
// part until its block is reused. So it goes beside a holder's own check (its part, its holder), never alone: it
// adds a remake at the same address keeping the part (F1155) (docs/LIVENESS_REGISTRY.md section 8). A full map's
// floor doesn't refuse it (Book::Unmoved): an effect can't be taken again, and its end must still run.
Held TakeEffect(std::uintptr_t fx);
bool SameEffect(const Held& h);

// The dev command (avatar_link.cpp DevCommand, tools/kh2cmd.py): 'live', 'live hold <copy|sora|address hex>',
// 'live fake [<copy|sora|address hex> [frames]]' (a fake free event there at each frame's start, 1 to 600 frames).
void Debug(const char* args, void (*line)(const char* text, void* ctx), void* ctx);

}  // namespace kh2coop::live
