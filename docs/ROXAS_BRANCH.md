# Roxas branch notes (branch `roxas-client-model` only)

This branch gives the client player Roxas's model. It stays on this PC, never pushed, until its PR, and `main` keeps
moving meanwhile (your decision, 2026-12-19). So that F/L numbers and MODLOG sessions never collide with `main`'s,
this file holds what would otherwise go to VERIFIED_OFFSETS.md, MODLOG.md and TODO.md, under temporary ids.

Rules:
- Everything in CLAUDE.md applies, except one thing: findings, leads, session notes and status go here, not into
  VERIFIED_OFFSETS.md, MODLOG.md or TODO.md, until the merge.
- Run `git branch --show-current` before the first edit of a session and before every commit: Roxas work only on
  this branch, everything else only on `main`. A Roxas commit made on `main` by mistake would go public at the next push.
- `check_docs.py` warns "no entry for exe+0x..." for a new constant whose entry is still here. That's expected until
  the merge; any ERROR still gets fixed.
- Findings and leads use VERIFIED_OFFSETS.md's entry format, with ids RF<n> and RL<n> (next free number, never
  reused). Session notes use MODLOG's form, numbered R<n>. Commit messages cite the R session.
- The branch merges into the public repo through a PR, so the public-repo rules hold from the first commit: no game or
  model files, no files from other people's mods (check the mod authors' terms first), no IPs, names or paths.
- At the merge: merge `main` into the branch; give each RF / RL the next free F / L number and each R session the next
  MODLOG session number, keeping "(branch session R<n>)" in its heading so the commit messages' cites still resolve;
  rewrite the RF / RL cites; move the status into TODO.md; retire `roxas_client` or give it a co-op-on path (after
  the merge main's DLL puts Sora's names back with co-op off too, so it can't pass) and fix the Drive-colour checklist
  row that cites it; delete this file. To push the branch for its
  PR, delete `.git/hooks/pre-push` (local, not tracked), which refuses to push it.

## Status

Goal: the client player shows Roxas's model, built by us from the game's own files (the community model authors
declined, 2026-12-19). Status (2026-12-19): built on the branch: the copy is the twin row, its forms the forms' twins, and
the client's game swaps the names at the title, so each game shows the host Sora and the client Roxas in the field, every
form and the HUD (RF38-RF40). Scenes show the other player as their own character too (RF41), close-ups included (RF47-RF49).
In Valor, Wisdom, Master and Final his jacket and trousers take the form's colour (RF50, RF51). Costume worlds: his
twins load there (RF52) in each world's colours (R3), in the DLL's twin list (1d31519); in Space Paranoids his lines glow
like Sora's (RF64). Each form twin keeps its body's own parts: his Wisdom shoots and hits (228345b); Anti works (you). His
battle voice is Prologue Roxas's (5b35d73). The final bench check passed (2026-12-20, R3). Pride Lands: the client's lion is Sora's own,
recoloured to look (b) (e5762ca, RF72). Form shots, costume worlds included, are sent and made both ways with Roxas (main's
de92673, merged). Not yet: packaging (the friend package ships no Roxas files; without them both games keep Sora).
Earlier status: research. Renumbering bones can't fit `P_EX110` to Sora's moves (RF1); his mesh needs
Sora's bone weights, by weight transfer (RF2). Your picks (2026-12-19): a script in the repo
rebuilds the model on this PC and the friend package ships it, as `P_EX100.mset`; first step: the base outfit as a
plain file swap in one bench copy, no DLL code. Blender is likely not needed: a .NET script on OpenKH's library can
do the bind (session R1); headless Blender weight transfer stays the fallback if the weights look bad. Plan: Sora's own
file as the base (bones, part bones, shadow, collision kept), Roxas's 24 groups with their headers, his own weights
moved to Sora's nearest bone (RF6), his texture entry as is (RF4). Script written (`tools/make_roxas`, uncommitted until a bench shows it
in game): its self-check and the Roxas build pass, and four forced failures are caught. Bench 1 PASS (RF8). Elbows, shoulders and
mouth fixed (RF14, RF15); in your look he can't be told from Prologue Roxas. The front and back of his hips look
right (RF23); left: walking, his legs look like stiff sticks where they meet the hips (RF23), kept for now (your call).
Earlier research: `docs/Roxas_Model.md`.

## Two-PC checklist

One row per `src` commit area (CLAUDE.md, Code debt). Once 3-4 areas wait with no two-PC run, stop and ask for one.

| Area | Commits | Bench on this PC | What to see on two PCs |
|---|---|---|---|
| The chip's face at Sora's spot (`party_hud.cpp` ScaledFace) | b8e41bb | `roxas_look`, chip screenshot | The friend's chip in your game: Roxas's face where Sora's sits; Sora's own faces unchanged |
| Test command 18 takes an object id (the copy's Roxas look) | 3280db9 | `roxas_look` PASS + 3 forced runs | Nothing: a test command only (dev tools need no two-PC check) |
| The copy's twin files asked with the player's, the player area grown (`solo_copy.cpp`) | 33f0829 | `twin_area` PASS 8/8 + 2 forced runs | Nothing new on screen (the copy is still Sora); both games load rooms, Drive, Revert and change Keyblade with no crash |
| The copy spawns as Roxas's twin row; FormOf, the form shots' holder and the capture compare through the twin map (`solo_copy.cpp`, `form_look.cpp`, `stand_in.cpp`) | a547dd7 | `twin_area` PASS 10/10 + forced no-model; `apart --look`, `larxene_mem --look` PASS | The friend's copy in your game is Roxas from the room's load (no change on the friend's screen yet: their game shows you as Roxas too until the swap); in a form it is Sora's form body until the twin forms step |
| The copy's Drive Form looks are the forms' twins, Sora's form rows when a twin's files are missing (`solo_copy.cpp`, `form_look.cpp`) | 841183f | `twin_area` PASS 10/10 + forced no-form-model; `second_blade --look`, `larxene_mem --look` PASS | In your game the friend's copy stays Roxas in Valor, Wisdom, Limit, Master and Final (Valor and Master with two Keyblades); Anti not checked yet |
| The client plays Roxas: its game swaps each pair's model names at the title while co-op is on, back at a plain LOAD or NEW GAME; the twins used in its game only with the swap on; the scene twins find Sora's base body by id (`solo_copy.cpp`, `kh2coop.cpp`, `cutscene_twin.cpp`) | 25d06cc, 00c5004 | `twin_area` PASS 10/10 (four cells) + forced no-model, no-form-model; `apart --look`, `larxene_mem --look`, `second_blade --look` PASS; `twin_form --look` case 1 | On the friend's PC: Roxas in the field and every form, Roxas's HUD face, your chip as Sora, you as Sora; on yours: the friend as Roxas. In scenes the other player still shows the wrong character (next step) |
| Scenes: the other player's body is its twin row, so each game shows the host as Sora and the client as Roxas (`cutscene_twin.cpp` PeerFormObject, `solo_copy.cpp`) | 704a0b7 | `twin_form --look` PASS for the host in Limit Form and for the friend in Limit Form, both recorded; forced no-model (the old look, no crash); `twin_area` PASS | In a scene, the friend as Roxas and you as Sora on both PCs, in the form each of you is in; close-ups of the friend still Sora's face |
| Drive Form colours: Valor, Wisdom, Master and Final twins' HD clothes texture tinted (`tools/make_roxas` only, no `src`) | 709c42f | `roxas_client --record` PASS 12/12, frames of every form; a Valor-tinted close-up placed loose, `twin_form --closeup --record 40` PASS, frames | In your game the friend's Roxas in Valor red, Wisdom blue, Master yellow, Final white; Limit and the base plain; the friend sees the same on their own Roxas |
| Close-ups: Sora's six close-up rows get twins; the client's swap covers them (all 13 pairs or none, a close-up needing no `.a.` file), and a scene's other-player close-up is its twin row (`solo_copy.cpp`, `cutscene_twin.cpp` PeerFormObject) | c3000b9 | `twin_form --look` PASS for host Limit / friend base and host base / friend Limit, recorded, file lists checked; forced no-closeup (client all Sora; the friend's close-up Sora in the host's game; no crash); `twin_area` 10/10, `look_back` 3/3 PASS | In a scene's close-ups, the friend as Roxas's close-up model and you as Sora's, on both PCs; nothing else changes |
| Roxas's form files: each twin in its own body's file, the Wisdom and Limit Form scripts kept (`tools/make_roxas` only, no `src`) | 228345b | `twin_shots --look` PASS: 29 Wisdom shots sent, made and hitting | His Wisdom shots seen and hurting in both games; Limit Form's (not benched: not in save 20) |
| Costume worlds: their 46 twin pairs in the DLL's list, the client's player area grown by its own body, a twin list check (`solo_copy.cpp`) | 1d31519 | `twin_costume --look` PASS 20/20 | In each costume world: you as that world's Sora, the friend as its Roxas, on both screens, through Drives and Reverts |
| Roxas's battle voice: bank 3 for his body (`roxas_voice.cpp`, `kh2coop.cpp`, `game.hpp`) | 5b35d73 | `twin_voice --look` PASS + forced missing file | His voice on both PCs for his body, Sora's for yours; a Japanese-language game keeps Sora's voice for him |
| A freeze's let-go (grab and idle in one frame) frees the friend's body from the grabber's file: no T-pose after the Twin Lords' freeze (`grab_sync.cpp`, `main`'s bug too) | 6f49833 | `twin_shots --look` (freed at the let-go), your run as Roxas (the Lords' own grabs unchanged) | The friend frozen or burned by the Twin Lords, then hit or attacking: no T-pose; other bosses' grabs end as before |
| Pride Lands' lion: Sora's own lion under twin rows, recoloured to look (b) (`solo_copy.cpp` kTwins; `tools/make_roxas` step 5) | e5762ca | `twin_costume --look --worlds LK` PASS 2/2, frames you approved | In Pride Lands: your lion plain, the friend's with the blond mane and greyer fur, on both screens and on the HUD |

## Findings (RF)

| Id | Finding | How verified | Date |
|---|---|---|---|
| RF1 | The game's Roxas `P_EX110.mdlx` has 229 bones in a different tree from Sora's `P_EX100.mdlx` (228). No single bone dropped makes the parents match (93 of 228 still differ). Only bones 0-3 match in index, parent and rest place. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF2 | At rest the two bodies nearly line up: 147 of Sora's 228 bones have a Roxas bone within 1 unit, all within 15, and the highest bone sits at 160 (Sora) and 162 (Roxas). Roxas's mesh has 4512 vertices in 24 groups, Sora's 4341 in 4. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF3 | The game has three Roxas bodies: `P_EX110`, `P_EX110_BTLF` (dual-wield) and `P_EX110_NPC_PAJAMAS`. Sora's Drive Form and world costume models (`P_EX100_*`) have no Roxas counterpart. | File list of this PC's extraction | 2026-12-19 |
| RF4 | `P_EX100.mdlx` and `P_EX110.mdlx` each hold a model with a shadow, a texture entry and a collision entry. Their face animations sit on texture 1 at the same slots (0 and 30) with the same idle ones, but Roxas has fewer (eyes 30 vs 31, mouth 23 vs 28). Sora has a third on texture 2. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF5 | Roxas's mesh has 4 main groups and 20 small see-through ones that differ only in draw priority (1 to 20). The HD sets hold one file per texture plus one per face animation: Roxas 4, Sora 6. | OpenKH reader; `remastered/obj` file list | 2026-12-19 |
| RF6 | Of the 112 bones Roxas's mesh is weighted to, 72 sit within 1 unit of a weighted Sora bone at rest (median 0.00). 25 are over 3 units away, the farthest 13.6, near hip height. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF7 | The game's file list (`exe+0x29F33C8`, size at entry +0x50) holds a loaded file's size rounded up to 2 KB (0x800): the loose `P_EX100.mset` 2,703,924 bytes shows 2,705,408, the game's `P_EX100.mdlx` 437,008 shows 438,272. | bench model_swap, one copy | 2026-12-19 |
| RF8 | Sora's model rebuilt by OpenKH's packer (no triangle strips, no 16-byte pad after the shadow), loose in OpenKH's `mod/kh2/obj` with his HD set in `remastered/obj/P_EX100.mdlx/`, loads and plays (walk, jump, combo) with no crash. In screenshots he looks the same as the game's own. | bench model_swap, check vs none screenshots | 2026-12-19 |
| RF9 | Roxas from `P_EX110.mdlx`, rebuilt on Sora's skeleton by `tools/make_roxas`, loads loose as `obj/P_EX100.mdlx` with his 4 HD textures and plays in Sora's place (walk, jump, combo) with no crash. In a screenshot he holds the Keyblade in Sora's idle pose, nothing stretched. | bench model_swap --model roxas | 2026-12-19 |
| RF10 | In bench 2 (your look) Roxas's elbows pinch in bent poses (running, swings, a potion, the Keyblade raised); standing looks right, the shoulders look off too. Blinking works; the mouth stays open, teeth showing. | bench model_swap --model roxas --human A | 2026-12-19 |
| RF11 | Roxas's arms match Sora's bone for bone (41 per side: Roxas's index + 23 on the left, + 6 on the right). The nearest-bone map put his upper-arm elbow bones 87 and 196 on Sora's forearms 79 and 171, and his hands 62 and 171 on Sora's wrist bones 82 and 174. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF12 | The crown slots (0x9A-0x9C, 0xA4, F121) reach Roxas's face tables: 0x9C (gold) points to his mouth animation 18 (sprite 12, open, teeth), 0x9B (silver) to his eye animation 27, 0x9A and 0xA4 nothing. On Sora they reach only his crown block. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF13 | Sora's motion set names face slots by range trigger 23 only (slots 0 to 90, no frame trigger 4 or 5). On Roxas's tables slots 0-30 point to the same animations, 76 to a closed mouth as on Sora, 41, 42, 68, 78, 87, 88, 90 to nothing, 66 to an open mouth, 73 to a talk loop. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF14 | With each bone given its twin where the skeletons match (RF11), Roxas's elbows, hands and shoulders bend right in play: running, swings, a potion, the Keyblade raised. | bench model_swap --model roxas, your look | 2026-12-19 |
| RF15 | With Roxas's face table entries for slots 0x9A-0xA4 emptied (8 entries), his mouth stays closed in the field and blinking still works: the open mouth came from the crown's slot. | bench model_swap --model roxas, your look | 2026-12-19 |
| RF16 | Off Sora's bone 27, Roxas's crotch no longer stretches to his left. With the weights of Sora's nearest vertex instead (each follows one thigh, 24 or 53, the two middle ones tied), the middle splits open in wide stances. | bench model_swap --model roxas, your look | 2026-12-19 |
| RF17 | With Roxas's crotch bones 37 and 39 on Sora's bone 3 (his hips, where his legs hang), the middle no longer opens, but the crotch pulls to Roxas's right and the back of his hips looks off. | bench model_swap --model roxas, your look | 2026-12-19 |
| RF18 | Sora's bones 9, 38, 5 and 36 under his hips each carry 2 or 3 of his vertices, some on the other side of his body: small hanging pieces. Roxas's seat (5), back sides (20, 35) and front belt (224, 226, 228) map onto them. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF19 | With middle bones kept on middle Sora bones (5, 37, 39 on his hips, 228 on his spine) and the crotch panel half on the hips, a quarter on each thigh, the front looks right. From behind the butt looks flat and notched, and in a hanging pose a piece near his left hip sinks in. | bench model_swap --model roxas, your look | 2026-12-19 |
| RF20 | Putting Roxas's seat and back side pieces (5, 20, 35) half on the hips and half on their thigh left the back as it was: a deep notch at the back middle leaning to his left. The front stays slightly off but acceptable. The pieces near his hips look like his pockets, not a weight fault (your read). | bench model_swap --model roxas, your look | 2026-12-19 |
| RF21 | Sora's mesh rides one bone per vertex (all 9072 corners); Roxas's has 211 of 9366 corners on two. Sora's bone 3, where his legs and hip pieces hang, carries none of his vertices; bone 2 above it carries 539 (waist and hips). | OpenKH reader on this PC's game files | 2026-12-19 |
| RF22 | Sora's root (0) has two chains starting at its place: 1, 2, 3 for the hips and legs, 64 to 67 for the spine. Roxas's 41 starts his spine chain, but our nearest rule's tie (Sora's 2 and 65) sends its 124 corners to Sora's 2, a hip bone. | OpenKH reader on game files and our build | 2026-12-19 |
| RF23 | With Roxas's pieces under the pelvis (5, 20, 35, 37, 39) on Sora's bone 2 alone, the front and back of his hips look right standing and hanging. Walking, his legs look like stiff sticks that don't blend into the hips. | bench model_swap --model roxas, your look | 2026-12-19 |
| RF24 | Sora's left leg: 3 pelvis, 10, 11 hip (Y 88), 12 knee (Y 58), 13-15 ankle (Y 15), 16 toes; his thigh skin rides 24, on a side branch (23, 24) from 11 at Y 73. Roxas's leg has the same shape (6, 7 hip, 8 knee, 9-11, 12); his thigh skin rides 16, which our build sends to Sora's 24. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF25 | Sora's world costume rows (`P_EX100_NM`, `_TR`, `_WI`, `_XM`) have their own model but Sora's `P_EX100.mset`. A row's `.a.us` goes by its model name: all 571 rows whose two names differ have `obj/<model>.a.us`, none `<animation>.a.us`. Highest object id: 0xA01. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF26 | A new object row 0x5A5A (Sora's row with model `P_EX100_RX`, Sora's `P_EX100.mset`) in a loose `00objentry.bin` is found by id. The copy wears it through `form_look`: our Roxas walks and attacks with Sora's motions and Keyblade, both players stay Sora. | two-copy bench `roxas_look`, your look | 2026-12-19 |
| RF27 | When the Roxas look can't be worn the copy stays Sora, no crash: no row logs 'no object entry'; no model file leaves an empty list entry and gives up after 15 s; over the budget it's declined. | `roxas_look` forced runs (3) | 2026-12-19 |
| RF28 | The Roxas look asks 6 files (4130 KB) into our group: its model and `.a.us`, plus second copies of Sora's `P_EX100.mset` and his Keyblade's `W_EX010_N0.mdlx`, `.a.us` and `W_EX010.mset`, which the game already holds in groups 2300 and 2301. | host log, bench `roxas_look` | 2026-12-19 |
| RF29 | All 43 rows whose model starts `P_EX100` (base, Drive Forms, Anti, costumes and their forms, carpet, light cycle) use Sora's 228-bone skeleton: same parents, same rest pose. Each form's `.a.us` differs from the base one. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF30 | With each Sora body row's model name swapped with its Roxas twin's (base 0x54, forms 0x55-0x59 and 0x95D; twins 0x5A5A-0x5A60), the game loads Roxas for the player at load, in Valor, Wisdom, Limit, Master and Final, after Revert and after a warp, and no Sora body file. | one-copy bench `roxas_client` (forced run: Sora) | 2026-12-19 |
| RF31 | The HUD portrait is the `face` pair (BAR types 0x18, 0x19) in the body's `.a.us`, its HD the folder's last texture (1024x512); every Sora body has its own. With the prologue Roxas's (`P_EX110.a.us`) the player's portrait shows him in every form, and the host's chip for the copy too. | benches `roxas_client`, `roxas_look`, screenshots | 2026-12-19 |
| RF32 | The prologue Roxas's face layout moves every face animation 6 units down (`TranslateY`, animation +0x18/+0x1C); Sora's bodies move 0 (Space Paranoids and Timeless River: 1). At half size in our chip that sank Roxas into the ring; the chip's copy now leaves the moves out. | file read, bench `roxas_look` screenshots | 2026-12-19 |
| RF33 | The game's object table sits in slot 0 of `exe+0x2A25030` from the title on (1900 rows, id-sorted, read-write memory in the exe image), at the same place through load, warp, back to the title and reload; slots 1 and 2 stay empty. | one-copy bench `objtable_probe` | 2026-12-19 |
| RF34 | The object table file loads at `exe+0x2A254D0` into a packed area of the exe image: a 1907-row table pushes the next file down by 0x280 bytes, its pointers moved with it, instead of writing over it. The area's far end was not checked. | two one-copy probes, game vs look table | 2026-12-19 |
| RF35 | The player file area (groups 0x8FC-0x95F) is 0x419A00 bytes in world 04 (size at `exe+0x29FB430`, a u32). Sora's model, `.a.us` and `.mset` plus the Kingdom Key's three files take 4116 KB of it, leaving about 82 KB. | one-copy probe: load, warp, reload | 2026-12-19 |
| RF36 | Our DLL puts the twin's model and `.a.us` in the player's group 0x8FC when the room asks the player's files (after `exe+0x3E0460`), and grows the player area by their sizes (0x419A00 to 0x50D200). They stay loaded through the host's Valor and Limit Form with their Reverts, a pause-menu Keyblade change and a warp. | two-copy bench `twin_area` | 2026-12-19 |
| RF37 | With the twin's files asked and the player area not grown, its files overflow it (span 0x4F8800 vs 0x419A00). In one bench run the host's game then crashed at `exe+0x3B68E0` (a read of address 2) as the pause menu closed after a Keyblade change. | two-copy bench `twin_area`, KH2COOP_TWIN=2 | 2026-12-19 |
| RF38 | The copy spawned as twin row 0x5A5A (its model and `.a.us` loaded in 0x8FC) is a working player copy in both games: it follows its player, wears Sora's form rows through Drives and Reverts and returns to 0x5A5A, and came through the 1000 Heartless and Data Larxene with nothing declined. | two-copy benches `twin_area`, `apart --look`, `larxene_mem --look` | 2026-12-19 |
| RF39 | The copy's form looks work as twin rows: 0x5A5B-0x5A5E and 0x5A60 load through form_look's own buffer like Sora's form rows (2 to 14 KB more each) and draw as Roxas, the second Keyblade included. | two-copy benches `twin_area`, `larxene_mem --look`, `second_blade --look` | 2026-12-19 |
| RF40 | With co-op on in the client's game, swapping the 7 pairs' model names (row +8) on the frame after the title's LOAD (CO-OP) pick, with no file yet listed in the player area, makes the game load Roxas for the client's every body and HUD face and Sora's files for the twins. | two-copy bench `twin_area`, four cells, screenshots | 2026-12-19 |
| RF41 | A scene twin's body rewritten to a twin row (0x5A5A, or a form's twin such as 0x5A60) loads and plays the scene's motions like a form body, so the other player keeps their character in scenes in both games. | two-copy bench `twin_form --look`, recorded, both Limit cases | 2026-12-19 |
| RF42 | Roxas's prologue close-ups `H_EX510` and `H_EX510_PAJAMAS` (HD sets too) have 299 bones; every Sora close-up (`H_EX500`, its forms and its Halloween Town, Space Paranoids and Christmas Town versions) shares one 284-bone skeleton. 141 parents differ, so Roxas's close-up won't fit Sora's close-up motions as is. | our bone reader on the game's files | 2026-12-19 |
| RF43 | Sora's close-up skeleton (`H_EX500`) repeats his field skeleton's bones 0-141 (`P_EX100`) and differs from bone 142 on; Roxas's (`H_EX510`) repeats `P_EX110`'s bones 0-129. | our bone reader on the game's files | 2026-12-19 |
| RF44 | In one scene (eh_event_116) the other player's close-up twin shows beside the story Sora in its close-ups and in a wide shot (the hug), so the friend appears there as Sora's close-up model, the whole body. | two-copy bench `twin_form --look`, recorded | 2026-12-19 |
| RF45 | Close-up faces move by bones, not texture animation: `H_EX500` and `H_EX510` have no texture animation blocks; 54 (Sora) and 78 (Roxas) weighted bones under the head, 1188 and 1154 vertices on two or more bones. Both head bones rest at the same place. | OpenKH library probe on the game's files | 2026-12-19 |
| RF46 | Sora's close-up rows: base `0x108` (`H_EX500`), Valor `0xC8`, Wisdom `0x5F9`, Master `0x5FA`, Final `0x5FB`, Limit `0x97F` (`H_EX500_<form>`). Each is type 2 with row `+0x48` bit 0 set (OpenKH's NoApdx: likely no `.a.` file asked). | table read with our script | 2026-12-19 |
| RF47 | Roxas's close-up (`H_EX510`) rebound on Sora's close-up skeleton (`make_roxas` step 2b) plays Sora's close-up motions in one scene (eh_event_116): in the frames looked at, his eyes close, his mouth opens with the teeth in place, and his body follows the hug. | two-copy bench `twin_form --closeup`, recorded, stills checked | 2026-12-19 |
| RF48 | Sora's six close-up files (`H_EX500` and its five Drive Form versions) share their bones, bone data, shadow and collision, so one Roxas close-up file serves all six twin rows. | `make_roxas` check on the game's files | 2026-12-19 |
| RF49 | With twin rows `0x5A61`-`0x5A66` (`H_EX500[_<form>]_RX`, our table), one scene (eh_event_116) loads the host's close-up under Sora's name and the friend's under its `_RX` name in both games, in base and Limit Form. A missing close-up twin file falls back to Sora's close-up, no crash. | two-copy bench `twin_form --look`, both cases, plus a forced run | 2026-12-19 |
| RF50 | Roxas's clothes sit in one texture of their own: `P_EX110` texture 0 and `H_EX510` texture 1 are used only by body groups; his face and hair are in the others. All are 256x256 8-bit with a 256-colour palette, and their HD versions are uncompressed 32-bit DDS. | OpenKH library probe on the game's files | 2026-12-19 |
| RF51 | On this PC build the clothes' look comes from the HD texture alone: with only a twin's `-0.dds` tinted (its model file and the 256-colour texture inside it unchanged), Roxas shows the tint in Valor, Wisdom, Master and Final. | one-copy bench `roxas_client --record`, frames | 2026-12-19 |
| RF52 | The game takes the player's costume body from the room: 0E/00 `P_EX100_NM`, 0E/06 `P_EX100_XM`, 11/01 `P_EX100_TR`, 0D/02 `P_EX100_WI`. With each costume row's model name swapped for its twin's, it loads the twin there, in every form taken. | one-copy bench `roxas_client --warp`, 4 worlds | 2026-12-20 |
| RF53 | Sora's costume close-ups (`H_EX500_NM*`, `_TR*`, `_XM*`) have the base close-up's bone tree, bone for bone. Halloween Town's and Space Paranoids' face bones (from bone 167) stand elsewhere and their part bones differ; Christmas Town's bones match the base. | OpenKH reader on this PC's game files | 2026-12-20 |
| RF54 | Christmas Town's `.a.us` HUD faces stand in a column: its face HD is 512x1024, every other body's 1024x512. Its PS2 face pair has the prologue Roxas's types and sizes. | OpenKH reader, file list | 2026-12-20 |
| RF55 | Sora's Space Paranoids bodies have a group with only the `Specular` flag, with normals, on texture 1 (its HD a 128x128 gradient in the form's colour), before a suit group on texture 0 with `Alpha`, `DrawAlphaPhase` and `Multi`. That suit texture's alpha is 128, about 0 on its lines. | OpenKH reader on this PC's game files | 2026-12-20 |
| RF56 | In one bench run (save 59) a world ally in the party limited the Drive menu: with Jack only Valor and Final, with Tron only Master and Final; Timeless River offered all five. | one-copy bench `roxas_client --warp` | 2026-12-20 |
| RF57 | In `P_EX100_TR` the glow group (0) lies on the suit group (1): each of its 778 vertices sits on one of group 1's, 734 of them with a quarter of its UVs. Its normals are in each vertex's heaviest bone's frame, the first one listed. | OpenKH reader on this PC's game files | 2026-12-20 |
| RF58 | In 11/01 the player file area is 0x419A00 bytes and Sora's files there span 0x400800, about 100 KB free, in one bench run with save 59's Keyblade. | one-copy bench `roxas_client --warp`, area read | 2026-12-20 |
| RF59 | Under twin names, loose, Sora's Space Paranoids files draw only their glow and alpha groups in the base body's slot, base or Master file alike, and whole in a form's slot. With their HD alpha doubled (128 to 255, 0 kept) the base draws like the game's own there, lines glowing. | five one-copy benches `roxas_client --warp 11,01` | 2026-12-20 |
| RF60 | So, loose under a twin name, HD alpha 255 reads as opaque and the base body's slot drops an opaque group's texels below it (likely an alpha test); form slots draw alpha 128 whole, and the game's own pkg copies draw whole. Not separated: the loose path or the twin name. | five one-copy benches `roxas_client --warp 11,01` | 2026-12-20 |
| RF61 | Rebuilt by our writer (OpenKH's, normals kept), Sora's Space Paranoids Master and Final files draw whole in their slots; Master's glow group made from its suit group by RF57's rule (smooth normals, a quarter of its UVs) draws like his own. | one-copy benches `roxas_client --warp 11,01` | 2026-12-20 |
| RF62 | With HD alpha doubled, Sora's Space Paranoids base file rebuilt by our writer (481 KB, his 419 KB) draws like the game's own in the base slot, lines glowing; the player area then had 38 KB free in one bench run. | one-copy bench `roxas_client --warp 11,01`, area read | 2026-12-20 |
| RF63 | The game finds a model GS texture's HD by its palette slot: Roxas's third GS texture (on his face picture) with CBP 0x3A10 drew its PS2 pixels and ignored its -4.dds; with CBP 0x3A08, Sora's third's, it drew -4.dds. Only these two slots tried. | magenta -4 bench, `roxas_client --warp 11,01` | 2026-12-20 |
| RF64 | Roxas's Space Paranoids body in Sora's layout (790 line triangles in an alpha group, attr 7, over a glow group, attr 0x20000000, texture 2; suit HD alpha 255, lines 0) glows in each form's colour in the base, Master and Final slots. | one-copy bench `roxas_client --warp 11,01`, frames | 2026-12-20 |
| RF65 | In one bench run in 11/01, Roxas's 546 KB glow base body overflowed the player area by 24 KB with no crash. The base body sits in group 0x8FC, the player area; a Drive Form's body in group 5000, the Drive area (F367), its other forms' bodies in groups near 0x7180-0x7210. | one-copy bench, area and body groups read per stage | 2026-12-20 |
| RF66 | A voice bank 3 the DLL reads (`exe+0x3A0B30`) and adds (`exe+0x1DF0E0`) after each room's voices plays: the Roxas body's lines, sent to it (voice object +0x20 = 3) and picked from Roxas's own voice table rows, play in Prologue Roxas's voice in both games. | interactive bench `voice_probe --human B`, you listening | 2026-12-20 |
| RF67 | The voices playing are a list from `exe+0xAD93B0` (next: the handle at +0x20): +0x10 the line, +0x18 the bank (s64), +0x35 type 5 for a voice. In one run it held banks 0-3 as the lines were asked; the list at `exe+0x713470` never held a voice. | two-copy bench, probe log | 2026-12-20 |
| RF68 | In two bench runs (Twin Lords, base and Wisdom), every battle line a body asked came through the voice table's two callers (`exe+0x3D5180`, `exe+0x3D69B0`), none as a raw line number. | two-copy benches `voice_probe` | 2026-12-20 |
| RF69 | The Twin Lords' freeze (`B_AL120`) and burn (`B_AL110`) take their target by party slot: `trap_sysobj_party(n)`, n 1 or 2 in all ~380 picks in the kept logs, never 0 (Sora). They skip a summon, a captured or a 'star' target, then capture (252) and idle it; freeze attaches ~10 s, burn moves it each frame. | host script-call logs, two-copy benches | 2026-12-20 |
| RF70 | In the host's game the friend's copy was party slot 2 only while the friend was in Wisdom (in the logs, 9 picks: `P_EX100_MAGF` or its Roxas twin), and the Lords froze or burned it there as a companion. | host script-call logs, two-copy benches | 2026-12-20 |
| RF71 | Lion Sora's body texture is `P_LK100.mdlx`'s HD -0 (2048x1024: mane, fur, face) and his HUD portrait `P_LK100.a.us`'s -5 (1024x512): both, recoloured and loose, showed on the lion and his HUD. | `loose_look` bench, Pride Rock | 2026-12-20 |
| RF72 | The lion's twin rows work as the form twins do: `P_LK100` 0x28A -> 0x5A95 `P_LK100_RX`, its close-up `H_EX640` 0x5D1 -> 0x5A96. At Pride Rock each game shows the host's lion plain and the client's recoloured, its own HUD face and the other player's chip included. | two-copy bench `twin_costume --worlds LK` | 2026-12-20 |

## Leads (RL)

- **Mesh onto an existing skeleton:** (RL1): Confirmed: a mesh packed by the same OpenKH code loads and moves in game, see
  RF8. OpenKH's MDLX editor imports an FBX/DAE mesh (Assimp) into the open model; with `KEEP_ORIGINAL_SKELETON` (on
  by default) it keeps that model's bones. Source: OpenKH source, `MdlxEditorImporter.replaceMeshModelSkeletal`,
  2026-12-19. To verify: the editor's own import into a copy of `P_EX100.mdlx`, seen in game.
- **How OpenKH's import binds a mesh:** (RL2): each weight's bone is its place in the mesh's bone list, not its name;
  it needs triangles, UVs and a weight on every vertex. It zeroes the group attribute bits, builds a texture entry
  with no face animations and drops the shadow unless told to keep it. Source: OpenKH source (`Kh2MdlxAssimp.cs`, `VifProcessor.cs`), 2026-12-19. To verify: rebuild
  `P_EX100` from its own mesh and compare.
- **The face is texture animation:** (RL3): Confirmed: the tables and the motion set's slots, see RF13. Eyes and
  mouth are texture animations (TEXA) in the model's texture entry; motions (range trigger 23), cutscenes and AI
  calls start them by slot number. Source: OpenKH docs (`raw-texture.md`, `anb.md`), 2026-12-19. To verify: a live
  read of the mouth's animation work (F122) while a motion runs.
- **Bone numbers inside a model file:** (RL4): the model header's part bones (HEAD, NECK, FOOT, WEAPON_L / _R,
  SPECIAL0-3, an IK bias), the shadow model and the collision entry (bone at +6, 16384 = none) all hold bone numbers
  of that model's skeleton. Source: OpenKH `ModelCommon.cs`, `objectcollision.md`, 2026-12-19. To verify: list
  `P_EX100.mdlx`'s entries and read those tables.
- **PC HD textures go by order:** (RL5): Partly: a loose model with its HD set beside it looks like the game's, see RF8.
  `remastered/<file>/-N.dds` pair with the SD textures by order: one per texture, plus one per texture animation
  after its base texture (counts in RF5); a changed count pads or cuts the list. Source: OpenKH `EgsTools.cs`,
  `Panacea.cpp`, 2026-12-19. To verify: HD up close (a run with no HD set), Roxas's 4 under Sora's name.
- **What `.a.us` holds:** (RL6): a BAR with particle effects (PAX, each element tied to a bone), sound banks, `face`
  and `comd` images and sequences; motion triggers start its effects and sounds by number, so it goes with Sora's
  skeleton and moves. Source: OpenKH `ApdxService.cs`, `Pax.cs`, `anb.md`, 2026-12-19. To verify: Sora's `.a.us`
  with the swapped model puts effects on the right bones.

- **The open mouth is the crown's slot:** (RL7): Confirmed: see RF15.
- **Roxas's collar follows one Sora bone:** (RL8): Roxas's collar bones 100 and 209 (neck sides, X ±2.8) and 219
  (front) map to Sora's midline bone 165 under his chest, 3 to 4.9 units away, so his collar moves with it. Not the
  shoulders, which sit at X ±5; they look right after the arm fix (RF14). Source: OpenKH reader, 2026-12-19. To
  verify: only if the collar looks wrong in a later look; it showed nothing in yours.
- **The crotch follows Sora's left belt chain:** (RL9): Confirmed: see RF16 and RF23.
- **How the game finds an object row:** (RL10): Confirmed: a new row at an unused id is found, see RF26; the table in slot 0, slots 1 and 2 empty, see RF33. `exe+0x3E0F10` searches slots 0, 1, 2 in order, skips empty ones, first match wins. `exe+0x3DFEB0(objId)` keeps the id's low 28 bits, swaps party place ids (0x236-0x240, 0x2C0, 0x319, 0x31A, 0x3EE, 0x62A, 0x62B) for a member's, then `exe+0x3E0F10` binary-searches up to three id-sorted tables (pointers at `exe+0x2A25030`; count at +4, 0x60-byte rows from +8). Source: Ghidra, 2026-12-19. To verify: the id swaps by a breakpoint on `exe+0x3DFEB0` (Ghidra only).
- **One file under many names:** (RL11): mod.yml's `multi` list writes one asset under every name it lists, so a package could carry one Roxas model and one HD set for all twins. Source: OpenKH `OpenKh.Patcher/PatcherProcessor.cs` and `docs/tool/GUI.ModsManager/creatingMods.md`, 2026-12-19. To verify: a Mods Manager build writes them under names the game lacks, and they load.
- **Who fills the table slots:** (RL12): only `exe+0x3E0E00` (first empty slot; with all three full it writes to address 0, a crash), called only from `exe+0x3E0440` (`00objentry.bin`) in the one-time init `exe+0x39CAF0`; nothing clears a slot. So a table of ours in slot 1 would be searched and never displaced. Source: Ghidra, 2026-12-19. To verify: the DLL's own twin rows in slot 1 let the copy wear 0x5A5A with no table file; that test fails today for our own reason: about 28 of our checks accept an object row only inside `exe..exe+0x3000000` (`puppet.cpp:275`).
- **The member table sizes the player area:** (RL13): Confirmed: a larger size there gives the area more room, see RF36. On a world change `exe+0x3E2EB0` walks OpenKH's `memt` (52-byte rows: world, story flags, PlayerSize +8, FriendSize +0xC, 18 objects); the last matching row with a size above 0 sets `exe+0x29FB430` (player area) and `+0x434`/`+0x438` (friend area), its objects fill `kCharObjects`. RF35's 0x419A00 equals OpenKH's PlayerSize example. Source: Ghidra and OpenKH, 2026-12-19. To verify: a bigger size gives the area more room in the probe.
- **How a room asks the player's files:** (RL14): Confirmed: a hook after it sees 0x236 asked into 0x8FC, see RF36. `exe+0x3E0460(objId, group, kind)` asks one spawn entry's files; for 0x236 it asks character 0's object by `exe+0x3E0660(obj, group, 4, 7)`, then in a form that form's object into 5000. `exe+0x3E0660` asks the model, the motion file and the `.a.us`, each by find-or-add `exe+0x39E000(path, group, 0)`, then the weapons at group + 1 (group 0 and up). Source: Ghidra, 2026-12-19. To verify: a hook after it sees 0x236 asked into 0x8FC.
- **Area sizes reserve, they don't cap:** (RL15): the place step `exe+0x39D590` starts an area at the running cursor and moves the cursor on by the area's size; files past it push the cursor further, which crashed one bench run (RF37). `exe+0x3A09B0(path)` returns a file's size (0 if absent); find-or-add with size 0 stores it rounded up to 0x800 at +0x50. `exe+0x39D010(group)` frees exactly one group. Source: Ghidra, 2026-12-19. To verify: a grown player area in the probe.
- **Space Paranoids' glow is a layer behind the suit:** (RL16): Confirmed: a Roxas model with the glow layer under see-through lines glows there, see RF64. Every Space Paranoids texture of Sora's has alpha 128, the face's too, likely the PS2's opaque. Source: OpenKH reader, 2026-12-20. To verify: a pkg file's texture with alpha 255 draws the same as with 128.
- **A face animation block counts its entry's textures:** (RL18): the first short of every TEXA block (OpenKH's `Unk1`) equals its texture entry's GS texture count in all 561 TEXA blocks of the game's `obj` models; Roxas's glow body sets 3. Source: game files scan, 2026-12-20. To verify: a model whose count is wrong misdraws or stops its face animation.
- **HD found by palette slot, a formula:** (RL19): Panacea's HD offset for the n-th 8-bit GS texture, picture + n x 0x10, equals picture + 4 x (CBP - 0x3A00) for the game's palettes at 0x3A04 and 0x3A08, which would explain RF63's miss at 0x3A10. Source: Panacea's code, 2026-12-20. To verify: a GS texture at CBP 0x3A0C finds an HD entry at picture + 0x30.
- **Player model files get a flag at load:** (RL17): after a file is read, `exe+0x3A0C60` sets bit 0x80 in byte 3 of the data of any file whose path starts with `obj/P_EX100` (0x40 for `gumiblock/tex.bar` and `tex2.bar`); our twin names keep that prefix. Source: Ghidra, 2026-12-20. To verify: byte 3 of a loaded twin reads 0x81 in a probe.
- **Which battle voice a body loads:** (RL20): `exe+0x3CDE50(objId, buffer)` reads `voice/us/battle/<world><n>_<name>.win32.scd` (`jp` when the language is 0 or 7): the name from the table at `exe+0x74BEB0` indexed by the object row's +0x4C (1 sora ... 14 roxas), `<n>` the area's Arif voice. Roxas's only file is `tt0_roxas`; `P_EX100.a.us` and `P_EX110.a.us` hold no sound bank. Source: Ghidra and game files, 2026-12-20. To verify: a loose `<world>0_sora` swap plays in that world.
- **Three voice slots, one per party member:** (RL21): slots at `exe+0x2A244A8` (12 bytes: flags, character, voice number), filled at each room load by `exe+0x3CDD60` for 0x236-0x238; a slot's index is its sound-engine voice bank (0-2). With all three full a fourth goes past the array. Source: Ghidra, 2026-12-20. To verify: a probe reads Sora, Donald and Goofy in slots 0-2 in a field room.
- **A body's voice is bound at spawn:** (RL22): `exe+0x3D5840` gives the body a voice object at +0xD78 (handle +0xBB4) whose bank (+0x20) is the slot holding its row's character (`exe+0x3B5B20` reads row +0x4C, 79 callers); no slot, no voice object. `exe+0x3DAD90(body, line, priority)` queues a line on it (57 callers, the voice table's two among them); the object plays it from bank +0x20 later. Source: Ghidra, 2026-12-20. To verify: a probe of the copy's voice object reads bank 0.
- **The voice table picks a line per moment:** (RL23): Confirmed: bodies ask their lines through it, see RF68. `exe+0x3CDB60(character, moment, other, &priority)` searches `00battle.bin`'s `vtbl` (pointer `exe+0x2A244E0`; 14-byte rows: character, moment, priority, five line/chance pairs). Roxas (14) has 14 moments, Sora (1) 23, same moment numbers, other line numbers; Roxas lacks 8, 11-13, 22-25, 34, 36. Source: Ghidra, OpenKH's 00battle doc, 2026-12-20. To verify: a picked line of his plays for each of his moments.
- **Voice bank 3 looks free:** (RL24): Confirmed: see RF66.
- **Form model files carry their own parts:** (RL25): `P_EX100_MAGF.mdlx` (and each costume world's Wisdom) has a BAR type-3 script entry `wisd` (0xABE bytes), Limit Form's `limi`; Anti's type-23 collision differs from the base one's. Twins built in the base file lost them: in one run the Roxas Wisdom body made none of the shot calls plain Sora's Wisdom makes (`trap_obj_effect_start` 20, magic thread 215) and its shots did no damage. Source: file read, logs and interactive bench, 2026-12-20. To verify: rebuilt twins make those calls and their shots cost enemy HP.
- **Adding a voice bank replaces one of the same number:** (RL26): `exe+0x1DF560` (run by `exe+0x1DF0E0`'s command) first calls `exe+0x1363B0(number, -1)`, which stops that bank's sounds and drops it from the bank list. The party loader `exe+0x3CDD60` reads its voices into one buffer and frees it after its adds, so the engine likely keeps its own copy; a slot already holding the same character and voice is not read again. Source: Ghidra, 2026-12-20. To verify: bank 3 added twice is listed once.
- **The lion's other HD textures:** (RL27): `P_LK100.mdlx` -1 (384x4608) holds his eye strips; his scene close-up `H_EX640.mdlx` has -0 the face and -1 the body's texture (the same size and see-through texels as `P_LK100` -0). Source: this PC's game files, 2026-12-20. To verify: a Pride Lands scene with the close-up's textures recoloured and loose.
## Sessions (R)

### R1 (2026-12-19): branch set up

- Branch `roxas-client-model` made from `main` at b3cf78b, local only. A local pre-push hook refuses any push that
  names the branch or contains its first commit, dc3d091 (four cases tested by feeding the hook ref lines).
- Your news: the authors of Sora-replacement models you contacted declined, so we build Roxas from the game's own files.
- Skeleton check (throwaway .NET program in the scratchpad on OpenKH's `OpenKh.Kh2.dll`, `P_EX100` vs `P_EX110`):
  index by index 96 of 228 parents differ; dropping each Roxas bone in turn, the best still leaves 93; matching by
  nearest rest place gives only 98 distinct Roxas bones for Sora's 228, 61 with consistent parents; bones per depth
  differ (Sora 1 2 2 2 8 8 24 28..., Roxas 1 2 2 2 13 13 5 5 24 24...); leaves 59 vs 68. So not "one extra bone":
  a different tree on nearly the same body (RF1, RF2). Of Sora's 110 weighted bones, 79 have a Roxas bone within 2 units.
- The "Sora's 228 + 1 extra at the end" in `docs/Roxas_Model.md` was the community model's file, not the game's Roxas.
- Your picks: a script on this PC builds the model, the friend package ships it; first step the base outfit as a plain
  file swap in one bench copy.
- Research pass, 3 Opus agents (tools and formats only, no community model files opened):
  - Blender: no add-on reads or writes KH2 models (web search, not proof); OpenKH (Apache-2.0) is the only writer. The
    FBX route through Blender is risky because the import binds bones by list place (RL2). Nobody linked to Topaz or
    GuidingHeart found (the Nexus credits stay unread).
  - OpenKH code: a .NET 8 program can read both models, weight Roxas's vertices to Sora's bones in code and pack them
    with OpenKH's own VIF classes, then write the file: no Assimp, no GUI, no Blender. OpenKH issue #1300: packing can
    throw on meshes with many multi-weight vertices; the workaround is a lower `MEMORY_LIMIT`.
  - Game data: keep Sora's file and swap only the mesh groups and the texture entry, so the part bones, shadow,
    collision, `.a.us` and Keyblade bone stay Sora's (RL4, RL6). Open risks: face slots (RL3), group bits, HD order (RL5).
- Second reads (same throwaway program): file entries, face animations, group headers (RF4, RF5); weight sources:
  remapping Roxas's own weights to Sora's nearest weighted bone (72 of 112 bones within 1 unit, RF6) beats copying
  from Sora's nearest vertex (median 0.2 to 1.6 units away by group, up to 8.4). Remap first, transfer as the fallback
  for the far bones. Bench copies and your own game share the OpenKH `mod/kh2` folder: the swapped file goes there for
  the bench run only (both copies show Roxas) and comes out after.
- `tools/make_roxas` (.NET 8 on OpenKH's installed DLLs, the `tools/catalog` style; run from the repo root:
  `dotnet run --project tools/make_roxas`). Self-check, Sora rebuilt from his own mesh: 4 groups, 3024 triangles,
  every corner decodes back with the same place, UVs and weights. Roxas on Sora's skeleton: 24 groups, 3122
  triangles, every corner at its rest place, every vertex's weights sum to 1 on real bones. Mapped over 3 units
  (Roxas -> Sora): 5->38, 20->9, 35->38, 37->27, 39->27, 100->165, 116->163, 118->140, 120->140, 122->163, 125->161,
  127->163, 129->163, 131->143, 135->147, 141->155, 143->149, 155->155, 157->161, 159->161, 209->165, 219->165,
  224->5, 226->36, 228->5.
- Self-check tightened (advisor): each triangle keeps its winding, and the kept parts match the game's files byte for
  byte (reserved head, bone data, bones, shadow, collision, texture entry). The shadow is identical, but the game's
  model entry ends in 16 zero bytes after it that OpenKH's writer leaves out. Neither model has vertex colours or
  normals. The check output gets Sora's own 6 HD textures, Roxas's output his 4.
- Forced failures (scratch copies, one line changed each): bones shifted by one, packed places moved 0.1 units,
  triangles flipped, shadow dropped: all FAIL, exit 1. A first try moved the unused `AbsolutePosition` field and
  changed nothing: the packer writes the bone-relative places.
- 12 Roxas bones had two Sora bones as near (lowest index taken): 2->2, 37->27, 39->27, 41->2, 56->79, 59->82, 62->82,
  87->79, 165->171, 168->174, 171->174, 196->171.
- Bench 1 setup: OpenKH's `mod/kh2` has no `obj/P_EX100.mdlx` or `remastered/obj/P_EX100.mdlx/` today (only our
  `.mset`), and `bench.py` doesn't run `deploy.py`, so the bench adds the files and removes them after. Proof of load:
  the game's file list (`file_list` in `tools/test_extra_copy.py`, size at +0x50) shows `obj/P_EX100.mdlx` at
  480,908 bytes, not the game's 437,008.
- Sizes: the rebuilt Sora is 480,908 bytes against the game's 437,008 (+10%: OpenKH's packer writes no triangle
  strips); the Roxas file 452,348 against his own 461,408. Output in `build/mod_assets/roxas` and `roxas_check`.
- The script stays uncommitted until a bench shows its file in game (CLAUDE.md, Git).
- Committed on your word: `tools/make_roxas` (147f6ab), before bench 1.
- Bench `model_swap` (`tools/test_extra_copy.py`, one copy, save 59, HB 04/06): the first run said FAIL with no
  crash: my check wanted the exact size, but the list rounds up to 2 KB (RF7); the `.mset` control showed it
  (2,703,924 -> 2,705,408) and our model's 480,908 showed as 481,280, not the game's 438,272. With the rounding:
  PASS (65 s). `--model none` (FORCED FAILURE CASE): the list showed 438,272, FAIL as expected. After each run the
  model files were gone from `mod/kh2`. Sora cropped from `model_swap_check_front` beside `model_swap_none_front`
  (the game's own): no difference seen, but at a 1264x720 window a screenshot can't tell HD from the PS2 textures.
- Scenario reworked on the advisor's points: registered on its own lines after `SCENARIOS` / `ONE_COPY` (no merge
  clash with main's new scenarios), `--human A` holds until you close the window, the title names the model. Rerun:
  PASS, files gone. The `--human` path hasn't run yet.
- Bench 2, automatic part (`model_swap --model roxas`): PASS (list size 452,608 for the 452,348-byte file), no
  crash, model files gone after. Screenshot `model_swap_roxas_front`: Roxas in Sora's place, idle pose, Keyblade in
  hand, no stretched parts (RF9). Next: your look (`--human A`), started when you're at the pad.
- Bench 2, your look (`--human A`, 265 s, no crash, files gone after): looks good overall; elbows pinch, shoulders
  off, mouth open, blinking fine (RF10); your screenshots of a run, a swing, a potion and the Keyblade raised.
- Mouth, ruled out: the textures (SD and HD base mouth and Sora's idle slot 76's sprite on Roxas, sprite 3, are
  closed; HD sheets in SD order: `-2` eyes, `-3` mouth, 4x). Found: the crown slot (RF12, RL7); our `crown.cpp`
  and the game's pick both set it.
- Arms: RF11 (structural twins exist; the nearest-bone rule picked the forearm for the elbow bones). Shoulders: RL8.
- Shoulders: RL8 first said bones 100, 209, 219 were the shoulders; their rest places say collar (X ±2.8 and front,
  Sora's shoulders at X ±5), so RL8 now says collar. Slot comparison and trigger scan written as RF13 (RL3's check).
- Script: twins where the skeletons match (97 twins, 4 weighted bones moved: 62, 87, 171, 196; a6bed0d) and the
  crown slots emptied on Roxas's face (8 entries; 371bb9b). Forced runs: a wrong twin, an extra slot, the unpatched
  entry: all FAIL. Bench 3 automatic PASS (452,860 bytes, list 454,656); your look (352 s, no crash, files gone
  after): elbows, shoulders, hands, mouth right (RF14, RF15); a stretch at the crotch to his left (RL9).
- Crotch, first try: vertices on bones over 10 units from their nearest Sora bone (37, 39; 11 vertices) took Sora's
  nearest vertex's weights (thighs 24 and 53, up to 4.1 units; forced run: FAIL). Automatic bench PASS; your look
  (271 s, no crash, files gone after): no pull to the left, but the middle opens wide (RF16). Not committed; the
  script is back to 371bb9b.
- Crotch, second try: 37 and 39 pinned to their first parent Sora has (bone 3; rule: no twin, over 10 units; forced
  run: FAIL). Automatic bench PASS; your look (224 s, no crash, files gone after): the middle holds, but a pull to
  his right and the back of the hips off (RF17). Reads: the panel's neighbours are the thighs (16, 31 on Sora's 24,
  53, mirrored), the pelvis and bone 5 on Sora's 38 (RF18). Pin kept uncommitted.
- Hips, third try (uncommitted): middle stays middle (5, 37, 39 to Sora's 3, 228 to his spine 66; forced run FAIL)
  and the panel half on the hips, a quarter on thighs 24 and 53 (forced run FAIL). Automatic bench PASS; your look
  (307 s, no crash, files gone after): front right, back flat and notched, a piece near his left hip sinks in a
  hanging pose (RF19). Reads: the seat's neighbours are the thighs and 20, 35 (on Sora's 9, 38); the family under
  the pelvis is 5, 18, 20, 33, 35, 37, 39, and 18, 33 sit at the waistband (height 90-91, above the hip joints).
- Hips, fourth try (uncommitted in the working tree): one rule for Roxas's pieces under the pelvis with no twin and
  vertices below the hip joints (5, 20, 35, 37, 39): half on the pelvis, the rest on their side's thigh (forced run,
  both sides on one thigh: FAIL). The front fix before it is committed (dc53bde). The automatic run now takes a back
  screenshot after the first walk. Automatic bench PASS; your look (274 s, no crash, files gone after): back notch
  unchanged (RF20). Next: read the back middle's vertices (RL9) before another build; keep or drop the fourth try
  then.

### R2 (2026-12-19): the back of the hips

- Read the back of the hips in our fourth-try build with a throwaway OpenKH reader (scratchpad): the back middle rode
  Sora's bone 3 half and each thigh a quarter. Sora's bone 3 carries none of his own vertices, bone 2 above it 539, and
  his whole mesh is one bone per vertex (RF21). Roxas's 41 goes to Sora's hip bone 2 by a tie, not his spine's 65
  (RF22; not the notch, left for later). RL9 rewritten.
- Hips, fifth try (your pick A, uncommitted): the middle pieces' walk climbs on to the first Sora bone his own mesh
  rides (3 -> 2), and Roxas's pieces under the pelvis (5, 20, 35, 37, 39) ride bone 2 alone; the thigh shares and their
  code are gone (the fourth try's). New check: every weight lands on a bone Sora's mesh rides. Forced run (climb off,
  scratch copy): FAIL on 5, 20, 35, 37, 39, exit 1, no Roxas file written. Build PASS: 452,220 bytes, corners on one
  bone each except Roxas's own 211 two-bone ones. If the back still looks off: the waistband and belt pieces (18, 33,
  224, 226) off Sora's small hanging bones (7, 36, 5) onto bone 2 next (your pick, option C).
- Fifth try, automatic bench (`model_swap --model roxas`, save 59): PASS (65 s), list size 452,608 for the 452,220-byte
  file, no crash, model files gone after. Screenshots `_back` and `_front` (standing, after the walk): the seat whole,
  no notch seen at the back middle, the front as before. Next: your look (`--human A`), started when you're at the pad.
- Your look (`--human A`, 165 s, no crash, files gone after): front and back fixed, standing and hanging; walking, the
  weights look a bit off (RF23). Your screenshots: the front, the back, a hang and a walk. RL9 confirmed.
- Walking, your read: his legs look like stiff rectangular sticks where they meet the hips; kept as is for now, players
  won't spend the game watching him walk (your call). Read the band where the legs meet the hips (throwaway reader):
  our build rides the bones Sora's own skin rides there (2, thighs 24 and 53, knees 12 and 41, RF24) and keeps
  Roxas's own 7 two-bone places per leg (seat edge, knee). An idea for later, not built: give the thigh's top row a
  small share of bone 2, as Roxas's own seat edge has (0.95 / 0.05).
- Next step, your picks: Roxas's HD set ships, the package limit is 30 MB (DECISIONS row 107; cedf843). Prior art:
  Volpestyle's docs have no per-player body swap. Read: the copy's look path (`form_look.cpp`) wears any object row;
  a default-form row gets no second Keyblade, and its Keyblade finds `W_EX010.mset` by the body's motions. Sora's
  world costume rows are the pattern (RF25); the row lookup (RL10, Ghidra).
- The copy-wears-Roxas proof, built (uncommitted): `tools/make_roxas` also writes `build/mod_assets/roxas_look`: a loose
  `00objentry.bin` with row 0x5A5A (Sora's 0x54 with model `P_EX100_RX`; the game's table writes back byte for byte,
  the new one differs by that row only, the row from Sora's by its id and model name; forced run with one more field
  changed: FAIL, exit 1), `obj/P_EX100_RX.mdlx` (our Roxas), `obj/P_EX100_RX.a.us` (Sora's, by RF25) and both HD
  sets. Test command 18 `formlook` takes an object id above 10 (`form_look.cpp`, one line); `debug_cmd.py` reads hex.
  Bench `roxas_look` (two copies, save 59): the host's copy wears the row. Deployed for the bench (60e25895ecd3); the
  friend's DLL (bd5fc71a6867) is backed up in `dist/` and goes back after.
- Bench `roxas_look` (two copies, save 59): PASS (74 s). The host's copy wears 0x5A5A: its 6 files (4130 KB) loaded in
  156 ms into our copy buffer, its Keyblade on `W_EX010.mset`, no second Keyblade; both games' own `P_EX100.mdlx`
  at the game's size; files gone after. Screenshots: Roxas walking and swinging in the host's game, both players Sora.
  Your note: Roxas shows in the host's game only, as planned (the client's own player is step 4). RF26.
- Forced runs, all FAIL as expected, no crash, files gone after: no table (no object entry), no model (given up after
  15 s; an empty list entry stays for the room), budget 0 (declined, 4130 KB). RF27.
- Debt counts (DEBT_REVIEW 5): the `src` diff adds no `__try`, hook, `shortcut:`, address or read helper (`__try` 391,
  hook lines 186, `shortcut:` 77 in `src`, as on `main`).
- Still open, your picks: who plays Roxas (always the client, or a pick); in the client's game, may the host's copy
  show as Roxas at first (route A, files only) or must it stay Sora (route B: the row on the client's own player).
- After the advisor's done check: the swirl by Donald in the host's shots is the room's (also in the no-row run, copy
  Sora). The 4130 KB is mostly second copies (RF28): sharing them is step 3's design question. Roxas's HD look under
  the new name is unseen (he's a few pixels tall in every shot). `roxas_look` needs the branch DLL: on the friend's
  DLL command 18 takes 0x5A5A as a form number and the run fails like a model fault; check the installed hash first.
  The friend's DLL (bd5fc71a6867) is back in both install places; the mod folder is clean.
- Your answers: the client always plays Roxas, the host stays Sora (DECISIONS row 107, replacing 2026-11-12's pick);
  he looked fine in the host's game (RF26); in Drive Forms he should keep Roxas's model if easy (your ask; today a
  form swaps him back to Sora's form model, Revert back to Roxas). Read: every Sora body shares one skeleton (RF29),
  so his model fits every form's motions; each form's own effects file means one model name per form.
- Your picks: Roxas's model with his HD set in every form, Anti included (about 61 MB zip, accepted); recolours per
  form and per costume world later; costume worlds get his model too; the HUD portrait is the prologue Roxas's.
- Built (uncommitted, waiting for your look): `tools/make_roxas` writes 7 twin rows (each body's row with model
  `<name>_RX`: Roxas, that body's motions, its `.a.us` with the prologue Roxas's face, both HD sets; checks: the game's
  rows unchanged, each twin differs by id and name only, the face patch touches only the face; forced copies FAIL), and
  a client table with the pairs' names swapped. Bench `roxas_client` (one copy, the game's own body choice, no DLL
  code): PASS 12/12 (RF30); forced run with the unswapped table: Sora, FAIL as expected. `roxas_look` again with the
  branch DLL: PASS, the friend's chip shows Roxas (RF31). The friend's DLL is back; mod folder clean.
- Not reached: Anti Form (not on the menu); costume worlds (no twins yet: 28 more bodies, each its own `.a.us`).
- Your look: bodies and portrait right; the friend's chip sat too low (RF32: his face layout's built-in 6-unit move,
  made for the big gauge, kept at full size in our half-size chip). Fix (your OK 2026-12-19: 'as good as it can be'):
  `ScaledFace` leaves every face animation's move out of the chip's copy. `roxas_look` PASS; his eyes now level with
  Sora's, his jacket ends above the ring's bottom. Built fcb314e2c152; the friend's DLL is back. Debt counts: the
  `src` diff adds no `__try`, hook, `shortcut:`, address or read helper.
- DLL step, research (two code-reading agents, the table probe, Ghidra, one skeptic): your picks 2026-12-19
  (DECISIONS row 107): the twin rows in the table file as benched (RF34: no overwrite), not built by the DLL in slot 1 (RL12): about 28 of our checks trust the copy's row only inside the
  exe (`puppet.cpp:272`, `stand_in.cpp:166`, ...), so a row in our memory would make the copy count as dead. One map
  twin <-> Sora body for `FormOf`, `FormLookCopyHolder`, `stand_in.cpp:540` and the Drive preload; the client's swap
  at the title only, reversible, with the cutscene twins' Sora check by id 84 (`cutscene_twin.cpp:182`). The copy's
  base body: spawned as the twin (route A, picked, after a Ghidra pass on the room's player file request) or worn as a look
  (route B, the fallback: about 4 MB a room and a wrong-character moment at each room entry). No packet change either way.
- DLL step, built and benched in four commits (debt counts each time: no new `__try`, hook, `shortcut:`, address or
  read helper after 33f0829's one of each):
  - a547dd7: the copy spawns as twin 0x5A5A once its two files are loaded, else 0x54 with a log line (RF38).
  - 841183f: the copy's form looks are the forms' twins; a twin whose files are missing falls back to Sora's form
    row, form by form (RF39).
  - The client's swap: every pair or none, checked once a session (model and `.a.<language>`, else `.a.fm`, as the
    game picks); nothing changes in the field. `twin_area` checks four cells: the host's player and the client's copy
    Sora's rows, the client's player and the host's copy `_RX` (RF40). Forced: Roxas's base model missing, the client
    stays Sora and both copies fall back to 0x54; Valor's twin missing, the client's game all Sora, the host's copy
    Roxas except in Valor. No crash in any.
  - `twin_form --look` case 1: in the client's game the scene's own Sora is Roxas in Limit Form and the host's twin
    wears `P_EX100_RX` (Roxas): the scene twin's other-player body (`PeerFormObject`) still maps to the base row. Case
    2 timed out at the title after the scene, the bench's known one-case-per-run limit.
  - Known limit: a client whose Roxas files are missing plays Sora, but the host's game still shows it as Roxas (no
    packet says so); the package ships both games the same files.
  - Bench `look_back` (new): the friend through LOAD (CO-OP) has Roxas's names, still at the title (the player area
    empty there), and Sora's back when the plain LOAD row is confirmed, before the save list opens; save 1 of the Steam
    save's sandbox copy (a prologue save) then loads with no `_RX` file. PASS 3/3. The guard's other branch (files still
    listed when co-op changes) has no forced run: the title had none listed each time.
  - The scene shots: in both games the two scene characters stand in the same frame of the scene's motion, Roxas's
    renamed rows included (no bind pose).
  - Scenes (your go 2026-12-19, 'Start the scenes'): `PeerFormObject` gives the other player's body as its twin row
    (in both games: the twin rows hold the names that show the other player's character); the form looks' and the
    scenes' installed check now share one helper on the game's language. `twin_form --look` (wants: the host's form
    under Sora's name, the friend's under `_RX`, in both games) PASS for host Limit and friend Limit, each recorded 30 s
    in both windows (`--record`, new) and sent to you; forced no-model: the old look, FAIL as expected, no crash (RF41).
    Close-ups (H_EX500 and its forms) have no twins: the friend's close-ups stay Sora's face.
  - Close-ups (your note 2026-12-19: the whole close-up model, not just the face): Roxas's prologue close-up exists
    but on its own skeleton (RF42, RF43); in the recorded scene the friend's close-up twin is Sora's whole model in
    close-ups and the hug shot (RF44). Options put to you: a Roxas close-up built like the field one, the field twin in
    the close-up slot, or hiding the friend's close-up twin.
  - Close-ups, option 1 (your pick 2026-12-19): faces move by bones only (RF45); Sora's close-up rows (RF46). The
    advisor's order: self-check, the body map on the close-up pair, the head mapped by part, a plain file swap first.
    `make_roxas` step 2b (new): step 2's map moved into `BodyMap` (the field output hashed the same before and after,
    105 files); Sora's close-up rebuilt with his own bones PASS; Roxas's on Sora's: the body by step 2's rules (97
    twins), each head bone to Sora's head bone in the same part (jaw, rest of the face, hair) whose carried vertices'
    centre is nearest, a Sora bone at the very same place first: brows, eyes, eyelids, lips 0.0-1.6 apart, his chin on
    the jaw, teeth on teeth; the eyelid roots' pieces behind the eyes (on bones at the head's place) on the head, not the
    eyeballs. Hair 1.7-9.3 apart (no counterparts). The same-place rule came from the advisor's catch after the first
    run: eyelid bone 182 had gone to 181 by centre while its mirror went to its twin. A mirror check now holds (44 face
    bones, each to its target's mirror; tree depth breaks the tie where a parent and child rest at one place). Bench `twin_form --closeup` (new switch: the close-up loose as Sora's `H_EX500.mdlx`), case 0,3,
    recorded 40 s: PASS, both games list our file at its size, no crash (RF47); grids, four full-size close-up frames
    and both clips sent to you. After the eyelid fix: rerun PASS the same way. Your look at the first build's clips: his
    right eye's outer lid didn't close (bone 182's wrong ride); eye crops of both builds at the same moments show the
    fixed build closing both lids alike, sent to you with its clips. Not looked at: other scenes, form close-ups (`H_EX500_<form>`), costume worlds. Waiting for your look
    before the twin rows and the DLL; nothing committed yet.
  - Close-up twins (your go 2026-12-19, "Continue, yes"): `make_roxas` step 3 adds twin rows `0x5A61`-`0x5A66` for
    Sora's six close-ups, each with Roxas's close-up file and H_EX510's HD set; each form close-up's kept parts match
    the base's (RF48). DLL: the six pairs join `kTwins` (13 pairs, the count from the table); the installed check skips
    the `.a.` file for a close-up (none exists); `PeerFormObject` gives the close-up's twin as it does the body's; the
    scene scan knows `0x108` by id (renamed by the swap). Bench `twin_form --look --record 40`: case 3,0 PASS and case
    0,3 PASS, each game's file list holding the host's close-up under Sora's name and the friend's `_RX`, never the
    other way (new check); grids looked at: the host's close-ups Sora, the friend's Roxas beside him. Forced
    `--look-case no-closeup` (new): FAIL as expected, the client's game "obj/H_EX500_RX.mdlx is NOT installed: the
    client plays Sora", the host's game showed the friend's close-up as Sora's, no crash (RF49); its grid: the host's
    game had the friend as Roxas in wide shots and Sora in close-ups, the client's game all Sora. `twin_area` 10/10 and
    `look_back` 3/3 PASS. Branch DLL `9326ec928934` for the runs, the friend's `bd5fc71a6867` restored after. Debt
    counts unchanged: `__try` 392, hook lines 187, `shortcut:` 78, private `Read` helpers 0.
  - Size: each close-up twin is its own copy, 10.0 MB on disk (model and three HD textures), 3.2 MB zipped; the six
    add 19.1 MB to the friend package (one shared file at packaging, RL11, would make it about 3 MB, plus the four
    tinted forms' own clothes textures, below). Not loaded in a game yet: the Valor, Wisdom, Master and Final close-up
    twins (save 45 allows only Limit Form), RF48 their only proof.
  - Known limit (since the scenes step): a scene that names Sora's body or close-up row directly (not the stand-ins,
    a few do: `cutscene_twin.cpp` IsSora) gets no other-player row, so its two Soras show Roxas in the client's game and
    Sora in the host's. Not seen in a run yet.
  - Drive Form colours (your picks 2026-12-19: Valor red, Wisdom blue, Master yellow, Final white; Limit plain; Anti
    later; natural but noticeable). Roxas's clothes have a texture of their own (RF50), so face, hair and skin are safe
    by leaving the other textures alone. Prototype in Python first: each cloth pixel tinted in OKLab (its lightness
    kept, so folds and shading stay), cloth told apart by colour (light, a little warm-yellow; metal, checks, the black
    shirt, the red strap and the gutter untouched; the mask was tightened twice after a look at it). Written straight
    over the look folder's HD copies, `roxas_client --record` (new: films the window, each form held 8 s with a side
    step): the forms showed tinted with the model files unchanged (RF51). Soft and medium sets benched side by side:
    medium picked, Master's yellow raised (chroma 0.12 to 0.15). Then `tools/make_roxas` step 3 tints the four form
    twins' HD clothes texture (field `-0.dds`, close-up `-1.dds`), checking each is plain 32-bit BGRA, is its
    texture's HD (shrunk, it matches it at 13.5 against 62.9 for the other), and that the folder's other textures are
    Roxas's own. Its output matches the Python one byte for byte but for 3 bytes off by 1 (rounding); the plain twins'
    textures are untouched. Master's jacket sits at the edge of what the screen can show (61% of its pixels have blue at
    0, shading kept in red and green): more yellow needs a warmer hue or a lighter tone, not more chroma. Close-up seen
    once: the Valor-tinted texture under the loose close-up (`twin_form --form-cases 0,3 --closeup --record 40`, PASS):
    a red jacket, collar stripes and checks clean. Size: no change against today's build (each twin has its own copy);
    at packaging the eight tinted textures can't be shared, about 1.2 MB each zipped. The 256-colour texture inside the
    model stays plain (`shortcut:` in `make_roxas`).
  - Next: Anti (test command 18), a costume world, packaging.

### R3 (2026-12-20): costume worlds
- Your picks: costume worlds first, Roxas's own model there with Sora's palette for that world carried over to him,
  skin included where Sora's changes; Limit and Anti in normal worlds another day.
- Built (uncommitted): `tools/make_roxas` adds 28 costume body twins (0x5A67-0x5A82) and 18 costume close-up twins
  (0x5A83-0x5A94). Each close-up twin is built on its own close-up file with the base map (RF53); the six earlier ones
  come out byte for byte as before. Christmas Town's face HD check takes 512x1024 (RF54). The Drive Form tints stay on
  the normal-world bodies. `roxas_client --warp W,R,P1,P2,P3` runs its stages in a costume world.
- Benches: `roxas_client --warp` in 0E/00, 0E/06, 11/01 and 0D/02, with the game's table (Sora, for reference) and with
  the client's: every stage reached shows the costume twin at our size, no crash (RF52). Timeless River PASS 12/12;
  the others 6/9, the forms the ally leaves out (RF56).
- Colours (`make_roxas` step 4; its output equals the prototype's that made the previews, byte for byte): skin and hair change as Sora's do there (Halloween and Christmas
  Town: warm colours at half chroma, L x0.95; Space Paranoids: hue 230, chroma x0.23; Timeless River: grey). Clothes:
  Halloween Town charcoal; Christmas Town red jacket, black trousers; Space Paranoids navy, his whites, reds and every
  piece's edge in Sora's line colour for the form (RF55); Timeless River grey. HUD portrait recoloured per world.
  Your look: Halloween Town, Christmas Town and Timeless River "look great"; Space Paranoids: back and trouser lines
  asked, added as seam lines along every piece's edge.
- Research: Space Paranoids' glow is a second layer under the suit (RF55, RL16); Roxas's painted lines can't glow.
- Your picks: try the real glow, one bounded try (the painted lines stay if it fails); the colours into `make_roxas`
  now. Nothing reaches real play yet: the DLL's swap and the copy name only the 13 normal pairs.
- Glow try (scratch, three benches in 11/01, Sora's own files under twin names): the made glow layer draws like
  Sora's in Master (RF61); the base slot dropped his opaque groups for their alpha 128 (RF59, RF60: 255 draws whole),
  and the area has about 100 KB free (RF58). Roxas's twin already takes 32 KB of it; a glow copy of his clothes (about 1160
  triangles with normals, our packer's ~66 bytes each) plus a gradient picture is estimated at 90-100 KB more. Your
  pick: keep researching (the base slot first, then a glow group on the line triangles only, and the DLL growing the
  area for the client's own body).
- Base slot: Sora's base file rebuilt by our writer draws like his own once its HD alpha is in PC scale, with 38 KB
  of the area left (RF62); `roxas_client` now checks each twin at its own size (1a4eeef).
- Glow body built (`make_roxas` 4b, uncommitted until your look): Roxas's triangles within 2 texels of a line texel
  (770 of his main clothes group's 1161; all 20 of his small alpha group, which keeps them) get a glow copy under them
  (smooth normals per facing sheet, in the heaviest bone's frame, heaviest listed first; a quarter of the UVs), his
  texture entry a third GS texture for the form's gradient (Sora's `-1` as `-4`), the suit's line texels alpha 0.
  546 KB. Only the seven Space Paranoids bodies' files and HD change; every other output byte for byte.
- Benches in 11/01: first the lines showed dark with coloured specks, and a magenta `-4` changed nothing: the glow drew
  its PS2 pixels. With Sora's palette slot for the third texture the magenta showed (RF63); with the real gradients
  the lines glow cyan, Master's yellow, Final's white (RF64). The body overflows the area by 24 KB, no crash (RF65).
  `roxas_client` logs the area at every stage in a costume world.
- Each face animation block's first short is its entry's texture count in every game model (RL18): the glow body sets 3.
  Front view (`roxas_client --record` in a costume world now turns him to the camera for one shot): the jacket edges,
  zip, trousers and shoes glow; face and eyes draw (a blink not checked at this window size); no part shows through
  another while he attacks. Every output but the seven Space Paranoids bodies' still byte for byte.
- Next: your look at the glow; then the DLL: the costume twins in its twin list, the client's player area grown by its
  own base body's size over Sora's (a form's body is in the Drive area, RF65: check its room there too); packaging with
  `multi` (RL11).
- Voice (option B, your pick; fallback A): `roxas_voice.cpp` (on by default, `KH2COOP_ROXAS_VOICE=0` off) reads
  Prologue Roxas's voice once and adds it as bank 3 after each room's voices; a Roxas body's lines play from it, each
  picked from his own rows (none where he has no line). Probe runs: every line came through the voice table (RF68; my
  first check of the playing list was wrong, RF67); you on B heard his voice in both games, magic only grunts (RF66).
  Real build: `twin_voice --look` PASS (63 and 66 of his lines from bank 3); the forced missing-file run PASS (Sora's
  voice, 59 and 65 lines, bank never added; its first FAIL was the report reading a wrong label). Debt counts: `__try`
  392 (=), hooks 188 (+3: the voice's room, moment and body hooks), `shortcut:` 78 (=), private `Read` 0.
- Wisdom: in probe run 2 Roxas's Wisdom fired no shots and did no damage: every twin was written into Sora's base
  file, with no Wisdom or Limit Form script (RL25). `make_roxas` now writes each twin into its own body's file (model
  and texture swapped, every other entry the body's): all 35 checked against the game's files; only the 15 Wisdom,
  Limit Form and Anti twins (five worlds) changed; Valor, Master and Final hold nothing else. `twin_shots --look`: 29
  shots sent, 29 made in the host's game, 29 hits (Limit Form isn't in save 20). It now tries the Drive up to five
  times: a burning or frozen partner can't join one (your report).
- Costume worlds in the DLL: the twin list holds all 59 pairs (35 bodies, 28 of them the four worlds', and 24
  close-ups, 18 of them the worlds'); the client's player area grows by its own base body when that is larger (Space
  Paranoids, RF65); a check at the first frame logs any twin row the DLL doesn't know. `twin_costume --look` PASS
  20/20: in Halloween Town, Christmas Town, Space Paranoids and Timeless River both games show the host as that
  world's Sora and the client as its Roxas, through a Drive and a Revert by each; 100 KB or more left in the area; no
  drift.
- T-pose and the push in Wisdom (both with plain Sora too, so `main`'s): you saw the T-pose twice (B, 17:21:03 with
  Roxas, then with Sora). After the Blizzard Lord's freeze (`B_AL120`, F266: a grab and an idle in one frame) the
  friend's body keeps the grabber's motion file with the grab flag off, and our let-go only freed a body whose flag is
  still on (no let-go in the older logs had this case). The gold mark is the game's lock-on: in one plain run on
  `main`'s DLL the friend's lock-on sat 4 s on a `B_AL120` 94 to 250 units from him while he slid 190 to 420 units
  each quarter second; the host's lock-on took only the Lords. The largest moves (641, 396, 268) came with no target,
  so that freeze object isn't the only cause of the push. Fix (`grab_sync.cpp` EndStuckGrab): the replayed grab's
  motion file and motion are recorded, and a body still on both at the let-go is freed even with its flag off.
  `twin_shots --look`: at the freeze's let-go freed, half a second later its own file (51 shots made and hitting).
  Your run as Roxas (`twin_shots --look --human B`): no freeze landed on you; the Lords' 5 own grabs ended on his own
  file; your lock-on near targets were the Lords' Fiery Globes and Icy Cubes (real Heartless), and the host's own
  lock-on took a `B_AL120` too. Your call: the lock-on push was the bench's scripted shots, no fix. Anti Form worked
  as Roxas, with its particles (you). The Lords' freeze and burn take control only from companions,
  never from Sora (damage-over-time burns like Axel's floor fire still hurt him); you know of no other boss with it
  (you): so the host's Lords freezing the friend's copy, as a companion, is itself our bug (not fixed). Debt counts: `__try` 392, hooks 188, `shortcut:` 78 (all =).
- Runs compared (your question): the Lords took the friend's copy (party slot 2, in Wisdom, RF70) in 6 of 7 scripted
  runs and in your first interactive run (the Fire Lord's burn at 16:44:21; at its let-go, 16:44:41, his body was left
  on the grabber's file: the T-pose you saw), never in your second (they took only companions, 3 times). In the
  scripted run with lock-on samples the Blizzard Lord froze the copy 1.2 s after the Drive, and the friend's lock-on
  then sat on that freeze object (his own ice) for about 4 s. So both come from the Lords taking the copy; the scripted
  shots only kept firing at what the lock-on held. Why the copy is in slot 2: since the first commit our `HookGetFriend`
  (`puppet.cpp`) answers the copy for an empty party slot to every caller but the companion AI and the party manager
  (so Limits, Cures and the party HUD see it, F287, F296, F555); the friend's Wisdom takes Donald out, so slot 2 is
  empty. Kept logs show the copy answered for slot 2 since 2026-10-26 (Cerberus, Axel, Drive Forms) and the Fire Lord
  getting it in Wisdom on 2026-12-06: not new, not Roxas's.
- Final check before the PR (your ask; DLL 73c5b8ee6673, Monitor 2): `twin_area` (now with the friend's Master and
  Final: 14/14), `look_back`, `twin_costume`, `twin_voice`, `twin_shots --slot 59` (81 shots sent, made and hitting
  over the run, Wisdom's; Limit Form's own shots unshown: the 4 cde5bf5 and 5e01660 gave it were likely Wisdom's last
  6 s, after the 30 s counter line; Limit Form's script made 0 effect starts and its hits were melee. `twin_shots`
  now waits for a counter line after each Revert: rerun, Wisdom 51 sent and 51 made, Limit Form 0 and 0, so plain
  Attack there fires no script shot; which Limit Form move fires one is your call) and `cerberus` without the Roxas files (what main's players
  get; its let-go on the body's own file, the client logged 'no twin rows: plays Sora') PASS; `twin_form` PASS for
  each case alone (save 45 takes one case a run). Forced: `twin_area --look-case no-model` FAIL as wanted (the client
  stays Sora, no crash), `twin_voice` with the file missing PASS (Sora's voice kept). `roxas_client` FAILs on the
  branch DLL by design (it puts Sora's names back with co-op off, `look_back`'s rule) and PASSes 12/12 on main's: it
  checks the files only; its help and output now say so. Pride Lands, two copies on the branch DLL: both games show
  lion Sora for both players (the copy spawned as object 0x28A), nothing of Roxas asked, no crash. Not rerun:
  `roxas_look`, `--look-case no-form-model`, and `apart`, `larxene_mem`, `second_blade` with `--look` (each passed
  at its commit).
- Pride Lands (your picks): the client's lion Sora gets a Roxas-like recolour of the lion's own model (Roxas has no
  lion); no Drive Forms there; Atlantica left as is; before the PR. Previews (new bench `loose_look`: loose files,
  a warp, screenshots): (a) the mane in Roxas's hair colour, measured from his texture; (b) that plus a paler, greyer
  fur; the HUD portrait and the scene close-up's textures take the same change (RF71).
- The lion, look (b) (your pick): `make_roxas` step 5 writes the lion's twins as Sora's own lion files under the
  twin names, every HD texture recoloured (body -0 and -1, close-up -0 and -1, the portrait -5), byte for byte the
  preview's; the DLL's twin list has 61 pairs (36 bodies, a `static_assert` on the split). `twin_costume --look
  --worlds LK` PASS 2/2 (RF72); its first run 'passed' with 0 stages (the new `--worlds` filter missed `P_LK100`):
  fixed, and a run with no stage now fails. Debt counts unchanged: `__try` 392, hooks 188, `shortcut:` 78, private
  `Read` 0. Not seen yet: the close-up in a Pride Lands scene (RL27).
- Main merged in (7c2173b): its costume-world shots fix (de92673, F1416) folds 1.422 into 1.205. With `--look`,
  `fx_sync1 --forms 2,3 --specials`: Timeless River (0D/02, programs 1,1,0) the host sent 90 shots and the friend's
  game made 90, Roxas sent 71 and the host's made 71; Hollow Bastion 90/90 and 87/87. Strike Raid's comet dying
  early on the watcher (F1417) and Jack's crash (1.423, L2402) are main's, seen with plain Sora too.
