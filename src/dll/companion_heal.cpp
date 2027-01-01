// The host's companions heal the other player's Sora copy (TODO 1.58; you, 2026-10-14: "the need for the Host's
// companions to cast heal and use healing items on the Sora's clone").
//
// In a fight each companion's think (exe+0x1B53B0) puts who needs help in actor+0xF78: the player (entry 0 of the
// companion table exe+0xAD6A18), else itself, else the other companion, the first at HP <= max / 4
// (exe+0x3C1D30). Right after, the emergency pick exe+0x1B3A30 (only while +0xF78 is set) runs the companion's
// heal actions for that one: Cure (exe+0x1CC1A0) and an HP item (exe+0x1CC970 -> exe+0x1B7D90(companion, item,
// target, 1)), aimed at +0xF78 (VERIFIED_OFFSETS row 'Companion heal choice'). The extra copy is never in the
// table, and its HP block is our own Sora's (exe+0x2A23598), so it never needed help.
//   Host: before that pick, when our Sora doesn't need help and the other player is at a quarter HP or less (their
//         HP from the link) or down, the copy goes into +0xF78: our Sora first, as the game does, then the other
//         player, then the companion itself and the other companion.
//   A Cure that lands on the copy is sent to the other player (puppet.cpp ForwardCopyHeal) and no longer also heals
//   our Sora through the shared HP block. An HP item a companion picked for the copy is sent the same way when it
//   lands (puppet.cpp HookItemApply asks CompanionHealItemForCopy), instead of healing our Sora; so is a Cure picked
//   for the copy that lands as an item (Riku's in the final fights, F984; TODO 1.319).
//   A Cure heals only who is near its caster: out of its reach the Cure's own check answers no for the copy (Donald spent
//   all his MP on one 2309 away, TODO 1.333); an item lands at any distance. With nothing to give the copy, the pick runs
//   again for whoever the think chose.
//   After a heal went to the other player the copy isn't put forward again for 1.5 s: their HP comes back with
//   their next packets, and without the wait a second companion would heal them again for the same wound.
// Only the host's game.

#include <windows.h>

#include <cmath>
#include <cstdint>

#include "avatar_link.hpp"
#include "common.hpp"
#include "companion_heal.hpp"
#include "game.hpp"
#include "liveness.hpp"
#include "puppet.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kPick = 0x1B3A30;  // (companion): the emergency pick, while +0xF78 is set
constexpr std::uint8_t kPickBytes[] = {0x4C, 0x8B, 0xDC, 0x56, 0x48, 0x81, 0xEC, 0xA0, 0x00, 0x00, 0x00};
constexpr std::uint8_t kCureBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18, 0x41, 0x56};
constexpr std::uintptr_t kTable = 0xAD6A18;  // u64[3]: the player, the two companions
constexpr std::uintptr_t kCure = 0x1CC1A0, kHpItem = 0x1CC970;  // the heal actions' handlers (action record +8)
// After a heal goes to the other player we wait for its new HP in its packets: 1.5 s, or one measured round trip plus
// 0.5 s when that is longer (the heal goes there, the new HP comes back), so lag doesn't send a second heal (TODO 8.11;
// 6.3).
// shortcut (kItemMs): an item use within 4 s of the pick is taken as that pick's item (host only, no lag in it); a
// Cure picked for the copy counts too, so a companion whose Cure is a spell (Donald) and who uses an HP item on us
// within those 4 s would send it to the other player. Real state: the item use record's user and target
// (exe+0x3F6D00 +8). TODO 8.11.
constexpr std::uint64_t kHoldMs = 1500;  // after a heal went to the other player (the least; see HoldMs)

std::uint64_t HoldMs(std::uint64_t least = kHoldMs) {
    LinkDiag d{};
    AvatarLinkDiag(d);
    std::uint64_t rtt = d.rttMs > 0 ? static_cast<std::uint64_t>(d.rttMs) + 500 : 0;
    return rtt > least ? rtt : least;
}
constexpr std::uint64_t kItemMs = 4000;  // a picked item lands within this

using PFN_Pick = std::uint64_t(__fastcall*)(std::uintptr_t);
PFN_Pick g_realPick = nullptr;
// A heal action: with `check`, can it run now and on whom? *(slot + 8) = the companion.
using PFN_Heal = std::uint64_t(__fastcall*)(std::uintptr_t slot, std::uintptr_t record, void* target, void* value, char check);
PFN_Heal g_realCure = nullptr;
std::uintptr_t g_instead = 0;  // in a pick for the copy: whom the think had chosen
std::uint32_t g_tooFar = 0;

bool g_on = false;
std::uint64_t g_sentMs = 0;
struct ItemPick {
    std::uintptr_t companion;
    std::uint64_t ms;
};
ItemPick g_items[2] = {};
struct Seen {
    std::uintptr_t companion;
    bool forCopy;          // its +0xF78 was the copy last time
    std::uintptr_t action;  // the action it last picked for the copy
};
Seen g_seen[2] = {};  // by party slot (companion table entries 1 and 2), not by actor: TODO 1.283
std::uint32_t g_room = 0, g_epoch = 0, g_lines = 0;
std::uint32_t g_turns = 0, g_cures = 0, g_itemPicks = 0, g_itemsLanded = 0, g_sent = 0;
std::uint64_t g_statsMs = 0;

const char* Model(std::uintptr_t a) {
    std::uintptr_t row = a ? ReadAt<std::uintptr_t>(a + game::kObjRow) : 0;
    return row > ExeBase() && row < ExeBase() + 0x3000000 ? reinterpret_cast<const char*>(row + 8) : "?";
}

// Cleared at a room change or a reload of the same room (its actors remade, often at their old addresses: F1154). The
// load epoch moves only at the next frame's start and this runs from the think hook, so the map id stays beside it.
Seen* SeenFor(std::uintptr_t companion) {
    const std::uint32_t room = ReadAt<std::uint16_t>(ExeBase() + game::kNow) | 0x10000, epoch = live::RoomEpoch();
    if (room != g_room || epoch != g_epoch) {
        g_room = room;
        g_epoch = epoch;
        g_lines = 0;
        for (auto& s : g_seen) s = {};
    }
    // A companion that left for the other player's Limit comes back as a new actor in its slot (F893): a fresh entry.
    // Only pointer values are compared; the old actor is never read.
    for (int i = 0; i < 2; ++i) {
        if (ReadAt<std::uintptr_t>(ExeBase() + kTable + 8 + 8 * i) != companion) continue;
        Seen& s = g_seen[i];
        if (s.companion != companion) s = {companion, false, 0};
        return &s;
    }
    return nullptr;  // not in the party's table: not a companion the pick helps
}

// The copy goes into +0xF78 when it needs help more than whoever the think chose (see the top).
void BeforePick(std::uintptr_t companion) {
    std::uintptr_t copy = PuppetCloneActor();
    Seen* seen = SeenFor(companion);
    if (!seen) return;
    bool forCopy = false;
    seen->action = seen->forCopy ? seen->action : 0;
    PeerPose peer;
    std::uintptr_t exe = ExeBase();
    std::uintptr_t sora = ReadAt<std::uintptr_t>(exe + kTable);
    std::uintptr_t needs = 0;
    if (!ReadAny(companion + game::kCompanionNeedsHelp, &needs)) return;
    if (copy && sora && needs != sora && ReadAt<std::uintptr_t>(exe + kTable + 8) != copy &&
        ReadAt<std::uintptr_t>(exe + kTable + 16) != copy && AvatarLinkPeerNow(peer) && peer.maxHp > 0 &&
        !peer.gettingUp && (peer.downed || peer.hp <= peer.maxHp / 4) && GetTickCount64() - g_sentMs >= HoldMs()) {
        *reinterpret_cast<std::uintptr_t*>(companion + game::kCompanionNeedsHelp) = copy;
        g_instead = needs;
        forCopy = true;
        if (!seen->forCopy) {
            ++g_turns;
            if (g_lines < 60) {
                ++g_lines;
                Log("companion heal: %s looks after the other player's Sora copy (their HP %d/%d%s; it had %s)",
                    Model(companion), peer.hp, peer.maxHp, peer.downed ? ", down" : "",
                    !needs ? "nobody to help" : needs == companion ? "itself to help" : "the other companion to help");
            }
        }
    }
    seen->forCopy = forCopy;
}

// What the pick chose for the copy: an HP item or a Cure (Riku's lands as item 2 on Sora's character, F984) is
// remembered until it lands. The pick runs again while the copy still needs help (each action kind has one record, so
// the same pointer comes back): counted and logged when the choice changes.
void AfterPick(std::uintptr_t companion, bool picked) {
    Seen* seen = SeenFor(companion);
    std::uintptr_t copy = PuppetCloneActor();
    if (!seen || !seen->forCopy || !copy) return;
    std::uintptr_t action = picked ? ReadAt<std::uintptr_t>(companion + game::kCompanionAction) : 0;
    std::uintptr_t handler = action ? ReadAt<std::uintptr_t>(action + 8) - ExeBase() : 0;
    std::uintptr_t target = DecodeHandle(ReadAt<std::uint32_t>(companion + game::kActorTarget));
    if ((handler == kHpItem || handler == kCure) && target == copy) {
        for (auto& i : g_items)
            if (i.companion == companion || !i.companion || GetTickCount64() - i.ms > kItemMs) {
                i = {companion, GetTickCount64()};
                break;
            }
    }
    bool changed = action != seen->action;
    seen->action = action;
    if (!action || !changed) return;
    if (handler == kHpItem && target == copy) ++g_itemPicks;
    if (handler == kCure) ++g_cures;
    if (g_lines < 60) {
        ++g_lines;
        Log("companion heal: %s picks %s for the Sora copy (target %s)", Model(companion),
            handler == kCure ? "Cure" : handler == kHpItem ? "an HP item" : "another action",
            target == copy ? "the copy" : target ? Model(target) : "none");
    }
}

std::uint64_t __fastcall HookCure(std::uintptr_t slot, std::uintptr_t record, void* target, void* value, char check) {
    std::uintptr_t companion = 0, needs = 0;
    const std::uintptr_t copy = check && g_on && CoopActive() ? PuppetCloneActor() : 0;
    if (copy && ReadAny(slot + 8, &companion) && companion && ReadAny(companion + game::kCompanionNeedsHelp, &needs) &&
        needs == copy) {
        float d[3] = {};
        for (int i = 0; i < 3; ++i) {
            const std::uintptr_t pos = game::kActorEntity + game::kEntityPos + 4 * i;
            float a = 0.0f, b = 0.0f;
            if (ReadAny(companion + pos, &a) && ReadAny(copy + pos, &b)) d[i] = a - b;
        }
        const float away = std::hypot(d[0], d[1], d[2]);
        if (away > kCureReach) {
            if (g_tooFar++ < 20)
                Log("companion heal: no Cure from %s for the Sora copy: %.0f away, its reach is %.0f", Model(companion), away,
                    kCureReach);
            return 0;
        }
    }
    return g_realCure(slot, record, target, value, check);
}

std::uint64_t __fastcall HookPick(std::uintptr_t companion) {
    g_instead = 0;
    if (g_on && companion && CoopActive()) {
        __try {
            BeforePick(companion);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    std::uint64_t picked = g_realPick(companion);
    if (g_on && companion && CoopActive()) {
        __try {
            AfterPick(companion, (picked & 0xFF) != 0);
            if (!(picked & 0xFF) && g_instead) {  // nothing for the copy: the game's own choice (TODO 1.333)
                *reinterpret_cast<std::uintptr_t*>(companion + game::kCompanionNeedsHelp) = g_instead;
                picked = g_realPick(companion);
            }
            std::uint64_t now = GetTickCount64();
            if (now - g_statsMs >= 30000 && (g_turns || g_sent)) {
                g_statsMs = now;
                Log("companion heal: so far %u times the copy needed help, %u Cures and %u HP items picked for it, "
                    "%u items landed on it, %u heals sent to the other player", g_turns, g_cures, g_itemPicks,
                    g_itemsLanded, g_sent);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return picked;
}

}  // namespace

void CompanionHealInit(bool host) {
    if (!host || EnvInt("KH2COOP_COMPANION_HEAL_COPY", 1) != 1) return;
    if (!HookFunction(kPick, kPickBytes, sizeof(kPickBytes), reinterpret_cast<void*>(HookPick),
                      reinterpret_cast<void**>(&g_realPick), "companions' heal pick (the Sora copy too)")) {
        Log("companion heal: off (the function's bytes differ on this build)");
        return;
    }
    HookFunction(kCure, kCureBytes, sizeof(kCureBytes), reinterpret_cast<void*>(HookCure), reinterpret_cast<void**>(&g_realCure),
                 "companions' Cure check (not out of its reach)");
    g_on = true;
    Log("companion heal: on (our companions heal the other player's Sora copy when they're at a quarter HP or down)");
}

bool CompanionHealItemForCopy(std::uintptr_t user) {
    if (!g_on || !user) return false;
    for (auto& i : g_items) {
        if (i.companion == user && GetTickCount64() - i.ms <= kItemMs) {
            i = {};
            ++g_itemsLanded;
            return true;
        }
    }
    return false;
}

// Lion Donald's Cure drops the target it was given and takes the player, else a companion, else himself, by HP share (F1800);
// the copy isn't on that list. It counts as the player does: against our Sora the lower share wins; before a companion or
// himself it goes under half HP, his first limit, or with the lower share. Riku and Chicken Little pick enemies with the same
// call: only a choice in the party counts. His casts are 1.3 s apart: the wait after a heal is only the round trip's.
void CompanionHealAfterOwnTarget(std::uintptr_t companion, std::uintptr_t slot, std::uintptr_t chosen) {
    if (!g_on || !CoopActive() || !companion || slot != companion + game::kActorTarget || !chosen) return;
    __try {
        if (!SeenFor(companion)) return;
        const std::uintptr_t copy = PuppetCloneActor(), action = ReadAt<std::uintptr_t>(companion + game::kCompanionAction);
        if (!copy || chosen == copy || !action || ReadAt<std::uintptr_t>(action + 8) != ExeBase() + kCure) return;
        PeerPose peer;
        const std::uintptr_t stats = ReadAt<std::uintptr_t>(chosen + game::kActorStats);
        if (!stats || !AvatarLinkPeerNow(peer) || peer.maxHp <= 0 || peer.gettingUp || GetTickCount64() - g_sentMs < HoldMs(500)) return;
        const int max = ReadAt<int>(stats + 4);
        const float share = max > 0 ? static_cast<float>(ReadAt<int>(stats)) / max : 1.0f;
        const float theirs = peer.downed ? 0.0f : static_cast<float>(peer.hp) / peer.maxHp;
        const std::uintptr_t table = ExeBase() + kTable;
        const bool player = chosen == ReadAt<std::uintptr_t>(table);
        if (!player && chosen != ReadAt<std::uintptr_t>(table + 8) && chosen != ReadAt<std::uintptr_t>(table + 16)) return;
        if (theirs >= share && (player || theirs >= 0.5f)) return;
        reinterpret_cast<void(__fastcall*)(std::uintptr_t, std::uintptr_t, std::uint32_t)>(ExeBase() + game::kTargetSet)(slot, copy, 0);
        if (g_lines < 60) {
            ++g_lines;
            Log("companion heal: %s's Cure takes the other player (HP %d/%d%s) instead of %s (%.0f%%)", Model(companion), peer.hp,
                peer.maxHp, peer.downed ? ", down" : "", player ? "our Sora" : Model(chosen), share * 100);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool CompanionHealCastsOn(std::uintptr_t actor) {
    for (int i = 1; i <= 2; ++i) {
        std::uintptr_t companion = 0, action = 0, handler = 0;
        std::uint32_t target = 0;
        if (ReadAny(ExeBase() + kTable + 8 * i, &companion) && companion && ReadAny(companion + game::kCompanionAction, &action) &&
            action && ReadAny(action + 8, &handler) && handler == ExeBase() + kCure &&
            ReadAny(companion + game::kActorTarget, &target) && DecodeHandle(target) == actor)
            return true;
    }
    return false;
}

void CompanionHealSentToCopy() {
    g_sentMs = GetTickCount64();
    ++g_sent;
}

}  // namespace kh2coop
