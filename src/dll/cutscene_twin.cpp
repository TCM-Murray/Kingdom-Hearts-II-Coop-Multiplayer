// The other player's Sora in story cutscenes (TODO 5.12, user decision 2026-10-09: done in memory,
// only while a partner is connected; a twin that does exactly what Sora does, a step to his side;
// CUTSCENE_TWIN=0 in kh2coop_player.ini turns it off).
//
// A story cutscene is a script in the room file (ARD entry type 0x16, VERIFIED_OFFSETS "Cutscene
// scripts"): a list of commands {u16 size, u16 type, data}, ended by size 0, that makes the scene's own
// actors (SetActor) and drives them (positions, animations, face textures...). The field party and our
// Sora copy aren't part of it. The game starts a cutscene with exe+0x2CC4B0(script, ...), which keeps
// the script pointer for its setup task (exe+0x2CC180, SetActor etc.) and its command walker
// (exe+0x2CB5D0). Our hook hands it a copy of the script with a twin added: one more SetActor for every
// Sora actor (event Sora, close-up Sora) and Sora Keyblade actor, and right after every command that
// names one of them, the same command for its twin. Positions get a side step across the actor's facing, except
// a held Keyblade's: a hold (0x0A kind 1) puts the twin's Keyblade in the twin's hand, and its position is then an
// offset from the hand (TODO 5.20: without the hold it lay at the room's origin). An effect the scene ties only to Sora
// or his Keyblade (a shine after the summon) gets a twin effect under a new id, tied to the twin; a guard on SeqEffect
// (HookEffect) keeps the game's plays, which check nothing, from running one whose row or twin is missing.
// Spline moves (SeqSpline): the twin walks Sora's own path, and right after the game placed it there (each frame,
// exe+0x2D7850) HookPaths steps it aside.
//
// TODO 5.42: cutscene_moves.txt (next to the DLL) places the twin, Sora or any other actor by hand, one line per
// scene and character, or per camera shot; the file's own header has the format. No line for the twin: the side step above.
//
// The scene's actors are created by their first animation command (exe+0x2D2160, SeqPlayAnimation) with
// the actor factory; if that fails for a twin (no memory) or the twin's SetActor didn't make it into the
// scene's actor table, the twin's remaining commands are switched off, so no handler meets a missing actor.
//
// Ghidra 2026-10-09 (session 20). Bench 2026-10-10 (sessions 21-22, TT 02/08 scenes 706/707, two copies): the twin
// is created a side step from Sora and walks and fights beside him. It first stayed where it was created: our
// puppet (puppet.cpp) took it for the Sora copy and held it idle; cutscene actors are now never the copy.

#include <windows.h>
#include <share.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "avatar_link.hpp"
#include "common.hpp"
#include "copy_blade.hpp"
#include "cutscene_twin.hpp"
#include "game.hpp"
#include "peer_sora.hpp"
#include "puppet.hpp"
#include "grab_sync.hpp"
#include "reaction_sync.hpp"
#include "shared_move.hpp"
#include "solo_copy.hpp"

namespace kh2coop {
namespace {

constexpr std::uintptr_t kStartCutscene = 0x2CC4B0;  // (script, ...) -> u64
constexpr std::uint8_t kStartCutsceneBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C,
                                                0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57};
constexpr std::uintptr_t kPlayAnimation = 0x2D2160;  // (command) SeqPlayAnimation; creates the actor on first use
constexpr std::uint8_t kPlayAnimationBytes[] = {0x40, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x48,
                                                0x8B, 0xF1, 0x0F, 0xB7, 0x49, 0x04};
constexpr std::uintptr_t kEffectCmd = 0x2D9760;  // (command, task) SeqEffect (L305)
constexpr std::uint8_t kEffectCmdBytes[] = {0x40, 0x56, 0x48, 0x83, 0xEC, 0x20, 0x48,
                                            0x8B, 0xF1, 0x0F, 0xBF, 0x49, 0x04};

using PFN_StartCutscene = std::uint64_t(__fastcall*)(std::uintptr_t, std::uint64_t, std::uint64_t, std::uint64_t,
                                                     std::uint64_t, std::uint32_t, std::uint32_t);
// Command handlers get (command, task): the walker exe+0x2CB5D0 passes its own task in rdx (`mov rdx, rsi`), and a
// handler that waits for its start frame (exe+0x2C87F0) switches fibers through it (exe+0x150060 -> task+0x70).
using PFN_Command = void(__fastcall*)(std::uintptr_t, std::uintptr_t);
using PFN_FindSceneActor = int*(__fastcall*)(int);
using PFN_DecodeHandle = std::uintptr_t(__fastcall*)(std::uint32_t);
PFN_StartCutscene g_realStart = nullptr;
PFN_Command g_realPlayAnimation = nullptr;
PFN_Command g_realEffect = nullptr;
bool g_sceneLog = false;  // SCENE_LOG: log each cutscene start and its caller

constexpr std::uint16_t kSetActor = 0x01, kActorPosition = 0x02, kEffect = 0x09, kAttach = 0x0A, kSpline = 0x1F,
                        kCamera = 0x06, kActorLeave = 0x1A, kReadAssets = 0x24, kReadMotion = 0x25, kTurn = 0x29, kPlay = 0x2C, kReadActor = 0x38, kCacheClear = 0x40, kPosMove = 0x47;
constexpr int kEffectRows = 0x80;  // the scene effect table's rows, freed only all at once (exe+0x2D9680)
constexpr int kMaxFxTwins = 32;    // the busiest scene has 27 (survey of all 951 scenes, 2026-11-12)
constexpr std::uint16_t kNoOp = 0x03;      // SetMap: neither of the game's two tasks acts on it
// Scene actor table: 0x60 entries (exe+0x2CB300); animation slots: 0x40 (exe+0x2D2160 takes one per animated
// actor and writes through a null slot pointer when none is free). Twins only when every actor fits both.
constexpr int kMaxSceneActors = 0x40;
constexpr std::size_t kMaxScript = 1 << 20;
constexpr float kSideStep = 90.0f;         // how far beside Sora the twin stands
constexpr std::uint32_t kPeerFreshMs = 5000;
constexpr int kMaxTwins = 16;  // the fairies' scene needs 9 (tt_event_808, TODO 3.34)
constexpr int kPathRows = 0x40;  // the paths running at once (exe+0x2D6F70 drops one that finds no free row)

bool g_on = false;
// Our script copies: the current one and the one before (a pointer into the previous script may still be
// used for a moment after the next scene starts); a copy is freed two starts later.
std::vector<std::uint8_t> g_scripts[2];
int g_current = 0;
struct Twin {
    std::int16_t of, id;
};
Twin g_twins[kMaxTwins];
int g_twinCount = 0;
bool g_twinsOff = false;  // switched off for the rest of this scene
bool g_fxOn = false;      // the SeqEffect guard is installed, so effects may be twinned
// TODO 5.20a: whose Keyblade each scene Sora holds follows the crown (your answer 2026-11-20): the scene's own Sora is
// the host's, the twin the friend's. A scene's SORA_WEAPON_R is the local save's Keyblade (L1987), so the twin's in the
// host's game and the scene's own in the friend's game take the other player's (from the table, peer_sora.cpp): its
// object in their SetActor, and a ReadActor for it in each ReadAssets block that reads the original's (L1988).
constexpr std::int16_t kSoraWeapon = 573;    // SORA_WEAPON_R (F100)
constexpr std::uint32_t kObjPlayer = 0x236;  // the player placeholder object (solo_copy.cpp)
constexpr int kPutIds = 96;                  // CacheClear: a byte per actor id from +6 (OpenKH Event.cs)
std::uint32_t g_peerBlade = 0;  // the other player's Keyblade object in this scene, 0 = the game's pick for both
// TODO 5.35 (your pick 2026-12-02: same as crowns): the body and close-up stand-ins too, which each game resolves by its
// own form byte (L2193), so both Soras wore the local form: the same holder's row names the other player's form object.
constexpr std::int16_t kActorSora = 0x23B, kActorSoraH = 0x23C;  // ACTOR_SORA, ACTOR_SORA_H
std::uint32_t g_peerBody = 0, g_peerCloseUp = 0;  // the other player's form objects in this scene, 0 = the same as ours
struct Blade {
    std::int16_t of, holder, twin;  // a stand-in actor of the scene, the actor taking the other player's object, of's twin
    std::int16_t standIn;           // the object the scene names: SORA_WEAPON_R, ACTOR_SORA or ACTOR_SORA_H
    std::uint32_t obj;              // the other player's object for it
    bool fellBack;                  // BladeNet put the stand-in in the holder's row: back once the other's model is in
};
Blade g_blades[kMaxTwins];
int g_bladeCount = 0;
Twin g_fx[kMaxFxTwins];   // effect ids: Sora's (of) and the twin's (id)
int g_fxCount = 0;
std::uint32_t g_fxSkipped = 0;

std::uint16_t U16(const std::uint8_t* p) {
    std::uint16_t v;
    std::memcpy(&v, p, 2);
    return v;
}
std::int16_t S16(const std::uint8_t* p) {
    std::int16_t v;
    std::memcpy(&v, p, 2);
    return v;
}
void PutS16(std::uint8_t* p, std::int16_t v) { std::memcpy(p, &v, 2); }
float F32(const std::uint8_t* p) {
    float v;
    std::memcpy(&v, p, 4);
    return v;
}

// Where a command keeps the actor id it drives (offset from the command start, header included);
// OpenKH Event.cs layouts ("PutId" fields are the actor id too). -1: names no actor.
int ActorField(const std::uint8_t* cmd) {
    switch (U16(cmd + 2)) {
    case 0x02: return 0x24;  // SeqActorPosition
    // OpenKH's AttachEffect (handler exe+0x2D07D0): kind (+0x10) 1 holds actor +0x0A on bone +0x0C of actor +8
    // (a Keyblade in Sora's hand); kind 0 attaches an effect, and +0x0A is then an effect id, not an actor.
    case 0x0A: return U16(cmd) >= 0x12 && S16(cmd + 0x10) == 1 ? 0x0A : -1;
    case 0x0B: return 0x08;  // SeqKage (shadow)
    case 0x0C: return 0x08;  // SeqBgcol: the map's floor and walls on or off for it; an actor starts with them off (F1544)
    case 0x0D: return 0x08;  // SeqPart
    case 0x0E: return 0x0C;  // SeqAlpha
    case 0x19: return 0x06;  // SeqTextureAnim (eyes, mouth)
    case 0x1A: return 0x06;  // SeqActorLeave
    case 0x1C: return 0x08;  // SeqIk
    case 0x1F: return 0x04;  // SeqSpline
    case 0x28: return 0x06;  // Scale
    case 0x29: return 0x06;  // Turn
    case 0x2C: return 0x0E;  // SeqPlayAnimation
    case 0x36: return 0x06;  // Lookat
    case 0x37: return 0x06;  // ShadowAlpha
    case 0x3A: return 0x06;  // SeqMirror
    case 0x47: return 0x04;  // SeqPosMove
    default: return -1;
    }
}

const char* ObjName(int objId) {
    std::uintptr_t table = ExeBase() + game::kObjTable;
    std::uint32_t count = *reinterpret_cast<const std::uint32_t*>(table + 4);
    for (std::uint32_t i = 0; i < count && i < 8192; ++i) {
        std::uintptr_t row = table + 8 + i * 0x60;
        if (*reinterpret_cast<const std::uint32_t*>(row) == static_cast<std::uint32_t>(objId))
            return reinterpret_cast<const char*>(row + 8);
    }
    return "";
}

// Sora's cutscene models: ACTOR_SORA / ACTOR_SORA_H in most scenes; Twilight Town's scenes (02/08 events 706,
// 707 and the other 70x/80x) use P_EX120 with the close-up H_EX790 instead (seen in game 2026-10-10), a few use
// P_EX100 / H_EX500 by name. Pride Lands' scenes use the lion P_LK100 with the close-up H_EX640, Atlantica's
// P_LM100 with H_EX630 (game files via OpenKH, F731 / L1601; your pick 2026-11-19, TODO 5.26). Not Sora, left out
// on purpose: P_EX110 / H_EX510 (Roxas), P_EX130, the P_EX120_NPC_* colour variants, H_EX740/750/760 (Hayner,
// Pence, Olette), H_EX590. A name + "_RX" is Sora's row too: the client's game swaps each Sora row's name with its
// Roxas twin's (solo_copy.cpp's client look), so its 0x54 reads P_EX100_RX and its lion 0x28A P_LK100_RX.
bool IsSora(const char* name) {
    static const char* const kNames[] = {"P_EX120", "H_EX790", "P_EX100", "H_EX500",
                                         "P_LK100", "H_EX640", "P_LM100", "H_EX630"};
    if (std::strncmp(name, "ACTOR_SORA", 10) == 0) return true;
    for (const char* n : kNames) {
        std::size_t k = std::strlen(n);
        // The fairies' dyed bodies count too, P_EX120_NPC_RED / GREEN / BLUE (TODO 3.34)
        if (std::strncmp(name, n, k) == 0 && (!name[k] || std::strcmp(name + k, "_RX") == 0 || std::strncmp(name + k, "_NPC_", 5) == 0))
            return true;
    }
    return false;
}
bool IsKeyblade(const char* name) {
    return std::strncmp(name, "SORA_WEAPON", 11) == 0 || std::strncmp(name, "W_EX010", 7) == 0;
}
bool IsCloseUp(const char* name) { return std::strncmp(name, "H_", 2) == 0 || std::strncmp(name, "ACTOR_SORA_H", 12) == 0; }
// Agrabah's carpet (N_AL010_MATSU in the scenes, L2144): twinned only where it carries Sora (AtSorasSpot).
bool IsCarpet(const char* name) { return std::strncmp(name, "N_AL010", 7) == 0; }

// TODO 5.38 (your pick 2026-11-28): an actor some ActorPosition or PosMove puts at a Sora actor's exact place (start
// position bytes): Sora rides it, as the carpet in Agrabah's scenes, which no bone holds (L2144). The carpet alone or
// beside Sora (al_event 205-207) is never at Sora's place. `src` was walked by pass 1: every size is checked.
bool AtSorasSpot(const std::uint8_t* src, std::size_t len, int id, const int* soras, int soraCount) {
    std::vector<std::uint8_t> spots;  // 12 bytes each
    for (int pass = 0; pass < 2; ++pass) {
        for (std::size_t at = 0; at < len; at += U16(src + at)) {
            const std::uint8_t* cmd = src + at;
            const std::uint16_t size = U16(cmd), type = U16(cmd + 2);
            if (!((type == kActorPosition && size >= 0x28) || (type == kPosMove && size >= 0x2C))) continue;
            const int who = S16(cmd + ActorField(cmd));
            bool isSora = false;
            for (int i = 0; i < soraCount; ++i) isSora = isSora || soras[i] == who;
            static const std::uint8_t kZero[12] = {};
            if (pass == 0 && isSora && std::memcmp(cmd + 8, kZero, 12) != 0) spots.insert(spots.end(), cmd + 8, cmd + 20);
            for (std::size_t s = 0; pass == 1 && who == id && s < spots.size(); s += 12)
                if (std::memcmp(spots.data() + s, cmd + 8, 12) == 0) return true;
        }
    }
    return false;
}

// Whether this place command (a carpet's) comes with one of these close-ups: same frame, same spot.
bool WithCloseUp(const std::uint8_t* src, std::size_t len, const std::uint8_t* cmd, const std::vector<int>& closeUps) {
    if (closeUps.empty() || U16(cmd + 2) != kActorPosition || U16(cmd) < 0x28) return false;
    for (std::size_t at = 0; at < len; at += U16(src + at)) {
        const std::uint8_t* c = src + at;
        if (U16(c + 2) != kActorPosition || U16(c) < 0x28 || S16(c + 0x26) != S16(cmd + 0x26) ||
            std::memcmp(c + 8, cmd + 8, 12) != 0)
            continue;
        for (int id : closeUps)
            if (S16(c + ActorField(c)) == id) return true;
    }
    return false;
}

int TwinOf(int id) {
    for (int i = 0; i < g_twinCount; ++i)
        if (g_twins[i].of == id) return g_twins[i].id;
    return -1;
}
bool IsTwinId(int id) {
    for (int i = 0; i < g_twinCount; ++i)
        if (g_twins[i].id == id) return true;
    return false;
}
int FxTwinOf(int id) {
    for (int i = 0; i < g_fxCount; ++i)
        if (g_fx[i].of == id) return g_fx[i].id;
    return -1;
}
bool IsFxTwinId(int id) {
    for (int i = 0; i < g_fxCount; ++i)
        if (g_fx[i].id == id) return true;
    return false;
}

// Where a command keeps a scene effect id (L305): SeqEffect +8, a 0x0A kind 0 (an effect tied to actor +8) +0x0A.
int EffectField(const std::uint8_t* cmd) {
    std::uint16_t size = U16(cmd), type = U16(cmd + 2);
    if (type == kEffect && size >= 0x10) return 0x08;
    if (type == kAttach && size >= 0x12 && S16(cmd + 0x10) == 0) return 0x0A;
    return -1;
}

// The scene's effects tied only to Sora/Keyblade actors (a Keyblade's shine, glows) get a twin effect under a new id,
// tied to the twin: the game finds an effect by its id, first match (L305), so a copy under Sora's id would only
// ever reach Sora's. Left out: an id also tied to another actor (both copies would play on it), an id this script
// never gives a row (SeqEffect kind 4), and all of them when their rows wouldn't fit the table. Twin actors first.
void PickFxTwins(const std::uint8_t* src, std::size_t len) {
    struct Seen {
        std::int16_t id;
        bool twin, other;
        int rows;
    };
    std::vector<Seen> seen;
    int maxId = -1, rows = 0;
    for (std::size_t at = 0; at < len; at += U16(src + at)) {
        const std::uint8_t* cmd = src + at;
        int field = EffectField(cmd);
        if (field < 0) continue;
        std::int16_t id = S16(cmd + field);
        if (id > maxId) maxId = id;
        Seen* s = nullptr;
        for (Seen& e : seen)
            if (e.id == id) s = &e;
        if (!s) s = &seen.emplace_back(Seen{id, false, false, 0});
        if (U16(cmd + 2) == kEffect) {
            if (S16(cmd + 0x0E) == 4) ++s->rows, ++rows;
        } else {
            (TwinOf(S16(cmd + 8)) >= 0 ? s->twin : s->other) = true;
        }
    }
    for (const Seen& s : seen)
        if (s.twin && !s.other) rows += s.rows;
    if (rows > kEffectRows) return;
    for (const Seen& s : seen)
        if (s.twin && !s.other && s.rows && g_fxCount < kMaxFxTwins && maxId + 1 + g_fxCount <= 0x7FFF)
            g_fx[g_fxCount] = {s.id, static_cast<std::int16_t>(maxId + 1 + g_fxCount)}, ++g_fxCount;
}

// TODO 5.42: where a line of cutscene_moves.txt puts a character, from the spot the game gives it (the twin: Sora's).
struct Move {
    char scene[24], who[32];          // "roxas" (the twin), "sora" (the scene's own) or an actor's model name
    float side, forward, up, turn;  // along the facing the command gives; turn in degrees
    int from, to;                   // scene frames: only in this shot, up to but not including `to`; 0, 0 = the whole scene
    int mirror;                     // 1: left and right swapped, about the way it faces (int: the hash reads every byte)
};
constexpr Move kNoMove = {};
constexpr Move kSideStepMove = {"", "", kSideStep, 0.0f, 0.0f, 0.0f, 0, 0};
constexpr Move kOutOfSight = {"", "", 0.0f, 0.0f, -20000.0f, 0.0f, 0, 0};  // far below the floor; a line's `hide` too
constexpr char kCloseUp[] = "closeup";  // a line's character: who the scene's close-ups show, in `from` (1 Sora, 2 Roxas)
std::vector<Move> g_moves;
std::uint32_t g_movesHash = 0;  // of the lines in use: the two PCs compare it (avatar_link.cpp)

bool Names(const Move& m, const char* scene, const char* who) {
    return std::strcmp(m.scene, scene) == 0 && _stricmp(m.who, who) == 0;
}

// An actor of this scene that lines, the side step or a path move: what applies at a frame, and what it stands by now.
struct Placed {
    int id;
    Move whole;
    std::vector<Move> shots;
    struct Given {
        int frame;
        float facing;  // degrees
    };
    std::vector<Given> given;  // the script's own place commands, for a shot that begins between two of them
    float along;               // degrees: the facing the actor's place counts along now
    const Move* now;           // what its place has in it (whole or one of shots)
    bool held = false;         // in a hand: its place is an offset there
    float height = 0.0f;       // at the end of the last step, while out of sight (UndoFall)
};
std::vector<Placed> g_placed;  // of the running scene; HookStart fills it, HookPaths follows it
int g_placedFrame = 0;
bool g_pathsOn = false;

const Move& MoveAt(const Placed& p, int frame) {
    for (const Move& m : p.shots)
        if (frame >= m.from && frame < m.to) return m;
    return p.whole;
}
// The lines for `who`; false if there are none.
bool FindMoves(const char* scene, const char* who, const Move& none, int id, Placed& p) {
    p = {id, none, {}, {}, 0.0f, nullptr};
    bool any = false;
    for (const Move& m : g_moves) {
        if (!Names(m, scene, who)) continue;
        any = true;
        if (m.to) p.shots.push_back(m);
        else p.whole = m;
    }
    return any;
}
Placed* PlacedOf(int id) {
    for (Placed& p : g_placed)
        if (p.id == id) return &p;
    return nullptr;
}

// The friend's idea (your pick 2026-12-22): a line gives the twin another of Sora's scene animations for some frames,
//   scene roxas play body|closeup from to animation [side forward turn side0 forward0]
// It's loaded with the scene's own (a ReadMotion added to the block that loads what Sora plays then) and kept until the
// scene ends. The five numbers are the cutscene editor's, so he goes on from where he stood: where his body is as it
// begins, how far the animation is turned for that, and where the animation itself begins (OwnStand).
struct PlayLine {
    char scene[24], path[32];  // "anm_ex/EEX00001C"
    int closeUp, from, to;
    float side, forward, turn, side0, forward0;
};
std::vector<PlayLine> g_plays;
struct Stand {  // beside and before an actor's place, along its facing; turn in degrees
    float side, forward, turn;
};
constexpr int kOwnBlend = 10;  // scene frames, for a start or an end that no camera cut hides
struct Own {
    PlayLine line;
    int of, twin;        // Sora's actor and the twin
    int blend, leave;    // frames it blends in, and what follows it does
    std::size_t at;      // the twin's copy of a play Sora begins at `from` too, 0 = none: ours starts right after it
    bool asked;          // its load is in the script
    bool rejoins;        // nothing starts at `to`: the twin takes up what Sora plays then
    enum { kWaits, kPlays, kMirrors, kOver } state;  // kMirrors: it isn't loaded, the twin plays Sora's
    bool on;             // it did play
    Stand was;           // where the motion before had the place, that this one blends out of
};
std::vector<Own> g_owns;  // the running scene's, by `from`

// Sora's play that runs at a frame, null if he isn't in the scene then: the block that loads it is in time for ours too.
const std::uint8_t* PlayAt(const std::uint8_t* src, std::size_t len, int actor, int frame) {
    const std::uint8_t* found = nullptr;
    int left = -1;
    for (std::size_t at = 0; at < len; at += U16(src + at)) {
        const std::uint8_t* c = src + at;
        if (U16(c + 2) == kPlay && U16(c) > 0x12 && S16(c + 0x0E) == actor && S16(c + 4) <= frame &&
            (!found || S16(c + 4) >= S16(found + 4)))
            found = c;
        if (U16(c + 2) == kActorLeave && U16(c) >= 8 && S16(c + 6) == actor && S16(c + 4) <= frame && S16(c + 4) > left)
            left = S16(c + 4);
    }
    return found && left <= S16(found + 4) ? found : nullptr;
}

// The scene's lines for one Sora actor, with what the script says about their first and last frames.
void FindOwns(const std::uint8_t* src, std::size_t len, const char* scene, int of, int twin, bool closeUp) {
    auto cut = [&](int frame) {
        for (std::size_t at = 0; at < len; at += U16(src + at))
            if (U16(src + at + 2) == kCamera && U16(src + at) >= 8 && S16(src + at + 6) == frame) return true;
        return false;
    };
    for (const PlayLine& l : g_plays) {
        if (std::strcmp(l.scene, scene) != 0 || (l.closeUp != 0) != closeUp || !PlayAt(src, len, of, l.from)) continue;
        Own o{l, of, twin};
        for (std::size_t at = 0; at < len; at += U16(src + at))  // until he leaves the scene
            if (U16(src + at + 2) == kActorLeave && U16(src + at) >= 8 && S16(src + at + 6) == of &&
                S16(src + at + 4) > l.from && S16(src + at + 4) < o.line.to)
                o.line.to = S16(src + at + 4);
        const std::uint8_t* next = PlayAt(src, len, of, o.line.to);
        const bool starts = next && S16(next + 4) == o.line.to;
        o.blend = cut(l.from) ? 0 : kOwnBlend;
        o.rejoins = next && !starts;
        o.leave = starts ? S16(next + 0x10) : cut(o.line.to) ? 0 : kOwnBlend;
        g_owns.push_back(o);
    }
    std::sort(g_owns.begin(), g_owns.end(), [](const Own& a, const Own& b) { return a.line.from < b.line.from; });
    for (Own& o : g_owns)
        for (const Own& n : g_owns)
            if (n.twin == o.twin && n.line.from == o.line.to) o.rejoins = false, o.leave = 0;
}

// Adds our ReadMotions to the ReadAssets block just added at `at`, when it loads what Sora plays then: a copy of that
// item for the twin, with our path. Its object finds the model name (L2195).
std::uint32_t OwnReads(const std::uint8_t* src, std::size_t len, std::vector<std::uint8_t>& out, std::size_t at) {
    std::uint8_t* cmd = out.data() + at;
    const std::uint16_t size = U16(cmd);
    if (U16(cmd + 2) != kReadAssets || size < 0x0C) return 0;
    std::vector<std::uint8_t> extra;
    std::uint32_t added = 0;
    const int count = S16(cmd + 4);
    int n = 0;
    std::size_t p = 0x0C;
    for (; n < count && p + 4 <= size; ++n) {
        const std::uint16_t itemType = U16(cmd + p), itemSize = U16(cmd + p + 2);
        if (itemSize < 4 || (itemSize & 1) || p + itemSize > size) return 0;
        for (Own& o : g_owns) {
            if (o.asked || itemType != kReadMotion || itemSize <= 0x0A || S16(cmd + p + 6) != o.of) continue;
            const std::uint8_t* sora = PlayAt(src, len, o.of, o.line.from);
            if (!sora || std::strncmp(reinterpret_cast<const char*>(sora + 0x12), reinterpret_cast<const char*>(cmd + p + 0x0A),
                                      itemSize - 0x0A) != 0)
                continue;
            for (const Own& same : g_owns) o.asked = o.asked || (same.asked && same.twin == o.twin && std::strcmp(same.line.path, o.line.path) == 0);
            if (o.asked) continue;
            o.asked = true;
            std::vector<std::uint8_t> item((0x0A + std::strlen(o.line.path) + 2) & ~std::size_t{1});
            std::memcpy(item.data(), cmd + p, 6);
            PutS16(item.data() + 2, static_cast<std::int16_t>(item.size()));
            PutS16(item.data() + 6, static_cast<std::int16_t>(o.twin));
            PutS16(item.data() + 8, 1);  // kept until the scene ends
            std::memcpy(item.data() + 0x0A, o.line.path, std::strlen(o.line.path));
            extra.insert(extra.end(), item.begin(), item.end());
            ++added;
        }
        p += itemSize;
    }
    if (n != count || !added || size + extra.size() > 0x7FFE) return 0;
    PutS16(cmd, static_cast<std::int16_t>(size + extra.size()));
    PutS16(cmd + 4, static_cast<std::int16_t>(count + added));
    out.insert(out.begin() + static_cast<std::ptrdiff_t>(at + p), extra.begin(), extra.end());
    return added;
}

// A `play` line's words, into `l`; false: not one we can use.
bool ReadPlay(const char* text, PlayLine& l) {
    char what[8], more;
    int n = sscanf_s(text, "%23s %*s %*s %7s %d %d %31s %f %f %f %f %f %c", l.scene, 24u, what, 8u, &l.from, &l.to, l.path, 32u,
                     &l.side, &l.forward, &l.turn, &l.side0, &l.forward0, &more, 1u);
    const bool body = _stricmp(what, "body") == 0;
    l.closeUp = _stricmp(what, kCloseUp) == 0;
    const char* slash = n >= 5 ? std::strchr(l.path, '/') : nullptr;  // the game reads the path up to it, with no end check
    bool ok = (n == 10 || (n == 5 && sscanf_s(text, "%*s %*s %*s %*s %*s %*s %*s %7s", what, 8u) < 1)) && (l.closeUp || body) && l.from >= 0 && l.to > l.from && l.to <= 0x7FFF &&
              std::strncmp(l.path, "anm_", 4) == 0 && slash && slash > l.path + 4 && slash[1] && !std::strchr(slash + 1, '/');
    for (float v : {l.side, l.forward, l.turn, l.side0, l.forward0}) ok = ok && std::isfinite(v) && std::fabs(v) <= 5000.0f;
    for (const PlayLine& o : g_plays)
        ok = ok && (std::strcmp(o.scene, l.scene) != 0 || o.closeUp != l.closeUp || l.from >= o.to || o.from >= l.to);
    return ok;
}

// Read again at every scene start, so a saved change shows when the scene is played again.
void LoadMoves() {
    char path[MAX_PATH];
    if (!EnvStr("KH2COOP_CUTSCENE_MOVES", path, sizeof(path))) {
        HMODULE self = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&LoadMoves), &self);
        DWORD len = GetModuleFileNameA(self, path, MAX_PATH);
        char* slash = len && len < MAX_PATH ? std::strrchr(path, '\\') : nullptr;
        if (!slash || strcpy_s(slash + 1, MAX_PATH - (slash + 1 - path), "cutscene_moves.txt") != 0) return;
    }
    std::vector<Move> moves;
    g_plays.clear();
    char bad[160] = "";
    int badCount = 0, n = 0;
    std::FILE* f = _fsopen(path, "r", _SH_DENYNO);
    char line[256];
    while (f && std::fgets(line, sizeof(line), f)) {
        ++n;
        bool whole = std::strchr(line, '\n') || std::feof(f);
        for (int c = 0; !whole && c != '\n' && c != EOF;) c = std::fgetc(f);
        const char* text = n == 1 && std::strncmp(line, "\xEF\xBB\xBF", 3) == 0 ? line + 3 : line;  // Notepad's mark
        text += std::strspn(text, " \t\r\n");
        if (!*text || *text == '#') continue;
        Move m {};
        char more, pick[8];
        PlayLine play{};
        const bool plays = sscanf_s(text, "%*s %31s %7s", m.who, 32u, pick, 8u) == 2 && _stricmp(m.who, "roxas") == 0 && _stricmp(pick, "play") == 0;
        if (plays && whole && ReadPlay(text, play)) {
            g_plays.push_back(play);
            continue;
        }
        for (std::size_t len = std::strlen(line); len && std::strchr(" \t\r\n", line[len - 1]);) line[--len] = 0;
        const char* last = text + std::strlen(text);  // the last word
        while (last > text && !std::strchr(" \t", last[-1])) --last;
        if (_stricmp(last, "mirror") == 0) line[last - line] = 0, m.mirror = 1;
        int fields = sscanf_s(text, "%23s %31s %f %f %f %f %d %d %c", m.scene, 24u, m.who, 32u, &m.side, &m.forward,
                              &m.up, &m.turn, &m.from, &m.to, &more, 1u);
        // `hide` in place of the four numbers, alone or with a shot's two frames.
        int words = fields == 2 ? sscanf_s(text, "%*s %*s %7s %d %d %c", pick, 8u, &m.from, &m.to, &more, 1u) : 0;
        const bool hide = (words == 1 || words == 3) && !m.mirror && _stricmp(pick, "hide") == 0;
        const bool shot = fields == 8 || words == 3;
        bool ok = whole && !plays && (fields == 6 || fields == 8 || hide) &&
                  (!shot || (m.from >= 0 && m.to > m.from && m.to <= 0x7FFF));
        if (_stricmp(m.who, kCloseUp) == 0) {
            ok = whole && !m.mirror && sscanf_s(text, "%*s %*s %7s %c", pick, 8u, &more, 1u) == 1;
            m.from = ok && _stricmp(pick, "sora") == 0 ? 1 : ok && _stricmp(pick, "roxas") == 0 ? 2 : 0;
            m.to = 0;
            ok = m.from != 0;
        }
        for (float v : {m.side, m.forward, m.up, m.turn}) ok = ok && std::isfinite(v) && std::fabs(v) <= 5000.0f;
        if (hide) m.up = kOutOfSight.up;
        for (const Move& o : moves)  // one line for the whole scene, and one for each shot
            ok = ok && (!Names(o, m.scene, m.who) || (o.to != 0) != (m.to != 0) || (m.to && (m.from >= o.to || o.from >= m.to)));
        if (ok) {
            moves.push_back(m);
        } else {
            std::size_t used = std::strlen(bad);
            if (used + 8 < sizeof(bad)) std::snprintf(bad + used, sizeof(bad) - used, " %d", n);
            ++badCount;
        }
    }
    if (f) std::fclose(f);
    std::uint32_t hash = 2166136261u;  // FNV-1a
    auto add = [&hash](const void* data, std::size_t size) {
        for (std::size_t i = 0; i < size; ++i) hash = (hash ^ static_cast<const unsigned char*>(data)[i]) * 16777619u;
    };
    add(moves.data(), moves.size() * sizeof(Move));
    add(g_plays.data(), g_plays.size() * sizeof(PlayLine));
    static std::uint32_t s_said = 0;  // hash and bad lines of the last log line
    if (s_said != hash + static_cast<std::uint32_t>(badCount)) {
        s_said = hash + static_cast<std::uint32_t>(badCount);
        Log("cutscene moves: %d lines in use (%08X)%s", static_cast<int>(moves.size() + g_plays.size()), hash,
            f ? "" : "; no cutscene_moves.txt");
        if (badCount) Log("cutscene moves: %d bad or repeated lines skipped, line numbers:%s", badCount, bad);
    }
    g_moves.swap(moves);
    g_movesHash = hash;
}

// Adds a move, `times` over (-1 takes it off), to a place in the game's axes, along a facing in degrees; -y is up.
void Shift(float* p, float along, const Move& m, float times) {
    float r = along * 3.14159265f / 180.0f;
    p[0] += times * (std::cos(r) * m.side + std::sin(r) * m.forward);
    p[1] -= times * m.up;
    p[2] += times * (std::cos(r) * m.forward - std::sin(r) * m.side);
}
// Moves a position command's spots (x, y, z floats at `at`, and at `at2` when >= 0) along the facing at `rot`
// (degrees about y), then turns it.
void Place(std::uint8_t* cmd, int at, int at2, int rot, const Move& m) {
    for (int spot : {at, at2}) {
        if (spot < 0) continue;
        float p[3];
        std::memcpy(p, cmd + spot, sizeof(p));
        Shift(p, F32(cmd + rot), m, 1.0f);
        std::memcpy(cmd + spot, p, sizeof(p));
    }
    float turned = F32(cmd + rot) + m.turn;
    std::memcpy(cmd + rot, &turned, sizeof(turned));
}
// A command of a placed actor, with what applies at the command's own frame.
// shortcut: a PosMove that goes on into another shot keeps its first shot's move (14 of 681 scenes have one that crosses
// a cut), split it there if a scene to adjust needs it.
void PlaceCommand(std::uint8_t* cmd, Placed& p) {
    const std::uint16_t size = U16(cmd), type = U16(cmd + 2);
    if (type == kActorPosition && size >= 0x28) {
        p.given.push_back({S16(cmd + 0x26), F32(cmd + 0x18)});
        Place(cmd, 0x08, -1, 0x18, MoveAt(p, S16(cmd + 0x26)));
    } else if (type == kPosMove && size >= 0x2E) {
        p.given.push_back({S16(cmd + 6), F32(cmd + 0x24)});
        Place(cmd, 0x08, 0x14, 0x24, MoveAt(p, S16(cmd + 6)));
    } else if (type == kTurn && size >= 0x10) {  // the game turns it to 180 - this (exe+0x2D17B0)
        float end = F32(cmd + 0x0C) - MoveAt(p, S16(cmd + 4)).turn;
        std::memcpy(cmd + 0x0C, &end, sizeof(end));
    }
}

// The other player's Keyblade object as this scene's Sora takes it (the body kind SORA_WEAPON_R uses, L1987); 0 = not
// known, the same as ours, or no such object.
std::uint32_t PeerBladeObject() {
    std::uint16_t item = PeerSoraKeyblade(), ours = 0;
    if (!item || !ReadAny(ExeBase() + game::kSoraRecord, &ours) || item == ours) return 0;
    auto entryOf = reinterpret_cast<std::uintptr_t(__fastcall*)(std::uint32_t)>(ExeBase() + game::kObjectEntry);
    std::uintptr_t player = entryOf(kObjPlayer);
    std::uint8_t kind = 0;
    if (!player || !ReadAny(player + 0x4E, &kind)) return 0;
    std::uint32_t obj = CopyBladeWeaponOf(kind, item);  // checks the item: it comes from the other PC
    if (!obj || obj > 0x7FFF || obj == CopyBladeWeaponOf(kind, ours) || !entryOf(obj)) return 0;
    return obj;
}

// 5.35: the other player's object for a body or close-up stand-in in their form (L2193): the form's body (form 0 its
// base, the resolver's own fallback) or the close-up at kPartyTable +0x26 (+2 per form 1-6). 0 = the stand-in already
// resolves to it here (each row on its own: Anti's close-up is the base one), or no such object. `form` is checked.
// Roxas branch: a body or close-up is the other player's character, its twin row (solo_copy.cpp), never ours.
std::uint32_t PeerFormObject(std::int16_t standIn, int form) {
    std::uintptr_t exe = ExeBase();
    auto entryOf = reinterpret_cast<std::uintptr_t(__fastcall*)(std::uint32_t)>(exe + game::kObjectEntry);
    std::uint32_t obj = 0;
    if (standIn == kActorSora) {
        auto bodyOf = reinterpret_cast<std::uint16_t(__fastcall*)(int)>(exe + game::kFormObject);  // no bounds check
        obj = bodyOf(form);
        if (!obj) obj = bodyOf(0);
    } else {
        std::uint16_t v = 0;
        if (ReadAny(exe + game::kPartyTable + 0x26 + (form >= 1 ? 2 * form : 0), &v) && !v)
            ReadAny(exe + game::kPartyTable + 0x26, &v);
        obj = v;
    }
    std::uint32_t twin = obj && obj <= 0x7FFF ? SoloCopySceneTwinOf(obj) : obj;  // the body's or the close-up's
    if (twin != obj) return twin;
    if (!obj || obj > 0x7FFF) return 0;
    std::uintptr_t theirs = entryOf(obj);
    return theirs && theirs != entryOf(static_cast<std::uint32_t>(standIn)) ? obj : 0;
}

// Their form at the scene's start: from the other PC, so a byte past Anti (6) means no change. A scene whose kind (its evtp
// row, +2 bit 0) takes Anti Form off does so after this and before its actors are made, in both games: they see
// themselves in the base look, while their last pose still says Anti (TODO 5.39).
void PeerForms(std::uintptr_t request) {
    g_peerBody = g_peerCloseUp = 0;
    PeerPose pose{};
    if (!AvatarLinkPeerLast(pose)) return;
    if (pose.form > 6) {
        Log("cutscene twin: the other player's form byte %u is no form we know: both Soras keep the game's look", pose.form);
        return;
    }
    std::uintptr_t kind = 0;
    std::uint8_t bits = 0;
    const bool antiOff = pose.form == 6 && ReadAny(request - 0x18, &kind) && kind && ReadAny(kind + 2, &bits) && (bits & 1);
    if (antiOff) Log("cutscene twin: the other player's Anti Form ends as this scene starts: their base look (TODO 5.39)");
    const int form = antiOff ? 0 : pose.form;
    g_peerBody = PeerFormObject(kActorSora, form);
    g_peerCloseUp = PeerFormObject(kActorSoraH, form);
}

// True if a SetActor of the scene names `obj` already: the play command finds a row's motions by its object, first row
// first (L2195), so a rewritten row would find that other actor's.
bool NamesObject(const std::uint8_t* src, std::size_t len, std::uint32_t obj) {
    for (std::size_t at = 0; at < len; at += U16(src + at))
        if (U16(src + at + 2) == kSetActor && U16(src + at) >= 8 && S16(src + at + 4) == static_cast<int>(obj)) return true;
    return false;
}

// 5.20a: the scene's own command just added at `at`, changed for the other player's Keyblade: the holder's SetActor
// names its object; a CacheClear asks again for the holder's files when it asks for the original's; a ReadAssets block
// reading the original's files reads the holder's too (nested items {u16 type, u16 size} from +0x0C, their count at
// +4; OpenKH Event.cs). Returns the ReadActors added.
std::uint32_t BladeEdit(std::vector<std::uint8_t>& out, std::size_t at) {
    std::uint8_t* cmd = out.data() + at;
    std::uint16_t size = U16(cmd), type = U16(cmd + 2);
    if (type == kSetActor && size >= 8) {
        for (int i = 0; i < g_bladeCount; ++i)
            if (g_blades[i].holder == g_blades[i].of && S16(cmd + 6) == g_blades[i].of)
                PutS16(cmd + 4, static_cast<std::int16_t>(g_blades[i].obj));
        return 0;
    }
    if (type == kCacheClear && size >= 6 + kPutIds) {  // the twin's too: in the friend's game it reads the stand-in below
        for (int i = 0; i < g_bladeCount; ++i)
            cmd[6 + g_blades[i].holder] = cmd[6 + g_blades[i].twin] = cmd[6 + g_blades[i].of];
        return 0;
    }
    if (type != kReadAssets || size < 0x0C) return 0;
    std::vector<std::uint8_t> extra;
    std::uint32_t added = 0;
    int count = S16(cmd + 4), n = 0;
    std::size_t p = 0x0C;
    for (; n < count && p + 4 <= size; ++n) {
        std::uint16_t itemType = U16(cmd + p), itemSize = U16(cmd + p + 2);
        if (itemSize < 4 || (itemSize & 1) || p + itemSize > size) return 0;  // not the layout we know: left as is
        for (int i = 0; itemType == kReadActor && itemSize >= 8 && i < g_bladeCount; ++i) {
            const Blade& b = g_blades[i];
            if (S16(cmd + p + 4) != b.standIn || S16(cmd + p + 6) != b.of) continue;
            // The holder reads the other's object. In the friend's game (the holder is the original) the twin keeps the
            // stand-in and reads it under its own id: a CacheClear asks again only by the rows' objects, and the
            // original's now names the other's (session 94 skeptic).
            for (int k = 0; k < (b.holder == b.of ? 2 : 1); ++k) {
                std::size_t e = extra.size();
                extra.insert(extra.end(), cmd + p, cmd + p + itemSize);
                PutS16(extra.data() + e + 4, static_cast<std::int16_t>(k ? b.standIn : b.obj));
                PutS16(extra.data() + e + 6, k ? b.twin : b.holder);
                ++added;
            }
        }
        p += itemSize;
    }
    if (n != count || !added || size + extra.size() > 0x7FFE) return 0;
    PutS16(cmd, static_cast<std::int16_t>(size + extra.size()));
    PutS16(cmd + 4, static_cast<std::int16_t>(count + added));
    out.insert(out.begin() + static_cast<std::ptrdiff_t>(at + p), extra.begin(), extra.end());
    return added;
}

// Builds the script with the twin. False (why = the reason) if the scene has no Sora or isn't safe to change.
bool BuildTwinScript(const std::uint8_t* src, std::vector<std::uint8_t>& out, const char*& why) {
    // Pass 1: the length, the scene's actors, the Sora and Keyblade actors.
    std::size_t len = 0;
    int maxId = -1, actors = 0;
    char scene[24] = {};
    std::memcpy(scene, src + 10, 20);  // as the game: the name in the scene's first command
    int closeUps = 0;  // who the close-ups show: 0 both, 1 Sora, 2 Roxas
    for (const Move& m : g_moves)
        if (Names(m, scene, kCloseUp)) closeUps = m.from;
    Placed line;
    const bool twinMove = FindMoves(scene, "roxas", kSideStepMove, 0, line), soraMove = FindMoves(scene, "sora", kNoMove, 0, line);
    std::vector<int> picked;  // Sora's close-ups, when closeUps names one player
    int others = 0, paths = 0;  // the scene's other actors with a line of their own; its path commands
    g_placed.clear();
    g_placedFrame = -1;
    int soras[kMaxTwins], soraCount = 0, carpets[kMaxTwins], carpetCount = 0, carpetTwins = 0;
    bool sora = false;
    g_twinCount = 0;
    g_fxCount = 0;
    g_fxSkipped = 0;
    g_bladeCount = 0;
    g_owns.clear();
    for (;;) {
        if (len + 4 > kMaxScript) return why = "no end found", false;
        std::uint16_t size = U16(src + len);
        if (size == 0) break;
        if (size < 4 || (size & 1)) return why = "odd command size", false;
        if (U16(src + len + 2) == kSetActor && size >= 8) {
            int obj = S16(src + len + 4), id = S16(src + len + 6);
            ++actors;
            if (id > maxId) maxId = id;
            const char* name = ObjName(obj);
            bool soraObj = IsSora(name);
            if (soraObj && soraCount < kMaxTwins) soras[soraCount++] = id;
            if (IsCarpet(name) && carpetCount < kMaxTwins) carpets[carpetCount++] = id;
            const bool closeUp = soraObj && IsCloseUp(name);
            if (closeUp && closeUps) picked.push_back(id);
            if (!soraObj && !IsKeyblade(name) && FindMoves(scene, name, kNoMove, id, line)) g_placed.push_back(line), ++others;
            if (closeUp && closeUps == 2) g_placed.push_back({id, kOutOfSight, {}, {}, 0.0f, nullptr});
            else if ((soraObj || IsKeyblade(name)) && FindMoves(scene, "sora", kNoMove, id, line)) g_placed.push_back(line);
            if (soraObj || IsKeyblade(name)) {
                if (g_twinCount == kMaxTwins) return why = "too many Sora actors", false;
                sora = sora || soraObj;
                g_twins[g_twinCount++] = {static_cast<std::int16_t>(id), 0};
                // A Sora row the scene names itself (Pride Lands' lion, F731): the other player's is its twin row
                // (Roxas in the host's game, Sora in the client's, whose names are swapped), when installed.
                std::uint32_t twinRow = soraObj && obj > 0 ? SoloCopySceneTwinOf(static_cast<std::uint32_t>(obj)) : 0;
                std::uint32_t peer = obj == kSoraWeapon ? g_peerBlade : obj == kActorSora ? g_peerBody
                                   : obj == kActorSoraH ? g_peerCloseUp
                                   : twinRow != static_cast<std::uint32_t>(obj) ? twinRow : 0;
                if (peer)
                    g_blades[g_bladeCount++] = {static_cast<std::int16_t>(id), 0, 0, static_cast<std::int16_t>(obj), peer,
                                                false};
            }
        }
        if (U16(src + len + 2) == kSpline) ++paths;
        len += size;
    }
    if (!sora) return why = "no Sora in this scene", false;
    for (int k = 0; k < carpetCount; ++k)  // Sora's carpet: twinned with the same side step, under the twin (TODO 5.38)
        if (g_twinCount < kMaxTwins && AtSorasSpot(src, len, carpets[k], soras, soraCount)) {
            g_twins[g_twinCount++] = {static_cast<std::int16_t>(carpets[k]), 0};
            ++carpetTwins;
        }
    if (actors + g_twinCount > kMaxSceneActors) return why = "the scene's actor table would be full", false;
    for (int i = 0; i < g_twinCount; ++i) g_twins[i].id = static_cast<std::int16_t>(maxId + 1 + i);
    for (int i = 0; i < g_twinCount; ++i) {
        const int of = g_twins[i].of;
        FindMoves(scene, "roxas", kSideStepMove, g_twins[i].id, line);
        for (int id : picked)  // Roxas alone, in Sora's own spot, or out of sight
            if (id == of) line = {g_twins[i].id, closeUps == 1 ? kOutOfSight : kNoMove, {}, {}, 0.0f, nullptr};
        g_placed.push_back(line);
    }
    bool host = AvatarLinkIsHost();
    int kept = 0;
    for (int i = 0; i < g_bladeCount; ++i)
        if (NamesObject(src, len, g_blades[i].obj))
            Log("cutscene twin: the scene names object %#x itself: actor %d keeps the game's look", g_blades[i].obj,
                g_blades[i].of);
        else
            g_blades[kept++] = g_blades[i];
    g_bladeCount = kept;
    for (int i = 0; i < g_bladeCount; ++i) {
        int twin = TwinOf(g_blades[i].of);
        if (twin < 0 || twin >= kPutIds) {
            g_bladeCount = 0;  // no CacheClear byte for the twin: off, in both games alike
        } else {
            g_blades[i].twin = static_cast<std::int16_t>(twin);
            g_blades[i].holder = host ? g_blades[i].twin : g_blades[i].of;
        }
    }
    if (g_fxOn) PickFxTwins(src, len);
    for (int i = 0; i < soraCount; ++i) {
        bool closeUp = false;
        for (std::size_t at = 0; at < len; at += U16(src + at))
            if (U16(src + at + 2) == kSetActor && U16(src + at) >= 8 && S16(src + at + 6) == soras[i]) closeUp = IsCloseUp(ObjName(S16(src + at + 4)));
        FindOwns(src, len, scene, soras[i], TwinOf(soras[i]), closeUp);
    }

    // Pass 2: every command, and after each one that names a Sora/Keyblade actor or one of their effects, its twin's
    // copy.
    out.clear();
    out.reserve(len * 2 + 2);
    std::uint32_t added = 0, splines = 0, held = 0, effects = 0, readActors = 0, ownReads = 0;
    bool inHand[kMaxTwins] = {};  // by twin slot: its Keyblade is held, so its position is an offset from the hand
    for (std::size_t at = 0; at < len;) {
        const std::uint8_t* cmd = src + at;
        std::uint16_t size = U16(cmd), type = U16(cmd + 2);
        std::size_t own = out.size();
        out.insert(out.end(), cmd, cmd + size);
        if (g_bladeCount) readActors += BladeEdit(out, own);
        if (!g_owns.empty()) ownReads += OwnReads(src, len, out, own);
        int field = type == kSetActor ? 6 : ActorField(cmd);
        int twin = field >= 0 && field + 2 <= size ? TwinOf(S16(cmd + field)) : -1;
        if (field >= 0 && field + 2 <= size && (twin < 0 || !inHand[twin - g_twins[0].id]))
            if (Placed* p = PlacedOf(S16(cmd + field))) PlaceCommand(out.data() + own, *p);
        int fxField = EffectField(cmd);
        int fxTwin = fxField >= 0 ? FxTwinOf(S16(cmd + fxField)) : -1;
        if (fxTwin >= 0) {
            std::size_t c = out.size();
            out.insert(out.end(), cmd, cmd + size);
            std::uint8_t* copy = out.data() + c;
            PutS16(copy + fxField, static_cast<std::int16_t>(fxTwin));
            if (type == kAttach) PutS16(copy + 8, static_cast<std::int16_t>(TwinOf(S16(cmd + 8))));  // on the twin
            ++effects;
        } else if (twin >= 0 && type == kSpline && (!g_pathsOn || paths >= kPathRows)) {
            ++splines;
        } else if (twin >= 0) {
            if (type == kSpline) ++paths;
            std::size_t c = out.size();
            out.insert(out.end(), cmd, cmd + size);
            std::uint8_t* copy = out.data() + c;
            PutS16(copy + field, static_cast<std::int16_t>(twin));
            for (int i = 0; type == kSetActor && i < g_bladeCount; ++i)
                if (g_blades[i].holder == twin) PutS16(copy + 4, static_cast<std::int16_t>(g_blades[i].obj));
            bool ours = false;  // a play of Sora's in the middle of a line of ours
            for (Own& o : g_owns) {
                if (type != kPlay || o.twin != twin) continue;
                if (S16(cmd + 4) == o.line.from) o.at = c;
                ours = ours || (S16(cmd + 4) > o.line.from && S16(cmd + 4) < o.line.to);
            }
            if (ours) {
                out.resize(c);
                at += size;
                continue;
            }
            bool aside = !inHand[twin - g_twins[0].id];
            if (type == kAttach) {
                // The twin's Keyblade in the twin's hand. A holder with no twin (Roxas, a form's close-up) holds both.
                int holder = TwinOf(S16(cmd + 8));
                if (holder >= 0) PutS16(copy + 8, static_cast<std::int16_t>(holder));
                inHand[twin - g_twins[0].id] = true;
                for (Placed& p : g_placed) p.held = p.held || p.id == twin || p.id == S16(cmd + field);
                ++held;
            }
            if (Placed* p = aside ? PlacedOf(twin) : nullptr) PlaceCommand(copy, *p);
            // One player in the close-up needs one carpet: the twin's would hover empty beside it.
            if (twin - g_twins[0].id >= g_twinCount - carpetTwins && WithCloseUp(src, len, cmd, picked))
                Place(copy, 0x08, -1, 0x18, kOutOfSight);
            ++added;
        }
        at += size;
    }
    out.push_back(0);
    out.push_back(0);
    Log("cutscene twin: scene '%.20s': %d Sora/Keyblade actors twinned (ids %d..%d), %u commands added (%u Keyblade "
        "holds), %u spline moves not copied; %d effects twinned, %u effect commands added",
        reinterpret_cast<const char*>(src + 10), g_twinCount, g_twins[0].id, g_twins[g_twinCount - 1].id, added, held,
        splines, g_fxCount, effects);
    for (Placed& p : g_placed) p.now = &MoveAt(p, 0);  // g_placed grows no more: the pointers stay good for the scene
    if (twinMove || soraMove || others || closeUps)
        Log("cutscene moves: scene '%s': %s%s%d other actors moved by hand%s", scene, twinMove ? "Roxas, " : "",
            soraMove ? "Sora, " : "", others,
            closeUps == 1 ? "; close-ups show Sora only" : closeUps == 2 ? "; close-ups show Roxas only" : "");
    for (const Own& o : g_owns)
        Log("cutscene animation: twin %d plays %s from %d to %d%s; %u loads added in all", o.twin, o.line.path, o.line.from, o.line.to,
            o.asked ? "" : " (no block to load it in)", ownReads);
    if (carpetTwins)
        Log("cutscene twin: Sora's carpet twinned (%d actor%s, the last of the ids above; TODO 5.38)", carpetTwins,
            carpetTwins > 1 ? "s" : "");
    for (int i = 0; i < g_bladeCount; ++i) {
        const Blade& b = g_blades[i];
        Log("cutscene twin: the other player's %s (object %#x) held by actor %d (%s, for actor %d's object %#x)",
            b.standIn == kSoraWeapon ? "Keyblade" : b.standIn == kActorSora ? "form body"
            : b.standIn == kActorSoraH ? "form close-up" : "body", b.obj,
            b.holder, ObjName(static_cast<int>(b.obj)), b.of, static_cast<unsigned>(b.standIn));
    }
    if (g_bladeCount) Log("cutscene twin: %u ReadActors added for the other player's objects", readActors);
    return true;
}

// Switches off the twins' commands from `from` on (the walker skips type kNoOp).
void TwinsOff(std::uintptr_t from, const char* why) {
    if (g_twinsOff) return;
    g_twinsOff = true;
    std::vector<std::uint8_t>& s = g_scripts[g_current];
    auto base = reinterpret_cast<std::uintptr_t>(s.data());
    std::size_t at = from >= base && from < base + s.size() ? from - base : s.size();
    std::uint32_t n = 0;
    while (at + 4 <= s.size()) {
        std::uint8_t* cmd = s.data() + at;
        std::uint16_t size = U16(cmd);
        if (size == 0) break;
        int field = ActorField(cmd);  // a copied hold names the twin Keyblade, so it is switched off too
        int fxField = EffectField(cmd);
        if ((field >= 0 && field + 2 <= size && IsTwinId(S16(cmd + field))) ||
            (fxField >= 0 && IsFxTwinId(S16(cmd + fxField)))) {
            PutS16(cmd + 2, static_cast<std::int16_t>(kNoOp));
            ++n;
        }
        at += size;
    }
    Log("cutscene twin: switched off for the rest of this scene (%s); %u commands skipped", why, n);
}

// ---- Research trace (KH2COOP_TWIN_TRACE=1, off by default; sessions 21-22, TODO 5.12: it found why the twin
// didn't move, VERIFIED_OFFSETS 'Cutscene twin froze') ----
// Logs every SeqPlayAnimation / SeqActorPosition on a Sora actor or its twin (position, motion pointer and clock
// before and after the game's handler), and puts hardware write watches (DR0..DR3, armed when the scene's first
// twin is created) on the twin's and Sora's motion pointer (actor+0x170 = motion controller +0x18) and position x
// (actor+0x670), counting each writing instruction with its callers.
constexpr std::uintptr_t kActorPositionCmd = 0x2D0BD0;  // SeqActorPosition (command, task)
constexpr std::uint8_t kActorPositionBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x48,
                                                0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x50};
bool g_trace = false;
PFN_Command g_realActorPosition = nullptr;
std::uint32_t g_traceFrame = 0, g_traceArmFrame = 0;
std::uintptr_t g_traceAddr[4] = {};
const char* const kTraceName[4] = {"twin motion ptr", "twin pos x", "Sora motion ptr", "Sora pos x"};
const std::uint8_t kTraceLen[4] = {8, 4, 8, 4};
volatile bool g_traceArmed = false;
struct TraceHit {
    std::uint8_t slot;
    std::uint32_t rip, caller[3], count, first, last;
    std::uint64_t value;
};
TraceHit g_traceHits[64];
volatile LONG g_traceHitCount = 0;
std::uint32_t g_traceShown[64] = {};

std::uintptr_t SceneActor(int id) {
    int* row = reinterpret_cast<PFN_FindSceneActor>(ExeBase() + game::kFindSceneActor)(id);
    return row ? reinterpret_cast<PFN_DecodeHandle>(ExeBase() + game::kDecodeHandle)(static_cast<std::uint32_t>(row[2])) : 0;
}

LONG CALLBACK OnTraceException(EXCEPTION_POINTERS* info) {
    CONTEXT* c = info->ContextRecord;
    if (!g_traceArmed || info->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(c->Dr6 & 0xF))
        return EXCEPTION_CONTINUE_SEARCH;
    int slot = 0;
    while (!(c->Dr6 & (1ull << slot))) ++slot;
    c->Dr6 = 0;
    std::uintptr_t exe = ExeBase();
    auto rva = [exe](std::uintptr_t v) -> std::uint32_t {
        return v > exe && v < exe + game::kTextEnd ? static_cast<std::uint32_t>(v - exe) : 0;
    };
    std::uint32_t rip = rva(c->Rip), callers[3] = {};
    auto* stack = reinterpret_cast<const std::uintptr_t*>(c->Rsp);
    for (int i = 0, n = 0; i < 64 && n < 3; ++i)
        if (std::uint32_t r = rva(stack[i])) callers[n++] = r;
    std::uint64_t value = 0;
    std::memcpy(&value, reinterpret_cast<const void*>(g_traceAddr[slot]), kTraceLen[slot]);
    LONG count = g_traceHitCount;
    for (LONG i = 0; i < count; ++i) {
        TraceHit& h = g_traceHits[i];
        if (h.slot == slot && h.rip == rip && h.caller[0] == callers[0] && h.caller[1] == callers[1]) {
            ++h.count;
            h.last = g_traceFrame;
            h.value = value;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    if (count < 64) {
        g_traceHits[count] = {static_cast<std::uint8_t>(slot), rip, {callers[0], callers[1], callers[2]}, 1,
                              g_traceFrame, g_traceFrame, value};
        InterlockedIncrement(&g_traceHitCount);
    }
    return EXCEPTION_CONTINUE_EXECUTION;
}

DWORD WINAPI TraceArmThread(LPVOID target) {
    HANDLE thread = static_cast<HANDLE>(target);
    if (SuspendThread(thread) == static_cast<DWORD>(-1)) return 1;
    CONTEXT c {};
    c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    if (GetThreadContext(thread, &c)) {
        DWORD64* dr = &c.Dr0;
        c.Dr7 = 0;
        for (int i = 0; i < 4; ++i) {
            dr[i] = g_traceArmed ? g_traceAddr[i] : 0;
            // Li enable, RWi = 01 (write), LENi = 10 (8 bytes) or 11 (4 bytes).
            if (dr[i])
                c.Dr7 |= (1ull << (2 * i)) | (1ull << (16 + 4 * i)) | ((kTraceLen[i] == 8 ? 2ull : 3ull) << (18 + 4 * i));
        }
        c.Dr6 = 0;
        SetThreadContext(thread, &c);
    }
    ResumeThread(thread);
    return 0;
}

void* g_traceVeh = nullptr;

// Our handler must run first: a watch hit inside a scene handler is dispatched on the walker fiber's small stack,
// and the .NET runtime's handler (clr.dll, added after ours) probes so much stack that the game died with a stack
// overflow at the first hit (bench 2026-10-10). Ours returns at once.
void TraceHandlerFirst() {
    if (g_traceVeh) RemoveVectoredExceptionHandler(g_traceVeh);
    g_traceVeh = AddVectoredExceptionHandler(1, OnTraceException);
}

// Game thread only (the walker's fiber runs on it; debug registers belong to the thread, not the fiber).
void TraceArm(bool on) {
    if (on) TraceHandlerFirst();
    g_traceArmed = on;
    HANDLE self = nullptr;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &self,
                    THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, 0);
    HANDLE helper = CreateThread(nullptr, 0, TraceArmThread, self, 0, nullptr);
    if (helper) {
        WaitForSingleObject(helper, 1000);
        CloseHandle(helper);
    }
    CloseHandle(self);
}

void TraceLogHits(const char* when) {
    LONG count = g_traceHitCount;
    bool header = false;
    for (LONG i = 0; i < count; ++i) {
        const TraceHit& h = g_traceHits[i];
        if (h.count == g_traceShown[i]) continue;
        if (!header) Log("twin trace: writers (%s, frame %u):", when, g_traceFrame);
        header = true;
        Log("  %s after exe+0x%X, from exe+0x%X <- 0x%X <- 0x%X: x%u (frames %u-%u), last value 0x%llX",
            kTraceName[h.slot], h.rip, h.caller[0], h.caller[1], h.caller[2], h.count, h.first, h.last,
            static_cast<unsigned long long>(h.value));
        g_traceShown[i] = h.count;
    }
}

void TraceState(char* out, std::size_t size, std::uintptr_t actor) {
    if (!actor) {
        std::snprintf(out, size, "no actor");
        return;
    }
    __try {
        const float* pos = reinterpret_cast<const float*>(actor + game::kActorPlace);
        std::snprintf(out, size, "pos (%.0f, %.0f, %.0f) motion 0x%llX clock %.1f", pos[0], pos[1], pos[2],
                      static_cast<unsigned long long>(*reinterpret_cast<const std::uint64_t*>(actor + 0x170)),
                      *reinterpret_cast<const float*>(actor + 0x19C));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::snprintf(out, size, "unreadable");
    }
}

bool IsTraced(int id) { return g_trace && g_twinCount && (TwinOf(id) >= 0 || IsTwinId(id)); }

// Runs the handler and logs the actor before (when the walker reaches the command, maybe before its frame)
// and after (when the handler is done, at or after its frame).
void TracedCall(PFN_Command real, const char* what, std::uintptr_t cmd, std::uintptr_t task, int id, int frame) {
    char before[128], after[128];
    std::uint32_t f0 = *reinterpret_cast<const std::uint32_t*>(ExeBase() + game::kSceneFrame);
    std::uintptr_t a0 = SceneActor(id);
    TraceState(before, sizeof(before), a0);
    real(cmd, task);
    std::uint32_t f1 = *reinterpret_cast<const std::uint32_t*>(ExeBase() + game::kSceneFrame);
    std::uintptr_t a1 = SceneActor(id);
    TraceState(after, sizeof(after), a1);
    Log("twin trace: %s id %d frame %d (scene frame %u -> %u): actor 0x%llX %s -> actor 0x%llX %s", what, id, frame,
        f0, f1, static_cast<unsigned long long>(a0), before, static_cast<unsigned long long>(a1), after);
}

void __fastcall HookActorPosition(std::uintptr_t cmd, std::uintptr_t task) {
    int id = *reinterpret_cast<const std::int16_t*>(cmd + 0x24);
    if (!IsTraced(id)) {
        g_realActorPosition(cmd, task);
        return;
    }
    TracedCall(g_realActorPosition, "position", cmd, task, id, *reinterpret_cast<const std::int16_t*>(cmd + 0x26));
}

std::uint64_t __fastcall HookStart(std::uintptr_t script, std::uint64_t a2, std::uint64_t a3, std::uint64_t a4,
                                   std::uint64_t a5, std::uint32_t a6, std::uint32_t a7) {
    if (g_traceArmed) {
        TraceArm(false);
        TraceLogHits("next scene, watch off");
    }
    if (g_sceneLog && script) {  // research log (TODO 5.16): which scene starts, from where
        char chain[200];
        CallerChain(chain, sizeof(chain), 0);
        auto now = reinterpret_cast<const std::uint8_t*>(ExeBase() + game::kNow);
        Log("scene log: cutscene '%.20s' starts in 0x%02X/0x%02X programs %u/%u/%u; from %s",
            reinterpret_cast<const char*>(script + 10), now[0], now[1], *reinterpret_cast<const std::uint16_t*>(now + 4),
            *reinterpret_cast<const std::uint16_t*>(now + 6), *reinterpret_cast<const std::uint16_t*>(now + 8), chain);
    }
    __try {
        if (script) SharedMoveOnScene(reinterpret_cast<const char*>(script + 10));
        if (script) ReactionSyncOnScene(reinterpret_cast<const char*>(script + 10));
        GrabSyncOnScene(script, static_cast<std::uintptr_t>(a2), static_cast<std::uintptr_t>(a4));  // research
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    std::uintptr_t use = script;
    __try {
        std::uint32_t age = AvatarLinkPeerAgeMs();
        g_bladeCount = 0;
        g_placed.clear();
        g_owns.clear();
        if (script && age < kPeerFreshMs) {
            g_peerBlade = PeerBladeObject();
            PeerForms(static_cast<std::uintptr_t>(a2));
            LoadMoves();
            int next = g_current ^ 1;
            const char* why = nullptr;
            if (BuildTwinScript(reinterpret_cast<const std::uint8_t*>(script), g_scripts[next], why)) {
                g_current = next;
                g_twinsOff = false;
                use = reinterpret_cast<std::uintptr_t>(g_scripts[next].data());
            } else {
                g_twinCount = g_fxCount = g_bladeCount = 0;
                g_placed.clear();
                Log("cutscene twin: scene '%.20s' left as is (%s)", reinterpret_cast<const char*>(script + 10), why);
            }
        } else {
            g_twinCount = g_fxCount = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_twinCount = g_fxCount = g_bladeCount = 0;
        g_placed.clear();
        g_owns.clear();
        use = script;
        Log("cutscene twin: exception while reading the scene's script; left as is");
    }
    return g_realStart(use, a2, a3, a4, a5, a6, a7);
}

// TODO 5.42: each scene frame, the game's own path step. An actor it just placed on a path gets its move; one whose shot
// begins between two place commands gets the difference. The actor comes from the scene's own table through its handle
// each frame, so a gone one is null; none is kept.
constexpr std::uintptr_t kPathStep = 0x2D7850;
constexpr std::uint8_t kPathStepBytes[] = {0x48, 0x83, 0xEC, 0x58, 0x48, 0x83, 0x3D, 0x64, 0xDB, 0x88, 0x00, 0x00};
using PFN_PathStep = void(__fastcall*)();
PFN_PathStep g_realPathStep = nullptr;

bool ReadPlace(std::uintptr_t actor, float* at) {
    return ReadAny(actor + game::kActorPlace, at) && ReadAny(actor + game::kActorPlace + 4, at + 1) &&
           ReadAny(actor + game::kActorPlace + 8, at + 2);
}
void PutActor(std::uintptr_t actor, float along, const Move& off, const Move& on) {
    constexpr float kDegree = 3.14159265f / 180.0f;
    float at[4] = {0.0f, 0.0f, 0.0f, 1.0f}, facing = 0.0f;
    if (!ReadPlace(actor, at) || !ReadAny(actor + 0x68C, &facing)) return;
    Shift(at, along, off, -1.0f);
    Shift(at, along, on, 1.0f);
    reinterpret_cast<void(__fastcall*)(std::uintptr_t, const float*)>(ExeBase() + game::kPlace)(actor, at);
    if (on.turn != off.turn)
        reinterpret_cast<void(__fastcall*)(std::uintptr_t, float)>(ExeBase() + game::kSetFacing)(
            actor, facing + (on.turn - off.turn) * kDegree);
}
// The scene's motion entries (F1533) and animation slots (F97). An entry of ours gets '#' for its path's first letter as
// soon as it's asked for: the play command finds a motion by its path, so Sora's own play of the same file could take ours,
// and the game would free it under him. Nobody else reads the path (exe+0x2CE760 has one caller).
constexpr std::uintptr_t kSceneMotions = 0xB653D0;  // -> 0x80 entries of 0x80 bytes: +0 type (1 motion), +4 state (3 loaded), +0xC actor, +0x18 data, +0x3C path
constexpr std::uintptr_t kSceneSlots = 0xB653D8;    // -> 0x40 slots of 0x38 bytes: +0 object (-1 free), +4 actor, +0x10 entry
constexpr std::uintptr_t kStartMotion = 0x3C8730;   // (actor+0x158, data, blend, start), both in 60ths; as the play command's end
constexpr std::uintptr_t kScenePool = 0xB65548;     // the scene's memory: +0x10 its first node {next, prev, u8 used, +0x14 u32 size}
bool IsOwnTwin(int id) {
    for (const Own& o : g_owns)
        if (o.twin == id) return true;
    return false;
}
void MarkOwnLoads() {
    const auto entries = ReadExe<std::uintptr_t>(kSceneMotions);
    for (std::uintptr_t e = entries; entries && e < entries + 0x80 * 0x80; e += 0x80)
        if (ReadAt<std::int32_t>(e) == 1 && ReadAt<std::int32_t>(e + 4) != 0 && IsOwnTwin(ReadAt<std::int32_t>(e + 0xC)) &&
            ReadAt<char>(e + 0x3C) == 'a')
            *reinterpret_cast<char*>(e + 0x3C) = '#';
}
// Its loaded entry, or 0. A file the game doesn't have counts as loaded too, with empty data: only a "BAR" is played (F1534).
std::uintptr_t OwnEntry(const Own& o) {
    const auto entries = ReadExe<std::uintptr_t>(kSceneMotions);
    for (std::uintptr_t e = entries; entries && e < entries + 0x80 * 0x80; e += 0x80)
        if (ReadAt<std::int32_t>(e) == 1 && ReadAt<std::int32_t>(e + 4) == 3 && ReadAt<std::int32_t>(e + 0xC) == o.twin &&
            std::strcmp(reinterpret_cast<const char*>(e + 0x3D), o.line.path + 1) == 0 &&
            (ReadAt<std::uint32_t>(ReadAt<std::uintptr_t>(e + 0x18)) & 0xFFFFFF) == 0x524142)
            return e;
    return 0;
}
// The game takes a walk's way out of the pose and puts it into the actor's place, step by step (the motion's root, F1536).
// With the flag at the root's +0xC at 0 it does neither: the body walks, the place stays, as the editor has it. Every
// ReadMotion loads its own copy of the file, so Sora's play of the same one keeps its root.
bool StayInPlace(std::uintptr_t data) {
    for (int i = 0; i < ReadAt<std::int32_t>(data + 4); ++i) {
        const std::uintptr_t item = data + 0x10 * (i + 1);
        if (ReadAt<std::uint16_t>(item) != 9) continue;  // BAR: the motion
        const std::uintptr_t motion = reinterpret_cast<PFN_DecodeHandle>(ExeBase() + game::kDecodeHandle)(ReadAt<std::uint32_t>(item + 8));
        const auto head = motion ? ReadAt<std::uintptr_t>(motion + 8) : 0;
        std::int32_t root = 0;
        if (!head || !ReadAny(head + 0x2C, &root) || root <= 0) return false;
        *reinterpret_cast<std::int32_t*>(head + root + 0xC) = 0;
        return true;
    }
    return false;
}
// How far the motion an actor plays has carried its place and facing by now: nothing in a blend, nor before its first step.
Move Carried(std::uintptr_t actor) {
    Move m = kNoMove;
    if (ReadAt<std::uint32_t>(actor + game::kActorMotionFlags) & 1) return m;
    m.side = -ReadAt<float>(actor + 0x244), m.up = -ReadAt<float>(actor + 0x248), m.forward = -ReadAt<float>(actor + 0x24C);
    m.turn = ReadAt<float>(actor + 0x250) * 180.0f / 3.14159265f;
    return m;
}
std::uintptr_t SlotOf(int id) {
    const auto slots = ReadExe<std::uintptr_t>(kSceneSlots);
    for (std::uintptr_t s = slots; slots && s < slots + 0x40 * 0x38; s += 0x38)
        if (ReadAt<std::int32_t>(s) != -1 && ReadAt<std::int32_t>(s + 4) == id) return s;
    return 0;
}
// The place the game puts an actor back to each time the loop of its play command comes round (slot +0x24, taken as the play
// starts: +0x34 is 1 until then), from one slot to another or the same, with a move taken off and one put on.
void MoveLoopPlace(std::uintptr_t from, std::uintptr_t to, float along, const Move& off, const Move& on) {
    float at[3];
    if (!from || !to || ReadAt<std::uint8_t>(from + 0x34)) return;
    if (!ReadAny(from + 0x24, at) || !ReadAny(from + 0x28, at + 1) || !ReadAny(from + 0x2C, at + 2)) return;
    Shift(at, along, off, -1.0f);
    Shift(at, along, on, 1.0f);
    std::memcpy(reinterpret_cast<void*>(to + 0x24), at, sizeof(at));
    *reinterpret_cast<float*>(to + 0x30) = 1.0f;
    *reinterpret_cast<std::uint8_t*>(to + 0x34) = 0;
}
// Starts an entry on the twin as the play command does (exe+0x2D2160), at a clock in 60ths. rest: the slot's clock, start
// and the command's own loop, to copy from Sora's slot; 0: from the start, with the motion's own loop.
bool StartEntry(int twin, std::uintptr_t entry, int blend, float clock, std::uintptr_t rest) {
    const std::uintptr_t actor = SceneActor(twin), slot = SlotOf(twin);
    if (!actor || !slot || !entry) return false;
    reinterpret_cast<void(__fastcall*)(std::uintptr_t, std::uintptr_t, float, float)>(ExeBase() + kStartMotion)(
        actor + game::kActorMotCtrl, ReadAt<std::uintptr_t>(entry + 0x18), blend * 2.0f, clock);
    *reinterpret_cast<std::uintptr_t*>(slot + 0x10) = entry;
    *reinterpret_cast<float*>(slot + 0x18) = rest ? ReadAt<float>(rest + 0x18) : -2.0f * blend;
    *reinterpret_cast<float*>(slot + 0x1C) = rest ? ReadAt<float>(rest + 0x1C) : 0.0f;
    *reinterpret_cast<std::uint32_t*>(slot + 0x20) = rest ? ReadAt<std::uint32_t>(rest + 0x20) : 0xFFFFFFFF;
    *reinterpret_cast<std::uint8_t*>(slot + 0x34) = 1;
    return true;
}
// The twin takes up what Sora plays now. Sora's clock still has this frame's step to come and a motion just started takes none
// in it, so it starts one on; after a blend, where he'll be by then (F1525).
bool TakeUpSoras(const Own& o, int blend) {
    const std::uintptr_t sora = SceneActor(o.of), slot = SlotOf(o.of);
    if (!sora || !slot) return false;
    const float clock = ReadAt<float>(sora + game::kActorMotionBlend) > 0.0f ? ReadAt<float>(sora + 0x1A4)
                                                                            : ReadAt<float>(sora + game::kActorMotionClock);  // F1523
    return StartEntry(o.twin, ReadAt<std::uintptr_t>(slot + 0x10), blend, clock + 2.0f * std::max(blend, 1), slot);
}

// Where the twin's place goes, from the one the scene gives it, for his body to stay where it was: `share` of the way
// from the motion before into this one (the game mixes the two bodies; this takes back what the mix moves).
Stand Turned(float side, float forward, float turn) {
    const float r = turn * 3.14159265f / 180.0f;
    return {std::cos(r) * side + std::sin(r) * forward, std::cos(r) * forward - std::sin(r) * side, turn};
}
Stand OwnStand(const Own& o, float share) {
    const PlayLine& l = o.line;
    const Stand from = Turned(l.side - o.was.side, l.forward - o.was.forward, -o.was.turn);  // his body in the motion before
    const float turn = o.was.turn + share * (l.turn - o.was.turn);
    const Stand body = Turned(from.side + share * (l.side0 - from.side), from.forward + share * (l.forward0 - from.forward), turn);
    return {l.side - body.side, l.forward - body.forward, turn};
}
// The line of ours that has a part in a twin's place at a frame, and that part; null: none. After its end it's worked out
// from Sora's a few frames more, for what the two of them start then.
const Own* StandNow(int id, int frame, Stand& s) {
    for (const Own& o : g_owns)
        if (o.twin == id && o.state == Own::kPlays) {
            s = OwnStand(o, o.blend ? std::fmin(1.0f, (frame - o.line.from + 1.0f) / o.blend) : 1.0f);
            return &o;
        }
    for (const Own& o : g_owns)
        if (o.twin == id && o.state == Own::kOver && o.on && frame >= o.line.to && frame <= o.line.to + o.leave + 2) {
            const float left = o.leave > 1 ? std::fmax(0.0f, 1.0f - (frame - o.line.to + 1.0f) / o.leave) : 0.0f;
            s = OwnStand(o, 1.0f);
            s = {s.side * left, s.forward * left, s.turn * left};
            return &o;
        }
    return nullptr;
}

void StartOwn(Own& o, int frame) {
    o.was = {};
    if (const std::uintptr_t actor = o.blend ? SceneActor(o.twin) : 0) {  // out of a walk, or of the line that ends here
        const Move walked = Carried(actor);
        o.was = {walked.side, walked.forward, walked.turn};
        for (const Own& before : g_owns)
            if (before.twin == o.twin && before.line.to == o.line.from && before.on) o.was = OwnStand(before, 1.0f);
    }
    const std::uintptr_t entry = OwnEntry(o);
    o.on = entry && StayInPlace(ReadAt<std::uintptr_t>(entry + 0x18)) && StartEntry(o.twin, entry, o.blend, 0.0f, 0);
    o.state = o.on ? Own::kPlays : Own::kMirrors;
    Log("cutscene animation: scene frame %d: %s on twin %d %s", frame, o.line.path, o.twin, o.on ? "starts" : "isn't loaded: Sora's instead");
}
// Logs the scene memory's largest free piece whenever it's 64 KB smaller than ever: a scene that runs out crashes (L2467).
void PoolRoom(int frame) {
    static std::uint32_t s_piece;
    if (frame <= 1) s_piece = 0xFFFFFFFF;
    std::uint32_t piece = 0;
    std::uintptr_t node = ReadExe<std::uintptr_t>(kScenePool + 0x10);
    for (int i = 0; node && i < 512; ++i) {
        std::uint8_t used = 1;
        std::uint32_t size = 0;
        if (!ReadAny(node + 0x10, &used) || !ReadAny(node + 0x14, &size)) return;
        if (!used && size > piece) piece = size;
        if (!ReadAny(node, &node)) return;
    }
    if (s_piece != 0xFFFFFFFF && piece + 0x10000 > s_piece) return;
    s_piece = piece;
    Log("cutscene animation: scene frame %d: %u KB of scene memory free in one piece", frame, piece >> 10);
}
// Each scene frame: the starts no play of Sora's comes with, and the ends.
void OwnFrame(int frame) {
    for (Own& o : g_owns) {
        if (g_twinsOff) o.state = Own::kOver, o.on = false;
        if (o.state == Own::kWaits && !o.at && frame >= o.line.from) StartOwn(o, frame);
        if ((o.state == Own::kPlays || o.state == Own::kMirrors) && frame >= o.line.to) {
            o.state = Own::kOver;
            if (o.rejoins && o.on)
                Log("cutscene animation: scene frame %d: twin %d %s Sora's animation", frame, o.twin,
                    TakeUpSoras(o, o.leave) ? "takes up" : "can't take up");
        }
        if (o.state == Own::kMirrors) {  // Sora's plays in this stretch aren't in the twin's script
            const std::uintptr_t his = SlotOf(o.of), twins = SlotOf(o.twin);
            if (his && twins && ReadAt<std::uintptr_t>(his + 0x10) != ReadAt<std::uintptr_t>(twins + 0x10)) TakeUpSoras(o, 0);
        }
    }
}
// A twin's place while a line of ours has a part in it, each scene frame from Sora's: the script, a path and his own walks
// move that one. His walk and his lines' move come off; the twin's move, our part and the twin's own walk go on.
void PlaceOwn(const Placed& p, int frame) {
    constexpr float kDegree = 3.14159265f / 180.0f;
    Stand s;
    const Own* o = StandNow(p.id, frame, s);
    const std::uintptr_t sora = o ? SceneActor(o->of) : 0, actor = o ? SceneActor(p.id) : 0;
    float at[4] = {0.0f, 0.0f, 0.0f, 1.0f}, facing = 0.0f;
    if (!sora || !actor || !ReadPlace(sora, at) || !ReadAny(sora + 0x68C, &facing)) return;
    facing /= kDegree;
    const Placed* his = PlacedOf(o->of);
    const Move &off = his ? *his->now : kNoMove, &on = *p.now;
    auto add = [&](const Move& m) { Shift(at, facing, m, 1.0f), facing += m.turn; };
    const Move walked = Carried(sora);
    facing -= walked.turn;
    Shift(at, facing, walked, -1.0f);
    Shift(at, p.along, off, -1.0f);
    Shift(at, p.along, on, 1.0f);
    facing += on.turn - off.turn;
    const float side = on.mirror ? -1.0f : 1.0f;
    add({"", "", side * s.side, s.forward, 0.0f, side * s.turn, 0, 0});
    add(Carried(actor));
    std::uint32_t flags = 1;
    if (ReadAny(actor + 0x120, &flags) && !(flags & 1))
        ReadAny(actor + game::kActorPlace + 4, at + 1);  // on the floor: its own height, not Sora's
    reinterpret_cast<void(__fastcall*)(std::uintptr_t, const float*)>(ExeBase() + game::kPlace)(actor, at);
    reinterpret_cast<void(__fastcall*)(std::uintptr_t, float)>(ExeBase() + game::kSetFacing)(actor, facing * kDegree);
    if (o->state == Own::kOver) MoveLoopPlace(SlotOf(o->of), SlotOf(p.id), p.along, off, on);
}
// Out of sight is far below the map's floor. An actor that has the floor on falls there, 32 a frame at most (F1543), and would
// come back that much too low: undone each step. More than that is the script's own place. shortcut: if the ground rises over
// 115 while it's hidden, it comes back under it, until the script places it; give the twin Sora's height if a scene shows it.
void UndoFall(const Placed& p, std::uintptr_t actor) {
    float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    if (p.held || p.now->up != kOutOfSight.up || !ReadPlace(actor, at) || at[1] <= p.height || at[1] > p.height + 64.0f) return;
    at[1] = p.height;
    reinterpret_cast<void(__fastcall*)(std::uintptr_t, const float*)>(ExeBase() + game::kPlace)(actor, at);
}
void __fastcall HookPaths() {
    std::vector<std::array<float, 3>> was(g_placed.size());
    for (std::size_t i = 0; i < g_placed.size(); ++i)
        if (std::uintptr_t actor = SceneActor(g_placed[i].id)) UndoFall(g_placed[i], actor), ReadPlace(actor, was[i].data());
    g_realPathStep();
    const int frame = ReadExe<std::int32_t>(game::kSceneFrame);
    if (!g_owns.empty()) OwnFrame(frame), PoolRoom(frame);
    for (std::size_t i = 0; i < g_placed.size(); ++i) {
        Placed& p = g_placed[i];
        const Move& on = MoveAt(p, frame);
        bool given = false;  // a place command since the last step, or due now: it has this frame's move in it
        for (const Placed::Given& g : p.given)
            if (g.frame > g_placedFrame && g.frame <= frame) p.along = g.facing, given = true;
        std::uintptr_t actor = SceneActor(p.id);
        std::array<float, 3> is{};
        if (p.held) continue;
        if (actor && ReadPlace(actor, is.data()) && is != was[i]) {  // the game put it on its path in this very call
            float facing = 0.0f;
            ReadAny(actor + 0x68C, &facing);
            p.along = facing * 180.0f / 3.14159265f;
            PutActor(actor, p.along, kNoMove, on);
        } else if (actor && !given && &on != p.now) {
            PutActor(actor, p.along, *p.now, on);
            MoveLoopPlace(SlotOf(p.id), SlotOf(p.id), p.along, *p.now, on);
        }
        bool mirrors = p.whole.mirror != 0;
        for (const Move& m : p.shots) mirrors = mirrors || m.mirror;
        float across = 0.0f;  // the x of its scale (F214): the matrix, and all that's drawn from it, follows its sign
        if (actor && mirrors && ReadAny(actor + 0x30, &across))
            *reinterpret_cast<float*>(actor + 0x30) = on.mirror ? -std::fabs(across) : std::fabs(across);
        p.now = &on;
    }
    if (!g_owns.empty())
        for (const Placed& p : g_placed)
            if (!p.held) PlaceOwn(p, frame);
    for (Placed& p : g_placed)
        if (std::uintptr_t actor = SceneActor(p.id)) ReadAny(actor + game::kActorPlace + 4, &p.height);
    g_placedFrame = frame;
}

// 5.20a's net: the scene's model lookup has no null check (L1988), so an actor about to be made with the other
// player's Keyblade whose model isn't in yet (a later ReadAssets block still loading) is given SORA_WEAPON_R, whose
// files are always in (our Sora's own). The play command waits for its start frame inside the game's handler, after
// this check, so each frame BladeFrame puts the other's back while the actor isn't made yet and its model is in.
bool BladeLoaded(std::uint32_t obj) {
    using PFN_Loaded = bool(__fastcall*)(std::uint32_t, std::uintptr_t);
    return reinterpret_cast<PFN_Loaded>(ExeBase() + game::kObjectLoaded)(obj | 0x40000000u, 0);
}
// 5.35: a room change can revert a form after the scene's start read it (L2192): when their fresh form now resolves to
// ours, the stand-in is right again (its files are always in). Nothing newer, or another form: kept.
bool PeerFormHolds(const Blade& b) {
    PeerPose pose{};
    return b.standIn == kSoraWeapon || !AvatarLinkPeerNow(pose) || pose.form > 6 || PeerFormObject(b.standIn, pose.form);
}
void BladeNet(int id) {
    for (int i = 0; i < g_bladeCount; ++i) {
        Blade& b = g_blades[i];
        if (b.holder != id) continue;
        int* row = reinterpret_cast<PFN_FindSceneActor>(ExeBase() + game::kFindSceneActor)(id);
        if (!row || row[0] != static_cast<int>(b.obj) || DecodeHandle(static_cast<std::uint32_t>(row[2]))) return;
        if (!PeerFormHolds(b)) {
            row[0] = b.standIn;
            Log("cutscene twin: the other player's form changed back to ours since the scene began: actor %d keeps the "
                "game's look", id);
            return;
        }
        if (BladeLoaded(b.obj)) return;
        row[0] = b.standIn;
        b.fellBack = true;
        Log("cutscene twin: the other player's object %#x isn't loaded yet as actor %d's play comes: the game's own look "
            "unless it loads before the actor is made", b.obj, id);
        return;
    }
}
void BladeFrame() {
    for (int i = 0; i < g_bladeCount; ++i) {
        if (!g_blades[i].fellBack) continue;
        Blade& b = g_blades[i];
        int* row = reinterpret_cast<PFN_FindSceneActor>(ExeBase() + game::kFindSceneActor)(b.holder);
        if (!row || row[0] != b.standIn || DecodeHandle(static_cast<std::uint32_t>(row[2]))) {
            b.fellBack = false;  // made already (with the game's own), or not ours any more
            continue;
        }
        if (!BladeLoaded(b.obj)) continue;
        row[0] = static_cast<int>(b.obj);
        b.fellBack = false;
        Log("cutscene twin: the other player's object %#x loaded before actor %d was made: it takes it", b.obj, b.holder);
    }
}

// SeqPlayAnimation for a twin: its first one creates the twin. Check the twin is in the scene's actor
// table first, and catch a failed creation (the game would read the missing actor).
void __fastcall HookPlayAnimation(std::uintptr_t cmd, std::uintptr_t task) {
    int id = -1;
    __try {
        id = g_twinCount ? *reinterpret_cast<const std::int16_t*>(cmd + 0x0E) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        id = -1;
    }
    if (id >= 0 && g_bladeCount) {
        __try {
            BladeNet(id);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_bladeCount = 0;
            Log("cutscene twin: exception in the Keyblade check; the other player's Keyblade off for this scene");
        }
    }
    if (id < 0 || !IsTwinId(id)) {
        if (id >= 0 && IsTraced(id))
            TracedCall(g_realPlayAnimation, "play", cmd, task, id, *reinterpret_cast<const std::int16_t*>(cmd + 4));
        else
            g_realPlayAnimation(cmd, task);
        return;
    }
    if (g_twinsOff) return;
    if (!reinterpret_cast<PFN_FindSceneActor>(ExeBase() + game::kFindSceneActor)(id)) {
        TwinsOff(cmd, "the twin isn't in the scene's actor table");
        return;
    }
    bool existed = SceneActor(id) != 0;
    __try {
        if (g_trace)
            TracedCall(g_realPlayAnimation, "play", cmd, task, id, *reinterpret_cast<const std::int16_t*>(cmd + 4));
        else
            g_realPlayAnimation(cmd, task);  // waits for its frame, unless the scene ends
        const int frame = ReadExe<std::int32_t>(game::kSceneFrame);
        for (Own& o : g_owns)
            if (o.at && cmd == reinterpret_cast<std::uintptr_t>(g_scripts[g_current].data()) + o.at && frame >= o.line.from) StartOwn(o, frame);
        if (const Placed* p = g_owns.empty() ? nullptr : PlacedOf(id); p && !p->held) PlaceOwn(*p, frame);  // this frame's step may be over
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TwinsOff(cmd, "creating the twin failed");
        return;
    }
    int* entry = reinterpret_cast<PFN_FindSceneActor>(ExeBase() + game::kFindSceneActor)(id);
    if (!entry || !reinterpret_cast<PFN_DecodeHandle>(ExeBase() + game::kDecodeHandle)(static_cast<std::uint32_t>(entry[2]))) {
        TwinsOff(cmd, "the twin wasn't created");
        return;
    }
    if (g_trace && !existed && !g_traceArmed) {
        for (int i = 0; i < g_twinCount; ++i) {
            if (g_twins[i].id != id) continue;
            std::uintptr_t twin = SceneActor(id), sora = SceneActor(g_twins[i].of);
            if (!twin || !sora) break;
            g_traceAddr[0] = twin + 0x170;
            g_traceAddr[1] = twin + game::kActorPlace;
            g_traceAddr[2] = sora + 0x170;
            g_traceAddr[3] = sora + game::kActorPlace;
            g_traceArmFrame = g_traceFrame;
            TraceArm(true);
            Log("twin trace: write watch armed on twin id %d (actor 0x%llX) and its original id %d (actor 0x%llX)", id,
                static_cast<unsigned long long>(twin), g_twins[i].of, static_cast<unsigned long long>(sora));
            break;
        }
    }
}

// Whether SeqEffect `kind` may run on effect `id`: the game's lookup (exe+0x2D95A0) and its plays (kind 0
// exe+0x2D9340, kind 5 exe+0x2D92A0) don't check that the id has a row, and the plays write into the actor the row is
// tied to (+0x4C, -1 = none: kind 0 then plays in place, kind 5 reads it anyway) without checking it exists.
bool FxReady(int id, int kind) {
    std::uintptr_t rows = 0, actors = 0;
    if (!ReadAny(ExeBase() + game::kSceneEffects, &rows) || !rows) return false;
    for (int i = 0; i < kEffectRows; ++i) {
        std::uintptr_t row = rows + i * 0x50;
        std::int32_t rowId = -1;
        if (!ReadAny(row + 4, &rowId)) return false;
        if (rowId != id) continue;
        if (kind != 0 && kind != 5) return true;  // kinds 1-3 and 6 look for the playing effect themselves
        std::int16_t tie = -1;
        if (!ReadAny(row + 0x4C, &tie)) return false;
        if (tie == -1) return kind == 0;
        std::uint32_t handle = 0;
        if (tie < 0 || tie >= 0x60 || !ReadAny(ExeBase() + game::kSceneActors, &actors) || !actors ||
            !ReadAny(actors + tie * 40 + 8, &handle))
            return false;
        return reinterpret_cast<PFN_DecodeHandle>(ExeBase() + game::kDecodeHandle)(handle) != 0;
    }
    return false;
}

// SeqEffect: a twin effect's command runs only when FxReady says the game won't write through a missing row or
// actor. Checked when the walker reaches the command, after every command before it has run (one list, in order).
void __fastcall HookEffect(std::uintptr_t cmd, std::uintptr_t task) {
    int id = g_fxCount ? *reinterpret_cast<const std::int16_t*>(cmd + 8) : -1;
    if (id < 0 || !IsFxTwinId(id)) {
        g_realEffect(cmd, task);
        return;
    }
    int kind = *reinterpret_cast<const std::int16_t*>(cmd + 0x0E);
    if (kind != 4 && (g_twinsOff || !FxReady(id, kind))) {
        if (++g_fxSkipped <= 5)
            Log("cutscene twin: twin effect %d (SeqEffect kind %d) skipped: its row or the twin it's on isn't there", id,
                kind);
        return;
    }
    g_realEffect(cmd, task);
}

}  // namespace

std::uint32_t CutsceneTwinMovesHash() { return g_movesHash; }

bool CutsceneTwinIsTwin(int actorId) { return IsTwinId(actorId); }

bool CutsceneTwinPeerBody(int actorId, int object) {
    for (int i = 0; i < g_bladeCount; ++i)  // the row's object too: this scene's row, the one we wrote
        if (g_blades[i].holder == actorId && g_blades[i].standIn == kActorSora && object == static_cast<int>(g_blades[i].obj))
            return true;
    return false;
}

void CutsceneTwinInit() {
    if (EnvInt("KH2COOP_CUTSCENE_TWIN", 1) != 1) {
        Log("cutscene twin: off (CUTSCENE_TWIN=0 in kh2coop_player.ini)");
        return;
    }
    // The guard first: without it the script change isn't installed either.
    g_on = HookFunction(kPlayAnimation, kPlayAnimationBytes, sizeof(kPlayAnimationBytes),
                        reinterpret_cast<void*>(HookPlayAnimation), reinterpret_cast<void**>(&g_realPlayAnimation),
                        "CutscenePlayAnimation") &&
           HookFunction(kStartCutscene, kStartCutsceneBytes, sizeof(kStartCutsceneBytes),
                        reinterpret_cast<void*>(HookStart), reinterpret_cast<void**>(&g_realStart), "StartCutscene");
    // Its effects only with the SeqEffect guard (TODO 5.20); without it the twin still shows, with no effects.
    g_fxOn = g_on && HookFunction(kEffectCmd, kEffectCmdBytes, sizeof(kEffectCmdBytes),
                                  reinterpret_cast<void*>(HookEffect), reinterpret_cast<void**>(&g_realEffect),
                                  "CutsceneEffect");
    g_pathsOn = g_on && HookFunction(kPathStep, kPathStepBytes, sizeof(kPathStepBytes), reinterpret_cast<void*>(HookPaths),
                                     reinterpret_cast<void**>(&g_realPathStep), "CutscenePaths");
    if (g_on) LoadMoves();
    g_sceneLog = g_on && EnvInt("KH2COOP_SCENE_LOG", 1) == 1;
    Log("cutscene twin: %s%s", g_on ? "on (the other player's Sora shows in story cutscenes while connected)"
                                    : "OFF (hooks failed)",
        g_on && !g_fxOn ? "; its effects OFF (hook failed)" : "");
    if (g_on && EnvInt("KH2COOP_TWIN_TRACE", 0) == 1) {
        g_trace = HookFunction(kActorPositionCmd, kActorPositionBytes, sizeof(kActorPositionBytes),
                               reinterpret_cast<void*>(HookActorPosition),
                               reinterpret_cast<void**>(&g_realActorPosition), "CutsceneActorPosition");
        Log("twin trace: %s", g_trace ? "on (research logging, KH2COOP_TWIN_TRACE=1)" : "OFF (hook failed)");
    }
}

void CutsceneTwinFrame() {
    if (!g_owns.empty()) MarkOwnLoads();
    if (g_bladeCount) {
        __try {
            BladeFrame();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_bladeCount = 0;
        }
    }
    if (!g_trace) return;
    ++g_traceFrame;
    if (g_traceArmed && g_traceFrame - g_traceArmFrame >= 60 * 90) {  // a scene's worth; never leave it on
        TraceArm(false);
        TraceLogHits("90 s, watch off");
        return;
    }
    if (g_traceArmed && g_traceFrame % 30 == 0) TraceHandlerFirst();  // the crash logger re-adds itself first
    if (g_traceFrame % 60 == 0) TraceLogHits(g_traceArmed ? "watch on" : "watch off");
}

}  // namespace kh2coop
