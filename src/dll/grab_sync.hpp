#pragma once
// An enemy's grab of the other player's Sora copy shows on that player's own Sora (TODO 1.62, see grab_sync.cpp).

#include <cstdint>

namespace kh2coop {

void GrabSyncInit(bool host);                   // from WorldSyncInit, once the role is known
void GrabSyncDetach(std::uintptr_t actor);        // the game's own detach (script 1/102) of an attached actor
void GrabSyncFrame();                           // from OnFrame while co-op is on (game thread)
void GrabSyncOnPacket(const char* buf, int n);  // a "KH2B" packet from the other PC
// Research (TODO 1.179): an in-fight shot ('re_...') starts, from cutscene_twin.cpp's StartCutscene hook: its script,
// its base matrix (the hook's second argument) and its owner + 0x80 (the fourth).
void GrabSyncOnScene(std::uintptr_t script, std::uintptr_t base, std::uintptr_t owner80);
// From the game's RC-used event: `user` (our Sora or the Sora copy) used `command` on `target`. Logs the camera now
// and 1, 10, 30 and 60 frames on ('rc camera:' lines, TODO 1.279).
void GrabSyncOnRcUsed(std::uintptr_t target, std::uintptr_t user, std::uint32_t command);
// Host, right before the friend's RC press runs on our copy of its Sora: the copy out of our game's hit reaction
// (its action stopped, its movement cleared; TODO 1.279).
void GrabSyncFreeCopyForRc(std::uintptr_t copy);
// `actor`'s action id (its action object +8; 0xA the carpet, L2141), 0xFF when it can't be read, 0xFE past it.
std::uint8_t GrabSyncActionId(std::uintptr_t actor);
// Friend: from the entity update hook, after the game's update: our held Sora takes the host's copy's place.
void GrabSyncAfterUpdate(std::uintptr_t actor);
// Script call thunk (world_census.cpp), before the game's function: true = not run in our game (sent instead).
bool GrabSyncHolds(int table, int index, const std::uint64_t* args);
// Host: after the game ran a script's attach (1/18), capture (1/29) or strike (2/17), with its first four arguments and
// its result (1/29: the capture id). An attach of the copy on a parent that doesn't carry yet stays on until it does
// (F735, TODO 1.255); the same call on our Sora in a kBothGrabs grab the copy follows is made on the copy too (TODO
// 1.338 step 3). From world_census.cpp's call hook.
void GrabSyncAfterCall(int table, int index, const std::uint64_t* args, std::uint64_t result);
// Host: after the game's trap_event_is_exec (1/34) asked by `by`'s script: 'a scene runs' while by's scene camera plays
// in the friend's game only (held here), its grab on or let go under 1 s ago, and the script's next step ends that camera
// (a beqz over trap_camera_cancel / reset), as with that camera in our game; every other ask keeps the real answer. The
// MCP walls cancel their RC camera only then (F1043, TODO 1.354).
void GrabSyncAfterEventAsk(std::uintptr_t by, std::uint64_t* args);
// Host: after the game's trap_player_get_form (6/2): 12 while either player is a die or card. The game answers from the
// player's actor, and the copy stays Sora in our game: Luxord began a new last game on a Sora still a die (TODO 1.419).
void GrabSyncAfterFormAsk(std::uint64_t* args);
// Host: the friend's copy follows our Sora through this kBothGrabs boss's grab now (by its model: both of its actors).
// Its cameras, flashes and information messages show in both games, only the host's presses count on it, and the copy
// attached to it isn't its player (TODO 1.338 step 3).
bool GrabSyncFollows(std::uintptr_t boss);
// Host: an enemy's grab of the friend's copy is on and the copy is still grabbed (grab motion, attached or hooked):
// puppet.cpp leaves its motion and place to the script.
bool GrabSyncCopyHeld();
// Friend: the host's grab of its copy is playing on our Sora now (a grab motion run since the last let go, within
// kMaxFrames): world_sync.cpp sends no claims then, the host's game counts those hits (TODO 1.84).
bool GrabSyncOurSoraHeld();
void GrabSyncIdleAction(std::uintptr_t actor, const char* what);  // the ground idle as trap_obj_idle, not on a carpet
// Friend: GrabSyncOurSoraHeld, by the host's enemy netId / instance (whose capture ran last; reaction_sync.cpp lets a
// chain RC's repeats through for it, TODO 1.197). Ids, not an actor pointer: nothing kept to go stale.
bool GrabSyncOurSoraHeldBy(std::uint16_t netId, std::uint16_t instance);
// Host: the player this enemy last grabbed with a hook in this room: 0 none, 1 our Sora, 2 the friend's copy.
int GrabSyncLastHooked(std::uintptr_t grabber);
// Host: this field object launched the friend's copy less than a second ago (TODO 1.193: aggro.cpp's ride rule waits).
bool GrabSyncCopyLaunchedBy(std::uintptr_t actor);
// Host: this enemy's script hooked our Sora or the friend's copy (trap_obj_hook or a grab) and that player is still
// hooked: it holds a player now (world_sync.cpp: the friend's hits can't kill it then).
bool GrabSyncHoldsPlayer(std::uintptr_t enemy);
// Host: the player this enemy holds now (as GrabSyncHoldsPlayer): 0 none, 1 our Sora, 2 the friend's copy.
int GrabSyncHolding(std::uintptr_t enemy);
// Host: a capture this enemy started on the friend's copy still plays, hooked or not (a card's Flip has no hook).
bool GrabSyncCapturesCopy(std::uintptr_t enemy);
// Host: the same for either player: copy false = our Sora (Sephiroth's 664 clash has no hook, F1203; TODO 1.392).
bool GrabSyncCapturing(std::uintptr_t enemy, bool copy);
// Host, TODO 1.387: a kBothBlocks boss's act player while its attack lands: 1 our Sora, 2 the copy, 0 not decided here.
int GrabSyncStrikePlayer(std::uintptr_t boss);
// Host, TODO 1.387: a kBothBlocks boss (its act's player is the first presser while both its RCs run).
bool GrabSyncBothBlocks(std::uintptr_t boss);
// Host, TODO 1.387: true when a kBothBlocks boss's clash attack must not hit this Sora (it isn't in the block).
bool GrabSyncSparesSora(std::uintptr_t attack, std::uintptr_t actor);
// Host: a kBothGrabs boss whose player and target stay our Sora now: from its room's start until it lets go of our
// Sora after its first grab (TODO 1.338 step 2; aggro.cpp asks it for both).
// Host, from the hit apply: TODO 1.394's flinch (kind and reaction) for a both-RC boss's plain strike hit, else 0.
std::uint8_t GrabSyncStrikeFlinch(std::uintptr_t victim, std::uintptr_t hit);
void GrabSyncComboPlayer(std::uintptr_t asker, std::uint64_t* answer);  // after a 1/3: his combo's thread (TODO 1.394)
bool GrabSyncHostLeads(std::uintptr_t boss);
// Host: either player's press of a command on `target` that starts a kBothGrabs grab again (Groundshaker's 644):
// our Sora leads again until that grab is let go (reaction_sync.cpp, both press paths).
void GrabSyncLeadAgain(std::uintptr_t target, std::uint32_t command);
// Host: this actor's grab of the friend's copy is on (the grab the friend's game is told of, so its Sora is captured
// by it there), and a script thread of it holds the copy by a hook now. Whatever its team.
bool GrabSyncCopyHookedBy(std::uintptr_t actor);
// Host: this actor's grab of the copy is on and the copy is still held (a hook, a capture with no hook, a parent): the
// same reach as the friend's GrabSyncOurSoraHeldBy, under which its game claims no hit on that actor (TODO 1.244).
bool GrabSyncCopyHeldBy(std::uintptr_t actor);
// Both games: the other player rides a board each game runs for its own player (world_sync.cpp's carriers, TODO
// 1.200): our own board goes on the copy and plays the board's part of the rider's motion; motion < 0 = the ride
// ended, the board is let go. The caller has checked that both are live actors.
void GrabSyncShowRide(std::uintptr_t board, std::uintptr_t rider, int motion);
// Our room changed or reloads: the board whose Hop On zone we turned off is gone; its record is dropped unwritten.
void GrabSyncForgetRide();
// The game's own attach (exe+0x3D9FE0: `actor` rides `parent`'s bone) for an actor another module made and still
// knows to be listed (stand_in.cpp: the bike of the other player's Light Cycle). No guard of its own.
void GrabSyncAttach(std::uintptr_t actor, std::uintptr_t parent, int bone, int flags);
// A thrown weapon (TODO 1.205: Strike Raid's Keyblade, which the form's script takes off the hand and moves itself).
// Doer: is `weapon` off its `holder`? Then out = its place (4 floats) and its facing's sin, ?, cos, angle (4), and
// its motion (the spin it keeps once the script unlinks its motions from the body's, 1/236).
bool GrabSyncWeaponThrown(std::uintptr_t weapon, std::uintptr_t holder, float out[8], std::int32_t* motion = nullptr,
                          bool* euler = nullptr);  // euler: its turn is three angles (game::kFlagTurnEuler)
// Watcher: our copy's weapon goes off the hand to that place and facing; place null = back on the bone it left.
// The caller reads `weapon` from its live `holder` each frame; a weapon something else took off is left alone.
// It plays `motion` there: set again when the copy's own motion change gave it another (its motions stay linked to
// the copy's: the game's unlink, exe+0x3C8F20, walked a list form_look.cpp had already cut, bench 2026-10-22).
void GrabSyncThrownWeapon(std::uintptr_t weapon, std::uintptr_t holder, const float* place, const float* rot,
                          std::int32_t motion = -1, bool euler = false);
// Friend, from the motion set hook: our Sora's sets before its first update out of a grab pose lose their blend (1.195).
void GrabSyncMotionSet(std::uintptr_t actor, int motion, float* blendFrames);
// Friend (TODO 1.82 Part 2): our actor the host's scope view (1/281) runs on now, 0 when none. Only compared.
std::uintptr_t GrabSyncScopeActor();
// The drawn view's eye and look-at place (a script's 1/305 and 1/306), and its mode (1: a shot drives it); false if unread.
bool GrabSyncDrawnView(float* eye, float* look, std::int32_t* mode);
// form_look.cpp's actor free hook: the game frees this actor (ends a scope view on it, friend; forgets it as a scene
// camera's owner, host).
void GrabSyncOnActorFree(std::uintptr_t actor);

// Host: the held copy is placed from the friend's pose, not by the grab: the grab leaves the friend's Sora moving (a die
// or card, a ride it steers; TODO 1.172, 1.359). puppet.cpp then writes the pose's place, its motion stays the grab's.
bool GrabSyncCopyPlacesItself();
// Friend: a jump both make (the host's 'own place' 3, kBothJumps) and our copy of the host's Sora plays a capture now
// (the motion mirror's): that capture moves it, as the host's moves theirs, not the host's pose 3-4 frames late (the
// landing's ~800 units a frame left it off-screen, bench 2026-12-03; TODO 1.171).
bool GrabSyncJumpCaptureMovesCopy(std::uintptr_t copy);
// Friend, world_mirror.cpp: the room's pieces were just put right after a load of ours: our Sora goes where the host's
// script last placed the players in this load of its room (`instance`), if it did (TODO 1.456).
void GrabSyncArenaAgain(std::uint16_t instance);
// Friend, the same jump: the host's last fly (1/58: no gravity or floor) and facing (1/79) on that copy too, as the
// host's Sora has them (without them the copy sank and turned back, bench 2026-12-03). Bits: 1 the fly ran, 2 facing.
int GrabSyncJumpCopyCalls(std::uintptr_t copy);
// Friend: that jump's hold on the copy ended: the ground idle (1/74's body), as the host's Sora gets at its end.
void GrabSyncJumpCopyLanded(std::uintptr_t copy);
// Friend, puppet.cpp's held-step detour, before our Sora's hooked step: on a steered ride, our stick's movement at the
// host's ride speed through the game's own 1/111 body (TODO 1.359).
void GrabSyncRideSteerOurs(std::uintptr_t sora);
// Host, puppet.cpp's held-step detour, after the held copy's hooked step: one ride trace line (its stick speed as our
// update left it, before the friend's steer).
void GrabSyncRideTrace(std::uintptr_t copy, float stickSpeed);
// Host, world_census.cpp, before 1/111 trap_obj_set_movement(actor, vec, speed): a ride steering the held copy by its
// own movement (vec = its +0x10) makes this grab a steered ride; its speed goes to the friend.
void GrabSyncBeforeSetMovement(std::uintptr_t actor, std::uintptr_t vec, float speed);

}  // namespace kh2coop
