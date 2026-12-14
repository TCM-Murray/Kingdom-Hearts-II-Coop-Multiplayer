#pragma once
// Donald's and Goofy's gear, one set shared by both players (TODO 3.26; docs/GEAR_SHARE_PLAN.md).

#include <cstdint>

namespace kh2coop {

void GearShareInit(bool host);  // from world sync's init: the menu's two pick checks (co-op hooks)
bool GearShareOn();             // on, and both hooks in: the companions' gear records are the shared set
void GearShareFrame();          // from OnFrame (game thread): ownership, the records, the "KH2e" packet
void GearShareOnPacket(const char* buf, int n);  // a "KH2e" packet from the other game
// From the list input hook (gummi_flight.cpp), after the game's own answer `r`: -2 (back) instead while a locked
// member's slot screen or pick list is up and running.
int GearShareListInput(std::uintptr_t list, int r);
// Debug command 32 'gearlock' (bench only): a record with slots (2, 3, 5-13) is treated as the other player's to edit,
// 0 none; + 0x100: without the back step (to test the pick lists' own refusal). 0x200 + record id: this game doesn't
// list that companion (TODO 3.29: not shared until it does again), 0x200 alone lists all again; the lock is left as it
// was.
void GearShareDebugLock(int packed);
// Debug command 33 'gearstrip' (bench only): the story's strip's effect on a record with slots at our next frame: his
// armors and accessories into our bag through the item add, their slots emptied (step C2's scripted bench); a world
// companion's abilities unequipped and his place dropped from this world's party entry too (TODO 3.29 D), + 0x100:
// the drop 3 s late (FORCED FAILURE CASE).
void GearShareDebugStrip(int record);
// link_menu.cpp's message lookup: the member list's help line for `id` (our 0x7F46) while it names a companion the
// other player is changing (step B), else null.
const std::uint8_t* GearShareText(int id);

}  // namespace kh2coop
