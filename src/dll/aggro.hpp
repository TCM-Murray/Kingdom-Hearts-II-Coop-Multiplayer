#pragma once
// Aggro log: who hits enemies and whom SetTarget picks (KH2COOP_AGGRO_LOG=1).

#include <cstdint>

namespace kh2coop {

void AggroInit();   // from OnInit
void AggroFrame();  // from OnFrame
// Before an actor's update: the Sora copy if that enemy should see it as "the player" during this
// update (far from our Sora, closer to the copy; KH2COOP_AI_NEAREST_PLAYER), else 0.
std::uintptr_t AggroPlayerSwapFor(std::uintptr_t actor);
// Host: a boss struck or grabbed a player (copy = the friend's Sora copy, else our Sora): it keeps that player as
// its player 2 s more (world_mirror.cpp strikes, grab_sync.cpp grabs and let go).
void AggroBossActedOn(std::uintptr_t boss, bool copy, const char* what);
// Host, TODO 1.370: after a script's 1/149 trap_obj_effect_start_bind_other(boss, effect, onto, keep, ...) returned
// `fxHandle`: a boss's bind its script keeps (keep 0) onto a Sora it doesn't hold makes that Sora its player until
// the effect ends; AggroEffectEnded: a script's 0/44, 0/51, 0/52 or 0/85 on an effect handle (`index` its call).
void AggroAfterEffectBind(std::uintptr_t boss, std::uintptr_t onto, std::uint32_t keep, std::uint32_t fxHandle);
void AggroEffectEnded(std::uint32_t fxHandle, int index);
// Host: the Sora a live bind of `boss` holds (above): 1 our Sora, 2 the friend's copy, 0 none.
int AggroMarkedOf(std::uintptr_t boss);
// Host: a script saved a copy of a target (1/131 trap_target_dup); `saved` is the call's answer (TODO 1.519).
void AggroAfterTargetDup(std::uintptr_t maker, std::uint32_t saved);
void AggroTargetFreed(std::uint32_t saved);  // host: a script gives it back (1/132), before the game's call
// Host: a script's call about a boss's safe spot (aggro.cpp's kSafeSpots); true = answered here, `real` run if it was needed.
bool AggroSpotCall(int table, int index, std::uint64_t* args, void(__fastcall* real)(std::uint64_t*));
// Host: whom our enemy goes for now (world_sync.cpp sends it): 1 = our Sora, 2 = the friend's copy, 0 = neither / not
// known. A boss: its current pick (the nearer player); others: their target slot.
// The enemy's target rule now instead of at the next 10-frame sweep: the caller holds `enemy` live in this frame (an
// RC press on it). A script may compare its target in the same frame (Groundshaker's 644, F1016, TODO 1.338).
void AggroRetargetNow(std::uintptr_t enemy);
int AggroTargetOf(std::uintptr_t actor);

}  // namespace kh2coop
