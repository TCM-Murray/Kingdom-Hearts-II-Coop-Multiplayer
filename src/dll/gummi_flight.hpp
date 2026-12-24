#pragma once
// The Gummi flight in co-op (TODO 5.2 stage 1 items 5-6, see gummi_flight.cpp).

namespace kh2coop {

void GummiFlightInit();   // from AvatarLinkInit
void GummiFlightFrame();  // from OnFrame (game thread)
void GummiFlightOnPeerRestart();  // the other game restarted: it needs our ship again
void GummiFlightOnPacket(const char* buf, int n);  // "KH2f"
bool GummiFlightFlying();                          // our ship is flying (the flight's pause can open)
bool GummiFlightPeerOut();                         // the other player's ship is out: at the tips, flying or paused

}  // namespace kh2coop
