#pragma once
// The other player's Drive Form on their copy (TODO 1.24, see form_look.cpp).

#include <cstdint>

namespace kh2coop {

struct PeerPose;

// From PuppetInit: the hook that keeps the copy's form files when our own Drive drops the Drive area.
void FormLookInit();
// From PuppetFrame, after StandInFrame (same arguments): picks the look the copy should have from the peer's body.
void FormLookFrame(std::uintptr_t copy, const PeerPose* pose, bool roomGone);
// From spawn_sync.cpp's SpawnTask hook (game thread): carries out a look change asked for.
void FormLookSpawnStep();
// From copy_blade.cpp after it built the copy's Keyblade again: the Keyblade's own motions are noted and, in a form,
// the form's weapon motions put on it.
void FormLookBladeRebuilt(std::uintptr_t copy);
// Stops every effect `owner` owns (+0x50) at once; the count.
int FormLookStopEffectsOf(std::uintptr_t owner);
// Before the game ends `weapon` and its holder stays: the game takes it off the holder's motion list only while it's on
// the hand and has motions (exe+0x3EF520), and one we took off ourselves (a throw, grab_sync.cpp) or whose motions we took
// away (Anti Form, form_look.cpp) is still listed: the holder's next motion would walk a deleted weapon. Nothing to do for
// any other, or for one its own script unlinked.
void FormLookUnlinkThrown(std::uintptr_t holder, std::uintptr_t weapon);
// The copy wears a look other than its own body (a Drive Form).
bool FormLookCopyInForm();
// A look change still waiting for its files: the copy wears the old body, whose set lacks the new one's motions,
// so the puppet keeps the motion it plays (TODO 1.308).
bool FormLookPending();
// Live effects owned by `owner` (+0x50) and reading [from, from + size) (their definition, +0x48), for the log only.
void FormLookCountEffects(std::uintptr_t owner, std::uintptr_t from, std::uint64_t size, int* owned, int* reading);
// The name of the loaded file whose data holds `address` (its place +0x60, or +0x58 before any layout); "-" none,
// "?" an unreadable entry. For the log only (KH2COOP_FX_COUNT); game thread.
const char* FormLookFileHolding(std::uintptr_t address);
// The list entry of the file whose data holds `address` while the game has it loaded (state 3), in use (group under
// 10000) and settled in its place (+0x58, no move pending at +0x60), else 0. The bytes alone can outlive a file the
// game moved or let go of (TODO 1.119). Game thread.
std::uintptr_t FormLookLiveFileAt(std::uintptr_t address);
// Why an enemy's files may not be asked for in mid-room, or null: the layout moves every file in a group after 2700, and
// our Drive Form, our summon, or an actor (one waiting to be freed too) still uses one of those (F1637). Game thread.
const char* FormLookLateFilesInUse();
// Why the file heap may not be laid out now (the room not ready, a read in flight, a file not in its place), or null.
const char* FormLookNotSettled();
// Whether the effect holder (an effect instance, L97) is in the game's holder list (exe+0xB63608, next = handle at
// +0x28): a map teardown lets go of every holder (L259). Game thread.
bool FormLookHolderListed(std::uintptr_t holder);
// Ends an effect holder, while the file its PAX lies in is still in place (the kill reads it): if listed, its effects
// killed and it unlinked; then zeroed. Game thread.
void FormLookHolderEnd(std::uintptr_t holder);
// Fills a zeroed or ended holder from `pax` and links it; false (nothing done) while it is still listed. Game thread.
bool FormLookHolderFill(std::uintptr_t holder, std::uintptr_t pax);
// The copy's own effect holder (copy+0x80) while we keep it filled from the file of body `obj` (KH2COOP_FORM_LOOK_FX),
// the copy wears that look and is the live copy, else 0; `pax` (may be null): the PAX it holds now. Game thread.
std::uintptr_t FormLookCopyHolder(std::uint32_t obj, std::uintptr_t* pax);
// The form (1-10) whose body object `obj` is in this world's form record (each costume world has its own bodies, F591),
// else 0. Game thread.
int FormLookFormOf(std::uint32_t obj);
// Test command 18 'formlook <form>': the copy takes that Drive Form's model, texture and motions (0 = back to Sora),
// until the peer's body changes. Above 10, the number is an object id (the Roxas branch's look row).
void FormLookDebug(int form);
// From OnFrame while co-op is on: the file census (research log, the review's 5.2.6).
void FormLookFileCensus();
// Test command 24 'negfiles <form>' (the review's 5.2.6): that form's look asked into a negative group of ours, once
// the room's files are placed and within the budget (KH2COOP_NEG_DRIVE_KB, _MARGIN_KB, _BUDGET_KB).
void FormLookDebugNeg(int form);
// Test command 25 'limitgap' (bench limit_gap's baseline): the Limits' files out of the Drive area on the spawn step,
// so the game's own Limit preload lays the heap out with no load wait on the next frame. Refused in a form, a Limit,
// a read, or while the copy wears a form look.
void FormLookDebugLimitGap();
// Option B of the review's 5.2.6 (the copy's files in negative groups of ours), for copy_blade.cpp's Keyblades, on
// the game thread: `ask(group)` makes the request (entries of ours only); the group, or 0: not now (the room's files
// not all in and placed yet) or *declined (no room in our list). Over the budget a Keyblade is asked anyway (logged).
// `keep`: for the whole room (the copy's Keyblade); else it goes with the look worn now (a form's second Keyblade).
int FormLookCopyFilesAsk(const char* what, bool keep, void (*ask)(int group, const void* arg), const void* arg,
                         bool* declined);
// A whole object's files (model, motions, effects, its sub-objects') asked the same way, for summon_sync.cpp:
// budgeted (over the budget = *declined, its files let go) and kept for the room.
int FormLookAskObjectFiles(const char* what, std::uint32_t obj, bool* declined);
// One file by its path, asked the same way (motion_mirror.cpp: the other player's Limit file when our game holds none,
// TODO 1.60): budgeted, kept for the room. Spawn step.
int FormLookAskFile(const char* what, const char* path, bool* declined);
// The data of the index-th loaded file of this group of ours: where it is and how long. False past the last.
bool FormLookCopyFileSpan(int group, int index, std::uintptr_t* from, std::uint64_t* size);
// Every file asked into this group of ours is loaded (the game's own check takes the first entry of a name, which
// can be the game's own copy in another group).
bool FormLookCopyFilesLoaded(int group);
// True for a group of ours (asked this room).
bool FormLookCopyFilesOurs(int group);
// On around a weapon build for the copy: the game's 'any group' file lookups (exe+0x39CC40 with -1) take our entry of
// that name; reset at every spawn step.
void FormLookCopyFilesFill(bool on);
// From copy_blade.cpp's place-pass hook, after the game's layout (the census and the negative files' watch).
void FormLookAfterLayout();

}  // namespace kh2coop
