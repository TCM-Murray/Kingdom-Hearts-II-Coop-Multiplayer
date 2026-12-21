#pragma once
// NEW GAME's Play Style page (TODO 5.40, see new_game_menu.cpp): Single Player or Co-op, before Game Mode and
// Vibration, and a third line in the summary.

#include <cstdint>

namespace kh2coop {
void NewGameMenuInit();  // from TitleMenuInit, once the title's LOAD (CO-OP) row is on
// From the message lookup hook (any id without bit 15): the Play Style page's texts while it is built, else nullptr.
const std::uint8_t* NewGameText(int id);
}  // namespace kh2coop
