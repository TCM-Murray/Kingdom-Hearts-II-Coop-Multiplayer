# The randomizer: abilities from chests reach both players

**Status: built and benched 2026-12-28, in the `0.1.2` test zip (build `ee83ef82`).** Not seen on two PCs yet, nor with a real
randomizer seed.
From GitHub issue 10; TODO 1.488. A normal playthrough isn't affected: none of the game's 430 chests and event rewards
holds an ability.

## What went wrong (up to 0.1.1)
- One player opens a chest and the mod puts its content in the other player's bag.
- Abilities have no place in the bag, so the other player gets a Potion instead (F1710, seen on the bench).
- The chest then counts as opened for both, so nobody can go back for it.
- **The reporter's answer (2026-12-28) fits:** both players see the "obtained" window with the right ability ("Quick Run Lvl 3"),
  and only the one who opened the chest has it. The other player's window is the mod's own, shown once the game has taken
  the item. So the right ability is found in both games, and only the last step is wrong: who gets it.

## What it does now
1. If the chest holds an ability, the other player's Sora learns it, unequipped, like the one who opened it.
2. The same for chests opened while that player was away, loading or in another room.
3. The "obtained" window stays as it is; the line about missed chests says "ability" when it was one.
4. Everything else in chests works as it does now, and the two games send each other nothing new.

In the code: `GiveItem` in `story_sync.cpp`, used by `GiveChest` and `GiveLate`. If the item's row
(`exe+0x3E39A0`) has type 0x13 at +2, the item add gets owner 1 (Sora) instead of 100 (the bag). Only for abilities:
with a character as its owner, a Keyblade or an accessory could go straight onto them. `StorySyncAddToBag` stays.

## Tested on one PC (no randomizer, 2026-12-28)
The bench puts Combo Master in normal chests, in both games' memory (`chest_ability`, `chest_late --what ability`,
`chest_fight --what ability`):
1. Without the fix the other player got a Potion and no ability.
2. With it both learned it once, switched off, whoever opened the chest, also from another room, after joining late, and
   after a Game Over and Continue. Switched on in the menu, both did the full combo at nothing.
3. A chest both players opened while one had a menu open gave it once.
4. Chests with normal items, unchanged.

Then two PCs, if possible with a real randomizer seed.

## What to watch
- **Never twice:** the randomizer's hub mod (Garden of Assemblage) turns each movement ability it finds into a level of
  that ability, so a double would raise it by two. The level comes from how many were found, not from
  the number in the window: a first "Quick Run Lvl 3" gives level 1 (read in the hub mod's script).
- The ability list holds 80 (a finished normal save uses 74). When it's full, the game drops a new one without saying so.
- With two different seeds each player gets what their own seed has in that chest.
- Abilities missed before the fix don't come back.

## Not part of it
- A promise that the randomizer works with the mod: never tested.
- The randomizer's puzzle-piece rewards may be missed the same way (from both codes, not checked in the game).
- Bosses, levels and Drive Forms give each player their own abilities already (from the code, not tested with a seed).
