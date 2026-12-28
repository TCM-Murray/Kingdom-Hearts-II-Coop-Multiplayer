# The randomizer: abilities from chests reach both players

**Status: to be built once you say the two-PC session with 0.1.2 is done** (your exception, 2026-12-28), then the bench list
below. Nothing is built yet.
From GitHub issue 10; TODO 1.488. A normal playthrough isn't affected: none of the game's 430 chests and event rewards
holds an ability.

## What goes wrong today
- One player opens a chest and the mod puts its content in the other player's bag.
- Abilities have no place in the bag, so the other player most likely gets a Potion instead (read in the code and in the
  game's item table, L2590; not seen in the game).
- The chest then counts as opened for both, so nobody can go back for it.
- **The reporter's answer (2026-12-28) fits:** both players see the "obtained" window with the right ability ("Quick Run Lvl 3"),
  and only the one who opened the chest has it. The other player's window is the mod's own, shown once the game has taken
  the item. So the right ability is found in both games, and only the last step is wrong: who gets it. The Potion is still
  not seen: ask whether the other player gets one each time.

## The plan
1. If the chest holds an ability, the other player's Sora learns it, unequipped, like the one who opened it.
2. The same for chests opened while that player was away, loading or in another room.
3. The "obtained" window stays as it is; the line about missed chests says "ability" when it was one.
4. Everything else in chests works as it does now, and the two games send each other nothing new.

In the code: one small function in `story_sync.cpp`, used by `GiveChest` and `GiveLate`. If the item's row
(`exe+0x3E39A0`) has type 0x13 at +2, the item add gets owner 1 (Sora) instead of 100 (the bag). Only for abilities:
with a character as its owner, a Keyblade or an accessory could go straight onto them. `StorySyncAddToBag` stays.

## Tests on one PC (no randomizer needed)
1. The released version first, which should fail: a normal chest's row set to an ability (0x8A, Scan) in both games'
   memory. The other player gets a Potion and no ability.
2. The same with the fix, once opened by the Host and once by the Client.
3. The other player in another room, joining late, and after a Game Over and Continue: exactly once each time.
4. A chest with a normal item, unchanged.

Then two PCs, if possible with a real randomizer seed.

## What to watch
- **Never twice:** the randomizer's hub mod (Garden of Assemblage) turns each movement ability it finds into a level of
  that ability, so a double would raise it by two. The level comes from how many were found, not from
  the number in the window: a first "Quick Run Lvl 3" gives level 1 (read in the hub mod's script).
- The ability list holds 80. When it's full, the game drops a new one without saying so.
- With two different seeds each player gets what their own seed has in that chest.
- Abilities missed before the fix don't come back.

## Not part of it
- A promise that the randomizer works with the mod: never tested.
- The randomizer's puzzle-piece rewards may be missed the same way (from both codes, not checked in the game).
- Bosses, levels and Drive Forms give each player their own abilities already (from the code, not tested with a seed).
