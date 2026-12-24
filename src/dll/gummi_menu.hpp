#pragma once
// The Gummi menus in co-op (TODO 5.2 stage 1, see gummi_menu.cpp).

#include <cstdint>

namespace kh2coop {

constexpr int kGummiRecords = 54;  // the save's mission records: 9 routes x 3, then their EX (L199)

void GummiMenuInit();   // from AvatarLinkInit, after LinkMenuInit (the message lookup hook)
void GummiMenuFrame();  // from OnFrame (game thread)
void GummiMenuOnPacket(const char* buf, int n);  // "KH2g"
// Our text for message id 0x7F42 (from link_menu.cpp's message lookup hook), nullptr = none set.
const std::uint8_t* GummiMenuText();
// The other player is in the Gummi menu of this route right now (a Proceed there needs no second pick).
bool GummiMenuPartnerThere(std::int32_t route);
bool GummiMenuLinked();              // the other game is on the link right now
std::uint64_t* GummiMenuPressed();   // the pad's pressed bits this frame, nullptr while the module is off
int GummiMenuRecord();               // the save's record of the mission we're on (of kGummiRecords); -1 while off
void GummiMenuCountClear(int index);  // the other player cleared the mission of that record: our save counts it too
void GummiMenuMarks(std::uint8_t* out);  // our save's kGummiRecords marks: bit 0 cleared, bit 1 open (TODO 5.47)
int GummiMenuAddMarks(const std::uint8_t* marks);  // the other save's marks ours lacks are set; how many
bool GummiMenuRouteMission(std::int32_t* route, std::int32_t* mission);  // the route and mission being flown; false while off

}  // namespace kh2coop
