#pragma once
// Avatar link: each game copy streams its own player's state to a peer and
// receives the peer's, over UDP or Steam. Slice 3a only logs what arrives;
// later slices drive a puppet from it.
//
// Off unless set when the game starts:
//   KH2COOP_LISTEN=<port>         UDP port this copy receives on
//   KH2COOP_PEER=<ipv4>:<port>    where this copy sends its avatar (auto: learn it)
//   KH2COOP_JOIN_CODE=<text>      the same on both PCs (link_key.hpp); not needed on 127.0.0.1
// or over Steam (steam_link.hpp, no LISTEN needed):
//   KH2COOP_PEER=steam / steam:<SteamID64>
// kh2coop.ini's short form (PeerSetting in common.hpp): PEER=steam or PEER=local, with
// the host's address in STEAM_ID= / LOCAL_IP=, so switching is one word.

#include <cstdint>

namespace kh2coop {

void AvatarLinkInit();   // from OnInit; reads the settings, starts the parts that need no role
void AvatarLinkLockRole();  // as co-op goes on for the first time: Host or Client until the game closes (TODO 7.6)
void AvatarLinkFrame();  // from OnFrame; non-blocking send + drain receive
void AvatarLinkIgnore(); // from OnFrame while co-op is off: sends nothing, throws away what arrives

#pragma pack(push, 1)
// What the game's reaction to a hit (exe+0x3D2FE0) needs from the hit, worked out in the game where it landed
// (puppet.cpp, TODO 1.79): the hit record's direction (its first 16 bytes), its byte +0x24, and the knockback
// values exe+0x3CEAB0 / exe+0x3CEA00 read from the attack object, which only that game has.
struct HitShape {
    float dir[4];
    float speed;
    float push[2];
    std::uint8_t b24;
};
#pragma pack(pop)

// Tells the peer its player was hit in our game (our copy of them took
// `damage` HP). Sent reliably (AvatarLinkSendReliable): it arrives once.
// `info` = the hit's details for the receiver's own protection and survive rules (puppet.cpp), 0 when the game's
// hit apply didn't give any; `shape` = what the receiver's game needs to play the hit's reaction (null = none).
void AvatarLinkSendHit(int damage, int react, int info, const HitShape* shape);
// Tells the peer its player was healed by us (our Cure reached their copy, or we used an item on
// it): `percent` of their max HP, `source` 1 = Cure, 2 = item. Sent like a hit.
void AvatarLinkSendHeal(int percent, int source, int info = 0);

// Sends any packet to the peer (through the network simulator if it's on).
void AvatarLinkSendRaw(const void* data, int len);
// The same for a one-off event that must arrive: numbered, sent again until the other game confirms it, handed
// over there once (reliable.hpp). Up to reliable::kMaxPayload bytes; the receiver still checks it's valid.
// giveUpMs: dropped if still unconfirmed that long after it first went (0 = the link's 10 s), for an event that's
// wrong late. stream: the messages sent on one stream are handed over in the order they were sent (a lost one holds
// the later ones until it arrives or is given up); kStreamNone = as each comes.
// kMustArrive: for a call that ends or changes something for good and is told once (a boss's let go, a room piece): kept
// through a long stall, and it may take the waiting line's last places (TODO 1.456).
constexpr std::uint32_t kMustArrive = 60000;
enum ReliableStream : int { kStreamNone = 0, kStreamGrab = 1, kStreamMotion = 2, kStreamWorld = 3 };
void AvatarLinkSendReliable(const void* data, int len, std::uint32_t giveUpMs = 0, int stream = kStreamNone);
bool AvatarLinkIsHost();  // our role (false until AvatarLinkLockRole has run)

// Sender clock time (peer's NowMs) that playback shows right now: newest data
// minus the playback delay, mapped to the peer's clock. 0 until data arrived.
std::uint32_t AvatarLinkPlaybackSenderMs();
int AvatarLinkInterpMs();  // the playback delay: the peer's things are shown this many ms after they happened

// A fast, steady body drawn where the peer has it now, not the playback delay and the trip ago (TODO 5.36; enemies:
// 1.340). From its places at playback (`pos`), kPredictSlopeMs before (`back`) and half that (`mid`): `want` = its
// speed times that age, phased in from 1,500 to 2,500 units/s; none past 6,000 (a jump) or when the two halves
// disagree. `v`: units per ms. Returns the weight (0 = no push). Ease the drawn push toward `want` by kPredictEase.
// `facing`: radians, null for a body turned by three angles (the rails); its slide across it isn't in `want` (1.500).
constexpr std::uint32_t kPredictSlopeMs = 50;
constexpr float kPredictEase = 0.2f;  // of the gap to the wanted push, each frame: no jump when a frame has none
float AvatarLinkPredictPush(const float pos[3], const float back[3], const float mid[3], const float* facing,
                            float want[3], float v[3], float* speed = nullptr);
// One frame of that ease. A body that still rides on (`v`, faster than 600 units/s) stands still at the most: a push cut
// for one frame (an uneven step in the peer's samples) took it back 80 units and more at once (TODO 1.500).
inline void AvatarLinkEasePush(float ahead[3], const float want[3], const float v[3]) {
    float step[3], along = 0.0f, fast = 0.0f;
    for (int i = 0; i < 3; ++i) {
        step[i] = (want[i] - ahead[i]) * kPredictEase;
        along += step[i] * v[i];
        fast += v[i] * v[i];
    }
    const float own = fast * (1000.0f / 60.0f);  // its own move this frame, along v
    const float part = fast > 0.36f && -along > own ? own / -along : 1.0f;
    for (int i = 0; i < 3; ++i) ahead[i] += step[i] * part;
}

// For the diagnostic panel (diag_hud.cpp): the link's counters right now.
struct LinkDiag {
    bool host, steam, peerKnown;
    std::uint32_t sent, received, gaps, late;  // our packets sent; the peer's received in order, missing, out of order
    int jitterMs;    // spread of the peer's packet delays (last 128 packets)
    int interpMs;    // the playback delay
    int rttMs;       // round trip of our last ping (-1 = none answered yet)
    std::uint32_t peerAgeMs;  // since the peer's last packet (0xFFFFFFFF = none yet)
    std::uint8_t peerWorld, peerRoom;
    std::uint32_t build;            // ours: the first 4 bytes of kh2coop.dll's SHA-256
    std::uint16_t otherVersion;     // the last peer packet from another build (ignored): its link version and build,
    std::uint32_t otherBuild;       // and how long ago it came (0xFFFFFFFF = never)
    std::uint32_t otherBuildAgeMs;
    bool setUp;              // PEER is set and valid (kh2coop.ini found and read)
    bool noCode, wrongCode;  // UDP: our JOIN_CODE is missing; someone with another one asked in the last 3 s
    bool sameRole;           // a game with our own role was refused in the last 3 s (TODO 6.20)
};
void AvatarLinkDiag(LinkDiag& out);

// Our clock, the same one stamped into outgoing packets.
std::uint32_t AvatarLinkNowMs();
// How long a packet takes to the other game: half the usual round trip, 250 ms at most; 0 without a good reading.
std::uint32_t AvatarLinkTripMs();

// Milliseconds since the peer's last packet arrived (0xFFFFFFFF if none yet).
std::uint32_t AvatarLinkPeerAgeMs();

// The other game's run (its reliable sender's epoch; 0 before its first reliable message): it changes when that game
// restarts. Read inside a reliable message's handler, it is that message's run.
std::uint32_t AvatarLinkPeerRun();

// Build id both PCs must share (packets from other builds are ignored).
std::uint32_t AvatarLinkBuild();

// The peer's newest reported state (not the delayed playback pose); false if
// nothing arrived in the last 0.5 s.
struct PeerPose;
bool AvatarLinkPeerNow(PeerPose& out);
// The same, however old: the last state the peer sent since its game started; false if it never sent one (it never
// joined, or it restarted).
bool AvatarLinkPeerLast(PeerPose& out);
// The peer's Sora's movement vector (game::kActorMove) while a script of ours holds it in its game; false if its newest
// packet has none or is over 250 ms old.
bool AvatarLinkPeerSteer(float out[4]);
// The other player's game has a minigame's how-to screen or a tutorial window open now (their pose is fresh and says so).
bool AvatarLinkPeerTutorial();
// The same packets' 1/113 answer for the peer's Sora (its stick through its camera; all 0 = at rest).
bool AvatarLinkPeerStick(float out[4]);
// The peer's pad 0 held buttons from its newest packet; false if that is over 250 ms old.
bool AvatarLinkPeerButtons(std::uint64_t* out);
// The peer's buttons pressed (not held -> held) in any packet since the last call, then cleared: once per frame.
std::uint64_t AvatarLinkTakePeerPresses();

}  // namespace kh2coop
