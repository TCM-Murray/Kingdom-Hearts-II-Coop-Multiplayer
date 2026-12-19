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
  rewrite the RF / RL cites; move the status into TODO.md; delete this file. To push the branch for its
  PR, delete `.git/hooks/pre-push` (local, not tracked), which refuses to push it.

## Status

Goal: the client player shows Roxas's model, built by us from the game's own files (the community model authors
declined, 2026-12-19). Status: research. Renumbering bones can't fit `P_EX110` to Sora's moves (RF1); his mesh needs
Sora's bone weights, by weight transfer (RF2). Next step: one research pass on tools (RL1, Blender), then your answers
on how the file is built on each PC and the first scope. Earlier research: `docs/Roxas_Model.md`.

## Two-PC checklist

One row per `src` commit area (CLAUDE.md, Code debt). Once 3-4 areas wait with no two-PC run, stop and ask for one.

| Area | Commits | Bench on this PC | What to see on two PCs |
|---|---|---|---|

## Findings (RF)

| Id | Finding | How verified | Date |
|---|---|---|---|
| RF1 | The game's Roxas `P_EX110.mdlx` has 229 bones in a different tree from Sora's `P_EX100.mdlx` (228). No single bone dropped makes the parents match (93 of 228 still differ). Only bones 0-3 match in index, parent and rest place. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF2 | At rest the two bodies nearly line up: 147 of Sora's 228 bones have a Roxas bone within 1 unit, all within 15, and the highest bone sits at 160 (Sora) and 162 (Roxas). Roxas's mesh has 4512 vertices in 24 groups, Sora's 4341 in 4. | OpenKH reader on this PC's game files | 2026-12-19 |
| RF3 | The game has three Roxas bodies: `P_EX110`, `P_EX110_BTLF` (dual-wield) and `P_EX110_NPC_PAJAMAS`. Sora's Drive Form and world costume models (`P_EX100_*`) have no Roxas counterpart. | File list of this PC's extraction | 2026-12-19 |

## Leads (RL)

- **Mesh onto an existing skeleton:** (RL1): OpenKH's MDLX editor (installed in the OpenKH `Apps` folder) imports an
  FBX/DAE mesh through Assimp into the open model and, with `KEEP_ORIGINAL_SKELETON` on by default, keeps that model's
  bones and rebuilds the vertices against them. Source: OpenKH source, `MdlxEditorImporter.replaceMeshModelSkeletal`,
  2026-12-19. To verify: import a mesh into a copy of `P_EX100.mdlx`, then see it load and move in game.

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
