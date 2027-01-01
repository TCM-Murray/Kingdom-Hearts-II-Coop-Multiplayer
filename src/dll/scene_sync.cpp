// Walk-in story scenes for either player (TODO 5.16, user request 2026-10-10). Some story scenes start
// when Sora walks into an area, not through a door: at the Mysterious Tower (02/19, event program 1)
// the Pete scene 802 starts near the tower. Each game started it on its own, so the two scenes ran
// apart and the one that ended later joined the fight later.
//
// How the game does it (Ghidra + room file tt25.ard, VERIFIED_OFFSETS 'Walk-in event areas'): such an
// area is a spawn group of type 3 (descriptor byte 0) with a trigger box. SpawnTask's GroupCheck
// exe+0x3FF000 calls GroupTrigger exe+0x3FE320(group, box) while Sora is in the box; for type 3 it
// calls exe+0x3AABE0(settings number = descriptor +0x1C, group id = descriptor +2) and marks the group
// done (group+4 bit 0). That runs the room's area settings entry (table exe+0x2AE6ED0): story flag,
// the cutscene (played in place, no load), then the move it asks for afterwards (here a reload of the
// same room for the fight).
//
// Here (user's picks, session 24): only areas whose settings entry plays a cutscene are shared, a door that plays one
// too (TODO 1.430: ten in the game, 08/03's ends its mission); other doors and talk/examine stay host-only, and areas
// that only move you elsewhere are left to the game.
//   host walks in:   the host's game runs it as usual and tells the friend's game (FIRE).
//   friend walks in: the friend's game holds it and asks the host (ASK); the host's game runs it and
//                    sends FIRE; the friend's game then runs its own the same way.
// Both games fire the area through the game's own GroupTrigger inside GroupCheck (the spawn task),
// so the scene starts the native way; the move after the scene goes through the load barrier.
// Without a connected host the friend's game runs its areas itself.
//
// Story fight endings (TODO 5.14, user's pick session 24: either player's ending ends it for both). A
// story fight is a mission: each game runs the mission's script (msn/<lang>/<name>.bar, entry type 3)
// against its own Sora, so the Pete fight ended in the friend's game when its Sora fell to 30% and in the
// host's when every enemy was gone, 20 s apart. Whatever the condition (enemies, HP, timer, counter,
// escort...), 282-293 of the 303 mission scripts end the fight with one of three script commands (trap 4
// of the mission command table exe+0x753490, VERIFIED_OFFSETS 'Mission end commands'):
//   #3  mission complete (exe+0x3A33C0 -> exe+0x3A41E0(mission, 7 or 0x9C, arg): banner, trigger 7)
//   #16 mission end kind 0x10 (exe+0x3A3440 -> exe+0x3A41E0(mission, 0x10, arg): likely 'failed')
//   #22 end without a banner (exe+0x3A37A0(arg): trigger 0xF, e.g. Sora at 30% HP, the story goes on)
// Those three slots of the table are pointed at our wrappers (only mission scripts reach them):
//   host's script ends: runs as usual, END to the friend's game, which runs the same command.
//   friend's script ends first: held, the friend's mission scripts pause (task exe+0x3F4860 skipped),
//                   END_ASK to the host; the host's game runs that command inside its mission task and
//                   sends END; the friend's runs it too. No END within 2 s = the friend's own end runs.
// Missions without these commands (some bosses, minigames) are left as they are.
// Mission failed (#11, exe+0x3A3800: the mission ends with +4 |= 0x14, then Game Over or the mission's own failure
// flow) is the host's (TODO 1.22, "owned by the host ... failed in both games"; mission_sync.cpp makes the host's
// timer, counters and gauges count in the friend's game):
//   host's script fails it: runs as usual, END to the friend's game, which fails it the same way (its Game Over then
//                   waits for the host's choice, game_over.cpp).
//   friend's script fails it while the host's game owns the mission here: left out (the host's failure decides).
//                   With no host connected, or no host mission here, it runs as before. Its script took the mission
//                   lock just before (HE08_MS107: is_lock, lock, failed in one frame, F505) and then stops for good,
//                   so we undo that lock and keep it undone in that room until the host's ending reaches us (your
//                   pick 2026-11-11): a lock left alone kept the friend's Sora can't-be-hit and unable to act.
//                   Meanwhile it asks for that ending (END_ASK), so a lost END comes again (TODO 1.453).
//
// Events a player accepts (TODO 5.4, your pick 2026-11-02: both must accept). An RC of type 0x7F (Cogsworth's Ask
// for Help) and a dialogue choice (Donald's 'Get on.') run a room settings entry through exe+0x3AABE0 in the game
// that pressed only (VERIFIED_OFFSETS row exe+0x3AABE0). When that entry plays a cutscene and the other game is
// connected, the press is held: the player stays free to move, the INFO bar says they wait, and WANT goes to the
// other game, whose INFO bar says so too. Once both players accepted the same entry in the same place, the host's
// game sends GO and each game runs it in its own Sora's next tick (as the RC does natively). A wait ends without the
// event when its player changes room, a fight starts (battle state != 0) or the other game goes quiet; no time limit.
// Pressing again while waiting does nothing. A press during a fight runs as before (in that game only).
//
// A key door's Proceed (TODO 5.2 stage 1, docs/GUMMI_COOP.md) waits the same way: the World menu ends as a cancel, so
// the player keeps free roam; the route goes as WANT; once both picked the same route, GO runs the game's own Proceed
// in both games. Going into a world or picking another route ends the wait. No other game connected: a solo flight.
//
// An RC that starts a challenge in place (Mushroom XIII; reaction_sync.cpp's kBothStarts, TODO 1.462) waits the same
// way, battle or not: the first press only waits, and only while its player stays by the Mushroom (your pick 2026-12-31).
// Once both pressed it, the host's Sora uses the RC for real (its menu
// picks it, whoever was second), so its game starts and runs the challenge; GO goes out as the RC reaches its script,
// and the friend's game gets the RC's signal (31) for its mission's HUD. The rest is the shared enemies' and the
// mission values' (world_sync.cpp, mission_sync.cpp).
//
// Settings: SCENE_SYNC=1 (default on, both PCs; compared in the settings check).

#include <windows.h>

#include <cstdint>
#include <cstring>

#include <intrin.h>

#include "avatar_link.hpp"
#include "common.hpp"
#include "follow.hpp"
#include "game.hpp"
#include "gummi_menu.hpp"
#include "link_menu.hpp"
#include "link_watch.hpp"
#include "load_barrier.hpp"
#include "liveness.hpp"
#include "mission_sync.hpp"
#include "puppet.hpp"
#include "reaction_sync.hpp"
#include "scene_sync.hpp"
#include "spawn_sync.hpp"
#include "world_sync.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kSettings = 0x2AE6ED0;  // area settings: 16 x 0x60 {i32 id, i32 group, .., +0x10 event}
constexpr int kSettingsCount = 16, kSettingsSize = 0x60, kSettingsEvent = 0x10;
constexpr int kSettingsGives = 0x18, kSettingsRows = 0x20;  // s32 count; ptr to that many u32 treasure rows (exe+0x3F61A0)
// Group object: +4 flags (bit 0 done), +8 descriptor (u8 type, u16 id @2, u32 settings @0x1C), +0x10 first box.
constexpr std::uintptr_t kGroupFlags = 4, kGroupDesc = 8, kGroupBoxes = 0x10;
constexpr std::uint8_t kTypeEvent = 3, kTypeDoor = 1;
// A door that opens runs the room's settings entry 1 with its own id, if the room has one, instead of its plain move
// (exe+0x3FFB40; F1547); that call returns here.
constexpr std::uint32_t kDoorSettings = 1;
constexpr std::uintptr_t kDoorReturn = 0x3FFD35;

constexpr std::uint8_t kGroupTriggerBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x40};
constexpr std::uintptr_t kGroupCheck = 0x3FF000;    // (group, const float pos[4]); SpawnTask, each group
constexpr std::uint8_t kGroupCheckBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x57};

// Mission end commands: trap 4 table, 16-byte entries {fn, u32 flags, pad}; fn(u64 args[]) reads args[0].
constexpr std::uintptr_t kMissionCommands = 0x757250;
struct EndSlot {
    int index;
    std::uintptr_t expected;  // the game's own wrapper (`mov ecx, [rcx]; jmp ...`)
    const char* name;
};
constexpr EndSlot kEnds[] = {{3, 0x4334C0, "mission complete"},
                                {16, 0x4334D0, "mission end (kind 0x10)"},
                                {22, 0x4334F0, "end without banner (trigger 0xF)"},
                                {11, 0x4334E0, "mission failed"}};  // `jmp exe+0x3A3800`, no argument
constexpr int kEndCount = 4;
constexpr int kFailedSlot = 3;  // the host's only (see above)
constexpr std::uintptr_t kMissionTask = 0x3F4860;  // () per frame: mission gauges + up to 8 mission scripts
constexpr std::uint8_t kMissionTaskBytes[] = {0x48, 0x83, 0xEC, 0x28, 0xE8};
// The friend's held ending waits for the host's END while the link is up (PeerConnected); the host answers END_NO at
// once when this fight isn't running there. This cap only ends a wait the host never answers (logged). The old 2 s
// ran the friend's own ending under lag, a split (TODO 8.11; 6.3). Not in a song: there the host is silent until its own
// ends, and the first one waits for Cross at each text, so the two can end far apart (review 2026-12-24).
constexpr ULONGLONG kEndCapMs = 10000;

// Accepted events (5.4).
constexpr std::uintptr_t kRunSettings = 0x3AABE0;  // (settings, arg) -> u64
constexpr std::uint8_t kRunSettingsBytes[] = {0x40, 0x55, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x28};
constexpr std::uintptr_t kChoiceReturn = 0x3BCFBB;  // the choice window's call (exe+0x3BCFB6) returns here
constexpr std::uint8_t kInfoBarBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9};
constexpr int kFailLateFrames = 180;  // 3 s
constexpr std::uint64_t kWantEvery = 30;   // frames between WANTs while we wait
// The bar stays until both accepted (you, 2026-11-02): it slides out when its frames left (f32 bar+0x4A0, 175 when
// shown) reach 0, so we top them up. Showing the text again instead restarts its fade and typing (bench).
constexpr std::uintptr_t kInfoBarObj = 0xABE828;  // *: the INFO bar object
constexpr std::uintptr_t kInfoLeft = 0x4A0;
constexpr std::uintptr_t kInfoTextX = 0x240, kInfoTextEnd = 0x498;  // f32 the text's x; i32 the x where it has gone (L222)
constexpr std::uintptr_t kInfoClipRight = 0x272;  // i16: the right edge of the text's clip (L222)
constexpr float kInfoFull = 175.0f;
constexpr ULONGLONG kWantStaleMs = 3000;   // the other player's wait is forgotten this long after its last WANT

// A key door's World menu, dk::WM_GLANDING (L215).
constexpr std::uintptr_t kGlandingEnd = 0x398810;  // (menu): runs once it has closed, for a Proceed or a cancel
constexpr std::uint8_t kGlandingEndBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9};
constexpr std::uintptr_t kGlandingRoute = 0x350, kGlandingChoice = 0x354;  // i32: route + 1; 1 = Proceed
constexpr std::uintptr_t kGlandingOpen = 0xBF2FC0;  // *: the open World menu, 0 = none
constexpr std::uintptr_t kProceed = 0x3946F0;       // (route): the game's own Proceed, called from that menu's end
constexpr std::uint8_t kProceedBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0xD9};
constexpr std::uint32_t kRouteFlag = 0x80000000;    // Wait.settings: a Gummi route, not a room settings entry
constexpr std::uint32_t kRcFlag = 0x40000000;       // Wait.settings: an RC on the room's one object that has it
constexpr std::int32_t kRcSignal = 31;              // what the game sends as any command starts, the command as its arg
constexpr std::uint64_t kPressAgain = 60;           // frames for a picked RC to reach its script before we pick it again

constexpr std::uint32_t kMagic = 0x5432484B;  // "KH2T"
constexpr std::uint16_t kVersion = 6;  // v6: END carries whom its shot films; v5: END carries the host's last gimmick; v4: accepted events (WANT / GO / CANCEL)
// Packet fields for the end kinds: group = end command slot (0..2), settings = its argument; END also the host's last
// gimmick (world sync's number and room instance, 0 = none or not tracked), which the ending's pan films (TODO 1.307).
// For WANT / GO: settings = the settings entry, group = its argument (as u16).
enum : std::uint8_t { kAsk = 1, kFire = 2, kEndAsk = 3, kEnd = 4, kWant = 5, kGo = 6, kCancel = 7, kEndNo = 8 };
#pragma pack(push, 1)
struct Packet {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint32_t build;
    std::uint8_t kind;
    std::uint8_t world, room;
    std::uint8_t fighter;  // END: Fighter::who
    std::uint16_t programs[3];
    std::uint16_t group;
    std::uint16_t seq;
    std::uint32_t settings;
    std::uint16_t gimmick, gimmickInstance;
    std::uint32_t fighterObj;
};
#pragma pack(pop)

constexpr std::uint64_t kAskEvery = 15;    // frames between ASKs while our Sora stands in the area
// The wait at a walk-in area (your picks 2026-11-16, TODO 1.221): an area runs once both players stand in it. Outside
// a fight the first one's screen goes black and its buttons are blocked until the other walks in; Circle calls it off.
constexpr std::uintptr_t kMoveKind = 0x3C, kMoveEvt = 0x48;  // settings entry: i32 its move's kind (0 none, 1 / 2 a
                                                             // named room), u16 that room's event program (L1536)
constexpr std::uintptr_t kMenuCloseReturn = 0x2F5EDC;  // a menu's close (exe+0x2F5E50) runs its kept entry: returns here
constexpr std::uintptr_t kTalkSignalReturn = 0x3EC2AF;  // a talk program's op 3 (exe+0x3EC2AA) returns here (L1547)
constexpr std::uintptr_t kTalkActor = 0x2AE97D8;        // *: the actor an Examine / Talk task runs for (L1548)
constexpr std::uintptr_t kMoveTo = 0x40;                // settings entry: a kind 1 / 2 move's u8 world, room (L1553)
constexpr std::uintptr_t kMovePrograms = 4;             // from a move's target: u16 map, btl, evt programs (L1553)
constexpr ULONGLONG kAreaFreshMs = 1000;   // the other player's ASK counts this long
constexpr std::uint64_t kLeftFrames = 30;  // an area not tested for this long: our Sora has left it
constexpr int kBlackFrames = 15;
constexpr std::uint16_t kCircle = 0x2000;
constexpr std::uint8_t kFadeInBytes[] = {0x44, 0x88, 0x81, 0x00, 0x01, 0x00, 0x00, 0xC7, 0x81, 0x08, 0x01, 0x00, 0x00, 0x01};
constexpr std::uint8_t kFadeOutBytes[] = {0x44, 0x88, 0x81, 0x00, 0x01, 0x00, 0x00, 0xC7, 0x81, 0x08, 0x01, 0x00, 0x00, 0x03};
constexpr ULONGLONG kAllowMs = 10000;      // a FIRE (friend) or an accepted ASK (host) waits this long to run
constexpr ULONGLONG kPeerFreshMs = 2000;

using PFN_GroupTrigger = bool(__fastcall*)(std::uintptr_t, std::uintptr_t);
using PFN_GroupCheck = void(__fastcall*)(std::uintptr_t, const float*);
using PFN_Fade = void(__fastcall*)(std::uintptr_t, int, std::uint8_t);
PFN_GroupTrigger g_realTrigger = nullptr;
PFN_GroupCheck g_realCheck = nullptr;
bool g_on = false, g_host = false;
std::uint64_t g_frame = 0;

struct Place {
    std::uint8_t world, room;
    std::uint16_t programs[3];
};

// One area allowed to run in this game (a FIRE from the host, or the friend's ASK on the host).
struct Allowed {
    Place where;
    std::uint16_t group;
    ULONGLONG since;
    bool valid;
} g_allowed {};

// Host: the last area we ran, re-sent while the friend still asks for it.
struct Fired {
    Place where;
    std::uint16_t group;
    std::uint32_t settings;
    std::uint16_t seq;
    bool valid;
} g_fired {};
std::uint16_t g_seq = 0;

// The area we hold: our Sora stands in it and the other player's doesn't yet.
std::uint16_t g_heldGroup = 0xFFFF;
std::uint64_t g_lastAsk = 0;
// The area the other player stands in, by its last ASK.
struct PeerArea {
    Place where;
    std::uint16_t group;
    ULONGLONG ms;
    bool valid;
} g_peerArea {};
bool g_blackOn = false;  // the fade's code is as expected and the input hook is in
std::uint64_t g_blackFrom = 0;  // the frame it went black
bool g_black = false;    // our screen is black and our buttons are blocked: we wait in g_heldGroup
// Where our Sora stood as that wait began (x, y, z, w): his run, glide or jump carried him out of the area, and the wait
// ended before the other player came (TODO 5.57).
alignas(16) float g_blackAt[4] = {};
bool g_blackHeld = false;    // g_blackAt is this wait's
bool g_circleArmed = false;  // Circle was seen up since the wait began: a press now calls it off
bool g_calledOff = false;    // called off: no scene area counts until our Sora has left them all (they may overlap)
std::uint64_t g_inAreaFrame = 0;  // when the game last tested a scene area our Sora stands in
std::uint32_t g_held = 0, g_runs = 0, g_asks = 0;

// ---- mission ends ----
using PFN_Command = void(__fastcall*)(std::uint64_t*);
using PFN_Task = void(__fastcall*)();
PFN_Command g_realEnd[kEndCount] = {};
PFN_Task g_realMissionTask = nullptr;
bool g_endsOn = false;
// Whom the ending's shot films: the fighter who hit the last enemy last (L2588). Each game knew only its own, and ours
// started before its copy of that enemy died, so the two filmed different fighters (TODO 1.487). The host's END says who;
// the actor is looked up as the game makes the shot, never kept.
constexpr std::uintptr_t kLastHitter = 0x2A24DF0;  // u64 actor: set at an enemy's death from its +0xD38
constexpr std::uintptr_t kMakeShot = 0x3FB000;     // (shot, .., ..): +0x10 i32 the object it films
constexpr std::uint8_t kMakeShotBytes[] = {0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
constexpr std::int32_t kFilmsLastHitter = 0x386;
enum : std::uint8_t { kUnknownFighter, kHostPlayer, kFriendPlayer, kAlly };
struct Fighter {
    std::uint8_t who;
    std::uint32_t obj;  // kAlly: its object id
} g_endFighter {};      // of this room's ending, both games; none until it has ended
using PFN_MakeShot = void(__fastcall*)(std::uintptr_t, std::uintptr_t, std::uint8_t);
PFN_MakeShot g_realMakeShot = nullptr;
// The ending to run inside our next mission task (host: the friend's ask; friend: the host's END).
struct EndOrder {
    Place where;
    int slot;
    std::uint32_t arg;
    bool valid;
    std::uint16_t gimmick, gimmickInstance;  // friend: the host's last gimmick (its END's)
    Fighter fighter;                         // friend: whom the host's ending films
} g_endOrder {};
bool g_songTry = false;  // one of Atlantica's songs has played since this room's load
// Friend: our own ending, held while we wait for the host.
struct HeldEnd {
    Place where;
    int slot;
    std::uint32_t arg;
    ULONGLONG since, lastAsk;
    bool valid;
    bool refused;  // the host answered END_NO: not in this fight there
} g_heldEnd {};
// The place whose mission already ended here (later end commands of that mission are left alone on the
// friend: the host's END decided it), and the host's END being repeated.
Place g_endedAt {};
bool g_endedValid = false;
struct SentEnd {
    Place where;
    int slot;
    std::uint32_t arg;
    std::uint16_t seq;
    bool valid;
} g_sentEnd {};
// Friend: the host's last ending seen. A repeat has its number and the host game's run (AvatarLinkPeerRun): a
// restarted host numbers from 1 again, and its first ending was dropped as a repeat (TODO 1.415, F1413).
std::uint16_t g_lastEndSeq = 0;
std::uint32_t g_lastEndRun = 0;  // 0: none, or an earlier run (a real run is never 0: reliable.hpp sends none with 0)
bool g_sawEnd = false;
bool g_endRunCheck = true;       // KH2COOP_END_RUN_CHECK=0: the number alone, as before (the forced failure)
std::uint32_t g_endRepeats = 0;
bool g_runningOrder = false;  // our own call of a held/ordered ending: the wrapper lets it through
// Friend: the place where we left out our own mission failure; our mission lock is kept clear there (F505).
Place g_failDroppedAt {};
bool g_failDropped = false;
std::uint16_t g_failDroppedInstance = 0;  // the host's room instance then
int g_failDroppedLate = 0;                // frames we have heard a host that loaded since
std::uint32_t g_locksUndone = 0;

// ---- accepted events (5.4) ----
using PFN_RunSettings = std::uint64_t(__fastcall*)(std::int32_t settings, std::int32_t arg);
using PFN_InfoBar = void(__fastcall*)(const std::uint8_t*);
PFN_RunSettings g_realRunSettings = nullptr;
PFN_InfoBar g_infoBar = nullptr;
using PFN_GlandingEnd = void(__fastcall*)(std::uintptr_t menu);
using PFN_Proceed = void(__fastcall*)(std::int32_t route);
PFN_GlandingEnd g_realGlandingEnd = nullptr;
PFN_Proceed g_proceed = nullptr;
bool g_eventsOn = false;
struct Wait {
    Place where;
    std::uint32_t settings;
    std::int16_t arg;
    ULONGLONG since;  // ours: when we pressed; theirs: their last WANT
    bool valid;
};
Wait g_mine {}, g_theirs {};
std::uint64_t g_lastWant = 0, g_lastInfo = 0, g_keptInfo = 0;
int g_infoText = -1;  // the line we put in the INFO bar last, -1 once a later one can't count on it
std::uint32_t g_say = 0;  // INFO lines asked for elsewhere, by Info's number (TODO 6.2, 7.1)
// When one of our menus was last open. The INFO bar opened from inside a menu's close crashed the game (two PCs
// 2026-11-16, Port Royal: the bar's new task went into the closing menu's freed task list, exe+0x14F79A, F666), so
// our new texts wait until no menu has been up for half a second.
std::uint64_t g_menuFrame = 0;
bool MenuLately() { return g_frame - g_menuFrame < 30; }
struct Run {
    std::uint32_t settings;
    std::int16_t arg;
    bool valid;
} g_run {};
bool g_runningEvent = false;  // our own call of an accepted event: the hook lets it through
std::uint16_t g_goSeq = 0, g_lastGoSeq = 0;
bool g_sawGo = false;
Wait g_goSent {};
std::uint32_t g_eventHolds = 0, g_eventRuns = 0, g_eventCancels = 0;
// TODO 1.236: how deep we are in a settings call our own choice, menu or talk program made (a script's answer inside
// it is held too), and in our own Sora's command (puppet.cpp, log only); settings calls are logged with them, 60 a room.
int g_ownDepth = 0, g_commandDepth = 0;
std::uint32_t g_callLogs = 0;
Place g_callLogPlace {};
// The RC both players pressed (TODO 1.462). Host: its object by spawn number and room, found again in each tick that
// uses it; never its address.
struct BothPress {
    Wait wait;
    std::uint16_t serial;
    std::uint32_t epoch, part;
    std::uint64_t from;  // the frame to pick it in: the friend's game has bound its own object by then; 0 = not listed yet
    bool valid;
    bool picked;  // the game took it: from here it starts, wherever both are
} g_press {};
Wait g_started {};  // the challenge that runs in this room: its RC does nothing more here
// Our press of such an RC counts while we stay by its object: where that was as we pressed (it stands still until it starts).
constexpr float kPressNear = 500.0f;
float g_pressAt[3] = {};
Wait g_ended {};  // the other player's wait that was called off last: a WANT it overtook on the way isn't a new one
bool WalkedOff() {
    const std::uintptr_t sora = ReadExe<std::uintptr_t>(game::kListHead);
    float at[3] = {};
    if (!sora || !ReadXyz(sora + game::kActorPlace, at)) return false;
    const float dx = at[0] - g_pressAt[0], dz = at[2] - g_pressAt[2];
    return dx * dx + dz * dz > kPressNear * kPressNear;
}

Place Here() {
    std::uintptr_t now = ExeBase() + game::kNow;
    Place p {ReadAt<std::uint8_t>(now), ReadAt<std::uint8_t>(now + 1), {}};
    for (int i = 0; i < 3; ++i) p.programs[i] = ReadAt<std::uint16_t>(now + 4 + 2 * i);
    return p;
}

bool SamePlace(const Place& a, const Place& b) {
    return a.world == b.world && a.room == b.room && std::memcmp(a.programs, b.programs, sizeof(a.programs)) == 0;
}

bool PeerConnected() { return AvatarLinkPeerAgeMs() < kPeerFreshMs; }
// For what runs in both games or in neither: a silence isn't 'gone'. Run alone, a scene's last move is refused once the
// link is back, and that game froze.
// Nor is a friend that waits outside our fight (TODO 1.493): nothing in our room can wait for it.
bool Together() { return (PeerConnected() || LinkWaits()) && !LoadBarrierFriendOutside(); }

std::uintptr_t Desc(std::uintptr_t group) { return ReadAt<std::uintptr_t>(group + kGroupDesc); }
std::uint16_t GroupId(std::uintptr_t group) { return ReadAt<std::uint16_t>(Desc(group) + 2); }
bool IsDoor(std::uintptr_t group) { return ReadAt<std::uint8_t>(Desc(group)) == kTypeDoor; }
std::uint32_t GroupSettings(std::uintptr_t group) {
    return IsDoor(group) ? kDoorSettings : ReadAt<std::uint32_t>(Desc(group) + 0x1C);
}

// The event the area's settings entry plays (its 4-char name as a u32), 0 if none: the same entry
// exe+0x3F60D0 picks (exact id + group, else id with either group negative).
// arg as the game gets it: a script's signal may pass a negative one (any group then); a walk-in area its u16 id.
std::uintptr_t SettingsEntry(std::uint32_t settings, std::int32_t arg) {
    std::uintptr_t table = ExeBase() + kSettings, pick = 0;
    for (int i = 0; i < kSettingsCount; ++i) {
        std::uintptr_t e = table + i * kSettingsSize;
        std::int32_t id = ReadAt<std::int32_t>(e), g = ReadAt<std::int32_t>(e + 4);
        if (id != static_cast<std::int32_t>(settings)) continue;
        if (g == arg) {
            pick = e;
            break;
        }
        if (g < 0 || arg < 0) pick = e;
    }
    return pick;
}

std::uint32_t SettingsEvent(std::uint32_t settings, std::int32_t arg) {
    std::uintptr_t e = SettingsEntry(settings, arg);
    return e ? ReadAt<std::uint32_t>(e + kSettingsEvent) : 0;
}

// The entry moves to another room with no cutscene here first (Port Royal's: the scene plays in the next room).
// story: only a named room with an event program of its own.
// shortcut: another room entered on its default programs is not seen as a scene's (this one is: IsSceneArea), read that
// room's own programs if a run shows such an area.
bool SettingsMoves(std::uint32_t settings, std::int32_t arg, bool story) {
    std::uintptr_t e = SettingsEntry(settings, arg);
    std::int32_t kind = e ? ReadAt<std::int32_t>(e + kMoveKind) : 0;
    return story ? (kind == 1 || kind == 2) && ReadAt<std::uint16_t>(e + kMoveEvt) != 0xFFFF : kind >= 1 && kind <= 4;
}

// Where an entry's move goes: u8 world, room (L1553); 0 for no move or kind 4 (story flags pick it).
std::uintptr_t MoveTarget(std::uintptr_t entry, std::int32_t* kind) {
    *kind = entry ? ReadAt<std::int32_t>(entry + kMoveKind) : 0;
    return *kind == 1 || *kind == 2 ? entry + kMoveTo : *kind == 3 ? ExeBase() + game::kMoveBack : 0;
}

// The entry's move stays in this version of the room (another door, as F689's platform): 1.238's case, not held until
// it's built (your pick 2026-11-18: 'Later, with 1.238'). A move into another version of it (a 'Help wanted!' job,
// Shang's third mission; F1545, F1546) is a room change like any other. The default programs (0xFFFF) count as this
// version.
bool SettingsMovesHere(std::uint32_t settings, std::int32_t arg) {
    std::int32_t kind = 0;
    std::uintptr_t to = MoveTarget(SettingsEntry(settings, arg), &kind);
    Place here = Here();
    if (!to || ReadAt<std::uint8_t>(to) != here.world || ReadAt<std::uint8_t>(to + 1) != here.room) return false;
    bool same = true;
    for (int i = 0; i < 3; ++i) same &= ReadAt<std::uint16_t>(to + kMovePrograms + 2 * i) == here.programs[i];
    return same || ReadAt<std::uint16_t>(to + kMovePrograms + 4) == 0xFFFF;
}

// No scene, and a move that stays in this room.
bool JumpsHere(std::uint32_t settings, std::int32_t arg) {
    return !SettingsEvent(settings, arg) && SettingsMoves(settings, arg, false) && SettingsMovesHere(settings, arg);
}

// Ids exe+0x3AABE0 hands to a shop or a menu before its table (L182): a talk program sends them too (Phil's 70).
bool OpensShopOrMenu(std::uint32_t n) {
    switch (n) {
    case 0x13: case 0x16: case 0x46: case 0x4F: case 0x57: case 0x58: case 0x59: case 0x62: case 0x64: case 0x65:
    case 0x76: case 0x81: case 0x83: case 0x84: case 0x85: case 0x8A:
        return true;
    default:
        return n >= 0x66 && n <= 0x75;
    }
}

// A walk-in area this module handles: type 3 whose settings play a cutscene, here or in the room they move to, or start
// this room again on its default programs (the end of both carpet flights: the host's arrival took the friend along,
// TODO 5.58), or a door whose settings play one here.
bool IsSceneArea(std::uintptr_t group, std::uint32_t* event) {
    std::uintptr_t desc = Desc(group);
    if (!desc) return false;
    bool door = IsDoor(group);
    if (door ? !g_eventsOn : ReadAt<std::uint8_t>(desc) != kTypeEvent) return false;
    const std::uint32_t settings = GroupSettings(group);
    const std::uint16_t id = GroupId(group);
    *event = SettingsEvent(settings, id);
    if (*event != 0) return true;
    if (door) return false;
    std::int32_t kind = 0;
    const bool named = MoveTarget(SettingsEntry(settings, id), &kind) && kind != 3;  // an exit's way back (3) is no scene
    return SettingsMoves(settings, id, true) || (named && SettingsMovesHere(settings, id));
}

void Send(std::uint8_t kind, const Place& where, std::uint16_t group, std::uint32_t settings, std::uint16_t seq) {
    Packet p {kMagic, kVersion, AvatarLinkBuild(), kind, where.world, where.room, 0, {}, group, seq, settings};
    std::memcpy(p.programs, where.programs, sizeof(p.programs));
    std::uintptr_t gimmick = 0;
    if (kind == kEnd) {
        p.fighter = g_endFighter.who;
        p.fighterObj = g_endFighter.obj;
    }
    if (kind == kEnd && g_host && ReadAny(ExeBase() + game::kLastGimmick, &gimmick) && gimmick)
        p.gimmick = WorldSyncNetIdOf(gimmick, &p.gimmickInstance);  // a list lookup by address: nothing is read there
    // One-off events go once over the reliable channel; ASK, END_ASK and WANT are requests repeated until answered.
    if (kind == kFire || kind == kEnd || kind == kGo || kind == kCancel)
        AvatarLinkSendReliable(&p, sizeof(p));
    else
        AvatarLinkSendRaw(&p, sizeof(p));
}

const char* EventName(std::uint32_t event, char (&buf)[5]) {
    if (!event) return "in the next room";
    std::memcpy(buf, &event, 4);
    buf[4] = 0;
    for (char& c : buf)
        if (c && (c < 0x20 || c > 0x7E)) c = '?';
    return buf;
}

// A door with a scene: the game's own check first (open, and our Sora walks into it), its settings call held
// (HookRunSettings) and the door left unused. True = it would have opened.
bool g_tryDoor = false, g_doorTried = false;
bool DoorOpens(std::uintptr_t group, std::uintptr_t box) {
    g_doorTried = false;
    g_tryDoor = true;
    g_realTrigger(group, box);
    g_tryDoor = false;
    if (g_doorTried) *reinterpret_cast<std::uint32_t*>(group + kGroupFlags) &= ~1u;
    return g_doorTried;
}

// The same for both players: the door's settings run at once, also where our Sora stands still in it or left it.
bool RunDoor(std::uintptr_t group) {
    g_realRunSettings(static_cast<std::int32_t>(kDoorSettings), GroupId(group));
    *reinterpret_cast<std::uint32_t*>(group + kGroupFlags) |= 1u;
    return true;
}

// No black screen then: a player who can't see would only be hit there, or lose the mission's time.
bool InFight() { return ReadAt<std::uint32_t>(ExeBase() + game::kBattle) != 0 || SceneSyncMissionRunning(); }

bool __fastcall HookGroupTrigger(std::uintptr_t group, std::uintptr_t box) {
    std::uint32_t event = 0;
    bool scene = false;
    __try {
        scene = g_on && IsSceneArea(group, &event);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        scene = false;
    }
    if (!scene) return g_realTrigger(group, box);
    std::uint16_t id = GroupId(group);
    std::uint32_t settings = GroupSettings(group);
    Place here = Here();
    char name[5];
    bool connected = Together();
    if (PuppetSolo() && FollowRoomChangeStarting()) return false;  // Continue Alone reloads the room: not under its scene
    // Friend: the host's FIRE. Host: the friend's Sora stands in it too (its ASK is fresh): the host's game decides.
    bool allowed = g_allowed.valid && g_allowed.group == id && SamePlace(g_allowed.where, here);
    bool both = g_host && !g_calledOff && g_peerArea.valid && g_peerArea.group == id &&
                SamePlace(g_peerArea.where, here) && GetTickCount64() - g_peerArea.ms < kAreaFreshMs;
    bool door = connected && IsDoor(group);  // no other game connected: the game's own way
    if (door && !allowed && g_heldGroup != id && !DoorOpens(group, box)) return false;
    if (allowed || both || !connected) {
        bool result = door ? RunDoor(group) : g_realTrigger(group, box);
        if ((ReadAt<std::uint32_t>(group + kGroupFlags) & 1) == 0) return result;  // not run: tested again next frame
        g_allowed.valid = g_peerArea.valid = g_calledOff = false;
        g_heldGroup = 0xFFFF;
        if (g_black) {  // the screen stays black: the scene's own fade, or the room load, goes on from it
            g_black = false;
            InputBlockWait(0);
        }
        ++g_runs;
        if (g_host) {
            g_fired = {here, id, settings, ++g_seq, true};
            if (connected) Send(kFire, here, id, settings, g_fired.seq);
        }
        Log("scene sync: walk-in area %u (settings %u, scene %s) runs: %s", id, settings, EventName(event, name),
            !connected ? "no other player connected"
            : g_host   ? "both players stand in it; telling the friend's game to run it too"
                       : "the host's game runs it too");
        return result;
    }
    g_inAreaFrame = g_frame;
    if (g_calledOff) return false;  // called off: nothing until our Sora has left the scene areas
    // One wait per game (your pick 2026-11-22, TODO 1.270): while our player's prompt or RC event waits for the other
    // player, an area isn't held and does nothing; it can run once that wait is over. Two waits at once (the held event
    // and this black screen) froze the friend's game when the host's go came (F809). Nor while an accepted event is
    // about to run (g_run: the go clears our wait a frame before our Sora's tick runs it; bench two_waits 18:59).
    if (g_mine.valid || g_run.valid) {
        static std::uint16_t refused = 0xFFFF;
        if (refused != id) {
            refused = id;
            Log("scene sync: area %u (settings %u, scene %s) not held: our %s settings %u comes first", id, settings,
                EventName(event, name), g_mine.valid ? "wait for" : "accepted", g_mine.valid ? g_mine.settings : g_run.settings);
        }
        return false;
    }
    if (g_heldGroup != id) {
        g_heldGroup = id;
        g_lastAsk = 0;
        ++g_held;
        Log("scene sync: our Sora walked into area %u (settings %u, scene %s) in 0x%02X/0x%02X programs %u/%u/%u: "
            "held until the other player walks in too", id, settings, EventName(event, name), here.world, here.room,
            here.programs[0], here.programs[1], here.programs[2]);
    }
    if (g_lastAsk == 0 || g_frame - g_lastAsk >= kAskEvery) {
        g_lastAsk = g_frame;
        ++g_asks;
        Send(kAsk, here, id, settings, 0);
    }
    if (g_blackOn && !g_black && !InFight() && !LinkLost()) {  // in a fight the area still waits for both to stand in it
        g_black = true;
        g_blackFrom = g_frame;
        g_blackHeld = false;
        g_circleArmed = false;
        // Start too: with no fight on it would open our own full menu, with every other button blocked. The other
        // player's shared pause still opens ours: pause sync's press is added after the block.
        InputBlockWait(0xFFFF);
        reinterpret_cast<PFN_Fade>(ExeBase() + game::kFadeOut)(ExeBase() + game::kScreenFade, kBlackFrames, 0);
        Log("scene sync: our screen goes black and our buttons are blocked while we wait in area %u; Circle calls it "
            "off", id);
    }
    return false;  // not run: the game tests the box again next frame
}

// Our wait on a black screen ends without the area's run. calledOff: by our player, who must leave the area first.
void EndBlack(const char* why, bool calledOff, bool loading) {
    g_black = false;
    InputBlockWait(0);
    // Not in a room load: its own fade-in comes, and the fade is the load's by then.
    if (!loading) reinterpret_cast<PFN_Fade>(ExeBase() + game::kFadeIn)(ExeBase() + game::kScreenFade, kBlackFrames, 0);
    if (calledOff) {
        g_calledOff = true;
        g_heldGroup = 0xFFFF;
        if (PeerConnected()) Send(kAsk, Here(), 0xFFFF, 0, 0);  // our ASK no longer counts
    }
    Log("scene sync: our wait on the black screen is over without the scene: %s", why);
}

bool IsHeldGroup(std::uintptr_t group) {
    std::uintptr_t desc = 0;
    std::uint16_t id = 0;
    return g_heldGroup != 0xFFFF && ReadAny(group + kGroupDesc, &desc) && desc && ReadAny(desc + 2, &id) && id == g_heldGroup;
}

// Our Sora stays where the black screen began; his height is left alone, so a jump still lands. Must exist: our Sora, free to
// move (a script may place him otherwise) and not attached to anything (his place is an offset then).
void StandStill() {
    std::uintptr_t sora = 0;
    std::uint32_t frozen = 0, parent = 0;
    if (!g_blackHeld || !ReadAny(ExeBase() + game::kListHead, &sora) || !sora || !ReadAny(ExeBase() + game::kFrozenGroups, &frozen) ||
        frozen || !ReadAny(sora + game::kActorParent, &parent) || parent)
        return;
    auto* at = reinterpret_cast<float*>(sora + game::kActorPlace);
    at[0] = g_blackAt[0];
    at[2] = g_blackAt[2];
}

// After the game's own check of a group: run an allowed area that our Sora isn't standing in. During our wait on the black
// screen its area is checked against the place where the wait began.
void __fastcall HookGroupCheck(std::uintptr_t group, const float* pos) {
    const bool black = g_black;
    g_realCheck(group, black && g_blackHeld && IsHeldGroup(group) ? g_blackAt : pos);
    if (!black && g_black) {
        std::memcpy(g_blackAt, pos, sizeof(g_blackAt));
        g_blackHeld = true;
        Log("scene sync: our Sora stands still at (%.0f, %.0f, %.0f) and counts as in the area until the wait ends (TODO 5.57)",
            g_blackAt[0], g_blackAt[1], g_blackAt[2]);
    }
    if (!g_allowed.valid) return;
    __try {
        if (GetTickCount64() - g_allowed.since > kAllowMs) {
            Log("scene sync: area %u wasn't run within %llu s; dropped", g_allowed.group,
                static_cast<unsigned long long>(kAllowMs / 1000));
            g_allowed.valid = false;
            return;
        }
        if ((ReadAt<std::uint32_t>(group + kGroupFlags) & 1) != 0 || !Desc(group) || GroupId(group) != g_allowed.group ||
            !SamePlace(g_allowed.where, Here()))
            return;
        std::uint32_t event = 0;
        if (!IsSceneArea(group, &event)) return;
        std::uintptr_t boxes = 0;
        if (!ReadAny(group + kGroupBoxes, &boxes)) {
            g_allowed.valid = false;
            Log("scene sync: exception while running an area for the other player; dropped");
            return;
        }
        HookGroupTrigger(group, boxes);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_allowed.valid = false;
        Log("scene sync: exception while running an area for the other player; dropped");
    }
}

bool MissionRunning() {
    std::uintptr_t mission = ReadAt<std::uintptr_t>(ExeBase() + game::kMission);
    std::uint32_t flags = 0;
    return mission && ReadAny(mission + 4, &flags) && (flags & 0x14) == 0;
}

void RunEnd(int slot, std::uint32_t arg) {
    std::uint64_t args[8] = {arg};
    g_runningOrder = true;
    g_realEnd[slot](args);
    g_runningOrder = false;
}

// Friend: clears the mission lock's bit 0, which our own mission script set for a failure we left out (F505).
void UndoOurLock(const char* when) {
    auto* lock = reinterpret_cast<volatile std::uint32_t*>(ExeBase() + game::kMissionLock);
    if (!(*lock & 1)) return;
    *lock &= ~1u;
    if (g_locksUndone++ < 20) Log("scene sync: our mission lock undone %s (the host's game owns this mission)", when);
}

std::uint32_t AllyId(std::uintptr_t actor) {  // its object id
    std::uintptr_t row = 0;
    std::uint32_t id = 0;
    return ReadAny(actor + game::kObjRow, &row) && ReadAny(row, &id) ? id : 0;
}

// Host, as the fight ends: who hit the last enemy last. With nobody (it died otherwise, or he's gone) the game films our player.
Fighter LastFighter() {
    const std::uintptr_t last = ReadExe<std::uintptr_t>(kLastHitter);
    if (!live::Listed(last) || last == ReadExe<std::uintptr_t>(game::kListHead)) return {kHostPlayer, 0};
    if (last == PuppetCloneActor()) return {kFriendPlayer, 0};
    for (int slot = 0; slot < 2; ++slot)
        if (last == ReadExe<std::uintptr_t>(game::kFriendSlots + 8 * slot)) return {kAlly, AllyId(last)};
    return {};  // someone else: each game films its own, as before
}

// That fighter in this game, 0 = not here.
std::uintptr_t FighterHere(const Fighter& f) {
    if (f.who == (g_host ? kHostPlayer : kFriendPlayer)) return ReadExe<std::uintptr_t>(game::kListHead);
    if (f.who == kHostPlayer || f.who == kFriendPlayer) return PuppetCloneActor();
    if (f.who != kAlly || !f.obj) return 0;
    if (!g_host)
        if (const std::uintptr_t mirrored = WorldSyncMirroredCompanion(f.obj)) return mirrored;
    for (int slot = 0; slot < 2; ++slot) {
        const std::uintptr_t ally = ReadExe<std::uintptr_t>(game::kFriendSlots + 8 * slot);
        if (live::Listed(ally) && AllyId(ally) == f.obj) return ally;
    }
    return 0;
}

// The game makes a mission shot: an ending's films the host's fighter in both games.
void __fastcall HookMakeShot(std::uintptr_t shot, std::uintptr_t place, std::uint8_t flag) {
    std::int32_t films = 0;
    if (g_endFighter.who != kUnknownFighter && CoopActive() && ReadAny(shot + 0x10, &films) && films == kFilmsLastHitter) {
        const std::uintptr_t was = ReadExe<std::uintptr_t>(kLastHitter), who = FighterHere(g_endFighter);
        const bool there = live::Listed(who);
        if (there) *reinterpret_cast<std::uintptr_t*>(ExeBase() + kLastHitter) = who;
        Log("scene sync: the ending's shot films %s%s%s", g_endFighter.who == kHostPlayer ? "the host's player"
            : g_endFighter.who == kFriendPlayer ? "the friend's player" : "an ally",
            there ? "" : ", but it isn't here: our game's own pick stays", there && was != who ? " (ours was another)" : "");
    }
    g_realMakeShot(shot, place, flag);
}

// A mission script's end command (slot 0..2 of kEnds).
void EndCommand(int slot, std::uint64_t* args) {
    if (g_runningOrder || !g_endsOn || !CoopActive()) {  // the table patch stays in place: co-op off = pass through
        g_realEnd[slot](args);
        return;
    }
    std::uint32_t arg = static_cast<std::uint32_t>(args[0]);
    Place here = Here();
    if (g_host) {
        g_endOrder.valid = false;  // the friend's ending waited for our scene; ours came first
        const bool first = !g_sentEnd.valid || !SamePlace(g_sentEnd.where, here);  // this mission's first ending
        if (first) g_endFighter = LastFighter();
        g_realEnd[slot](args);
        if (first) {
            g_sentEnd = {here, slot, arg, ++g_seq, true};
            bool told = Together();  // sent again for 10 s: in a silence the friend's game leaves its own failure out
            static const bool drop = EnvInt("KH2COOP_TEST_DROP_END", 0) != 0;  // test: lost on its way (TODO 1.453)
            if (told && !drop) Send(kEnd, here, static_cast<std::uint16_t>(slot), arg, g_sentEnd.seq);
            Log("scene sync: our mission script ended the fight: %s (argument %u) in 0x%02X/0x%02X programs %u/%u/%u; "
                "%s", kEnds[slot].name, arg, here.world, here.room, here.programs[0], here.programs[1],
                here.programs[2], told ? "telling the friend's game to end it the same way" : "no friend connected");
        }
        return;
    }
    // Not our failure in a silence: it left us alone at a Game Over whose choice is the host's, for good.
    if (!PeerConnected() && !(slot == kFailedSlot && LinkWaits() && MissionSyncHostOwnsHere())) {
        Log("scene sync: our mission script ended the fight: %s (argument %u); no host connected", kEnds[slot].name, arg);
        g_realEnd[slot](args);
        return;
    }
    if (g_endedValid && SamePlace(g_endedAt, here)) {
        Log("scene sync: our mission script asked for %s (argument %u) after the host's ending: left out",
            kEnds[slot].name, arg);
        return;
    }
    if (FollowOwesReload()) {
        // At 0 HP (a real death: the host was loading, so no knock-out) follow never loads, and we lay there for good. Our own
        // Game Over runs: it takes the host's pick, or our player's when there is none (TODO 1.469).
        const bool dead = slot == kFailedSlot && ReadExe<std::uint32_t>(game::kSoraSlot) == 0;
        Log("scene sync: our mission script asked for %s (argument %u) in a try the host has started over: %s", kEnds[slot].name,
            arg, dead ? "our Sora is at 0 HP, so our own Game Over runs (TODO 1.469)" : "left out (TODO 5.28)");
        if (dead) {
            g_endedAt = here;  // the mission ends here: an END the host sends for its new try must not run on it
            g_endedValid = true;
            g_realEnd[slot](args);
        }
        return;
    }
    if (slot == kFailedSlot) {
        static std::uint64_t lastLog = 0;
        if (MissionSyncHostOwnsHere()) {
            if (!g_failDropped) g_failDroppedInstance = WorldSyncHostInstance(), g_failDroppedLate = 0;
            g_failDroppedAt = here;
            g_failDropped = true;
            UndoOurLock("at our left-out failure");
            if (lastLog == 0 || g_frame - lastLog > 120) {
                lastLog = g_frame;
                Log("scene sync: our mission script failed the mission in 0x%02X/0x%02X programs %u/%u/%u while the "
                    "host's game owns it: left out (the host's failure decides)", here.world, here.room, here.programs[0],
                    here.programs[1], here.programs[2]);
            }
            return;
        }
        Log("scene sync: our mission script failed the mission; no host mission here: it runs");
        g_realEnd[slot](args);
        return;
    }
    if (!g_heldEnd.valid) {
        g_heldEnd = {here, slot, arg, GetTickCount64(), 0, true, false};
        Log("scene sync: our mission script ended the fight: %s (argument %u) in 0x%02X/0x%02X programs %u/%u/%u: held, "
            "mission scripts paused; asking the host's game to end it for both", kEnds[slot].name, arg, here.world,
            here.room, here.programs[0], here.programs[1], here.programs[2]);
    }
}

void __fastcall EndCommand0(std::uint64_t* args) { EndCommand(0, args); }
void __fastcall EndCommand1(std::uint64_t* args) { EndCommand(1, args); }
void __fastcall EndCommand2(std::uint64_t* args) { EndCommand(2, args); }
void __fastcall EndCommand3(std::uint64_t* args) { EndCommand(3, args); }
constexpr PFN_Command kEndWrappers[kEndCount] = {EndCommand0, EndCommand1, EndCommand2, EndCommand3};

// Friend, just before the host's ending runs here: the host's last gimmick as ours, so the ending's pan films the same
// object (TODO 1.307: our bound copies never send their signal, so ours stayed 0, F959). Looked up now, in this frame:
// our live copy, or the one killed with the host's and not yet freed (the same object). None: ours stays as it was.
void SetLastGimmick(const EndOrder& order) {
    if (!order.gimmick) return;
    std::uintptr_t ours = WorldSyncBoundActor(order.gimmick, order.gimmickInstance);
    if (!ours) ours = WorldSyncDyingActor(order.gimmick, order.gimmickInstance);
    if (!ours) {
        Log("scene sync: the host's last gimmick (host#%u) has no copy here: the ending's pan films our own",
            order.gimmick);
        return;
    }
    *reinterpret_cast<std::uintptr_t*>(ExeBase() + game::kLastGimmick) = ours;
    Log("scene sync: our last gimmick is now our copy of the host's #%u, for the ending's pan", order.gimmick);
}

// The mission task: runs an ordered ending first; on the friend, pauses the mission while ours is held.
void __fastcall HookMissionTask() {
    __try {
        Place here = Here();
        // Not before a song's scene is gone: the ending's own scene started over it crashed the host (L1992), and it still
        // stands some frames after its last note. Any other scene may end in a room load, which would drop a waiting order
        // and with it the mission's end (review 2026-12-24).
        if (ReadExe<std::uint8_t>(game::kSongFlag)) g_songTry = true;
        const bool song = g_songTry && ReadExe<std::uintptr_t>(game::kCurrentEvent) != 0;
        if (g_endOrder.valid && !song) {
            EndOrder order = g_endOrder;
            g_endOrder.valid = false;
            if (SamePlace(order.where, here)) {
                if (!g_host) SetLastGimmick(order);
                g_endFighter = g_host ? LastFighter() : order.fighter;
                RunEnd(order.slot, order.arg);
                if (g_host) {
                    g_sentEnd = {here, order.slot, order.arg, ++g_seq, true};
                    Send(kEnd, here, static_cast<std::uint16_t>(order.slot), order.arg, g_sentEnd.seq);
                    Log("scene sync: ended the fight for the friend: %s (argument %u); telling the friend's game",
                        kEnds[order.slot].name, order.arg);
                } else {
                    bool ours = g_heldEnd.valid;
                    g_heldEnd.valid = false;
                    g_endedAt = here;
                    g_endedValid = true;
                    Log("scene sync: ended the fight as the host's game did: %s (argument %u)%s", kEnds[order.slot].name,
                        order.arg, ours ? "; our held ending dropped" : "");
                }
            }
        }
        if (!g_host && g_heldEnd.valid) {
            ULONGLONG now = GetTickCount64();
            if (!SamePlace(g_heldEnd.where, here) || FollowOwesReload()) {
                g_heldEnd.valid = false;
            } else if (g_heldEnd.refused || !PeerConnected() ||
                       (!g_songTry && !g_endOrder.valid && now - g_heldEnd.since > kEndCapMs)) {
                HeldEnd held = g_heldEnd;
                g_heldEnd.valid = g_endOrder.valid = false;  // an order waiting for a song would end it a second time
                g_endedAt = here;
                g_endedValid = true;
                Log("scene sync: %s: our own ending runs (%s, argument %u, after %llu ms)",
                    held.refused ? "the host's game isn't in this fight" : !PeerConnected() ? "no word from the host's game"
                                                                                           : "no answer from the host's game",
                    kEnds[held.slot].name, held.arg, static_cast<unsigned long long>(now - held.since));
                RunEnd(held.slot, held.arg);
            } else {
                if (now - g_heldEnd.lastAsk >= 250) {
                    g_heldEnd.lastAsk = now;
                    Send(kEndAsk, g_heldEnd.where, static_cast<std::uint16_t>(g_heldEnd.slot), g_heldEnd.arg, 0);
                }
                return;  // mission paused while we wait
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_endOrder.valid = g_heldEnd.valid = false;
        g_runningOrder = false;
        Log("scene sync: exception in the mission task; ending orders dropped");
    }
    g_realMissionTask();
}

bool PatchEndCommands() {
    auto* table = reinterpret_cast<std::uintptr_t*>(ExeBase() + kMissionCommands);
    for (const EndSlot& e : kEnds)
        if (table[e.index * 2] != ExeBase() + e.expected) {
            Log("scene sync: mission command #%d isn't the expected one (different game build?); fight endings not "
                "shared", e.index);
            return false;
        }
    for (int i = 0; i < kEndCount; ++i) {
        std::uintptr_t* slot = &table[kEnds[i].index * 2];
        g_realEnd[i] = reinterpret_cast<PFN_Command>(*slot);
        DWORD old;
        if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) return false;
        *slot = reinterpret_cast<std::uintptr_t>(kEndWrappers[i]);
        VirtualProtect(slot, sizeof(*slot), old, &old);
    }
    return true;
}

// ---- accepted events (5.4) ----
std::uint32_t RcOf(const Wait& w) { return (w.settings & (kRouteFlag | kRcFlag)) == kRcFlag ? w.settings & ~kRcFlag : 0; }

// Which Info text a wait shows: ours, or the other player's.
int WaitText(const Wait& w, bool mine) {
    if (!(w.settings & kRouteFlag)) return mine ? 0 : 1;
    return mine ? 3 : g_host ? 4 : 5;
}

// The bar's task goes into the current HUD layer's task list. A menu's layer stays current until a frame after the menu
// closed, its list freed by then (F666, F1550), and a bar opened under an open menu would go with that list.
bool HudTakesBar() {
    std::uintptr_t layer = 0, list = 0, vtable = 0;
    return ReadAny(ExeBase() + game::kHudSystem, &layer) && layer != ExeBase() + game::kHudMenuLayer &&
           ReadAny(layer, &list) && ReadAny(list, &vtable) && vtable != 0xEFACCAFEEFACCAFEull;
}

void Info(int which) {
    static const char* const kText[] = {"Waiting for the other player to accept.",
                                        "The other player waits to start an event.", "The event was called off.",
                                        "Waiting for the other player to start Gummi Ship mission",
                                        "The Client wants to start a Gummi Ship mission",
                                        "The Host wants to start a Gummi Ship mission",
                                        "The Client is still in the Gummi menu",
                                        "Waiting for the other player here. Circle: step back.",
                                        "Settings differ between the two PCs.", "The other player joined.",
                                        "The other player is back.", "Restart the game to join as the Client.",
                                        "Waiting for the other player here.",
                                        "No join code in kh2coop.ini.",
                                        "Someone tried to join with another join code.",
                                        "The other PC has a different mod version.",
                                        "The Host is in a fight. You will join once it is over.",
                                        "Both games are the Host. Restart this one and use Join Game.",
                                        "The other game hosts too: it must restart and use Join Game.",
                                        "Both PCs have the same role. Set the Host's IP on one PC only.",
                                        "Both games are the Client. Set the Steam ID on one PC only."};
    static std::uint8_t text[sizeof(kText) / sizeof(kText[0])][64];
    g_lastInfo = g_frame;
    if (!g_infoBar || ReadAt<std::uint8_t>(ExeBase() + game::kInField) == 0) return;
    if (!HudTakesBar()) {  // KeepInfo asks again in 30 frames
        g_infoText = -1;
        return;
    }
    LinkMenuEncode(kText[which], text[which], sizeof(text[which]));
    g_infoBar(text[which]);
    g_infoText = which;
}

// Keeps the bar up; shown again only if it closed (something else used it). Its frames left are the pause before the
// text scrolls out (L222): text that fits stays put, topped up. Longer text scrolls so it can be read (you, 2026-11-08)
// and starts over just before the game would close the bar.
void KeepInfo(int which) {
    // A new wait: what the bar shows can be the game's own text (a mission's first line), so ours goes up once.
    if (g_frame - g_keptInfo > 30 && g_frame - g_lastInfo > 30) g_infoText = -1;
    g_keptInfo = g_frame;
    if (g_infoText != which) {
        if (g_frame - g_lastInfo >= 30) Info(which);
        return;
    }
    static float start = 0.0f;
    static bool logged[17] = {};
    __try {
        std::uintptr_t bar = ReadAt<std::uintptr_t>(ExeBase() + kInfoBarObj);
        auto* left = bar ? reinterpret_cast<volatile float*>(bar + kInfoLeft) : nullptr;
        auto* x = bar ? reinterpret_cast<volatile float*>(bar + kInfoTextX) : nullptr;
        float end = bar ? static_cast<float>(ReadAt<std::int32_t>(bar + kInfoTextEnd)) : 0.0f;
        if (left && *left > 0.0f) {
            std::int16_t clip = ReadAt<std::int16_t>(bar + kInfoClipRight);  // 0 until the bar has opened
            bool fits = *x + (*x - end) <= clip;
            start = *x;
            if (fits && *left < kInfoFull - 60.0f) *left = kInfoFull;
            if (clip > 0 && !logged[which]) {
                logged[which] = true;
                Log("scene sync: INFO text %d: x %.1f, ends at %.1f, clip right %d: %s", which, start, end, clip,
                    fits ? "fits" : "too long, it scrolls");
            }
        } else if (left && *x >= end) {  // scrolling
            if (*x <= end + 1.0f) {
                *x = start;
                *left = kInfoFull;
            }
        } else if (g_frame - g_lastInfo >= 30) {
            Info(which);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void CloseInfo() {
    __try {
        std::uintptr_t bar = ReadAt<std::uintptr_t>(ExeBase() + kInfoBarObj);
        auto* left = bar ? reinterpret_cast<volatile float*>(bar + kInfoLeft) : nullptr;
        if (left && *left > 0.0f) {
            *left = 0.0f;  // its text would still scroll out first, several seconds of it
            *reinterpret_cast<volatile float*>(bar + kInfoTextX) = static_cast<float>(ReadAt<std::int32_t>(bar + kInfoTextEnd));
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void SendWait(std::uint8_t kind, const Wait& w, std::uint16_t seq) {
    Send(kind, w.where, static_cast<std::uint16_t>(w.arg), w.settings, seq);
}

bool SameEvent(const Wait& a, const Wait& b) {
    return a.settings == b.settings && a.arg == b.arg && SamePlace(a.where, b.where);
}

// Picks each player makes for their own Sora (DECISIONS 'Twilight Town's two weapon picks', TODO 1.410): any of a row's
// sibling settings agrees with any other, and each game plays its own. Keyed by world, room and evt program.
struct OwnPick {
    std::uint8_t world, room;
    std::uint16_t evt;
    std::uint32_t first, last;
};
constexpr OwnPick kOwnPicks[] = {
    {0x02, 0x04, 76, 9, 11},  // the Struggle weapons (L2380): matching picks would give both the host's stat bonus
    {0x02, 0x20, 1, 9, 11},   // the Dream Weapons (F1361): matching picks would give both the host's ability path
};

const OwnPick* OwnPickOf(const Wait& w) {
    for (const OwnPick& r : kOwnPicks)
        if (w.where.world == r.world && w.where.room == r.room && w.where.programs[2] == r.evt &&
            w.settings >= r.first && w.settings <= r.last)
            return &r;
    return nullptr;
}

// Both players accepted this event: the same one, or two picks of one kOwnPicks row.
bool Agree(const Wait& a, const Wait& b) {
    if (SameEvent(a, b)) return true;
    const OwnPick* r = OwnPickOf(a);
    return r && r == OwnPickOf(b) && a.arg == b.arg && SamePlace(a.where, b.where);
}

void CancelMine(const char* why, bool show) {
    if (!g_mine.valid) return;
    g_mine.valid = false;
    ++g_eventCancels;
    if (PeerConnected()) SendWait(kCancel, g_mine, 0);
    // Not on a room change: the bar is rebuilt as the load starts (the friend crashed at exe+0x16AA77, bench 20:39:16).
    if (show) Info(2);
    Log("scene sync: our wait for settings %u ended without the event: %s", g_mine.settings, why);
}

// Our player accepted an event: true = held (the caller doesn't run it).
// hereToo: also one that only loads this same room in another version (the beam to Simulated Twilight Town, 02/15's RC 295:
// the door lock is for other rooms, so the friend's game went alone; issue 12, TODO 5.65).
bool HoldEvent(std::uint32_t settings, std::int16_t arg, const char* how, bool movesToo, bool inMenuClose = false,
               bool hereToo = false) {
    if (!g_eventsOn || g_runningEvent) return false;
    std::uint32_t event = 0;
    __try {
        event = SettingsEvent(settings, arg);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        event = 0;
    }
    char name[5];
    bool moves = false, here = false;
    __try {
        moves = (movesToo || hereToo) && !event && SettingsMoves(settings, arg, false);
        here = moves && SettingsMovesHere(settings, arg);
        if (hereToo && !movesToo) moves = here;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (here && !hereToo) {
        Log("scene sync: our %s's settings %u jumps within this room: runs here only until 1.238", how, settings);
        return false;
    }
    if (!event && !moves) return false;  // no cutscene and no move to another room: not ours to share
    if (!Together() || ReadAt<std::uint32_t>(ExeBase() + game::kBattle) != 0) {
        Log("scene sync: our %s runs settings %u (scene %s) here only: %s", how, settings, EventName(event, name),
            Together() ? "a fight is on" : "no other player connected");
        return false;
    }
    if (g_heldGroup != 0xFFFF) {  // one wait per game (TODO 1.270): our area waits already; this press does nothing
        Log("scene sync: our %s's settings %u (scene %s) not held: our wait in area %u comes first", how, settings,
            EventName(event, name), g_heldGroup);
        return true;
    }
    Wait w {Here(), settings, arg, GetTickCount64(), true};
    if (g_mine.valid && SameEvent(g_mine, w)) return true;  // pressed again while waiting: nothing new
    // shortcut: one action with two such calls (a talk program's two op 3s) keeps only the second, in both games;
    // queue the first if a log shows 'replaced in the same frame'.
    if (g_mine.valid)  // the other player stops matching it
        CancelMine(g_lastWant == g_frame ? "replaced in the same frame" : "another event of ours replaced it", false);
    g_mine = w;
    g_lastWant = g_frame;
    ++g_eventHolds;
    SendWait(kWant, g_mine, 0);
    bool theyWait = g_theirs.valid && Agree(g_theirs, g_mine);
    if (theyWait) {
    } else if (inMenuClose) {
        g_lastInfo = g_frame;  // KeepInfo shows it 30 frames on, once the menu is gone for good (F666)
        g_infoText = -1;
    } else {
        Info(0);
    }
    Log("scene sync: our %s would start settings %u (scene %s) in 0x%02X/0x%02X programs %u/%u/%u: held, %s", how,
        settings, EventName(event, name), w.where.world, w.where.room, w.where.programs[0], w.where.programs[1],
        w.where.programs[2], theyWait ? "the other player accepted it already" : "waiting for the other player");
    return true;
}

// Our wait begins, told to the other game and our player; true = the other player waits for the same already.
bool StartWait(const Wait& w) {
    g_mine = w;
    g_lastWant = g_frame;
    ++g_eventHolds;
    SendWait(kWant, g_mine, 0);
    const bool theyWait = g_theirs.valid && SameEvent(g_theirs, g_mine);
    if (!theyWait) Info(WaitText(w, true));
    return theyWait;
}

// Our player picked Proceed at a key door: true = held.
bool HoldProceed(std::int32_t route) {
    if (!Together()) return false;
    if (GummiMenuPartnerThere(route)) {
        Log("scene sync: our Proceed through Gummi route %d: the other player is in that Gummi menu: straight in", route);
        return false;
    }
    Wait w {Here(), kRouteFlag | static_cast<std::uint32_t>(route), 0, GetTickCount64(), true};
    if (g_mine.valid && SameEvent(g_mine, w)) return true;  // picked again while waiting: nothing new
    const bool theyWait = StartWait(w);
    Log("scene sync: our Proceed through Gummi route %d: held, %s", route,
        theyWait ? "the other player picked it already" : "waiting for the other player");
    return true;
}

void __fastcall HookGlandingEnd(std::uintptr_t menu) {
    if (ReadAt<std::int32_t>(menu + kGlandingChoice) == 1 && HoldProceed(ReadAt<std::int32_t>(menu + kGlandingRoute) - 1))
        *reinterpret_cast<std::int32_t*>(menu + kGlandingChoice) = 0;  // it ends as a cancel: back on the map, free to move
    g_realGlandingEnd(menu);
}

// TODO 1.236 step 1: who calls exe+0x3AABE0, and how deep in our own player's doing (the plan's 'own' rule, L1546).
void LogSettingsCall(std::int32_t settings, std::int32_t arg, bool direct) {
    std::uint32_t event = SettingsEvent(static_cast<std::uint32_t>(settings), arg);
    bool moves = SettingsMoves(static_cast<std::uint32_t>(settings), arg, false);
    // Not the plain ones (signal 31 comes with every command, F694): they'd fill the room's 60 lines.
    if (!event && !moves && !direct && !g_ownDepth && !g_commandDepth) return;
    Place here = Here();
    if (!SamePlace(here, g_callLogPlace)) g_callLogPlace = here, g_callLogs = 0;
    if (g_callLogs >= 60) return;
    ++g_callLogs;
    std::uintptr_t talker = 0, sora = 0;
    std::uint32_t frozen = 0;
    ReadAny(ExeBase() + kTalkActor, &talker);
    ReadAny(ExeBase() + game::kListHead, &sora);
    ReadAny(ExeBase() + game::kFrozenGroups, &frozen);
    std::int32_t kind = 0;
    std::uintptr_t to =
        MoveTarget(SettingsEntry(static_cast<std::uint32_t>(settings), arg), &kind);
    char name[5], chain[200];
    CallerChain(chain, sizeof(chain), 2);  // its first frame is the caller: '?' = our DLL (the scripts' trap wrapper)
    Log("scene sync: settings call %d (arg %d) in 0x%02X/0x%02X, own depth %d, in our command %d, the talk task's actor "
        "%s, frozen 0x%X: scene %s, move kind %d to %02X/%02X; %s",
        settings, arg, here.world, here.room, g_ownDepth, g_commandDepth,
        !talker ? "none" : talker == sora ? "our Sora" : "another", frozen, event ? EventName(event, name) : "none", kind,
        to ? ReadAt<std::uint8_t>(to) : 0xFF, to ? ReadAt<std::uint8_t>(to + 1) : 0xFF, chain);
}

// TODO 1.236: a call our own Talk / Examine makes (F696), or one the scripts send back from inside one of our own
// calls (F693, a puzzle's scene): held as a dialogue choice is. The bar comes 30 frames on (we're inside a talk task
// or a script call, F666). kAlone: it runs here only, and so does what the scripts send back from inside it: a shop
// or menu id, an arg our wait can't carry, a jump within this room (1.238's), or a script took the player's control
// already (held, a dropped wait would leave them frozen).
enum Own { kPass, kHeld, kAlone };
Own HoldOwnSignal(std::int32_t settings, std::int32_t arg, const char* how) {
    std::uint32_t n = static_cast<std::uint32_t>(settings), frozen = 0;
    if (OpensShopOrMenu(n)) return kAlone;
    // shortcut: an int32 arg runs here only; widen the wait's group if a log shows one.
    if (arg < -32768 || arg > 32767) {
        Log("scene sync: our %s's settings %u has arg %d, more than our wait carries: runs here only", how, n, arg);
        return kAlone;
    }
    if (JumpsHere(n, arg)) {
        Log("scene sync: our %s's settings %u jumps within this room: runs here only until 1.238", how, n);
        return kAlone;
    }
    if ((SettingsEvent(n, arg) || SettingsMoves(n, arg, false)) &&
        ReadAny(ExeBase() + game::kFrozenGroups, &frozen) && (frozen & 2)) {
        Log("scene sync: our %s's settings %u comes after a script took control (frozen 0x%X): runs here only", how, n,
            frozen);
        return kAlone;
    }
    return HoldEvent(n, static_cast<std::int16_t>(arg), how, true, true) ? kHeld : kPass;
}

// shortcut: the talk task's actor is never cleared (F695), so a talk program no talk task started (callers
// exe+0x38ED36, 0x38FB09, 0x38EF1E) counts as ours after our last Examine in the room; also ask for the task's frame
// (exe+0x400E5E / 0x4011A4) in the chain if a log shows exe+0x3EC2AF with no Talk / Examine press before it.
bool TalkIsOurs() {
    std::uintptr_t talker = 0, sora = 0;
    return ReadAny(ExeBase() + kTalkActor, &talker) && ReadAny(ExeBase() + game::kListHead, &sora) && sora && talker == sora;
}

std::uint64_t __fastcall HookRunSettings(std::int32_t settings, std::int32_t arg) {
    std::uintptr_t ret = reinterpret_cast<std::uintptr_t>(_ReturnAddress()), from = ret - ExeBase();
    if (g_tryDoor && from == kDoorReturn) {  // DoorOpens only asks
        g_doorTried = true;
        return 1;  // done: no plain move either
    }
    MissionSyncSignal(settings, from);  // signal 17: a medal pickup (TODO 1.292)
    if (MissionSyncEndSignal(settings, arg)) return 0;  // a challenge ends with the host's game (TODO 1.462)
    bool choice = from == kChoiceReturn, menu = from == kMenuCloseReturn;
    bool talk = from == kTalkSignalReturn && TalkIsOurs();  // the talk task's actor isn't cleared after (F695)
    LogSettingsCall(settings, arg, choice || menu || from == kTalkSignalReturn);
    if (!g_runningEvent) {
        if ((choice || menu) && HoldEvent(static_cast<std::uint32_t>(settings), static_cast<std::int16_t>(arg),
                                          choice ? "dialogue choice" : "menu choice", true, menu))
            return 1;
        if ((choice || menu) && JumpsHere(static_cast<std::uint32_t>(settings), arg))
            choice = menu = false;  // it runs here only (HoldEvent said so), and its scripts' answers too
        if (talk || g_ownDepth > 0) {
            Own own = HoldOwnSignal(settings, arg, talk ? "Talk / Examine" : "script's answer");
            if (own == kHeld) return 1;
            if (own == kAlone) talk = false;  // what the scripts send back from inside it runs here only too
        }
    }
    if (!choice && !menu && !talk) return g_realRunSettings(settings, arg);  // a tail call: chains keep the caller
    ++g_ownDepth;  // the signals the scripts send from inside it count as this player's doing too (TODO 1.236)
    std::uint64_t r = g_realRunSettings(settings, arg);
    --g_ownDepth;
    return r;
}

void EventsFrame() {
    bool loading = ReadAt<std::uint8_t>(ExeBase() + game::kInField) == 0;
    if (g_mine.valid) {
        if (loading || !SamePlace(g_mine.where, Here()))
            CancelMine("we left the room", false);
        else if (ReadAt<std::uint32_t>(ExeBase() + game::kBattle) != 0 && !RcOf(g_mine))
            CancelMine("a fight started", true);
        else if (!Together() || LinkLost())
            CancelMine("the other game went quiet", true);
        else if (RcOf(g_mine) && WalkedOff())
            CancelMine("we walked away from it", true);
        else if (g_frame - g_lastWant >= kWantEvery) {
            g_lastWant = g_frame;
            SendWait(kWant, g_mine, 0);
        }
    }
    if (g_theirs.valid && (loading || GetTickCount64() - g_theirs.since > kWantStaleMs)) {
        g_theirs.valid = false;
        Log("scene sync: the other player's wait for settings %u is over (no word from it)", g_theirs.settings);
    }
    if (g_host && g_mine.valid && g_theirs.valid && RcOf(g_mine) && Agree(g_mine, g_theirs)) {
        g_press.wait = g_mine;  // the rest of g_press is our own press's
        g_press.from = 0;
        g_press.valid = true;
        g_mine.valid = g_theirs.valid = false;
        Log("scene sync: both players pressed RC %u: our Sora uses it for both", RcOf(g_press.wait));
    }
    if (g_host && g_mine.valid && g_theirs.valid && Agree(g_mine, g_theirs)) {
        g_goSent = g_mine;
        ++g_goSeq;
        SendWait(kGo, g_goSent, g_goSeq);
        g_run = {g_mine.settings, g_mine.arg, true};
        g_mine.valid = g_theirs.valid = false;
        if (g_goSent.settings != g_theirs.settings)
            Log("scene sync: both players picked (ours settings %u, theirs %u): each game runs its own pick",
                g_goSent.settings, g_theirs.settings);
        else
            Log("scene sync: both players accepted settings %u: it runs in both games", g_goSent.settings);
    }
    if (loading) g_run.valid = g_press.valid = g_started.valid = false;
    // A Proceed runs from here: the map's player has no Sora tick. Not while a World menu is open: the game's own
    // Proceed only comes from that menu's end.
    if (g_run.valid && (g_run.settings & kRouteFlag) && !ReadAt<std::uintptr_t>(ExeBase() + kGlandingOpen)) {
        std::int32_t route = static_cast<std::int32_t>(g_run.settings & ~kRouteFlag);
        g_run.valid = false;
        CloseInfo();
        ++g_eventRuns;
        g_proceed(route);
        Log("scene sync: Gummi route %d proceeds for both players", route);
    }
    // Both accepted: nothing to wait for, the host's GO is on its way.
    int info = g_mine.valid && g_theirs.valid && Agree(g_mine, g_theirs) ? -1
               : g_mine.valid ? WaitText(g_mine, true)
                            : g_theirs.valid && SamePlace(g_theirs.where, Here()) ? WaitText(g_theirs, false) : -1;
    if (info >= 0 && !loading) KeepInfo(info);
}

void OnEventPacket(std::uint8_t kind, const Place& where, const Packet& p) {
    Wait w {where, p.settings, static_cast<std::int16_t>(p.group), GetTickCount64(), true};
    if (kind == kWant) {
        if (g_ended.valid && SameEvent(g_ended, w) && w.since - g_ended.since < 300) return;
        if (g_host && RcOf(w) && (g_press.valid ? SameEvent(g_press.wait, w) : g_started.valid && SameEvent(g_started, w))) {
            if (!g_press.valid) SendWait(kGo, g_goSent, g_goSeq);  // it runs: its GO was lost, or this WANT crossed it
            return;
        }
        bool fresh = !g_theirs.valid || !SameEvent(g_theirs, w);
        g_theirs = w;
        // Our GO for it was lost in a silence and the friend picked again: once more, under its number (a friend that took it
        // drops this one). The two weapon picks change the friend's own save (TODO 1.457).
        if (g_host && g_goSent.valid && !g_mine.valid && !g_run.valid && Agree(g_goSent, w) && SamePlace(g_goSent.where, Here()))
            SendWait(kGo, g_goSent, g_goSeq);
        if (!fresh) return;
        bool here = SamePlace(where, Here());
        Log("scene sync: the other player accepted settings %u in 0x%02X/0x%02X programs %u/%u/%u%s", p.settings,
            where.world, where.room, where.programs[0], where.programs[1], where.programs[2],
            here ? "" : " (not where we are)");
        if (here && !(g_mine.valid && Agree(g_mine, w))) Info(WaitText(w, false));
    } else if (kind == kCancel) {
        g_ended = w;
        if (g_press.valid && !g_press.picked && SameEvent(g_press.wait, w)) {  // both had pressed, the RC hadn't started yet
            g_press.valid = false;
            Info(2);
            Log("scene sync: RC %u not used for both: the other player called it off", RcOf(w));
        }
        if (g_theirs.valid && SameEvent(g_theirs, w)) {
            g_theirs.valid = false;
            Log("scene sync: the other player's wait for settings %u ended", p.settings);
        }
    } else if (kind == kGo && !g_host) {
        // Seen already, unless we wait for that same challenge: our room was loaded again since (TODO 1.462).
        if (g_sawGo && p.seq == g_lastGoSeq && !(RcOf(w) && g_mine.valid && SameEvent(g_mine, w))) return;
        g_sawGo = true;
        g_lastGoSeq = p.seq;
        const Wait mine = g_mine;
        g_mine.valid = g_theirs.valid = false;
        if (!SamePlace(where, Here())) {
            Log("scene sync: the host's game runs settings %u in 0x%02X/0x%02X; we're elsewhere: not run here",
                p.settings, where.world, where.room);
            return;
        }
        if (mine.valid && OwnPickOf(mine) && Agree(mine, w)) {  // each player's own pick (TODO 1.410)
            g_run = {mine.settings, mine.arg, true};
            Log("scene sync: the host's game runs its pick, settings %u: running our own pick, settings %u, here",
                p.settings, mine.settings);
            return;
        }
        if (OwnPickOf(w))  // our pick was gone when the go came: the host's, as before 1.410
            Log("scene sync: the host's pick, settings %u, comes with no pick of ours held: the host's runs here",
                p.settings);
        g_run = {p.settings, static_cast<std::int16_t>(p.group), true};
        Log("scene sync: the host's game runs settings %u: running it here too", p.settings);
    }
}

}  // namespace

bool SceneSyncMissionRunning() { return MissionRunning(); }

bool SceneSyncHasJump(std::int32_t id) {
    for (int i = 0; i < kSettingsCount; ++i) {
        std::int32_t entry = 0, group = 0;
        std::uintptr_t e = ExeBase() + kSettings + i * kSettingsSize;
        if (ReadAny(e, &entry) && ReadAny(e + 4, &group) && entry == id && group == -1) return true;
    }
    return false;
}

bool SceneSyncRoomGives(std::uint32_t row) {
    for (int i = 0; i < kSettingsCount; ++i) {
        const std::uintptr_t e = ExeBase() + kSettings + i * kSettingsSize;
        std::int32_t id = -1, count = 0;
        std::uintptr_t rows = 0;
        if (!ReadAny(e, &id) || id < 0 || !ReadAny(e + kSettingsGives, &count) || !ReadAny(e + kSettingsRows, &rows) || !rows)
            continue;
        for (std::int32_t n = 0; n < count && n < 64; ++n)
            if (std::uint32_t r = 0; ReadAny(rows + 4 * static_cast<std::uintptr_t>(n), &r) && r == row) return true;
    }
    return false;
}

// shortcut: an RC whose entry only moves to another room passes (your pick 2026-11-18: door-like RCs stay the host's),
// and so does what a room script sends back to an RC; revisit if a two-PC run shows one moving one game only.
bool SceneSyncHoldEventRc(std::uint32_t settings) { return HoldEvent(settings, 0, "RC", false, false, true); }

bool SceneSyncHoldStartRc(std::uint32_t cmd, std::uintptr_t info) {
    std::uint32_t handle = 0, part = 0;
    if (!g_eventsOn || !ReadAny(info, &handle) || !ReadAny(info + 4, &part)) return false;
    const std::uintptr_t on = DecodeHandle(handle);
    if (!ReactionSyncStartsForBoth(on, cmd)) return false;
    const Wait w {Here(), kRcFlag | cmd, 0, GetTickCount64(), true};
    // It runs already, for both; or both pressed it: our Sora, or its signal here, is about to run.
    if ((g_started.valid && SameEvent(g_started, w)) || (g_press.valid && SameEvent(g_press.wait, w)) ||
        (g_run.valid && g_run.settings == w.settings))
        return true;
    if (!Together()) return false;  // alone: as in the game
    if (g_mine.valid && SameEvent(g_mine, w)) return true;  // pressed again while waiting: nothing new
    if (g_heldGroup != 0xFFFF) return true;                 // one wait per game (TODO 1.270)
    if (g_host) {
        const std::uint16_t serial = WorldSyncSpawnSerial(on);
        if (!serial) {
            Log("scene sync: our RC %u runs here only: its object has no spawn number to find it again by", cmd);
            return false;
        }
        g_press = {w, serial, WorldSyncEpoch(), part, 0, false};
    }
    if (!ReadXyz(on + game::kActorPlace, g_pressAt)) return false;
    const bool theyWait = StartWait(w);
    Log("scene sync: our RC %u starts a challenge for both in 0x%02X/0x%02X: held, %s", cmd, w.where.world, w.where.room,
        theyWait ? "the other player pressed it already" : "waiting for the other player");
    return true;
}

void SceneSyncBothStarted(std::uintptr_t on, std::uint32_t cmd) {
    const bool both = g_press.valid && RcOf(g_press.wait) == cmd;
    if (!both && !ReactionSyncStartsForBoth(on, cmd)) return;
    g_goSent = g_started = both ? g_press.wait : Wait {Here(), kRcFlag | cmd, 0, GetTickCount64(), true};
    g_press.valid = false;
    ++g_goSeq;
    if (!both) return;  // alone: a friend that joins this room and presses it gets this GO (OnEventPacket)
    SendWait(kGo, g_goSent, g_goSeq);
    CloseInfo();
    ++g_eventRuns;
    Log("scene sync: RC %u runs for both players", cmd);
}

void SceneSyncRunSignal(std::int32_t signal, std::int32_t arg) {
    if (g_realRunSettings) g_realRunSettings(signal, arg);
}

void SceneSyncOwnCommand(int delta) { g_commandDepth += delta; }

void SceneSyncSayClientInGummi() { Info(6); }
void SceneSyncSaySettingsDiffer() { g_say |= 1u << 8; }
void SceneSyncSayJoined(bool back) { g_say |= 1u << (back ? 10 : 9); }
void SceneSyncSayRestartToJoin() { g_say |= 1u << 11; }
void SceneSyncSayJoinCode(bool missing) { g_say |= 1u << (missing ? 13 : 14); }
void SceneSyncSayOtherVersion() { g_say |= 1u << 15; }
void SceneSyncSaySameRole(int which) { g_say |= 1u << (17 + which); }

std::uintptr_t SceneSyncInfoBarObject() { return ReadAt<std::uintptr_t>(ExeBase() + kInfoBarObj); }

// Host, in our Sora's tick: the RC both players pressed. Must exist: the same object of the same room (its spawn number
// in this room's epoch, and its model again), and the other game; without them the press is dropped and both may press again.
void PressForBoth(std::uintptr_t sora) {
    const std::uint32_t cmd = RcOf(g_press.wait);
    const std::uintptr_t on = g_press.epoch == WorldSyncEpoch() ? SpawnSyncActorBySerial(g_press.serial) : 0;
    if (!Together() || !ReactionSyncStartsForBoth(on, cmd)) {
        g_press.valid = false;
        CloseInfo();
        Log("scene sync: RC %u not used for both: %s", cmd, on ? "the other game is gone" : "its object isn't here any more");
        return;
    }
    if (!g_press.picked && WalkedOff()) {
        g_press.valid = false;
        if (PeerConnected()) SendWait(kCancel, g_press.wait, 0);
        Info(2);
        Log("scene sync: RC %u not used for both: we walked away from it", cmd);
        return;
    }
    if (!g_press.from) {  // listed first, so the friend's game binds its own to it before anything happens to it
        if (!WorldSyncTrackNow(on)) Log("scene sync: RC %u: its object can't be listed for the friend's game", cmd);
        g_press.from = g_frame + ReactionSyncBindFrames();
    }
    if (g_frame < g_press.from || !ReactionSyncPress(sora, cmd, on, g_press.part)) return;  // refused: again next tick
    g_press.picked = true;
    g_press.from = g_frame + kPressAgain;  // SceneSyncBothStarted ends it as the RC reaches its script
}

// Our Sora's tick (puppet.cpp HookPlayerTick, before the game's): an accepted event runs here, where the RC runs it.
void SceneSyncOurTick(std::uintptr_t actor) {
    if (g_press.valid && actor && actor == ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) PressForBoth(actor);
    if (!g_run.valid || (g_run.settings & kRouteFlag) || actor != ReadAt<std::uintptr_t>(ExeBase() + game::kListHead)) return;
    Run r = g_run;
    g_run.valid = false;
    CloseInfo();
    if (g_black) {  // an event runs during our black-screen wait: its scene goes on from the black, as an area's run
        g_black = false;  // (EndBlack's fade-in and unblock 20 frames into the scene left it stuck, F809)
        InputBlockWait(0);
        Log("scene sync: settings %u runs during our black-screen wait in area %u: the wait ends, no fade-in", r.settings,
            g_heldGroup);
    }
    g_runningEvent = true;
    std::uint64_t result = 0;
    const Wait run {Here(), r.settings, r.arg, 0, true};
    const std::uint32_t rc = RcOf(run);  // friend: the host's Sora used it; our game gets its signal (TODO 1.462)
    if (rc) g_started = run;
    __try {
        result = rc ? g_realRunSettings(kRcSignal, static_cast<std::int32_t>(rc))
                    : g_realRunSettings(static_cast<std::int32_t>(r.settings), r.arg);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("scene sync: exception running settings %u", r.settings);
    }
    g_runningEvent = false;
    ++g_eventRuns;
    Log("scene sync: %s %u run for both players (result %llu)", rc ? "the signal of RC" : "settings", rc ? rc : r.settings,
        static_cast<unsigned long long>(result));
}

void SceneSyncInit(bool host) {
    if (EnvInt("KH2COOP_SCENE_SYNC", 1) != 1) {
        Log("scene sync: off (SCENE_SYNC=0)");
        return;
    }
    g_host = host;
    // Test (TODO 1.415): the friend starts as if it saw the host's ending #N in an earlier host run (a restart since).
    if (const int seen = host ? 0 : EnvInt("KH2COOP_TEST_END_SEEN", 0)) {
        g_sawEnd = true;
        g_lastEndSeq = static_cast<std::uint16_t>(seen);
        Log("scene sync: test: the host's ending #%d taken as seen in an earlier host run", seen);
    }
    g_endRunCheck = EnvInt("KH2COOP_END_RUN_CHECK", 1) != 0;
    g_on = HookFunction(game::kGroupTrigger, kGroupTriggerBytes, sizeof(kGroupTriggerBytes),
                        reinterpret_cast<void*>(HookGroupTrigger), reinterpret_cast<void**>(&g_realTrigger),
                        "GroupTrigger (scene sync)") &&
           HookFunction(kGroupCheck, kGroupCheckBytes, sizeof(kGroupCheckBytes), reinterpret_cast<void*>(HookGroupCheck),
                        reinterpret_cast<void**>(&g_realCheck), "GroupCheck (scene sync)");
    Log("scene sync: %s", g_on ? "on: a walk-in story scene starts in both games once both players stand in its area"
                               : "OFF (hooks failed)");
    if (!g_on) return;
    g_blackOn = InputInjectEnable() &&
                std::memcmp(reinterpret_cast<const void*>(ExeBase() + game::kFadeIn), kFadeInBytes, sizeof(kFadeInBytes)) == 0 &&
                std::memcmp(reinterpret_cast<const void*>(ExeBase() + game::kFadeOut), kFadeOutBytes, sizeof(kFadeOutBytes)) == 0;
    Log("scene sync: the first player in an area %s", g_blackOn ? "waits on a black screen, buttons blocked (Circle "
                                                                    "calls it off; not in a fight)"
                                                                  : "waits standing in it (no fade code or input hook)");
    // Fight endings: the task hook first, so a failed hook leaves the command table untouched.
    g_endsOn = HookFunction(kMissionTask, kMissionTaskBytes, sizeof(kMissionTaskBytes),
                            reinterpret_cast<void*>(HookMissionTask), reinterpret_cast<void**>(&g_realMissionTask),
                            "MissionTask (scene sync)") &&
               PatchEndCommands();
    Log("scene sync: story fight endings %s", g_endsOn ? "shared (whoever's mission ends first ends it in both games)"
                                                       : "NOT shared");
    if (g_endsOn)
        HookFunction(kMakeShot, kMakeShotBytes, sizeof(kMakeShotBytes), reinterpret_cast<void*>(HookMakeShot),
                     reinterpret_cast<void**>(&g_realMakeShot), "MakeShot (scene sync)");
    if (std::memcmp(reinterpret_cast<const void*>(ExeBase() + game::kInfoBar), kInfoBarBytes, sizeof(kInfoBarBytes)) == 0)
        g_infoBar = reinterpret_cast<PFN_InfoBar>(ExeBase() + game::kInfoBar);
    g_eventsOn = HookFunction(kRunSettings, kRunSettingsBytes, sizeof(kRunSettingsBytes),
                              reinterpret_cast<void*>(HookRunSettings), reinterpret_cast<void**>(&g_realRunSettings),
                              "RunSettings (scene sync)");
    if (g_eventsOn && std::memcmp(reinterpret_cast<const void*>(ExeBase() + kProceed), kProceedBytes, sizeof(kProceedBytes)) == 0 &&
        HookFunction(kGlandingEnd, kGlandingEndBytes, sizeof(kGlandingEndBytes), reinterpret_cast<void*>(HookGlandingEnd),
                     reinterpret_cast<void**>(&g_realGlandingEnd), "WM_GLANDING end (scene sync)")) {
        g_proceed = reinterpret_cast<PFN_Proceed>(ExeBase() + kProceed);
        Log("scene sync: a key door's Proceed waits until both players picked it");
    } else {
        Log("scene sync: a key door's Proceed runs in that game only (other code or hook failed)");
    }
    Log("scene sync: events from an RC or a dialogue choice %s", g_eventsOn ? "wait until both players accepted"
                                                                             : "NOT shared (hook failed)");
}

void SceneSyncFrame() {
    if (!g_on) return;
    ++g_frame;
    g_ownDepth = g_commandDepth = 0;  // between frames no call is open: a lost decrement can't stay (TODO 1.236)
    if (ReadAt<std::uint8_t>(ExeBase() + game::kOpenMenu) != 0xFF) g_menuFrame = g_frame;
    // A room load (also a reload of the same room, e.g. Continue into the same fight) starts afresh.
    bool loading = ReadAt<std::uint8_t>(ExeBase() + game::kInField) == 0;
    if (loading) {
        g_fired.valid = g_allowed.valid = g_peerArea.valid = g_calledOff = false;
        g_sentEnd.valid = g_endedValid = g_endOrder.valid = g_heldEnd.valid = false;
        g_failDropped = g_songTry = false;
        g_endFighter = {};
        g_goSent.valid = false;
    }
    // Friend, after a left-out failure: our stopped mission script may lock again (its other signals), so the lock
    // stays undone there until the host's ending has run here (g_endedValid) or we leave.
    if (g_failDropped) {
        if (g_host || g_endedValid || !SamePlace(g_failDroppedAt, Here())) g_failDropped = false;
        else {
            UndoOurLock("again after our left-out failure");
            if (g_frame % kAskEvery == 0) Send(kEndAsk, g_failDroppedAt, kFailedSlot, 0, 0);  // a lost END comes again
            // The host has loaded a room since: it lost, picked and went on while we heard nothing, and no END answers us any
            // more. Ours runs, and its Game Over takes the host's pick. Not at once: follow may be about to take us there.
            // Also when the host's game is gone: at 0 HP no 'Connection lost' screen can open (link_menu.cpp MayOpen), so
            // nothing else would ever end this.
            const bool alone = !Together() || (LinkLost() && ReadAt<std::uint32_t>(ExeBase() + game::kSoraSlot) == 0);
            if (!alone && (!PeerConnected() || WorldSyncHostInstanceNow(g_failDroppedInstance))) {
                g_failDroppedLate = 0;
            } else if (++g_failDroppedLate == kFailLateFrames) {
                Log("scene sync: %s: ours runs now (TODO 1.457)",
                    alone ? "the host is gone and never told us of its failure"
                          : "the host started over without a word of its failure reaching us");
                g_endOrder = {g_failDroppedAt, kFailedSlot, 0, true};
            }
        }
    }
    // Forget the held area once our game stops testing it (we walked out, or the room changed).
    if (g_heldGroup != 0xFFFF && g_frame - g_lastAsk > 2 * kAskEvery) {
        Log("scene sync: we left area %u before the other player walked in", g_heldGroup);
        g_heldGroup = 0xFFFF;
    }
    if (g_calledOff && g_frame - g_inAreaFrame > kLeftFrames) g_calledOff = false;
    if (g_black) {
        bool menu = ReadAt<std::uint8_t>(ExeBase() + game::kOpenMenu) != 0xFF;
        bool circle = (InputRawButtons() & kCircle) != 0;
        // A Circle held since before the wait, or pressed in its first second, is a jump: the fade had only begun and the line
        // that offers it wasn't up (2 of 8 waits in the reporter's logs, GitHub issue 11, TODO 5.57).
        if (!circle && g_frame - g_blackFrom > 60) g_circleArmed = true;
        bool off = !menu && circle && g_circleArmed;
        const char* why = loading                                         ? "a room load started"
                          : g_heldGroup == 0xFFFF                         ? "our Sora is no longer in the area"
                          : LinkLost()                                    ? "the other game is gone"
                          : InFight()                                     ? "a fight started"
                          : off                                           ? "our player called it off"
                                                                          : nullptr;
        if (why) EndBlack(why, off && !loading && g_heldGroup != 0xFFFF && !LinkLost() && !InFight(), loading);
        else {
            StandStill();
            if (!MenuLately()) KeepInfo(7);
        }
    } else if (!loading && !MenuLately() && g_heldGroup != 0xFFFF) {
        KeepInfo(12);  // our wait in a fight: no black screen, nothing to call off
    } else if (!loading && !MenuLately() && g_heldGroup == 0xFFFF && g_peerArea.valid &&
               GetTickCount64() - g_peerArea.ms < kAreaFreshMs && SamePlace(g_peerArea.where, Here())) {
        KeepInfo(1);  // the other player waits at an area we aren't in
    } else if (!MenuLately() && !g_mine.valid && FollowWaitsOutside()) {
        KeepInfo(16);  // TODO 1.493
    }
    // Lines asked for elsewhere (TODO 6.2, 7.1), kept until we're in a room: one at a time, never over a wait line.
    if (g_say && !loading && !g_black && !MenuLately() && g_frame - g_keptInfo > 60 && g_frame - g_lastInfo >= 300) {
        unsigned long line = 0;
        _BitScanForward(&line, g_say);
        g_say &= ~(1u << line);
        Info(static_cast<int>(line));
        Log("scene sync: INFO line %lu shown", line);
    }
    if (g_eventsOn) EventsFrame();
    if (g_frame % 3600 == 0 && (g_runs || g_held || g_eventHolds))
        Log("scene sync: areas run %u, held %u, asks sent %u; accepted events held %u, run %u, called off %u", g_runs,
            g_held, g_asks, g_eventHolds, g_eventRuns, g_eventCancels);
}

bool SceneSyncHudTakesBar() { return HudTakesBar(); }

void SceneSyncOnPeerRestart() {
    g_sawGo = false;          // else a first go numbered as the last one is dropped (TODO 1.420)
    g_theirs.valid = false;  // it waits for nothing any more
}

void SceneSyncOnPacket(const char* buf, int n) {
    if (!g_on || n != static_cast<int>(sizeof(Packet))) return;
    Packet p;
    std::memcpy(&p, buf, sizeof(p));
    if (p.version != kVersion || p.build != AvatarLinkBuild()) return;
    Place where {p.world, p.room, {}};
    std::memcpy(where.programs, p.programs, sizeof(where.programs));
    Place here = Here();
    if (p.kind == kWant || p.kind == kGo || p.kind == kCancel) {
        if (g_eventsOn) OnEventPacket(p.kind, where, p);
        return;
    }
    if (p.kind == kEndNo) {
        if (!g_host && g_heldEnd.valid && SamePlace(g_heldEnd.where, where) && p.group == g_heldEnd.slot)
            g_heldEnd.refused = true;  // HookMissionTask runs our own ending
        return;
    }
    if (p.kind == kEndAsk || p.kind == kEnd) {
        if (p.group >= kEndCount) return;
        if (!g_endsOn) {
            if (g_host && p.kind == kEndAsk) Send(kEndNo, where, p.group, p.settings, 0);
            return;
        }
        if (g_host && p.kind == kEndAsk) {
            if (g_sentEnd.valid && SamePlace(g_sentEnd.where, where)) {
                // ended already: the friend still asks (ours not confirmed yet, or given up): tell it again
                Send(kEnd, g_sentEnd.where, static_cast<std::uint16_t>(g_sentEnd.slot), g_sentEnd.arg, g_sentEnd.seq);
                return;
            }
            if (p.group == kFailedSlot) return;  // the friend's failure never ends ours (the host's decides)
            if (g_endOrder.valid) return;
            if (!SamePlace(where, here) || !MissionRunning()) {
                Send(kEndNo, where, p.group, p.settings, 0);  // an answer to each ask, like the ask itself
                static std::uint64_t lastLog = 0;
                if (g_frame - lastLog > 120) {
                    lastLog = g_frame;
                    Log("scene sync: the friend's fight ended (%s), but we're in 0x%02X/0x%02X programs %u/%u/%u%s: "
                        "not ended here", kEnds[p.group].name, here.world, here.room, here.programs[0], here.programs[1],
                        here.programs[2], SamePlace(where, here) ? " with no mission running" : "");
                }
                return;
            }
            if (g_songTry) return;  // the host's score decides a song (DECISIONS): its own ending answers the friend's asks
            g_endOrder = {where, p.group, p.settings, true};
            Log("scene sync: the friend's fight ended first (%s, argument %u): ending ours the same way",
                kEnds[p.group].name, p.settings);
            return;
        }
        if (!g_host && p.kind == kEnd) {
            const std::uint32_t run = AvatarLinkPeerRun();  // this message's run
            if (g_sawEnd && p.seq == g_lastEndSeq && (run == g_lastEndRun || !g_endRunCheck)) {
                if (g_endRepeats++ < 20)
                    Log("scene sync: the host's ending #%u (its run %08X) again: a repeat, already taken", p.seq, run);
                return;
            }
            // Seen only where it can count: the answer to our own ask later has the same number.
            if (SamePlace(where, here)) {
                g_sawEnd = true;
                g_lastEndSeq = p.seq;
                g_lastEndRun = run;
            }
            if (!SamePlace(where, here) || (g_endedValid && SamePlace(g_endedAt, here))) {
                Log("scene sync: the host's fight ended (%s) in 0x%02X/0x%02X programs %u/%u/%u; %s",
                    kEnds[p.group].name, p.world, p.room, p.programs[0], p.programs[1], p.programs[2],
                    SamePlace(where, here) ? "ours already ended" : "we're elsewhere: not ended here");
                return;
            }
            g_endOrder = {where, p.group, p.settings, true, p.gimmick, p.gimmickInstance,
                          {p.fighter <= kAlly ? p.fighter : std::uint8_t(kUnknownFighter), p.fighterObj}};
            Log("scene sync: the host's fight ended (%s, argument %u): ending ours the same way", kEnds[p.group].name,
                p.settings);
        }
        return;
    }
    if (p.kind == kAsk) {
        if (p.group == 0xFFFF) {  // its wait was called off
            g_peerArea.valid = false;
            return;
        }
        if (g_host && g_fired.valid && g_fired.group == p.group && SamePlace(g_fired.where, where)) {
            // ran already: the friend still asks (ours not confirmed yet, or given up): tell it again
            Send(kFire, g_fired.where, g_fired.group, g_fired.settings, g_fired.seq);
            return;
        }
        ULONGLONG now = GetTickCount64();
        if (!g_peerArea.valid || g_peerArea.group != p.group || !SamePlace(g_peerArea.where, where) ||
            now - g_peerArea.ms > kAreaFreshMs)
            Log("scene sync: the other player's Sora walked into area %u (settings %u) in 0x%02X/0x%02X programs "
                "%u/%u/%u: it runs once ours stands in it too", p.group, p.settings, p.world, p.room, p.programs[0],
                p.programs[1], p.programs[2]);
        g_peerArea = {where, p.group, now, true};
        return;
    }
    if (!g_host && p.kind == kFire) {
        // No number check: each FIRE arrives once (reliable); a repeat is the host answering our ASK, which must
        // allow the area again (a FIRE that came in our room load's last frame was cleared with the load:
        // bench 2026-11-04, the friend held area 45 and asked 190 times). The area's done flag stops a second run.
        if (!SamePlace(where, here)) {
            Log("scene sync: the host's game ran area %u in 0x%02X/0x%02X programs %u/%u/%u; we're in 0x%02X/0x%02X "
                "programs %u/%u/%u: not run here", p.group, p.world, p.room, p.programs[0], p.programs[1],
                p.programs[2], here.world, here.room, here.programs[0], here.programs[1], here.programs[2]);
            return;
        }
        g_allowed = {where, p.group, GetTickCount64(), true};
        Log("scene sync: the host's game ran area %u (settings %u): running it here too", p.group, p.settings);
    }
}

}  // namespace kh2coop
