#pragma once
// Donald's and Goofy's abilities and Customize settings, one set shared by both players (TODO 3.27;
// docs/ABILITY_SHARE_PLAN.md 'What moves'). Pure: these work on a character record's bytes, never on the game.

#include <cstdint>

namespace kh2coop::kit {

constexpr int kAbilities = 80, kSlots = 8, kStyles = 12;
constexpr std::uint16_t kUnknownAp = 0xFFFF;

#pragma pack(push, 1)
struct Kit {
    std::uint16_t ability[kAbilities];  // record +0x54: id, 0x8000 = equipped
    std::uint8_t style[kStyles];        // record +0xF4 battle style, +0xF5.. per item 1-7, +0xFC.. per styled ability
    std::uint16_t item[kSlots];         // record +0x34 below the slot count +0x12, else 0
    std::uint16_t reload[kSlots];       // record +0x44 below the slot count: with an item, it with Auto-Reload ON, else
                                        // 0; an empty slot may keep a leftover word (F1323)
    std::uint16_t freeAp, apStamp;      // the sender's free AP (kUnknownAp: unknown) and the worn pieces it's read with
};
#pragma pack(pop)

Kit Read(const std::uint8_t* record);
// Writes the shared parts of `theirs` into companion `c`'s record (2 Donald, 3 Goofy, 5-13 the world companions): each
// equipped bit of an ability both have, our n-th copy of an id from their n-th (never Auto Limit 0x1A1), the battle
// and item styles, an ability's style byte when both have it, and Auto-Reload slot by slot among slots holding the
// same item, in order. True if a byte changed.
bool Apply(std::uint8_t* record, int c, const Kit& theirs);
// Auto-Reload alone, for the slots in `slots` (bit i = slot i) only: a slot our menu just refilled.
bool ApplyReload(std::uint8_t* record, const Kit& theirs, std::uint32_t slots);
// Applying `theirs` to `record` would change no byte (the only meaning of "the same kit": the parts not shared differ).
bool Same(const std::uint8_t* record, int c, const Kit& theirs);
// A kit from the other PC is safe to apply: nullptr, else why not.
const char* Fits(const Kit& k, bool (*isAbility)(std::uint16_t));
// The `nth` copy (0 the first) of ability `id` is in the kit, on or off.
bool Has(const Kit& k, std::uint16_t id, int nth);
// Which copy of its id the record's ability word `k` is (0 the first).
int Occurrence(const std::uint8_t* record, int k);
// The AP of the abilities equipped in `record`: with `shared`, those whose copy `theirs` has too (never Auto Limit
// 0x1A1), else the rest (ours alone). `cost` gives an ability's AP.
int Cost(const std::uint8_t* record, const Kit& theirs, bool shared, int (*cost)(std::uint16_t));
// Turns off `record`'s last equipped shared abilities (from the end; never 0x1A1 nor one only we have) until the shared
// ones cost at most `cap`; their ids into `off` (room for kAbilities). How many it turned off.
int Trim(std::uint8_t* record, const Kit& theirs, int cap, int (*cost)(std::uint16_t), std::uint16_t* off);
std::uint32_t Hash(const Kit& k);
bool SelfCheck();

}  // namespace kh2coop::kit
