#pragma once
// The other player's Sora is spawned beside the party in every room (the extra copy, see solo_copy.cpp).

#include <cstdint>

namespace kh2coop {

void SoloCopyInit();  // from AvatarLinkInit; the work happens in the room's spawn pass
// This room's object of that serial is a directly spawned rider's own ride (TODO 1.302): world sync leaves it out.
bool SoloCopyOwnRide(std::uint32_t objId, std::uint16_t serial);  // game thread
bool SoloCopyRideObject(std::uint32_t objId);  // this room has a ride of that object (stand_in.cpp: the copy's twin)
// Roxas branch: a Sora body row's twin (its own model and .a.us, Sora's motions) for the copy's look: only while this
// room's copy is a twin and the twin's files are installed, else objId. Game thread (it may ask the file system once).
std::uint32_t SoloCopyTwinOf(std::uint32_t objId);
// The Sora body row a twin row stands for, else objId: compare bodies through it (form, capture, a form's shots).
std::uint32_t SoloCopySoraOf(std::uint32_t objId);
// This game shows Roxas: the client as its own player, the host as the copy. Game thread (as SoloCopyTwinOf).
bool SoloCopyRoxasShown();
// Roxas branch, from OnFrame also with co-op off: the client's own bodies are Roxas's while co-op is on (each pair's
// model names swapped at the title), Sora's otherwise.
void SoloCopyClientLookFrame();
// Roxas branch: a scene's other-player body shown as its twin (its files installed, the base twin's too), else objId.
std::uint32_t SoloCopySceneTwinOf(std::uint32_t objId);

}  // namespace kh2coop
