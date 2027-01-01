// An enemy's grab of the other player's Sora copy shows on that player's own Sora (TODO 1.62; you, 2026-10-14:
// "When Roxas does the attack on the Host' Sora clone, the animation is done on the real Sora, although the
// reaction command is done on the Client's game"; your pick: the grab on the friend's Sora with the close-up camera
// and flash on the friend's screen, the host's camera stays on the host's Sora).
//
// With one brain only the host's enemies run their scripts. A grab is a few script calls on the grabbed Sora
// (VERIFIED_OFFSETS 'Data Roxas's steal with one brain'): trap_obj_idle, trap_obj_motion_capture (the grabber's
// motion on the Sora), trap_obj_reset_pos / set_dir, trap_obj_hook (a script thread for the Sora), trap_obj_attach,
// trap_obj_camera_start (an in-fight scene with its own camera), func_screen_whiteout / whitein. In the host's game
// the grabbed one is the friend's copy, so the scene took the host's camera and the friend's Sora stayed free.
// The scene camera's target is the copy (Data Roxas's steal) or the grabber itself (the Twin Lords' reaction commands
// 505 / 506, session 36: the friend's Sora was grabbed but the camera moved in the host's game only); both count while
// the grabber holds the copy, and so does that grabber's trap_camera_reset that ends its scene camera.
// Not tied to one boss: any enemy or field object script that makes these calls on the copy.
//   Host:   these calls on the copy run as before (the script reads the copy's state back), and are sent to the
//           friend ("KH2B"), with the grabber as world sync's number. The camera calls and the screen flashes while
//           the copy is grabbed don't run in the host's game: they are the friend's. Each frame's calls go as one
//           message on the reliable channel's grab stream (TODO 6.3): once each, in the host's order (a lost one holds
//           the ones after it until it comes again); the held place (below) goes alone each frame, unreliable.
//   Friend: the same game functions run on our own Sora, with our copy of the grabber (bound to the host's): the
//           grabber's motion (exe+0x3C6CC0 with its motion file, as trap_obj_motion_capture does), place, facing,
//           attach, the scene camera on our Sora, the flash. trap_obj_hook is not sent: its thread is the grabber's
//           script acting for the Sora (in Data Roxas's steal it makes the Sora hit him), and the host's copy already
//           does that, so it would happen twice.
//           Our motion mirror doesn't send these motions back (MotionMirrorMute): the host's copy played our grab motion
//           as a second grab, which ended the grab there after 0.1 s (bench 2026-10-14 01:25:14).
//   Host:   when the copy is free again (no hook, no grab motion, not attached) a 'let go' is sent; the friend's Sora
//           is detached if still attached, and so is our grabber if the attach left it on our Sora (the attach puts
//           its first actor on the second: Data Roxas on Sora; the host's script detaches its own grabber, which isn't
//           a call on the copy, so it isn't sent). The grab motion frees our Sora by itself when it ends (3.3 s for Data
//           Roxas's steal, the reaction command's window: bench 2026-10-14 01:25:53-56.6, as the host's copy).
//           Not after Data Roxas's steal (the friend used 'The End', 672): its grab motion 254 doesn't end by itself
//           (two-PC runs 2026-10-14, with and without a Drive Form: the friend's Sora stayed in it until downed). In
//           the host's game nothing in the game ends it on the copy either: the script lets go (+0xD48 cleared) and
//           our puppet sets the copy's motion again, which ends the grab motion. So at a let go (since session 37 the frame
//           after it, before that half a second later) our Sora, if still in the grab motion, is set idle as trap_obj_idle does and its motion set to idle with the
//           puppet's call (EndStuckGrab).
// Arena changes (TODO 1.81; your two-PC Data Xigbar run 2026-10-16: the host fell out of the arena): a script that
// swaps the room's parts (trap_bg_hide / trap_bg_show) and in the same frame places one Sora (trap_obj_set_pos, the
// game's exe+0x3B64D0) places "the player" only, which with one brain can be either Sora. Xigbar's arena change
// (attack 1447 on the player, the parts swapped, the player and the companions placed in the new arena) placed the
// friend's copy, and the host's Sora stayed over a part that had just gone. Now the other Sora goes to the same
// place too and is set idle as the script does with the player: the host's own Sora in the host's game when the
// copy was placed, and the friend's Sora (sent, "arena place") either way, since the friend's game swaps its parts too.
// Pete's last fight and Data Zexion's book place the player with trap_obj_reset_pos instead (TODO 1.480, F1670). A Sora in
// its own Limit is placed but not set idle: the script doesn't idle the player, and the Limit goes on.
// Held place (TODO 1.89; your pair bench 2026-10-17: Data Xigbar's sniper reaction command played on the friend's
// Sora where it stood, not on his bullet): what moves the held copy in the host's game isn't one of the calls above
// (no place or attach was sent). So while an enemy's grab holds the copy, the host sends where the copy is drawn
// (world matrix row 3) and its facing every frame. With the Sora near the bullet the second 598 can be offered (TODO 1.85).
// Held stream (TODO 1.143 / 1.144; your Dark Thorn, chandelier and Sparkle Ray runs: the friend's held Sora jittered).
// Its own game moved it on its own clock while its grabber (world sync) is drawn ~100 ms behind on the playback clock,
// and a nudge toward the host's place every 2 frames fought that. Now one mover, one clock, as world sync does for
// enemies: each frame, after our Sora's own update, its place and facing become the host copy's at the playback time
// (blended between two samples), by the gap between where each is drawn; not while our Sora is attached (its parent
// draws it). And the host's grab events play at their playback time too, so motions, landings and the place line up
// with the grabber. Its velocity is left to the game (its landing, F411, comes from its own fall).
// The player's die and card (TODO 1.90; your bench 2026-10-17: the friend lost Data Luxord's card game, the host saw
// the copy as a die, the friend's Sora only played the stun before it). Luxord's script turns "the player" into the
// die or card with calls that name no one (VERIFIED_OFFSETS row 'Data Luxord's die'): trap_dice_set_spec (6/28) /
// trap_card_set_spec (6/30), trap_player_capture_form (1/242, a form change of the player in exe+0x2AE9A28 to form 12
// with the die's or card's object), trap_player_dice (6/27) / trap_player_card (6/29, a state of the player in
// exe+0x2A105D0), trap_player_capture_form_end (1/243). Aggro.cpp had made the copy "the player" (exe+0x2A105D0) for
// his script, but the form change still took the host's Sora (exe+0x2AE9A28): the die became the host's player for
// 13 s, while the friend's game got none of it. The form change works only on a game's own player, so:
//   Host:   these calls while the copy is the player (a boss's script run for the copy) don't run in our game: they
//           are sent to the friend ("player call").
//   Friend: the same calls run in our game, on our own Sora (both pointers are ours there); the capture only when the
//           game's own check (trap_player_can_capture_form, 1/355) allows it, else the die or card state after it
//           is left out too.
// The push while held (your report 2026-10-25: in Shan-Yu's clash the friend's Sora 'blinks' to each new place). Each
// press of his reaction command makes his script push the held copy with trap_obj_hitback (1/146: a direction and a
// strength, exe+0x3D4960, VERIFIED_OFFSETS L136), which the friend's Sora never got: it played the push motion in place
// and the held place then moved it at once. Now, only while an enemy holds the copy (other hits have hit sync), the push
// is sent too ("push"), and the friend's game runs the same push on its own Sora, which then slides as the copy does.
// The friend's reaction command's cameras (TODO 1.141; your two-PC Dark Thorn 2026-10-30, F389: its close-ups played in
// the host's game). The grabber's own camera wasn't enough: Dark Thorn watches the chandelier with trap_camera_watch
// (1/207) as it grabs, and the object the friend's command was on (the chandelier, 150) takes the copy from Dark Thorn
// and starts a camera on itself, or (F_BB130, 149) starts it before its own grab. So the camera calls (1/157, 1/219,
// 1/164, 1/207, 1/295) and the flashes (0/31, 0/32) of a script reaction sync gives the friend (it holds the copy, or
// the friend used a command on it last, within 5 s: the offers' rule) are the friend's too, as is a camera watch by
// the grabber holding the copy. "camera watch" is sent with the watched actor; the friend's game watches its own of it
// (the copy = its own Sora) with the game's calls of exe+0x430B80. Volpestyle's mod has the same rule for Axel's.
// The landing a held Sora is given (TODO 1.144; your report 2026-10-31: the friend's Snag lifts the Surveillance Robot
// but Sparkle Ray never comes). The robot's script sets the held Sora's fall and land motions (trap_obj_set_fall_motion
// 1/179 = actor +0x118, trap_obj_set_land_motion 1/180 = +0x11C, motion 254), and motion 254's trigger offers Sparkle
// Ray (28). Only the copy got them, so the friend's Sora landed in its own motion 5 and was never offered 28 (F411).
// Both are sent while an enemy holds the copy, and the friend's game sets the same field on its Sora. So are the leap
// to the robot and the lift (method_obj_jump 1/55, trap_obj_sysjump 1/128, F412) once that enemy has hooked the copy:
// without them the friend's Sora flew its own path, landed ~0.5 s after the copy, and a Sparkle Ray pressed while it
// still fell was cut by its landing (bench 2026-10-31 20:09:35).
// An enemy's camera for the copy before any grab (TODO 1.179; your two-PC Cerberus run 2026-11-10: the host's screen
// showed his grab's first shot). Cerberus flashes (0/32) and starts his scene camera on himself (1/157) before he hooks
// the copy, in one script step (F462, F485). The camera starts inside its call, so it can't be ended after it (a
// camera reset didn't). So an enemy's camera on itself or on nothing (1/157, 1/219; not 1/164, see GrabSyncHolds)
// while its script has the copy as "the player" (aggro's swap) is the friend's at the call, with no grab needed (your
// pick). That enemy's flashes are kept until the frame's end: one just before its camera goes with it, one later in
// its shot goes to the friend a frame late, and any other runs here a frame late.
// The friend's game starts a host's shot only once our copy of its owner stands where the host's did at the call
// (kShotNear): world sync puts it there a frame or two after the shot's event plays, and a shot looks framed from
// where its actors stand at its start (F486; your runs 2026-11-10/11). At most kShotWaitFrames; the events after it
// wait too. A grabber that takes itself off the copy (Cerberus at '20', F489) comes off our Sora then too.
// A shot whose owner attaches itself to the held Sora in the same script step (Data Roxas, Axel, Larxene, Luxord) has
// its step's calls run first instead, then waits for that ride (RideAhead, ShotReady; your pick 2026-12-07).
// An attach with flag bit 0 keeps its rider only while the parent carries (+0x18C bit 15; the game's exe+0x3B4980 drops
// it at once otherwise, F735). The Living Bone sets that bit with its ride motion, which reaches our bound copy a few
// frames after the host's Rodeo attach, so ours was dropped in its first frame and our Sora missed the bounce (TODO
// 1.254); in the host's game a late press attached the copy mid-move, before the ride motion (F738, TODO 1.255). In both
// games such a rider goes on at once and is kept on until its parent carries (HoldOn): waiting to attach instead, the
// friend's Sora fell out of its ride pose in the air (F745).
// A script's place for the held copy (TODO 1.195, F568, F570; your Cerberus bench 2026-11-14: the friend's Sora blinked
// at his throw and stood under him before his bite). Cerberus, the Thresholder, Data Xemnas, the chandelier and the
// Hydra put the copy somewhere (trap_obj_set_pos, 1/148) just before a new grab motion, whose first pose starts there.
// It wasn't sent: our capture was put back on the last held place and the held stream then blended across the jump.
// Now it is ("script place"; one made in the grab's first frame goes ahead of the grab's first call), the friend's game
// runs the same call on its Sora, holds it there until a held place sampled after it is due and follows only those,
// and a capture after it is put back there. One script step's calls run in the same frame, and a held stream doesn't
// start before the grab's calls that wait behind a scene camera. KH2COOP_GRAB_PLACE=0 turns these off (control runs).
// trap_obj_set_pos_trans (1/217: Data Xaldin, the lamp, Final Xemnas's scenes, F503) goes too since TODO 1.171
// (kOpPlaceTrans, in a grab or just before one); benched only in the cylinders' jumps.
// GRAB_SYNC=0 in kh2coop.ini turns it off (both PCs).

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "aggro.hpp"
#include "avatar_link.hpp"
#include "common.hpp"
#include "downed.hpp"
#include "game.hpp"
#include "grab_sync.hpp"
#include "liveness.hpp"
#include "motion_mirror.hpp"
#include "puppet.hpp"
#include "reaction_sync.hpp"
#include "reliable.hpp"
#include "spawn_sync.hpp"
#include "stand_in.hpp"
#include "world_census.hpp"
#include "world_mirror.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uint32_t kMagic = 0x4232484B;  // "KH2B"
constexpr std::uint16_t kVersion = 18;  // v18: held place b = 2, only its motion holds it; v17: held place b = 1 attached, args[0..2] its offset; v16: own place, ride speed, hover; v15: Sora fade; v14: scope begin / end; v13: script place (F568); v12: detach b = 1 (the grabber off the copy), camera v[3] = the owner's facing; v11: calls on the reliable grab stream, no event number; v10: event time, held place every frame with facing; v9: jump, lift; v8: fall / land motion; v7: camera watch; v6: push; v5: player call; v4: held place; v3: arena place; v2: camera b = 2, camera reset
constexpr std::uint32_t kCaptured = 1u << 14;
constexpr std::uintptr_t kFallMotion = 0x118, kLandMotion = 0x11C;  // what 1/179 and 1/180 set (F411)
constexpr std::uintptr_t kJumpStart = 0x3CBB00;   // (actor, float[4] speed): method_obj_jump's jump (1/55, exe+0x42CC80)
constexpr std::uintptr_t kSysJumper = 0xC;        // actor: handle of the object whose vtable +0x20 runs trap_obj_sysjump
// The game functions the script calls use (VERIFIED_OFFSETS lead 'Grab calls').
constexpr std::uintptr_t kStopAction = 0x3BFB70;    // (actor)          trap_obj_idle, first part
constexpr std::uintptr_t kSetAction = 0x3B4DA0;     // (actor, action)  trap_obj_idle(actor) = action 0
constexpr std::uintptr_t kSetPos = 0x3B6100;        // (actor, float[4])
constexpr std::uintptr_t kAttach = 0x3D9FE0;        // (actor, parent, a, b): actor + 0x6A0 = the parent's handle
constexpr std::uintptr_t kDetach = 0x3DA250;        // (actor)
constexpr std::uintptr_t kMoveToSpace = 0x3B9AC0;   // (actor, float, flag): the script gives a float and a flag (low 32 bits)
constexpr std::uintptr_t kCameraStart = 0x3DB2F0;   // (owner, 4-letter name, target or 0)
constexpr std::uintptr_t kShotBase = 0xB64F90;      // research: the running shot's base matrix pointer (L282)
constexpr std::uintptr_t kShotEye = 0x740A88, kShotLook = 0x740A98;  // research: its camera's eye and look-at (L282)
// trap_camera_reset (1/295, no arguments) is run through the game's own trap: exe+0x430B60 = exe+0x165A40(the camera).
// trap_camera_watch (1/207, exe+0x430B80; F390) = these three on a 24-byte target {handle, mode, handle, -1, ...}:
constexpr std::uintptr_t kWatch = 0x176310;         // (target): the camera's mode 3, watching it
// host: the copy free this long = let go. 30 (0.5 s) before session 37: with the friend's own 0.5 s wait after the let
// go, its Sora stood ~1 s in Data Roxas's steal after the host's script had let go (two-PC run 2026-10-16 20:26:48).
// shortcut: "let go" is guessed as the copy free 10 frames (host only); a chain with a longer free gap ends early
// (logged: 'free for N frames, then held again'). Real state: the script's own let go, a 1/214 with no new capture in
// that frame; by the 8.12 audit (its H3) most hooks end with none, so it isn't used. TODO 8.11.
constexpr std::uint64_t kQuietFrames = 10;
constexpr std::uint64_t kMaxFrames = 60 * 30;       // host: a grab this long after its last call is let go anyway
// Friend: a ride speed this old with no end from the host (the link down) stops our steering: twice the longest ride
// thread's timer (Saïx's claymore, 300 frames, L2205). shortcut: a fixed cap, upgrade if a longer steered ride turns up.
constexpr std::uint64_t kRideSpeedMaxFrames = 600;
// Friend: the host's let go (kOpRelease, reliable, after the grab's other calls) ends the held stream; until it comes
// our Sora stays at the newest held place. This silence only ends one whose let go never came (the link down),
// logged. The old 250 ms ended a grab early on a lag spike (TODO 8.11; 6.3).
constexpr std::uint32_t kStreamEndMs = 2000;
constexpr std::uint64_t kMaxWaitFrames = 30;        // friend: an event waits at most this long for its playback time
constexpr std::uint64_t kGrabberWaitFrames = 30;    // ... and for a grabber the host just made (TODO 1.339)
constexpr std::uint64_t kBodyWaitFrames = 60;       // ... and a die's / card's state for its body (TODO 1.506)
constexpr std::uint64_t kRefusedFrames = 120;       // friend: a refused capture's state is left out this long
constexpr float kShotNear = 30.0f;                  // friend: a scene camera waits until its owner is this close
constexpr float kShotTurn = 10.0f;                  // friend: and a rider's Sora is turned this close to the host's copy (deg)
constexpr std::uint64_t kShotWaitFrames = 15;       // ... at most this long after its playback time
constexpr std::uint32_t kCarrying = 1u << 15;       // +0x18C: a parent that keeps a flag-1 rider (F735)
using game::kAttachFlags;
// A flag-1 rider is kept on at most this long for its parent to carry (HoldOn). Rodeo's ride motion comes after the
// Living Bone's current motion, and 202 runs 2 s or more (L1604).
constexpr std::uint64_t kCarryWaitFrames = 180;

enum Op : std::uint8_t {
    kOpIdle = 1, kOpCapture, kOpPos, kOpDir, kOpAttach, kOpDetach, kOpMoveToSpace, kOpCamera, kOpScreen, kOpRelease,
    kOpCameraReset, kOpArenaPlace, kOpHeldPlace, kOpPlayerCall, kOpHitback, kOpWatch, kOpFallMotion,
    kOpLandMotion, kOpJump, kOpSysJump, kOpCameraCancel, kOpScriptPlace, kOpScopeBegin, kOpScopeEnd, kOpSoraFade,
    kOpOwnPlace, kOpRideSpeed, kOpHover, kOpFly, kOpPlaceTrans
};
const char* const kOpNames[] = {"?", "idle", "grab motion", "place", "facing", "attach", "detach", "move to space",
                                "scene camera", "screen", "let go", "camera reset", "arena place", "held place",
                                "player call", "push", "camera watch", "fall motion",
                                "land motion", "jump", "lift", "camera cancel", "script place",
                                "scope begin", "scope end", "Sora fade", "own place", "ride speed", "hover", "fly",
                                "teleport"};

#pragma pack(push, 1)
struct Event {
    std::uint8_t op;
    std::uint16_t netId, instance;  // the grabber (world sync's number on the host), 0 if none
    std::int32_t a, b;              // capture: motion, blend (float bits); attach: its two numbers; move to space:
                                    // float bits, flag;
                                    // push: a = the strength's bits;
                                    // camera: b = 1 with the copy as target, 2 with the grabber, 0 none;
                                    // detach: b = 1 the grabber off the copy, 0 the copy off its parent;
                                    // screen: a = the call (31 / 32); player call: a = table, b = index;
                                    // camera watch: a = 1 the copy, 2 the host's Sora, 0 the actor netId names;
                                    // scope begin: raw = the distance as the script passed it;
                                    // Sora fade: a = 1 the copy, 2 the host's Sora; b = 19 out / 20 in; raw = its time
    float v[4];                     // place, facing, push direction; camera: the owner's drawn place, v[3] its facing
    char name[4];                   // camera
    std::uint64_t raw;              // screen: the script's argument
    std::uint32_t args[7];          // player call: its arguments' low 32 bits (all these calls read)
    std::uint32_t ms;               // the host's clock when it happened (avatar link's, as the playback time)
};
struct Packet {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint8_t count;
};
#pragma pack(pop)
constexpr int kPerPacket = 16;
static_assert(sizeof(Packet) + kPerPacket * sizeof(Event) <= reliable::kMaxPayload, "a full packet must fit one message");

using PFN_Actor = void(__fastcall*)(std::uintptr_t);
using PFN_SetAction = void(__fastcall*)(std::uintptr_t, std::int32_t);
using PFN_Capture = std::int32_t(__fastcall*)(std::uintptr_t, std::uintptr_t, std::int32_t, float);
using PFN_JumpStart = void(__fastcall*)(std::uintptr_t, const float*);
using PFN_MotionStep = void(__fastcall*)(std::uintptr_t, std::int32_t, float, float);
using PFN_SysJump = void(__fastcall*)(std::uintptr_t, std::uintptr_t, std::int32_t);
using PFN_Vec = void(__fastcall*)(std::uintptr_t, float*);
using PFN_Attach = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uintptr_t, std::int32_t, std::int32_t);
using PFN_MoveToSpace = void(__fastcall*)(std::uintptr_t, float, bool);
using PFN_Hitback = void(__fastcall*)(std::uintptr_t, float*, float);
using PFN_Camera = void(__fastcall*)(std::uintptr_t, const char*, std::uintptr_t);
using PFN_Trap = void(__fastcall*)(std::uint64_t* args);
using PFN_WatchSet = void(__fastcall*)(void*, std::uintptr_t, std::int32_t);
using PFN_Ptr = void(__fastcall*)(void*);

bool g_on = false, g_host = false;
std::uint64_t g_frame = 0;

// Host.
Event g_queue[32];  // this frame's calls, sent at its end (SendQueued)
int g_queueCount = 0;
bool g_grab = false;           // the copy is grabbed (since its first grab call)
std::uintptr_t g_grabber = 0;
live::Held g_grabberHeld;  // g_grabber, taken at the grab's start: read (Trace) or passed on (the let go) only while live::Same
std::uint64_t g_grabFrame = 0, g_lastOpFrame = 0, g_freeSince = 0;
std::uint32_t g_sent = 0, g_heldBack = 0, g_grabs = 0;
// A capture that leaves its player moving is placed by that player's own game (your rule 2026-12-01, DECISIONS; TODO
// 1.172, 1.359): Luxord's die or card (a capture form), or a ride its rider steers (1/111 on the held copy: the claymore,
// F782, F785). Host: no held places then, the copy follows the friend's pose (puppet.cpp); on a ride the ride's speed
// (its 1/111's) goes to the friend when it starts, changes or ends. Friend: our Sora isn't held to the host's copy; on a
// ride our own game moves it with the game's own movement at that speed (GrabSyncRideSteerOurs; your pick 2026-12-02).
std::uint32_t g_peerInGrab = 0;  // host: frames the friend's Sora was seen in the copy's grab motion since its last capture
int g_ownPlace = 0;              // host: 0 we place the copy, 1 a capture form, 2 a steered ride, 3 a jump follow
bool g_rideSteered = false;      // host: this grab's script steers the copy (1/111 on it)
float g_rideSpeedSeen = 0.0f;    // host: the last 1/111 speed on the copy, and the one the friend has
float g_rideSpeedSent = 0.0f;
std::uintptr_t g_rideThread = 0;  // host: the copy's +0xD48 at that 1/111 (compared only): a new one ends the ride
std::uint32_t g_rideSpeeds = 0;  // host: speeds sent this session
std::uint32_t g_rideTraces = 0, g_rideTracesAll = 0;  // ride trace lines this ride, this session (RideTrace)
std::uint64_t g_setMovementFrame = 0;  // host: the frame of the last 1/111 on the copy (the ride trace)
// Host: the last 1/73 trap_obj_hover on the copy (the claymore's, just before its capture, L2204): sent with a ride's
// 'own place', so the friend's Sora rides in the same move mode. Kept until it is sent or the let go.
float g_hoverVec[4] = {}, g_hoverFactor = 0.0f;
std::uint64_t g_hoverFrame = 0;
int g_ownPlaceOurs = 0;          // friend: as g_ownPlace, for our Sora, from the host's 'own place'
std::uint64_t g_ownPlaceOursFrame = 0;  // friend: the frame it came
constexpr std::uint64_t kJumpMaxFrames = 1800;  // 30 s: a jump both make that long lost its end (both games)
float g_rideSpeed = 0.0f;        // friend: the host's ride speed (0 = none), and our frame when it came
std::uint64_t g_rideSpeedFrame = 0;
std::uintptr_t g_cameraBy = 0;  // the grabber whose scene camera went to the friend, until its camera reset

// EXCEPTION TABLE of this mechanism (the gates: memory 'exceptions-to-general-rules'; DECISIONS, Bosses). The general
// rule gives an enemy's own scene camera to one game, that of the Sora its script aims at: right for a grab, wrong
// for a camera that shows both players something. A row here runs that camera in both games, and its reset too; a row
// with no name, every scene camera of that owner, and its own resets and cancels always run in the host's game too.
// Nothing else may name a boss for this: add a row, with why the rule fails there and its TODO number. At 5 rows,
// stop and rethink the rule.
struct BothCamera {
    const char* model;  // the camera's owner, by the start of its model name (RowIsFor)
    const char* name;   // the camera's name, as the script passes it; nullptr = all of that owner's scene cameras
};
constexpr BothCamera kBothCameras[] = {
    {"N_EX760_BTL", "20"},  // Pete's scenery change, Timeless River's last fight: an arena change, no grab (TODO 1.215)
    // Luxord's arena change, story and Data ('re_b_ex150-00', 1/164, F970, F1050): it comes with his grab of the nearer
    // Sora, but it shows both players his last phase, and his script waits for that scene in the host's game (F975,
    // TODO 1.317, 1.356).
    {"B_EX150", "00"},
    // Xigbar's sniper phase, story and Data ('00' 1/164, '10' and '20' 1/157, F1050; your pick 2026-11-29: both players
    // see it). Sent to the friend only, '00' and '10' left the host's control off and his grab of the copy stalled
    // (F1004, F1006, TODO 1.82, 1.326, 1.356).
    {"B_EX140", nullptr},
};
std::uintptr_t g_bothBy = 0;  // the owner whose camera of that table runs in both games, until its camera reset
// An enemy's flash while its script has the copy as the player, kept until the frame's end: it goes to the friend with
// that enemy's camera if one follows in the same frame (Cerberus flashes, then starts its camera, F462), or a frame
// late if its camera already went there, else it runs here a frame late (ReleaseFlashes). `by` is only compared.
struct ParkedFlash {
    std::uintptr_t by;
    std::uint64_t raw;
    std::int32_t index;  // 31 / 32
    std::uint32_t ms;    // when it was parked: a whiteout kept over a co-op pause is dropped, not run late
    const char* model;   // its name then (the exe's object table), for the log
};
ParkedFlash g_flashes[4];
int g_flashCount = 0;
std::uint32_t g_ownPlayerCameras = 0;  // enemy self-cameras left in our game: their player was our Sora
std::uintptr_t g_launchBy = 0;         // the field object that last launched the copy (TODO 1.193), and when
std::uint64_t g_launchFrame = 0;
std::uint32_t g_launchLogs = 0;
// A script's place for the copy in a frame before its grab holds it (F568: Cerberus at pc 7401, the Thresholder at
// 3980): it goes just ahead of that frame's next grab call on the copy, or nowhere (ScriptPlace).
Event g_parkedPlace{};
std::uintptr_t g_parkedPlaceBy = 0;  // its script's actor, this frame only, for the log
std::uint32_t g_parkedPlaceMs = 0;   // our clock then: it goes only with a call of the same script step (kStepMs)
bool g_placeParked = false;
// Its turn of the copy in the same frame (1/1 trap_obj_set_rot: Genie Jafar's Roll Up between its place and its capture,
// the Thresholder, F_TR030): sent as a facing call, parked and sent as the place is, after it (TODO 1.367, part A).
Event g_parkedDir{};
std::uint32_t g_parkedDirMs = 0;
bool g_dirParked = false;
std::uint32_t g_scriptPlaces = 0;
bool g_placeSync = true;  // KH2COOP_GRAB_PLACE (both games): the script's place, one step's calls, the start's order

// Friend.
struct Inbound {
    Event e;
    std::uint64_t frame;  // ours, when it came
    std::uint64_t due;    // ours, when a scene camera (ShotReady) or a call for its grabber first waited, 0 before
    std::uint64_t rode;   // a scene camera: ours, when its step ran ahead of it up to its last attach (RideAhead), 0 none
};
// All that can come in one frame: the sender keeps at most kWindow messages unconfirmed. At 64 a burst after a stall was cut,
// the let go with it (TODO 1.472).
constexpr int kInboxSize = reliable::kWindow * kPerPacket;
Inbound g_inbox[kInboxSize];
int g_inboxCount = 0;
struct HeldPlace {  // the host's held copy at a moment of its clock
    std::uint32_t ms;
    float pos[3], angle;
    bool attached;     // the copy had a parent: offset is its place there, the offset from that parent (F1392)
    bool motionOnly;   // the script's hook is over, only the grab's last motion plays: the player may break it off
    float offset[3];
};
// Friend (TODO 1.418): the host's clock of the attach our Sora last got from the host (0 = none or a follower's own side
// offset), the parent handle it gave and that parent's object row: the host's offsets are written only while our Sora
// still holds that handle and the actor there has that row (the same attach; a freed handle reused fails the row).
std::uint32_t g_attachMs = 0, g_attachParent = 0;
std::uintptr_t g_attachRow = 0;
bool g_heldOffset = true;  // KH2COOP_HELD_OFFSET
int g_testShotWait = 0;     // KH2COOP_TEST_SHOT_WAIT (test only)
int g_testOffCarpet = 0;    // KH2COOP_TEST_COPY_OFF_CARPET=n: the copy put in action n at the friend's RC (-n: the old way after it)
HeldPlace g_places[16];  // oldest first
int g_placeCount = 0;
std::uint32_t g_letGoMs = 0;  // the host's clock at its last let go
std::uint64_t g_letGoFrame = 0;  // host: our frame at our last let go (GrabSyncAfterEventAsk)
// The host's clock at its script's last place or teleport for the held copy (kOpScriptPlace, kOpPlaceTrans; 0 = none):
// the held places sampled up to it are of the place before, so FollowHeldStream holds ours there until a later one is
// due (F568).
std::uint32_t g_cutMs = 0;
float g_cutPos[3] = {};    // and where it put our Sora
std::uint32_t g_callsWaitMs = 0;  // this frame: the host's clock of a grab call held back behind a scene camera
constexpr std::uint32_t kStepMs = 4;  // calls this close on the host's clock are one script step (frames are ~16)
struct StreamStats {
    std::uint32_t writes, attached, waiting, placed;  // placed: frames held at a script's place (g_cutMs)
    std::uint32_t offsets;   // frames our attached Sora's offset was set to the host copy's (TODO 1.418)
    std::uint32_t usedMs;    // the newest held place our last write used (the host's clock)
    float sum, max;  // how far our own update had moved our Sora from the host's (the correction)
    float turnSum, turnMax;  // and turned it (degrees)
    float wrote[3];          // the place we wrote last frame (the held trace: what the game's own update did since)
    float wroteAngle;        // and the facing
    bool based;              // wrote holds the place a capture was put back to (the first write's base)
    bool rebase;             // our Sora was attached since our last write: wrote is stale (TODO 1.347)
    // TODO 1.367: a capture after a script place kept its own anchor in this grab (our update puts our Sora there, as
    // the host's copy, F1129): wrote is taken from the place after that update, and 1.321's base rule stands aside
    bool anchored;
    std::uint64_t anchorFrame;  // our frame of that capture: no write in it (a due sample would blend off the anchor)
    std::uint32_t anchorCutMs;  // the cut it was for
    // Our Sora drawn against the host's copy at the held stream's last write (ShotReady's rider rule, TODO 1.375)
    float drawnGap, drawnTurn;  // the gap, and the facing's (degrees)
    std::uint64_t drawnFrame;   // ours, of that write
};
// shortcut: a held stream's first kBlendFrames writes slide our Sora to the host copy's place (1/6, 2/6 ... of the
// gap) instead of one step (TODO 1.195, your pick 2026-11-13); for 0.1 s it is drawn up to that gap off the host's
// path. Upgrade if a grab's first moves need it on the host's path at once.
constexpr std::uint32_t kBlendFrames = 6;
int g_heldTrace = 1;  // KH2COOP_HELD_TRACE: frames of each held stream logged one by one (TODO 1.162's jitter)
StreamStats g_stream = {};
std::uint32_t g_run = 0, g_skipped = 0;
std::uint64_t g_checkFrame = 0;  // our Sora's state is checked a moment after a let go (EndStuckGrab)
std::uint64_t g_releaseFrame = 0, g_captureFrame = 0;  // the last let go, the last grab motion run on our Sora
std::uint32_t g_captureMs = 0;  // friend: that grab motion's time on the host's clock, 0 = it didn't take our Sora
bool g_leftGrab = false;        // friend: our own game left the grab's last motion, before the host's let go
// Seen this long in a grab's motion before leaving it counts, in both games: a Sora that falls out of a capture at once
// (Storm Rider's 252, F745), or a pose still from the capture before, left nothing.
constexpr std::uint32_t kInGrabFrames = 20;
std::uint32_t g_inGrabFrames = 0;  // friend: our Sora's in the last capture's motion
std::uint16_t g_capturedNet = 0, g_capturedInstance = 0;  // the host's enemy behind that grab motion (net id, instance)
// The motion file (actor+0x2B8) and motion that grab motion put on our Sora: only compared with it, never read through.
std::uintptr_t g_captureBank = 0;
std::int32_t g_captureMotion = -1;
std::uint64_t g_jumpFrame = 0;  // the last host jump (1/55) run on our Sora, and its motion
std::int32_t g_jumpMotion = -1;
int g_freeStep = 0;  // what EndStuckGrab did after the last let go: 0 nothing, 1 set idle
struct AttachedGrabber {  // our grabber the host's attach put on our Sora (world sync's number on the host)
    std::uint16_t netId, instance;
};
AttachedGrabber g_attached[4] = {};
std::uint64_t g_captureRefused = 0;  // the frame our game refused the host's capture (its die / card state left out)
bool g_fadeBack = false;             // ... and our Sora, faded out by the script before it, isn't back yet (TODO 1.506)
struct {  // the last capture run here (TODO 1.506)
    std::uint32_t obj;    // the body it makes, 0 none
    std::uintptr_t from;  // our body then, if already that object (a new die from a die), only compared: the game makes
                          // the new body before it frees the old one (exe+0x40D000)
    std::uint64_t frame;
    bool waited;
} g_playerBody {};

std::uint32_t g_logs = 0, g_room = 0;
std::uint64_t g_statsFrame = 0;

// Who each enemy last grabbed with a hook (host; you, 2026-10-14: Data Roxas's extra Keyblades "stay with the player he
// stole from"): the objects it made follow that player (aggro.cpp) instead of its current target. Only grabs where the
// grabbed Sora is hooked (+0xD48) count, so the steal does and Roxas's motion-256 throw (no hook) doesn't. Cleared at
// each room change or reload (ClearVictimsOnRoomChange).
struct Victim {
    std::uintptr_t grabber;
    bool copy;
};
Victim g_victims[8];
int g_victimNext = 0;
// Who last put our Sora [0] / the copy [1] in a capture motion (trap_obj_motion_capture): a hook may end while that
// capture still plays (Data Luxord's card penalty, capture 254 after his hook thread; F749). Cleared with the victims.
std::uintptr_t g_capturedBy[2] = {};
std::uint64_t g_heldByCaptureLog = 0;  // tick of the last 'by its capture' line: one a second (aggro asks each frame)
// The script actor whose func_obj_control_off (1/42) turned our control off, until its own control_on (1/43) or a room
// change: Data Luxord's die keeps it off ~0.6 s after our Sora left the player slot (F752); a hit then cut his
// control_on and left it off (F753). Your pick 2026-11-19 'control-off window'.
std::uintptr_t g_controlOffBy = 0;
std::uint64_t g_controlOffTick = 0, g_heldByControlLog = 0;
// The live check on that latch: func_obj_control_off(0) leaves the frozen groups at 1 (F754; an event's control_off
// sets bits 0 and 1, L1554); the hold lasts only while one of them is set, and the latch ends once neither is, 100 ms
// after the call (another script's control_on, a Retry of the same room).
bool ControlStillOff() {
    std::uint32_t frozen = 0;
    if (!ReadAny(ExeBase() + game::kFrozenGroups, &frozen)) return false;
    if (frozen & 3) return true;
    if (g_controlOffBy && GetTickCount64() - g_controlOffTick > 100) {
        Log("grab sync: the script control-off is over (frozen groups %X): no hold by it now", frozen);
        g_controlOffBy = 0;
    }
    return false;
}
std::uint32_t g_victimRoom = 0, g_victimEpoch = 0, g_victimDropLogs = 0;

// Research (KH2COOP_GRAB_TRACE=1): you, 2026-10-14: "if the Host isn't looking at Roxas while it does the attack on
// the Host' Sora clone, Roxas' animation glitches. Only if I aim the camera at there it recovers". Every 6 frames of
// a grab the grabber's and the copy's motion, its clock (+0x19C, what trap_obj_motion_get_time reads), the motion
// triggers (+0x2AD, trap_obj_motion_check_trigger) and where each is drawn (world matrix +0x40 row 3) next to its
// place (+0x640 +0x30): does the game stop moving them on while the host's camera looks away?
bool g_trace = false;
// Test (KH2COOP_GRAB_HOLD_CAMERA=0): the grab's scene camera and flashes also run in the host's game.
bool g_holdCamera = true;
bool g_oldArena = false;  // bench only, KH2COOP_TEST_OLD_ARENA=1: the rules before TODO 1.480 and 1.481
// Friend: an enemy the host runs grabs no Sora with its own script here (RefuseOwnGrab); KH2COOP_SCRIPT_GRAB_GUARD=0: off.
bool g_scriptGrabGuard = true;
bool g_scriptGrabEnd = true;  // KH2COOP_SCRIPT_GRAB_END: a refused grab's one-shot script run ends there (TODO 1.197)
bool g_blockMiss = false;  // KH2COOP_TEST_BLOCK_FOLLOW_MISS=1: no touch counts (the script's own choice: the forced run)
bool g_flagMiss = false;   // KH2COOP_TEST_STRIKE_FLAG_MISS=1: the row's flag reads as unreadable (the plain hit's forced run)
std::uint32_t g_scriptGrabsRefused = 0, g_scriptRunsEnded = 0, g_scriptRunsKept = 0;
std::uint32_t g_traceLines = 0;

// A script's actor argument as these calls read it: a handle to an object whose +4 is the actor's handle.
std::uintptr_t ActorArg(std::uint64_t arg) {
    __try {
        std::uintptr_t x = DecodeHandle(static_cast<std::uint32_t>(arg));
        return x ? DecodeHandle(ReadAt<std::uint32_t>(x + 4)) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

const char* Model(std::uintptr_t a) {
    std::uintptr_t row = 0;  // ReadAny, not a try block: clr.dll's handler can die on the fault first (F335, TODO 1.414)
    return a && ReadAny(a + game::kObjRow, &row) && row > ExeBase() && row < ExeBase() + 0x3000000
               ? reinterpret_cast<const char*>(row + 8) : "?";
}

// A row names the story boss; its Data version (the same name + "_LV99") runs the same cameras (TODO 1.356).
bool RowIsFor(const BothCamera& row, std::uintptr_t by) {
    return !std::strncmp(Model(by), row.model, std::strlen(row.model));
}

// True if the owner has a kBothCameras row with no name: all its cameras, resets and cancels run in the host's game too.
bool OwnsEveryCamera(std::uintptr_t by) {
    for (const BothCamera& row : kBothCameras)
        if (!row.name && RowIsFor(row, by)) return true;
    return false;
}

bool Logs() {
    std::uint32_t room = ReadAt<std::uint16_t>(ExeBase() + game::kNow) | 0x10000;
    if (room != g_room) {
        g_room = room;
        g_logs = 0;
    }
    return g_logs++ < 80;
}

bool StillGrabbed(std::uintptr_t a) {
    __try {
        return ReadAt<std::uintptr_t>(a + game::kActorHook) || (ReadAt<std::uint32_t>(a + game::kActorMotionFlags) & kCaptured) ||
               DecodeHandle(ReadAt<std::uint32_t>(a + game::kActorParent));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Host: an enemy holds the friend's copy. The capture bit alone isn't one while the copy plays the friend's own Limit, whose
// motions have it too (F1674): the friend's Sora stood stuck after its Trinity, held by a grab that never was (TODO 1.481).
bool CopyGrabbed(std::uintptr_t copy) {
    if (!StillGrabbed(copy)) return false;
    std::uintptr_t hook = 0;
    std::uint32_t parent = 0;
    return (ReadAny(copy + game::kActorHook, &hook) && hook) || (ReadAny(copy + game::kActorParent, &parent) && DecodeHandle(parent)) ||
           g_oldArena || !MotionMirrorInLimit(copy);
}

bool Queue(Event e) {
    if (g_queueCount == 32) {
        Log("grab sync: more than 32 calls on the copy in one frame: its %s not sent", kOpNames[e.op]);
        return false;
    }
    e.ms = AvatarLinkNowMs();
    g_queue[g_queueCount++] = e;
    ++g_sent;
    g_lastOpFrame = g_frame;
    return true;
}

void TraceOne(char* out, std::size_t size, std::uintptr_t a) {
    const float* m = reinterpret_cast<const float*>(a + 0x40);
    const float* p = reinterpret_cast<const float*>(a + 0x640 + 0x30);
    std::snprintf(out, size,
                  "motion %d clock %.1f triggers 0x%02X drawn (%.0f, %.0f, %.0f) place (%.0f, %.0f, %.0f)"
                  " facing %.0f deg",
                  ReadAt<std::int32_t>(a + 0x180), ReadAt<float>(a + 0x19C), ReadAt<std::uint8_t>(a + 0x2AD), m[12], m[13],
                  m[14], p[0], p[1], p[2], p[7] * 57.29578f);  // +0x640 +0x4C: the facing, radians
}

void Trace(std::uintptr_t copy) {
    if (!g_trace || (g_frame - g_grabFrame) % 6 || g_traceLines >= 600) return;
    char by[160] = "-", us[160] = "-";
    __try {
        if (g_grabber && live::Same(g_grabberHeld)) TraceOne(by, sizeof(by), g_grabber);
        if (copy) TraceOne(us, sizeof(us), copy);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    ++g_traceLines;
    Log("grab trace: frame %llu of grab #%u | %s: %s | copy: %s", static_cast<unsigned long long>(g_frame - g_grabFrame),
        g_grabs, Model(g_grabber), by, us);
}

// events: reliable, in order (grab stream); else one held place, unreliable.
void SendEvents(const Event* e, int n, bool reliable) {
    char buf[sizeof(Packet) + kPerPacket * sizeof(Event)];
    Packet p{kMagic, kVersion, AvatarLinkBuild(), static_cast<std::uint8_t>(n)};
    std::memcpy(buf, &p, sizeof(p));
    std::memcpy(buf + sizeof(Packet), e, n * sizeof(Event));
    int len = static_cast<int>(sizeof(Packet) + n * sizeof(Event));
    if (!reliable) return AvatarLinkSendRaw(buf, len);
    // Lost, each of these left the friend's Sora held, a die or a card, in Data Xigbar's scope, or where the arena's floor
    // is gone (TODO 1.456).
    bool must = false;
    for (int i = 0; i < n; ++i)
        must |= e[i].op == kOpRelease || e[i].op == kOpArenaPlace || e[i].op == kOpScopeEnd || (e[i].op == kOpPlayerCall && e[i].a == 1 && e[i].b == 243);
    AvatarLinkSendReliable(buf, len, must ? kMustArrive : 0, kStreamGrab);
}

// Host: each queued scene camera gets its owner's place at the end of our frame (args[0..2] its bits, args[3] = 1) for
// the friend's wait (ShotReady): a script can move the owner right after its camera call, in the same frame (Groundshaker
// to its rush's start, F1036), and the friend's copy shows that place: its camera waited 15 frames (TODO 1.346).
// Not an attached owner's: its place is its offset on its parent, (0, 0, 0) on Data Roxas riding a Sora, which let
// the friend's shot start with its Roxas 987 off (TODO 1.375).
void StampCameraOwners() {
    for (int i = 0; i < g_queueCount; ++i) {
        Event& e = g_queue[i];
        const std::uintptr_t owner = e.op == kOpCamera && e.netId ? WorldSyncHostActor(e.netId, e.instance) : 0;
        float at[3];
        std::uint32_t parent = 0;
        if (owner && ReadAny(owner + game::kActorParent, &parent) && !DecodeHandle(parent) &&
            ReadAny(owner + game::kActorPlace, &at[0]) && ReadAny(owner + game::kActorPlace + 4, &at[1]) &&
            ReadAny(owner + game::kActorPlace + 8, &at[2])) {
            std::memcpy(e.args, at, sizeof(at));
            e.args[3] = 1;
        }
    }
}

void SendQueued() {
    StampCameraOwners();
    for (int i = 0; i < g_queueCount; i += kPerPacket) SendEvents(g_queue + i, (std::min)(kPerPacket, g_queueCount - i), true);
    g_queueCount = 0;
}

bool ReadVec(std::uint64_t arg, float* v) {
    __try {
        std::uintptr_t p = DecodeHandle(static_cast<std::uint32_t>(arg));
        if (!p) return false;
        std::memcpy(v, reinterpret_cast<const void*>(p), 16);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadName(std::uint64_t arg, char* name) {
    __try {
        std::uintptr_t p = DecodeHandle(static_cast<std::uint32_t>(arg));
        if (!p) return false;
        for (int i = 0; i < 4; ++i) {
            if (!ReadAny(p + i, &name[i])) return false;
            if (!name[i]) break;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The script whose func_screen_whiteout ran in our game with no whitein of its here since: our screen is white
// until that whitein runs here too. An address that is only compared, never read (TODO 1.229: Vexen's grab of the
// copy whited the host's screen out a frame before the grab was known, and its whitein went to the friend alone).
std::uintptr_t g_ourWhiteBy = 0;

// A flash (0/31 whiteout, 0/32 whitein) by `by` runs in our game.
void NoteOurFlash(std::uintptr_t by, std::int32_t index) {
    if (index == 31) g_ourWhiteBy = by;
    else if (by == g_ourWhiteBy) g_ourWhiteBy = 0;
}

// A flash about to be kept out of our game is the whitein of a whiteout that ran here: it has to run here too.
bool OurWhitein(std::uintptr_t by, std::int32_t index) { return index == 32 && by && by == g_ourWhiteBy; }

void QueueFlash(std::int32_t index, std::uint64_t raw) {
    Event e{};
    e.op = kOpScreen;
    e.a = index;
    e.raw = raw;
    Queue(e);
}

void RunFlash(const ParkedFlash& f) {
    NoteOurFlash(f.by, f.index);
    if (const auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(0, f.index))) {
        std::uint64_t args[16] = {f.raw};
        fn(args);
    }
}

// The flashes `by` made this frame go to the friend with its camera, and don't run here (but see OurWhitein).
void SendParkedFlashes(std::uintptr_t by) {
    int kept = 0;
    for (int i = 0; i < g_flashCount; ++i) {
        if (g_flashes[i].by != by) {
            g_flashes[kept++] = g_flashes[i];
            continue;
        }
        QueueFlash(g_flashes[i].index, g_flashes[i].raw);
        const bool here = OurWhitein(by, g_flashes[i].index);
        if (here) RunFlash(g_flashes[i]);
        else ++g_heldBack;
        if (Logs())
            Log("grab sync: %s's %s before its camera sent to the friend with it (%s)", Model(by),
                WorldCensusTrapName(0, g_flashes[i].index),
                here ? "run in our game too: its whiteout ran here" : "not run in our game");
    }
    g_flashCount = kept;
}

// The flashes `by` made this frame run in our game now: its camera runs here too (Data Luxord's 1/164, F488), so
// they are ours, before it, even if a grab follows in the frame.
void RunParkedFlashes(std::uintptr_t by) {
    int kept = 0;
    for (int i = 0; i < g_flashCount; ++i) {
        if (g_flashes[i].by == by) RunFlash(g_flashes[i]);
        else g_flashes[kept++] = g_flashes[i];
    }
    g_flashCount = kept;
}

// Each frame's start: the flashes no camera took. One by the enemy whose camera went to the friend (and none of its
// cameras ran here since) is the friend's too, a frame late: a whiteout / whitein later in its shot. The others run
// in our game after all, a frame late. A whiteout kept over a co-op pause is dropped; a whitein never is (one
// dropped after its whiteout ran would leave the screen white).
void ReleaseFlashes() {
    int n = g_flashCount;
    g_flashCount = 0;  // first: a flash that faults is not run again every frame
    std::uint32_t now = AvatarLinkNowMs();
    for (int i = 0; i < n; ++i) {
        const ParkedFlash& f = g_flashes[i];
        if (f.index == 31 && now - f.ms > 1000) continue;
        if (f.by == g_cameraBy) {
            QueueFlash(f.index, f.raw);
            const bool here = OurWhitein(f.by, f.index);
            if (here) RunFlash(f);
            else ++g_heldBack;
            if (Logs())
                Log("grab sync: %s's %s during its camera sent to the friend (%s)", f.model,
                    WorldCensusTrapName(0, f.index),
                    here ? "run in our game too: its whiteout ran here" : "not run in our game");
        } else {
            RunFlash(f);
        }
    }
}

// A script's fall / land motion calls on the copy in the frame of its grab, before the grab was known: Vexen's
// freeze sets them one step before its capture (F677), and unsent the friend's held Sora landed out of its grab
// motion and ran about (TODO 1.230). Kept for the frame and sent with the grab. `by` is only compared.
struct EarlyMotion {
    std::uintptr_t by;
    std::uint64_t frame;
    std::uint8_t op;
    std::int32_t motion;  // fly: its factor's bits
    float v[4];           // fly: its vector
};
EarlyMotion g_early[4];
int g_earlyCount = 0;

void NoteEarlyMotion(std::uintptr_t by, std::uint8_t op, std::int32_t motion, const float* v = nullptr) {
    if (g_earlyCount && g_early[0].frame != g_frame) g_earlyCount = 0;
    if (g_earlyCount >= 4) return;
    g_early[g_earlyCount] = {by, g_frame, op, motion, {}};
    if (v) std::memcpy(g_early[g_earlyCount].v, v, sizeof(g_early[0].v));
    ++g_earlyCount;
}

// World sync's number for an actor a grab names, given now if it has none yet: Groundshaker's script makes its path
// helper and puts our Sora on it in one step (F1034), before the helper's first update numbers it, so the attach went
// out naming 'host#0' and the friend's game could never run it (TODO 1.339). Only what world sync tracks anyway
// (enemies, field objects, NPCs): a party member never becomes one of its enemies.
std::uint16_t NetIdNow(std::uintptr_t actor, std::uint16_t* instance) {
    const std::uint16_t id = WorldSyncNetIdOf(actor, instance);
    if (id || !actor || !WorldSyncShared(actor)) return id;
    const std::uint16_t now = WorldSyncTrackNow(actor);
    static std::uint32_t logs = 0;
    if (now && logs++ < 20) Log("grab sync: %s had no number yet: #%u given now, for the friend's game", Model(actor), now);
    return now;
}

void SendEarlyMotions(std::uintptr_t by) {
    for (int i = 0; i < g_earlyCount; ++i) {
        const EarlyMotion& m = g_early[i];
        if (m.by != by || m.frame != g_frame) continue;
        Event e{};
        std::uint16_t instance = 0;
        e.netId = NetIdNow(by, &instance);
        e.instance = instance;
        e.op = m.op;
        e.a = m.motion;
        std::memcpy(e.v, m.v, sizeof(e.v));
        Queue(e);
        if (Logs())
            Log("grab sync: %s's %s %d just before its grab sent to the friend with it", Model(by), kOpNames[m.op],
                m.motion);
    }
    g_earlyCount = 0;
}

void StartGrab(std::uintptr_t by) {
    if (g_grab) return;
    g_grab = true;
    g_peerInGrab = 0;
    g_grabber = by;
    g_grabberHeld = live::TakeActor(by);
    g_grabFrame = g_frame;
    g_freeSince = 0;
    ++g_grabs;  // b41467a dropped it (the log's #n stayed 0)
    g_ownPlace = 0, g_rideSteered = false;
    g_rideSpeedSeen = g_rideSpeedSent = 0.0f, g_rideThread = 0, g_rideTraces = 0;
    if (Logs())
        Log("grab sync: %s grabs the friend's Sora copy (#%u): the grab goes to the friend's game, its camera and "
            "flashes stay out of ours", Model(by), g_grabs);
    AggroBossActedOn(by, true, "grabbed");
    SendParkedFlashes(by);  // a flash just before the grab, in its frame, is the grab's
    SendEarlyMotions(by);   // and so are its fall / land motions on the copy
}

// Host: the script of `by` is the friend's now (it holds the copy, or the friend used a command on it last).
bool FriendsScript(std::uintptr_t by) { return by && ReactionSyncPlayerOf(by) == 2; }

// Host: `by` is an enemy, a field object or an NPC (the scripts whose calls on the copy go to the friend).
bool EnemysScript(std::uintptr_t by) {
    std::uint32_t team = 0;
    __try {
        team = by ? ReadAt<std::uint32_t>(by + game::kActorTeam) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return team == 2 || team == 3 || WorldSyncIsNpc(by);
}

// A room change or a reload of the same room: the actors kept below may be freed, or remade at their addresses (F1154).
// The load epoch catches the reload; the map id stays beside it because this runs from hooks too, and the epoch moves
// only at the next frame's start.
void ClearVictimsOnRoomChange() {
    const std::uint32_t room = ReadAt<std::uint16_t>(ExeBase() + game::kNow) | 0x10000, epoch = live::RoomEpoch();
    if (room == g_victimRoom && epoch == g_victimEpoch) return;
    int held = (g_capturedBy[0] != 0) + (g_capturedBy[1] != 0) + (g_controlOffBy != 0) + (g_ourWhiteBy != 0);
    for (const Victim& v : g_victims) held += v.grabber != 0;
    if (held && g_victimDropLogs++ < 20)
        Log("grab sync: %s (%02X/%02X, load epoch %u): %d grab records dropped", room == g_victimRoom ? "the room reloaded"
            : "the room changed", room & 0xFF, room >> 8 & 0xFF, epoch, held);
    g_victimRoom = room;
    g_victimEpoch = epoch;
    std::memset(g_victims, 0, sizeof(g_victims));
    g_capturedBy[0] = g_capturedBy[1] = 0;
    g_controlOffBy = 0;
    g_ourWhiteBy = 0;  // a room's load ends its fades
}

// trap_obj_motion_capture(grabber, actor, ...) on our Sora or the copy while that one is hooked, or
// trap_obj_hook(actor, ...) by the grabber's script on one of them (hooking: true, the hook isn't set yet).
void NoteVictim(std::uintptr_t grabber, std::uintptr_t actor, bool hooking = false) {
    std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead), copy = PuppetCloneActor();
    if (!grabber || !actor || (actor != sora && actor != copy)) return;
    ClearVictimsOnRoomChange();
    if (!hooking) g_capturedBy[actor == copy] = grabber;  // any capturer (a Limit partner too): ends a boss's capture hold
    __try {
        // Enemies and NPCs (TODO 1.163: BC's wardrobe N_BB080_BTL, team 1, held the friend's copy unseen there)
        if ((ReadAt<std::uint32_t>(grabber + game::kActorTeam) != 2 && !WorldSyncIsNpc(grabber)) ||
            (!hooking && !ReadAt<std::uintptr_t>(actor + game::kActorHook)))
            return;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    bool onCopy = actor == copy;
    Victim* v = nullptr;
    for (Victim& x : g_victims)
        if (x.grabber == grabber) v = &x;
    if (v && v->copy == onCopy) return;
    if (!v) v = &g_victims[g_victimNext++ % 8];
    *v = {grabber, onCopy};
    Log("grab sync: %s hooked %s: the objects it made follow that player now", Model(grabber),
        onCopy ? "the friend's copy" : "our Sora");
}

// Friend, the frame after a let go (and again half a second after the step): our Sora still in the grab motion (+0x18C bit 14,
// what trap_obj_motion_is_capture reads) though the host's copy is free, with no new grab since, is freed with the
// game's own calls: idle (trap_obj_idle: exe+0x3BFB70, exe+0x3B4DA0(actor, 0)) and the idle motion (the motion set
// the puppet drives the copy with; it ended the copy's grab motion in the session 34 bench, VERIFIED_OFFSETS 'Data
// Roxas's steal with one brain').
// Friend: our Sora out of a grabber's motion with those calls, its place first put where it's drawn: a grab motion
// draws it away from its place (its anchor), so freeing it alone showed it at the anchor for a frame (Cerberus's
// finisher, on his middle head; F492). Used at the let go (the same frame the held stream stops) and in EndStuckGrab.
std::uint32_t g_releaseTrace = 0;  // research: frames of our Sora logged after a release (TODO 1.179's let-go blink)
// Set by FreeGrabMotion on a Sora still in a grab pose, cleared when its next update ends: until that update draws a
// pose of its own, a motion set's blend would start from the grab pose (TODO 1.195, F563, F564).
bool g_grabPoseLeft = false;
bool g_releaseNoBlend = true;      // KH2COOP_RELEASE_NOBLEND: 0 lets the game blend as before (the control run)
std::uint32_t g_blendsDropped = 0;
constexpr float kBlendMin = 2.0f;  // the game blends only over this many frames (exe+0x623B18, F564)

// TODO 1.314 / 1.315 (your pick 2026-11-27, F965, F966, F967): our idles above put a Sora in the ground action (0); a
// carpet rider (action 0xA, ACTION_CARPET) has no ground: it fell for good with no up or down (and could Drive, which
// the carpet greys out: the host's crash, 1.311), and the copy put on it just before the friend's RC sank instead of
// rising, Genie Jafar hanging from it. A Sora in a carpet action keeps it: the action object {vtable, u32 id +8, u32
// flags +0xC} at handle actor +0xC, flag 0x20 = the carpet's (0xA, 0x14 jump, 0x15 blow; L2141, L2142). Not the
// airborne bit: a hit's launch may set it, and F871's idle before the friend's RC is there to stop that. Read in the
// frame it's used: nothing kept.
// An actor's action id and flags (the action object above); false when it can't be read.
bool ActionOf(std::uintptr_t actor, std::uint32_t& id, std::uint32_t& flags) {
    std::uint32_t h = 0;
    const std::uintptr_t act = actor && ReadAny(actor + kSysJumper, &h) ? DecodeHandle(h) : 0;
    return act && ReadAny(act + 8, &id) && ReadAny(act + 0xC, &flags);
}

int CarpetAction(std::uintptr_t actor) {
    std::uint32_t id = 0, flags = 0;
    return ActionOf(actor, id, flags) && (flags & 0x20) ? static_cast<int>(id) : -1;
}

// TODO 1.315 (your pick 2026-12-03, F1081): in our game a hit or the copy's own air cast puts the friend's copy in the
// carpet jump, and the friend's own jump motion played on it then drops it to action 1, out of the carpet for good; the
// friend's next RC then got our ground idle and Jafar sank (F965). While our Sora rides a carpet and no grab holds the
// copy, a copy out of the carpet actions for kOffCarpetFrames gets the carpet action back, by the game's own action set
// (L2141, L2143). The wait lets a short change by the game pass. The count belongs to the copy it started on (reset
// when the copy changes or a frame doesn't qualify); everything else is read in the frame.
constexpr std::uint64_t kOffCarpetFrames = 30;
std::uintptr_t g_offCarpetCopy = 0;
std::uint64_t g_offCarpetSince = 0;
std::uint32_t g_carpetBacks = 0;

void KeepCopyOnCarpet(std::uintptr_t copy) {
    std::uintptr_t ours = 0;
    std::uint32_t id = 0, flags = 0;
    const bool off = copy && ReadAny(ExeBase() + game::kListHead, &ours) && CarpetAction(ours) >= 0 &&
                     !GrabSyncCopyHeld() && ActionOf(copy, id, flags) && !(flags & 0x20);
    if (!off || copy != g_offCarpetCopy) {
        g_offCarpetCopy = off ? copy : 0;
        g_offCarpetSince = off ? g_frame : 0;
        return;
    }
    if (g_frame - g_offCarpetSince < kOffCarpetFrames) return;
    g_offCarpetCopy = 0, g_offCarpetSince = 0;
    __try {
        reinterpret_cast<PFN_SetAction>(ExeBase() + kSetAction)(copy, 0xA);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("grab sync: putting the copy back in the carpet action failed (exception)");
        return;
    }
    if (g_carpetBacks++ < 20)
        Log("grab sync: the copy was out of the carpet actions (action %#x, flags %#x) for %llu frames while our Sora "
            "rides one: put back in the carpet action 0xa (TODO 1.315)", id, flags,
            static_cast<unsigned long long>(kOffCarpetFrames));
}

// TODO 1.373 (your pick 2026-12-05, L2246-L2248): a hit of ours can leave the copy in the carpet jump (0x14) or blow
// (0x15) while the friend's Sora rides (0xA) in its own game; that jump's landing then replaced Genie Jafar's Roll Up
// capture of the copy at once, and the friend's RC ended. While the friend's newest pose says 0xA and no grab holds the
// copy, a copy in 0x14 / 0x15 for kOffCarpetFrames gets 0xA back. The wait is above a hit's round trip, so a jump the
// friend's game makes too shows in its pose first. Kept as above: the copy it started on and our frame then.
std::uintptr_t g_jumpCopy = 0;
std::uint64_t g_jumpSince = 0;
std::uint32_t g_jumpBacks = 0;

void KeepCopyRiding(std::uintptr_t copy) {
    std::uint32_t id = 0, flags = 0;
    PeerPose peer;
    const bool stuck = copy && !GrabSyncCopyHeld() && ActionOf(copy, id, flags) && (flags & 0x20) &&
                       (id == 0x14 || id == 0x15) && AvatarLinkPeerNow(peer) && peer.action == 0xA;
    if (!stuck || copy != g_jumpCopy) {
        g_jumpCopy = stuck ? copy : 0;
        g_jumpSince = stuck ? g_frame : 0;
        return;
    }
    if (g_frame - g_jumpSince < kOffCarpetFrames) return;
    g_jumpCopy = 0, g_jumpSince = 0;
    __try {
        reinterpret_cast<PFN_SetAction>(ExeBase() + kSetAction)(copy, 0xA);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("grab sync: putting the copy back on its carpet failed (exception)");
        return;
    }
    if (g_jumpBacks++ < 20)
        Log("grab sync: the copy was in carpet action %#x for %llu frames while the friend's Sora rides (0xa): put back "
            "on the carpet (TODO 1.373)", id, static_cast<unsigned long long>(kOffCarpetFrames));
}

// The same for our own Sora in the grab its own RC started: it comes a trip after the press, and an attack made in between
// left our Sora in the carpet jump, whose landing took it out of Roll Up's motion: no Spin Burst for it (TODO 1.564, L2248).
// Only while the grab's motion plays (a script's own jump has its own). Read in the frame it's used.
constexpr std::uint64_t kRcToGrabFrames = 120;
std::uint64_t g_ourRcFrame = 0;  // our Sora's last RC press
bool g_ourRcGrab = false;        // the last grab motion run on our Sora came from it

void KeepOursRiding(std::uintptr_t sora) {
    const int was = CarpetAction(sora);
    if (!g_ourRcGrab || (was != 0x14 && was != 0x15)) return;
    reinterpret_cast<PFN_SetAction>(ExeBase() + kSetAction)(sora, 0xA);
    static std::uint32_t backs = 0;
    if (backs++ < 20)
        Log("grab sync: our Sora was in carpet action %#x in the grab of its own RC: put back on the carpet (TODO 1.564)", was);
}

// The ground idle as trap_obj_idle does it, unless the actor rides a carpet (above). `what` names it for the log.
void IdleUnlessCarpet(std::uintptr_t actor, const char* what) {
    const int carpet = CarpetAction(actor);
    if (carpet >= 0) {
        Log("grab sync: %s keeps its carpet action %#x (no ground idle, TODO 1.314)", what, carpet);
        return;
    }
    reinterpret_cast<PFN_Actor>(ExeBase() + kStopAction)(actor);
    reinterpret_cast<PFN_SetAction>(ExeBase() + kSetAction)(actor, 0);
}

void FreeGrabMotion(std::uintptr_t sora) {
    const float* m = reinterpret_cast<const float*>(sora + 0x40);
    float at[3] = {m[12], m[13], m[14]};
    g_grabPoseLeft = (ReadAt<std::uint32_t>(sora + game::kActorMotionFlags) & kCaptured) != 0;  // not the jump-left case
    IdleUnlessCarpet(sora, "our Sora at the let go");
    PuppetSetMotion(sora, 0);
    std::memcpy(reinterpret_cast<float*>(sora + 0x640 + 0x30), at, sizeof(at));  // its place (actor+0x670)
    std::memcpy(g_stream.wrote, at, sizeof(at));
    g_releaseTrace = 12;
    Log("grab sync: our Sora freed from the grabber's motion, its place kept where it was drawn (%.0f, %.0f, %.0f)",
        at[0], at[1], at[2]);
}

}  // namespace

// Friend: our Sora's motion sets before its first update out of a grab pose get no blend (F563, F564). The game's
// fall (16 frames) blended from the grab pose, whose bones are measured from the grabber, onto our Sora's own place:
// drawn up to 1460 units off for 0.2 s. The host's copy changes motion with no blend (the puppet's sets).
void GrabSyncMotionSet(std::uintptr_t actor, int motion, float* blendFrames) {
    if (!g_grabPoseLeft || !g_releaseNoBlend || *blendFrames <= kBlendMin) return;
    if (actor != ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) return;
    if (g_blendsDropped++ < 40)
        Log("grab sync: our Sora's motion %d after the let go: its %.0f-frame blend dropped (it would start from the "
            "grab pose)", motion, *blendFrames);
    *blendFrames = 0.0f;
}

namespace {

// Our Sora still plays the grab's motion; not one of its own running Limit, which has the bit too (TODO 1.481).
bool InGrabMotion(std::uintptr_t sora) {
    return (ReadAt<std::uint32_t>(sora + game::kActorMotionFlags) & kCaptured) &&
           (g_oldArena || !PuppetOurLimitRunning() || ReadAt<std::uintptr_t>(sora + game::kActorMotionBank) == g_captureBank);
}

void EndStuckGrab() {
    std::uintptr_t exe = ExeBase();
    std::uintptr_t sora = ReadAt<std::uintptr_t>(exe + game::kListHead);
    if (!sora) return;
    bool captured = InGrabMotion(sora);
    int form = PuppetDriveForm();
    const char* when = g_freeStep == 1 ? "half a second after set idle" : "at the let go";
    Log("grab sync: our Sora %s: grab motion %d, attached %d, hook %d, motion %d, motion file %s, Drive Form %d", when,
        captured ? 1 : 0, DecodeHandle(ReadAt<std::uint32_t>(sora + game::kActorParent)) ? 1 : 0, ReadAt<std::uintptr_t>(sora + game::kActorHook) ? 1 : 0,
        ReadAt<std::int32_t>(sora + 0x180), ReadAt<std::uintptr_t>(sora + 0x2B8) ? "a grabber's" : "its own", form);
    // Or still in the motion of a host jump with no grab motion after it (its grabber gone from our game in between).
    bool jumpLeft = g_jumpFrame > g_captureFrame && g_jumpFrame <= g_releaseFrame &&
                    ReadAt<std::int32_t>(sora + 0x180) == g_jumpMotion;
    // Or the grab flag already off but still the grab's motion from the grab's file: a freeze or burn's grab and idle
    // in one frame (the Twin Lords' B_AL120 / B_AL110, F266) cleared the flag and left the file, and the next motions
    // were asked from the grabber's file: T-pose (Roxas branch, R3). Only that file and motion: an RC's or a Limit's
    // file set at the let go is left alone.
    bool fileLeft = !captured && g_captureBank &&
                    ReadAt<std::uintptr_t>(sora + game::kActorMotionBank) == g_captureBank &&
                    ReadAt<std::int32_t>(sora + game::kActorMotion) == g_captureMotion;
    if ((!captured && !jumpLeft && !fileLeft) || g_captureFrame > g_releaseFrame) {  // free, or grabbed again since
        g_freeStep = 0;
        return;
    }
    if (g_freeStep == 0) {
        FreeGrabMotion(sora);
        if (fileLeft) g_grabPoseLeft = true;  // still drawn in the grab pose: its next motion set gets no blend either
        g_freeStep = 1;
        g_checkFrame = g_frame + 30;
        const char* what = captured   ? "the grab motion"
                           : fileLeft ? "the grab's motion from the grabber's file (grab flag off)"
                                      : "the host's jump motion (no grab motion came after it)";
        Log("grab sync: our Sora is still in %s though the host's copy is free: set idle (as trap_obj_idle) and its idle "
            "motion", what);
    } else {
        Log("grab sync: our Sora is STILL in the grab motion; nothing more to try");
        g_freeStep = 0;
    }
}

// Host: where the held copy is drawn now and its facing (see "Held place" at the top), every frame, sent once
// unreliable (a lost one is blended over; a doubled or late one AddHeldPlace drops). Not counted as a call, not a grab op.
std::uint32_t g_placesSent = 0;
float DrawnAngle(const float* m) { return std::atan2(-m[8], -m[10]); }  // row 2 = (-sin, 0, -cos) of the facing

// Research (TODO 1.179, L269 / L282; TODO 1.418): does an in-fight shot ('re_...') follow its actors or play a fixed
// view, and is its player in view? At its start its base matrix and where its owner and the player stand, then its
// camera 1, 10 and 30 frames in and every 30 frames while the view is the shot's (view mode 1), at most 600 frames.
std::uintptr_t g_shotBase = 0;  // only compared with the game's own pointer, read again each frame
std::uint64_t g_shotFrame = 0;
std::uint32_t g_shotLogs = 0;
bool g_shotRunning = false;
char g_shotName[24] = {};

void Pose(char* out, std::size_t size, std::uintptr_t a) {
    float m[16] = {};
    for (int i : {8, 10, 12, 13, 14})  // ReadAny, not a try block: `a` is not always an actor (F335, TODO 1.414)
        if (!a || !ReadAny(a + 0x40 + 4 * i, &m[i])) {
            std::snprintf(out, size, a ? "unreadable" : "none");
            return;
        }
    std::snprintf(out, size, "%s (%.0f, %.0f, %.0f) %.0f deg", Model(a), m[12], m[13], m[14], DrawnAngle(m) * 57.29578f);
}

void Matrix(char* out, std::size_t size, std::uintptr_t p) {
    float f[16];
    for (int i = 0; i < 16; ++i)
        if (!ReadAny(p + 4 * i, &f[i])) {
            std::snprintf(out, size, "unreadable");
            return;
        }
    bool identity = true;
    for (int i = 0; i < 16; ++i) identity = identity && std::fabs(f[i] - (i % 5 == 0 ? 1.0f : 0.0f)) < 1e-4f;
    if (identity) std::snprintf(out, size, "identity");
    else
        std::snprintf(out, size, "x (%.2f, %.2f, %.2f) z (%.2f, %.2f, %.2f) at (%.0f, %.0f, %.0f)", f[0], f[1], f[2],
                      f[8], f[9], f[10], f[12], f[13], f[14]);
}

// The drawn view, which the field camera and a scene shot both write (L2394, F1384), not the shot block kShotEye:
// that one keeps the last shot's values between shots (F1273, TODO 1.418). `mode` 1: a shot drives it.
bool DrawnView(float* eye, float* look, std::int32_t* mode) {
    std::uintptr_t exe = ExeBase();
    std::int32_t index = -1;
    *mode = -1;
    // 10 records fit before kViewMode
    if (!ReadAny(exe + game::kCameraViewIndex, &index) || index < 0 || index > 9) return false;
    ReadAny(exe + game::kViewMode, mode);
    std::uintptr_t view = exe + game::kCameraViews + 0x80 * static_cast<std::uintptr_t>(index);
    for (int i = 0; i < 3; ++i)  // ReadAny takes 1, 2, 4 or 8 bytes
        if (!ReadAny(view + 0x48 + 4 * i, &eye[i]) || !ReadAny(view + 0x58 + 4 * i, &look[i])) return false;
    return true;
}

// How far `a` is from the eye and how many degrees off the view's centre line; -1 when unknown. From its own matrix
// (+0x40), as facedown's judge expects: its draw matrix (+0x808) is identity through a scene (F1389).
void Aim(const float* eye, const float* look, std::uintptr_t a, float* dist, float* off) {
    float at[3];
    *dist = *off = -1.0f;
    const std::uintptr_t place = a + 0x70;  // +0x40's row 3
    if (!a || !ReadAny(place, &at[0]) || !ReadAny(place + 4, &at[1]) || !ReadAny(place + 8, &at[2])) return;
    float v[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
    float d[3] = {look[0] - eye[0], look[1] - eye[1], look[2] - eye[2]};
    float lv = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), ld = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    *dist = lv;
    if (lv > 1.0f && ld > 1.0f) {
        float c = (v[0] * d[0] + v[1] * d[1] + v[2] * d[2]) / (lv * ld);
        *off = std::acos(c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c) * 57.29578f;
    }
}

// Returns the view mode, so the caller can stop when the shot no longer drives the view.
// Host (TODO 1.418, L2395): a scene sent to the friend for the copy runs only in the friend's game, where its base is
// the friend's Sora's draw matrix one frame in. The copy's here, at the call and the next two frames, to compare.
std::uint64_t g_copyDrawFrame = 0;  // the call's frame; 0 = none

void LogCopyDraw(std::uint64_t n) {
    std::uintptr_t copy = PuppetCloneActor();  // looked up again each time
    char m[128] = "none";
    if (copy) Matrix(m, sizeof(m), copy + game::kActorDrawn);
    Log("shot research: the copy's draw matrix %llu frames after a scene camera sent for it: %s",
        static_cast<unsigned long long>(n), m);
}

std::int32_t LogShotFrame(std::uint64_t n) {
    std::uintptr_t exe = ExeBase();
    const float* eye = reinterpret_cast<const float*>(exe + kShotEye);
    const float* look = reinterpret_cast<const float*>(exe + kShotLook);
    std::uintptr_t base = 0, player = 0;
    ReadAny(exe + kShotBase, &base);
    ReadAny(exe + game::kPlayerPtr, &player);
    // the Sora the shot is about: in the host's game the copy while held, else our own
    std::uintptr_t held = g_host && GrabSyncCopyHeld() ? PuppetCloneActor() : player;
    char m[128] = "another shot's or none", who[96], view[160] = "unreadable";
    if (base && base == g_shotBase) Matrix(m, sizeof(m), base);
    Pose(who, sizeof(who), held);
    // L2395: the base is the player's draw matrix, copied by the event's link (mode 2 once, 3 / 7 following)
    char drawn[128] = "none", link[64] = "none";
    if (player) Matrix(drawn, sizeof(drawn), player + game::kActorDrawn);
    std::uintptr_t event = 0, linked = 0;
    std::int32_t linkMode = -1;
    if (ReadAny(exe + game::kCurrentEvent, &event) && event && ReadAny(event + 0x50, &linkMode) &&
        ReadAny(event + 0x58, &linked))
        std::snprintf(link, sizeof(link), "mode %d, %s", linkMode, linked ? Model(linked) : "no actor");
    float de[3], dl[3], dist, off;
    std::int32_t mode = -1;
    if (DrawnView(de, dl, &mode)) {
        Aim(de, dl, held, &dist, &off);
        std::snprintf(view, sizeof(view), "eye (%.0f, %.0f, %.0f), look-at (%.0f, %.0f, %.0f), mode %d; the Sora %.0f "
                      "from the eye, %.0f deg off its centre", de[0], de[1], de[2], dl[0], dl[1], dl[2], mode, dist, off);
    }
    Log("shot research: '%s' frame %llu: eye (%.0f, %.0f, %.0f), look-at (%.0f, %.0f, %.0f), base %s; the %s %s; "
        "drawn view %s; the player's draw matrix %s; the event's link %s", g_shotName, static_cast<unsigned long long>(n),
        eye[0], eye[1], eye[2], look[0], look[1], look[2], m, held == player ? "player" : "held copy", who, view, drawn,
        link);
    return mode;
}

// The camera at an RC's use and through its first second (your ask 2026-11-23, TODO 1.279: is the RC's user in
// view?): the eye, the look-at, the user's drawn place, how far it is from the eye and how many degrees off the
// view's centre line. The user is our own Sora or the Sora copy, looked up again each frame, never kept.
std::uint64_t g_rcCamFrame = 0;
std::uint32_t g_rcCamLogs = 0, g_rcCamCommand = 0;
bool g_rcCamOurs = false;
char g_rcCamTarget[24] = {};

void LogRcCamera(std::uint64_t n) {
    float eye[3], look[3], dist, off;
    std::int32_t mode = -1;
    if (!DrawnView(eye, look, &mode)) return;
    std::uintptr_t user = 0;
    if (g_rcCamOurs) ReadAny(ExeBase() + game::kListHead, &user);
    else user = PuppetCloneActor();
    char who[96] = "gone";
    Aim(eye, look, user, &dist, &off);
    if (dist >= 0.0f) Pose(who, sizeof(who), user);
    Log("rc camera: command %u on %s, frame %llu: eye (%.0f, %.0f, %.0f), look-at (%.0f, %.0f, %.0f); its user (%s) %s: "
        "%.0f from the eye, %.0f deg off the view's centre; view mode %d (1: a shot's)", g_rcCamCommand, g_rcCamTarget,
        static_cast<unsigned long long>(n), eye[0], eye[1], eye[2], look[0], look[1], look[2],
        g_rcCamOurs ? "our Sora" : "the Sora copy", who, dist, off, mode);
}

// Host: the script's hook on the copy is over and only the grab's last motion plays. In the one-player game the player
// may break it off (Xaldin's Jump from frame 50 on, F1761). Not a follower's: its boss's script goes on with our Sora.
bool g_followGrab = false;
bool OnlyMotionHolds(std::uintptr_t copy) {
    std::uintptr_t hook = 0;
    std::uint32_t parent = 0;
    return g_grab && !g_followGrab && !g_ownPlace && ReadAny(copy + game::kActorHook, &hook) && !hook &&
           ReadAny(copy + game::kActorParent, &parent) && !DecodeHandle(parent);
}

// Host: the friend's Sora was in this grab's last motion and is in one of its own now: its game broke it off, and the copy
// is free too. Held to the motion's end, Roxas hung on one spot up to 1 s after Xaldin's last Jump (TODO 1.526).
bool PeerLeftGrab(std::uintptr_t copy) {
    PeerPose peer{};
    if (!AvatarLinkPeerNow(peer) || !peer.hasActor) return false;
    if (peer.otherBank) {
        if (static_cast<std::int32_t>(peer.motion) == ReadAt<std::int32_t>(copy + game::kActorMotion)) ++g_peerInGrab;
        return false;
    }
    return g_peerInGrab >= kInGrabFrames && OnlyMotionHolds(copy);
}

void SendHeldPlace(std::uintptr_t copy) {
    Event e{};
    float m[16];
    for (int i = 0; i < 16; ++i)
        if (!ReadAny(copy + 0x40 + 4 * i, &m[i])) return;
    std::memcpy(e.v, m + 12, sizeof(e.v));
    float angle = DrawnAngle(m);
    std::memcpy(&e.a, &angle, sizeof(angle));
    // v17 (TODO 1.418): on a parent, the copy's place is its offset from it; the friend's attached Sora keeps it
    std::uint32_t parent = 0;
    float off[3];
    if (ReadAny(copy + game::kActorParent, &parent) && DecodeHandle(parent) && ReadAny(copy + game::kActorPlace, &off[0]) &&
        ReadAny(copy + game::kActorPlace + 4, &off[1]) && ReadAny(copy + game::kActorPlace + 8, &off[2])) {
        e.b = 1;
        std::memcpy(e.args, off, sizeof(off));
    } else if (OnlyMotionHolds(copy)) {
        e.b = 2;
    }
    e.op = kOpHeldPlace;
    e.ms = AvatarLinkNowMs();
    SendEvents(&e, 1, false);
    ++g_placesSent;
}

// Friend: the host's next capture is here and waits for its time: its places come before it runs.
bool CaptureWaits() {
    for (int i = 0; i < g_inboxCount; ++i)
        if (g_inbox[i].e.op == kOpCapture) return true;
    return false;
}

// Friend: a held place from the host, kept in order of its clock.
void AddHeldPlace(const Event& e) {
    if (g_ownPlaceOurs || StandInWeAreCaptured()) return;  // our game places our Sora (TODO 1.172, 1.359)
    if (g_placeCount && static_cast<std::int32_t>(e.ms - g_places[g_placeCount - 1].ms) <= 0) return;  // late
    // sent before the let go that ended its stream: it would hold our Sora there until the cap
    if (g_letGoMs && static_cast<std::int32_t>(e.ms - g_letGoMs) <= 0) return;
    if (g_leftGrab && e.b == 2 && !CaptureWaits()) return;  // the rest of the motion our own game left
    if (g_placeCount == 16) std::memmove(&g_places[0], &g_places[1], 15 * sizeof(HeldPlace)), --g_placeCount;
    HeldPlace& p = g_places[g_placeCount++];
    p.ms = e.ms;
    std::memcpy(p.pos, e.v, sizeof(p.pos));
    std::memcpy(&p.angle, &e.a, sizeof(p.angle));
    p.attached = e.b == 1;
    p.motionOnly = e.b == 2;
    std::memcpy(p.offset, e.args, sizeof(p.offset));
}

void EndStream(const char* why) {
    if (g_stream.writes || g_stream.attached || g_stream.waiting || g_stream.placed)
        Log("grab sync: held stream ended (%s): %u writes, our own update off by %.1f on average, %.0f at most, turned "
            "%.1f deg on average, %.0f at most; %u frames attached (left to the parent, %u of them set to the host's "
            "offset), %u waiting for the first place, %u held at a script's place", why, g_stream.writes,
            g_stream.writes ? g_stream.sum / g_stream.writes : 0.0f, g_stream.max,
            g_stream.writes ? g_stream.turnSum / g_stream.writes : 0.0f, g_stream.turnMax, g_stream.attached,
            g_stream.offsets, g_stream.waiting, g_stream.placed);
    g_stream = {};
    g_placeCount = 0;
    g_cutMs = 0;
}

float WrapAngle(float d) {
    constexpr float kPi = 3.14159265f;
    return std::fmod(d + 3 * kPi, 2 * kPi) - kPi;
}

// Research (TODO 1.279, F872): our held Sora's facing through the 12 frames after each capture call, at every call
// and stream step that can set it: the entity's angle (+0x68C), the drawn matrix's, the stream's own.
std::uint64_t g_dirTraceUntil = 0;
std::uint32_t g_dirTraceLogs = 0;

void DirTrace(std::uintptr_t sora, const char* what, float a = 0.0f, float b = 0.0f) {
    if (!sora || g_frame > g_dirTraceUntil || g_dirTraceLogs >= 1500) return;
    ++g_dirTraceLogs;
    const float* m = reinterpret_cast<const float*>(sora + 0x40);
    const float* p = reinterpret_cast<const float*>(sora + game::kActorPlace);  // the place: does the capture or the update put the anchor there (TODO 1.367)
    Log("dir trace: frame %llu %s (%.0f, %.0f): entity %.0f deg, drawn %.0f deg, the stream's %.0f deg; motion %d; cut %u, "
        "writes %u; place (%.0f, %.0f, %.0f), drawn (%.0f, %.0f, %.0f)", static_cast<unsigned long long>(g_frame), what, a, b,
        *reinterpret_cast<const float*>(sora + 0x640 + 0x4C) * 57.29578f, DrawnAngle(m) * 57.29578f,
        g_stream.wroteAngle * 57.29578f, ReadAt<std::int32_t>(sora + 0x180), g_cutMs, g_stream.writes, p[0], p[1], p[2],
        m[12], m[13], m[14]);
}

float Gap(const float* a, const float* b) {
    float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

bool g_attachGuard = true;  // KH2COOP_ATTACH_GUARD

// Friend: our held Sora on a parent is left to it (true); false when it has none. Its offset from the parent becomes
// the host copy's (TODO 1.418): the newest held place due by the playback time, if the copy was on a parent then and
// it was sampled after the attach we ran; while the attach we ran holds (same parent handle). Else the attach's own.
bool FollowAttached(std::uintptr_t sora, std::uint32_t target) {
    std::uint32_t handle = ReadAt<std::uint32_t>(sora + game::kActorParent);
    std::uintptr_t parent = DecodeHandle(handle);
    if (!parent) return false;
    ++g_stream.attached;
    g_stream.rebase = true;  // its place is an offset from the parent now (F610)
    std::uintptr_t row = 0;
    if (g_heldOffset && g_attachMs && handle == g_attachParent && ReadAny(parent + game::kObjRow, &row) && row == g_attachRow) {
        const HeldPlace* due = nullptr;
        for (int i = 0; i < g_placeCount; ++i)
            if (static_cast<std::int32_t>(target - g_places[i].ms) >= 0) due = &g_places[i];
        if (due && due->attached && static_cast<std::int32_t>(due->ms - g_attachMs) >= 0) {
            auto* place = reinterpret_cast<float*>(sora + game::kActorPlace);
            float gap = Gap(place, due->offset);
            if (gap > 0.5f) {
                if (Logs() && g_stream.offsets < 5)
                    Log("grab sync: our Sora's offset on our %s set to the host copy's (%.0f, %.0f, %.0f), was (%.0f, "
                        "%.0f, %.0f): %.0f apart (TODO 1.418)", Model(parent), due->offset[0], due->offset[1],
                        due->offset[2], place[0], place[1], place[2], gap);
                std::memcpy(place, due->offset, sizeof(due->offset));
                ++g_stream.offsets;
            }
        }
    }
    // What our attached Sora plays, at each change (your look at the steamboat's hook, 2026-11-15).
    static std::int32_t last = -2;
    static std::uint32_t logs = 0;
    std::int32_t motion = ReadAt<std::int32_t>(sora + 0x180);
    if (motion != last && logs < 300) {
        ++logs;
        Log("grab sync: our Sora on our %s: motion %d -> %d, grab motion %d, hook %d", Model(parent), last, motion,
            (ReadAt<std::uint32_t>(sora + game::kActorMotionFlags) & kCaptured) ? 1 : 0, ReadAt<std::uintptr_t>(sora + game::kActorHook) ? 1 : 0);
    }
    last = motion;
    return true;
}

// Friend: only the grab's last motion held our Sora at the playback time, and our own game left it (an attack, a stagger,
// its end), as in the one-player game: free now, not at the host's let go. Its hits count as ours again too.
bool LeftGrab(std::uintptr_t sora, std::uint32_t target) {
    if (InGrabMotion(sora)) {
        ++g_inGrabFrames;
        return false;
    }
    if (g_inGrabFrames < kInGrabFrames || CaptureWaits()) return false;
    const HeldPlace* due = nullptr;
    for (int i = 0; i < g_placeCount; ++i)
        if (static_cast<std::int32_t>(target - g_places[i].ms) >= 0) due = &g_places[i];
    if (!due || !due->motionOnly || !g_captureMs || static_cast<std::int32_t>(due->ms - g_captureMs) < 0 ||
        g_captureFrame <= g_releaseFrame || ReadAt<std::uintptr_t>(sora + game::kActorHook) ||
        DecodeHandle(ReadAt<std::uint32_t>(sora + game::kActorParent)))
        return false;
    // Standing, running or falling (0 to 6), nothing turned it yet: it keeps the facing it was held in, as at the let go
    // (TODO 1.245). An attack or a stagger turned it already.
    const std::int32_t motion = ReadAt<std::int32_t>(sora + game::kActorMotion);
    if (motion >= 0 && motion <= 6 && g_stream.writes && !g_stream.rebase)  // rebase: wroteAngle is from before a ride
        *reinterpret_cast<float*>(sora + game::kActorFacing) = g_stream.wroteAngle;
    EndStream("our own game left the grab's last motion");
    g_leftGrab = true;
    g_releaseFrame = g_frame;
    return true;
}

// Friend, after our Sora's own update: its place and facing become the host copy's at the playback time.
void FollowHeldStream(std::uintptr_t sora) {
    std::uint32_t target = AvatarLinkPlaybackSenderMs();
    if (!target || LeftGrab(sora, target)) return;
    // The stream starts with the grab's calls, not before them while they wait behind a scene camera: our Sora stood
    // under Cerberus in its own landing motion for 2 frames before his capture came (F568).
    if (g_callsWaitMs && !g_stream.writes && g_captureFrame <= g_releaseFrame &&
        static_cast<std::int32_t>(target - g_callsWaitMs) >= 0)
        target = g_callsWaitMs - 1;
    if (static_cast<std::int32_t>(target - g_places[g_placeCount - 1].ms) > static_cast<std::int32_t>(kStreamEndMs))
        return EndStream("no new place for 2 s and no let go");
    // Free again after an attached stretch: the detach left our Sora where it was drawn, and our writes go on from
    // there, not from our last write before the attach: Groundshaker's Fend end drew the friend's Sora for a frame at
    // its spot from before the grab, then slid it 10,000 units back over 6 frames (two PCs 2026-11-30, TODO 1.347).
    if (g_stream.rebase && !DecodeHandle(ReadAt<std::uint32_t>(sora + game::kActorParent))) {
        g_stream.rebase = false;
        auto* place = reinterpret_cast<const float*>(sora + game::kActorPlace);
        if (Logs())
            Log("grab sync: our held Sora is %s: the stream goes on from its place (%.0f, %.0f, %.0f), not "
                "our last write before (%.0f, %.0f, %.0f)",
                g_stream.anchored && g_cutMs && g_stream.anchorCutMs == g_cutMs
                    ? "on its capture's own anchor after a script place (TODO 1.367)"
                    : "off its parent", place[0], place[1], place[2], g_stream.wrote[0],
                g_stream.wrote[1], g_stream.wrote[2]);
        std::memcpy(g_stream.wrote, place, sizeof(g_stream.wrote));
        g_stream.wroteAngle = *reinterpret_cast<const float*>(sora + 0x640 + 0x4C);
    }
    int first = 0;  // after a script's place: the first held place sampled after it
    while (g_cutMs && first < g_placeCount && static_cast<std::int32_t>(g_places[first].ms - g_cutMs) <= 0) ++first;
    // The host's first sample after its script's place can still be the copy drawn on that place: 1/148 rebuilds the
    // matrix at once (F573), before the copy's update. Off the anchor we keep, one such sample pulled our Sora 0.27 of
    // the way back (L2243). Only that one, within a host frame of the place: a copy really standing there is used next.
    constexpr std::uint32_t kHostFrameMs = 17;
    if (g_cutMs && g_stream.anchored && g_stream.anchorCutMs == g_cutMs && first < g_placeCount &&
        g_places[first].ms - g_cutMs <= kHostFrameMs && Gap(g_places[first].pos, g_cutPos) < 1.0f)
        ++first;
    // Attached first (TODO 1.418, F1392): its place is then its offset from the parent, which the attach set as in the
    // host's game; the waiting write below put our Sora's pre-grab spot there, and Data Lexaeus's throw drew its body
    // that far (238, 517) from his bone for the whole hold. KH2COOP_ATTACH_GUARD=0: the old order (forced-failure runs).
    if (g_attachGuard && FollowAttached(sora, target)) return;
    if (!g_cutMs && static_cast<std::int32_t>(target - g_places[0].ms) < 0) {
        ++g_stream.waiting;
        // kept where the capture was put back, or (the playback clock stepped back) at our last write, not on the
        // capture's anchor (F560)
        if ((g_stream.based && !g_stream.writes) || (g_placeSync && g_stream.writes))
            std::memcpy(reinterpret_cast<float*>(sora + 0x640 + 0x30), g_stream.wrote, sizeof(g_stream.wrote));
        return;
    }
    if (!g_attachGuard && FollowAttached(sora, target)) return;
    bool justCut = false;  // this write is the first after a script place
    if (g_cutMs) {
        // Held at the script's place until a place sampled after it is due, then only those: one blended across the
        // jump drew our Sora 0.29 of the way, 1070 off, with Cerberus's throw's first pose (F568).
        // and in a capture's frame that kept its anchor: a sample due already was drawn by the host off the anchor,
        // our update drew this frame from the script's place: blended from the anchor it would land off (TODO 1.367)
        if (first == g_placeCount || static_cast<std::int32_t>(target - g_places[first].ms) < 0 ||
            g_stream.anchorFrame == g_frame) {
            std::memcpy(reinterpret_cast<float*>(sora + 0x640 + 0x30), g_stream.wrote, sizeof(g_stream.wrote));
            ++g_stream.placed;
            DirTrace(sora, g_stream.anchored ? "held at its capture's anchor" : "held at the script's place");
            return;
        }
        std::memmove(&g_places[0], &g_places[first], (g_placeCount - first) * sizeof(HeldPlace));
        g_placeCount -= first;
        g_cutMs = 0;
        justCut = true;
    }
    // Not the places sampled after a script place still in our inbox (it runs at our next frame start): until its cut,
    // a write between the last one before it and the first one after it would blend across its jump (F568).
    int n = g_placeCount;
    std::uint32_t pending = 0;
    for (int i = 0; g_placeSync && i < g_inboxCount; ++i)
        if ((g_inbox[i].e.op == kOpScriptPlace || g_inbox[i].e.op == kOpPlaceTrans) &&
            (!pending || static_cast<std::int32_t>(g_inbox[i].e.ms - pending) < 0))
            pending = g_inbox[i].e.ms;
    while (pending && n > 0 && static_cast<std::int32_t>(g_places[n - 1].ms - pending) > 0) --n;
    if (!n) {  // all sampled after it: held at our last write or the capture's put-back, else left alone
        if (g_stream.based || g_stream.writes)
            std::memcpy(reinterpret_cast<float*>(sora + 0x640 + 0x30), g_stream.wrote, sizeof(g_stream.wrote));
        ++g_stream.waiting;
        return;
    }
    const HeldPlace& newest = g_places[n - 1];
    HeldPlace at = newest;
    g_stream.usedMs = newest.ms;
    for (int i = n - 2; i >= 0; --i) {
        const HeldPlace& older = g_places[i];
        if (static_cast<std::int32_t>(target - older.ms) < 0) continue;
        const HeldPlace& newer = g_places[i + 1];
        g_stream.usedMs = newer.ms;
        float t = (std::min)(1.0f, static_cast<float>(target - older.ms) / static_cast<float>(newer.ms - older.ms));
        for (int k = 0; k < 3; ++k) at.pos[k] = older.pos[k] + (newer.pos[k] - older.pos[k]) * t;
        at.angle = older.angle + WrapAngle(newer.angle - older.angle) * t;
        break;
    }
    // By the gap between where each is drawn: a grab motion can draw a Sora away from its place, on both sides alike.
    const float* m = reinterpret_cast<const float*>(sora + 0x40);
    float d[3] = {at.pos[0] - m[12], at.pos[1] - m[13], at.pos[2] - m[14]};
    float gap = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    auto* p = reinterpret_cast<float*>(sora + 0x640 + 0x30);  // its place (actor+0x670)
    if (static_cast<int>(g_stream.writes) < g_heldTrace)
        Log("held trace %u: target %u ms; host's (%.0f, %.0f, %.0f) %.0f deg; drawn (%.0f, %.0f, %.0f) %.0f deg; "
            "place (%.0f, %.0f, %.0f), our update moved it (%.1f, %.1f, %.1f) since our write; correction %.1f",
            g_stream.writes, target, at.pos[0], at.pos[1], at.pos[2], at.angle * 57.29578f, m[12], m[13], m[14],
            DrawnAngle(m) * 57.29578f, p[0], p[1], p[2], g_stream.writes ? p[0] - g_stream.wrote[0] : 0.0f,
            g_stream.writes ? p[1] - g_stream.wrote[1] : 0.0f, g_stream.writes ? p[2] - g_stream.wrote[2] : 0.0f, gap);
    // Absolute: the drawn place comes from the place this update started from (our last write), and a captured
    // motion puts the place back on its own anchor every update; adding the gap to that anchor flipped our Sora
    // between two places each frame (BC wardrobe, held trace 2026-11-01 17:50). The motion's draw offset is measured
    // against our last write; with no reset in between this is the same as adding the gap.
    auto* angle = reinterpret_cast<float*>(sora + 0x640 + 0x4C);
    bool based = g_stream.writes || g_stream.based;
    const float* from = based ? g_stream.wrote : p;
    // The first write after a script place starts from the facing our Sora has now: its step's facing call, and what
    // the game's own update made of it since. A captured motion can turn its user: Storm Rider's Vertigo Toss turns
    // it 180 deg in its first frame. Written back to the call's facing, our Sora faced the wrong way for a frame, and
    // when that was the frame the toss's shot takes its base from, the whole shot was mirrored (F872).
    float fromAngle = justCut ? *angle : based ? g_stream.wroteAngle : *angle;
    // Only from a put-back place: from the capture's anchor (no place had come yet) the old one-step write is better.
    float share = g_stream.based && g_stream.writes < kBlendFrames
                      ? static_cast<float>(g_stream.writes + 1) / kBlendFrames : 1.0f;
    for (int k = 0; k < 3; ++k) p[k] = from[k] + d[k] * share;
    std::memcpy(g_stream.wrote, p, sizeof(g_stream.wrote));
    // The first write after a script place keeps the facing its step's facing call set: this frame's matrix can still
    // be drawn at the old one (-38 against 53 at Cerberus's throw), and the turn added that 90 deg on top (144 drawn).
    float turn = justCut ? 0.0f : WrapAngle(at.angle - DrawnAngle(m)) * share;
    DirTrace(sora, justCut ? "stream write, the first after the place: the host's facing, the turn" : "stream write: the host's facing, the turn",
             at.angle * 57.29578f, turn * 57.29578f);
    *angle = fromAngle + turn;
    g_stream.wroteAngle = *angle;
    turn = std::fabs(turn) * 57.29578f;
    g_stream.turnSum += turn;
    if (turn > g_stream.turnMax) g_stream.turnMax = turn;
    *reinterpret_cast<float*>(sora + 0x640 + 0x40) = std::sin(*angle);
    *reinterpret_cast<float*>(sora + 0x640 + 0x48) = std::cos(*angle);
    // Where this write puts our Sora against the host's copy (the next frame draws it there): a rider's shot waits
    // for it (ShotReady). Measured before the write, a slide still to come passed as 0 (bench 2026-12-05).
    const float w[3] = {at.pos[0] - p[0], at.pos[1] - p[1], at.pos[2] - p[2]};
    g_stream.drawnGap = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    g_stream.drawnTurn = WrapAngle(at.angle - *angle) * 57.29578f;
    g_stream.drawnFrame = g_frame;
    if (g_stream.writes++ == 0 && Logs()) Log("grab sync: our held Sora follows the host's copy (first gap %.0f)", gap);
    g_stream.sum += gap;
    if (gap > g_stream.max) g_stream.max = gap;
}

// Friend: on a ride the host's script steers (1/111, F782, F785; TODO 1.359), our own game moves our Sora as the
// rider's script does on the host's copy (your pick 2026-12-02): each frame, after our stick's write and the gate (L2201),
// before the hooked step, the game's own 1/111 body sets our movement to the host's ride speed; our movement step and
// collision carry it (L2202). Our stick at rest (+0x1C 0) stands, as the claymore's rider does (L2205); its Eclipse and
// Magna Storm keep no movement (L2207), so they don't travel (L2206).
using PFN_SetMovement = void(__fastcall*)(std::uintptr_t actor, const float* vec, float speed);
using PFN_Hover = void(__fastcall*)(std::uintptr_t actor, const float* vec, float factor);
std::uint32_t g_rideCalls = 0;
// The game's code there is the one we know (checked once).
int g_setMovementKnown = -1, g_hoverKnown = -1, g_flyKnown = -1, g_setPosTransKnown = -1;
// Friend: the host's fly ran on our Sora in this grab, and no idle since (the let go idles it then).
bool g_flown = false;
std::uintptr_t g_flownOn = 0;  // friend: the body that fly ran on (the let go idles only that one, not a die since)
float g_flyV[4] = {}, g_flyFactor = 0.0f;  // friend: the host's last fly on our Sora (a jump both make: our copy too)
float g_dirV[4] = {};                       // friend: the host's last facing call on our Sora, as g_flyV
bool g_dirSet = false;                      // friend: one came since the last let go

bool KnownCode(std::uintptr_t rva, const std::uint8_t* bytes, std::size_t n, int& known) {
    if (known < 0) {
        known = std::memcmp(reinterpret_cast<const void*>(ExeBase() + rva), bytes, n) == 0 ? 1 : 0;
        if (!known)
            Log("grab sync: the game's code at exe+0x%llX isn't the one we know: not called (the ride stands)",
                static_cast<unsigned long long>(rva));
    }
    return known == 1;
}

// One line a frame on a ride, at most 400 a ride and 2,400 a session (TODO 1.359: why a ride stops). Host: the copy
// after its hooked step (its stick speed as our update left it); friend: our Sora after our 1/111.
void RideTrace(const char* who, std::uintptr_t a, float stickSpeed, bool steered) {
    if (g_rideTraces >= 400 || g_rideTracesAll >= 2400) return;
    ++g_rideTracesAll;
    std::uint32_t flags = 0;
    std::uint16_t stop = 0;
    std::int32_t motion = 0;
    float move[4] = {}, vel[3] = {}, place[3] = {}, latch = 0.0f;
    ReadAny(a + game::kActorMotion, &motion);
    for (int i = 0; i < 3; ++i) ReadAny(a + game::kActorPlace + 4 * i, &place[i]);
    ReadAny(a + game::kActorMotionFlags, &flags);
    ReadAny(a + game::kActorStopSet, &stop);
    ReadAny(a + game::kActorLatch, &latch);
    for (int i = 0; i < 4; ++i) ReadAny(a + game::kActorMove + 4 * i, &move[i]);
    for (int i = 0; i < 3; ++i) ReadAny(a + game::kActorVelocity + 4 * i, &vel[i]);
    Log("ride trace %u (%s): stick %.1f, move (%.2f, %.2f) x %.1f, %s; +0x18C %08X stop %X; latch %.3f vel (%.1f, %.1f); "
        "at (%.0f, %.0f, %.0f); motion %d", ++g_rideTraces, who, stickSpeed, move[0], move[2], move[3],
        steered ? "steered" : "not steered", flags, stop, latch, vel[0], vel[2], place[0], place[1], place[2], motion);
}

// Either game: a script kills our Sora with no HP lost (1/209). True: the downed rule took it (it lies down, or is down).
bool LethalScript(std::uintptr_t sora) {
    int hp = 0;
    const bool down = DownedInterceptDamage(sora, -9999, 0, &hp);
    Log("grab sync: a boss's script kills our Sora outright (1/209): %s",
        down ? "a lethal hit by the downed rule, not a Game Over" : "the other player isn't up: a real death");
    return down;
}

// The game's player, which a die's / card's state acts on (6/27, 6/29: exe+0x3B4DA0 reads it unchecked), and its object.
std::uint32_t PlayerObject(std::uintptr_t* body = nullptr) {
    const std::uintptr_t player = ReadExe<std::uintptr_t>(game::kPlayerPtr);
    std::uintptr_t row = 0;
    std::uint32_t obj = 0;
    if (body) *body = player;
    return player && ReadAny(player + game::kObjRow, &row) && row && ReadAny(row, &obj) ? obj : 0;
}

bool IsBodyState(int table, int index) { return table == 6 && (index == 27 || index == 29); }  // trap_player_dice / _card

// Friend (TODO 1.506): the host's script asks for the body, waits a frame and starts its state. Both can come here in
// one frame, before the game's task made the body: the state would go on our Sora. It waits, the calls after it too.
bool BodyPending(const Event& e) {
    if (e.op != kOpPlayerCall || !IsBodyState(e.a, e.b) || !g_playerBody.obj ||
        g_frame - g_playerBody.frame >= kBodyWaitFrames)
        return false;
    std::uintptr_t body = 0;
    const bool pending = PlayerObject(&body) != g_playerBody.obj || body == g_playerBody.from;
    g_playerBody.waited |= pending;
    return pending;
}

// Friend: the host's capture can't be done here: our Sora stays Sora, seen again, and the state after it is left out.
void RefuseCapture(const char* name, std::uint32_t object, const char* why) {
    g_captureRefused = g_frame;
    g_fadeBack = true;
    g_playerBody = {};
    ++g_skipped;
    Log("grab sync: the host's %s(%u) not run: %s", name, object, why);
}

// Friend: run one of the host's grab calls on our own Sora.
// Friend: the host's die / card call, run on our own Sora through the game's own script call (see the top).
void ApplyPlayerCall(const Event& e) {
    if (e.a == 1 && e.b == 209) {  // his script kills the player outright: a lethal hit here
        const std::uintptr_t sora = ReadExe<std::uintptr_t>(game::kListHead);
        if (sora && !LethalScript(sora)) PuppetApplyHp(sora, -static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot)), 0);
        ++g_run;
        return;
    }
    auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(e.a, e.b));
    const char* name = WorldCensusTrapName(e.a, e.b);
    if (!fn) {
        ++g_skipped;
        Log("grab sync: the host's %s not run: no such call in our game", name);
        return;
    }
    if (e.a == 1 && e.b == 243 && !StandInWeAreCaptured()) {  // ended already (our down ended it, downed.cpp)
        ++g_skipped;
        Log("grab sync: the host's %s not run: our Sora isn't captured any more", name);
        return;
    }
    const bool state = IsBodyState(e.a, e.b), capture = e.a == 1 && e.b == 242;
    if (state && g_captureRefused && g_frame - g_captureRefused < kRefusedFrames) {
        ++g_skipped;
        Log("grab sync: the host's %s not run: our game refused the capture before it", name);
        return;
    }
    if (state && (!g_playerBody.obj || PlayerObject() != g_playerBody.obj))
        return RefuseCapture(name, g_playerBody.obj, "our player isn't in that body (TODO 1.506)");
    if (state && g_playerBody.waited)
        Log("grab sync: the host's %s waited %llu frames after the capture for our new body (TODO 1.506)", name,
            static_cast<unsigned long long>(g_frame - g_playerBody.frame));
    std::uint64_t args[16] = {};
    for (int i = 0; i < 7; ++i) args[i] = e.args[i];
    __try {
        if (capture) {
            // The change builds the new body from its model, and from our player, unchecked (exe+0x40D000)
            if (!PlayerObject()) return RefuseCapture(name, e.args[0], "we have no player now (TODO 1.506)");
            if (!SpawnSyncModelLoaded(e.args[0]))
                return RefuseCapture(name, e.args[0], "its model isn't loaded here (TODO 1.506)");
            std::uint64_t can[16] = {};
            auto check = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 355));  // trap_player_can_capture_form
            if (check) check(can);
            if (check && !static_cast<std::uint32_t>(can[0]))
                return RefuseCapture(name, e.args[0], "our game says our Sora can't be captured now");
            g_captureRefused = 0;
            std::uintptr_t body = 0;
            const bool same = PlayerObject(&body) == e.args[0];
            g_playerBody = {e.args[0], same ? body : 0, g_frame, false};
            StandInOurCapture();  // before the call: it reads our body as it was
        }
        fn(args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (capture) return RefuseCapture(name, e.args[0], "it failed on our Sora (exception)");
        ++g_skipped;
        Log("grab sync: the host's %s on our Sora failed (exception)", name);
        return;
    }
    ++g_run;
    Log("grab sync: ran the host's %s(%u, %u, ...) on our Sora (the copy lost to %s in the host's game)", name,
        e.args[0], e.args[1], e.netId ? Model(WorldSyncBoundActor(e.netId, e.instance)) : "?");
}

// TODO 1.250 (F726, L1593): with a capture source on (actor+0x2B8), the game's fall and land handlers
// (exe+0x3CB8B0, exe+0x3CB940) play our Sora's fall / land motion from that source without checking it has one
// (exe+0x3C7190), and one it lacks faults at exe+0x3A648A. A belt jump leaves land 2, which the belt's set has no
// entry for: the host's script leaves the same on the copy, and our replay lands it a playback delay late, on a Sora
// that may be in the air. So after each replayed call a fall / land motion the source lacks becomes -1, the game's
// "none" that both handlers skip; their own set's 4 / 5 and the source's own motions stay. Nothing is kept.
std::uint32_t g_captureMotionsCleared = 0;

bool SetHasMotion(std::uintptr_t set, std::int32_t motion) {
    std::int32_t n = 0;
    std::uint32_t handle = 0;
    return motion >= 0 && ReadAny(set + 4, &n) && motion < n &&
           ReadAny(set + 0x10 + 16 * static_cast<std::uintptr_t>(motion) + 8, &handle) && DecodeHandle(handle);
}

void ClearMissingCaptureMotions(std::uintptr_t sora) {
    std::uintptr_t set = 0;
    std::int32_t motion = -1;
    if (!sora || !ReadAny(sora + game::kActorMotionBank, &set) || !set || !ReadAny(sora + game::kActorMotion, &motion))
        return;
    static bool warned = false;
    if (!SetHasMotion(set, motion)) {  // the motion it plays from there must be in it, else this read of it is wrong
        if (!warned) {
            warned = true;
            Log("grab sync: our Sora's capture source %p has no entry for its own motion %d: its fall / land motions "
                "left as they are", reinterpret_cast<void*>(set), motion);
        }
        return;
    }
    const struct {
        std::uintptr_t at;
        std::int32_t own;  // the value the handler plays from the actor's own set
        const char* name;
    } kinds[] = {{kFallMotion, 4, "fall"}, {kLandMotion, 5, "land"}};
    for (const auto& k : kinds) {
        std::int32_t v = -1;
        if (!ReadAny(sora + k.at, &v) || v < 0 || v == k.own || SetHasMotion(set, v)) continue;
        *reinterpret_cast<volatile std::int32_t*>(sora + k.at) = -1;
        if (g_captureMotionsCleared++ < 20)
            Log("grab sync: our Sora's %s motion %d isn't in its capture source %p (motion %d): set to -1 (TODO 1.250)",
                k.name, v, reinterpret_cast<void*>(set), motion);
    }
}

// A rider put on a parent that doesn't carry yet (see the top): its attach flag bit 0 cleared so the game keeps it on,
// set back once the parent carries or after kCarryWaitFrames. The rider is the host's copy (GrabSyncAfterCall) or the
// friend's Sora (Apply's attach). Kept across frames: the same objects while the rider, found again each frame, still
// holds that parent handle and the actor there has the same object row; a detach, a let go or a new attach ends it.
struct CarryWait {
    std::uintptr_t rider, row;
    std::uint32_t parent;
    std::uint64_t frame;
} g_carryWait{};

std::uintptr_t Rider() { return g_host ? PuppetCloneActor() : ReadAt<std::uintptr_t>(ExeBase() + game::kListHead); }
const char* RiderName() { return g_host ? "the copy" : "our Sora"; }

void HoldOn(std::uintptr_t rider, std::uintptr_t parent) {
    g_carryWait = {};  // a new attach writes its own flags
    std::uintptr_t row = 0;
    std::uint32_t h = 0, flags = 0;
    if (!rider || !parent || !ReadAny(rider + game::kActorParent, &h) || DecodeHandle(h) != parent ||
        !ReadAny(parent + game::kObjRow, &row) || !ReadAny(parent + game::kActorMotionFlags, &flags) || (flags & kCarrying))
        return;
    *reinterpret_cast<std::uint8_t*>(rider + kAttachFlags) &= ~1;
    g_carryWait = {rider, row, h, g_frame};
    Log("grab sync: %s goes on our %s before it carries (+0x18C bit 15 clear): kept on until it does (F735)", RiderName(),
        Model(parent));
}

void KeepRiderOn() {
    CarryWait w = g_carryWait;
    std::uintptr_t rider = Rider(), row = 0;
    std::uint32_t h = 0, flags = 0;
    std::uintptr_t parent = rider == w.rider && ReadAny(rider + game::kActorParent, &h) && h == w.parent ? DecodeHandle(h) : 0;
    if (!parent || !ReadAny(parent + game::kObjRow, &row) || row != w.row || !ReadAny(parent + game::kActorMotionFlags, &flags)) {
        g_carryWait = {};  // taken off or put on something else: its own flags now, left alone
        Log("grab sync: %s left its parent while it waited for it to carry: its attach flags left as they are", RiderName());
        return;
    }
    auto waited = static_cast<unsigned long long>(g_frame - w.frame);
    if (!(flags & kCarrying) && waited < kCarryWaitFrames) return;
    *reinterpret_cast<std::uint8_t*>(rider + kAttachFlags) |= 1;
    g_carryWait = {};
    if (flags & kCarrying)
        Log("grab sync: %s kept on our %s %llu frames until it carried: its attach flag back", RiderName(), Model(parent),
            waited);
    else
        Log("grab sync: our %s doesn't carry after %llu frames: %s's attach flag back, the game drops it", Model(parent),
            waited, RiderName());
}

void ShotCheckStart(const Event& e);  // below

// Friend (TODO 1.82 Part 2, F1004-F1007): the host's scope view (1/281 begin, 1/283 end) runs here on our actor bound
// to its owner, at the playback time and in the grab stream's order: after the host's scene camera before it ends, as
// there. The game keeps that actor as a raw pointer and reads it every frame unchecked (L2162), so ours is kept with its
// object row and the scope ended (1/283, which acts only in the scope's camera mode: safe at any time) when it is freed
// (GrabSyncOnActorFree), leaves the actor list, changes object, or the room changes (ScopeStillThere).
constexpr std::uint64_t kTagAddr = 0x52444140ull << 32;  // a script value's tag for an address ("@ADR")
std::uintptr_t g_scopeActor = 0, g_scopeRow = 0;
std::uint32_t g_scopeEpoch = 0;  // the load epoch it began in
const char* g_scopeModel = "?";  // its name at the start (the exe's object table): no read through a stale actor
std::uint32_t g_scopeLogs = 0;

std::uint32_t RoomNow() {
    std::uint16_t room = 0;
    ReadAny(ExeBase() + game::kNow, &room);
    return room | 0x10000u;
}

// The game's end_scope: acts only in the scope's camera mode and writes its static camera struct only (L2162), so it is
// safe whether or not a scope runs here.
bool RunEndScope() {
    const auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 283));
    if (!fn) return false;
    std::uint64_t args[16] = {};
    __try {
        fn(args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void EndScope(const char* why) {
    if (!g_scopeActor) return;
    const char* model = g_scopeModel;
    g_scopeActor = g_scopeRow = 0;
    const bool ran = RunEndScope();
    if (g_scopeLogs++ < 40) Log("grab sync: scope ended here on our %s (%s)%s", model, why, ran ? "" : ": its end call failed");
}

// Each frame (friend): our scope actor is still the one we started it on.
void ScopeStillThere() {
    if (!g_scopeActor) return;
    std::uintptr_t row = 0;
    if (live::RoomEpoch() != g_scopeEpoch) EndScope("the room changed or reloaded");
    else if (!live::Listed(g_scopeActor)) EndScope("our actor is no longer listed");
    else if (!ReadAny(g_scopeActor + game::kObjRow, &row) || row != g_scopeRow) EndScope("another object at our actor's address");
}

void ApplyScope(const Event& e) {
    if (e.op == kOpScopeEnd) {
        if (!g_scopeActor) {  // ended anyway: a scope our game began itself, its actor's own end since dropped (review)
            const bool ran = RunEndScope();
            if (g_scopeLogs++ < 40) Log("grab sync: the host's scope end: no scope of ours running (end run: %d)", ran);
            return;
        }
        ++g_run;
        EndScope("the host's scope end");
        return;
    }
    const std::uintptr_t by = e.netId ? WorldSyncBoundActor(e.netId, e.instance) : 0;
    const std::uint32_t h = by ? HandleOf(by) : 0;
    std::uintptr_t row = 0;
    const auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 281));
    if (!by || !h || DecodeHandle(h) != by || !ReadAny(by + game::kObjRow, &row) || !fn) {
        ++g_skipped;
        if (g_scopeLogs++ < 40)
            Log("grab sync: the host's scope begin (host#%u) not run: %s", e.netId,
                !by ? "no actor of ours bound to its owner" : "no handle for ours");
        return;
    }
    if (g_scopeActor && g_scopeActor != by) EndScope("a new scope on another actor");
    std::uint64_t args[16] = {kTagAddr | h, e.raw};
    __try {  // the game's begin_scope on our bound actor (L2162)
        fn(args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ++g_skipped;
        Log("grab sync: the host's scope begin on our %s failed (exception)", Model(by));
        return;
    }
    g_scopeActor = by, g_scopeRow = row, g_scopeEpoch = live::RoomEpoch(), g_scopeModel = Model(by);
    WorldMirrorScopeStarted();  // the host's zoom, close-up and target that came before our begin
    ++g_run;
    if (g_scopeLogs++ < 40) Log("grab sync: scope starts here on our %s (distance bits 0x%X)", Model(by), static_cast<std::uint32_t>(e.raw));
}

// Friend (TODO 1.86, F1008, F1010): the host's script fade on a Sora runs on ours of it, at the playback time, after
// that Sora's motion has faded it here too. Found from the game's pointers at this moment: nothing kept.
std::uint32_t g_soraFadeLogs = 0;
void ApplySoraFade(const Event& e, std::uintptr_t sora) {
    const std::uintptr_t target = e.a == 1 ? sora : e.a == 2 ? PuppetCloneActor() : 0;
    const std::uint32_t h = target && live::Listed(target) ? HandleOf(target) : 0;
    const auto fn = (e.b == 19 || e.b == 20) ? reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, e.b)) : nullptr;
    if (!h || DecodeHandle(h) != target || !fn) {
        ++g_skipped;
        if (g_soraFadeLogs++ < 40)
            Log("grab sync: the host's fade %s on %s not run: %s", e.b == 19 ? "out" : "in",
                e.a == 1 ? "our Sora" : "its Sora's copy here", !target ? "no such Sora here" : "no handle for it");
        return;
    }
    std::uint64_t args[16] = {kTagAddr | h, e.raw};
    __try {  // the game's sysobj fade: sets the actor's fade speed (F81)
        fn(args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ++g_skipped;
        Log("grab sync: the host's fade 1/%d on our Sora failed (exception)", e.b);
        return;
    }
    ++g_run;
    if (g_soraFadeLogs++ < 40)
        Log("grab sync: ran the host's fade %s (%u) on %s", e.b == 19 ? "out" : "in", static_cast<std::uint32_t>(e.raw),
            e.a == 1 ? "our Sora" : "its Sora's copy here");
}

bool NeedsGrabber(std::uint8_t op) {
    return op == kOpCapture || op == kOpAttach || op == kOpCamera || op == kOpJump || op == kOpSysJump;
}

void Apply(const Event& e) {
    std::uintptr_t exe = ExeBase();
    std::uintptr_t sora = ReadAt<std::uintptr_t>(exe + game::kListHead);
    if (e.op == kOpScopeBegin || e.op == kOpScopeEnd) {  // no Sora of ours needed
        ApplyScope(e);
        return;
    }
    if (e.op == kOpSoraFade) {
        ApplySoraFade(e, sora);
        return;
    }
    if (e.op == kOpRelease) {
        EndStream("let go");
        g_letGoMs = e.ms;
        g_ownPlaceOurs = 0, g_rideSpeed = 0.0f;
    }
    if (e.op == kOpOwnPlace) {
        g_ownPlaceOurs = e.a;
        g_ownPlaceOursFrame = g_frame;
        EndStream("the host's grab leaves our Sora moving: our game places it");
        if (Logs())
            Log("grab sync: the host's grab leaves our Sora moving (%s): our game places it, the host's copy follows",
                e.a == 2 ? "a ride we steer" : e.a == 3 ? "a jump both make" : "a die or card");
        return;
    }
    if (e.op == kOpRideSpeed) {  // our ride's speed (GrabSyncRideSteerOurs), 0 = its steering ended
        if (e.v[0] > 0.0f && !(g_rideSpeed > 0.0f)) g_rideTraces = 0;  // a new ride: its own trace lines
        if (Logs() && (e.v[0] > 0.0f) != (g_rideSpeed > 0.0f))
            Log("grab sync: the host's ride speed %.1f: %s", e.v[0], e.v[0] > 0.0f ? "our stick steers our ride"
                                                                             : "our ride's steering ended");
        g_rideSpeed = e.v[0];
        g_rideSpeedFrame = g_frame;
        return;
    }
    if (e.op == kOpHover) {  // the ride's hover (1/73's body, L2204): its move mode on our Sora too
        float factor, v[4];
        std::memcpy(&factor, &e.a, sizeof(factor));
        std::memcpy(v, e.v, sizeof(v));
        for (float& x : v)
            if (x != x) x = 0.0f;  // as the game's own trap does (exe+0x42D010)
        bool run = g_ownPlaceOurs == 2 && sora &&
                   KnownCode(game::kHover, game::kHoverBytes, sizeof(game::kHoverBytes), g_hoverKnown);
        __try {
            if (run) reinterpret_cast<PFN_Hover>(exe + game::kHover)(sora, v, factor);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            run = false;
            Log("grab sync: the host's ride hover on our Sora failed (exception)");
        }
        if (Logs()) Log("grab sync: the host's ride hover (%.2f) %s", factor, run ? "run on our Sora" : "not run: not our ride");
        return;
    }
    if (e.op == kOpPlayerCall) {
        ApplyPlayerCall(e);
        return;
    }
    if (e.op == kOpWatch) {
        std::uintptr_t watched = e.a == 1 ? sora : e.a == 2 ? PuppetCloneActor()
                                 : e.netId ? WorldSyncBoundActor(e.netId, e.instance) : 0;
        if (!watched) {
            ++g_skipped;
            if (Logs()) Log("grab sync: the host's camera watch (host#%u, kind %d) not run: no such actor of ours", e.netId, e.a);
            return;
        }
        __try {
            alignas(8) std::uint32_t target[6] = {};  // 24 bytes as the game's own: exe+0x176310 reads +0x10 too
            reinterpret_cast<PFN_Ptr>(exe + game::kTargetInit)(target);
            reinterpret_cast<PFN_WatchSet>(exe + game::kTargetSet)(target, watched, 0);
            reinterpret_cast<PFN_Ptr>(exe + kWatch)(target);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ++g_skipped;
            Log("grab sync: the host's camera watch on our %s failed (exception)", Model(watched));
            return;
        }
        ++g_run;
        if (Logs()) Log("grab sync: ran the host's camera watch on our %s", e.a == 1 ? "Sora" : Model(watched));
        return;
    }
    std::uintptr_t by = e.netId ? WorldSyncBoundActor(e.netId, e.instance) : 0;
    // The jump and lift too: the grab motions, attach and lift after them need our grabber, and a jump left alone
    // stood our Sora in its motion 3 until a hit (bench 2026-10-31 20:47:44, the robot killed in our game).
    bool needsBy = NeedsGrabber(e.op);
    const char* op = e.op < sizeof(kOpNames) / sizeof(kOpNames[0]) ? kOpNames[e.op] : "?";
    // A grabber killed with the host's still runs the host's calls on our Sora while it dies (its brain is on for its
    // death): the Aerial Knocker's Rapid Blow drop (capture 254) comes as it fades out, and left our Sora in the strike
    // pose (F740, TODO 1.256).
    bool dying = false;
    if (!by && needsBy && e.netId && (by = WorldSyncDyingActor(e.netId, e.instance)) != 0) {
        dying = true;
        if (Logs()) Log("grab sync: the host's %s runs on our %s, killed with the host's and still dying", op, Model(by));
    }
    if (!sora || (needsBy && (!by || (!dying && !WorldSyncSkipsBrain(by))))) {
        ++g_skipped;
        if (e.op == kOpRelease) g_flown = false, g_dirSet = false, g_leftGrab = false;  // a let go not run: not kept into the next grab
        if (Logs())
            Log("grab sync: the host's %s (host#%u) not run: %s", op, e.netId,
                !sora ? "no Sora of ours" : "no enemy of ours bound to the grabber");
        return;
    }
    MotionMirrorMute(true);
    __try {
        switch (e.op) {
            case kOpIdle:  // not a release: Cerberus calls it right after each grab's first capture too (F492)
                reinterpret_cast<PFN_Actor>(exe + kStopAction)(sora);
                reinterpret_cast<PFN_SetAction>(exe + kSetAction)(sora, 0);
                g_flown = false;  // action 0 ends a fly
                break;
            case kOpFly: {  // trap_obj_fly's body on our Sora: no gravity or floor while its grab motions play
                float factor, v[4];
                std::memcpy(&factor, &e.a, sizeof(factor));
                std::memcpy(v, e.v, sizeof(v));
                for (float& x : v)
                    if (x != x) x = 0.0f;  // as the game's own trap does (exe+0x42EEC0)
                const bool run = KnownCode(game::kFly, game::kFlyBytes, sizeof(game::kFlyBytes), g_flyKnown);
                if (run) reinterpret_cast<PFN_Hover>(exe + game::kFly)(sora, v, factor);
                if (run) std::memcpy(g_flyV, v, sizeof(v)), g_flyFactor = factor;
                if (run) g_flownOn = sora;
                g_flown = g_flown || run;
                if (Logs())
                    Log("grab sync: the host's fly %s", run ? "run on our Sora" : "not run: unknown code there");
                break;
            }
            case kOpPlaceTrans: {  // trap_obj_set_pos_trans's body: a scene's start puts our Sora there at once (a
                                   // cylinder's jump draws its path from there, TODO 1.171), not eased by held places
                if (g_stream.writes && static_cast<std::int32_t>(g_stream.usedMs - e.ms) > 0) {  // late: as below
                    MotionMirrorMute(false);
                    ++g_skipped;
                    Log("grab sync: the host's teleport came after our held writes passed it: left out");
                    return;
                }
                float v[4];
                std::memcpy(v, e.v, sizeof(v));
                for (float& x : v)
                    if (x != x) x = 0.0f;  // as the game's own trap does (exe+0x42B900)
                const bool run =
                    KnownCode(game::kSetPosTrans, game::kSetPosTransBytes, sizeof(game::kSetPosTransBytes),
                              g_setPosTransKnown);
                if (run) {  // the held stream's base from here, as a script place's: its next write put it back
                    reinterpret_cast<PFN_Vec>(exe + game::kSetPosTrans)(sora, v);  // (Data Xigbar's grab, review)
                    std::memcpy(g_stream.wrote, reinterpret_cast<const float*>(sora + 0x640 + 0x30),
                                sizeof(g_stream.wrote));
                    g_stream.wroteAngle = *reinterpret_cast<const float*>(sora + 0x640 + 0x4C);
                    g_stream.based = true;
                    g_cutMs = e.ms ? e.ms : 1;
                    std::memcpy(g_cutPos, v, sizeof(g_cutPos));
                }
                if (Logs())
                    Log("grab sync: the host's teleport to (%.0f, %.0f, %.0f) %s", v[0], v[1], v[2],
                        run ? "run on our Sora" : "not run: unknown code there");
                break;
            }
            case kOpCapture: {
                float blend;  // the script's float, sent as its bits
                std::memcpy(&blend, &e.b, sizeof(blend));
                auto* place = reinterpret_cast<float*>(sora + 0x640 + 0x30);  // actor+0x670
                float before[3];
                std::memcpy(before, place, sizeof(before));
                g_dirTraceUntil = g_frame + 12;
                DirTrace(sora, "before the capture: motion, 0", static_cast<float>(e.a));
                g_ourRcGrab = g_ourRcFrame && g_frame - g_ourRcFrame < kRcToGrabFrames;
                KeepOursRiding(sora);
                reinterpret_cast<PFN_Capture>(exe + game::kCapture)(by + 0x158, sora, e.a, blend);
                DirTrace(sora, "after the capture");
                g_captureFrame = g_frame;
                g_captureMs = InGrabMotion(sora) ? (e.ms ? e.ms : 1) : 0;
                g_leftGrab = false, g_inGrabFrames = 0;
                g_captureBank = ReadAt<std::uintptr_t>(sora + game::kActorMotionBank);
                g_captureMotion = ReadAt<std::int32_t>(sora + game::kActorMotion);
                g_capturedNet = WorldSyncBoundTo(by, &g_capturedInstance);
                // The capture puts the place on the motion's anchor, and this frame's update would draw it there before
                // our held write (F560: one frame 471 off on Phil One-Two). With a held stream coming, the place goes
                // back where the update would have started from: our last held write, or where it was, or the host's
                // script's place just before it (kOpScriptPlace).
                // Attached (the steamboat's hook holds our Sora on its bone): the place is its parent's own, back as it
                // was; the stream's last write there hung our Sora 900 off the hook (your run, 2026-11-15).
                if (DecodeHandle(ReadAt<std::uint32_t>(sora + game::kActorParent))) {
                    std::memcpy(place, before, sizeof(before));
                } else if (g_cutMs) {
                    // After the host's script place or teleport (and its facing, part A) our Sora stood and faced as the
                    // copy did, so this capture's anchor is the copy's own: our update puts our Sora there in this frame
                    // (F1129), where the host's shot finds it. Putting it back pulled it to the script's place: the
                    // friend's Facedown camera was framed ~7,500 off (TODO 1.367), Hinder's 200 (TODO 1.297). A script
                    // that also moves Sora in this frame by 1/111, not sent (Xaldin's Jump), leaves ours on the anchor
                    // until the held stream's next place. The stream's base is taken from the place after that update
                    // (the rebase in FollowHeldStream), not from the call (F560 isn't relied on).
                    g_stream.based = true;
                    g_stream.rebase = true;
                    g_stream.anchored = true;
                    g_stream.anchorFrame = g_frame;
                    g_stream.anchorCutMs = g_cutMs;
                } else if (g_placeCount) {
                    if (!g_stream.writes) {
                        std::memcpy(g_stream.wrote, before, sizeof(before));
                        g_stream.wroteAngle = *reinterpret_cast<const float*>(sora + 0x640 + 0x4C);
                        g_stream.based = true;
                    }
                    std::memcpy(place, g_stream.wrote, sizeof(g_stream.wrote));
                }
                break;
            }
            case kOpPos: {
                float v[4];
                std::memcpy(v, e.v, sizeof(v));
                reinterpret_cast<PFN_Vec>(exe + kSetPos)(sora, v);
                // The held stream goes on from here: from the capture's put-back before it, its first writes slid our
                // Sora back across the arena and over 6 frames to the middle, where Data Roxas's steal had put both
                // Soras (bench 2026-12-05, TODO 1.375); later writes add their gap to this place too.
                std::memcpy(g_stream.wrote, v, sizeof(g_stream.wrote));
                g_stream.based = true;
                break;
            }
            case kOpDir: {
                float v[4];
                std::memcpy(v, e.v, sizeof(v));
                DirTrace(sora, "before the facing call: its x, z", v[0], v[2]);
                reinterpret_cast<PFN_Vec>(exe + game::kSetDir)(sora, v);
                std::memcpy(g_dirV, v, sizeof(v)), g_dirSet = true;
                DirTrace(sora, "after the facing call");
                // after a script's place, the held stream's next write turns from this facing (its step's own)
                if (g_cutMs) g_stream.wroteAngle = *reinterpret_cast<const float*>(sora + 0x640 + 0x4C);
                break;
            }
            case kOpScriptPlace: {  // the host's script put its held copy there (F568): ours too, as trap_obj_set_pos
                // Came late (a resend): our held writes already used places sampled after it (FollowHeldStream doesn't
                // while it waits in the inbox), so ours stays on the stream; a capture after it is put back on the
                // stream's last write.
                if (g_stream.writes && static_cast<std::int32_t>(g_stream.usedMs - e.ms) > 0) {
                    MotionMirrorMute(false);
                    ++g_skipped;
                    Log("grab sync: the host's script place came after our held writes passed it: left out");
                    return;
                }
                // On a Sora still on its parent the game reads a place as an offset from the bone; the host's game had taken
                // its copy off first (Grand Cross landing, the Living Bone's next motion: drawn up to 4667 off, TODO 1.260).
                if (std::uintptr_t on = DecodeHandle(ReadAt<std::uint32_t>(sora + game::kActorParent))) {
                    reinterpret_cast<PFN_Actor>(exe + kDetach)(sora);
                    g_carryWait = {};
                    g_attachMs = 0;
                    Log("grab sync: our Sora taken off our %s before the host's script place (TODO 1.260)", Model(on));
                }
                // The game's call, not a bare +0x670 write: with the bare write our update drew our Sora ~480 off at
                // the start and once 1568 at the throw (bench 2026-11-14). It rebuilds the draw matrix at once (L332),
                // so until our Sora's update a memory read sees the old grab pose there; the update redraws it.
                float v[4];
                std::memcpy(v, e.v, sizeof(v));
                g_dirTraceUntil = g_frame + 12;  // the trace from the place on, through the capture (TODO 1.367)
                DirTrace(sora, "before the script place");
                reinterpret_cast<PFN_Vec>(exe + game::kPlace)(sora, v);
                std::memcpy(g_stream.wrote, reinterpret_cast<const float*>(sora + 0x640 + 0x30), sizeof(g_stream.wrote));
                g_stream.wroteAngle = *reinterpret_cast<const float*>(sora + 0x640 + 0x4C);
                DirTrace(sora, "after the script place");
                g_stream.based = true;  // the held stream's base from here: its writes, a capture's put-back
                g_cutMs = e.ms ? e.ms : 1;
                std::memcpy(g_cutPos, v, sizeof(g_cutPos));
                break;
            }
            case kOpArenaPlace: {  // the host's script placed its Sora in a changed arena: ours goes there too
                // Kept a minute: not one of an earlier load of the host's room (its number goes up by one a load).
                if (e.netId && static_cast<std::int16_t>(e.instance - WorldSyncHostInstance()) < 0) break;
                float v[4];
                std::memcpy(v, e.v, sizeof(v));
                reinterpret_cast<PFN_Vec>(exe + game::kPlace)(sora, v);
                if (PuppetOurLimitRunning()) break;
                IdleUnlessCarpet(sora, "our Sora placed in the changed arena");
                // In the air as it was placed: the idle action leaves the jump or fall pose on (TODO 1.482).
                if (const auto m = ReadAt<std::int32_t>(sora + game::kActorMotion); m == 3 || m == 4) PuppetSetMotion(sora, 0);
                break;
            }
            case kOpAttach: {
                if (e.raw == 1) {  // our Sora on our grabber's bone: its parent moves it from here (HeldFollow leaves it)
                    reinterpret_cast<PFN_Attach>(exe + kAttach)(sora, by, e.a, e.b);
                    bool side = e.v[0] || e.v[1] || e.v[2];  // a follower's own offset: the host's offsets left out
                    g_attachMs = side ? 0 : (e.ms ? e.ms : 1);
                    g_attachParent = side ? 0 : ReadAt<std::uint32_t>(sora + game::kActorParent);
                    g_attachRow = 0;
                    if (std::uintptr_t on = DecodeHandle(g_attachParent)) ReadAny(on + game::kObjRow, &g_attachRow);
                    if (side) {  // beside the host's Sora on the same parent (FollowerAttach)
                        std::memcpy(reinterpret_cast<float*>(sora + game::kActorPlace), e.v, sizeof(float) * 3);
                        if (Logs()) Log("grab sync: our Sora goes on our %s %.0f to the side of the host's", Model(by), e.v[0]);
                    }
                    if (e.b & 1) HoldOn(sora, by);  // kept on until our grabber carries (see the top)
                    else g_carryWait = {};
                    break;
                }
                reinterpret_cast<PFN_Attach>(exe + kAttach)(by, sora, e.a, e.b);
                AttachedGrabber* slot = nullptr;  // its own entry, else a free one, else the first
                for (AttachedGrabber& g : g_attached)
                    if (!slot && g.netId == e.netId && g.instance == e.instance) slot = &g;
                for (AttachedGrabber& g : g_attached)
                    if (!slot && !g.netId) slot = &g;
                *(slot ? slot : &g_attached[0]) = {e.netId, e.instance};
                break;
            }
            case kOpDetach:
            case kOpRelease:
                if (e.op == kOpRelease || e.b == 0) {  // our Sora off: its flag never put back, no host offsets
                    g_carryWait = {};
                    g_attachMs = 0;
                }
                if (e.op == kOpDetach && e.b == 1) {  // the grabber took itself off the copy: ours off our Sora (F489)
                    if (by && DecodeHandle(ReadAt<std::uint32_t>(by + game::kActorParent)) == sora)
                        reinterpret_cast<PFN_Actor>(exe + kDetach)(by);
                    for (AttachedGrabber& g : g_attached)
                        if (g.netId == e.netId && g.instance == e.instance) g = {};
                    break;
                }
                if (DecodeHandle(ReadAt<std::uint32_t>(sora + game::kActorParent))) reinterpret_cast<PFN_Actor>(exe + kDetach)(sora);
                if (e.op == kOpRelease) {
                    // The host's copy has been free kQuietFrames already: free ours on the next frame (it was 30
                    // frames, which kept the friend's Sora in Data Roxas's steal ~1 s, two-PC run 2026-10-16).
                    g_checkFrame = g_frame + 1;
                    g_releaseFrame = g_frame;
                    g_freeStep = 0;
                    // A grabber the attach left on our Sora: off it, or world sync leaves it there (it doesn't move a
                    // copy attached here while the host's is attached too, and draws this one from our Sora's bone).
                    for (AttachedGrabber& g : g_attached) {
                        std::uintptr_t grabber = g.netId ? WorldSyncBoundActor(g.netId, g.instance) : 0;
                        if (!grabber && g.netId) grabber = WorldSyncDyingActor(g.netId, g.instance);  // F740
                        if (grabber && DecodeHandle(ReadAt<std::uint32_t>(grabber + game::kActorParent)) == sora) {
                            reinterpret_cast<PFN_Actor>(exe + kDetach)(grabber);
                            if (Logs()) Log("grab sync: our %s was still on our Sora at the let go: detached", Model(grabber));
                        }
                        g = {};
                    }
                    // Still in the grab motion (no idle came): freed now, not a frame later, or that frame with no held
                    // place shows our Sora at the motion's anchor (F492).
                    if (InGrabMotion(sora)) FreeGrabMotion(sora);
                    // Only the body that flew: Luxord's fly, then his die or card in its place (code review)
                    else if (g_flown && sora == g_flownOn && !g_leftGrab && !StandInWeAreCaptured())
                        IdleUnlessCarpet(sora, "our Sora, still flying at the let go (no idle came)");
                    g_flown = false, g_dirSet = false;
                    g_releaseTrace = 12;
                    // The facing it's held in becomes the one the game turns it to: a script's own turn (1/4) reached only
                    // the host's copy, and our Sora turned back to where it faced before (the carousel, TODO 1.245).
                    // Not once our own game broke the grab off: it turns to where our player steers.
                    if (!g_leftGrab)
                        *reinterpret_cast<float*>(sora + game::kActorFacing) = ReadAt<float>(sora + game::kActorEntity + game::kEntityAngle);
                    g_leftGrab = false;
                }
                break;
            case kOpMoveToSpace: {
                float f;
                std::memcpy(&f, &e.a, sizeof(f));
                reinterpret_cast<PFN_MoveToSpace>(exe + kMoveToSpace)(sora, f, e.b != 0);
                break;
            }
            case kOpHitback: {
                float v[4], power;
                std::memcpy(v, e.v, sizeof(v));
                std::memcpy(&power, &e.a, sizeof(power));
                reinterpret_cast<PFN_Hitback>(exe + game::kHitback)(sora, v, power);
                break;
            }
            case kOpJump: {  // as exe+0x42CC80 does it on its actor
                float v[4], f;
                std::memcpy(v, e.v, sizeof(v));
                for (float& x : v)
                    if (x != x) x = 0.0f;  // the game zeroes a NaN
                std::memcpy(&f, &e.b, sizeof(f));
                reinterpret_cast<PFN_JumpStart>(exe + kJumpStart)(sora, v);
                reinterpret_cast<PFN_MotionStep>(exe + game::kSetMotion)(sora + 0x158, e.a, f, 0.0f);
                if (e.raw) {
                    *reinterpret_cast<std::int32_t*>(sora + kFallMotion) = e.a + 1;
                    *reinterpret_cast<std::int32_t*>(sora + kLandMotion) = e.a + 2;
                }
                g_jumpFrame = g_frame;
                g_jumpMotion = e.a;
                break;
            }
            case kOpSysJump: {  // as exe+0x42CC30 does it on its actor
                std::uintptr_t jumper = DecodeHandle(ReadAt<std::uint32_t>(sora + kSysJumper));
                if (!jumper) break;
                auto fn = reinterpret_cast<PFN_SysJump>(ReadAt<std::uintptr_t>(ReadAt<std::uintptr_t>(jumper) + 0x20));
                if (!fn) {  // its jumper or the jumper's table can't be read
                    MotionMirrorMute(false);
                    ++g_skipped;
                    Log("grab sync: the host's %s on our Sora failed (its jumper can't be read)", op);
                    return;
                }
                fn(jumper, sora, e.a);
                break;
            }
            case kOpFallMotion:
            case kOpLandMotion:
                *reinterpret_cast<std::int32_t*>(sora + (e.op == kOpFallMotion ? kFallMotion : kLandMotion)) = e.a;
                break;
            case kOpCamera: {
                char name[8] = {};
                std::memcpy(name, e.name, 4);
                // Research (F486): where our owner and Sora are as the shot starts, against the host's owner.
                const float* o = reinterpret_cast<const float*>(by + 0x70);
                const float* s = reinterpret_cast<const float*>(sora + 0x70);
                float dx = o[0] - e.v[0], dy = o[1] - e.v[1], dz = o[2] - e.v[2];
                if (Logs())
                    Log("grab sync: the host's scene camera '%s' starts: our %s %.0f from the host's (ours (%.0f, %.0f, "
                        "%.0f), the host's (%.0f, %.0f, %.0f)), facing ours %.0f, the host's %.0f deg; our Sora at "
                        "(%.0f, %.0f, %.0f)", name, Model(by), std::sqrt(dx * dx + dy * dy + dz * dz), o[0], o[1], o[2],
                        e.v[0], e.v[1], e.v[2], DrawnAngle(reinterpret_cast<const float*>(by + 0x40)) * 57.29578f,
                        e.v[3] * 57.29578f, s[0], s[1], s[2]);
                reinterpret_cast<PFN_Camera>(exe + kCameraStart)(by, name, e.b == 1 ? sora : e.b == 2 ? by : 0);
                ShotCheckStart(e);
                break;
            }
            case kOpCameraReset:
            case kOpCameraCancel: {  // trap_camera_cancel(flag) ends the scene the camera runs as (L181)
                auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, e.op == kOpCameraReset ? 295 : 223));
                std::uint64_t args[16] = {static_cast<std::uint64_t>(e.a)};
                if (fn) fn(args);
                break;
            }
            case kOpScreen: {
                auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(0, e.a));
                std::uint64_t args[16] = {e.raw};
                if (fn) fn(args);
                break;
            }
            default:
                MotionMirrorMute(false);
                return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        MotionMirrorMute(false);
        ++g_skipped;
        Log("grab sync: the host's %s on our Sora failed (exception)", op);
        return;
    }
    MotionMirrorMute(false);
    ++g_run;
    if (Logs()) {
        if (e.op == kOpMoveToSpace) {
            float f;
            std::memcpy(&f, &e.a, sizeof(f));
            Log("grab sync: ran the host's %s on our Sora (%.0f, %d)", op, f, e.b);
        } else if (e.op == kOpHitback) {
            float power;
            std::memcpy(&power, &e.a, sizeof(power));
            Log("grab sync: ran the host's push on our Sora: direction (%.2f, %.2f, %.2f), strength %g (bits 0x%X)",
                e.v[0], e.v[1], e.v[2], power, static_cast<std::uint32_t>(e.a));
        } else {
            Log("grab sync: ran the host's %s on our Sora%s%s (%d, %d)%s", op, by ? " with our " : "", by ? Model(by) : "",
                e.a, e.b, e.op == kOpAttach && e.raw == 1 ? ": our Sora goes on it" : "");
        }
    }
}

// Friend, log only: a host shot takes its base matrix a frame after it starts (F491), and a base off the host's shows here
// first. It stays as the game takes it: our Sora stands on the capture's own anchor by then (TODO 1.367, 1.297), and the
// rule that set it to our owner's place at the start (TODO 1.321) moved Storm Rider's from a right one (TODO 1.418). The
// owner is found again by world sync's number; the base is only compared with the game's own pointer, read each frame.
struct ShotCheck {
    std::uint16_t netId, instance;
    std::uint64_t frame;  // ours, at the shot's start; 0 = none
    std::uintptr_t base;
};
ShotCheck g_shotCheck = {};
constexpr std::uint64_t kShotBaseFrames = 5;  // the base is taken in the shot's first frame (F491)

bool ReadMatrix(std::uintptr_t at, float* out) {
    for (int i = 0; i < 16; ++i)
        if (!ReadAny(at + 4 * i, &out[i])) return false;
    return true;
}

bool Identity(const float* f) {
    return f[0] == 1.0f && f[5] == 1.0f && f[10] == 1.0f && f[12] == 0.0f && f[13] == 0.0f && f[14] == 0.0f;
}

void ShotCheckStart(const Event& e) {
    g_shotCheck = {};
    std::uintptr_t base = 0;
    float m[16];
    // Not the identity: not a new shot's (F491), the camera didn't start one.
    if (ReadAny(ExeBase() + kShotBase, &base) && base && ReadMatrix(base, m) && Identity(m))
        g_shotCheck = {e.netId, e.instance, g_frame, base};
}

void ShotCheckFrame() {
    if (!g_shotCheck.frame) return;
    std::uintptr_t base = 0, by = WorldSyncBoundActor(g_shotCheck.netId, g_shotCheck.instance);
    float m[16], owner[16];
    if (g_frame - g_shotCheck.frame > kShotBaseFrames || !by || !ReadAny(ExeBase() + kShotBase, &base) ||
        base != g_shotCheck.base || !ReadMatrix(base, m) || !ReadMatrix(by + 0x40, owner)) {
        g_shotCheck.frame = 0;
        return;
    }
    if (Identity(m)) return;  // not taken yet
    g_shotCheck.frame = 0;
    if (Logs())
        Log("grab sync: the host's shot took its base %s (%.0f, %.0f, %.0f): kept",
            Gap(m + 12, owner + 12) < 1.0f ? "from our owner at" : "at", m[12], m[13], m[14]);
}

// Friend: may a host scene camera start now (see the top)? Our owner is found again each frame by world sync's number:
// only the event is kept across frames.
bool ShotReady(Inbound& in) {
    if (!in.due) in.due = g_frame;
    // KH2COOP_TEST_SHOT_WAIT=n (forced-failure runs, TODO 1.418): the shot held n frames first, as the two-PC Break
    // Through that waited 1 frame for its owner and took a shifted base (F1391)
    if (g_testShotWait > 0) {
        auto held = g_frame - in.due;
        if (held < static_cast<std::uint64_t>(g_testShotWait)) return false;
        if (held == static_cast<std::uint64_t>(g_testShotWait))
            Log("grab sync: test: the host's scene camera '%.4s' held %d frames on purpose (KH2COOP_TEST_SHOT_WAIT)",
                in.e.name, g_testShotWait);
    }
    std::uintptr_t by = in.e.netId ? WorldSyncBoundActor(in.e.netId, in.e.instance) : 0;
    if (!by) return true;  // Apply leaves it and says why
    if (in.rode) {
        // Our owner's step ran ahead of the shot (RideAhead): from the next frame, once our owner rides our Sora and
        // our Sora is drawn where and as the host's copy is (the rider turns with it: ours turned 71 deg in a
        // take-back's first 6 frames), the shot takes its base from our riding owner, as the host's did from its own
        // (TODO 1.375). The ride is our owner's parent handle alone: a rider is drawn on our Sora's bone, not at its
        // root (F243); Data Luxord's was 1100 from our Sora's root in both games (one-PC run 2026-12-07, TODO 1.384).
        std::uintptr_t sora = 0;
        std::uint32_t parent = 0, flags = 0;
        const bool rides = ReadAny(ExeBase() + game::kListHead, &sora) && sora &&
                           ReadAny(by + game::kActorParent, &parent) && DecodeHandle(parent) == sora;
        const bool drawn = g_stream.drawnFrame + 1 >= g_frame && g_stream.drawnGap <= kShotNear &&
                           std::fabs(g_stream.drawnTurn) <= kShotTurn;
        auto waited = static_cast<unsigned long long>(g_frame - in.rode);
        if (rides && g_frame > in.rode && drawn) {
            if (Logs())
                Log("grab sync: the host's scene camera '%.4s' waited %llu frames for our %s to ride our Sora as the "
                    "host's copy is drawn", in.e.name, waited, Model(by));
            return true;
        }
        if (waited < kShotWaitFrames) return false;
        const bool carries = sora && ReadAny(sora + game::kActorMotionFlags, &flags) && (flags & kCarrying);
        Log("grab sync: the host's scene camera '%.4s' starts after %llu frames anyway: our %s on our Sora %d (our Sora "
            "carries %d, F735); our Sora drawn %.0f from the host's copy, turned %.0f deg (the held stream's frame %llu, "
            "now %llu; %u writes, %u frames held at a script's place)", in.e.name, waited, Model(by), rides ? 1 : 0,
            carries ? 1 : 0, g_stream.drawnGap, g_stream.drawnTurn, static_cast<unsigned long long>(g_stream.drawnFrame),
            static_cast<unsigned long long>(g_frame), g_stream.writes, g_stream.placed);
        return true;
    }
    // A scene the host linked to the held Sora (b = 1) takes its base from our Sora's draw matrix, not from our owner
    // (F1390): waiting for our owner only let our Sora's first update after the capture change that matrix, and Break
    // Through's shot took a base shifted by (-200, 2200, -2800) (F1391, TODO 1.418). It starts now, as the host's did.
    if (in.e.b == 1) return true;
    float owner = Gap(reinterpret_cast<const float*>(by + 0x70), in.e.v);
    // ... or by its place at the end of the host's frame, against ours (TODO 1.346)
    float place = -1.0f;
    float ours[3], host[3];
    if (in.e.args[3] == 1 && ReadAny(by + game::kActorPlace, &ours[0]) && ReadAny(by + game::kActorPlace + 4, &ours[1]) &&
        ReadAny(by + game::kActorPlace + 8, &ours[2])) {
        std::memcpy(host, in.e.args, sizeof(host));
        place = Gap(ours, host);
    }
    auto waited = static_cast<unsigned long long>(g_frame - in.due);
    if (owner <= kShotNear || (place >= 0.0f && place <= kShotNear)) {
        if (waited && Logs())
            Log("grab sync: the host's scene camera '%.4s' waited %llu frames for our %s", in.e.name, waited, Model(by));
        return true;
    }
    if (waited < kShotWaitFrames) return false;
    Log("grab sync: the host's scene camera '%.4s' starts after %llu frames anyway: our %s %.0f from the host's (by "
        "its place at the host's frame end: %.0f, -1 none sent)", in.e.name, waited, Model(by), owner, place);
    return true;
}

// Friend: a call whose grabber the host's script made in the same step (Groundshaker's path helper, F1034) waits for
// our copy of it, at most kGrabberWaitFrames from its arrival (TODO 1.339): true while it waits. Asking marks that
// grabber wanted, so world sync makes it with no 0.5 s wait. Only the event is kept; the grabber is found by number.
bool GrabberPending(Inbound& in) {
    if (!NeedsGrabber(in.e.op) || !in.e.netId || WorldSyncBoundActor(in.e.netId, in.e.instance) ||
        g_frame - in.frame >= kGrabberWaitFrames || !WorldSyncHostPending(in.e.netId, in.e.instance))
        return false;
    if (!in.due) in.due = g_frame;
    return true;
}

// ... and its end, as the call runs (a camera's due is its shot's wait, not this).
void GrabberWaitLog(const Inbound& in) {
    if (!in.due || in.e.op == kOpCamera || !NeedsGrabber(in.e.op)) return;
    const bool here = WorldSyncBoundActor(in.e.netId, in.e.instance) != 0;
    if (here && !Logs()) return;
    Log("grab sync: the host's %s waited %llu frames for its grabber (host#%u): %s", kOpNames[in.e.op],
        static_cast<unsigned long long>(g_frame - in.due), in.e.netId, here ? "ours is here" : "none came");
}

// Friend (TODO 1.375, 1.384, 1.383; your pick 2026-12-07 'Whole step first'): a scene camera whose owner attaches
// itself to our Sora in the same script step (Data Roxas's take-back; Data Axel's, Larxene's and Luxord's RCs). The
// step's calls after the camera, up to its last attach, run first, in the host's order and in one frame, so our owner
// rides our Sora when the shot takes its base. Behind the camera they waited: Roxas's shot took its base at our owner's
// place before his jump (1.375); with only the owner's attach run ahead, Axel and Larxene went on our Sora before the
// capture made it carry and the game dropped them (F735), and the held stream never started (run 2026-12-07). Each
// grabber those calls need is waited for here, before the scene: the game makes nothing in an event (TODO 1.345), and
// Larxene's new one (F1171) came only after it. Index i is the camera's; the calls run leave the inbox. True once the
// step ran (cam.rode) or when it holds no such attach; false while a grabber is awaited.
bool RideAhead(int i) {
    Inbound& cam = g_inbox[i];
    int last = -1;  // the step's last attach
    bool owner = false;
    for (int j = i + 1; j < g_inboxCount; ++j) {
        const Event& e = g_inbox[j].e;
        // the step ends at the host's next one; a let go or another camera never goes ahead of this camera
        if (static_cast<std::int32_t>(e.ms - cam.e.ms) > static_cast<std::int32_t>(kStepMs) || e.op == kOpCamera ||
            e.op == kOpCameraReset || e.op == kOpCameraCancel || e.op == kOpRelease)
            break;
        if (e.op != kOpAttach) continue;
        last = j;
        owner |= e.raw != 1 && e.netId == cam.e.netId && e.instance == cam.e.instance;
    }
    if (!owner) return true;  // not a rider's step: ShotReady waits for our owner's place
    bool pending = false;
    for (int j = i + 1; j <= last; ++j) pending |= GrabberPending(g_inbox[j]);  // each asked: all wanted at once
    if (pending) return false;
    const int count = last - i;
    for (int k = 0; k < count; ++k) {
        const Inbound next = g_inbox[i + 1];
        std::memmove(&g_inbox[i + 1], &g_inbox[i + 2], (g_inboxCount - i - 2) * sizeof(Inbound));
        --g_inboxCount;
        GrabberWaitLog(next);
        Apply(next.e);
        std::uintptr_t sora = 0;
        if (!ReadAny(ExeBase() + game::kListHead, &sora) || !sora) continue;
        ClearMissingCaptureMotions(sora);
        // A flag-1 rider on our Sora is dropped by the game while our Sora doesn't carry (F735): said, the shot's cap
        // ends its wait (ShotReady)
        std::uintptr_t by = next.e.op == kOpAttach && next.e.raw != 1 && (next.e.b & 1)
                                ? WorldSyncBoundActor(next.e.netId, next.e.instance) : 0;
        std::uint32_t flags = 0;
        if (by && ReadAny(sora + game::kActorMotionFlags, &flags) && !(flags & kCarrying))
            Log("grab sync: our %s goes on our Sora before it carries (+0x18C bit 15 clear): the game may drop it (F735)",
                Model(by));
    }
    cam.rode = g_frame;
    if (Logs())
        Log("grab sync: the host's step of the scene camera '%.4s' ran ahead of it: %d calls, up to its last attach",
            cam.e.name, count);
    return true;
}

}  // namespace

void GrabSyncInit(bool host) {
    g_host = host;
    g_on = EnvInt("KH2COOP_GRAB_SYNC", 1) == 1;
    g_trace = g_on && EnvInt("KH2COOP_GRAB_TRACE", 0) == 1;  // the friend's: its jump trace only
    g_holdCamera = EnvInt("KH2COOP_GRAB_HOLD_CAMERA", 1) == 1;
    g_heldTrace = EnvInt("KH2COOP_HELD_TRACE", 240);
    g_attachGuard = EnvInt("KH2COOP_ATTACH_GUARD", 1) == 1;
    g_heldOffset = EnvInt("KH2COOP_HELD_OFFSET", 1) == 1;
    g_testShotWait = EnvInt("KH2COOP_TEST_SHOT_WAIT", 0);
    g_oldArena = EnvInt("KH2COOP_TEST_OLD_ARENA", 0) == 1;
    g_testOffCarpet = EnvInt("KH2COOP_TEST_COPY_OFF_CARPET", 0);  // TODO 1.315's forced runs
    g_releaseNoBlend = EnvInt("KH2COOP_RELEASE_NOBLEND", 1) == 1;
    g_scriptGrabGuard = EnvInt("KH2COOP_SCRIPT_GRAB_GUARD", 1) == 1;
    g_scriptGrabEnd = EnvInt("KH2COOP_SCRIPT_GRAB_END", 1) == 1;
    g_blockMiss = EnvInt("KH2COOP_TEST_BLOCK_FOLLOW_MISS", 0) == 1;  // TODO 1.387's forced run
    g_flagMiss = EnvInt("KH2COOP_TEST_STRIKE_FLAG_MISS", 0) == 1;     // TODO 1.394's forced run
    g_placeSync = EnvInt("KH2COOP_GRAB_PLACE", 1) == 1;
    if (g_on && !g_placeSync) Log("grab sync: a script's place for the held copy not sent / not followed (GRAB_PLACE=0)");
    if (g_on)
        Log("grab sync: on (%s)", host ? "an enemy's grab of the friend's copy goes to the friend's game"
                                       : "the host's enemies' grabs of our copy play on our Sora");
    if (!host)
        Log("grab sync: enemies the host runs %s", g_scriptGrabGuard ? "grab no Sora with their own script here"
                                                                     : "can grab with their own script here (SCRIPT_GRAB_GUARD=0)");
}

// Host: an enemy's or field object's script swapped the room's parts (36 / 37) and placed a Sora (148) in the same
// frame: the other Sora goes there too (see "Arena changes" at the top). True when it sent the place.
std::uint64_t g_arenaFrame = 0;
std::uintptr_t g_arenaBy = 0;
std::uint32_t g_arenaPlaced = 0;
struct ParkedArena {  // the arena place of this frame (SendParkedArena); a ride drops it (ArenaRide)
    Event e;
    std::uintptr_t by, placed;
    const char* model;  // the exe's object table: outlives the actor
    bool copyPlaced, live;
    bool teleport;      // by 1/217, which goes to the friend for the copy by itself
};
ParkedArena g_arenaParked{};
struct Ride {  // a script carrying the Sora it placed (ArenaRide), until it places the party (RideEndPlace)
    std::uintptr_t by, carried;
    const char* model;
    std::uint32_t epoch;
    std::uint64_t frame;
};
Ride g_ride{};
void BringOtherSora(std::uintptr_t by, std::uintptr_t moved, std::uintptr_t other, std::uintptr_t ours,
                    const std::uint64_t* args, const char* why);
void SendParkedArena();
bool ArenaCall(int index, const std::uint64_t* args) {
    std::uintptr_t by = WorldCensusScriptActor();
    std::uint32_t team = 0;
    __try {
        team = by ? ReadAt<std::uint32_t>(by + game::kActorTeam) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (team != 2 && team != 3 && !WorldSyncIsNpc(by)) return false;
    if (index != 148 && index != 153 && index != 217) {
        g_arenaFrame = g_frame;
        g_arenaBy = by;
        return false;
    }
    if (!g_arenaFrame || by != g_arenaBy || g_frame - g_arenaFrame > 1) return false;
    std::uintptr_t placed = ActorArg(args[0]);
    std::uintptr_t copy = PuppetCloneActor();
    std::uintptr_t ours = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    if (!placed || !copy || !ours || (placed != copy && placed != ours)) return false;
    Event e{};
    if (!ReadVec(args[1], e.v)) return false;
    for (float& f : e.v)
        if (f != f) f = 0.0f;  // the game's trap zeroes what isn't a number
    // The friend's own Sora goes there in both cases: when the copy was placed, its game removed the floor under the
    // friend's Sora too (Data Xigbar two-PC run 2026-10-17 00:17:02, it fell for the rest of the fight).
    std::uint16_t instance = 0;
    e.netId = WorldSyncNetIdOf(by, &instance);
    e.instance = instance;
    e.op = kOpArenaPlace;
    // The copy placed after the player by the same script is a companion's place (an empty party slot answered with the
    // copy): the player's place already goes to both Soras (Xigbar, both moved twice; TODO 1.421)
    if (g_arenaParked.live && by == g_arenaParked.by && placed == copy && PuppetPartyCopyAsked(copy)) return true;
    if (g_arenaParked.live) SendParkedArena();  // a second place this frame: the first goes as before
    g_arenaParked = {e, by, placed, Model(by), placed == copy, true, index == 217};  // sent at the next frame's start (SendParkedArena)
    return true;
}

// Host, at a frame's start: last frame's arena place goes out, unless its script carried that Sora (ArenaRide).
void SendParkedArena() {
    if (!g_arenaParked.live) return;
    g_arenaParked.live = false;
    const ParkedArena& p = g_arenaParked;
    ++g_arenaPlaced;
    if (!(p.teleport && p.copyPlaced)) Queue(p.e);
    std::uintptr_t ours = 0;
    if (p.copyPlaced && ReadAny(ExeBase() + game::kListHead, &ours) && ours) {  // ours goes there too, standing
        __try {
            float v[4];
            std::memcpy(v, p.e.v, sizeof(v));
            reinterpret_cast<PFN_Vec>(ExeBase() + game::kPlace)(ours, v);
            if (!PuppetOurLimitRunning()) IdleUnlessCarpet(ours, "our Sora placed in the changed arena");
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        Log("grab sync: %s changed the arena and placed the friend's copy at (%.0f, %.0f, %.0f): our Sora placed there "
            "too, sent to the friend for its Sora (%u so far)", p.model, p.e.v[0], p.e.v[1], p.e.v[2], g_arenaPlaced);
        return;
    }
    Log("grab sync: %s changed the arena and placed our Sora at (%.0f, %.0f, %.0f): sent to the friend for its Sora "
        "(%u so far)", p.model, p.e.v[0], p.e.v[1], p.e.v[2], g_arenaPlaced);
}

// Host: trap_obj_attach(Sora, its own script's actor, ...) in the frame of that script's arena place of the same Sora:
// a ride (Story Xemnas's elevator F_EH110 carries the player up on its bone, F1095). Nothing would carry the other Sora
// from that place (it fell, F1096): the arena place is dropped, and the ride's end brings it (RideEndPlace).
void ArenaRide(const std::uint64_t* args) {
    const std::uintptr_t by = WorldCensusScriptActor();
    if (!g_arenaParked.live || by != g_arenaParked.by || ActorArg(args[0]) != g_arenaParked.placed ||
        ActorArg(args[1]) != by)
        return;
    g_arenaParked.live = false;
    g_ride = {by, g_arenaParked.placed, g_arenaParked.model, WorldSyncEpoch(), g_frame};
    Log("grab sync: %s carries %s on itself (a ride, TODO 1.366): its arena place not sent; the other Sora comes when "
        "it places the party", g_ride.model, g_arenaParked.copyPlaced ? "the copy" : "our Sora");
}

// Host: the ride's script places a party member (its end puts the party beside the player, L2222): the other Sora comes
// beside the one it carried, as the companions do. Still the same objects: the same room (epoch), the running script's
// actor with the ride's model, the carried Sora still ours or the same copy, within 60 s.
void RideEndPlace(const std::uint64_t* args) {
    if (!g_ride.by) return;
    std::uintptr_t ours = 0;
    const std::uintptr_t by = WorldCensusScriptActor(), copy = PuppetCloneActor(), member = ActorArg(args[0]);
    if (g_ride.epoch != WorldSyncEpoch() || g_frame - g_ride.frame > 3600 || !copy ||
        !ReadAny(ExeBase() + game::kListHead, &ours) || (g_ride.carried != ours && g_ride.carried != copy)) {
        Log("grab sync: %s's ride ended with no party place: the room changed, 60 s went by or a Sora is gone",
            g_ride.model);
        g_ride = {};
        return;
    }
    // shortcut: a ride that places no party member (none exists) leaves the other Sora below; add a fallback at its
    // script's obj_leave if a solo ride shows up.
    if (by != g_ride.by || std::strcmp(Model(by), g_ride.model) != 0 || !member || member == ours || member == copy)
        return;
    const std::uintptr_t moved = g_ride.carried;
    g_ride = {};
    BringOtherSora(by, moved, moved == ours ? copy : ours, ours, args, "a ride's end, TODO 1.366");
}

// EXCEPTION TABLE of 'a script moves only the Sora it took' (the gates: memory 'exceptions-to-general-rules';
// docs/DECISIONS.md 'Exceptions to the general rules'). An RC's jump by such an object moves one Sora across a gap and
// moves the fight on: its RC is gone for the other Sora, left behind (the game's party warp brings only its party).
// A row: that object's jump is made by both Soras (the jump follow below: its calls on the Sora it took are made on the
// other one too, a little to the side; its cameras run in both games), and its party warp brings the other Sora if it
// isn't beside the first by then. Oogie's belts (F_NM130) warp the party too, but the other Sora can walk after them.
// Nothing else may name an object for this: add a row, with why and its TODO number. At 5 rows, stop and rethink.
constexpr const char* kBothJumps[] = {
    // Final Xemnas's cylinder jumps (612 / 619): the jump moves the fight on and the RC is gone for the other, left on
    // the old cylinder (two-copy benches 2026-12-03; your picks 'Warp along', then 'Follow the jump', TODO 1.171).
    "F_EH080",
    "F_EH070",
};
constexpr float kJumpSide = 120.0f;  // the follower's place beside the jumper's path (the two would draw as one)

bool BothJumpRow(std::uintptr_t by) {
    const char* model = by ? Model(by) : "";
    for (const char* m : kBothJumps)
        if (!std::strcmp(model, m)) return true;
    return false;
}

// The jump follow (TODO 1.171, your pick 2026-12-03 'Follow the jump'). When a kBothJumps object's script flies one
// Sora (1/58, its jump's first call) that it holds (hook +0xD48) while the other is up and held by nothing, each of its
// calls on that Sora (fly 1/58, place 1/217, facing 1/79, capture 1/29, its motion's end 1/13, idle 1/74) is made on
// the other one too, through our own call hooks, so grab sync sends the copy's to the friend's game and the world
// mirror our Sora's, as for the script's own. State calls (its act, flags, 'which cylinder', the phase end) run once.
// It ends at that idle, or when the Sora it took is free (its hook thread ended) or something it needs is gone. Kept
// across frames: the object, only compared with the running script's actor; the copy, only compared with
// PuppetCloneActor(); the epoch. Our Sora is read again each time.
struct JumpFollow {
    bool live;
    bool copyLeads;          // the script took the copy; our Sora follows
    std::uint32_t epoch;     // WorldSyncEpoch() at its start
    std::uintptr_t by;       // the row's object: only compared
    std::uintptr_t copy;     // the copy at its start: only compared
    std::uint64_t frame;
    std::uint64_t freeAt;  // after its end: the frame its follower is checked for a capture still playing (0 none)
    std::uint32_t calls, failed;
};
JumpFollow g_jump{};
bool g_inJumpCall = false;  // our own repeat of a call is running (its hooks see it too)
std::uint32_t g_jumpLogs = 0, g_jumpOut = 0;

// The live follow's two Soras now (0 when one is gone or isn't the follow's).
bool JumpSoras(std::uintptr_t& leader, std::uintptr_t& follower) {
    std::uintptr_t ours = 0;
    const std::uintptr_t copy = PuppetCloneActor();
    leader = follower = 0;
    if (!g_jump.live || g_jump.epoch != WorldSyncEpoch() || !copy || copy != g_jump.copy ||
        !ReadAny(ExeBase() + game::kListHead, &ours) || !ours)
        return false;
    leader = g_jump.copyLeads ? copy : ours;
    follower = g_jump.copyLeads ? ours : copy;
    return true;
}

bool JumpFollows(std::uintptr_t by) { return g_jump.live && by && by == g_jump.by && g_jump.epoch == WorldSyncEpoch(); }

void JumpFollowEnd(const char* why) {
    if (!g_jump.live) return;
    if (g_cameraBy == g_jump.by) g_cameraBy = 0;  // its cameras ran in both games: no friend-only shot after it
    if (g_bothBy == g_jump.by) g_bothBy = 0;
    Log("grab sync: jump follow: ended (%s) after %.1f s: %u calls made on %s, %u failed", why,
        (g_frame - g_jump.frame) / 60.0, g_jump.calls, g_jump.copyLeads ? "our Sora" : "the copy", g_jump.failed);
    g_jump.live = false;
    g_jump.freeAt = g_frame + 2;  // its hook comes and goes with the script's; the motion end and idle have run by then
}

// Two frames after a follow's end: the follower has no hook of its own, so a capture still playing on it (an end
// before the script's motion end and idle, or one those didn't end) is freed as CheckSecondCapture does, or it stands
// in that motion until a hit (code review 2026-12-03). Read again: our Sora from the list, the copy only while it is
// the follow's, both only in the follow's room.
void FreeJumpFollower() {
    g_jump.freeAt = 0;
    std::uintptr_t f = 0, hook = 0;
    std::uint32_t flags = 0;
    const std::uintptr_t copy = PuppetCloneActor();
    if (g_jump.epoch != WorldSyncEpoch()) return;
    if (g_jump.copyLeads) {
        if (!ReadAny(ExeBase() + game::kListHead, &f)) return;
    } else {
        f = copy && copy == g_jump.copy ? copy : 0;
    }
    if (!f || !ReadAny(f + game::kActorHook, &hook) || hook || !ReadAny(f + game::kActorMotionFlags, &flags) || !(flags & kCaptured)) return;
    const char* who = g_jump.copyLeads ? "our Sora" : "the copy";
    __try {
        IdleUnlessCarpet(f, "the jump's follower, still in its capture");
        PuppetSetMotion(f, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("grab sync: jump follow: freeing %s from its capture failed (exception)", who);
        return;
    }
    Log("grab sync: jump follow: %s still in its capture 2 frames after the end: freed", who);
}

// Before the game's call on the Sora the script took: the same call on the other Sora (args copied, its actor argument
// swapped), through our hooks. After a facing: the follower moves kJumpSide along it, so the two paths run side by side
// (a cylinder's jump runs across its jumper's facing: to its right, the follower trailed behind on the same line, your
// look 2026-12-03).
// A script's call (table 1) made again on `other` (args copied, its actor argument swapped), through our hooks: grab
// sync sends the copy's to the friend's game, the world mirror our Sora's. -1: `other` has no live handle.
int RepeatOnOther(int index, const std::uint64_t* args, int actorArg, std::uintptr_t other) {
    const std::uint32_t h = HandleOf(other);
    if (!h || DecodeHandle(h) != other) return -1;
    std::uint64_t in[16] = {};
    std::memcpy(in, args, sizeof(std::uint64_t) * 4);
    in[actorArg] = kTagAddr | h;
    g_inJumpCall = true;
    const bool ran = WorldCensusCallHooked(1, index, in);  // its own __try puts the thunk's depth back after a fault
    g_inJumpCall = false;
    return ran ? 1 : 0;
}

void JumpFollowRepeat(int index, const std::uint64_t* args, int actorArg, std::uintptr_t follower) {
    const int ran = RepeatOnOther(index, args, actorArg, follower);
    if (ran < 0) return;
    if (!ran) {
        ++g_jump.failed;
        Log("grab sync: jump follow: %s on %s not made (exception, or the call isn't hooked)",
            WorldCensusTrapName(1, index), g_jump.copyLeads ? "our Sora" : "the copy");
        return;
    }
    ++g_jump.calls;
    if (index == 79) {  // facing (sin, 0, cos) at kActorRotVec
        float f[3] = {}, at[4] = {};
        bool ok = true;
        for (int i = 0; i < 3; ++i) ok = ok && ReadAny(follower + game::kActorRotVec + 4 * i, &f[i]) &&
                                          ReadAny(follower + game::kActorPlace + 4 * i, &at[i]);
        if (ok) {
            at[0] += f[0] * kJumpSide;
            at[2] += f[2] * kJumpSide;
            __try {
                reinterpret_cast<PFN_Vec>(ExeBase() + game::kPlace)(follower, at);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                ok = false;
            }
        }
        if (ok && !g_jump.copyLeads) {  // the copy follows: the friend's game puts its Sora there too (no held places)
            Event e{};
            e.op = kOpPos;
            std::memcpy(e.v, at, sizeof(e.v));
            Queue(e);
        }
    }
    if (g_jumpLogs++ < 40)
        Log("grab sync: jump follow: %s's %s on %s made on %s too", Model(g_jump.by), WorldCensusTrapName(1, index),
            g_jump.copyLeads ? "the copy" : "our Sora", g_jump.copyLeads ? "our Sora" : "the copy");
}

// GrabSyncHolds, table 1: a kBothJumps script's call on a Sora.
void JumpFollowCall(int index, const std::uint64_t* args) {
    if (g_inJumpCall) return;
    const int actorArg = index == 29 ? 1 : 0;
    const std::uintptr_t by = WorldCensusScriptActor(), actor = ActorArg(args[actorArg]);
    if (!by || !actor) return;
    if (!g_jump.live) {
        if (index != 58 || !BothJumpRow(by)) return;
        std::uintptr_t ours = 0, hook = 0, otherHook = 0;
        const std::uintptr_t copy = PuppetCloneActor();
        if (!copy || !ReadAny(ExeBase() + game::kListHead, &ours) || !ours || (actor != ours && actor != copy) ||
            !ReadAny(actor + game::kActorHook, &hook) || !hook)
            return;
        const std::uintptr_t other = actor == ours ? copy : ours;
        PeerPose peer{};
        const bool otherDown = other == copy ? AvatarLinkPeerNow(peer) && peer.downed : DownedIsDown();
        const char* out = otherDown                                             ? "it is down"
                          : !ReadAny(other + game::kActorHook, &otherHook) || otherHook   ? "a script holds it"
                          : StillGrabbed(other)                                 ? "something else holds it"
                                                                                : nullptr;
        if (out) {
            if (g_jumpOut++ < 20)
                Log("grab sync: jump follow: %s stays out of %s's jump: %s (%u so far)",
                    other == copy ? "the copy" : "our Sora", Model(by), out, g_jumpOut);
            return;
        }
        g_jump = {};
        g_jump.live = true;
        g_jump.copyLeads = actor == copy;
        g_jump.epoch = WorldSyncEpoch();
        g_jump.by = by;
        g_jump.copy = copy;
        g_jump.frame = g_frame;
        g_jumpLogs = 0;
        Log("grab sync: jump follow: %s's jump takes %s: %s jumps with it (kBothJumps, TODO 1.171)", Model(by),
            g_jump.copyLeads ? "the copy" : "our Sora", g_jump.copyLeads ? "our Sora" : "the copy");
    }
    std::uintptr_t leader = 0, follower = 0;
    if (by != g_jump.by) return;
    if (!JumpSoras(leader, follower)) return JumpFollowEnd("the room changed, or the copy is gone or was made again");
    if (actor != leader) return;
    JumpFollowRepeat(index, args, actorArg, follower);
    if (index == 74) JumpFollowEnd("its idle: the jump is over");
}

// Each frame (host): the Sora the script took is free (its hook thread ended) or something is gone.
void JumpFollowFrame() {
    if (!g_jump.live) {
        if (g_jump.freeAt && g_frame >= g_jump.freeAt) FreeJumpFollower();
        return;
    }
    std::uintptr_t leader = 0, follower = 0, hook = 0;
    if (!JumpSoras(leader, follower)) return JumpFollowEnd("the room changed, or the copy is gone or was made again");
    if (!ReadAny(leader + game::kActorHook, &hook) || !hook) return JumpFollowEnd("the script let go of the Sora it took");
    if (g_frame - g_jump.frame > kJumpMaxFrames) return JumpFollowEnd("30 s: its end never came");
}

// EXCEPTION TABLE of 'a boss's RC success goes to the player alone' (the gates: memory 'exceptions-to-general-rules';
// docs/DECISIONS.md 'Exceptions to the general rules'). A boss whose RC holds each user in one capture, with one
// 'pressed' flag for both, and whose attack touching a Sora starts one success act on 'the player' (F1222, F1223,
// F1224-F1226). With two Soras the act went to whoever the script called the player, touched or not. A row, by the touches
// of its attack (the boss's attack handler on a Sora: 1/309 names it, 2/25 reads the attack), your picks 2026-12-10:
// - the player is the Sora in its RC the attack touched (one only), until the act's release push;
// - both touched in their RC: the act's block capture and release push (1/13) are made on the other too, its other
//   calls (attack, whiteout, camera) once. The attack's motion goes on through the act (one-player trace: 204 until
//   the act's update ~2.3 s later): a touch on the other one while the boss is still in the motion it had at the
//   block starts its block then (the script, its flag cleared by then, would give it nothing or its combo);
// - the attack touching a Sora out of its RC while the other's runs or blocks: his combo for not pressing, the
//   script's own (your pick 2026-12-11, over pick A's plain hit; TODO 1.394): the row's flag reads 0 for that one
//   handler run (F1230); the boss's block capture is never freed as a second capture (F1266); the combo's thread is
//   told its victim as the player (L2333); the combo's attack spares a blocking Sora as the block's spares the rest;
// - the flag not readable: a plain hit (its id held from the script), with the row's flinch as its kind and reaction
//   (its record's 0 gave none, F1263; at 3 its knockback 0x7FFF reads as none, at 4 as 32767, L2332).
// Nothing else may name a boss for this: add a row, with why and its TODO number. At 5 rows, stop and rethink.
struct BothBlockRow {
    const char* model;
    std::int32_t held;    // the RC's capture of its user
    std::int32_t block;   // the success act's capture of the player
    std::int32_t strike;  // the attack (2/25's id) whose touch starts the act
    std::int32_t clash;   // the attack the act makes against the block (its sparks; in one-player it meets only that)
    std::int32_t clashPc; // ... the pc of its trap_attack_new (the same id also makes the combo for not pressing)
    std::uint8_t flinch;  // the plain hit's kind and reaction (0: the record's own)
    std::int32_t flag;    // the work offset (wp + n) the attack's handler reads: 1 while a press runs (W72, F1230)
    std::int32_t comboHeld, comboThread, comboPc;  // the combo: its capture, its thread's entry (2/20), its attack's pc
};
constexpr BothBlockRow kBothBlocks[] = {
    // Sephiroth's opening RC 664: both Soras block at once (your pick 2026-12-07, how: 2026-12-10; TODO 1.387).
    // 1354: block pc 10613, combo pc 442 (F1228, F1234); flinch 3: his sword hits' reaction (TODO 1.394); the combo:
    // 254, thread 378 (2/20 at pc 714), its 1354 at pc 442 (F1234, L2333)
    {"N_HB630", 252, 253, 1353, 1354, 10613, 3, 72, 254, 378, 442},
};

// The act's block, from its capture to its release push (TODO 1.387). Kept across frames: the boss, only compared
// with the running script's actor; the copy, only compared with PuppetCloneActor(); the epoch. Our Sora is read again
// each time.
struct BlockFollow {
    bool live;
    bool copyLeads;  // the act took the copy
    bool follows;    // the other Sora blocks too
    std::uint32_t epoch;
    std::uintptr_t by, copy;
    std::uint64_t frame;
    std::uint64_t checkAt;  // after its release push: the frame the follower is checked for a block still playing
    std::int32_t block;
    std::int32_t bossMotion;   // the boss's motion at the block: its attack can touch while it plays (read in its run)
    bool pushed;               // the act's release push on the player came
    std::uint64_t capture[4];  // the act's block capture's and push's arguments, made again for a later touch (the
    std::uint64_t push[4];     // boss's script runs then)
};
BlockFollow g_block{};
std::uint32_t g_blockLogs = 0;
constexpr std::uint64_t kBlockMaxFrames = 240;   // 4 s: the boss's motion never changed (one-player: ~2.3 s)
constexpr std::uint64_t kBlockFreeFrames = 150;  // 2.5 s after the push (253 ends ~1.3 s after it, F1204)

// The row boss's attack handler on each Sora: the attack value, only compared, and the frame.
struct StrikeHit {
    std::uint64_t attack;
    std::uint64_t frame;
};
StrikeHit g_strikeHit[2]{};  // [0] our Sora, [1] the copy

int g_strikeAsked = -1;      // the Sora of the boss's last 1/309, until its 2/25
std::uintptr_t g_strikeBy = 0;  // only compared
constexpr std::uint64_t kStrikeFrames = 2;  // touch, the act's capture a frame later, its push the frame after
std::uint64_t g_plainHit[2]{};  // the frame NoteStrikeHit held a plain hit on Sora i: its flinch at the apply after

// The row's flag turned to 0 for one handler run, put back at the boss's next trap call (the flag's address and the
// boss: only compared with the running script's actor before the write; the frame bounds it).
struct FlagHold {
    std::uintptr_t by, addr;
    std::int32_t old;
    std::uint64_t frame;
};
FlagHold g_flagHold{};
constexpr std::uintptr_t kThreadWork = 0x20;  // a script thread's work pointer, wp (F1230)

// GrabSyncHolds, first: the boss's next trap call after the flag's turn puts it back (same frame only).
void PutFlagBack() {
    if (!g_flagHold.addr) return;
    if (g_frame != g_flagHold.frame) {
        Log("grab sync: block follow: the flag's put-back never came in its frame: left at 0");
        g_flagHold = {};
        return;
    }
    if (WorldCensusScriptActor() != g_flagHold.by) return;
    std::int32_t now = -1;
    if (ReadAny(g_flagHold.addr, &now) && now == 0)
        *reinterpret_cast<volatile std::int32_t*>(g_flagHold.addr) = g_flagHold.old;
    g_flagHold = {};
}

// His combo for a Sora that didn't press (TODO 1.394): its victim from his combo capture (after the flag's turn or
// with no press at all), its thread from the row's 2/20 in that frame or the next. Kept across frames: the boss, only compared with the asking actor; the thread, only compared
// with the running one, its +0x60 read again and compared; the victim, compared with our Sora or the copy now; the
// epoch; kComboFrames: the flurry follows its one Sora to its end, ~1.3 s after the capture (F1234). Ended at the
// capture or the hook (benches 2026-12-11), the rest of it went to the presser: 1 hit of 9, and it downed a presser out
// of its block. One per Sora: a strike touching both with no press catches both at once (bench 2026-12-11), each with
// its own thread; a new combo capture of that Sora overwrites its record.
// shortcut: another thread of his reusing the combo thread's slot within kComboFrames would be told the victim too;
// a check of the thread's entry if seen.
struct ComboAsk {
    std::uintptr_t by, victim, thread, owner;
    const BothBlockRow* row;
    bool copy;
    std::uint32_t epoch;
    std::uint64_t frame;
    std::uint32_t told;
};
ComboAsk g_combo[2]{};  // [0] on our Sora, [1] on the copy
int g_comboLast = -1;    // the record of the latest combo capture, until its thread's start
constexpr std::uint64_t kComboFrames = 120;  // 2 s: its flurry ends ~1.3 s after the capture (F1234)

// c's victim while it is still that Sora, within kComboFrames, else 0 and the record dropped.
std::uintptr_t ComboVictim(ComboAsk& c) {
    if (!c.victim) return 0;
    std::uintptr_t now = 0;
    if (c.copy) now = PuppetCloneActor();
    else ReadAny(ExeBase() + game::kListHead, &now);
    if (now && now == c.victim && c.epoch == WorldSyncEpoch() && g_frame - c.frame <= kComboFrames) return now;
    c = {};
    return 0;
}

const BothBlockRow* BothBlockRowOf(std::uintptr_t by);  // below

// GrabSyncAfterCall, host: a row boss's combo capture (1/29, args: grabber, victim, motion) of our Sora or the copy.
void NoteComboCapture(const std::uint64_t* args) {
    const std::uintptr_t by = ActorArg(args[0]), victim = ActorArg(args[1]), copy = PuppetCloneActor();
    const BothBlockRow* row = by ? BothBlockRowOf(by) : nullptr;
    std::uintptr_t ours = 0;
    ReadAny(ExeBase() + game::kListHead, &ours);
    if (!row || static_cast<std::int32_t>(args[2]) != row->comboHeld || !victim || (victim != ours && victim != copy))
        return;
    g_comboLast = victim == copy ? 1 : 0;
    g_combo[g_comboLast] = {by, victim, 0, 0, row, victim == copy, WorldSyncEpoch(), g_frame, 0};
}

// GrabSyncAfterCall, host: a magic thread's start (2/20, args[0] its entry). The row's combo thread started by the
// touch's boss: kept, decoded as NoteCallbackThread does (the result is its wrapper's handle).
void NoteComboThread(const std::uint64_t* args, std::uint64_t result) {
    if (g_comboLast < 0) return;
    ComboAsk& c = g_combo[g_comboLast];
    if (!c.victim || c.thread || WorldCensusScriptActor() != c.by || g_frame - c.frame > 1 ||
        static_cast<std::int32_t>(args[0]) != c.row->comboThread)
        return;
    g_comboLast = -1;
    std::uintptr_t wrapper = DecodeHandle(static_cast<std::uint32_t>(result)), thread = 0, owner = 0;
    std::uint32_t h = 0;
    if (!wrapper || !ReadAny(wrapper, &h) || !h || !(thread = DecodeHandle(h)) || !ReadAny(thread + 0x60, &owner)) {
        Log("grab sync: %s's combo thread %d not kept: its handle didn't decode (the flurry follows the presser)",
            c.row->model, c.row->comboThread);
        return;
    }
    c.thread = thread, c.owner = owner;
}

const BothBlockRow* BothBlockRowOf(std::uintptr_t by) {
    const char* model = by ? Model(by) : "";
    for (const BothBlockRow& row : kBothBlocks)
        if (!std::strcmp(model, row.model)) return &row;
    return nullptr;
}

// A Sora in the row's RC capture by `by` now: its press runs.
bool InRowRc(std::uintptr_t by, const BothBlockRow* row, std::uintptr_t sora, bool copy) {
    std::int32_t motion = -1;
    return sora && GrabSyncCapturing(by, copy) && ReadAny(sora + game::kActorMotion, &motion) && motion == row->held;
}

// The block's window for `by`, the running script's actor (so its motion is read live): from the block capture while
// the boss is still in the motion it had then.
bool InBlockWindow(std::uintptr_t by) {
    std::int32_t motion = -1;
    return g_block.live && by && by == g_block.by && g_block.epoch == WorldSyncEpoch() &&
           g_frame - g_block.frame <= kBlockMaxFrames && ReadAny(by + game::kActorMotion, &motion) &&
           motion == g_block.bossMotion;
}

bool Touched(int i) {
    return !g_blockMiss && g_strikeHit[i].frame && g_frame - g_strikeHit[i].frame <= kStrikeFrames;
}

// Who decides the row attack's touch on Sora i (`me`; `other` the other Sora): the boss's script, our block follow (in
// its RC, in the block's window, on the one the act didn't take), or pick A's plain hit (out of its RC while the
// other's runs or blocks). The hit's apply (GrabSyncStrikeFlinch) and the boss's handler on it (NoteStrikeHit) ask.
enum class StrikeCase { Script, Follow, Plain };
StrikeCase StrikeCaseOf(std::uintptr_t by, const BothBlockRow* row, int i, std::uintptr_t me, std::uintptr_t other,
                        std::uintptr_t copy, bool* lateOut = nullptr) {
    if (g_blockMiss || !me || !other) return StrikeCase::Script;
    const bool late = InBlockWindow(by) && copy == g_block.copy && g_block.copyLeads != (i == 1);
    const bool inRc = InRowRc(by, row, me, i == 1);
    if (lateOut) *lateOut = late;
    if (late ? g_block.follows : (inRc || !InRowRc(by, row, other, i == 0))) return StrikeCase::Script;
    return late && inRc ? StrikeCase::Follow : StrikeCase::Plain;
}

// GrabSyncHolds, host: 1/309 or 2/25 by a kBothBlocks boss. True: hold the 2/25 (its script reads id 0).
bool NoteStrikeHit(int table, const std::uint64_t* args) {
    static bool inside = false;  // our own 2/25 below comes through here again
    const std::uintptr_t by = WorldCensusScriptActor();
    const BothBlockRow* row = BothBlockRowOf(by);
    if (inside || !row) return false;
    std::uintptr_t ours = 0;
    const std::uintptr_t copy = PuppetCloneActor();
    ReadAny(ExeBase() + game::kListHead, &ours);
    if (table == 1) {  // its target may come tagged 0x3F3F3F40 (F1008): matched by its handle
        const std::uintptr_t who = DecodeHandle(static_cast<std::uint32_t>(args[0]));
        g_strikeAsked = !who ? -1 : who == ours ? 0 : who == copy ? 1 : -1;
        g_strikeBy = by;
        return false;
    }
    const int i = g_strikeAsked;
    g_strikeAsked = -1;
    if (i < 0 || by != g_strikeBy) return false;
    g_strikeHit[i] = {args[0], g_frame};
    const std::uintptr_t me = i ? copy : ours, other = i ? ours : copy;
    bool late = false;
    const StrikeCase how = StrikeCaseOf(by, row, i, me, other, copy, &late);
    if (how == StrikeCase::Script) return false;
    std::uint64_t in[16] = {};
    in[0] = args[0];
    inside = true;
    const bool ran = WorldCensusCallHooked(2, 25, in);
    inside = false;
    if (!ran || static_cast<std::int32_t>(in[0]) != row->strike) return false;
    const char* who = i ? "the copy" : "our Sora";
    if (how == StrikeCase::Follow) {
        g_block.follows = true;
        const int made = RepeatOnOther(29, g_block.capture, 1, me);
        const int pushed = made > 0 && g_block.pushed ? RepeatOnOther(13, g_block.push, 0, me) : 0;
        if (g_block.pushed) g_block.checkAt = g_frame + kBlockFreeFrames;
        Log("grab sync: block follow: %s's attack %d touched %s in its RC %.2f s after the act took %s: its block %s%s",
            Model(by), row->strike, who, (g_frame - g_block.frame) / 60.0, i ? "our Sora" : "the copy",
            made > 0 ? "made now" : "not made (no handle, or an exception)",
            !g_block.pushed ? "" : pushed > 0 ? ", its release push too" : ", its release push not made");
        return true;
    }
    // Out of its RC: his combo for not pressing, the script's own (your pick 2026-12-11, TODO 1.394). Its flag (wp +
    // row->flag, of the thread running this handler) reads 0 until the handler's next trap call, after the flag's check.
    std::uintptr_t wp = 0;
    std::int32_t flag = -1;
    const std::uintptr_t thread = WorldCensusScriptThread();
    const bool read =
        !g_flagMiss && thread && ReadAny(thread + kThreadWork, &wp) && wp && ReadAny(wp + row->flag, &flag);
    if (read && flag != 0) {
        __try {
            *reinterpret_cast<volatile std::int32_t*>(wp + row->flag) = 0;
            g_flagHold = {by, wp + row->flag, flag, g_frame};
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_flagHold = {};
        }
    }
    if (!read) g_plainHit[i] = g_frame;  // its damage is already applied, the script reads id 0
    static std::uint32_t told = 0;
    if (told++ < 20)
        Log("grab sync: block follow: %s's attack %d touched %s out of its RC while %s's RC %s: its flag W%d read %d%s "
            "(TODO 1.394; %u so far)", Model(by), row->strike, who, i ? "our Sora" : "the copy",
            late ? "blocks" : "runs", row->flag, flag,
            !read ? ": not readable, a plain hit instead" : flag ? ", 0 for this run: his combo" : ": his combo", told);
    return !read;
}

// The world census after a trap_sysobj_player (1/3) asked by `asker`, host: his combo's thread is told its victim
// (L2333), not the presser the boss's other asks get.
void GrabSyncComboPlayer(std::uintptr_t asker, std::uint64_t* answer) {
    if (!g_on || !g_host) return;
    const std::uintptr_t thread = WorldCensusScriptThread();
    for (ComboAsk& c : g_combo) {
        if (!c.thread || asker != c.by || thread != c.thread) continue;
        std::uintptr_t owner = 0;
        const std::uintptr_t victim = ReadAny(c.thread + 0x60, &owner) && owner == c.owner ? ComboVictim(c) : 0;
        const std::uint32_t h = victim ? HandleOf(victim) : 0;
        if (!h) {
            c = {};
            return;
        }
        *answer = kTagAddr | h;
        if (c.told++ == 0)
            Log("grab sync: %s's combo thread %d asked for the player: told %s, its victim (TODO 1.394)", c.row->model,
                c.row->comboThread, c.copy ? "the copy" : "our Sora");
        return;
    }
}

// Host, from the game's hit apply (puppet.cpp HookApplyHit, before anything reads the hit's reaction): pick A's plain
// hit of a row's strike gets the row's flinch (TODO 1.394). Returns that kind and reaction, 0 to leave the hit alone.
// Read now from the hit: its attacker, its attack's record, the two Soras; nothing kept.
std::uint8_t GrabSyncStrikeFlinch(std::uintptr_t victim, std::uintptr_t hit) {
    if (!g_on || !g_host || !CoopActive() || !victim || !hit) return 0;
    std::uint32_t attacker = 0, record = 0, flags = 0;
    std::uint8_t kind = 0xFF;
    std::uint16_t id = 0;
    if (!ReadAny(hit + 0x18, &flags) || (flags & 2) || !ReadAny(hit + 0x27, &kind) || kind != 0 ||
        !ReadAny(hit + 0x10, &attacker) || !ReadAny(hit + 0x20, &record))
        return 0;  // applied already, or a reaction of its own
    const std::uintptr_t by = DecodeHandle(attacker), data = DecodeHandle(record);
    const BothBlockRow* row = by ? BothBlockRowOf(by) : nullptr;
    if (!row || !row->flinch || !data || !ReadAny(data + 2, &id) || id != row->strike) return 0;
    // only the plain hit NoteStrikeHit held (the flag not readable): his combo's touch keeps its own
    std::uintptr_t ours = 0;
    const std::uintptr_t copy = PuppetCloneActor();
    ReadAny(ExeBase() + game::kListHead, &ours);
    const int i = victim == ours ? 0 : copy && victim == copy ? 1 : -1;
    if (i < 0 || g_frame - g_plainHit[i] > 1 ||
        StrikeCaseOf(by, row, i, i ? copy : ours, i ? ours : copy, copy) != StrikeCase::Plain)
        return 0;
    static std::uint32_t given = 0;
    if (given++ < 20)
        Log("grab sync: %s's attack %d on %s, a plain hit: flinch %u given (TODO 1.394, your pick 2026-12-10; %u so far)",
            row->model, row->strike, i ? "the copy" : "our Sora", row->flinch, given);
    return row->flinch;
}

// The follow's two Soras now (false when one is gone or isn't the follow's).
bool BlockSoras(std::uintptr_t& leader, std::uintptr_t& follower) {
    std::uintptr_t ours = 0;
    const std::uintptr_t copy = PuppetCloneActor();
    leader = follower = 0;
    if (g_block.epoch != WorldSyncEpoch() || !copy || copy != g_block.copy || !ReadAny(ExeBase() + game::kListHead, &ours) ||
        !ours)
        return false;
    leader = g_block.copyLeads ? copy : ours;
    follower = g_block.copyLeads ? ours : copy;
    return true;
}

// GrabSyncHolds, table 1, host: a kBothBlocks boss's block capture (1/29) or release push (1/13) on a Sora.
void BlockFollowCall(int index, const std::uint64_t* args) {
    if (g_inJumpCall || (index != 29 && index != 13)) return;
    const int actorArg = index == 29 ? 1 : 0;
    const std::uintptr_t by = WorldCensusScriptActor(), actor = ActorArg(args[actorArg]);
    const BothBlockRow* row = BothBlockRowOf(by);
    if (!row || !actor) return;
    std::uintptr_t leader = 0, follower = 0;
    if (index == 29 && static_cast<std::int32_t>(args[2]) == row->block && !g_block.live) {
        std::uintptr_t ours = 0;
        const std::uintptr_t copy = PuppetCloneActor();
        if (!copy || !ReadAny(ExeBase() + game::kListHead, &ours) || !ours || (actor != ours && actor != copy)) return;
        const std::uintptr_t other = actor == ours ? copy : ours;
        const bool inRc = InRowRc(by, row, other, other == copy);
        // The other one counts when the attack that touched the player touched it too (with the player untouched the
        // act came from the other's touch: GrabSyncStrikePlayer makes that one the player, so it isn't the other)
        const int li = actor == copy, oi = other == copy;
        const bool otherTouched = Touched(oi) && (!Touched(li) || g_strikeHit[oi].attack == g_strikeHit[li].attack);
        std::int32_t bossMotion = -1;
        ReadAny(by + game::kActorMotion, &bossMotion);  // the running script's actor
        g_block = {true, actor == copy, inRc && otherTouched, WorldSyncEpoch(), by, copy, g_frame, 0, row->block,
                   bossMotion, false, {}, {}};
        std::memcpy(g_block.capture, args, sizeof(g_block.capture));
        if (g_blockLogs++ < 40)
            Log("grab sync: block follow: %s's block takes %s (touched by its attack: %s); %s: in its RC %s, touched "
                "%s%s: %s", Model(by), li ? "the copy" : "our Sora", Touched(li) ? "yes" : "no",
                oi ? "the copy" : "our Sora", inRc ? "yes" : "no", otherTouched ? "yes" : "no",
                g_blockMiss ? " (KH2COOP_TEST_BLOCK_FOLLOW_MISS)" : "", g_block.follows ? "it blocks too" : "alone");
    }
    if (!g_block.live || by != g_block.by || !BlockSoras(leader, follower) || actor != leader) return;
    if (g_block.follows) {
        const int ran = RepeatOnOther(index, args, actorArg, follower);
        Log("grab sync: block follow: %s's %s on %s %s on %s", Model(by), WorldCensusTrapName(1, index),
            g_block.copyLeads ? "the copy" : "our Sora", ran > 0 ? "made" : "not made (no handle, or an exception)",
            g_block.copyLeads ? "our Sora" : "the copy");
    }
    if (index == 13 && !g_block.pushed) {  // the window goes on: the boss's attack may still touch the other one
        g_block.pushed = true;
        std::memcpy(g_block.push, args, sizeof(g_block.push));
        g_block.checkAt = g_block.follows ? g_frame + kBlockFreeFrames : 0;
    }
}

// Each frame (host): kBlockFreeFrames after the release push, a follower still in the block capture with no hook is
// freed as FreeJumpFollower does (a stuck 253 kept the host's Sora 6 minutes, TODO 1.392).
void BlockFollowFrame() {
    if (g_block.live && g_frame - g_block.frame > kBlockMaxFrames) {
        if (!g_block.pushed) Log("grab sync: block follow: the release push never came in 4 s");  // the boss: not read
        g_block.live = false;
        if (!g_block.pushed && g_block.follows) g_block.checkAt = g_frame;
    }
    if (!g_block.checkAt || g_frame < g_block.checkAt) return;
    g_block.checkAt = 0;
    std::uintptr_t leader = 0, follower = 0, hook = 0;
    std::uint32_t flags = 0;
    std::int32_t motion = -1;
    if (!BlockSoras(leader, follower) || !ReadAny(follower + game::kActorHook, &hook) || hook ||
        !ReadAny(follower + game::kActorMotionFlags, &flags) || !(flags & kCaptured) ||
        !ReadAny(follower + game::kActorMotion, &motion) || motion != g_block.block)
        return;
    const char* who = g_block.copyLeads ? "our Sora" : "the copy";
    __try {
        IdleUnlessCarpet(follower, "the block's follower, still in its block");
        PuppetSetMotion(follower, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("grab sync: block follow: freeing %s from its block failed (exception)", who);
        return;
    }
    Log("grab sync: block follow: %s still in its block 2.5 s after the release push: freed", who);
}

bool GrabSyncBothBlocks(std::uintptr_t boss) { return g_on && g_host && BothBlockRowOf(boss); }

namespace {
// The games a kBothBlocks boss's camera watch or flash is for, as in one player (your words 2026-12-11): each Sora he
// holds now (his capture, not the motion alone: a downed Sora lies in 252 too). His camera watch (block pc 10652,
// combo pc 335, neither reset by him) goes to the presser and the caught one alike; his block's whiteout and whitein
// (pc 10630, 10692) to the presser only (combo false: no flash in his combo). Bit 1 our Sora, bit 2 the copy; 0: none
// (the usual routing).
int RowSorasTo(std::uintptr_t by, bool combo, const char* what) {
    const BothBlockRow* row = BothBlockRowOf(by);
    if (!row) return 0;
    int to = 0;
    for (int i = 0; i < 2; ++i) {
        const std::uintptr_t sora = i ? PuppetCloneActor() : ReadExe<std::uintptr_t>(game::kListHead);
        std::int32_t motion = -1;
        if (sora && GrabSyncCapturing(by, i == 1) && ReadAny(sora + game::kActorMotion, &motion) &&
            (motion == row->held || motion == row->block || (combo && motion == row->comboHeld)))
            to |= 1 << i;
    }
    static std::uint32_t told = 0;
    if (told++ < 40)
        Log("grab sync: %s's %s: our Sora %s, the copy %s (TODO 1.394; %u so far)", row->model, what,
            to & 1 ? "his" : "not his", to & 2 ? "his" : "not his", told);
    return to;
}

// A kBothBlocks boss's flash (0/31, 0/32): made by the hook his combo put on a Sora (770: its whiteout and whitein at
// the catch, pc 811 / 821, his decode), that Sora's game; else his block's (pc 10630 / 10692), the presser's. The hook
// is the Sora's +0xD48, compared with the running thread (only compared).
int RowFlashTo(std::uintptr_t by, std::int32_t index) {
    if (!BothBlockRowOf(by)) return 0;
    const std::uintptr_t thread = WorldCensusScriptThread();
    std::uintptr_t hooks[2] = {};
    for (int i = 0; i < 2; ++i) {
        const std::uintptr_t sora = i ? PuppetCloneActor() : ReadExe<std::uintptr_t>(game::kListHead);
        if (sora) ReadAny(sora + game::kActorHook, &hooks[i]);
        if (thread && hooks[i] == thread) {
            static std::uint32_t told = 0;
            if (told++ < 20)
                Log("grab sync: %s's %s by its hook on %s: that Sora's game (TODO 1.394; %u so far)", Model(by),
                    index == 31 ? "whiteout" : "whitein", i ? "the copy" : "our Sora", told);
            return 1 << i;
        }
    }
    return RowSorasTo(by, false, index == 31 ? "whiteout" : "whitein");
}
}  // namespace

// TODO 1.387 (F1233, your report 2026-12-10 'double the hits'): the block's clash attack (made at the row's clashPc)
// hits no Sora outside the row's block motion. In one-player only the blocking Sora meets it (its sparks); in co-op it
// also hit the other Sora by the boss on top of his combo for not pressing, whose own attack of the same id (another
// pc) keeps hitting its victim as alone (F1234). The blocking Sora still meets the block's attack as alone; the
// combo's attack (made at the row's comboPc) spares a Sora in the block motion (TODO 1.394).
bool GrabSyncSparesSora(std::uintptr_t attack, std::uintptr_t actor) {
    if (!g_on || !g_host || !attack || !actor) return false;
    std::uintptr_t ours = 0;
    ReadAny(ExeBase() + game::kListHead, &ours);
    const std::uintptr_t copy = PuppetCloneActor();
    if (actor != ours && actor != copy) return false;
    std::uint32_t handle = 0;
    if (!ReadAny(attack + 0x10, &handle) || !handle) return false;  // its owner (L101)
    const std::uintptr_t boss = DecodeHandle(handle);
    const BothBlockRow* row = boss ? BothBlockRowOf(boss) : nullptr;
    std::uintptr_t madeBy = 0;
    std::int32_t id = 0, pc = -1, motion = -1;
    if (!row || !WorldMirrorScriptAttack(attack, &madeBy, &id, &pc) || madeBy != boss || id != row->clash ||
        (pc != row->clashPc && pc != row->comboPc))
        return false;
    const bool combo = pc == row->comboPc, inBlock = ReadAny(actor + game::kActorMotion, &motion) && motion == row->block;
    if (combo != inBlock) return false;
    static std::uint32_t spared = 0;
    if (spared++ < 20)
        Log("grab sync: block follow: %s's attack %d (pc %d) would hit %s %s its block (motion %d): no hit (%u so far)",
            row->model, id, pc, actor == ours ? "our Sora" : "the copy", combo ? "in" : "out of", motion, spared);
    return true;
}

int GrabSyncStrikePlayer(std::uintptr_t boss) {
    const BothBlockRow* row = g_on && g_host ? BothBlockRowOf(boss) : nullptr;
    if (!row) return 0;
    if (InBlockWindow(boss)) return g_block.copyLeads ? 2 : 1;  // `boss`: the caller's live actor
    std::uintptr_t ours = 0;
    const std::uintptr_t copy = PuppetCloneActor();
    ReadAny(ExeBase() + game::kListHead, &ours);
    const bool t0 = Touched(0) && InRowRc(boss, row, ours, false), t1 = Touched(1) && InRowRc(boss, row, copy, true);
    return t0 == t1 ? 0 : t0 ? 1 : 2;
}

// The party warp: kept from a row's 6/13 to its first 1/148, the same script actor in the same or the next frame.
std::uintptr_t g_partyWarpBy = 0;
std::uint64_t g_partyWarpFrame = 0, g_partyWarpDone = 0;
std::uint32_t g_partyWarps = 0;

void NotePartyWarp(std::uintptr_t by) {
    if (!BothJumpRow(by) || g_partyWarpDone == g_frame) return;  // done this frame: the party's next member
    g_partyWarpBy = by, g_partyWarpFrame = g_frame;
}

// 1/148 right after a kBothJumps row's 6/13, on its first member: the Sora the script moved is the one it still holds
// (its hook thread warps the party before it ends), so exactly one of the two must be hooked. The other comes halfway
// to that member's place, unless the jump follow brought it beside the first already.
void PartyWarpPlace(const std::uint64_t* args) {
    const std::uintptr_t by = WorldCensusScriptActor();
    if (!g_partyWarpBy || by != g_partyWarpBy || g_frame - g_partyWarpFrame > 1) return;
    g_partyWarpBy = 0;
    g_partyWarpDone = g_frame;
    std::uintptr_t ours = 0, oursHook = 0, copyHook = 0;
    const std::uintptr_t copy = PuppetCloneActor(), member = ActorArg(args[0]);
    if (!ReadAny(ExeBase() + game::kListHead, &ours) || !ours || !copy || !member || member == ours || member == copy ||
        !ReadAny(ours + game::kActorHook, &oursHook) || !ReadAny(copy + game::kActorHook, &copyHook))
        return;
    if (!oursHook == !copyHook) {
        Log("grab sync: %s's party warp: %s held, so the other Sora isn't known: left where it is (kBothJumps)",
            Model(by), oursHook ? "both Soras" : "no Sora");
        return;
    }
    BringOtherSora(by, oursHook ? ours : copy, oursHook ? copy : ours, ours, args, "kBothJumps, TODO 1.171");
}

// The other Sora brought to where a script put the party (args: its 1/148 on a member): halfway from the Sora it moved
// to that member's place, at that place's height; left where it is if it is beside the moved one already.
void BringOtherSora(std::uintptr_t by, std::uintptr_t moved, std::uintptr_t other, std::uintptr_t ours,
                    const std::uint64_t* args, const char* why) {
    float at[3] = {}, there[3] = {}, p[4] = {};
    for (int i = 0; i < 3; ++i)
        if (!ReadAny(moved + game::kActorPlace + 4 * i, &at[i]) ||
            !ReadAny(other + game::kActorPlace + 4 * i, &there[i]))
            return;
    const float dx = there[0] - at[0], dz = there[2] - at[2];
    if (dx * dx + dz * dz < 600.0f * 600.0f) {
        Log("grab sync: %s's party warp: the other Sora is beside the one it moved already (%.0f away): left there (%s)",
            Model(by), std::sqrt(dx * dx + dz * dz), why);
        return;
    }
    if (!ReadVec(args[1], p)) return;
    Event e{};
    for (int i = 0; i < 3; ++i) e.v[i] = at[i] + (p[i] - at[i]) * 0.5f;
    e.v[1] = p[1];  // the warp's own height
    ++g_partyWarps;
    if (moved == ours) {  // the friend's Sora goes there in its game; the copy follows its pose
        if (GrabSyncCopyHeld()) {
            Log("grab sync: %s's party warp: a grab holds the copy: the friend's Sora left where it is", Model(by));
            return;
        }
        std::uint16_t instance = 0;
        e.netId = WorldSyncNetIdOf(by, &instance);
        e.instance = instance;
        e.op = kOpArenaPlace;
        Queue(e);
    } else {  // our Sora goes there, standing as the warp leaves the party
        __try {
            reinterpret_cast<PFN_Vec>(ExeBase() + game::kPlace)(ours, e.v);
            IdleUnlessCarpet(ours, "our Sora brought along by a party warp");
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("grab sync: placing our Sora for %s's party warp failed (exception)", Model(by));
            return;
        }
    }
    Log("grab sync: %s's party warp after its move of %s: %s brought along to (%.0f, %.0f, %.0f) (%s; %u so far)",
        Model(by), moved == ours ? "our Sora" : "the copy", moved == ours ? "the friend's Sora (sent)" : "our Sora",
        e.v[0], e.v[1], e.v[2], why, g_partyWarps);
}

// Host: trap_obj_set_pos (1/148) by an enemy's script on the copy it grabs (F568, F570: Cerberus, the Thresholder, Data
// Xemnas, the chandelier, the Hydra put it there just before a new grab motion, whose first pose starts from there).
// Still held: sent now. Before the grab holds it (its first frame): parked for that frame's next grab call on the copy
// (QueueParkedPlace), else dropped. A place for a copy no grab holds stays ours, as before (the puppet places it).
void ScriptPlace(const std::uint64_t* args) {
    std::uintptr_t copy = PuppetCloneActor(), by = WorldCensusScriptActor();
    if (!g_placeSync || !copy || ActorArg(args[0]) != copy || !EnemysScript(by)) return;
    Event e{};
    if (!ReadVec(args[1], e.v)) return;
    for (float& f : e.v)
        if (f != f) f = 0.0f;  // the game's trap zeroes what isn't a number
    std::uint16_t instance = 0;
    e.netId = WorldSyncNetIdOf(by, &instance);
    e.instance = instance;
    e.op = kOpScriptPlace;
    if (g_grab && CopyGrabbed(copy)) {  // not g_grab alone: it stays up kQuietFrames after the copy is free
        g_placeParked = false;  // an older one this frame is out of date
        Queue(e);
        if (Logs())
            Log("grab sync: %s's place for the copy (%.0f, %.0f, %.0f) sent to the friend (%u so far)", Model(by), e.v[0],
                e.v[1], e.v[2], ++g_scriptPlaces);
        return;
    }
    g_parkedPlace = e;  // a second one this frame replaces it: the copy ends at the last
    g_parkedPlaceBy = by;
    g_parkedPlaceMs = AvatarLinkNowMs();
    g_placeParked = true;
}

// Host: a grab call on the copy is about to be queued: a place parked in the same script step goes first, in the
// script's order; one from an earlier step that no grab took stays ours (an RC's script event runs in our frame
// start, before GrabSyncFrame drops it).
// Its turn (1/1) goes after the place, whichever the script made first: the place call doesn't turn (TODO 1.367).
void QueueParkedPlace() {
    const std::uint32_t now = AvatarLinkNowMs();
    if (g_placeParked && now - g_parkedPlaceMs <= kStepMs) {
        Queue(g_parkedPlace);
        if (Logs())
            Log("grab sync: %s's place for the copy (%.0f, %.0f, %.0f), made as its grab starts, sent to the friend "
                "ahead of the grab (%u so far)", Model(g_parkedPlaceBy), g_parkedPlace.v[0], g_parkedPlace.v[1],
                g_parkedPlace.v[2], ++g_scriptPlaces);
    }
    if (g_dirParked && now - g_parkedDirMs <= kStepMs) {
        Queue(g_parkedDir);
        if (Logs())
            Log("grab sync: its turn of the copy (%.1f deg), made as its grab starts, sent to the friend ahead of the "
                "grab (TODO 1.367)", std::atan2(g_parkedDir.v[0], g_parkedDir.v[2]) * 57.29578f);
    }
    g_placeParked = g_dirParked = false;
}

// Host: a die / card call while a boss's script runs with the copy as the player: the friend's (see the top).
bool IsPlayerFormCall(int table, int index) {
    return (table == 1 && (index == 242 || index == 243)) || (table == 6 && index >= 27 && index <= 30);
}

std::uint32_t g_playerCalls = 0;
// Host: the friend is a die or card: its pose says so, or its capture call (1/242) went out under 2 s ago (the pose comes
// a link's delay later, and never when its game refuses the capture). TODO 1.358, 1.419.
// shortcut: a refused capture still counts for these 2 s; have the friend's game send the refusal if that ever shows.
constexpr std::uint64_t kFormAnswerMs = 2000;
constexpr std::uint32_t kFormCaptured = 12;  // trap_player_get_form's answer for a die or card (actor+0xDE0, F223)
std::uint64_t g_formSent = 0;  // when the capture call went out, 0 once the pose agrees
bool FriendInCaptureForm() {
    return StandInPeerCaptureForm() || (g_formSent && GetTickCount64() - g_formSent < kFormAnswerMs);
}

bool CopyIsPlayer() {
    const std::uintptr_t copy = PuppetCloneActor();
    return copy && ReadAt<std::uintptr_t>(ExeBase() + game::kPlayerPtr) == copy;
}

void SendPlayerCall(int table, int index, const std::uint64_t* args) {
    std::uintptr_t by = WorldCensusScriptActor();
    Event e{};
    e.op = kOpPlayerCall;
    e.a = table;
    e.b = index;
    std::uint16_t instance = 0;
    e.netId = by ? WorldSyncNetIdOf(by, &instance) : 0;
    e.instance = instance;
    int argc = table == 1 ? (index == 242 ? 1 : 0) : index == 28 ? 4 : index == 30 ? 7 : 0;
    for (int i = 0; i < argc; ++i) e.args[i] = static_cast<std::uint32_t>(args[i]);
    Queue(e);
    ++g_heldBack;
    ++g_playerCalls;
    Log("grab sync: %s's %s(%u, ...) for the friend's player: sent to the friend for its "
        "Sora (%u so far)", Model(by), WorldCensusTrapName(table, index), e.args[0], g_playerCalls);
}

// Friend (TODO 1.113, your pick 2026-11-06): an enemy the host runs grabs no Sora with its own script in our game. One
// brain stops only its brain step; its motions' frame-triggered callbacks still run here (L187), and Data Final
// Xemnas's captured and hooked the host's copy in our game alone, then crashed (F369, F445). The host's grabs reach our
// Sora through this file's direct calls, not through scripts. Refused: capture (grabber, actor, ...), hook (actor, pc,
// owner) and attach (actor, parent, ...) when our Sora or the copy is the actor or the parent.
bool RefuseOwnGrab(int index, const std::uint64_t* args) {
    std::uintptr_t by = WorldCensusScriptActor();
    if (!by || !WorldSyncSkipsBrain(by)) return false;
    std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead), copy = PuppetCloneActor();
    auto isSora = [&](std::uintptr_t a) { return a && (a == sora || a == copy); };
    std::uintptr_t a = ActorArg(args[index == 29 ? 1 : 0]), b = index == 18 ? ActorArg(args[1]) : 0;
    std::uintptr_t who = isSora(a) ? a : isSora(b) ? b : 0;
    if (!who) return false;
    if (g_scriptGrabsRefused++ < 20) {
        // Which script thread made the call (TODO 1.197: a motion trigger's one-shot thread, not the root? L337).
        std::uintptr_t thread = WorldCensusScriptThread(), root = 0, block = 0;
        ReadAny(by + 0x5B0, &root);  // its root script thread (F82)
        if (thread) ReadAny(thread + 0x30, &block);
        Log("grab sync: our %s's own %s of %s not run: the host runs that enemy, its grabs come from the host (%u so far; "
            "script thread %p%s, its stack block %p %s)", Model(by), index == 29 ? "capture" : index == 112 ? "hook" : "attach",
            who == copy ? "the host's copy" : "our Sora", g_scriptGrabsRefused, reinterpret_cast<void*>(thread),
            thread && thread == root ? " = its root" : "", reinterpret_cast<void*>(block),
            block && KnownArea(block, 0x100) ? "in a known area" : "not in a known area");
    }
    // TODO 1.197 (your pick 'Stop it entirely'): nor does the rest of that run. A motion trigger's one-shot thread went
    // on to set flag 8, idle and the beam threads on the Sora it couldn't hook, none of which the host's game ended
    // (F579-F585). Not on attach (no case seen). Its own log lines, outside the 20 above.
    if (index != 18 && g_scriptGrabEnd) {
        const char* why = "";
        bool ended = WorldCensusEndScriptThread(by, &why);
        std::uint32_t n = ended ? ++g_scriptRunsEnded : ++g_scriptRunsKept;
        if (n <= 60)
            Log("grab sync: our %s's script run %s at its refused %s (%u so far)%s%s", Model(by),
                ended ? "ended" : "goes on", index == 29 ? "capture" : "hook", n, ended ? "" : ": ", why);
    }
    return true;
}

namespace {

// EXCEPTION TABLE of 'a boss holds one player at a time' (the gates: memory 'exceptions-to-general-rules';
// docs/DECISIONS.md 'Exceptions to the general rules'): a boss whose grab both Soras go through (your picks 2026-11-29,
// TODO 1.338). Our Sora leads: it stays the boss's player and target from its room's start until the boss lets go of
// it after its first grab (step 2: an opening rush grabs only a target that is 'the player', F1016). Step 3: the copy
// follows our Sora through that grab (the follower, below). At 5 rows, rethink.
struct BothGrab {
    const char* model;
    std::uint32_t again;    // an RC on it that starts that grab again (0 none): either player's press leads again
    std::int32_t steps[5];  // [0] the grab's hold motion, then the captures of our Sora the copy repeats (0 = none)
    float side;             // the copy's place beside our Sora when both go on one parent (its frame's x; F610)
};
constexpr BothGrab kBothGrabs[] = {
    // Groundshaker (Pride Lands 0A/0F): its opening grab right after Sora gains control (your ask 11-30); its second
    // Fend (644, once hurt) starts that rush again (F1020, your pick 'Host leads again'). Steps: the hold 252, the
    // throw 255, Fend's hold 256, its win 257 and its loss 258 (F1015, F1017, L2170). Not a Leap's 253 (F1022) or a
    // stomp's 254 (F1011): each Sora gets its own.
    // Side 70: the two Soras rode its path helper as one (your look 11-30, 'separate them slightly', TODO 1.339).
    {"B_LK120", 644, {252, 255, 256, 257, 258}, 70.0f},
};

const BothGrab* BothGrabRow(std::uintptr_t boss) {
    const char* model = boss ? Model(boss) : "?";
    for (const BothGrab& g : kBothGrabs)
        if (!std::strcmp(model, g.model)) return &g;
    return nullptr;
}

bool IsFollowStep(const BothGrab* row, std::int32_t motion) {  // steps[1..]
    for (std::size_t i = 1; i < sizeof(row->steps) / sizeof(row->steps[0]); ++i)
        if (row->steps[i] && row->steps[i] == motion) return true;
    return false;
}

// The follower (TODO 1.338 step 3, your picks 2026-11-30). When a kBothGrabs boss captures our Sora in its grab's hold
// motion (steps[0]) with no hook on it yet, our Sora leads (GrabSyncHostLeads) and the copy is up and held by nothing,
// the copy goes through that grab with our Sora: after each of the game's own calls on our Sora, the same game function
// runs on the copy (a step's capture, the attach with its two numbers but never its callback, a detach, the boss's
// strike) and the same goes to the friend's game in the grab stream. Hooks are never repeated (its script keeps one
// grab record and one Fend counter): the copy's own Leap 253 and a stomp's 254 are the script's own (kept,
// NoteSecondCapture), and while our Sora keeps the grab's own hook the copy goes back to the hold motion when its
// capture motion ends, as that hook does for its Sora (its loop at script label 19413). It ends at our Sora's first free frame, or when
// something it needs is gone. A copy that is down or held at the grab's start stays out (your pick: no late join).
// Kept across frames: the boss as world sync's number in the epoch it started in (found again each frame), the copy's
// address only compared with PuppetCloneActor(), the row (static data). Everything else is read again at its use.
struct Follower {
    bool live;
    std::uint32_t epoch;            // WorldSyncEpoch() at its start
    std::uint16_t netId, instance;  // the boss, as world sync's number
    std::uintptr_t copy;            // the copy at its start: only compared, never read through
    const BothGrab* row;
    std::uint32_t hooks;            // hooks on our Sora since the start: the first is the grab's own (the hold loop)
    std::uint64_t frame;            // its start
    std::uint32_t logs;             // its own log cap: a room's 80 lines would hide it
    std::uint32_t captures, returns, attaches, detaches, strikes, kept, cameras, flashes;
    std::uintptr_t cameraBy;        // the owner of its last camera in both games: only compared (FollowerOff)
};
Follower g_follower{};
// The copy's grab is a follow's: its let go gives the boss no 2 s on the copy (its script goes on with our Sora).
// Cleared when that let go is sent, ~10 frames after the follow ends (TODO 1.338 step 3).
std::uint32_t g_followerOut = 0, g_followerLetGo = 0;  // lines with no follow live
constexpr std::uint32_t kMotionEnded = 1u << 1;  // +0x18C bit 1: its motion has ended (1/14 motion_is_end, L2069)

bool FollowerLogs() { return g_follower.logs++ < 60; }

// The copy now, if it is the one the follow started with; else 0 (the old address is never read).
std::uintptr_t FollowerCopy() {
    const std::uintptr_t copy = PuppetCloneActor();
    return g_follower.live && copy && copy == g_follower.copy ? copy : 0;
}

// The follow's boss, found again by world sync's number in the follow's epoch; 0 when gone or no follow.
std::uintptr_t FollowerBoss() {
    return g_follower.live && g_follower.epoch == WorldSyncEpoch()
               ? WorldSyncHostActor(g_follower.netId, g_follower.instance) : 0;
}

// Ahead of a grab call on the copy, as GrabSyncHolds does: a place parked in its step first, then the grab.
void FollowerGrab(std::uintptr_t by) {
    QueueParkedPlace();
    StartGrab(by);
    g_followGrab = true;
}

void FollowerQueue(std::uint8_t op, std::uintptr_t by, std::int32_t a, std::int32_t b, std::uint64_t raw,
                   const float* v = nullptr) {
    Event e{};
    if (v) std::memcpy(e.v, v, sizeof(float) * 3);
    std::uint16_t instance = 0;
    e.netId = by ? NetIdNow(by, &instance) : 0;
    e.instance = instance;
    e.op = op;
    e.a = a;
    e.b = b;
    e.raw = raw;
    Queue(e);
}

// The game's capture of the copy by `boss` (exe+0x3C6CC0, as trap_obj_motion_capture runs it), sent to the friend as a
// script's own capture of the copy is. The caller checked both: the boss is the one the game's call just used or world
// sync's this frame, the copy is PuppetCloneActor() and the follow's.
bool FollowerCapture(std::uintptr_t boss, std::uintptr_t copy, std::int32_t motion, std::int32_t blendBits,
                     const char* why) {
    float blend;  // the script's float, as its bits
    std::memcpy(&blend, &blendBits, sizeof(blend));
    FollowerGrab(boss);
    std::int32_t id = 0;
    __try {
        id = reinterpret_cast<PFN_Capture>(ExeBase() + game::kCapture)(boss + 0x158, copy, motion, blend);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("grab sync: follower: %s's capture %d of the copy failed (exception)", Model(boss), motion);
        return false;
    }
    g_capturedBy[1] = boss;  // who put the copy in its motion, as NoteVictim notes a script's own capture
    FollowerQueue(kOpCapture, boss, motion, blendBits, 0);
    ++g_follower.captures;
    if (FollowerLogs())
        Log("grab sync: follower: %s's capture %d of the copy (%s) = %d, sent to the friend", Model(boss), motion, why,
            id);
    return true;
}

// Our Sora went on `parent`: the copy goes on it too with the same two numbers (exe+0x3D9FE0 takes four: the script's
// callback and its owner are never copied), kept on until the parent carries (HoldOn, F735), and sent.
void FollowerAttach(std::uintptr_t by, std::uintptr_t parent, std::uintptr_t copy, std::int32_t a, std::int32_t b) {
    FollowerGrab(by);
    // Beside our Sora, not in it: the attach zeroes the copy's place, now an offset in the parent's frame (F610).
    const float side[3] = {g_follower.row ? g_follower.row->side : 0.0f, 0.0f, 0.0f};
    __try {
        reinterpret_cast<PFN_Attach>(ExeBase() + kAttach)(copy, parent, a, b);
        if (side[0]) std::memcpy(reinterpret_cast<float*>(copy + game::kActorPlace), side, sizeof(side));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("grab sync: follower: the copy's attach on %s failed (exception)", Model(parent));
        return;
    }
    if (b & 1) HoldOn(copy, parent);
    else g_carryWait = {};  // a new attach of the copy writes its own flags
    FollowerQueue(kOpAttach, parent, a, b, 1, side);  // raw 1: the copy goes on it
    ++g_follower.attaches;
    if (FollowerLogs())
        Log("grab sync: follower: the copy goes on %s with our Sora (%d, %d), sent to the friend", Model(parent), a, b);
}

void FollowerDetach(std::uintptr_t copy, const char* why) {
    __try {
        reinterpret_cast<PFN_Actor>(ExeBase() + kDetach)(copy);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("grab sync: follower: the copy's detach %s failed (exception)", why);
        return;
    }
    FollowerQueue(kOpDetach, 0, 0, 0, 0);  // b = 0: the copy off its parent
    ++g_follower.detaches;
    if (FollowerLogs()) Log("grab sync: follower: the copy detached %s, sent to the friend", why);
}

// The boss's script struck our Sora (2/17, right after the game's own strike and before its attack_free): the same
// attack strikes the copy through the game's trap, with the copy's own handle as the target (as world_mirror.cpp's
// ApplyStrike passes one), and goes through world mirror's strike rule, so the friend's game plays it on its Sora. Your
// pick 2026-11-30: a lost Fend's strike (L2170) and the rush's own end strike with no Fend (F1023) strike both. The
// attack is the one this call just used: nothing kept.
void FollowerStrike(const std::uint64_t* at, std::uintptr_t copy) {
    const auto strike = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(2, 17));
    const std::uint32_t h = HandleOf(copy);
    if (!strike || !h || DecodeHandle(h) != copy) {
        Log("grab sync: follower: the strike on our Sora not repeated on the copy: %s",
            !strike ? "no strike call" : "no handle for the copy");
        return;
    }
    const std::uint64_t in[4] = {at[0], kTagAddr | h, at[2], at[3]};
    std::uint64_t args[16] = {in[0], in[1], in[2], in[3]};
    __try {
        strike(args);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("grab sync: follower: the strike on the copy failed (exception)");
        return;
    }
    WorldMirrorOnTrap(2, 17, in, 4, 0);
    ++g_follower.strikes;
    if (FollowerLogs())
        Log("grab sync: follower: %s's strike on our Sora repeated on the copy (attack %08X), sent to the friend",
            Model(WorldCensusScriptActor()), static_cast<std::uint32_t>(at[0]));
}

void FollowerSummary(const char* why, const char* copy) {
    Log("grab sync: follower: ended (%s) after %.1f s, %s: %u captures (%u back to the hold), %u attaches, %u detaches "
        "and %u strikes repeated on the copy; %u of its own captures kept; %u cameras and %u flashes in both games",
        why, (g_frame - g_follower.frame) / 60.0, copy, g_follower.captures, g_follower.returns, g_follower.attaches,
        g_follower.detaches, g_follower.strikes, g_follower.kept, g_follower.cameras, g_follower.flashes);
}

// The follow is over. Its cameras ran in both games, so its boss's later flashes are no friend-only shot: the camera
// marks on that boss are cleared. Groundshaker never resets a camera: kept, its next whitein would go to the friend
// alone whenever its player is the copy (ReleaseFlashes; TODO 1.338 step 3).
void FollowerOff() {
    if (g_follower.cameraBy && g_cameraBy == g_follower.cameraBy) g_cameraBy = 0;
    if (g_follower.cameraBy && g_bothBy == g_follower.cameraBy) g_bothBy = 0;
    g_follower.live = false;
}

// Nothing is called: the room or the copy isn't the follow's any more.
void FollowerClear(const char* why) {
    FollowerSummary(why, "nothing called on the copy");
    FollowerOff();
}

bool FreeFollowerCopy(std::uintptr_t copy, bool off, bool captured) {
    __try {
        if (off) reinterpret_cast<PFN_Actor>(ExeBase() + kDetach)(copy);
        if (captured) {
            IdleUnlessCarpet(copy, "the copy at its follow's end");
            PuppetSetMotion(copy, 0);  // the idle alone leaves the capture motion on (CheckSecondCapture)
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// The follow's copy off its parent and out of its capture motion, as CheckSecondCapture frees one. No detach from a
// parent that isn't listed any more: whether the game's detach reads it isn't known. The let go reaches the friend
// kQuietFrames later, as for any grab of the copy.
void FollowerEnd(const char* why) {
    const std::uintptr_t copy = FollowerCopy();
    std::uint32_t h = 0, flags = 0;
    const std::uintptr_t parent = copy && ReadAny(copy + game::kActorParent, &h) && h ? DecodeHandle(h) : 0;
    const bool off = parent && live::Listed(parent);
    const bool captured = copy && ReadAny(copy + game::kActorMotionFlags, &flags) && (flags & kCaptured);
    const bool done = !(off || captured) || FreeFollowerCopy(copy, off, captured);
    FollowerSummary(why, !done            ? "freeing the copy failed (exception)"
                         : off && captured ? "the copy detached and freed from its capture motion"
                         : off             ? "the copy detached"
                         : captured        ? "the copy freed from its capture motion"
                         : h               ? "the copy's parent is gone: no detach"
                                           : "the copy was free");
    FollowerOff();
}

// The boss captured our Sora in its grab's hold motion (after the game's call): the copy follows if our Sora has no
// hook yet (the hold loop's returns to it come with one: no late start), our Sora leads this grab, and
// the copy is up and held by nothing (your pick: no late join; 1.332's rule goes on for it then).
void FollowerStart(std::uintptr_t boss, std::uintptr_t sora, const BothGrab* row, std::int32_t blendBits) {
    std::uintptr_t hook = 0;
    if (!ReadAny(sora + game::kActorHook, &hook) || hook || !GrabSyncHostLeads(boss)) return;
    const std::uintptr_t copy = PuppetCloneActor();
    if (!copy) return;  // no friend in the room
    PeerPose peer{};
    std::uint16_t instance = 0;
    const std::uint16_t netId = WorldSyncNetIdOf(boss, &instance);
    const char* out = AvatarLinkPeerNow(peer) && peer.downed ? "its Sora is down"
                      : StillGrabbed(copy)                   ? "something else holds it"
                      : !netId                               ? "the boss has no world sync number"
                                                             : nullptr;
    if (out) {
        if (g_followerOut++ < 20)
            Log("grab sync: follower: the copy stays out of %s's grab: %s (no late join, TODO 1.338; %u so far)",
                Model(boss), out, g_followerOut);
        return;
    }
    g_follower = {};
    g_follower.live = true;
    g_follower.epoch = WorldSyncEpoch();
    g_follower.netId = netId;
    g_follower.instance = instance;
    g_follower.copy = copy;
    g_follower.row = row;
    g_follower.frame = g_frame;
    Log("grab sync: follower: the copy goes through %s's grab with our Sora (hold motion %d, TODO 1.338 step 3)",
        Model(boss), row->steps[0]);
    if (!FollowerCapture(boss, copy, row->steps[0], blendBits, "the grab's hold, with our Sora's"))
        FollowerEnd("its first capture failed");
}

// After the game's call (GrabSyncAfterCall): its capture, attach or strike of our Sora, made on the copy too.
void FollowerAfterCall(int table, int index, const std::uint64_t* at, std::uint64_t result) {
    const bool capture = table == 1 && index == 29;
    std::uintptr_t sora = 0;
    if ((!g_follower.live && !capture) || !ReadAny(ExeBase() + game::kListHead, &sora) || !sora) return;
    if (capture) {  // (grabber, actor, motion, blend) = its id; 0: it didn't take
        const std::uintptr_t boss = ActorArg(at[0]);
        const BothGrab* row =
            static_cast<std::int32_t>(result) && ActorArg(at[1]) == sora ? BothGrabRow(boss) : nullptr;
        const std::int32_t motion = static_cast<std::int32_t>(at[2]), blend = static_cast<std::int32_t>(at[3]);
        if (!row) return;
        if (!g_follower.live) {
            if (motion == row->steps[0]) FollowerStart(boss, sora, row, blend);
            return;
        }
        const std::uintptr_t copy = FollowerCopy();
        if (copy && row == g_follower.row && IsFollowStep(row, motion) && boss == FollowerBoss())
            FollowerCapture(boss, copy, motion, blend, "after our Sora's");
        return;
    }
    const std::uintptr_t by = WorldCensusScriptActor(), copy = FollowerCopy();
    if (!copy || !GrabSyncFollows(by)) return;
    if (table == 1 && index == 18) {  // (actor, parent, a, b, callback, its owner): our Sora went on parent
        std::uint32_t h = 0;
        const std::uintptr_t parent = ActorArg(at[1]);
        if (ActorArg(at[0]) == sora && parent && parent != copy && ReadAny(sora + game::kActorParent, &h) &&
            DecodeHandle(h) == parent)
            FollowerAttach(by, parent, copy, static_cast<std::int32_t>(at[2]), static_cast<std::int32_t>(at[3]));
        return;
    }
    if (table == 2 && index == 17 && WorldMirrorActorArg(at[1]) == sora) {  // (attack, target, ?, ?)
        if (StillGrabbed(copy)) FollowerStrike(at, copy);
        else if (FollowerLogs()) Log("grab sync: follower: the strike on our Sora not repeated: the copy isn't held");
    }
}

// Before the game's call (GrabSyncHolds): our Sora's detach (1/102) takes the copy off their parent too; a leave (1/28)
// of the copy's parent takes the copy off it first (the rush's hook leaves its helper right after its detach, pc 19503);
// a hook on our Sora (1/112) is counted for the hold loop. Never a hook on the copy.
void FollowerBeforeCall(int index, const std::uint64_t* args) {
    const std::uintptr_t copy = FollowerCopy();
    std::uintptr_t sora = 0;
    std::uint32_t h = 0, ours = 0;
    if (!copy || !ReadAny(ExeBase() + game::kListHead, &sora) || !sora) return;
    const std::uintptr_t actor = ActorArg(args[0]);
    if (index == 112) {
        if (actor == sora && ++g_follower.hooks <= 2 && FollowerLogs())
            Log("grab sync: follower: a hook on our Sora: the copy's hold loop %s", g_follower.hooks == 1
                ? "on (the grab's own hook, script label 19413)" : "off (the next hook, Fend's)");
        return;
    }
    if (!actor || !ReadAny(copy + game::kActorParent, &h) || !h) return;  // the copy rides nothing
    if (index == 102 && actor == sora && ReadAny(sora + game::kActorParent, &ours) && DecodeHandle(ours) == DecodeHandle(h) &&
        GrabSyncFollows(WorldCensusScriptActor()))
        FollowerDetach(copy, "with our Sora");
    else if (index == 28 && DecodeHandle(h) == actor)
        FollowerDetach(copy, "before its parent leaves");
}

// Each frame (host, before the held place): the not-there checks, then the hold loop.
void FollowerFrame() {
    if (!g_follower.live) return;
    if (g_follower.epoch != WorldSyncEpoch()) return FollowerClear("the room changed, or a Retry or Continue");
    const std::uintptr_t copy = PuppetCloneActor();
    if (copy != g_follower.copy) return FollowerClear(copy ? "the copy was made again" : "the copy is gone");
    const std::uintptr_t boss = WorldSyncHostActor(g_follower.netId, g_follower.instance);
    std::uintptr_t sora = 0, hook = 0;
    std::uint32_t h = 0, flags = 0;
    std::int32_t motion = -1;
    PeerPose peer{};
    if (!boss) return FollowerEnd("the boss is gone");
    if (!ReadAny(ExeBase() + game::kListHead, &sora) || !sora) return FollowerEnd("our Sora is gone");
    if (AvatarLinkPeerNow(peer) && peer.downed) return FollowerEnd("the copy is down");
    if (DownedIsDown()) return FollowerEnd("our Sora is down");
    const std::uintptr_t parent = ReadAny(copy + game::kActorParent, &h) && h ? DecodeHandle(h) : 0;
    if (h && (!parent || !live::Listed(parent))) return FollowerEnd("the copy's parent is gone");
    if (!StillGrabbed(sora)) return FollowerEnd("our Sora is free: the grab let go of it");
    // The hold loop (script label 19413): only while our Sora keeps the grab's own hook, the first since the start.
    if (g_follower.hooks != 1 || !ReadAny(sora + game::kActorHook, &hook) || !hook) return;
    if (!ReadAny(copy + game::kActorMotionFlags, &flags) || !(flags & kCaptured) || !(flags & kMotionEnded) ||
        g_capturedBy[1] != boss || !ReadAny(copy + game::kActorMotion, &motion) || motion == g_follower.row->steps[0])
        return;
    if (FollowerCapture(boss, copy, g_follower.row->steps[0], 0, "back to the hold: its capture motion ended"))
        ++g_follower.returns;
}

// A boss's script protects 'its player' for a sequence (flag 8 = bit 8 of actor+0x120: no capture, trap_obj_is_star
// answers 1) and unprotects 'its player' at the end. With two Soras the player it is handed the second time can be
// the other one (aggro.cpp's swap follows the fight), so the first stayed protected and the script's next wait on it
// never ended: Pete stood frozen at his next scenery change (bench pete_curtain, your look, 2026-11-15; F228's
// Luxord reads the same). When a script unprotects one Sora, the other one it protected is unprotected too.
// Kept across frames: a Sora's address, written only while it is still our Sora or the copy in the same room load.
constexpr std::uintptr_t kFlagBits = 0x120;
constexpr std::uint32_t kProtectedBit = 1u << 8;
struct Protected {
    std::uintptr_t by, sora;
    std::uint16_t load;
};
Protected g_protected[4];

void NoteProtect(bool set, std::uintptr_t sora) {
    std::uintptr_t by = WorldCensusScriptActor(), ours = 0, copy = PuppetCloneActor();
    std::uint16_t load = 0;
    WorldSyncNetIdOf(0, &load);
    if (!ReadAny(ExeBase() + game::kListHead, &ours) || !by || !sora || by == sora || (sora != ours && sora != copy)) return;
    bool listed = false;
    for (Protected& p : g_protected) {
        if (p.by != by) continue;
        if (p.load != load) {
            p = {};
        } else if (set) {
            listed |= p.sora == sora;
        } else {
            std::uintptr_t other = p.sora;
            std::uint32_t bits = 0;
            p = {};
            if (other == sora || (other != ours && other != copy) || !ReadAny(other + kFlagBits, &bits) ||
                !(bits & kProtectedBit))
                continue;
            *reinterpret_cast<std::uint32_t*>(other + kFlagBits) = bits & ~kProtectedBit;
            static std::uint32_t logs = 0;
            if (logs++ < 40)
                Log("grab sync: %s's script unprotects %s; it had protected %s too (flag 8): unprotected as well",
                    Model(by), sora == copy ? "the Sora copy" : "our Sora", other == copy ? "the Sora copy" : "our Sora");
        }
    }
    if (!set || listed) return;
    static unsigned next = 0;
    Protected* slot = &g_protected[next++ % 4];
    for (Protected& p : g_protected)
        if (!p.by) slot = &p;
    *slot = {by, sora, load};
}

// Host: a capture (1/29) of one player by a grabber whose hook is live on the other is checked two frames later. A
// script that means to keep it hooks it in the capture's frame: Data Xemnas's desperation move takes each player that
// way (F1018), Groundshaker's climb each climber (TODO 1.338). Groundshaker's stomp captures a second player with no
// hook and lets go of the held one alone (F1011): that one stayed caught for good (TODO 1.332). Still captured with no
// hook then: freed as trap_obj_idle does. Refusing the capture itself broke Xemnas's move (xend, 2026-11-29).
struct SecondCapture {
    std::uintptr_t actor;  // our Sora or the copy, compared with what they are now before it is touched
    bool copy;
    std::uint64_t frame;
    int motion;
    char by[24];  // the grabber's model: the grabber itself may be gone by then
};
SecondCapture g_second{};

// Host: 1/242, 1/243, 6/27 to 6/30. A die or card call goes to the player of the script; its end (1/243) to whoever is
// one: Luxord picks his player anew every frame (TODO 1.419), and his script asks once per last game, so both are freed
// when both are. True: not run in our game.
bool HoldPlayerCall(int table, int index, const std::uint64_t* args) {
    const bool friends = CopyIsPlayer();
    if (table == 1 && index == 243) {
        const bool ours = StandInWeAreCaptured(), theirs = FriendInCaptureForm();
        if (theirs || (friends && !ours)) SendPlayerCall(table, index, args);
        else if (!ours)
            Log("grab sync: %s's capture end on our Sora left out: it isn't captured any more",  // our down ended it (downed.cpp)
                Model(WorldCensusScriptActor()));
        return !ours;  // the game's own call ends our capture, whoever is the player (it takes the last Sora built)
    }
    // The state comes a frame after its capture, and the script's player may have changed between: our Sora in a die's
    // state without its body (TODO 1.506). It goes with the capture, to the friend.
    if (!friends && IsBodyState(table, index) && !StandInWeAreCaptured() && FriendInCaptureForm()) {
        Log("grab sync: %s's %s is the friend's, as its capture was, though our Sora is its player now (TODO 1.506)",
            Model(WorldCensusScriptActor()), WorldCensusTrapName(table, index));
        SendPlayerCall(table, index, args);
        return true;
    }
    if (friends) SendPlayerCall(table, index, args);
    if (table != 1 || index != 242) return friends;
    if (!friends) return StandInOurCapture(), false;  // our own Sora lost: the friend shows it
    g_formSent = GetTickCount64();
    // In the real game the new body drops the capture its script lost it in (a card's starts no motion after it). The
    // copy keeps its body, so it is freed as a second capture is, or it reads captured and star for good (TODO 1.358).
    std::int32_t motion = 0;
    const std::uintptr_t copy = PuppetCloneActor();
    ReadAny(copy + game::kActorMotion, &motion);
    g_second = {copy, true, g_frame, motion, "a die or card's maker"};
    return true;
}

void NoteSecondCapture(const std::uint64_t* args) {
    if (g_inJumpCall) return;  // the jump follow's capture of the other Sora: its own, with no hook (kBothJumps)
    const std::uintptr_t grabber = ActorArg(args[0]), actor = ActorArg(args[1]), copy = PuppetCloneActor();
    std::uintptr_t sora = 0, hook = 0;
    if (!grabber || !actor || !copy || !ReadAny(ExeBase() + game::kListHead, &sora) || (actor != sora && actor != copy))
        return;
    const int holds = GrabSyncHolding(grabber);  // 1 our Sora, 2 the copy
    const std::uintptr_t held = holds == 2 ? copy : holds == 1 ? sora : 0;
    if (!held || held == actor || !ReadAny(held + game::kActorHook, &hook) || !hook) return;
    // Hooked itself already: a later step of the script's own sequence on that player, whose hook may end right after it (the
    // flight of Xaldin's Jump, both players in one at once: it was freed in mid-air, F1218, TODO 1.528).
    if (ReadAny(actor + game::kActorHook, &hook) && hook) return;
    // A kBothBlocks boss's block capture while its combo holds the other Sora: the script's own, let go by its push
    // (F1266, TODO 1.394).
    const BothBlockRow* blockRow = BothBlockRowOf(grabber);
    if (blockRow && static_cast<std::int32_t>(args[2]) == blockRow->block) return;
    // The follower's own captures by its boss (its Leap 253, a stomp's 254) are the script's own, as in the one-player
    // game (F1022, F1011): kept, and the hold loop takes it back to the hold motion (TODO 1.338 step 3).
    if (actor == copy && copy == g_follower.copy && GrabSyncFollows(grabber)) {
        ++g_follower.kept;
        if (FollowerLogs())
            Log("grab sync: follower: %s's capture (motion %d) of the copy kept: its own", Model(grabber),
                static_cast<int>(args[2]));
        return;
    }
    g_second = {actor, actor == copy, g_frame, static_cast<int>(args[2]), {}};
    std::snprintf(g_second.by, sizeof(g_second.by), "%s", Model(grabber));
}

void CheckSecondCapture() {
    if (!g_second.actor || g_frame - g_second.frame < 2) return;  // its hook comes in the capture's frame; one spare
    const SecondCapture s = g_second;
    g_second = {};
    std::uintptr_t sora = 0, hook = 0;
    std::uint32_t flags = 0;
    if (s.copy ? s.actor != PuppetCloneActor() : (!ReadAny(ExeBase() + game::kListHead, &sora) || s.actor != sora))
        return;  // not that player any more (a room change, the copy remade)
    static std::uint32_t kept = 0, freed = 0;
    const char* who = s.copy ? "the copy" : "our Sora";
    if (!ReadAny(s.actor + game::kActorHook, &hook) || hook) {
        if (kept++ < 40)
            Log("grab sync: %s's capture (motion %d) of %s while it held the other player kept: hooked since (its "
                "script's own, TODO 1.332; %u so far)", s.by, s.motion, who, kept);
        return;
    }
    if (!ReadAny(s.actor + game::kActorMotionFlags, &flags) || !(flags & kCaptured)) return;  // out of it already
    __try {
        IdleUnlessCarpet(s.actor, s.copy ? "the copy, caught by a grabber holding our Sora"
                                         : "our Sora, caught by a grabber holding the copy");
        PuppetSetMotion(s.actor, 0);  // the idle alone left our Sora in 254 for 12 s (bench 2026-11-29), as FreeGrabMotion
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("grab sync: freeing %s from a second capture failed (exception)", who);
        return;
    }
    if (freed++ < 40)
        Log("grab sync: %s's capture (motion %d) of %s while it held the other player freed: no hook came, nothing "
            "would let go of it (one player at a time, TODO 1.332; %u so far)", s.by, s.motion, who, freed);
}

void FriendFormFrame() {
    if (StandInPeerCaptureForm()) g_formSent = 0;
    if (!g_formSent || GetTickCount64() - g_formSent < kFormAnswerMs) return;
    g_formSent = 0;  // the friend's game refused it: the script's fade out comes off the copy too (TODO 1.506)
    StandInFadeBack(PuppetCloneActor(), "the copy");
}

}  // namespace

void GrabSyncAfterCall(int table, int index, const std::uint64_t* args, std::uint64_t result) {
    if (!g_on || !g_host) return;
    if (table == 2 && index == 20) {  // a magic thread's start: his combo's (TODO 1.394)
        NoteComboThread(args, result);
        return;
    }
    if (table == 1 && index == 29) NoteComboCapture(args);  // his combo's capture (TODO 1.394)
    if (table == 1 && index == 18) {  // a script's attach of the copy itself
        const std::uintptr_t copy = PuppetCloneActor();
        if (copy && ActorArg(args[0]) == copy) {
            if (args[3] & 1) HoldOn(copy, ActorArg(args[1]));
            else g_carryWait = {};  // a new attach of the copy writes its own flags
            return;
        }
    }
    FollowerAfterCall(table, index, args, result);
}

// Host: the friend went down on a ride it steers (a claymore): the ride's thread would run its full time with the copy on
// it (TODO 1.364). Ended here, and the copy freed as a second capture is: the claymore lets go once its capture is over.
// Only a steered ride: other holds' threads carry their RC's payoff.
static void EndDownedRide(std::uintptr_t copy) {
    PeerPose peer{};
    std::uintptr_t thread = 0;
    if (!g_grab || !g_rideSteered || !copy || !AvatarLinkPeerNow(peer) || !peer.downed ||
        !ReadAny(copy + game::kActorHook, &thread) || !thread || thread != g_rideThread)
        return;
    std::int32_t motion = 0;
    ReadAny(copy + game::kActorMotion, &motion);
    reinterpret_cast<PFN_Actor>(ExeBase() + game::kReleaseHook)(copy);
    g_second = {copy, true, g_frame, motion, "a downed friend's ride"};
    Log("grab sync: the friend's Sora is down on its ride: the ride ended, the copy let go");
}

// The asking script's code right after its trap_event_is_exec (thread +0 its program, code at +0x10 in u16 words; +8 its
// pc, already past the call: L2185) is a beqz over a camera cancel (1/223) or reset (1/295) within 4 instructions: it
// ends its camera only if a scene runs (the MCP walls, F1043). Waits and other uses of the answer don't match (L2184).
bool EndsCameraIfScene() {
    std::uintptr_t thread = WorldCensusScriptThread(), prog = 0;
    std::int32_t pc = 0;
    if (!thread || !ReadAny(thread, &prog) || !prog || !ReadAny(thread + 8, &pc) || pc < 0) return false;
    auto word = [&](std::int32_t at) {
        std::uint16_t w = 0xFFFF;  // unread: no known instruction
        ReadAny(prog + 0x10 + static_cast<std::uintptr_t>(at) * 2, &w);
        return w;
    };
    if ((word(pc) & 0xFFCF) != 0x0047) return false;  // beqz rel16: skips to pc + 2 + rel when 0
    const std::int32_t end = pc + 2 + static_cast<std::int16_t>(word(pc + 1));
    static constexpr std::int8_t kWords[12] = {0, 2, 3, 2, 1, 1, 1, 2, 2, 1, 2, 3};  // per opcode (OpenKH Bdxio's table)
    for (std::int32_t at = pc + 2, n = 0; at < end && n < 4; ++n) {
        const std::uint16_t w = word(at);
        const int op = w & 0xF;
        if (op == 0xA && (w >> 6) == 1 && (word(at + 1) == 223 || word(at + 1) == 295)) return true;
        if (op >= 12) return false;
        at += op == 0 ? ((w & 0x30) <= 0x10 ? 3 : 2) : kWords[op];  // push / push.s carry 32 bits
    }
    return false;
}

void GrabSyncAfterEventAsk(std::uintptr_t by, std::uint64_t* args) {
    // shortcut: told for 1 s after the let go at most (the walls end their RC before it); a script asking later about a
    // camera it never ended gets the real answer. Upgrade if a grabber is seen asking later.
    constexpr std::uint64_t kAfterLetGo = 60;
    if (!by || by != g_cameraBy || !g_holdCamera || by == g_bothBy || (!g_grab && g_frame - g_letGoFrame > kAfterLetGo))
        return;
    if (static_cast<std::uint32_t>(args[0]) != 0) return;  // a scene runs in our game anyway
    if (!EndsCameraIfScene()) return;  // Data Lexaeus times a white-out with the same ask: he keeps the real answer
    args[0] = (args[0] & 0xFFFFFFFF00000000ull) | 1;      // its type tag kept
    static std::uint32_t told = 0;
    if (told++ < 20)
        Log("grab sync: %s's script asked whether a scene runs: yes, its camera plays in the friend's game (%u so far)",
            Model(by), told);
}

void GrabSyncAfterFormAsk(std::uint64_t* args) {
    if (!g_on || !g_host || static_cast<std::uint32_t>(args[0]) == kFormCaptured ||
        !(StandInWeAreCaptured() || FriendInCaptureForm()))
        return;
    args[0] = (args[0] & 0xFFFFFFFF00000000ull) | kFormCaptured;  // its type tag kept
    static std::uint32_t told = 0;
    if (told++ < 20 || told % 1200 == 0)
        Log("grab sync: %s's script asked the player's form: %u, %s a die or card (%u so far)", Model(WorldCensusScriptActor()),
            kFormCaptured, StandInWeAreCaptured() ? "our Sora is" : "the friend is", told);
}

bool GrabSyncFollows(std::uintptr_t boss) {
    return g_on && g_host && boss && g_follower.live && g_follower.epoch == WorldSyncEpoch() &&
           !std::strcmp(Model(boss), g_follower.row->model);
}

bool GrabSyncHolds(int table, int index, const std::uint64_t* args) {
    PutFlagBack();  // TODO 1.394: a kBothBlocks flag turned off for one handler run
    if (table == 1 && (index == 70 || index == 71) && static_cast<std::int32_t>(args[1]) == 8 && CoopActive())
        NoteProtect(index == 70, ActorArg(args[0]));
    // Either game: a capture (1/29) whose grabber names no live actor would read 0 + 0x158 at exe+0x3C7C6F (the
    // friend's Guard on a Large Body, TODO 1.142): skipped, so that move does nothing instead of crashing.
    if (table == 1 && index == 29 && CoopActive() && !ActorArg(args[0])) {
        static std::uint32_t skipped = 0;
        if (skipped++ < 20)
            Log("grab sync: %s's capture (motion %d) of %s skipped: its grabber %08X names no live actor (the game "
                "would crash on it; %u so far)", Model(WorldCensusScriptActor()), static_cast<int>(args[2]),
                ActorArg(args[1]) == PuppetCloneActor() ? "the copy" : Model(ActorArg(args[1])),
                static_cast<std::uint32_t>(args[0]), skipped);
        return true;
    }
    if (!g_host && g_scriptGrabGuard && table == 1 && (index == 29 || index == 112 || index == 18) && CoopActive() &&
        RefuseOwnGrab(index, args))
        return true;
    // Friend (TODO 1.50): our own bike's beam hooks its rider and Riku; he rides with the host's Sora, so ours fires it
    // without him (his captures run on that hook's thread; nothing waits for it).
    if (!g_host && table == 1 && index == 112 && CoopActive() && WorldSyncOwnRide(WorldCensusScriptActor()) &&
        WorldSyncSkipAi(ActorArg(args[0]))) {
        static std::uint32_t logged = 0;
        if (logged++ < 20)
            Log("grab sync: our own %s's hook of %s not run: the host runs that companion", Model(WorldCensusScriptActor()),
                Model(ActorArg(args[0])));
        return true;
    }
    if (!g_on || !g_host || !CoopActive()) return false;
    if (((table == 1 && index == 309) || (table == 2 && index == 25)) && NoteStrikeHit(table, args)) return true;  // 1.387
    // A script that kills the player outright (1/209: Marluxia's count at 0) takes no HP: the game starts its Game Over at
    // once, with the other player still up. It counts as a lethal hit: that player goes down, in their own game (TODO 1.287).
    // His script kills 'the player', here the nearer Sora, not the one his attack touched (its 1/309 in the same frame):
    // the touched one it is, unless that one is protected (1/225, which his script asked about the other).
    static struct { std::uintptr_t by, who; std::uint64_t frame; } touched {};
    if (table == 1 && (index == 309 || index == 209)) {
        const std::uintptr_t copy = PuppetCloneActor(), sora = ReadExe<std::uintptr_t>(game::kListHead);
        const auto aSora = [&](std::uintptr_t x) { return x && (x == copy || x == sora); };
        if (index == 309) {
            const std::uintptr_t x = DecodeHandle(static_cast<std::uint32_t>(args[0]));
            touched = {WorldCensusScriptActor(), aSora(x) ? x : 0, g_frame};
        } else {
            std::uintptr_t who = ActorArg(args[0]);
            const bool other = aSora(who) && aSora(touched.who) && touched.who != who && touched.frame == g_frame &&
                               touched.by == WorldCensusScriptActor();
            if (other) {
                who = touched.who;
                std::uint64_t in[16] = {kTagAddr | HandleOf(who)};
                const bool spared = WorldCensusCallHooked(1, 225, in) && static_cast<std::int32_t>(in[0]) == 1;
                Log("grab sync: %s's script kills the player, but its attack touched %s: that one%s (TODO 1.287)",
                    Model(touched.by), who == copy ? "the copy" : "our Sora", spared ? ", who is protected: nobody" : "");
                if (spared) return true;
            }
            if (who && who == copy) {
                SendPlayerCall(table, index, args);
                return true;
            }
            if (who && who == sora) {
                if (LethalScript(who)) return true;
                if (other) return PuppetApplyHp(who, -static_cast<int>(ReadExe<std::uint32_t>(game::kSoraSlot)), 0), true;
            }
        }
    }
    if (table == 1 && (index == 42 || index == 43)) {  // func_obj_control_off / _on by a script (the control-off window)
        std::uintptr_t by = WorldCensusScriptActor();
        ClearVictimsOnRoomChange();
        if (index == 42 && by && by != g_controlOffBy) {
            g_controlOffBy = by;
            g_controlOffTick = GetTickCount64();
            Log("grab sync: %s's script turns our control off: it holds the player it hooked until its control_on",
                Model(by));
        } else if (index == 43 && by && by == g_controlOffBy) {
            g_controlOffBy = 0;
            Log("grab sync: %s's script turns our control on", Model(by));
        }
    }
    if (IsPlayerFormCall(table, index)) return HoldPlayerCall(table, index, args);
    if (table == 0 && (index == 31 || index == 32)) {  // func_screen_whiteout / whitein
        std::uintptr_t by = WorldCensusScriptActor(), copy = PuppetCloneActor();
        // A kBothBlocks boss's flash: his combo hook's, its Sora's game; his block's, each presser's (RowFlashTo)
        if (const int rowTo = by ? RowFlashTo(by, index) : 0) {
            if (rowTo & 2) QueueFlash(index, args[0]);
            if ((rowTo & 1) || OurWhitein(by, index)) {
                NoteOurFlash(by, index);
                return false;
            }
            ++g_heldBack;
            return true;
        }
        if (!g_grab && !FriendsScript(by)) {
            // A boss with nobody in its hands whites out for an arena change (Xigbar, Zexion's big move's end): both screens
            // (TODO 1.327). Its white-in goes only after a white-out that went.
            static std::uintptr_t whiteBy = 0;  // compared only
            // One frame long (1.0f): a grab's own flash, before its capture (Data Roxas's steal): its player's screen only.
            const bool both = index == 31 ? by && Model(by)[0] == 'B' && static_cast<std::uint32_t>(args[0]) != 0x3F800000u && !GrabSyncHolding(by) && !GrabSyncCapturing(by, false) &&
                                                !GrabSyncCapturing(by, true) && !ReactionSyncUsedLately(by, 600)
                                          : by && by == whiteBy;
            if (both) whiteBy = index == 31 ? by : 0;  // another script's flash in between doesn't forget him
            if (both) {
                QueueFlash(index, args[0]);
                if (Logs()) Log("grab sync: %s's %s with nobody held: both screens", Model(by), index == 31 ? "white-out" : "white-in");
                NoteOurFlash(by, index);
                return false;
            }
            // An enemy's flash while its script has the copy as the player: kept for its camera (ParkedFlash).
            if (!g_holdCamera || !copy || ReadAt<std::uintptr_t>(ExeBase() + game::kPlayerPtr) != copy || !EnemysScript(by) ||
                g_flashCount == 4) {
                NoteOurFlash(by, index);
                return false;
            }
            g_flashes[g_flashCount++] = {by, args[0], index, AvatarLinkNowMs(), Model(by)};
            return true;
        }
        QueueFlash(index, args[0]);
        // A follow's boss shows its grab to both players: its flashes run here too (TODO 1.338 step 3).
        const bool follow = GrabSyncFollows(by);
        if (!g_holdCamera || OurWhitein(by, index) || follow) {
            if (follow) {
                ++g_follower.flashes;
                if (FollowerLogs())
                    Log("grab sync: follower: %s's %s sent to the friend and run in our game too", Model(by),
                        WorldCensusTrapName(0, index));
            } else if (g_holdCamera && Logs()) {
                Log("grab sync: %s's whitein sent to the friend and run in our game too: its whiteout ran here", Model(by));
            }
            NoteOurFlash(by, index);
            return false;
        }
        ++g_heldBack;
        return true;
    }
    if (table == 6 && index == 13) NotePartyWarp(WorldCensusScriptActor());  // trap_friend_force_warp (kBothJumps)
    if (table != 1) return false;
    // fly, place, facing, capture, motion end, idle: a kBothJumps jump's calls on the Sora it took, made on the other
    // too (the idle alone leaves a capture's motion playing: the follower stood in 255 for ~10 s, bench 2026-12-03)
    if (index == 58 || index == 217 || index == 79 || index == 29 || index == 13 || index == 74)
        JumpFollowCall(index, args);
    if (index == 29 || index == 13) BlockFollowCall(index, args);  // TODO 1.387
    // Luxord places his player with 1/217 as he changes the arena (L2567): only the other Sora is brought along, this call goes
    // on as any teleport of a held one (issue 12, TODO 1.554).
    // Not a kBothJumps jump's: it brings both by itself, and the idle of an arena place ends its flight (TODO 1.171).
    if (index == 217 && g_on && g_host && CoopActive() && !BothJumpRow(WorldCensusScriptActor())) ArenaCall(index, args);
    // 1/73 trap_obj_hover(actor, vec, factor) by an enemy's script on the copy: kept for a ride (g_hoverFrame); runs here.
    if (index == 73) {
        std::uintptr_t copy = PuppetCloneActor();
        float v[4];
        if (g_on && g_host && copy && ActorArg(args[0]) == copy && EnemysScript(WorldCensusScriptActor()) &&
            ReadVec(args[1], v)) {
            std::memcpy(g_hoverVec, v, sizeof(v));
            std::uint32_t bits = static_cast<std::uint32_t>(args[2]);  // the float's bits, as the game reads them
            std::memcpy(&g_hoverFactor, &bits, sizeof(bits));
            g_hoverFrame = g_frame;
        }
        return false;
    }
    // The scope view (1/281 begin, 1/283 end; TODO 1.82 Part 2): any enemy's, field object's or NPC's script with a
    // world sync number; it runs in our game too. Begin names the actor the scope follows: ours of it runs it there.
    if (index == 281 || index == 283) {
        std::uintptr_t by = WorldCensusScriptActor();
        std::uint16_t instance = 0;
        if (!by || !WorldSyncNetIdOf(by, &instance)) return false;
        Event e{};
        e.op = index == 281 ? kOpScopeBegin : kOpScopeEnd;
        std::uintptr_t scoped = index == 281 ? WorldMirrorActorArg(args[0]) : by;
        e.netId = scoped ? WorldSyncNetIdOf(scoped, &instance) : 0;
        e.instance = instance;
        if (index == 281) {
            if (!e.netId) {
                if (Logs()) Log("grab sync: %s's scope begin not sent: its actor has no world sync number", Model(by));
                return false;
            }
            e.a = static_cast<std::int32_t>(args[1]);
            e.raw = args[1];
        }
        Queue(e);
        if (Logs()) Log("grab sync: %s's %s sent to the friend (run in our game too)", Model(by), kOpNames[e.op]);
        return false;
    }
    // A fade on a Sora (1/19 out, 1/20 in; TODO 1.86): that Sora's motion fades it in both games, but an enemy's script
    // fades it back only here (F1010). Any tag on the Sora: Data Xigbar's Warp Snipe passes its user tagged
    // 0x3F3F3F40 (F1008), so the handle is matched against our two Soras, not read as an actor argument.
    if (index == 19 || index == 20) {
        const std::uintptr_t by = WorldCensusScriptActor();
        std::uint16_t instance = 0;
        if (!by || !WorldSyncNetIdOf(by, &instance)) return false;
        const std::uintptr_t who = DecodeHandle(static_cast<std::uint32_t>(args[0]));
        std::uintptr_t ours = 0;
        ReadAny(ExeBase() + game::kListHead, &ours);
        Event e{};
        e.op = kOpSoraFade;
        e.a = !who ? 0 : who == PuppetCloneActor() ? 1 : who == ours ? 2 : 0;
        if (!e.a) return false;
        e.b = index;
        e.raw = args[1];
        Queue(e);
        if (Logs())
            Log("grab sync: %s's fade %s (%u) on %s sent to the friend (run in our game too)", Model(by),
                index == 19 ? "out" : "in", static_cast<std::uint32_t>(args[1]), e.a == 1 ? "the copy" : "our Sora");
        return false;
    }
    if (index == 18) ArenaRide(args);  // a script carrying the Sora it just placed (TODO 1.366); the copy's below
    if (index == 36 || index == 37 || index == 148 || index == 153) {
        if (index == 148) {  // on a party member, never a Sora: not one of the two below
            PartyWarpPlace(args);
            RideEndPlace(args);
        }
        const bool arena = !(g_oldArena && index == 153) && ArenaCall(index, args);
        if (!arena && index == 148) ScriptPlace(args);  // never both for one call
        if (arena || index != 153) return false;        // a 1/153 with no parts swapped is a grab's place: below
    }
    // trap_camera_reset, or trap_camera_cancel(flag) (Beast 05/03 and Data Luxord end their scene camera with it: the
    // friend's camera stayed, TODO 1.120 / 1.170), by the one whose camera went to the friend, or by a friend's script
    if (index == 295 || index == 223) {
        std::uintptr_t by = WorldCensusScriptActor();
        if (!by || (by != g_cameraBy && !FriendsScript(by))) return false;
        Event e{};
        std::uint16_t instance = 0;
        e.netId = WorldSyncNetIdOf(by, &instance);
        e.instance = instance;
        e.op = index == 295 ? kOpCameraReset : kOpCameraCancel;
        e.a = static_cast<std::int32_t>(args[0]);
        Queue(e);
        bool both = by == g_bothBy || OwnsEveryCamera(by);
        if (Logs())
            Log("grab sync: %s's %s sent to the friend%s", Model(by), kOpNames[e.op],
                both ? " (run in our game too)" : g_holdCamera ? " (not run in our game)" : "");
        g_cameraBy = g_bothBy = 0;
        if (!g_holdCamera || both) return false;
        ++g_heldBack;
        return true;
    }
    if (index == 207) {  // trap_camera_watch(actor) by the grabber holding the copy, or by a friend's script
        std::uintptr_t by = WorldCensusScriptActor(), watched = ActorArg(args[0]), copy = PuppetCloneActor();
        const int rowTo = by ? RowSorasTo(by, true, "camera watch") : 0;  // a kBothBlocks boss's: the Soras he holds
        if (rowTo == 1) return false;                // our Sora's only: run here, not sent
        if (!by || !watched || !copy || !(rowTo || (g_grab && by == g_grabber) || FriendsScript(by))) return false;
        Event e{};
        e.op = kOpWatch;
        e.a = watched == copy ? 1 : watched == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead) ? 2 : 0;
        if (!e.a) {
            std::uint16_t instance = 0;
            e.netId = WorldSyncNetIdOf(watched, &instance);
            e.instance = instance;
            if (!e.netId) return false;  // the friend's game has no such actor: the watch stays ours
        }
        Queue(e);
        g_cameraBy = by;
        if (rowTo == 3) g_bothBy = by;
        if (Logs())
            Log("grab sync: %s's camera watch on %s sent to the friend%s", Model(by), e.a == 1 ? "the copy" : Model(watched),
                rowTo == 3 ? " (run in our game too)" : g_holdCamera ? " (not run in our game)" : "");
        if (!g_holdCamera || rowTo == 3) return false;
        ++g_heldBack;
        return true;
    }
    if (index == 102 || index == 28 || index == 112) FollowerBeforeCall(index, args);  // TODO 1.338 step 3
    if (index == 29) NoteSecondCapture(args);
    if (index == 29) NoteVictim(ActorArg(args[0]), ActorArg(args[1]));
    if (index == 112) NoteVictim(WorldCensusScriptActor(), ActorArg(args[0]), true);  // trap_obj_hook(actor, pc, owner)
    int target;  // the argument that is the grabbed actor
    switch (index) {
        case 74: case 153: case 79: case 102: case 220: case 146: target = 0; break;  // idle, reset_pos, set_dir,
                                                                                     // detach, move_to_space, hitback
        case 1: target = 0; break;                    // set_rot (actor, angle): only held or with a grab (TODO 1.367)
        case 179: case 180: target = 0; break;        // set_fall_motion, set_land_motion (actor, motion)
        case 58: case 217: target = 0; break;         // fly (actor, vec, factor), set_pos_trans (actor, vec):
                                                      // only in a grab, below
        case 55: case 128: target = 0; break;         // method_obj_jump (actor, speed, motion, f, flag), sysjump
        case 29: case 18: target = 1; break;          // motion_capture, attach (grabber first)
        case 157: case 219: target = 2; break;        // camera_start (owner, name, target)
        case 164: target = -1; break;                 // camera_start_global (owner, name)
        default: return false;
    }
    std::uintptr_t copy = PuppetCloneActor();
    if (!copy) return false;
    std::uintptr_t by = WorldCensusScriptActor();
    if (!EnemysScript(by)) return false;  // only enemies', field objects' and NPCs' scripts
    // A grabber taking itself off the copy (Cerberus at its '20' shot, F489): ours comes off our Sora then too, not at
    // the let go, or world sync drags it along with our thrown Sora (Data Roxas's steal now too).
    std::uintptr_t off = index == 102 ? ActorArg(args[0]) : 0;
    bool offCopy = off && off != copy && DecodeHandle(ReadAt<std::uint32_t>(off + game::kActorParent)) == copy;
    // A scene camera on the grabber itself (or on nothing) counts while that grabber holds the copy.
    bool ownCamera = target == 2 && g_grab && by == g_grabber && ActorArg(args[0]) == by &&
                     (ActorArg(args[2]) == by || !ActorArg(args[2]));
    // The copy put on its grabber's bone, the other way round (the steamboat's hook: trap_obj_attach(copy, F_WI390,
    // 23, 0, 0, 0)): sent too, or the friend's Sora only follows by place, falls under its own gravity and its game
    // swaps the hang motion for the fall one (your look, 2026-11-15).
    bool copyOn = index == 18 && ActorArg(args[0]) == copy;
    bool onCopy = target < 0 ? g_grab : ActorArg(args[target]) == copy || copyOn;
    // A camera by a script the friend's command or grab made (the chandelier's on itself, F389): the friend's too.
    bool camera = index == 157 || index == 219 || index == 164;
    bool friends = camera && !ownCamera && !onCopy && FriendsScript(by);
    // An enemy's camera on itself (or on nothing) while its script has the copy as the player, grab or not: Cerberus
    // starts its grab's camera before it hooks the copy (F485), and your pick 2026-11-10 (TODO 1.179) sends such a
    // camera to the friend even when no grab follows. Not 1/164: Data Luxord's arena change starts one and his script
    // waits for it with trap_event_is_exec (~180 frames in a host log), so it stays here.
    bool forCopy = target == 2 && !g_grab && !onCopy && !friends && ActorArg(args[0]) == by &&
                   (ActorArg(args[2]) == by || !ActorArg(args[2]));
    // A camera of the exception table: both games, whichever Sora its script aims at. camera_start (owner, name, target)
    // and camera_start_global (owner, name) alike (Data Luxord's is the global one, TODO 1.317).
    char cameraName[8] = {};
    bool both = false;
    if ((target == 2 || index == 164) && ActorArg(args[0]) == by && ReadName(args[1], cameraName))
        for (const BothCamera& row : kBothCameras)
            both |= RowIsFor(row, by) && (!row.name || !std::strcmp(cameraName, row.name));
    if (both && OwnsEveryCamera(by)) {  // a no-name row: each camera name it takes in, logged once (cameras not seen yet)
        static char seen[8][8] = {};
        int k = 0;
        while (k < 8 && seen[k][0] && std::strcmp(seen[k], cameraName)) ++k;
        if (k < 8 && !seen[k][0]) {
            std::memcpy(seen[k], cameraName, sizeof(seen[k]));
            Log("grab sync: %s's camera '%s' runs in both games (its row covers all its cameras)", Model(by), cameraName);
        }
    }
    // While the copy follows our Sora through a kBothGrabs boss's grab, that boss's cameras show both players their
    // grab: both games, as a kBothCameras row, its resets too (g_bothBy; TODO 1.338 step 3).
    // A jump follow's object: its jump's cameras show both players their jump (kBothJumps, TODO 1.171).
    if (camera && !both && JumpFollows(by)) {
        both = true;
        if (!cameraName[0]) ReadName(args[1], cameraName);
        if (g_jumpLogs++ < 40)
            Log("grab sync: jump follow: %s's camera '%s' runs in both games", Model(by), cameraName);
    }
    if (camera && !both && GrabSyncFollows(by)) {
        both = true;
        ++g_follower.cameras;
        g_follower.cameraBy = ActorArg(args[0]);  // the camera case below marks it as g_cameraBy and g_bothBy
        if (!cameraName[0]) ReadName(args[1], cameraName);
        if (FollowerLogs()) Log("grab sync: follower: %s's camera '%s' runs in both games", Model(by), cameraName);
    }
    // A camera an enemy starts on itself while control is still off from a scene that is over (that scene's script asked for
    // it, 4/56) is what gives it back, to both players: both games. Marluxia's opening went to the friend's alone, and the
    // host's Sora, the copy's hook thread and his counter stood still for the whole fight (TODO 1.287, 1.288).
    if ((index == 157 || index == 219) && !both && ActorArg(args[0]) == by && !g_controlOffBy &&
        !ReadExe<std::uintptr_t>(game::kCurrentEvent) && (ReadExe<std::uint32_t>(game::kFrozenGroups) & 3) == 3) {
        both = true;
        if (!cameraName[0]) ReadName(args[1], cameraName);
        Log("grab sync: %s's camera '%s' runs in both games: control is still off from the scene before it (TODO 1.287)",
            Model(by), cameraName);
    }
    if (forCopy && ReadAt<std::uintptr_t>(ExeBase() + game::kPlayerPtr) != copy) {
        forCopy = false;
        if (!both && g_ownPlayerCameras++ < 20)
            Log("grab sync: %s's own scene camera left in our game: its player is our Sora (%u so far)", Model(by),
                g_ownPlayerCameras);
    }
    // Its camera runs here now: the flashes before it are ours, and so is its next reset.
    auto stayHere = [&] {
        RunParkedFlashes(by);
        if (by == g_cameraBy) g_cameraBy = 0;
        return false;
    };
    bool bothOnly = false;  // sent for that reason alone: it is nobody's grab
    if (!ownCamera && !onCopy && !friends && !forCopy && !offCopy) {
        if (!both) return camera ? stayHere() : false;
        RunParkedFlashes(by);
        bothOnly = true;
    }
    // A push, landing or fly only while held: a fly just before the grab (a cylinder's jump flies the copy, then
    // places, faces and captures it, TODO 1.171) goes with the grab, first; with no grab the friend's game would fly
    // its Sora with nothing to end it.
    // Its teleport to the scene's place (set_pos_trans, after the fly) too, or held places ease the friend's Sora
    // there over ~5 frames while the jump's motion already draws from that place (bench 2026-12-03).
    if ((index == 146 || index == 179 || index == 180 || index == 58 || index == 217) && !g_grab) {
        float v[4] = {};
        if ((index == 58 || index == 217) && onCopy && ReadVec(args[1], v))
            NoteEarlyMotion(by, index == 58 ? kOpFly : kOpPlaceTrans, static_cast<std::int32_t>(args[2]), v);
        else if (index != 146 && index != 58 && index != 217 && onCopy)
            NoteEarlyMotion(by, index == 179 ? kOpFallMotion : kOpLandMotion, static_cast<std::int32_t>(args[1]));
        return false;
    }
    // A field object's launch of the copy (TODO 1.193, your pick B: the scaffold F_WI360's hook thread, L317): its
    // flag-1 jump goes to the friend with no grab, so no held places and no let go cut the flight (a flag-1 jump
    // lands by itself, F412; a flag-0 one needs the let go to leave its motion 3, F413).
    bool launch = false;
    if (index == 55 && !g_grab && onCopy && ReadAt<std::uint32_t>(by + game::kActorTeam) == 3) {
        std::uintptr_t hook = ReadAt<std::uintptr_t>(copy + game::kActorHook);
        std::uint32_t flag = static_cast<std::uint32_t>(args[4]);
        launch = flag && hook;
        if (launch) g_launchBy = by, g_launchFrame = g_frame;  // from the jump seen, not its send (aggro waits on it)
        if (g_launchLogs++ < 20)
            Log("grab sync: %s's jump on the copy (flag %u, the copy %s): %s", Model(by), flag,
                hook ? "hooked" : "not hooked", launch ? "a launch, sent with no grab (TODO 1.193)" : "not sent");
    }
    // The hooker's jumps; and the copy's own climb when our Sora was hooked last (both climb, TODO 1.338).
    if ((index == 55 || index == 128) && !g_grab && !launch && GrabSyncLastHooked(by) != 2 &&
        !ReactionSyncBothPressNow(by, 2))
        return false;
    Event e{};
    bool hold = false;
    std::uintptr_t grabber = offCopy ? off : copyOn ? ActorArg(args[1]) : target >= 1 || index == 164 ? ActorArg(args[0]) : by;
    std::uint16_t instance = 0;
    e.netId = NetIdNow(grabber, &instance);
    e.instance = instance;
    if ((forCopy || bothOnly) && !e.netId) return stayHere();  // the friend's game has no such enemy to run it on
    if (offCopy && !e.netId) return false;
    switch (index) {
        case 74:
            e.op = kOpIdle;
            break;
        case 29:  // (grabber, actor, motion, blend)
        case 18:  // (grabber, actor, a, b): the grabber goes on the actor
            e.op = index == 29 ? kOpCapture : kOpAttach;
            e.a = static_cast<std::int32_t>(args[2]);
            e.b = static_cast<std::int32_t>(args[3]);
            e.raw = copyOn ? 1 : 0;  // attach: 1 = the copy goes on the grabber (its last two arguments, 0 here, aren't sent)
            break;
        case 153:
        case 79:
            e.op = index == 153 ? kOpPos : kOpDir;
            if (!ReadVec(args[1], e.v)) return false;
            break;
        case 1: {  // (actor, angle): sent as set_dir's vector, which faces the angle (+0x680 sin, +0x688 cos)
            const std::uint32_t bits = static_cast<std::uint32_t>(args[1]);
            float a;
            std::memcpy(&a, &bits, sizeof(a));
            if (a != a) return false;
            e.op = kOpDir;
            e.v[0] = std::sin(a);
            e.v[2] = std::cos(a);
            break;
        }
        case 102:
            e.op = kOpDetach;
            e.b = offCopy ? 1 : 0;
            break;
        case 220:  // (actor, float, flag): a = the float's bits; the game reads only the flag's low 32 bits
            e.op = kOpMoveToSpace;
            e.a = static_cast<std::int32_t>(args[1]);
            e.b = static_cast<std::uint32_t>(args[2]) != 0 ? 1 : 0;
            break;
        case 58:   // (actor, vec, factor): a = the float's bits, as the game reads them
        case 217:  // (actor, vec)
            e.op = index == 58 ? kOpFly : kOpPlaceTrans;
            if (!ReadVec(args[1], e.v)) return false;
            e.a = index == 58 ? static_cast<std::int32_t>(args[2]) : 0;
            break;
        case 179:
        case 180:  // (actor, motion): the game reads the motion's low 32 bits
            e.op = index == 179 ? kOpFallMotion : kOpLandMotion;
            e.a = static_cast<std::int32_t>(args[1]);
            break;
        case 55:  // (actor, speed, motion, float, flag): a = motion, b = the float's bits, raw = the flag
            e.op = kOpJump;
            if (!ReadVec(args[1], e.v)) return false;
            e.a = static_cast<std::int32_t>(args[2]);
            e.b = static_cast<std::int32_t>(args[3]);
            e.raw = static_cast<std::uint32_t>(args[4]);
            break;
        case 128:  // (actor, kind)
            e.op = kOpSysJump;
            e.a = static_cast<std::int32_t>(args[1]);
            break;
        case 146:  // (actor, vector, strength): a = the strength's low 32 bits, as the game reads them
            e.op = kOpHitback;
            if (!ReadVec(args[1], e.v)) return false;
            e.a = static_cast<std::int32_t>(args[2]);
            break;
        default:  // the cameras; v = where the owner is drawn, for the friend's log (F486)
            e.op = kOpCamera;
            e.b = target != 2 ? 0 : ActorArg(args[2]) == copy ? 1 : ActorArg(args[2]) ? 2 : 0;
            if (!ReadName(args[1], e.name)) return false;
            if (grabber) std::memcpy(e.v, reinterpret_cast<const void*>(grabber + 0x70), 12);
            if (grabber) e.v[3] = DrawnAngle(reinterpret_cast<const float*>(grabber + 0x40));  // research: its facing
            hold = g_holdCamera && !both;
            if (!both && g_copyDrawFrame + 3 <= g_frame) {  // research (TODO 1.418): not again within its 2 frames
                g_copyDrawFrame = g_frame;
                LogCopyDraw(0);
            }
            g_cameraBy = grabber;
            g_bothBy = both ? grabber : 0;
            SendParkedFlashes(by);  // its flash came first (Cerberus)
            break;
    }
    // A turn of a copy no grab holds yet: parked for this step's grab call, after its place (QueueParkedPlace); a
    // turn with no grab after it stays ours, as before.
    if (index == 1 && !(g_grab && CopyGrabbed(copy))) {
        g_parkedDir = e;
        g_parkedDirMs = AvatarLinkNowMs();
        g_dirParked = true;
        return false;
    }
    // A friend's script's camera alone isn't a grab, nor is one the enemy starts for the copy as its player.
    if (e.op != kOpDetach && !friends && !forCopy && !launch && !bothOnly) {
        // its place made just before, as the grab takes the copy (a capture or attach, or the copy hooked): first
        if (index == 29 || index == 18 || CopyGrabbed(copy)) QueueParkedPlace();
        StartGrab(grabber);
    }
    Queue(e);
    if (e.op == kOpCapture) g_peerInGrab = 0;
    if (hold) ++g_heldBack;
    if (Logs())
        Log("grab sync: %s's %s %s sent to the friend%s", Model(grabber), kOpNames[e.op],
            forCopy ? "with the copy as its player" : offCopy ? "off the copy" : bothOnly ? "for both games"
            : "on the copy", hold ? " (not run in our game)" : both ? " (run in our game too)" : "");
    return hold;
}

// Host: `actor` launched the copy less than a second ago (TODO 1.193). Kept rule: only the last launcher's address,
// for 60 frames, compared with the object being run; a new object at that address within that second only waits too.
bool GrabSyncCopyLaunchedBy(std::uintptr_t actor) {
    return g_on && g_host && actor && actor == g_launchBy && g_frame - g_launchFrame < 60;
}

int GrabSyncLastHooked(std::uintptr_t grabber) {
    if (!g_on || !g_host || !grabber) return 0;
    __try {
        ClearVictimsOnRoomChange();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    for (const Victim& v : g_victims)
        if (v.grabber == grabber) return v.copy ? 2 : 1;
    return 0;
}

namespace {
// The capture bit of a grab still playing on that player. Its own Limit's motions set the bit too (F1674): after one grab in
// the room, every later Limit read as held by that boss, which took no reaction and no last hit from it (TODO 1.481).
// In the second after a Limit, which still counts as running, a grab is known by its motion's file: the grabber's own (F151).
bool CaptureShows(std::uintptr_t player, bool copy, std::uintptr_t grabber) {
    std::uint32_t flags = 0;
    std::uintptr_t bank = 0, file = 0;
    return ReadAny(player + game::kActorMotionFlags, &flags) && (flags & kCaptured) &&
           (g_oldArena || !(copy ? MotionMirrorInLimit(player) : PuppetOurLimitRunning()) ||
            (ReadAny(player + game::kActorMotionBank, &bank) && ReadAny(grabber + 0x158, &file) && bank && bank == file));
}
}  // namespace

int GrabSyncHolding(std::uintptr_t enemy) {
    if (!g_on || !g_host || !enemy) return 0;
    __try {
        ClearVictimsOnRoomChange();
        for (const Victim& v : g_victims) {
            if (v.grabber != enemy) continue;
            std::uintptr_t player = v.copy ? PuppetCloneActor() : ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
            if (!player) return 0;
            if (ReadAt<std::uintptr_t>(player + game::kActorHook) != 0) return v.copy ? 2 : 1;
            // Its hook ended, a capture it started still plays (F749): it holds that player until the capture ends.
            if (g_capturedBy[v.copy] == enemy && CaptureShows(player, v.copy, enemy)) {
                if (GetTickCount64() - g_heldByCaptureLog >= 1000 && (g_heldByCaptureLog = GetTickCount64()))
                    Log("grab sync: %s holds %s by its capture (hook ended, motion %d)", Model(enemy),
                        v.copy ? "the friend's copy" : "our Sora", ReadAt<std::int32_t>(player + game::kActorMotion));
                return v.copy ? 2 : 1;
            }
            // Its script has our control off (func_obj_control_off): still its sequence on our Sora, whatever fills
            // the player slot now (Data Luxord's die, F752, F753).
            // The copy too: its penalty's control-off runs in our game (case B, bench 2026-11-20).
            if (g_controlOffBy == enemy && ControlStillOff()) {
                if (GetTickCount64() - g_heldByControlLog >= 1000 && (g_heldByControlLog = GetTickCount64()))
                    Log("grab sync: %s holds %s: its script has our control off (frozen groups %X)", Model(enemy),
                        v.copy ? "the friend's copy" : "our Sora", ReadAt<std::uint32_t>(ExeBase() + game::kFrozenGroups));
                return v.copy ? 2 : 1;
            }
            return 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}

bool GrabSyncHoldsPlayer(std::uintptr_t enemy) { return GrabSyncHolding(enemy) != 0; }

// Host: a capture `enemy` started on the friend's copy still plays (F749), hooked or not: Data Luxord's card B_EX210
// captures the copy at its Flip 624 with no hook, so it is no victim here (TODO 1.380). The capturer is a value
// compared, never read: `enemy` comes found again by the caller, the copy from PuppetCloneActor.
bool GrabSyncCapturesCopy(std::uintptr_t enemy) { return GrabSyncCapturing(enemy, true); }

bool GrabSyncCapturing(std::uintptr_t enemy, bool copy) {
    if (!g_on || !g_host || !enemy) return false;
    ClearVictimsOnRoomChange();
    const std::uintptr_t player = copy ? PuppetCloneActor() : ReadExe<std::uintptr_t>(game::kListHead);
    return player && g_capturedBy[copy] == enemy && CaptureShows(player, copy, enemy);
}

namespace {
// kBothGrabs is above (with the follower, TODO 1.338 step 3).
struct HostLead {
    std::uint32_t epoch;    // WorldSyncEpoch() it is for: a new room, a Continue or a Retry starts it again
    std::uintptr_t holder;  // the row's actor that grabbed our Sora: compared within that epoch only
    bool done;
};
HostLead g_lead{};
}  // namespace

bool GrabSyncHostLeads(std::uintptr_t boss) {
    if (!g_on || !g_host || !boss) return false;
    const char* model = Model(boss);
    bool row = false;
    for (const BothGrab& g : kBothGrabs) row = row || !std::strcmp(model, g.model);
    if (!row) return false;
    const std::uint32_t epoch = WorldSyncEpoch();
    if (g_lead.epoch != epoch) {
        g_lead = {epoch, 0, false};
        Log("grab sync: %s leads with our Sora: its player and target until it lets go of our Sora after its first "
            "grab (kBothGrabs, TODO 1.338)", model);
    }
    if (g_lead.done) return false;
    const int holds = GrabSyncHolding(boss);  // 1 our Sora, 2 the copy
    if (holds == 1 && !g_lead.holder) g_lead.holder = boss;
    if (holds == 2 || (boss == g_lead.holder && holds != 1)) {
        g_lead.done = true;
        Log("grab sync: %s %s: the nearer player again (kBothGrabs)", model,
            holds == 2 ? "holds the copy" : "let go of our Sora after its first grab");
        return false;
    }
    return true;
}

void GrabSyncLeadAgain(std::uintptr_t target, std::uint32_t command) {
    if (!g_on || !g_host || !target) return;
    const char* model = Model(target);
    for (const BothGrab& g : kBothGrabs) {
        if (!g.again || command != g.again || std::strcmp(model, g.model)) continue;
        g_lead = {WorldSyncEpoch(), 0, false};
        // Its script compares target and player in this frame, before the 10-frame sweep (interactive bench 2, F1016).
        AggroRetargetNow(target);
        Log("grab sync: command %u on %s starts its grab again: it leads with our Sora until it lets go (kBothGrabs, "
            "TODO 1.338)", command, model);
    }
}

bool GrabSyncCopyHookedBy(std::uintptr_t actor) {
    if (!g_on || !g_host || !actor || !g_grab || g_grabber != actor) return false;  // a launch's hook is no grab
    std::uintptr_t copy = PuppetCloneActor(), thread = 0, owner = 0;
    return copy && ReadAny(copy + game::kActorHook, &thread) && thread && ReadAny(thread + 0x60, &owner) && owner == actor;  // +0x60: a thread's owner (F670)
}

bool GrabSyncCopyHeldBy(std::uintptr_t actor) {
    if (!g_on || !g_host || !actor || !g_grab || g_grabber != actor) return false;
    std::uintptr_t copy = PuppetCloneActor();
    return copy && CopyGrabbed(copy);
}

bool GrabSyncWeaponThrown(std::uintptr_t weapon, std::uintptr_t holder, float out[8], std::int32_t* motion,
                          bool* euler) {
    __try {
        if (!weapon || !holder || DecodeHandle(ReadAt<std::uint32_t>(weapon + game::kActorParent)) == holder) return false;
        std::memcpy(out, reinterpret_cast<const void*>(weapon + 0x640 + 0x30), 8 * sizeof(float));
        if (motion) *motion = ReadAt<std::int32_t>(weapon + 0x180);
        if (euler) *euler = (ReadAt<std::uint32_t>(weapon + game::kActorFlags) & game::kFlagTurnEuler) != 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Kept: the weapon we took off and the bone it was on (+0x6A4, F243); only used for that same address while it is
// still off its holder, forgotten when it is back or another weapon is passed.
struct ThrownWeapon {
    std::uintptr_t weapon;
    std::int32_t bone;
};
ThrownWeapon g_thrownBy[kThrowers] = {};

void GrabSyncThrownWeapon(std::uintptr_t weapon, std::uintptr_t holder, const float* place, const float* rot,
                          std::int32_t motion, bool euler, int who) {
    if (who < 0 || who >= kThrowers) return;
    ThrownWeapon& g_thrown = g_thrownBy[who];
    std::uintptr_t exe = ExeBase();
    __try {
        std::uint32_t handle = 0;
        if (!ReadAny(weapon + game::kActorParent, &handle)) return;
        bool on = DecodeHandle(handle) == holder;
        if (!place) {
            if (!on && g_thrown.weapon == weapon) {
                reinterpret_cast<PFN_Attach>(exe + kAttach)(weapon, holder, g_thrown.bone, 0);
                // Its spin ends by itself: the two are still linked, so the holder's next motion rests it (F1840).
                Log("grab sync: our %s's thrown %s is back on its bone %d, its motion %d", who ? Model(holder) : "copy",
                    Model(weapon), g_thrown.bone, ReadAt<std::int32_t>(weapon + game::kActorMotion));
            }
            g_thrown = {};
            return;
        }
        if (on) {
            g_thrown = {weapon, ReadAt<std::int32_t>(weapon + game::kActorParent + 4)};
            reinterpret_cast<PFN_Actor>(exe + kDetach)(weapon);
            Log("grab sync: %s threw its %s: ours off its bone %d, its motion %d, ours %d", who ? Model(holder) : "the other player",
                Model(weapon), g_thrown.bone, motion, ReadAt<std::int32_t>(weapon + 0x180));
        } else if (g_thrown.weapon != weapon) {
            return;
        }
        std::memcpy(reinterpret_cast<void*>(weapon + 0x640 + 0x30), place, 3 * sizeof(float));
        std::memcpy(reinterpret_cast<void*>(weapon + 0x640 + 0x40), rot, 4 * sizeof(float));
        // What those numbers are: the detach clears it, and Strike Raid's three angles then read as a facing (TODO 1.513).
        auto* flags = reinterpret_cast<std::uint32_t*>(weapon + game::kActorFlags);
        *flags = euler ? *flags | game::kFlagTurnEuler : *flags & ~game::kFlagTurnEuler;
        if (motion >= 0 && ReadAt<std::int32_t>(weapon + 0x180) != motion)
            reinterpret_cast<PFN_MotionStep>(exe + game::kSetMotion)(weapon + 0x158, motion, 0.0f, 0.0f);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void GrabSyncAttach(std::uintptr_t actor, std::uintptr_t parent, int bone, int flags) {
    reinterpret_cast<PFN_Attach>(ExeBase() + kAttach)(actor, parent, bone, flags);
}

std::uintptr_t GrabSyncScopeActor() { return g_scopeActor; }
bool GrabSyncDrawnView(float* eye, float* look, std::int32_t* mode) { return DrawnView(eye, look, mode); }

void GrabSyncOnActorFree(std::uintptr_t actor) {
    if (!g_on || !actor) return;
    if (g_host) {  // a camera owner freed (a boss's death mid-RC, a room change): a later actor there isn't it (TODO 1.354)
        if ((actor == g_cameraBy || actor == g_bothBy) && Logs())
            Log("grab sync: %s freed: no longer a scene camera's owner", Model(actor));
        if (actor == g_cameraBy) g_cameraBy = 0;
        if (actor == g_bothBy) g_bothBy = 0;
        return;
    }
    // Also a scope our game began itself (its actor's brain on then): the game keeps that actor too (L2162).
    std::uintptr_t scoped = 0;
    std::int32_t mode = 0;
    if (actor != g_scopeActor && ReadAny(ExeBase() + game::kScopeActor, &scoped) && scoped == actor &&
        ReadAny(ExeBase() + game::kCameraMode, &mode) && mode == 7)
        g_scopeActor = actor, g_scopeModel = Model(actor);
    if (actor == g_scopeActor) EndScope("its actor is freed");
}

void GrabSyncIdleAction(std::uintptr_t actor, const char* what) { IdleUnlessCarpet(actor, what); }

bool GrabSyncOurSoraHeld() {
    return g_on && !g_host && g_captureFrame > g_releaseFrame && g_frame - g_captureFrame < kMaxFrames;
}

bool GrabSyncOurSoraHeldBy(std::uint16_t netId, std::uint16_t instance) {
    return netId && netId == g_capturedNet && instance == g_capturedInstance && GrabSyncOurSoraHeld();
}

bool GrabSyncCopyHeld() {
    if (!g_on || !g_host || !g_grab) return false;
    std::uintptr_t copy = PuppetCloneActor();
    return copy && CopyGrabbed(copy);
}

// Friend (TODO 1.456): the last place the host's script gave the players in this load of its room. The room's own start has no
// floor once a boss has changed the arena (Data Xigbar): our Sora fell there after a reload of ours, a Continue Alone.
struct {
    float v[4];
    std::uint16_t instance;
    std::uint32_t room, epoch;  // ours when it came: the same room, and the load it was made in
    bool valid;
} g_arenaPlace {};

void GrabSyncArenaAgain(std::uint16_t instance) {
    if (!g_arenaPlace.valid || g_arenaPlace.instance != instance || g_arenaPlace.room != RoomNow() ||
        g_arenaPlace.epoch == live::RoomEpoch())
        return;
    const std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    if (!sora) return;
    g_arenaPlace.epoch = live::RoomEpoch();
    float v[4];
    std::memcpy(v, g_arenaPlace.v, sizeof(v));
    __try {
        reinterpret_cast<PFN_Vec>(ExeBase() + game::kPlace)(sora, v);
        IdleUnlessCarpet(sora, "our Sora placed in the arena the host's script had changed before our load");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    Log("grab sync: our Sora placed at (%.0f, %.0f, %.0f), where the host's script put the players in this arena (TODO "
        "1.456)", v[0], v[1], v[2]);
}

void GrabSyncOnPacket(const char* buf, int n) {
    if (!g_on || g_host || n < static_cast<int>(sizeof(Packet))) return;
    Packet p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.version != kVersion || p.build != AvatarLinkBuild()) return;
    if (n != static_cast<int>(sizeof(Packet) + p.count * sizeof(Event))) return;
    for (int i = 0; i < p.count; ++i) {
        Event e;  // the calls come once each, in order (reliable grab stream)
        std::memcpy(&e, buf + sizeof(Packet) + i * sizeof(Event), sizeof(e));
        if (e.op == kOpArenaPlace && e.netId) {
            std::memcpy(g_arenaPlace.v, e.v, sizeof(g_arenaPlace.v));
            g_arenaPlace.instance = e.instance, g_arenaPlace.room = RoomNow(), g_arenaPlace.epoch = live::RoomEpoch();
            g_arenaPlace.valid = true;
        }
        if (e.op == kOpHeldPlace) AddHeldPlace(e);
        else if (g_inboxCount < kInboxSize) g_inbox[g_inboxCount++] = {e, g_frame, 0, 0};
        else {
            static std::uint32_t full = 0;
            if (full++ < 20) Log("grab sync: the host's call %u dropped: %d calls already waiting", e.op, g_inboxCount);
        }
    }
}

void GrabSyncAfterUpdate(std::uintptr_t actor) {
    if (!g_on || g_host || !actor || actor != ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) return;
    DirTrace(actor, "after our Sora's update");  // before our held write: where the game itself put it (TODO 1.367)
    if (GrabSyncOurSoraHeld() && InGrabMotion(actor)) KeepOursRiding(actor);
    if (g_grabPoseLeft) {  // this update drew our Sora's own pose: later blends start from it
        g_grabPoseLeft = false;
        if (Logs()) Log("grab sync: our Sora's first update out of the grab pose: its motions blend again");
    }
    if (g_cutMs && !g_placeCount) {  // a script place and no held stream after it (the link down): not kept forever
        std::uint32_t target = AvatarLinkPlaybackSenderMs();
        if (target && static_cast<std::int32_t>(target - g_cutMs) > static_cast<std::int32_t>(kStreamEndMs))
            EndStream("a script place with no held place for 2 s");
    }
    // A let go lost with the room or a reload of it (link down, a load, a Retry): not kept into the next grab. From a
    // hook: the map id stays beside the load epoch, which moves only at the next frame's start.
    static std::uint32_t room = 0, epoch = 0;
    if (RoomNow() != room || live::RoomEpoch() != epoch) {
        if (RoomNow() == room && (g_ownPlaceOurs || g_flown || g_dirSet) && Logs())
            Log("grab sync: the room reloaded: our ride state dropped (own place %d, flown %d, direction %d)",
                g_ownPlaceOurs, g_flown, g_dirSet);
        room = RoomNow(), epoch = live::RoomEpoch(), g_ownPlaceOurs = 0, g_rideSpeed = 0.0f, g_flown = false, g_dirSet = false;
        g_leftGrab = false;
        g_captureBank = 0;  // its file may be gone, and another's at that address
    }
    if (g_ownPlaceOurs == 3 && g_frame - g_ownPlaceOursFrame > kJumpMaxFrames) {  // its let go lost (code review)
        g_ownPlaceOurs = 0, g_flown = false, g_dirSet = false;
        Log("grab sync: a jump both make with no let go after 30 s: our game's jump ends here");
    }
    if (g_trace && g_ownPlaceOurs == 3 && g_frame % 6 == 0 && g_traceLines < 600) {  // a jump both make (TODO 1.171)
        char us[192] = "-", them[192] = "-";
        const std::uintptr_t copy = PuppetCloneActor();
        __try {
            TraceOne(us, sizeof(us), actor);
            if (copy) TraceOne(them, sizeof(them), copy);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        ++g_traceLines;
        Log("jump trace: our Sora: %s | our copy of the host's: %s", us, them);
    }
    if (g_ownPlaceOurs || StandInWeAreCaptured()) {  // our game places our Sora (TODO 1.172, 1.359)
        if (g_placeCount) EndStream("our Sora is a die or card: our game places it");
        return;
    }
    if (!g_placeCount) return;
    FollowHeldStream(actor);
}

// Not a jump follow's (3): the copy's own capture moves it as the friend's moves theirs, both from the same teleport;
// the friend's pose came 3-4 frames late on the landing's ~800 units a frame (the copy off-screen, bench 2026-12-03).
bool GrabSyncCopyPlacesItself() { return g_on && g_host && g_grab && g_ownPlace != 0 && g_ownPlace != 3; }

int GrabSyncJumpCopyCalls(std::uintptr_t copy) {
    if (!g_on || g_host || g_ownPlaceOurs != 3 || !copy) return 0;
    int ran = 0;
    float v[4];
    if (g_flown && KnownCode(game::kFly, game::kFlyBytes, sizeof(game::kFlyBytes), g_flyKnown)) {
        std::memcpy(v, g_flyV, sizeof(v));
        reinterpret_cast<PFN_Hover>(ExeBase() + game::kFly)(copy, v, g_flyFactor);
        ran |= 1;
    }
    // The facing and the turn it keeps to: without it the copy turned back to its old one (bench 2026-12-03).
    if (g_dirSet) {
        std::memcpy(v, g_dirV, sizeof(v));
        reinterpret_cast<PFN_Vec>(ExeBase() + game::kSetDir)(copy, v);
        ran |= 2;
    }
    return ran;
}

void GrabSyncJumpCopyLanded(std::uintptr_t copy) {
    if (g_on && !g_host && copy) IdleUnlessCarpet(copy, "our copy of the host's Sora at a jump's end");
}

bool GrabSyncJumpCaptureMovesCopy(std::uintptr_t copy) {
    std::uint32_t flags = 0;
    return g_on && !g_host && g_ownPlaceOurs == 3 && copy && ReadAny(copy + game::kActorMotionFlags, &flags) && (flags & kCaptured);
}

void GrabSyncRideSteerOurs(std::uintptr_t sora) {
    if (!g_on || g_host || g_ownPlaceOurs != 2 || !(g_rideSpeed > 0.0f) || g_frame - g_rideSpeedFrame > kRideSpeedMaxFrames)
        return;
    std::uint32_t flags = 0, ko = 0;
    float speed = 0.0f;  // our stick's, through the gate
    if (!ReadAny(sora + game::kActorMotionFlags, &flags) || !(flags & kCaptured) ||
        !ReadAny(sora + game::kActorFlags, &ko) || (ko & game::kFlagKo) || !ReadAny(sora + game::kActorMove + 12, &speed))
        return;  // out of the ride's capture, or knocked out (no stick write: last frame's 30 would feed itself)
    bool steer = speed > 0.0f &&
                 KnownCode(game::kSetMovement, game::kSetMovementBytes, sizeof(game::kSetMovementBytes), g_setMovementKnown);
    if (steer) {
        reinterpret_cast<PFN_SetMovement>(ExeBase() + game::kSetMovement)(
            sora, reinterpret_cast<const float*>(sora + game::kActorMove), g_rideSpeed);
        if (g_rideCalls++ == 0 && Logs())
            Log("grab sync: our ride moves by our stick at the host's ride speed %.1f (the game's own movement)", g_rideSpeed);
    }
    RideTrace("our Sora", sora, speed, steer);
}

void GrabSyncRideTrace(std::uintptr_t copy, float stickSpeed) {
    if (g_on && g_host && g_grab && g_rideSteered && copy && copy == PuppetCloneActor())
        RideTrace("the copy", copy, stickSpeed, g_setMovementFrame == g_frame);
}

void GrabSyncBeforeSetMovement(std::uintptr_t actor, std::uintptr_t vec, float speed) {
    if (!g_on || !g_host || !g_grab || !actor || actor != PuppetCloneActor() || vec != actor + game::kActorMove) return;
    std::uintptr_t thread = 0;
    if (!ReadAny(actor + game::kActorHook, &thread)) return;
    g_rideSteered = true;  // GrabSyncFrame switches the copy to the friend's place
    g_setMovementFrame = g_frame;
    g_rideThread = thread;
    g_rideSpeedSeen = speed;
}

// Host: the friend's RC press is about to run with our copy of its Sora as the user. Its Sora was free to press in
// its own game, so the copy leaves whatever a hit of our game put it in just before: its action stopped (as
// trap_obj_idle does) and its leftover movement cleared. Storm Rider's pass hit the copy 42 ms before the Slide
// press reached us; held by the RC's script from then on, the copy rose 295 on the hit's launch and never reached
// the toss, the friend's Sora dragged along (F871). `copy` is the Sora copy now (compared), in the actor list.
std::uint8_t GrabSyncActionId(std::uintptr_t actor) {
    std::uint32_t id = 0, flags = 0;
    return ActionOf(actor, id, flags) ? static_cast<std::uint8_t>((std::min)(id, 0xFEu)) : 0xFF;
}

void GrabSyncFreeCopyForRc(std::uintptr_t copy) {
    // Not one a script already holds (a second RC within a grab, Cerberus's three): that hold is the host's own.
    if (!g_on || !g_host || !copy || copy != PuppetCloneActor() || GrabSyncCopyHeld()) return;
    // Players on carpets (ours, or the friend by its newest pose): the RC starts from the ride. The two rules that put a
    // copy back on its carpet wait 0.5 s; a press inside it got the ground idle (Genie Jafar sank) or the carpet jump,
    // whose landing ended his Roll Up early (TODO 1.315, 1.373).
    std::uintptr_t ours = 0;
    PeerPose peer;
    const bool rides = (ReadAny(ExeBase() + game::kListHead, &ours) && CarpetAction(ours) >= 0) ||
                       (AvatarLinkPeerNow(peer) && peer.action == 0xA);
    __try {
        const auto setAction = reinterpret_cast<PFN_SetAction>(ExeBase() + kSetAction);
        if (rides && g_testOffCarpet) {
            setAction(copy, std::abs(g_testOffCarpet));
            Log("grab sync: test: the copy put in action %#x at the friend's RC on purpose (KH2COOP_TEST_COPY_OFF_CARPET)",
                std::abs(g_testOffCarpet));
        }
        const int was = CarpetAction(copy);
        if (rides && was != 0xA && g_testOffCarpet >= 0) {
            setAction(copy, 0xA);
            Log("grab sync: the copy was off its carpet ride (carpet action %d) at the friend's RC: put back on it first "
                "(TODO 1.315)", was);
        } else {
            IdleUnlessCarpet(copy, "the copy before the friend's RC");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("grab sync: stopping the copy's action before the friend's RC failed (exception)");
    }
    PuppetClearMovement(copy);
}

void GrabSyncOnRcUsed(std::uintptr_t target, std::uintptr_t user, std::uint32_t command) {
    if (!g_on || !target || !user) return;
    std::uintptr_t head = 0;
    ReadAny(ExeBase() + game::kListHead, &head);
    if (user == head) g_ourRcFrame = g_frame;
    if (g_rcCamLogs >= 400) return;
    if (user != head && user != PuppetCloneActor()) return;
    ++g_rcCamLogs;
    g_rcCamOurs = user == head;
    g_rcCamCommand = command;
    std::snprintf(g_rcCamTarget, sizeof(g_rcCamTarget), "%.20s", Model(target));
    g_rcCamFrame = g_frame;
    LogRcCamera(0);
}

void GrabSyncOnScene(std::uintptr_t script, std::uintptr_t base, std::uintptr_t owner80) {
    if (!g_on || !script || g_shotLogs >= 200) return;
    const char* name = reinterpret_cast<const char*>(script + 10);
    if (std::strncmp(name, "re_", 3) != 0) return;
    ++g_shotLogs;
    std::snprintf(g_shotName, sizeof(g_shotName), "%.20s", name);
    g_shotBase = base;
    g_shotFrame = g_frame;
    g_shotRunning = true;
    char m[128] = "none", owner[96], player[96];
    if (base) Matrix(m, sizeof(m), base);
    Pose(owner, sizeof(owner), owner80 ? owner80 - 0x80 : 0);
    Pose(player, sizeof(player), ReadAt<std::uintptr_t>(ExeBase() + game::kPlayerPtr));
    Log("shot research: '%s' starts in the %s's game: base %s; its owner %s; the player %s", g_shotName,
        g_host ? "host" : "friend", m, owner, player);
}

void GrabSyncDetach(std::uintptr_t actor) { reinterpret_cast<PFN_Actor>(ExeBase() + kDetach)(actor); }

void GrabSyncFrame() {
    if (!g_on) return;
    ++g_frame;
    if (!g_host && PuppetCopyPaused()) ++g_captureFrame, ++g_releaseFrame, ++g_jumpFrame;  // a hold's clocks stand still in a pause
    if (!g_host) ShotCheckFrame();
    if (g_host && g_copyDrawFrame && g_frame - g_copyDrawFrame <= 2) LogCopyDraw(g_frame - g_copyDrawFrame);
    if (g_shotRunning) {  // research: the running shot's camera (GrabSyncOnScene), until the view is no longer its
        std::uint64_t n = g_frame - g_shotFrame;
        std::int32_t mode = -1;
        if (!(n == 1 || n == 10 || n % 30 == 0)) ReadAny(ExeBase() + game::kViewMode, &mode);
        else mode = LogShotFrame(n);
        if (n >= 600 || (n >= 60 && mode != 1)) {
            if (n % 30 != 0 && n != 10) LogShotFrame(n);  // the frame it ended
            g_shotRunning = false;
            g_shotBase = 0;
        }
    }
    if (g_rcCamFrame) {
        std::uint64_t n = g_frame - g_rcCamFrame;
        if (n == 1 || n == 10 || n == 30 || n % 60 == 0) LogRcCamera(n);  // 5 s: a capture's landing shot comes late
        if (n >= 300) g_rcCamFrame = 0;
    }
    if (g_carryWait.rider) KeepRiderOn();  // both games (HoldOn)
    if (g_host) {
        g_placeParked = g_dirParked = false;  // parked last frame and no grab call took them: the copy wasn't grabbed
        SendParkedArena();
        FriendFormFrame();
        CheckSecondCapture();
        // A pause updates no actor: the copy isn't gone, and nothing about its hold can change. Before, the third paused frame
        // freed the friend from any boss's hold (Luxord's card, TODO 1.547). The hold's clocks stand still with it.
        const bool paused = PuppetCopyPaused() != 0;
        if (!paused) {
            FollowerFrame();  // TODO 1.338 step 3: its end frees the copy before the held place and the let go below
            JumpFollowFrame();  // TODO 1.171
            BlockFollowFrame();  // TODO 1.387
        } else {
            ++g_follower.frame, ++g_jump.frame, ++g_block.frame, ++g_lastOpFrame, ++g_grabFrame;
            if (g_freeSince) ++g_freeSince;
        }
        ReleaseFlashes();
        std::uintptr_t copy = PuppetCloneActor();
        KeepCopyOnCarpet(copy);
        KeepCopyRiding(copy);
        EndDownedRide(copy);
        if (g_grab && !paused) {
            Trace(copy);
            bool held = copy && CopyGrabbed(copy);
            if (held && PeerLeftGrab(copy)) {
                held = false;
                if (!g_freeSince && Logs()) Log("grab sync: the friend's own game left the grab's last motion: the copy is free too");
                g_freeSince = g_frame > kQuietFrames ? g_frame - kQuietFrames : 1;  // no quiet wait: their game is done
            }
            // A jump follow (kBothJumps): both games play the same captures from the same teleport, so held places
            // only pulled the friend's landing back to the copy's of 2-3 frames before (its stutter, your look
            // 2026-12-03); its own game moves it, and the follower's side step went with its facing (JumpFollowRepeat).
            if (held && !g_ownPlace && (g_rideSteered || StandInPeerCaptureForm() || g_jump.live)) {
                g_ownPlace = g_rideSteered ? 2 : g_jump.live ? 3 : 1;
                Event e{};
                e.op = kOpOwnPlace;
                e.a = g_ownPlace;
                Queue(e);
                if (Logs())
                    Log("grab sync: %s's grab leaves the friend's Sora moving (%s): its own game places it, the copy "
                        "follows its pose (no held places)", Model(g_grabber),
                        g_ownPlace == 2   ? "a ride it steers, 1/111"
                        : g_ownPlace == 3 ? "a jump both make"
                                          : "a die or card");
                if (g_ownPlace == 2 && g_hoverFrame && g_hoverFrame + 60 >= g_grabFrame) {  // this grab's hover
                    Event h{};
                    h.op = kOpHover;
                    std::memcpy(h.v, g_hoverVec, sizeof(h.v));
                    std::memcpy(&h.a, &g_hoverFactor, sizeof(h.a));
                    Queue(h);
                    g_hoverFrame = 0;
                }
            }
            // The ride's speed to the friend as it starts or changes, 0 once the copy's ride thread is gone (an
            // Eclipse's new thread, or its timer's end: the steering never restarts, L2206).
            if (g_ownPlace == 2) {
                float speed = copy && ReadAt<std::uintptr_t>(copy + game::kActorHook) == g_rideThread ? g_rideSpeedSeen : 0.0f;
                Event s{};
                s.op = kOpRideSpeed;
                s.v[0] = speed;
                if (speed != g_rideSpeedSent && Queue(s)) {  // the frame's queue full: tried again next frame
                    g_rideSpeedSent = speed;
                    ++g_rideSpeeds;
                    if (Logs())
                        Log("grab sync: the ride's speed %.1f sent to the friend (%u so far)%s", speed, g_rideSpeeds,
                            speed > 0.0f ? "" : ": its ride thread is gone");
                }
            }
            if (held && !g_ownPlace) SendHeldPlace(copy);
            if (held) {
                // A short free gap inside one grab (a chain like grab -> second grab): with a short quiet wait, a gap
                // as long as it would send the let go too early. Logged to check kQuietFrames against real chains.
                if (g_freeSince && Logs())
                    Log("grab sync: the copy was free for %llu frames, then held again (let go after %llu)",
                        static_cast<unsigned long long>(g_frame - g_freeSince),
                        static_cast<unsigned long long>(kQuietFrames));
                g_freeSince = 0;
            } else if (!g_freeSince) {
                g_freeSince = g_frame;
            }
            if ((g_freeSince && g_frame - g_freeSince >= kQuietFrames && g_frame - g_lastOpFrame >= kQuietFrames) ||
                g_frame - g_lastOpFrame > kMaxFrames || !copy) {  // from its last call: a hang kept up with Hold On ran 35 s
                g_grab = false;
                g_ownPlace = 0, g_rideSteered = false;
                g_rideSpeedSeen = g_rideSpeedSent = 0.0f, g_rideThread = 0, g_hoverFrame = 0;
                g_letGoFrame = g_frame;
                Event e{};
                e.op = kOpRelease;
                Queue(e);
                if (!g_followGrab) {
                    static std::uint32_t gone = 0;
                    if (live::Same(g_grabberHeld)) AggroBossActedOn(g_grabber, true, "let go of");
                    else if (gone++ < 20)
                        Log("grab sync: the grabber isn't the one taken at the grab (freed, remade or another room): "
                            "no boss pick at its let go (%u so far)", gone);
                } else {  // a follow's: the boss's script goes on with our Sora, which led it (TODO 1.338 step 3)
                    g_followGrab = false;
                    if (g_followerLetGo++ < 20)
                        Log("grab sync: follower: the copy's let go sent to the friend: its boss keeps no 2 s on the "
                            "copy");
                }
                if (Logs())
                    Log("grab sync: the copy is free again after %.1f s: 'let go' sent to the friend (held places sent "
                        "so far %u)", (g_frame - g_grabFrame) / 60.0, g_placesSent);
            }
        }
        SendQueued();
    } else {
        // Each event at its playback time, as the grabber's pose and our Sora's place (see "Held stream" at the top). The
        // arena place and the player calls at once: the friend's game swaps its own parts, and they move no body.
        std::uint32_t target = AvatarLinkPlaybackSenderMs();
        int kept = 0;
        bool waiting = false;  // a scene camera waits for its owner: the events after it wait too (the host's order)
        bool ran = false;      // the event before this one ran in this pass, at lastMs on the host's clock
        std::uint32_t lastMs = 0;
        g_callsWaitMs = 0;
        for (int i = 0; i < g_inboxCount; ++i) {
            Inbound& in = g_inbox[i];
            // One script step's calls run together: a script's place and the capture after it in two frames would draw
            // our Sora for a frame at the new place in its old grab pose (F568).
            bool step = g_placeSync && ran && !kept &&
                        static_cast<std::int32_t>(in.e.ms - lastMs) <= static_cast<std::int32_t>(kStepMs);
            bool now = !waiting && (step || in.e.op == kOpArenaPlace || in.e.op == kOpPlayerCall || !target ||
                                    static_cast<std::int32_t>(target - in.e.ms) >= 0 ||
                                    g_frame - in.frame >= kMaxWaitFrames);
            // A grabber the host's script made in the same step as this call (Groundshaker's path helper, F1034): its
            // copy here comes a few frames later, and the call waits for it in the host's order (TODO 1.339).
            if (now && GrabberPending(in)) now = false, waiting = true;
            else if (now) GrabberWaitLog(in);
            if (now && BodyPending(in.e)) now = false, waiting = true;
            // A rider's step runs ahead of its camera once every grabber it needs is here (RideAhead); until then
            // the camera and the events after it wait
            const bool camera = now && in.e.op == kOpCamera;
            if ((camera && !in.rode && !RideAhead(i)) || (camera && !ShotReady(in))) {
                now = false, waiting = true;
                if (g_placeSync) g_callsWaitMs = in.e.ms ? in.e.ms : 1;  // the held stream's start waits too
            }
            if (now) {
                Apply(in.e);
                std::uintptr_t sora = 0;
                if (ReadAny(ExeBase() + game::kListHead, &sora)) ClearMissingCaptureMotions(sora);
                ran = in.e.op != kOpRelease, lastMs = in.e.ms;  // a grab after a let go waits for its own time
            } else {
                g_inbox[kept++] = in;
                ran = false;
            }
        }
        g_inboxCount = kept;
        // The script's fade out can come after the refusal: a player call runs on arrival, a fade at its own time
        if (g_fadeBack && (g_frame - g_captureRefused >= kRefusedFrames ||
                           StandInFadeBack(ReadExe<std::uintptr_t>(game::kListHead), "our Sora")))
            g_fadeBack = false;
        ScopeStillThere();
        if (g_releaseTrace) {  // research: where our Sora is drawn and placed, frame by frame, after a release
            --g_releaseTrace;
            std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
            if (sora) {
                const float* m = reinterpret_cast<const float*>(sora + 0x40);
                const float* p = reinterpret_cast<const float*>(sora + 0x640 + 0x30);
                Log("release trace %u: our Sora drawn (%.0f, %.0f, %.0f), place (%.0f, %.0f, %.0f), motion %d, grab "
                    "motion %d", 12 - g_releaseTrace, m[12], m[13], m[14], p[0], p[1], p[2],
                    ReadAt<std::int32_t>(sora + 0x180), (ReadAt<std::uint32_t>(sora + game::kActorMotionFlags) & kCaptured) ? 1 : 0);
            }
        }
        if (g_checkFrame && g_frame >= g_checkFrame) {  // is our Sora free again?
            g_checkFrame = 0;
            __try {
                EndStuckGrab();
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                Log("grab sync: exception checking our Sora after the let go");
            }
        }
    }
    if (g_frame - g_statsFrame >= 1800 && (g_sent || g_run || g_skipped)) {
        g_statsFrame = g_frame;
        Log("grab sync: so far %u grabs of the copy, %u calls sent (%u not run in our game); %u run on our Sora, "
            "%u not run; %u fall / land motions cleared (not in the capture source)", g_grabs, g_sent, g_heldBack, g_run,
            g_skipped, g_captureMotionsCleared);
    }
}

}  // namespace kh2coop
