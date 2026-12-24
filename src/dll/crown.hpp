#pragma once
// The host's Sora wears the gold crown, the friend's none, so the two players can be told apart where Roxas can't be
// shown (TODO 3.13, 3.38, see crown.cpp); with Roxas, the game's own crown, the friend's still none.
// CROWN=0 in kh2coop.ini leaves the game's own crown (from each save's Proofs).

#include <cstdint>

namespace kh2coop {

void CrownInit(bool host);  // from AvatarLinkInit, once the role is known
void CrownFrame();          // from OnFrame while co-op is on

}  // namespace kh2coop
