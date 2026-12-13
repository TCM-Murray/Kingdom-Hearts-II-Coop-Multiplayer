// The kit of a companion: what TODO 3.27 shares (docs/ABILITY_SHARE_PLAN.md 'What moves'). gear_share.cpp sends it,
// checks it, applies it and holds the lock; this file only knows the record's bytes.

#include "companion_kit.hpp"

#include <cstddef>
#include <cstring>

namespace kh2coop::kit {
namespace {

constexpr std::size_t kRecordSize = 0x114;
constexpr std::size_t kItemCount = 0x12, kItems = 0x34, kReload = 0x44, kAbilityWords = 0x54, kStyleBytes = 0xF4;
constexpr int kItemStyles = 8;  // +0xF4 the battle style, +0xF5..+0xFB items 1-7
constexpr std::uint16_t kOn = 0x8000, kIdMask = 0x7FFF, kAutoLimit = 0x1A1;
// The styled action abilities' bytes +0xFC + place, per companion (the rows at exe+0x7249D0: Ghidra only, L2344).
constexpr std::uint16_t kStyled[2][4] = {{0xA5, 0xA6, 0xA7, 0xA8}, {0x1A7, 0x1AD, 0x1A9, 0}};

std::uint16_t Get(const std::uint8_t* r, std::size_t at) {
    std::uint16_t v = 0;
    std::memcpy(&v, r + at, 2);
    return v;
}

void Put(std::uint8_t* r, std::size_t at, std::uint16_t v) { std::memcpy(r + at, &v, 2); }

int Slots(const std::uint8_t* r) { return r[kItemCount] < kSlots ? r[kItemCount] : kSlots; }

int Find(const std::uint16_t* words, std::uint16_t id) {
    for (int k = 0; k < kAbilities; ++k)
        if ((words[k] & kIdMask) == id) return k;
    return -1;
}

// The slot of `items` (n of them) holding `item` for the `nth` time (0 the first), -1 none.
int NthSlot(const std::uint16_t* items, int n, std::uint16_t item, int nth) {
    for (int j = 0; j < n; ++j)
        if (items[j] == item && nth-- == 0) return j;
    return -1;
}

}  // namespace

Kit Read(const std::uint8_t* r) {
    Kit k{};
    std::memcpy(k.ability, r + kAbilityWords, sizeof(k.ability));
    std::memcpy(k.style, r + kStyleBytes, sizeof(k.style));
    for (int i = 0; i < Slots(r); ++i) {
        k.item[i] = Get(r, kItems + 2 * i);
        k.reload[i] = Get(r, kReload + 2 * i);
    }
    k.freeAp = kUnknownAp;
    return k;
}

bool ApplyReload(std::uint8_t* r, const Kit& theirs, std::uint32_t slots) {
    bool changed = false;
    std::uint16_t items[kSlots] = {};
    const int n = Slots(r);
    for (int i = 0; i < n; ++i) items[i] = Get(r, kItems + 2 * i);
    for (int i = 0; i < n; ++i) {
        if (!(slots >> i & 1) || !items[i]) continue;
        int nth = 0;
        for (int j = 0; j < i; ++j) nth += items[j] == items[i];
        const int j = NthSlot(theirs.item, kSlots, items[i], nth);
        if (j < 0) continue;  // no slot of theirs holds it that often: ours stays
        const std::uint16_t want = theirs.reload[j] ? items[i] : 0;
        if (Get(r, kReload + 2 * i) != want) {
            Put(r, kReload + 2 * i, want);
            changed = true;
        }
    }
    return changed;
}

bool Apply(std::uint8_t* r, int c, const Kit& theirs) {
    bool changed = false;
    std::uint16_t ours[kAbilities];
    std::memcpy(ours, r + kAbilityWords, sizeof(ours));
    for (int k = 0; k < kAbilities; ++k) {
        const std::uint16_t id = ours[k] & kIdMask;
        if (!id || id == kAutoLimit) continue;
        const int j = Find(theirs.ability, id);
        if (j < 0) continue;  // only our save has it: ours
        const auto want = static_cast<std::uint16_t>((ours[k] & kIdMask) | (theirs.ability[j] & kOn));
        if (want != ours[k]) {
            Put(r, kAbilityWords + 2 * k, want);
            changed = true;
        }
    }
    for (int b = 0; b < kItemStyles; ++b)
        if (r[kStyleBytes + b] != theirs.style[b]) {
            r[kStyleBytes + b] = theirs.style[b];
            changed = true;
        }
    if (c == 2 || c == 3)
        for (int p = 0; p < 4; ++p) {
            const std::uint16_t id = kStyled[c - 2][p];
            const int b = kItemStyles + p;
            if (id && Find(ours, id) >= 0 && Find(theirs.ability, id) >= 0 && r[kStyleBytes + b] != theirs.style[b]) {
                r[kStyleBytes + b] = theirs.style[b];
                changed = true;
            }
        }
    return ApplyReload(r, theirs, 0xFF) || changed;
}

bool Same(const std::uint8_t* r, int c, const Kit& theirs) {
    alignas(8) std::uint8_t copy[kRecordSize];
    std::memcpy(copy, r, sizeof(copy));
    return !Apply(copy, c, theirs);
}

const char* Fits(const Kit& k, bool (*isAbility)(std::uint16_t)) {
    for (int a = 0; a < kAbilities; ++a) {
        const std::uint16_t id = k.ability[a] & kIdMask;
        if (!id) continue;
        if (!isAbility(id)) return "an ability word isn't an ability";
        for (int b = 0; b < a; ++b)
            if ((k.ability[b] & kIdMask) == id) return "an ability twice";
    }
    if (k.style[0] > 5) return "the battle style over 5";
    for (int b = 1; b < kStyles; ++b)
        if (k.style[b] > 2) return "a style byte over 2";
    for (int i = 0; i < kSlots; ++i) {
        if (k.item[i] > 7) return "an item slot not holding item 1-7";
        // An empty slot keeps a leftover word (1-3 in real saves, F1323): checked, and applied, only with an item.
        if (k.item[i] && k.reload[i] && k.reload[i] != k.item[i]) return "an Auto-Reload not its slot's item";
    }
    return nullptr;
}

bool Has(const Kit& k, std::uint16_t id) { return Find(k.ability, id) >= 0; }

static bool SharedId(const Kit& theirs, std::uint16_t id) { return id && id != kAutoLimit && Find(theirs.ability, id) >= 0; }

int Cost(const std::uint8_t* r, const Kit& theirs, bool shared, int (*cost)(std::uint16_t)) {
    int sum = 0;
    for (int k = 0; k < kAbilities; ++k) {
        const std::uint16_t w = Get(r, kAbilityWords + 2 * k), id = w & kIdMask;
        if ((w & kOn) && id && SharedId(theirs, id) == shared) sum += cost(id);
    }
    return sum;
}

int Trim(std::uint8_t* r, const Kit& theirs, int cap, int (*cost)(std::uint16_t), std::uint16_t* off) {
    int used = Cost(r, theirs, true, cost), n = 0;
    for (int k = kAbilities - 1; k >= 0 && used > cap; --k) {
        const std::uint16_t w = Get(r, kAbilityWords + 2 * k), id = w & kIdMask;
        if (!(w & kOn) || !SharedId(theirs, id)) continue;
        used -= cost(id);
        Put(r, kAbilityWords + 2 * k, id);
        off[n++] = id;
    }
    return n;
}

std::uint32_t Hash(const Kit& k) {
    std::uint32_t h = 2166136261u;
    const auto* p = reinterpret_cast<const std::uint8_t*>(&k);
    for (std::size_t i = 0; i < offsetof(Kit, freeAp); ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

// The rules on two made-up Donald records: run once at start (gear_share.cpp logs a failure).
bool SelfCheck() {
    alignas(8) std::uint8_t ours[kRecordSize] = {}, theirs[kRecordSize] = {};
    const std::uint16_t a[] = {0xA5 | kOn, kAutoLimit | kOn, 0x52, 0x100 | kOn};  // 0x100: only ours
    const std::uint16_t b[] = {0xA5, kAutoLimit, 0x52 | kOn, 0x200 | kOn};        // 0x200: only theirs
    for (int k = 0; k < 4; ++k) Put(ours, kAbilityWords + 2 * k, a[k]), Put(theirs, kAbilityWords + 2 * k, b[k]);
    ours[kStyleBytes] = 1, theirs[kStyleBytes] = 3;              // the battle style moves
    ours[kStyleBytes + 8] = 1, theirs[kStyleBytes + 8] = 2;      // 0xA5's byte: both have it, moves
    ours[kStyleBytes + 9] = 1, theirs[kStyleBytes + 9] = 2;      // 0xA6's: neither has it, stays
    ours[kItemCount] = 3, theirs[kItemCount] = 2;
    const std::uint16_t oi[] = {2, 3, 2}, orl[] = {2, 0, 0};    // ours: Hi-Potion ON, Ether, Hi-Potion
    const std::uint16_t ti[] = {2, 2}, trl[] = {0, 2};          // theirs: Hi-Potion OFF, Hi-Potion ON
    for (int i = 0; i < 3; ++i) Put(ours, kItems + 2 * i, oi[i]), Put(ours, kReload + 2 * i, orl[i]);
    for (int i = 0; i < 2; ++i) Put(theirs, kItems + 2 * i, ti[i]), Put(theirs, kReload + 2 * i, trl[i]);
    const Kit t = Read(theirs);
    const bool before = Same(ours, 2, t);
    const bool changed = Apply(ours, 2, t);
    const bool abilities = Get(ours, kAbilityWords) == 0xA5 && Get(ours, kAbilityWords + 2) == (kAutoLimit | kOn) &&
                           Get(ours, kAbilityWords + 4) == (0x52 | kOn) && Get(ours, kAbilityWords + 6) == (0x100 | kOn);
    const bool styles = ours[kStyleBytes] == 3 && ours[kStyleBytes + 8] == 2 && ours[kStyleBytes + 9] == 1;
    const bool reload = Get(ours, kReload) == 0 && Get(ours, kReload + 2) == 0 && Get(ours, kReload + 4) == 2;
    const bool same = !before && Same(ours, 2, t);  // 0x1A1 and 0x100 still differ: not shared, never compared
    const auto isAbility = [](std::uint16_t id) { return id >= 0x52; };
    const auto refused = [&](int which) {
        Kit k = t;
        if (which == 0) k.ability[5] = 0x52;  // an id twice
        if (which == 1) k.style[3] = 3;       // an item style over 2
        if (which == 2) k.reload[0] = 3;      // Auto-Reload of an item the slot doesn't hold
        if (which == 3) k.ability[6] = 1;     // a word that isn't an ability
        if (which == 4) k.reload[5] = 1;      // a leftover word in an empty slot: fine (F1323)
        return Fits(k, isAbility) != nullptr;
    };
    const bool fits = !Fits(t, isAbility) && refused(0) && refused(1) && refused(2) && refused(3) && !refused(4);
    // The AP: ours now 0xA5 (made on, 1 AP), 0x1A1 on (1), 0x52 on (3), 0x100 on (5, only ours). Shared 4, ours alone 6;
    // a trim to 1 takes 0x52 (the last shared one on) and keeps 0xA5, 0x1A1 and 0x100.
    const auto ap = [](std::uint16_t id) { return id == 0x52 ? 3 : id == 0x100 ? 5 : 1; };
    Put(ours, kAbilityWords, 0xA5 | kOn);
    std::uint16_t off[kAbilities] = {};
    const bool costs = Cost(ours, t, true, ap) == 4 && Cost(ours, t, false, ap) == 6;
    const bool trim = Trim(ours, t, 1, ap, off) == 1 && off[0] == 0x52 && Get(ours, kAbilityWords) == (0xA5 | kOn) &&
                      Get(ours, kAbilityWords + 2) == (kAutoLimit | kOn) && Get(ours, kAbilityWords + 6) == (0x100 | kOn) &&
                      Cost(ours, t, true, ap) == 1 && Trim(ours, t, 1, ap, off) == 0;
    return changed && abilities && styles && reload && same && fits && costs && trim;
}

}  // namespace kh2coop::kit
