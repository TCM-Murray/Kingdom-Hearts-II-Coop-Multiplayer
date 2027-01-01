// The other player's die or card on their copy (TODO 1.90 step 3; your choice 2026-10-17: a still die now).
//
// When Data Luxord's card game turns a player into the die or a card, that player's own game swaps its player for
// the die's body (trap_player_capture_form; grab_sync.cpp runs the calls there). The other game kept showing the copy
// as Sora. The pose packet now says which body the player wears (its object id) and whether a boss's capture has it:
// each game sets that from the capture call on its own player (1/242, the call behind the die and the cards) until
// its body is back to the one before. Your pick 2026-10-17 (option C): by the game's capture, not by the body's name,
// so a ride or a Drive Form can never trigger it (the form byte stays 0 during the die, your two-PC run 22:41, so it
// can't be used either). While the peer is captured in a body other than the copy's, the copy is hidden
// (trap_obj_hide) and that body stands in on the copy's spot and facing.
// The body is made with the actor factory as a cutscene actor (object | 0x40000000): made as itself it is a player
// and takes our player pointer, camera and HUD, and setting those back froze the game (VERIFIED_OFFSETS rows of
// 2026-10-17). A cutscene actor has no motion set, so the stand-in is a still die that follows the copy (no roll).
// Only captures, not Drive Forms: those bodies' files are loaded only in the game that drove into them, and
// the factory crashes without them. A capture's object belongs to the room's boss, so both games have it loaded.
// One body per room is kept and hidden between uses (no removal route for cutscene actors is known); the room's
// unload frees it.
// The World Map (TODO 5.25, your picks 2026-11-20: both ways, the same model): there is no copy there, so while both
// players fly the map the other player's ship is a stand-in too, made from our own ship's object (so its files are
// loaded) and placed from their pose each frame. It keeps the game's collision (your pick 2026-11-20: collision if
// possible): placed each frame it isn't pushed, so it pushes our ship, in each game. Kept across frames by the same
// rule: in the game's actor list with the object it was made as, and forgotten at the load that leaves the map.
// A cutscene actor has no motion file of its own (F761, F766): it borrows our own ship's and plays the other player's
// motion (F764) with the game's own motion call, its effects from our ship's PAX. Placed after its own update (F765).
// STAND_IN=0 in kh2coop.ini turns it off.

#include "stand_in.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "avatar_link.hpp"
#include "common.hpp"
#include "copy_blade.hpp"
#include "downed.hpp"
#include "form_look.hpp"
#include "game.hpp"
#include "grab_sync.hpp"
#include "motion_mirror.hpp"
#include "liveness.hpp"
#include "solo_copy.hpp"
#include "spawn_sync.hpp"
#include "world_census.hpp"
#include "world_mirror.hpp"
#include "world_sync.hpp"

namespace kh2coop {
void PlayFrom(std::uintptr_t actor, std::uintptr_t ours, std::int32_t motion, float blend, bool& fxTried, bool& fx,
              std::uint32_t& logs, const char* what, bool again = false);

namespace {

constexpr std::uint32_t kSceneActor = 0x40000000;     // factory: build the object as a cutscene actor
constexpr std::uint64_t kTagAddr = 0x52444140ull << 32;  // "@ADR": a script argument naming an actor
constexpr std::uint8_t kNoCollide = 0x40;
constexpr std::uint64_t kCaptureWait = 120;           // frames for the body to change after the call (else refused)
constexpr std::uintptr_t kFxHolder = 0x80;            // the actor's own effect holder; +0 its PAX (game.hpp)

using PFN_Factory = std::uintptr_t(__fastcall*)(std::uint32_t, const float*, float);
using PFN_Encode = std::uint32_t(__fastcall*)(std::uintptr_t);
using PFN_Decode = std::uintptr_t(__fastcall*)(std::uint32_t);
using PFN_Trap = void(__fastcall*)(std::uint64_t* args);

int g_on = -1;                 // STAND_IN, read once
std::uintptr_t g_body = 0;     // the stand-in made in this room
live::Held g_bodyHeld;  // taken at its make
std::uint32_t g_bodyObj = 0;
bool g_bodyShown = false;
std::uintptr_t g_copyHidden = 0;  // the copy we hid
std::uint32_t g_ask = 0;       // object to make in the next spawn step (0 none)
float g_askAt[4] = {};
float g_askYaw = 0.0f;
// The stand-in's own part, made with it and attached to it: the Light Cycle's bike (the game makes the bike from
// the room's next spawn record and attaches it to its rider, bone 16386, flags 0: F848). Kept by the stand-in's
// rule: used only while in the game's actor list with the object it was made as; forgotten with the stand-in.
std::uintptr_t g_part = 0;
std::uint32_t g_partObj = 0;  // the object it was made as: the Light Cycle's bike or the ship fight's
// The ship fight's bike is hidden while our own bike is bound to the other player's (F1098: that one shows theirs).
// Read each frame: world sync bound it 15 ms after the stand-in was made in one bench run (2026-12-19).
bool g_partBound = false;
// Its Keyblade, the same way and by the same rule (the game builds one only as a player's weapon 0, at that
// player's spawn: F854). Made from our own Keyblade's object, whose files are loaded while ours is listed.
std::uintptr_t g_blade = 0;
std::uint32_t g_bladeObj = 0;
live::Held g_bladeHeld;  // taken at its make: used only while nothing was freed or made at it since (8.15, F1167)
int g_bladeRefused = 0;
// The game hides a rider's Keyblade and shows it only through Attack (181 one side, 184 the other), Guard (189) and 190:
// the four motions its own file has (F854). Nothing does that for one we made, so we do, from the other player's motion.
bool g_bladeShown = false;
bool BladeMotion(std::int32_t motion) { return motion == 181 || motion == 184 || motion == 189 || motion == 190; }
bool g_peerDown = false;       // the other player's Sora is down (their pose): their cycle takes no enemies
std::uint32_t g_shared = 0;    // answers of StandInSharePlayer in this room
std::uint32_t g_failedObj = 0;  // the factory made nothing or faulted for it in this room: not asked again
std::uint32_t g_made = 0, g_shown = 0;
std::uint64_t g_frame = 0;
// Our own capture: from the call until our body changed and came back (or never changed within kCaptureWait).
bool g_captured = false;
bool g_captureChanged = false;
std::uint32_t g_captureFrom = 0;  // our body's object before the call
std::uint64_t g_captureAt = 0;
// The map ship's place (x, y, z, sin, cos, facing) and the other player's motion, put on it right after its own update
// (StandInAfterUpdate), as puppet.cpp places the copy: written earlier, its update and our ship's push moved it between
// writes (a stutter) and turned it 11 degrees off (F763).
bool g_shipPlace = false;
float g_shipAt[6] = {};
std::int32_t g_shipMotion = -1;  // -1: none to play (the other player's motion is from another file)
float g_shipBlend = 0.0f;
std::uint32_t g_shipCaptures = 0;
// The game sets every actor's motion each frame (puppet.cpp's motion hook); on the stand-in that put idle (0) back
// each frame and restarted ours: while we place it, only our own set goes through.
bool g_shipSetting = false;
bool g_shipFx = false;  // its effect holder (+0x80) filled by us from our ship's PAX, for the thrusters its motion makes
bool g_shipFxTried = false;
bool g_dashShown = false;
live::Held g_dashFx {};  // made on the stand-in's own holder, given up with it (Stop, Forget)
bool g_shipsApart = false;  // the two map ships have been apart since the other one was shown: solid from then on (TODO 5.60)
// The Light Cycle's bike (g_part). The game plays the rider's motion number on a real bike too, from the bike's own
// motion file, and that motion makes the bike's effects (the crash's sparks, the Charge's glow: F856). So does the
// stand-in's (TODO 1.573): from our own bike's file and PAX, the rider's motion. Its engine sound is left out, or the
// game faults: HookLoopSound in puppet.cpp.
// g_ourBike: our own bike, found in the actor list and checked each frame.
bool g_partFx = false, g_partFxTried = false;
std::uint32_t g_partFxLogs = 0;
std::uintptr_t g_ourBike = 0;

constexpr std::uint32_t kLightCycle = 0x5F5;      // P_EX100_TR_LIGHTCYCLE
constexpr std::uint32_t kLightCycleBike = 0x654;  // F_TR140
constexpr int kBladeBone = 178;                   // the Keyblade's attach on the cycle's rider (F848)
constexpr std::uint32_t kSidecar = 0x840;         // P_EX100_SIDECAR, the ship fight's Sora (F211)
constexpr std::uint32_t kSidecarBike = 0x841;     // B_EX270_SIDECAR, its ride (F1374)

// The copy's ride (TODO 5.36, your picks 2026-11-26): where the copy is made from a directly spawned body
// (solo_copy.cpp: Agrabah's carpet riders, the Light Cycle, the sidecar), the room's ride record makes only our ride. A
// twin of ours (the listed actor of a ride object solo_copy.cpp marked, nearest our Sora) is made as a cutscene actor
// (its files are loaded: ours is listed) and placed after each update at our ride's offset from our Sora, turned to the
// copy's facing: not solid and with no motion, as the Light Cycle stand-in's bike (F855, F857). Kept across frames by
// the stand-in's rule (in the actor list with its object), forgotten at a room change (Forget).
std::uintptr_t g_copyRide = 0, g_ourRide = 0;
std::uintptr_t g_rideCopy = 0;  // the copy the ride is placed under this frame (0: not placed)
std::uint32_t g_copyRideObj = 0, g_copyRideFailed = 0, g_copyRideLogs = 0;
bool g_copyRideShown = false;
// TODO 1.312 (your pick 2026-11-28): the other player's ride relative to its Sora, from its pose (PeerPose's ride),
// set each frame by StandInFrame. The copy's ride takes it, not ours from ours: our Sora's jump moved the copy's
// carpet down, the copy's jump moved it up, and it played our carpet's motion. Values only, nothing kept to read.
struct {
    bool valid, euler;
    float rel[12], turn[3];
    std::int32_t motion;
} g_peerRide {};

std::uint32_t ObjId(std::uintptr_t a) {
    __try {
        std::uintptr_t row = ReadAt<std::uintptr_t>(a + game::kObjRow);
        return row > ExeBase() && row < ExeBase() + 0x3000000 ? ReadAt<std::uint32_t>(row) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The actor is still in the game's actor list. A Game Over or a cutscene frees actors without a room change: your
// two-PC run 2026-10-17 23:15:21, the Game Over freed the card we made and our hide call on it faulted in the game's
// trap_obj_hide (caught). So nothing of ours touches the stand-in unless it is still listed.
// ... or, with `object`, any listed actor of that object.
bool InList(std::uintptr_t x, std::uint32_t object = 0, std::uintptr_t* found = nullptr, std::uintptr_t except = 0) {
    if (!x && !object) return false;
    __try {
        auto decode = reinterpret_cast<PFN_Decode>(ExeBase() + game::kDecodeHandle);
        std::uintptr_t a = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
        for (int n = 0; a && n < 512; ++n, a = decode(ReadAt<std::uint32_t>(a + game::kNextActor)))
            if (a == x || (object && a != except && ObjId(a) == object)) {
                if (found) *found = a;
                return true;
            }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

// Our own body's object where the room makes no copy of the other player and both ride the same thing, else 0: our ship
// while we fly the World Map (the list head is the map's ship there, F760), the Light Cycle or the ship fight's Sora
// (their rooms spawn Sora by its own object, not the PLAYER record the copy is made from: F843, F211).
std::uint32_t OurMapShip() {
    std::uint8_t world = 0, inField = 0;
    std::uintptr_t head = 0;
    if (!ReadAny(ExeBase() + game::kNow, &world) || !ReadAny(ExeBase() + game::kInField, &inField) || !inField ||
        !ReadAny(ExeBase() + game::kListHead, &head) || !head)
        return 0;
    std::uint32_t object = ObjId(head);
    return world == game::kWorldMap || object == kLightCycle || object == kSidecar ? object : 0;
}

// trap_obj_hide (1/133) / trap_obj_show (1/134), the game's own script calls, on an actor.
bool SetShown(std::uintptr_t actor, bool shown) {
    auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, shown ? 134 : 133));
    if (!fn || !InList(actor)) return false;
    __try {
        std::uint64_t args[16] = {};
        args[0] = kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(actor);
        fn(args);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A script fades a Sora out before it turns it into a card or a die (1/19, then 1/242) and never back in: in the game a
// new body takes its place. Our copy keeps its body, so it stayed unseen after the card (TODO 1.173, 1.419).
bool FadeBack(std::uintptr_t copy, const char* who) {
    float fade[2] = {1.0f, 0.0f};
    auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 20));  // trap_sysobj_fadein
    if (!fn || !InList(copy) || !ReadAny(copy + game::kActorFade, &fade[0]) || !ReadAny(copy + game::kActorFade + 4, &fade[1]) ||
        fade[0] > 0.0f || fade[1] > 0.0f)
        return false;  // seen, or a fade in already runs (the die's own)
    __try {
        std::uint64_t args[16] = {kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(copy),
                                  0x41200000};  // 10.0f frames, as the script's fade out
        fn(args);
        Log("stand-in: %s was still faded out by the script: faded back in", who);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("stand-in: %s's fade in failed (exception)", who);
    }
    return true;
}

// A grab's motion can make its player's body see-through and show it again some frames on, by triggers of its own: the Twilight
// Thorn's last one (258) has all of Roxas unseen from frame 128 to 168. Cut in between (a let go, a pause, the fight's end), no
// later motion shows him: only his Keyblade was left (issue 13, L2647, TODO 1.563). Out of the grab, the game's own call does.
void ShowLeftHidden(std::uintptr_t actor, const char* who) {
    constexpr std::uintptr_t kPartColours = 0xAC4;  // 8 of {u32 parts, u8 colour[3], u8 opacity, f32 how much of it, f32 step}
    constexpr std::uint32_t kGrabMotion = 1u << 14;
    std::uint32_t flags = 0;
    if (!actor || !ReadAny(actor + game::kActorMotionFlags, &flags) || (flags & kGrabMotion)) return;
    for (int i = 0; i < 8; ++i) {
        const std::uintptr_t slot = actor + kPartColours + 0x10 * i;
        std::uint32_t parts = 0, colour = 0;
        float much = 0.0f, step = 0.0f;
        if (!ReadAny(slot, &parts) || !parts || !ReadAny(slot + 4, &colour) || colour >> 24 || !ReadAny(slot + 8, &much) ||
            much <= 0.0f || !ReadAny(slot + 12, &step) || step < 0.0f)  // seen, or on its way back already
            continue;
        auto fn = reinterpret_cast<PFN_Trap>(WorldCensusTrapReal(1, 186));  // trap_obj_reset_parts_color(actor, parts, frames)
        if (!fn || !InList(actor)) return;
        __try {
            std::uint64_t args[16] = {kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(actor), parts, 1};
            fn(args);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return;
        }
        static int told = 0;
        if (told++ < 40) Log("stand-in: %s's body (parts %#x) was left see-through by a grab: shown again", who, parts);
    }
}

constexpr std::int32_t kDashMotion = 154;  // the map ship's Dash (F764)

void Forget() {
    g_body = 0;
    g_part = g_blade = 0;
    g_shared = 0;
    g_bodyObj = 0;
    g_bodyShown = false;
    g_copyHidden = 0;
    g_ask = 0;
    g_failedObj = 0;
    g_shipPlace = false;
    g_shipFx = g_shipFxTried = g_shipsApart = false;  // the load frees the actor, its holder with it
    g_dashShown = false;
    g_dashFx = {};
    g_partFx = g_partFxTried = false;
    g_ourBike = 0;
    g_copyRide = g_ourRide = g_rideCopy = 0;  // the load frees the copy's ride with the room
    g_peerRide.valid = false;
    g_copyRideObj = g_copyRideFailed = g_copyRideLogs = 0;
    g_copyRideShown = false;
}

// Our stand-in's Keyblade, still the one we made: listed with its object, and its stamp not refused (live::Unmoved:
// we built it and can't take it again, so a full map's floor doesn't end it; a free, a make there or a load does).
bool BladeOurs() {
    return g_blade && InList(g_blade) && ObjId(g_blade) == g_bladeObj && (!g_bladeHeld.at || live::Unmoved(g_bladeHeld));
}

// The stand-in's part with it (trap_obj_hide on the rider isn't known to hide what is attached to it).
void ShowPart(bool shown) {
    if (g_part && InList(g_part) && ObjId(g_part) == g_partObj) SetShown(g_part, shown && !g_partBound);
    // The Keyblade only hides with it: showing it is the motion's business (StandInFrame).
    if (!shown && g_bladeShown && BladeOurs()) {
        SetShown(g_blade, false);
        g_bladeShown = false;
    }
}

// Our own ride: the listed actor of a ride object (solo_copy.cpp's rule) nearest our Sora, not one we made.
std::uintptr_t NearestRide(std::uintptr_t sora) {
    std::uintptr_t best = 0;
    float bestD = 1e30f;
    __try {
        const auto* s = reinterpret_cast<const float*>(sora + game::kActorEntity + game::kEntityPos);
        auto decode = reinterpret_cast<PFN_Decode>(ExeBase() + game::kDecodeHandle);
        std::uintptr_t a = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
        for (int n = 0; a && n < 512; ++n, a = decode(ReadAt<std::uint32_t>(a + game::kNextActor))) {
            if (a == g_copyRide || a == g_part || !SoloCopyRideObject(ObjId(a))) continue;
            const auto* p = reinterpret_cast<const float*>(a + game::kActorEntity + game::kEntityPos);
            const float dx = p[0] - s[0], dy = p[1] - s[1], dz = p[2] - s[2], d = dx * dx + dy * dy + dz * dz;
            if (d < bestD) bestD = d, best = a;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        best = 0;
    }
    return best;
}

// The copy's ride, a twin of ours, made as a cutscene actor at the copy's place.
bool MakeCopyRide(std::uint32_t obj, std::uintptr_t copy) {
    if (!obj || obj == g_copyRideFailed || !SpawnSyncFactoryOk()) return false;
    float at[4] = {0, 0, 0, 1.0f};
    float yaw = 0;
    std::uintptr_t made = 0;
    __try {
        bool read = ReadAny(copy + game::kActorEntity + game::kEntityAngle, &yaw);
        for (int i = 0; i < 3; ++i) read = read && ReadAny(copy + game::kActorEntity + game::kEntityPos + 4 * i, &at[i]);
        made = read ? reinterpret_cast<PFN_Factory>(ExeBase() + game::kFactory)(obj | kSceneActor, at, yaw) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        made = 0;
    }
    Log("stand-in: the copy's ride: a twin of ours (object %#x) %s", obj, made ? "made as a cutscene actor, placed "
        "under the copy each frame" : "NOT made (the factory made nothing): the copy rides with none");
    if (!made) {
        g_copyRideFailed = obj;
        return false;
    }
    g_copyRide = made;
    g_copyRideObj = obj;
    g_copyRideShown = true;  // made visible
    return true;
}

// A skateboard for each player in every room (TODO 1.578, your pick 2027-01-01): a room has one board a game, ours, for our own
// Sora. The copy rides a twin of it, attached as the game attaches the real one (F606), in the rider's motion less 0x65 from
// our board's file.
bool CopyBoardFrame(std::uintptr_t copy) {
    int motion = -1;
    std::uint64_t started = 0;
    const std::uintptr_t board = copy ? MotionMirrorCopyRides(copy, &motion, &started) : 0;
    if (!board || (!g_copyRide && !MakeCopyRide(ObjId(board), copy)) || g_copyRideObj != ObjId(board)) return false;
    std::uint32_t parent = 0;
    if (!ReadAny(g_copyRide + game::kActorParent, &parent)) return false;
    if (reinterpret_cast<PFN_Decode>(ExeBase() + game::kDecodeHandle)(parent) != copy) {
        GrabSyncAttach(g_copyRide, copy, 16386, 0);
        *reinterpret_cast<std::uint8_t*>(g_copyRide + game::kActorMotionFlags) |= kNoCollide;
    }
    if (!g_copyRideShown) g_copyRideShown = SetShown(g_copyRide, true);
    bool noFx = true, fx = false;  // no effects of its own
    static std::uint64_t played = 0;  // the same trick again starts anew, as the rider does
    PlayFrom(g_copyRide, board, motion, 0.0f, noFx, fx, g_copyRideLogs, "second board", started != played);
    played = started;
    return true;
}

// Each frame from StandInFrame: check the two rides, make the copy's, hide it while there is no copy to ride.
void CopyRideFrame(std::uintptr_t copy) {
    g_rideCopy = 0;
    if (g_copyRide && (!InList(g_copyRide) || ObjId(g_copyRide) != g_copyRideObj)) g_copyRide = 0, g_copyRideObj = 0;
    if (g_ourRide && (!InList(g_ourRide) || !SoloCopyRideObject(ObjId(g_ourRide)))) g_ourRide = 0;
    if (CopyBoardFrame(copy)) return;
    std::uintptr_t sora = 0;
    ReadAny(ExeBase() + game::kListHead, &sora);
    if (!g_ourRide && sora) g_ourRide = NearestRide(sora);
    if (!copy || !g_ourRide || !sora) {
        if (g_copyRide && g_copyRideShown) g_copyRideShown = !SetShown(g_copyRide, false);
        return;
    }
    if (!g_copyRide && !MakeCopyRide(ObjId(g_ourRide), copy)) return;
    if (!g_copyRideShown) g_copyRideShown = SetShown(g_copyRide, true);
    g_rideCopy = copy;
    // Its motion: a cutscene actor has none and is drawn at its bind pose's height (the World Map ship, F762, F767).
    // The other player's ride's (TODO 1.312), from our own ride's motion file; ours while the pose carries none.
    std::int32_t motion = g_peerRide.valid ? g_peerRide.motion : -1;
    bool noFx = true, fx = false;  // its effects aren't made (no PAX lent): none seen on the carpet
    if (g_peerRide.valid || ReadAny(g_ourRide + game::kActorMotion, &motion))
        PlayFrom(g_copyRide, g_ourRide, motion, 0.0f, noFx, fx, g_copyRideLogs, "ride's twin");
}

// 3x3 inverse (the drawn matrices' rotation rows, which may carry a scale): false when it has none.
bool Inverse3(const float m[3][3], float out[3][3]) {
    const float det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                      m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    if (std::fabs(det) < 1e-6f) return false;
    const float k = 1.0f / det;
    out[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) * k;
    out[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * k;
    out[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * k;
    out[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) * k;
    out[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * k;
    out[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * k;
    out[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) * k;
    out[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * k;
    out[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * k;
    return true;
}

float WrapAngle(float a) { return std::remainder(a, 6.2831853f); }

// After an update of the copy or of its ride: the ride where ours is relative to our Sora, carried over to the copy.
// The offset turns with the copy through the drawn matrices (game::kActorDrawn, last frame's: world = local * rotation
// + place), from the copy's place written this frame (its drawn one is a frame behind: 64 units on the rails). Its
// turn is our ride's kind (F952): on the rails three angles, the copy's plus our ride's from our Sora; else a facing.
// All four were checked in the actor list by this frame's StandInFrame.
// A ride's rotation relative to its Sora from their drawn matrices (last frame's: world = local * rotation + place),
// and its place from its Sora's entity place to its own, in the Sora's frame: PlaceCopyRide adds it to the copy's
// entity place. Drawn to drawn, a carpet attack (motion 151) counted twice the gap it draws Sora behind its entity
// place (F968): the copy's carpet went 300 ahead of the copy (your look 2026-11-28). By checked reads; false when a
// read fails or the Sora's rotation has no inverse.
bool RideRelative(std::uintptr_t sora, std::uintptr_t ride, float rel[3][3], float relPlace[3]) {
    float S[16], R[16], s[3][3], si[3][3], d[3], sp[3], rp[3];
    for (int i = 0; i < 16; ++i)
        if (!ReadAny(sora + game::kActorDrawn + 4 * i, &S[i]) || !ReadAny(ride + game::kActorDrawn + 4 * i, &R[i]))
            return false;
    for (int i = 0; i < 3; ++i)
        if (!ReadAny(sora + game::kActorEntity + game::kEntityPos + 4 * i, &sp[i]) ||
            !ReadAny(ride + game::kActorEntity + game::kEntityPos + 4 * i, &rp[i]))
            return false;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) s[r][c] = S[r * 4 + c];
    if (!Inverse3(s, si)) return false;
    for (int c = 0; c < 3; ++c) d[c] = rp[c] - sp[c];
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) rel[r][c] = R[r * 4] * si[0][c] + R[r * 4 + 1] * si[1][c] + R[r * 4 + 2] * si[2][c];
    for (int c = 0; c < 3; ++c) relPlace[c] = d[0] * si[0][c] + d[1] * si[1][c] + d[2] * si[2][c];
    return true;
}

void PlaceCopyRide() {
    std::uintptr_t sora = 0;
    if (!ReadAny(ExeBase() + game::kListHead, &sora) || !sora) return;
    const auto* C = reinterpret_cast<const float*>(g_rideCopy + game::kActorDrawn);
    float rel[3][3], relPlace[3];
    if (g_peerRide.valid) {  // TODO 1.312: the other player's ride from its Sora
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) rel[r][c] = g_peerRide.rel[r * 3 + c];
        for (int c = 0; c < 3; ++c) relPlace[c] = g_peerRide.rel[9 + c];
    } else if (!RideRelative(sora, g_ourRide, rel, relPlace)) {
        return;
    }
    // Only the place and turn values: the game builds the drawn matrix from them after the updates, as it does the
    // copy's (F951). Written here, mid-update, it was drawn a frame ahead of the copy at times: the carpet shook.
    float to[16] = {};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) to[r * 4 + c] = rel[r][0] * C[c] + rel[r][1] * C[4 + c] + rel[r][2] * C[8 + c];
    const auto* copyPlace = reinterpret_cast<const float*>(g_rideCopy + game::kActorEntity + game::kEntityPos);
    for (int c = 0; c < 3; ++c)
        to[12 + c] = relPlace[0] * C[c] + relPlace[1] * C[4 + c] + relPlace[2] * C[8 + c] + copyPlace[c];
    auto* entity = reinterpret_cast<float*>(g_copyRide + game::kActorEntity);
    for (int i = 0; i < 3; ++i) entity[game::kEntityPos / 4 + i] = to[12 + i];
    auto mode = [](std::uintptr_t a) { return reinterpret_cast<std::uint32_t*>(a + game::kActorFlags); };
    auto turn = [](std::uintptr_t a) { return reinterpret_cast<float*>(a + game::kActorRotVec); };
    const std::uint32_t euler = game::kFlagTurnEuler;
    const bool rideEuler = g_peerRide.valid ? g_peerRide.euler : (*mode(g_ourRide) & euler) && (*mode(sora) & euler);
    if (rideEuler && (*mode(g_rideCopy) & euler)) {
        *mode(g_copyRide) |= euler;
        for (int i = 0; i < 3; ++i)
            turn(g_copyRide)[i] = WrapAngle(turn(g_rideCopy)[i] + (g_peerRide.valid ? g_peerRide.turn[i]
                                                                                       : turn(g_ourRide)[i] - turn(sora)[i]));
        entity[game::kEntityAngle / 4] = turn(g_copyRide)[1];
    } else {
        *mode(g_copyRide) &= ~euler;
        const float angle = std::atan2(-to[8], -to[10]);  // row 2 is the back in facing mode (F152)
        entity[game::kEntityAngle / 4] = angle;
        entity[game::kEntitySin / 4] = std::sin(angle);
        entity[game::kEntitySin / 4 + 1] = 0.0f;  // a direction's y
        entity[game::kEntityCos / 4] = std::cos(angle);
    }
    std::memset(reinterpret_cast<void*>(g_copyRide + game::kActorVelocity), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void*>(g_copyRide + game::kActorCarried), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void*>(g_copyRide + game::kActorAccel), 0, 0x18);
    *reinterpret_cast<std::uint8_t*>(g_copyRide + game::kActorMotionFlags) |= kNoCollide;  // as our attached ride: not solid
}

// The copy is back to Sora (or gone): hide the stand-in, show the copy.
void Stop(std::uintptr_t copy) {
    g_shipPlace = false;
    // A hidden ship's motion goes on: end its holder, or its thrusters burn where it stands. Only on the map, where
    // our ship's PAX (the kill reads it) is in place.
    if (g_shipFx && OurMapShip() && InList(g_body) && ObjId(g_body) == g_bodyObj) FormLookHolderEnd(g_body + kFxHolder);
    g_shipFx = g_shipFxTried = g_shipsApart = g_dashShown = false;
    g_dashFx = {};
    if (g_partFx && g_part && InList(g_part) && ObjId(g_part) == g_partObj) FormLookHolderEnd(g_part + kFxHolder);
    g_partFx = g_partFxTried = false;
    if (g_body && g_bodyShown) {
        SetShown(g_body, false);
        ShowPart(false);
        g_bodyShown = false;
    }
    if (g_copyHidden && copy) {  // with none driven this frame it stays noted: the next driven one is shown (TODO 1.173)
        if (g_copyHidden == copy) {
            SetShown(copy, true);
            FadeBack(copy, "the copy");
        }
        Log("stand-in: the copy shows as Sora again (%s)", g_copyHidden == copy ? "the peer's body is Sora's" : "copy gone");
        g_copyHidden = 0;
    }
    g_ask = 0;
}

// Ends our capture once our body is back to the one before it (or it never changed: our game refused it).
void WatchOurCapture(bool roomGone) {
    if (!g_captured) return;
    if (roomGone) {
        g_captured = false;
        Log("stand-in: our capture ended (room changed)");
        return;
    }
    std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    std::uint32_t now = sora ? ObjId(sora) : 0;
    if (!now) return;  // between bodies
    if (now != g_captureFrom) {
        g_captureChanged = true;
    } else if (g_captureChanged) {
        g_captured = false;
        Log("stand-in: our capture ended: our body is object %#x again", now);
    } else if (g_frame - g_captureAt > kCaptureWait) {
        g_captured = false;
        Log("stand-in: our capture ended: our body never changed (refused?)");
    }
}

}  // namespace

void StandInOurCapture() {
    // Captured again while still the die (Luxord's desperation game, your pair bench 2026-10-17 23:22:50): keep the
    // body from before the first capture, else die -> new die looked like "never changed" and ended it too early.
    if (g_captured) {
        g_captureAt = g_frame;
        Log("stand-in: a capture call on our Sora while already captured: still waiting for object %#x", g_captureFrom);
        return;
    }
    std::uintptr_t sora = ReadAt<std::uintptr_t>(ExeBase() + game::kListHead);
    g_captureFrom = sora ? ObjId(sora) : 0;
    g_captured = g_captureFrom != 0;
    g_captureChanged = false;
    g_captureAt = g_frame;
    Log("stand-in: a capture call on our Sora (object %#x): the other game shows our new body", g_captureFrom);
}

bool StandInWeAreCaptured() { return g_captured; }

bool StandInFadeBack(std::uintptr_t sora, const char* who) { return FadeBack(sora, who); }

static bool g_peerCaptureForm = false;  // this frame's pose: the other player is captured in another body (a die / card)
bool StandInPeerCaptureForm() { return g_peerCaptureForm; }

std::uint32_t StandInOurRideBody() { return OurMapShip(); }

void StandInFrame(std::uintptr_t copy, const PeerPose* pose, bool roomGone) {
    g_peerCaptureForm = false;
    if (g_on < 0) {
        g_on = EnvInt("KH2COOP_STAND_IN", 1) == 1;
        Log("stand-in: %s", g_on ? "on (the other player's die or card shows on their copy; their World Map ship, Light Cycle and ship fight rider)"
                                 : "off (STAND_IN=0)");
    }
    ++g_frame;
    g_peerDown = pose && (pose->downed || pose->gettingUp);
    WatchOurCapture(roomGone);
    if (!roomGone && CoopActive()) {
        ShowLeftHidden(ReadExe<std::uintptr_t>(game::kListHead), "our Sora");
        ShowLeftHidden(PuppetCloneActor(), "the other player");
    }
    if (!g_on) return;
    // On the map roomGone stays set (it's about the copy, and there is none); the load that leaves it zeroes ourShip.
    std::uint32_t ourShip = copy ? 0 : OurMapShip();
    if (roomGone && !ourShip) {  // the room's actors are freed by the load: nothing to hide or show
        if (g_body || g_copyHidden) Log("stand-in: room changed, stand-in forgotten");
        Forget();
        return;
    }
    if (g_body && (!InList(g_body) || ObjId(g_body) != g_bodyObj || !live::Kept(g_bodyHeld, g_body))) {
        Log("stand-in: our stand-in (object %#x) is no longer in the game's actor list (a Game Over or cutscene "
            "freed it?): forgotten", g_bodyObj);
        g_body = 0;
        g_part = g_blade = 0;
        g_bodyObj = 0;
        g_bodyShown = false;
    }
    // Its parts by the same rule, each frame: StandInAfterUpdate writes to them.
    if (g_part && (!InList(g_part) || ObjId(g_part) != g_partObj)) g_part = 0;
    if (g_part && g_partObj == kSidecarBike) {
        std::uintptr_t ours = 0;
        const bool bound = InList(0, kSidecarBike, &ours, g_part) && WorldSyncBoundTo(ours, nullptr);
        if (bound != g_partBound) {
            g_partBound = bound;
            if (g_bodyShown) SetShown(g_part, !bound);
            Log("stand-in: our own ship fight bike %s the other player's: their stand-in's bike %s", bound ? "is bound to" : "is no longer bound to",
                bound ? "hidden (ours shows theirs)" : "shown");
        }
    }
    if (g_blade && !BladeOurs()) {
        if (g_bladeHeld.at && !live::Unmoved(g_bladeHeld) && g_bladeRefused++ < 5)
            Log("stand-in: our Light Cycle's Keyblade %p forgotten: freed or something made at its address since we made "
                "it, or a new load (live)", reinterpret_cast<void*>(g_blade));
        g_blade = 0;
    }
    if (g_ourBike && (!InList(g_ourBike) || ObjId(g_ourBike) != kLightCycleBike)) g_ourBike = 0;
    if (g_part && !g_ourBike) InList(0, kLightCycleBike, &g_ourBike, g_part);
    if (g_copyHidden && copy && g_copyHidden != copy) g_copyHidden = 0;  // that copy is gone: nothing to show again
    if (pose && (pose->ride & 1)) {  // TODO 1.312: the other player's ride; kept in this room when a pose has none
        g_peerRide.valid = true;
        g_peerRide.euler = (pose->ride & 2) != 0;
        std::memcpy(g_peerRide.rel, pose->rideRel, sizeof(g_peerRide.rel));
        std::memcpy(g_peerRide.turn, pose->rideTurn, sizeof(g_peerRide.turn));
        g_peerRide.motion = pose->rideMotion;
    }
    CopyRideFrame(copy);
    std::uint32_t want = 0;
    if (copy && pose && pose->hasActor && pose->captured && pose->body) {
        std::uint32_t own = ObjId(copy);
        // The copy may be the body's twin (Roxas branch). A Drive Form's body is no capture: the copy wears it as a look, and
        // its model isn't loaded here. The die ended on a Host in Master Form: its body came back a frame before the captured
        // mark went, and the factory read no model (exe+0x39CC89; the reporter's log, GitHub issue 11, TODO 1.506).
        if (own && pose->body != SoloCopySoraOf(own) && !FormLookFormOf(pose->body)) want = pose->body;
        g_peerCaptureForm = want != 0;
    } else if (ourShip && pose && pose->hasActor && pose->body == ourShip) {
        want = ourShip;  // the other player flies the map too (in Gummi mode their pose has no actor)
    }
    if (!want) {
        if (g_copyHidden || g_bodyShown || g_ask) Stop(copy);
        return;
    }
    if (g_body && g_bodyObj != want) {  // another body: leave the old one hidden
        if (g_bodyShown) SetShown(g_body, false), ShowPart(false);
        g_body = 0;
        g_part = g_blade = 0;
        g_bodyShown = false;
    }
    // x, y, z, sin, cos, facing: the copy's spot, or on the map the other player's ship's.
    float at[6] = {};
    if (!copy) {
        for (int i = 0; i < 3; ++i) at[i] = pose->pos[i];
        at[3] = std::sin(pose->angle);
        at[4] = std::cos(pose->angle);
        at[5] = pose->angle;
    }
    std::uintptr_t entity = copy + game::kActorEntity;
    __try {
        if (copy) {
            bool read = ReadAny(entity + game::kEntitySin, &at[3]) && ReadAny(entity + game::kEntityCos, &at[4]) &&
                        ReadAny(entity + game::kEntityAngle, &at[5]);
            for (int i = 0; i < 3; ++i) read = read && ReadAny(entity + game::kEntityPos + 4 * i, &at[i]);
            if (!read) {
                Log("stand-in: exception placing the stand-in, forgotten");
                Forget();
                return;
            }
        }
        if (!g_body) {
            if (copy && want == g_failedObj) FadeBack(copy, "the copy");  // no body takes its place (TODO 1.506)
            // The ship fight's rider waits for its minigame: its bike is made with it (StandInSpawnStep, L2389).
            if (!g_ask && want != g_failedObj && (want != kSidecar || WorldMirrorShipFightRuns())) {
                for (int i = 0; i < 3; ++i) g_askAt[i] = at[i];
                g_askAt[3] = 1.0f;
                g_askYaw = at[5];
                g_ask = want;
                Log(copy ? "stand-in: the other player is captured as object %#x: making it on their copy"
                         : "stand-in: the other player rides as we do where no copy is made (the World Map's ship, the "
                           "Light Cycle, the ship fight): making theirs (object %#x)", want);
            }
            return;
        }
        if (!copy) {  // the map ship: put on it by StandInAfterUpdate
            for (int i = 0; i < 6; ++i) g_shipAt[i] = at[i];
            g_shipMotion = pose->otherBank ? -1 : static_cast<std::int32_t>(pose->motion);
            g_shipBlend = pose->motionBlend;
            g_shipPlace = true;
            if (const bool want = BladeMotion(g_shipMotion);
                want != g_bladeShown && BladeOurs()) {
                SetShown(g_blade, want);
                g_bladeShown = want;
            }
        } else {
            auto* to = reinterpret_cast<float*>(g_body + game::kActorEntity);
            for (int i = 0; i < 3; ++i) to[game::kEntityPos / 4 + i] = at[i];
            to[game::kEntitySin / 4] = at[3];
            to[game::kEntityCos / 4] = at[4];
            to[game::kEntityAngle / 4] = at[5];
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("stand-in: exception placing the stand-in, forgotten");
        Forget();
        return;
    }
    if (!g_bodyShown) {
        g_bodyShown = SetShown(g_body, true);
        ShowPart(true);
    }
    if (g_copyHidden != copy) {
        if (SetShown(copy, false)) g_copyHidden = copy;
        ++g_shown;
        Log("stand-in: the copy hidden%s, object %#x shows in its place (%u times so far)",
            g_copyHidden == copy ? "" : " (hide failed)", g_bodyObj, g_shown);
    }
}

void StandInSpawnStep() {
    if (!g_ask) return;
    std::uint32_t obj = g_ask;
    g_ask = 0;
    if (!SpawnSyncFactoryOk()) {
        g_failedObj = obj;
        Log("stand-in: object %#x not made: the actor factory didn't match at start", obj);
        return;
    }
    // A die or card: the factory reads its model unchecked (TODO 1.506). A ride's is in: ours is out.
    if (g_peerCaptureForm && !SpawnSyncModelLoaded(obj)) {
        g_failedObj = obj;
        Log("stand-in: object %#x not made: its model isn't loaded here: the copy stays Sora (TODO 1.506)", obj);
        return;
    }
    // The bike only while our own is listed: then its files are loaded (the factory faults without them). Where our
    // own is bound to the other player's (the ship fight's friend today, F1098) it is made hidden (g_partBound).
    const std::uint32_t partObj = obj == kLightCycle ? kLightCycleBike : obj == kSidecar ? kSidecarBike : 0;
    std::uintptr_t ourPart = 0;
    // Only the ship fight's: world sync binds the friend's Light Cycle bike F_TR140 too (kept logs), and its stand-in
    // bike shows there as before.
    const bool bike = partObj && InList(0, partObj, &ourPart),
               bound = bike && partObj == kSidecarBike && WorldSyncBoundTo(ourPart, nullptr);
    // The Keyblade from our own's object, only while ours is listed (its files are loaded then).
    std::uint32_t bladeObj = 0;
    if (std::uintptr_t ours = obj == kLightCycle ? CopyBladeOurWeapon() : 0; ours && InList(ours)) bladeObj = ObjId(ours);
    std::uintptr_t made = 0, part = 0, blade = 0;
    __try {
        made = reinterpret_cast<PFN_Factory>(ExeBase() + game::kFactory)(obj | kSceneActor, g_askAt, g_askYaw);
        if (made && bike) {
            part = reinterpret_cast<PFN_Factory>(ExeBase() + game::kFactory)(partObj | kSceneActor, g_askAt, g_askYaw);
        }
        if (made && bladeObj) {
            blade = reinterpret_cast<PFN_Factory>(ExeBase() + game::kFactory)(bladeObj | kSceneActor, g_askAt, g_askYaw);
            if (blade) GrabSyncAttach(blade, made, kBladeBone, 0);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        made = part = blade = 0;
    }
    if (!made) {
        g_failedObj = obj;
        Log("stand-in: the factory made nothing for object %#x (not loaded here?): the copy stays Sora", obj);
        return;
    }
    g_body = made;
    g_bodyHeld = live::TakeActor(made);
    g_part = part;
    g_partObj = part ? partObj : 0;
    g_partFx = g_partFxTried = false;  // a bike made again gets its effects again
    g_partBound = part && bound;
    if (g_partBound) SetShown(part, false);
    g_blade = blade;
    g_bladeObj = blade ? bladeObj : 0;
    g_bladeHeld = blade ? live::TakeActor(blade) : live::Held{};
    g_bladeShown = blade != 0;  // made visible; hidden at the next frame unless they attack
    g_bodyObj = obj;
    if (obj == kLightCycle)
        Log("stand-in: the other player's Light Cycle: its Keyblade (our own's object %#x) %s at %p (held %s)", bladeObj,
            blade ? "made and attached to its hand" : bladeObj ? "NOT made" : "not made: ours isn't in the actor list",
            reinterpret_cast<void*>(blade), g_bladeHeld.at ? "taken" : "not taken");
    if (partObj)
        Log("stand-in: the other player's %s: its bike (object %#x) %s", obj == kSidecar ? "ship fight rider" : "Light Cycle",
            partObj, !part ? bike ? "NOT made" : "not made: ours isn't in the actor list"
                   : bound ? "made, hidden: our own is bound to theirs and shows it" : "made (placed with it each frame)");
    g_bodyShown = true;  // made visible
    ++g_made;
    Log("stand-in: made object %#x as a cutscene actor at exe+0x%llX (%u made; in the game's actor list: %s)", obj,
        static_cast<unsigned long long>(made - ExeBase()), g_made, InList(made) ? "yes" : "NO, so it stays unused");
}

// The other player's motion and its effects on an object we made (`actor`), from our own same object (`ours`): a
// cutscene actor's controller has no motion file, so the game looks nothing up for it (F766): it borrows ours. Its
// teardown never frees the controller's file (L1975). The effects its motion makes come from our object's PAX, put
// in its effect holder once per showing.
void PlayFrom(std::uintptr_t actor, std::uintptr_t ours, std::int32_t motion, float blend, bool& fxTried, bool& fx,
              std::uint32_t& logs, const char* what, bool again) {
    std::uintptr_t pax = 0, file = 0, lent = 0;
    std::int32_t now = -1;
    if (!fxTried && ReadAny(ours + kFxHolder, &pax) && pax) {
        fxTried = true;
        fx = FormLookHolderFill(actor + kFxHolder, pax);
        Log("stand-in: the other player's %s's effects from our own's PAX %p: %s", what, reinterpret_cast<void*>(pax),
            fx ? "filled" : "NOT filled (its holder is still listed)");
    }
    if (motion < 0 || !ReadAny(ours + game::kActorMotCtrl, &file) || !file || !ReadAny(actor + game::kActorMotCtrl, &lent) ||
        !ReadAny(actor + game::kActorMotion, &now))
        return;
    if (lent != file) *reinterpret_cast<std::uintptr_t*>(actor + game::kActorMotCtrl) = file;
    if (lent == file && now == motion && !again) return;  // already playing it
    using PFN_SetMotion = void(__fastcall*)(std::uintptr_t, std::int32_t, float, float);
    g_shipSetting = true;  // the one motion set StandInBlocksMotion lets through
    reinterpret_cast<PFN_SetMotion>(ExeBase() + game::kSetMotion)(actor + game::kActorMotCtrl, motion, blend, 0.0f);
    g_shipSetting = false;
    std::uintptr_t running = 0;
    ReadAny(actor + game::kActorMotCtrl + 0x18, &running);  // the motion object: 0 = nothing set up (F766)
    if (++logs <= 20)
        Log("stand-in: the other player's %s plays motion %d (blend %.0f, was %d): motion object %p", what, motion, blend,
            now, reinterpret_cast<void*>(running));
}

bool StandInOurRidePose(float rel[12], float turn[3], bool* euler, std::int32_t* motion) {
    std::uintptr_t sora = 0;
    const std::uintptr_t ride = g_ourRide;  // CopyRideFrame's, checked again here: in the list with a ride object
    float r[3][3], place[3];
    std::uint32_t soraMode = 0, rideMode = 0;
    if (!ride || !ReadAny(ExeBase() + game::kListHead, &sora) || !sora || !InList(ride) ||
        !SoloCopyRideObject(ObjId(ride)) || !RideRelative(sora, ride, r, place) ||
        !ReadAny(ride + game::kActorMotion, motion) || !ReadAny(sora + game::kActorFlags, &soraMode) ||
        !ReadAny(ride + game::kActorFlags, &rideMode))
        return false;
    for (int i = 0; i < 3; ++i) {
        for (int c = 0; c < 3; ++c) rel[i * 3 + c] = r[i][c];
        rel[9 + i] = place[i];
        float a = 0.0f, b = 0.0f;
        ReadAny(ride + game::kActorRotVec + 4 * i, &a);
        ReadAny(sora + game::kActorRotVec + 4 * i, &b);
        turn[i] = WrapAngle(a - b);
    }
    *euler = (soraMode & game::kFlagTurnEuler) && (rideMode & game::kFlagTurnEuler);
    return true;
}

std::uintptr_t StandInOurRide() {
    const std::uintptr_t ride = OurMapShip() ? g_ourRide : 0;  // CopyRideFrame's, checked again here
    return ride && InList(ride) && SoloCopyRideObject(ObjId(ride)) ? ride : 0;
}

void StandInCopyPlaced(std::uintptr_t copy) {
    if (g_rideCopy && g_copyRide && copy == g_rideCopy) PlaceCopyRide();
}

// The ship fight (TODO 1.50, your pick 2026-12-19: pinned like the game): the other player's rider rides our own path.
// The game moves its rider each frame in the path's frame with the forward (local z) set to 1000 (L2401). The other
// player's place, ~100 ms old at up to 300 units a frame, trailed behind on each travel and shook (your look): so its
// side and up offsets are kept and its forward is ours, as the game does its own. Only while the stand-in has its own
// bike (not where ours is bound and shows theirs, F1098). Once a frame, so the rider and its bike take one place. Its
// forward is our own Sora's (it read 1033.7 and 948.4 on a bench, not 1000 exactly), so the two ride level; only while
// ours reads near 1000 (the matrix's layout checked), else the plain pose.
std::uint64_t g_pinFrame = ~0ull, g_pinReport = 0;
float g_pinAt[3] = {};
bool g_pinOk = false;
std::uint32_t g_pinRefused = 0, g_pinLogs = 0, g_pinFrames = 0;
float g_pinMoveMax = 0.0f;

float AlongRow(const float m[16], const float p[3], int row) {  // p's coordinate on the matrix's row axis
    const float* a = m + 4 * row;
    const float n = a[0] * a[0] + a[1] * a[1] + a[2] * a[2];
    return n > 1e-6f ? ((p[0] - m[12]) * a[0] + (p[1] - m[13]) * a[1] + (p[2] - m[14]) * a[2]) / n : 0.0f;
}

const float* PlaceOf() {
    if (g_pinFrame == g_frame) return g_pinOk ? g_pinAt : g_shipAt;
    g_pinFrame = g_frame;
    g_pinOk = false;
    float m[16], own[3];
    std::uintptr_t ours = 0;
    if (g_bodyObj != kSidecar || !g_part || g_partBound || !WorldMirrorShipPath(m) ||
        !ReadAny(ExeBase() + game::kListHead, &ours) || !ours || ObjId(ours) != kSidecar)
        return g_shipAt;
    for (int i = 0; i < 3; ++i)
        if (!ReadAny(ours + game::kActorEntity + game::kEntityPos + 4 * i, &own[i])) return g_shipAt;
    const float ownZ = AlongRow(m, own, 2);
    if (std::fabs(ownZ - 1000.0f) > 200.0f) {
        if (g_pinRefused++ < 10)
            Log("stand-in: the ship fight's rider not pinned to our path: our own Sora reads %.1f forward in it, not "
                "1000 (%u so far)", ownZ, g_pinRefused);
        return g_shipAt;
    }
    const float side = AlongRow(m, g_shipAt, 0), up = AlongRow(m, g_shipAt, 1);
    for (int i = 0; i < 3; ++i) g_pinAt[i] = side * m[i] + up * m[4 + i] + ownZ * m[8 + i] + m[12 + i];
    g_pinOk = true;
    const float moved = std::sqrt((g_pinAt[0] - g_shipAt[0]) * (g_pinAt[0] - g_shipAt[0]) +
                                  (g_pinAt[1] - g_shipAt[1]) * (g_pinAt[1] - g_shipAt[1]) +
                                  (g_pinAt[2] - g_shipAt[2]) * (g_pinAt[2] - g_shipAt[2]));
    ++g_pinFrames;
    g_pinMoveMax = std::max(g_pinMoveMax, moved);
    if (g_pinLogs++ < 3)
        Log("stand-in: the ship fight's rider pinned to our path (ours reads %.1f forward): side %.0f, up %.0f, "
            "moved %.0f from their pose", ownZ, side, up, moved);
    if (g_frame - g_pinReport >= 300) {  // every 5 s: how far behind or ahead their pose was (a travel's lag)
        g_pinReport = g_frame;
        Log("stand-in: the ship fight's rider pinned %u frames so far; the most it moved from their pose in the last "
            "5 s: %.0f", g_pinFrames, g_pinMoveMax);
        g_pinMoveMax = 0.0f;
    }
    return g_pinAt;
}

bool StandInRidesAlong(std::uintptr_t passenger, float shift[3]) {
    if (!g_shipPlace || PlaceOf() != g_pinAt) return false;
    for (int i = 0; i < 3; ++i) shift[i] = g_pinAt[i] - g_shipAt[i];
    *reinterpret_cast<std::uint8_t*>(passenger + game::kActorMotionFlags) |= kNoCollide;
    return true;
}

// The other player's Dash light. No frame event of its motion: the game's Dash action makes effect 1 as it starts (exe+0x3F1F30)
// and stops it as it ends (exe+0x3F1EC0), and the stand-in only plays the motion (TODO 5.61). Called in its own update.
void DashLight(std::uintptr_t ship) {
    const bool dash = g_shipMotion == kDashMotion && g_shipFx;
    if (dash == g_dashShown) return;
    g_dashShown = dash;
    if (dash) {
        using PFN_EffectStart = std::uint64_t(__fastcall*)(std::uintptr_t, std::uint64_t, std::uint64_t, std::uint32_t, std::uintptr_t);
        const std::uintptr_t fx = reinterpret_cast<PFN_EffectStart>(ExeBase() + game::kEffectStart)(ship, 2, 1, 0, 0);  // id 2: the PAX's entry 1
        g_dashFx = fx ? live::TakeEffect(fx) : live::Held{};
        if (static int logs = 0; logs++ < 20) Log("stand-in: the other player's ship's Dash light: %s", fx ? "made" : "NOT made");
        return;
    }
    std::uintptr_t part = 0;
    if (live::SameEffect(g_dashFx) && ReadAny(g_dashFx.at + 0x30, &part) && part)
        reinterpret_cast<void(__fastcall*)(std::uintptr_t)>(ExeBase() + game::kFadeEffect)(g_dashFx.at);  // as the game ends its own
    g_dashFx = {};
}

void StandInAfterUpdate(std::uintptr_t actor) {
    if (g_rideCopy && g_copyRide && actor && actor == g_copyRide) PlaceCopyRide();  // over its own rebuild
    // The stand-in's bike: placed where its rider is and facing its way, after its own update, as the rider is. The
    // game's attach (bone 16386, a real rider's) does not hold for a rider we place: through the crash motion the
    // bike stayed at the wall, up to 1,200 units from the thrown rider, and through Charge up to 500 away, while a
    // real rider's bike is never more than 50 from it (bench 2026-11-23, F855). So it is a free object we place.
    // The game just updated it, so it lives.
    if (g_shipPlace && actor && actor == g_part) {
        auto* entity = reinterpret_cast<float*>(actor + game::kActorEntity);
        const float* at = PlaceOf();
        for (int i = 0; i < 3; ++i) entity[game::kEntityPos / 4 + i] = at[i];
        entity[game::kEntitySin / 4] = g_shipAt[3];
        entity[game::kEntityCos / 4] = g_shipAt[4];
        entity[game::kEntityAngle / 4] = g_shipAt[5];
        std::memset(reinterpret_cast<void*>(actor + game::kActorVelocity), 0, 3 * sizeof(float));
        std::memset(reinterpret_cast<void*>(actor + game::kActorCarried), 0, 3 * sizeof(float));
        std::memset(reinterpret_cast<void*>(actor + game::kActorAccel), 0, 0x18);
        // Not solid, as an attached bike isn't: a free one on the rider's spot pushed our own cycle back when the two
        // rode on the same spot (seen on the bench windows, 2026-11-23).
        *reinterpret_cast<std::uint8_t*>(actor + game::kActorMotionFlags) |= kNoCollide;
        // The ship fight's bike plays its one motion, 0 (TODO 1.50): without it it is drawn in its bind pose. The Light
        // Cycle's plays its rider's (ours is in the actor list as of this frame's StandInFrame).
        const bool sidecar = g_partObj == kSidecarBike;
        if (const std::uintptr_t ours = sidecar ? StandInOurRide() : g_ourBike)
            PlayFrom(actor, ours, sidecar ? 0 : g_shipMotion, sidecar ? 0.0f : g_shipBlend, g_partFxTried, g_partFx,
                     g_partFxLogs, "bike");
        return;
    }
    // The game just updated this actor, so it lives; g_body only names one we made and found in the list.
    if (!g_shipPlace || !actor || actor != g_body) return;
    auto* entity = reinterpret_cast<float*>(actor + game::kActorEntity);
    const float* at = PlaceOf();
    for (int i = 0; i < 3; ++i) entity[game::kEntityPos / 4 + i] = at[i];
    entity[game::kEntitySin / 4] = g_shipAt[3];
    entity[game::kEntityCos / 4] = g_shipAt[4];
    entity[game::kEntityAngle / 4] = g_shipAt[5];
    std::memset(reinterpret_cast<void*>(actor + game::kActorVelocity), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void*>(actor + game::kActorCarried), 0, 3 * sizeof(float));
    std::memset(reinterpret_cast<void*>(actor + game::kActorAccel), 0, 0x18);
    // The other player's motion, from our own ship's motion file (the same ship), for its hover lift and flight (F762).
    // Our ship is the map's player, so it and its file last as long as the map, as the stand-in does.
    std::uintptr_t ours = 0;
    if (!ReadAny(ExeBase() + game::kListHead, &ours) || !ours || ObjId(ours) != g_bodyObj) return;
    // Both ships come out of a world on one spot. Solid there, each game pushed its own ship the same way, on and on (F1756,
    // TODO 5.60): so not until spawn_step.cpp has them side by side, 110 apart (they touch at about 95, L2617). From then on
    // they bump (your pick 2026-11-20).
    const std::uintptr_t mine = ours + game::kActorEntity + game::kEntityPos;
    float x = 0.0f, z = 0.0f;
    if (g_bodyObj != kLightCycle && g_bodyObj != kSidecar && ReadAny(mine, &x) && ReadAny(mine + 8, &z)) {
        g_shipsApart |= std::hypot(at[0] - x, at[2] - z) > 100.0f;
        auto& flags = *reinterpret_cast<std::uint32_t*>(actor + game::kActorFlags);
        flags = g_shipsApart ? flags & ~game::kFlagTeleported : flags | game::kFlagTeleported;
    }
    PlayFrom(actor, ours, g_shipMotion, g_shipBlend, g_shipFxTried, g_shipFx, g_shipCaptures,
             g_bodyObj == kLightCycle || g_bodyObj == kSidecar ? "rider" : "ship");
    if (g_bodyObj != kLightCycle && g_bodyObj != kSidecar) DashLight(actor);
}

// The Light Cycle's enemies (the Magnum Loaders) ride beside the player their script asks for each frame
// (trap_sysobj_player, 1/3): in the host's game always the host's cycle (F842), so a friend away from the host
// had none. One set is shared (your pick 2026-11-23): in the host's game an enemy with an even spawn serial is
// told the other player's cycle, our stand-in; all of them are while our own Sora is down, and none while theirs
// is. The stand-in was checked against the actor list this frame (StandInFrame), as for its placing.
constexpr std::uint32_t kCycleEnemies[] = {0x68B, 0x6B5, 0x6B6, 0x6B7};  // M_EX600_LC, _LC_ATK, _LC_CHG, _LC_GRD

void StandInSharePlayer(std::uintptr_t asker, std::uint64_t* answer) {
    if (!g_body || g_bodyObj != kLightCycle || !g_bodyShown || g_peerDown || !asker || !AvatarLinkIsHost()) return;
    const std::uint32_t object = ObjId(asker);
    if (std::find(std::begin(kCycleEnemies), std::end(kCycleEnemies), object) == std::end(kCycleEnemies)) return;
    const std::uint16_t serial = WorldSyncSpawnSerial(asker);
    if (!DownedIsDown() && (!serial || (serial & 1))) return;  // odd serials, and enemies with none, stay ours
    if (!live::Kept(g_bodyHeld, g_body, live::kTestStandIn)) return;  // freed since this frame's check: ours
    *answer = kTagAddr | reinterpret_cast<PFN_Encode>(ExeBase() + game::kEncodeHandle)(g_body);
    if (++g_shared == 1)
        Log("stand-in: Light Cycle enemies with an even spawn serial ride beside the other player's cycle (the first: "
            "object %#x, serial %u)", object, serial);
}

std::uintptr_t StandInEffectBike(std::uint32_t objId) {
    return objId == kSidecarBike && g_partObj == objId && g_part && g_partFx && g_bodyShown && !g_partBound &&
                   InList(g_part) && ObjId(g_part) == objId
               ? g_part
               : 0;
}

std::uintptr_t StandInCopyRide() { return g_copyRide; }

bool StandInBlocksMotion(std::uintptr_t actor) {
    if (!actor || g_shipSetting) return false;  // our own set goes through
    return ((actor == g_body || actor == g_part) && g_shipPlace) ||
           actor == g_copyRide;  // the game's per-frame idle would undo it (F768)
}

}  // namespace kh2coop
