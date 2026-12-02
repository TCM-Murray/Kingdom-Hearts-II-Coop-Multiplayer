#pragma once
// Party HUD widget for the Sora copy (see party_hud.cpp). COPY_HUD=1 (default)
// lists the copy in the HUD; COPY_HUD_HP=1 (default) makes its bar show the
// peer's HP from their packets instead of our own Sora's.

#include <cstdint>

namespace kh2coop {

void PartyHudInit();   // from OnInit, after PuppetInit
void PartyHudFrame();  // from OnFrame (game thread), after PuppetFrame
// Hit events (TODO 3.18). A hit byte = a count << 2 | the event's flag bit (1-3): it changes with every event.
std::uint8_t PartyHudOwnHit();                         // our Sora's gauge, for the pose packet
std::uint8_t PartyHudMemberHit(std::uintptr_t actor);  // host: a companion's gauge, for its status (0 = not shown)
void PartyHudHostHit(std::uintptr_t actor, std::uint8_t hit);  // friend: the host's hit byte for our copy of it
// The copy's party gauge shows a face from memory in [from, to) (F804): a file holding it can't be freed yet.
bool PartyHudFaceIn(std::uintptr_t from, std::uintptr_t to);
// Our own gauge's Drive bytes, game::kSheetDriveBytes of them (TODO 3.24): our player's sheet, all 0 (mode 0) without one.
void PartyHudOwnDrive(std::uint8_t* out);
// Debug command 29: the other Sora's Drive gauge's size and place, live: percent | (dx + 2048) << 8 | (dy + 2048) << 20.
void PartyHudDebugDrive(int packed);
// Debug command 30: its number's black copy and MAX, live: percent (0 = none) | (dx + 128) << 8 | (dy + 128) << 16 |
// (MAX's dx + 128) << 24.
void PartyHudDebugDriveShadow(int packed);

}  // namespace kh2coop
