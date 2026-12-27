# Another character with Sora's moves

How a character with a different build can play with Sora's whole moveset, tried with Riku (TODO 3.41). Game facts carry their
numbers in `VERIFIED_OFFSETS.md`: an **F** number is confirmed on this PC, an **L** number is still a lead. What happened, run by
run, is in `MODLOG.md` session 124. Roxas, who is Sora's size, is the simpler case: TODO 3.30 and `docs/Roxas_Model.md`.

**Status (2026-12-27):** parked (your word). It works: Riku, taller and longer in arm and leg, stands, runs, jumps and fights with
Sora's moves at his own size. You played him twice in a one-copy test and approved his look. Players don't get him. The code is
step 2d of `tools/make_roxas/Program.cs`, on the branch `riku`.

## Short answer

- **A bigger character with Sora's moves: yes,** with Sora's motion files unchanged. Everything comes from the game's own files.
- **The same character with his own moves: much harder.** Not tried; see 'His own moveset' below.

## Why it works

Sora's motions mostly turn joints. How long an arm or the back is comes from the model (F1649), so another build can use them. The
exceptions are places measured from Sora's root: hips, hands and ankles (F1648), and a few joints whose place the motions set
(F1649, F1658).

So the character is made at **Sora's size**, and the game draws him bigger. His hips then sit where Sora's motions expect them, his
feet reach the ground, and no motion has to change.

## The steps

1. **Find the size:** his hip height divided by Sora's. Riku: 96 / 88.5 = 1.085 (F1647).
2. **Build the skeleton:** Sora's bone tree with the character's own lengths, divided by that size. In arms and legs the bones keep
   Sora's rest direction, and the skin is turned to match.
3. **Leave alone the joints whose place Sora's motions set:** the thigh joints, the spine's root (64 and 65) and both collars. If they
   differ, the body jumps when such a move ends. Extra height goes into a bone no move touches; for Riku that is the nape (68).
4. **Update each bone's stored length** (F1656). The leg solver seems to read that number, not the knee's place (L2555). Forgetting
   it put the feet 4 units off.
5. **Move the skin over:** each bone goes to Sora's bone at the same joint (the bone references match, F1652). Bones Sora lacks
   (hair, loose clothes) go to the joint they hang from.
6. **Loose clothes over other clothes:** Riku's vest has small bones that hold it off the shirt (F1660) and Sora has none, so the
   shirt came through. The fix: the lower vest takes the weights of the shirt right under it, the hidden shirt is tucked in and
   takes the vest's weights, and zips take those of the cloth they are sewn to.
7. **Draw him bigger:** write the size to the actor's scale, `actor+0x3C` (F1364). The game keeps it, but every new actor (a new room)
   starts at 1.0 and needs it again. The bench does this today; for players the DLL would have to.

## What to check

- **Outside the game first.** Pose the built file with Sora's motions and compare with Sora: feet, knees, shoulders against the neck,
  and joints that shift inside the body. Compare clothes with the character's own model in his own motions, which is never
  perfect either.
- **Draw it as well.** The numbers missed a stretched belt, a gap at the armholes and a loose zip; pictures showed them.
- **Look at the relaxed stance too.** The game keeps it apart from the battle stance (slot 0, variants 2 and 0).
- **Then the bench:** `py tools/test_extra_copy.py model_swap --model riku --slot 59 --human A` (`make_roxas` run first).

## His own moveset

Your word (2026-12-27): people may want Riku with his own moves, but that is much harder to blend in. What the files say:

- **He has few moves.** His file fills 31 of Sora's 83 motion slots (F1659). He can stand, walk, run, jump, hang from a ledge, use an
  item and be hit. He has no magic, guard, reflect or Drive change, and only 8 of Sora's 36 attack and ability slots. The final
  battle's Riku has fewer.
- **They fit his own skeleton only** (209 bones, Sora 228). He would need his own body and motion file, or his motions converted to
  Sora's bone tree.
- **The gaps** would need new motions, or Sora's next to his: two fighting styles in one character.
- **A hint from another project:** Volpestyle's playable Roxas with his own moves has no magic motions, and Drive, summons and Limits
  put Sora's body back (`docs/Roxas_Model.md`).

## If it is picked up again

- **Your decisions:** who plays him and how he's picked, his Keyblade, what he looks like in Drive Forms and in the costume worlds.
- **To build:** his own object rows, as Roxas has; the size written by the DLL; a body for each form; close-ups for cutscenes; the
  portrait; hair that sways (Sora's hair bones could drive it, not tried).
- **To test:** whether hits land where they look like they do with his longer arms, cutscenes, and everything on two PCs.
