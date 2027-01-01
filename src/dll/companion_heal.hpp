#pragma once
// The host's companions heal the other player's Sora copy (TODO 1.58, see companion_heal.cpp).
// COMPANION_HEAL_COPY=0 in kh2coop.ini turns it off.

#include <cstdint>

namespace kh2coop {

void CompanionHealInit(bool host);  // from AvatarLinkInit, once the role is known
// puppet.cpp HookItemApply: `user` (a companion) picked this HP item for the copy (once per pick).
bool CompanionHealItemForCopy(std::uintptr_t user);
// puppet.cpp: a Cure or an item on the copy was just sent to the other player (they need a moment to show it).
void CompanionHealSentToCopy();
// A companion of ours is casting Cure on that actor now (its action and its target).
bool CompanionHealCastsOn(std::uintptr_t actor);
// world_census.cpp: a script just put `chosen` in a target slot (1/160 trap_target_set_obj). A companion that picks its own
// Cure target (lion Donald, F1800) gets the copy there when the other player needs the Cure more.
void CompanionHealAfterOwnTarget(std::uintptr_t companion, std::uintptr_t slot, std::uintptr_t chosen);

}  // namespace kh2coop
