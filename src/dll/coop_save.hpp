#pragma once
// The co-op save file (TODO 5.7, see coop_save.cpp): LOAD (CO-OP) lists and
// writes it, NEW GAME / LOAD the player's normal Steam save.

namespace kh2coop {

void CoopSaveInit();  // from OnInit, before TitleMenuInit

// From the title's confirm: true = use the co-op save file from now on (opens it the
// first time; a missing file starts empty); false = the normal Steam save.
// Returns false if the co-op save file can't be used (CoopSaveRefused says why).
bool CoopSaveSelect(bool coop);
// Opens the co-op save file (making an empty one if missing) without using it yet: NEW GAME's Play Style Co-op
// (TODO 5.40). False = it can't be used (CoopSaveRefused says why).
bool CoopSavePrepare();

// Why the last try couldn't use the co-op save file, in the player's words (TODO 7.12); null = it could, or none was made.
struct CoopSaveRefusal {
    char why[40];     // one line of the Play Style page's help
    char fix[120];    // what the player does about it (the F3 panel)
    char folder[300];
    bool bak;         // its .bak is beside it
};
const CoopSaveRefusal* CoopSaveRefused();

}  // namespace kh2coop
