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

Goal: the client player shows Roxas's model. Status: branch set up from `main` at b3cf78b, no work yet. Next step:
research, prior art first (MODDING_PLAN.md section 3, Volpestyle, OpenKH).

## Two-PC checklist

One row per `src` commit area (CLAUDE.md, Code debt). Once 3-4 areas wait with no two-PC run, stop and ask for one.

| Area | Commits | Bench on this PC | What to see on two PCs |
|---|---|---|---|

## Findings (RF)

| Id | Finding | How verified | Date |
|---|---|---|---|

## Leads (RL)

## Sessions (R)

### R1 (2026-12-19): branch set up

- Branch `roxas-client-model` made from `main` at b3cf78b, local only. A local pre-push hook refuses any push that
  names the branch or contains its first commit, dc3d091 (four cases tested by feeding the hook ref lines).
