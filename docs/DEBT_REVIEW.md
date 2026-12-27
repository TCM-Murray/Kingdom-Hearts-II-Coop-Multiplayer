# Debt review: the time windows, the network branch, and the DLL's shared foundations

Written 2026-11-06 from branch `network` at `ce73974` (the end of session 56), in a cloud session. I read the code
and the documents, built and ran the reliable channel's self-test (g++ on Linux, not MSVC), and made the counts
below with `grep` / `git grep` (section 5 has the commands). I didn't run the game or build the DLL.

It answers your question: "we are trying to tackle the project's debt: are we on the right track?" It follows the
session 54 debt review (MODLOG session 54; TODO 8.11 and 6.3) and builds on
[`CRASH_RISK_REVIEW.md`](CRASH_RISK_REVIEW.md) (2026-10-26).

**Short version: partly.** The work on `network` is the right fix for the debt session 54 found (time windows that
guess a game state), and it's done well. But session 54 measured debt narrowly: it looked for hack / FIXME /
workaround notes and timing constants. That missed the structural debt the crash risk review had already named,
which has grown since and is what the two open P0 crashes (1.113, 1.119) point at. Suggested order (section 4):
fix 8.6, then run the two-PC check of `network` as a per-change checklist; then make one mechanical pass that puts
the shared addresses and read helpers in one place; then build the liveness registry (crash review 5.3.4).

---

## 1. What's on track

- **Real events instead of guessed windows.** Sessions 55 and 56 moved one-off events onto the reliable channel:
  hits and heals (26a5e08), the friend's RC press (7d33dd0), the load barrier (b1641ca), scene sync (e314133),
  Mickey (e165403), skip (b69131e), the shared move (7b950b9), grabs (862ca7c), motion events (f98f0a7), world
  mirror calls (339a81d), hit claims (7105737), crowd knock-aways (900409f), companion gains (ea84414). Silence
  timers became long caps behind explicit end messages: Limit (969c51b), companion holds (cfcbc5c), grab (92a8feb),
  RC offer (fb74a32). The `shortcut:` comments went from 32 lines (at 26c3980, when 8.11 labeled them) to 24.
- **The reliable channel is built the right way.** `src/dll/reliable.hpp` is pure logic, with no sockets and no game
  reads, and `tests/reliable_test.cpp` runs it under heavy loss. Built here with g++ (`-std=c++20 -Wall -Wextra`,
  no warnings): **PASS (0 failed)**.
- **The risky work is on its own branch,** and `main` stays at the last state tested on two PCs.
- **An idea that didn't help was measured and reverted:** the round-trip resend wait (06b6a77, reverted in
  df23dc1). It wasn't kept just because it was built.

---

## 2. What the session 54 review missed

### 2.1 The same game addresses are copied into many files

No header holds the game's addresses. Each file declares the ones it uses, under its own name, with its own comment.

| Address | What it is | Files with it | Names used (`constexpr` declarations) |
|---|---|---|---|
| `exe+0x717008` | world, room, door, programs | 30 | `kNow` (26), `kNowRoom` (1) |
| `exe+0x2A171C8` | the actor list's head (our Sora first) | 24 | `kListHead` (15), `kPlayerActor` (4), `kSoraPtr` (2) |
| `exe+0x9BA8D0` | in the field (0 while a room loads) | 19 | `kInField` |
| `exe+0x4AD270` | the handle decode | 11 | `kDecodeHandle`, `kHandle` |
| `exe+0x2A23598` | Sora's stat slot (HP, max HP) | 10 | `kSoraSlot`, `kSoraHp` |

What it costs:
- A correction, or a game update that moves an address, means up to 30 edits, and a missed one is a silent wrong
  read.
- The names hide that two files mean the same thing: `kListHead` in `copy_blade.cpp` is `kPlayerActor` in
  `downed.cpp`.
- Each copy has its own comment, so what's known about an address is spread out (one file notes
  "next = handle +0xA90", another "list head = Sora").

### 2.2 Thirty private `Read<T>` helpers that don't agree

30 files define their own `template <typename T> T Read(std::uintptr_t)`. They have the same name and the same
signature, but two meanings. Almost none use the safe read built in session 45 (crash review 5.2.1):

| Takes | How it reads | Files |
|---|---|---|
| an exe offset (`ExeBase() +` inside) | raw dereference | 16: companion_sync, coop_save, downed, follow, fx_pool, game_over, limit_sync, link_menu, link_watch, mickey_sync, motion_mirror, pause_sync, skip_sync, story_sync, title_menu, world_census |
| a full address | raw dereference | 12: auto_limit, avatar_link, companion_heal, grab_sync, mission_sync, reaction_sync, scene_sync, shared_move, spawn_sync, stand_in, world_mirror, world_sync |
| a full address | `ReadAny` (the safe read) | 2: copy_blade, form_look |

`kh2coop.cpp` has a third helper, `ReadExe<T>(offset)`.

What it costs:
- **A copied line compiles and reads the wrong place.** `Read<std::uint8_t>(kNow)` is right in `downed.cpp`. In
  `world_sync.cpp` the same line reads address 0x717008 itself, which isn't mapped: a fault, caught only if a
  `__try` happens to be around it.
- **28 of 30 skip the safe read.** F335 says a fault in our DLL can end the game even inside `__try`. The safe read
  is the fix for that, and today it protects only the Keyblade and form look code.

### 2.3 The crash risk review's patterns have grown since

Section 3 of the crash risk review (2026-10-26) named four patterns, any of which "can produce the next family of
crashes":
1. game objects held across frames, each file with its own liveness rule;
2. `__try` as the guard;
3. the game's own sequences replayed by hand;
4. the host's script calls run in the friend's game.

The review's fix for pattern 1, **one liveness registry (5.3.4)**, isn't built. Section 7 ('Changed so far')
lists no work on 5.3.2 or 5.3.4.

| | At the crash review (b7dd11d, 2026-10-26) | Now (ce73974, 2026-11-05) | 2026-12-07 (51e1127) |
|---|---|---|---|
| Lines in `src/dll` | 27,802 | 31,937 | 51,881 |
| `__try` blocks | 292 | 332 | 391 |
| Hook calls | 107 | 121 | 171 |

The two open P0 crashes belong to these patterns. The crash review files **1.113** under pattern 4 ("a crash
inside a pass-through script call, not yet understood"), and for **1.119** it names a dangling file pointer as
"the first family to suspect". So this debt sits on the P0 path, and nothing in the current plan pays it down.

### 2.4 The network branch is one big batch, not yet run on two PCs

`main..network` is 57 commits. 29 of them touch `src`, changing 25 files in `src` and `tests` (+1,027 / −265
lines). They touch hits, heals, RC presses and offers, the load barrier, scene sync, Mickey, skip, the shared
move, grabs, motion events, world mirror calls, Limits, companions and the crowd.

None of it has run on two PCs. Two commits haven't run on the bench either (TODO 'Suggested order', session 56):
the scene end (73d63c7: its new paths) and the RC offer number (55505c5: it needs a 1/237 boss). If the two-PC
check fails, the logs have to tell you which of about 14 changes caused it. Step 1 in section 4 is the checklist
for that.

### 2.5 TODO 8.6 matters more now

The link's build ID (`BuildId()` in `avatar_link.cpp`) is a hash of `__DATE__ " " __TIME__`: the moment
`avatar_link.cpp` was compiled. `tools/deploy.py` builds incrementally (`cmake --build build --config Release`),
so the ID changes only when `avatar_link.cpp`, or a header it includes, is recompiled. The README says "builds
that differ ignore each other". That holds only when `avatar_link.cpp` was rebuilt.

On `network`, `avatar_link.cpp` last changed in df23dc1 and `avatar_link.hpp` in 339a81d. The 12 `src` commits
after 339a81d (7105737 to 73d63c7) change only other `.cpp` files and no header. So a DLL built at 339a81d and
one built at 73d63c7 carry the same build ID and talk to each other without a warning.
- The modules' own `kVersion` checks catch a packet layout change only where someone bumped the version.
- A change in behaviour isn't caught at all: for example the scene end waiting for END, or the RC repeats held for
  a round trip.
- The friend package's name (the DLL's SHA-256, e.g. `1c10d36cab0d`) does differ, so a person comparing names can
  see the mismatch. The link can't.

The fix, two ways:
- **Stopgap, for the next friend package:** a clean rebuild, or touch `avatar_link.cpp`, before packaging.
- **Lasting:** take the ID from the DLL file itself at start-up, for example the same SHA-256 that
  `package_friend.py` names the package by. Then every code change changes the ID, and the log and the package
  name show the same 12 characters.

### 2.6 The documents' own cost

There's about 2.2 MB of Markdown: `MODLOG.md` 776 KB, `docs/VERIFIED_OFFSETS_HISTORY.md` 500 KB,
`docs/TODO_HISTORY.md` 370 KB, `VERIFIED_OFFSETS.md` 328 KB, `TODO.md` 82 KB. `tools/check_docs.py` warns that
`TODO.md` is 80 KB (budget 60) and `VERIFIED_OFFSETS.md` is 320 KB (budget 100). Since 2026-10-20, 51 of 241
commits touched only the docs, and about 5,100 Markdown lines were added against about 11,400 in `src`.

The evidence trail is worth having: it's how a new session picks up where the last one stopped. So this is the
smallest item. Trim to the budgets the checker already sets; no new process is needed.

---

## 3. Session 54's conclusion, revisited

Session 54 concluded "no cleanup project". That still holds: nothing here calls for a rewrite or a pause in
gameplay work. What changes is the definition of the debt. The time windows were part of it. The copied addresses,
the disagreeing read helpers and the crash patterns are the larger part, and they need a bounded pass (step 2
below), done one file per commit between gameplay fixes.

---

## 4. Suggested order

### Step 1: 8.6, then the two-PC check of `network`

1. **8.6 first,** before building the friend package for the check (section 2.5): at least the stopgap; the
   lasting fix when convenient.
2. **The check as a checklist,** one row per change, so a failure points at its commits. The channel commits
   (26a5e08, 065dc4a, df23dc1) underlie every row.

   | Area | Commits | Bench on this PC | What to see on two PCs |
   |---|---|---|---|
   | Hits and heals | 26a5e08, 7105737 | the lag baseline (`KH2COOP_NET_SIM`) | each hit and heal counted once, both ways |
   | RC presses and offers | 7d33dd0, fb74a32, 5685947, 55505c5 | `rc_dusk`, `rc_lords` | no double runs; the friend keeps an offer until the host ends it; a late press of the same offer runs (55505c5: a 1/237 boss, never benched) |
   | Load barrier | b1641ca | | both games come out of the black screen together |
   | Scene sync | e314133, 73d63c7 | `neg_group --scene` | walk-in scenes in step; the friend waits for the host's END, END_NO outside that fight (73d63c7: new paths never benched) |
   | Mickey | e165403 | `mickey_coop` | the winner's choice, the revive, Mickey down, once each |
   | Skip | b69131e | `skip` | the host's Skip Scene in both games |
   | Final Xemnas's shared move | 7b950b9, b743025, 9dd62e7 | `xend` | starts once; no clone dance on the friend's side (1.176 open) |
   | Grabs | 862ca7c, 92a8feb | | grab calls in order; the held stream ends on the host's let go |
   | Motion events | f98f0a7 | `limit` | Limit and RC motions, captures, spells, companions' hit effects |
   | World mirror and stream | 339a81d, e54acb9 | | the host's script calls in the friend's game; e54acb9 showed no measurable gain, so it can go if it gets in the way |
   | Limits | 969c51b | `limit` | the Limit ends on both screens |
   | Companions | cfcbc5c, ea84414, 231aaaa | `gain`, `heal` | holds, gains, and the heal hold by round trip |
   | Crowd | 900409f | | the 1000 Heartless knock-aways count once |

3. **Merge to `main` once it passes.** If one area fails, revert that area's commits on `network` rather than hold
   back the rest (the channel commits stay).

### Step 2: one mechanical pass on the foundations

1. **`src/dll/game.hpp`:** the shared addresses, declared once, with their VERIFIED_OFFSETS names and one comment
   each. For example:

   ```cpp
   namespace kh2coop::game {
   constexpr std::uintptr_t kNow = 0x717008;           // u8 world, room, door, pad, u16 map, btl, evt programs
   constexpr std::uintptr_t kActorList = 0x2A171C8;    // u64: the actor list's head, our Sora first; next = handle +0xA90
   constexpr std::uintptr_t kInField = 0x9BA8D0;       // u8: 0 while a room loads
   constexpr std::uintptr_t kDecodeHandle = 0x4AD270;  // (u32 handle) -> object or 0
   constexpr std::uintptr_t kSoraStats = 0x2A23598;    // u32 HP, u32 max HP (Donald's and Goofy's slots below)
   }
   ```

   Each file then drops its own copy. This is a pure rename with no change in behaviour, so a bench run is only a
   smoke check. Start with the five rows of section 2.1, and move the others as their files get touched anyway.
2. **Two read helpers in `common.hpp`, with names that say what they take:** `ReadExe<T>(offset)` and
   `ReadAt<T>(address)`, both going through `ReadAny` and returning `T{}` when a read fails (as `copy_blade`'s does
   today). Then each file's private `Read` goes, one file per commit. This one **does** change behaviour, so for
   each file:
   - a read that used to fault into a `__try` now returns 0, so check the callers that relied on the `__try` path;
   - watch the cost: inside a known area (the exe image, the file heap) `ReadAny` is a call and a compare; outside
     one, `Readable` makes a system call per read. `SafeReadFrame` counts and logs those, so compare the count on
     the per-frame paths (`world_sync`, `motion_mirror`, `reaction_sync`) before and after;
   - run that file's own bench scenarios.

   Do the 16 exe-offset files first: all their reads are of exe globals, inside a known area, so the change is cheap
   and safe. Then do the 12 full-address files, whose pointers go into actors: that's where the safe read matters
   most and costs most.
3. **What it buys:** the costs in sections 2.1 and 2.2 go away, and every later fix to a read lands once instead of
   in up to 30 places.

### Step 3: the liveness registry (crash review 5.3.4)

As the crash review describes it: a small table of the game objects the DLL holds (actor, weapon, effect, file
entry), each with the one rule that says it's still the same object. Every file consults it, instead of having
five private rules. Start in the Keyblade code, as the review says.

Then aim it at the two P0 crashes:
- **1.113** (pattern 4: the host's script calls on actors that may differ in the friend's game): it gives one place
  to check that an actor is the one the host meant before a pass-through call.
- **1.119** (a suspected dangling file pointer): it gives one place to see a file entry go.

---

### Step 4: the two-PC check of the Roxas branch

The client plays Roxas (TODO 3.30), merged into main by PR #7 (8f7d033). One row per `src` change, so a failure
points at its commits. The friend package with his files is built (zip a40e047bfda8, session 116; the friend
hosts). First read both logs: `twin list: 61 pairs in the DLL, 61 twin rows in the table` shows that PC's Build
installed his rows; without it that PC shows the client as Sora. Rows after the merge are `main` commits for the same
run.

| Area | Commits | Bench on this PC | What to see on two PCs |
|---|---|---|---|
| The chip's face at Sora's spot (`party_hud.cpp` ScaledFace) | b8e41bb | `roxas_look`, chip screenshot | The friend's chip in your game: Roxas's face where Sora's sits; Sora's own faces unchanged |
| Test command 18 takes an object id (the copy's Roxas look) | 3280db9 | `roxas_look` PASS + 3 forced runs | Nothing: a test command only (dev tools need no two-PC check) |
| The copy's twin files asked with the player's, the player area grown (`solo_copy.cpp`) | 33f0829 | `twin_area` PASS 8/8 + 2 forced runs | Nothing new on screen (the copy is still Sora); both games load rooms, Drive, Revert and change Keyblade with no crash |
| The copy spawns as Roxas's twin row; FormOf, the form shots' holder and the capture compare through the twin map (`solo_copy.cpp`, `form_look.cpp`, `stand_in.cpp`) | a547dd7 | `twin_area` PASS 10/10 + forced no-model; `apart --look`, `larxene_mem --look` PASS | The friend's copy in your game is Roxas from the room's load (no change on the friend's screen yet: their game shows you as Roxas too until the swap); in a form it is Sora's form body until the twin forms step |
| The copy's Drive Form looks are the forms' twins, Sora's form rows when a twin's files are missing (`solo_copy.cpp`, `form_look.cpp`) | 841183f | `twin_area` PASS 10/10 + forced no-form-model; `second_blade --look`, `larxene_mem --look` PASS | In your game the friend's copy stays Roxas in Valor, Wisdom, Limit, Master and Final (Valor and Master with two Keyblades); Anti not checked yet |
| The client plays Roxas: its game swaps each pair's model names at the title while co-op is on, back at a plain LOAD or NEW GAME; the twins used in its game only with the swap on; the scene twins find Sora's base body by id (`solo_copy.cpp`, `kh2coop.cpp`, `cutscene_twin.cpp`) | 25d06cc, 00c5004 | `twin_area` PASS 10/10 (four cells) + forced no-model, no-form-model; `apart --look`, `larxene_mem --look`, `second_blade --look` PASS; `twin_form --look` case 1 | On the friend's PC: Roxas in the field and every form, Roxas's HUD face, your chip as Sora, you as Sora; on yours: the friend as Roxas. In scenes the other player still shows the wrong character (next step) |
| Scenes: the other player's body is its twin row, so each game shows the host as Sora and the client as Roxas (`cutscene_twin.cpp` PeerFormObject, `solo_copy.cpp`) | 704a0b7 | `twin_form --look` PASS for the host in Limit Form and for the friend in Limit Form, both recorded; forced no-model (the old look, no crash); `twin_area` PASS | In a scene, the friend as Roxas and you as Sora on both PCs, in the form each of you is in; close-ups of the friend still Sora's face |
| Drive Form colours: Valor, Wisdom, Master and Final twins' HD clothes texture tinted (`tools/make_roxas` only, no `src`) | 709c42f | `roxas_client --record` PASS 12/12 (passed at 709c42f; `roxas_client` retired at the merge), frames of every form; a Valor-tinted close-up placed loose, `twin_form --closeup --record 40` PASS, frames | In your game the friend's Roxas in Valor red, Wisdom blue, Master yellow, Final white; Limit and the base plain; the friend sees the same on their own Roxas |
| Close-ups: Sora's six close-up rows get twins; the client's swap covers them (all 13 pairs or none, a close-up needing no `.a.` file), and a scene's other-player close-up is its twin row (`solo_copy.cpp`, `cutscene_twin.cpp` PeerFormObject) | c3000b9 | `twin_form --look` PASS for host Limit / friend base and host base / friend Limit, recorded, file lists checked; forced no-closeup (client all Sora; the friend's close-up Sora in the host's game; no crash); `twin_area` 10/10, `look_back` 3/3 PASS | In a scene's close-ups, the friend as Roxas's close-up model and you as Sora's, on both PCs; nothing else changes |
| Roxas's form files: each twin in its own body's file, the Wisdom and Limit Form scripts kept (`tools/make_roxas` only, no `src`) | 228345b | `twin_shots --look` PASS: 29 Wisdom shots sent, made and hitting | His Wisdom shots seen and hurting in both games; Limit Form's (not benched: not in save 20) |
| Costume worlds: their 46 twin pairs in the DLL's list, the client's player area grown by its own body, a twin list check (`solo_copy.cpp`) | 1d31519 | `twin_costume --look` PASS 20/20 | In each costume world: you as that world's Sora, the friend as its Roxas, on both screens, through Drives and Reverts |
| Roxas's battle voice: bank 3 for his body (`roxas_voice.cpp`, `kh2coop.cpp`, `game.hpp`) | 5b35d73 | `twin_voice --look` PASS + forced missing file | His voice on both PCs for his body, Sora's for yours; a Japanese-language game keeps Sora's voice for him |
| A freeze's let-go (grab and idle in one frame) frees the friend's body from the grabber's file: no T-pose after the Twin Lords' freeze (`grab_sync.cpp`, `main`'s bug too) | 6f49833 | `twin_shots --look` (freed at the let-go), your run as Roxas (the Lords' own grabs unchanged) | The friend frozen or burned by the Twin Lords, then hit or attacking: no T-pose; other bosses' grabs end as before |
| Pride Lands' lion: Sora's own lion under twin rows, recoloured to look (b) (`solo_copy.cpp` kTwins; `tools/make_roxas` step 5) | e5762ca | `twin_costume --look --worlds LK` PASS 2/2, frames you approved | In Pride Lands: your lion plain, the friend's with the blond mane and greyer fur, on both screens and on the HUD |
| The client look's `.a.` check follows the game's language rule (`solo_copy.cpp` AusPath; PR #7 review) | cd5396e | `twin_area --env KH2COOP_TEST_LANGUAGE=sp` PASS 14/14; forced `=x`: the client plays Sora | The friend's Spanish game: the client look on (its log: installed, base `obj/P_EX100_RX.a.us`), Roxas on both screens |
| With no copy, the player area keeps room for the client's Roxas body (`solo_copy.cpp` AskTwinFiles; PR #7 review) | bf2a42b | `twin_costume --look --worlds TR --env KH2COOP_PUPPET=0` PASS 5/5; forced `KH2COOP_TWIN=2`: 24 KB short | Continue Alone, then Space Paranoids: the friend's Roxas loads, no crash, in Drive Forms too |
| Pride Lands' scenes in the client's game: the lion rows' `_RX` names count as Sora's, a row a scene names gets its twin (`cutscene_twin.cpp` IsSora; PR #7 review) | bf6ea2d | `twin_lk --look` PASS (each game's other lion its twin row), shots you approved | A Pride Lands scene on both PCs: two lions on each screen, the friend's with the blond mane |
| Sora and Roxas by name; the pause menu's 4th model is the copy's own row (`target_row.cpp`, `menu_sora.cpp`, `tools/make_roxas/Labels.cs`; TODO 3.31) | fe65dcf | `menu_sora`, `shared_pause`, `copy_row`, `medals` PASS, shots you approved | Your game: the friend's target row and status box say Roxas, Roxas's model second in the pause menu. The friend's: their own name Roxas, yours Sora. The Grim Reaper's counters SORA / ROXAS |
| The Grim Reaper's medals as they are (TODO 1.296; no code) | none | `medals`, 12-21 logs: the friend's floor never above its own 123 | Your verdict: is it acceptable that the friend sees only their own starting medals and none of the Reaper's drops? Sharing them is a proposal only (MODLOG 116) |
| NEW GAME asks Single Player or Co-op; Co-op starts in an empty co-op save file (`new_game_menu.cpp`, `coop_save.cpp`, `link_menu.cpp`'s message hook now always on; TODO 5.40) | d643707 | `test_new_game.py` PASS 6/6 (coop, single, existing, list, reopen; forced: fail), shots and video sent | Each PC's first NEW GAME on Co-op makes an empty co-op file; the first save at a save point lands in LOAD (CO-OP), not LOAD; a Single Player game keeps co-op off. Not covered: how the friend joins a fresh co-op game |
| A co-op save file smaller than the save data is refused before the game opens it (`coop_save.cpp` OpenCoop; TODO 5.41) | 97652f2 | `test_new_game.py` damaged, damaged_list, fail, existing, reopen PASS (forced: the 43-byte file that froze the game) | None to see unless a co-op file is damaged: the friend's and your co-op saves still open in LOAD (CO-OP) |

## 5. How the numbers were counted

Run in Git Bash from the repository root, on `network` at `ce73974`.
- Addresses: `git grep -l 0x717008 -- src/dll | wc -l` (likewise for the other four).
- Addresses declared in 2+ files (since session 95; session 81's script wasn't kept, so its 57 isn't comparable): in
  each `.cpp`, `.hpp` and `.inc` of `src/dll`, comments and strings stripped in one pass, the values of
  `constexpr ... k<Name> = 0x...` declarations from 0x10000 to 0x3000000 (exe addresses; struct offsets below 0x10000
  left out, and 0x2000000, a size, and 0x10000, a flag bit). An address counts once per file, `game.hpp` included;
  its extra copies are its files minus one.
- Their names: `git grep -h "constexpr std::uintptr_t k[A-Za-z]* = 0x2A171C8" -- src/dll`.
- The `Read` helpers: `git grep -n -A4 "^T Read(std::uintptr_t" -- src/dll`. A body with `ExeBase() +` takes an
  offset; one with `ReadAny` / `SafeRead` is safe.
- `__try` blocks: `cat src/dll/*.cpp | grep -c __try`. Lines: `cat src/dll/*.cpp src/dll/*.hpp src/dll/*.inc | wc -l`.
  At the crash review: the same over `git show b7dd11d:<file>` for each file in `git ls-tree -r --name-only b7dd11d src/dll`.
- Hook calls: lines with `HookFunction(`, `HookFunctionAlways(` or `MH_CreateHook(`, minus the two definitions in
  `kh2coop.cpp`.
- `shortcut:` comments: `git grep "shortcut:" 26c3980 -- src | wc -l`, then the same with `network`.
- Commits after the last build ID change: `git log --oneline 339a81d..network -- src`, and for each one
  `git show --name-only <commit> -- "src/dll/*.hpp"`.
- The branch: `git log --oneline main..network`, `git diff --stat main network -- src tests`.
- Docs: `py tools/check_docs.py`. Commits since 2026-10-20: `git log --since=2026-10-20 --format=%s`, with subjects
  starting "Docs" counted as docs only.
- The reliable test: `g++ -std=c++20 -Wall -Wextra tests/reliable_test.cpp -o reliable_test && ./reliable_test`, or
  the CMake target `reliable_test`.

These are text searches: a helper or an address written another way (`ExeBase()+0x717008` inline, a different
signature) is missed, so the counts are lower bounds.

---

## 6. Not covered

- No game run and no DLL build (MSVC on Windows only).
- **Threading:** `OnFrame` runs on the game's thread (Panacea). Two `shortcut:` comments in `crowd_sync.cpp` note
  data filled on one thread and read on another. Not reviewed here.
- **The tools:** `tools/` has 34 files, among them `test_extra_copy.py` at 4,185 lines (16,434 on 2026-12-07). Not reviewed.

---

## 7. Changed so far

- **Step 1:** 8.6 done (d48cecd, two PCs 2026-11-11/12); `network` merged into `main` (6383a36).
- **Step 2.1 (session 81, 2026-11-21, commits 7412a84 to 83eeb17):** the five addresses of section 2.1 are declared
  once, in `game.hpp` (`kNow`, `kListHead`, `kInField`, `kDecodeHandle`, `kSoraSlot`), and every file uses
  `game::kX`, including 51 raw literals the section 5 counts missed (40 of them 0x2A171C8).
  Six constants nothing used were removed. Addresses declared in 2+ files: 63 to 57, extra copies 191 to 106. The
  built DLL's `.text`, `.data`, `.pdata` and `.reloc` stayed byte-identical; bench `hud2` PASS. The rest: TODO 8.13.
- **Step 2.1, continued (session 95, 2026-12-04, commits bee0f52 to ae3c716):** eleven addresses `game.hpp` already
  declared lost their older copies: `kFriendSlots`, `kPlayerPtr`, `kEncodeHandle`, `kOpenMenu`, `kSetMotion`,
  `kSummonState`, `kSoraRecord`, `kSceneActors`, `kPad0`, `kObjectLoaded`, `kItemRecord`, with seven raw literals and
  six second names (`kFriend1Actor`, `kPlayer`, `kHandleOf`, `kMotionStep`, `kRecords`, `kRecord`). Exe addresses
  declared in 2+ files: 47 to 36, extra copies 87 to 46 (section 5's count). `.text`, `.data`, `.pdata` and `.reloc`
  byte-identical after each step; bench `hud2` PASS.
- **Step 2.1, declared copies done (session 97, 2026-12-05, commits 1dc525b to 375a879):** `game.hpp` declares the
  other 36 addresses and every file uses `game::kX`. One name where files differed: `kBattle` (for `kAntiInBattle`,
  `kRcMode`: all seven readers test one u32 battle state), `kRunningLimit`, `kFilePass`, `kTargetInit` /
  `kTargetSet`, `kMenuBusy`, `kCrowdAreas` / `kCrowdAreaCount`. Exe addresses declared in 2+ files: 36 to 0, extra
  copies 46 to 0. `.text`, `.data`, `.pdata` and `.reloc` byte-identical to `d1a318f77e0c` after each step; bench
  `hud2` PASS. Left: nine addresses named in one file and written raw in another (MODLOG session 97; section 5's
  literal count says 17: those nine, six masks and sizes, and two false hits in log strings and comments).
- **Step 2.1 done (session 97, 2026-12-05, commits 30ea559 to e6ffed9):** the last ten are declared in `game.hpp`
  and every use is `game::kX`: `kTextStart`, `kTextEnd`, `kBaseTable` (common.hpp now includes game.hpp), `kCameraTarget`,
  `kCrownPick` (crown.cpp's `kPick`; VERIFIED_OFFSETS also names `exe+0x1B3A30` so), `kTexAnimSet` (its `kSetter`),
  `kFindMotion`, `kPlayerProtected`, `kProtectedFlags`, `kSave`. Section 5's literal count: 17 addresses to 8, none a game
  address (seven masks and sizes, the BAR magic `0x524142`), extra copies 30 to 18. `.text`, `.data`, `.pdata` and `.reloc`
  byte-identical to `99deb4a702ff` after each step; no bench (your pick). Left: five actor field offsets with
  private copies (`game.hpp` names them), moved when their files are touched.
- **Step 2.2 done (session 97, 2026-12-06; 8663e7b-9616fde):** `ReadAt<T>(address)` in `common.hpp` reads a
  full address through `ReadAny`; the 19 files whose `Read<T>` took a full address (17 raw, copy_blade and
  form_look already safe) use it (955 calls): no private `Read` is left. Where a failed read's 0 would go on
  into a game call, a send or kept state, 43 places read with `ReadAny` and leave as the old handler did (your
  pick: every place the research listed). The safe read's line also counts the reads `Readable` refused.
  One bench set on `b0d085837484`: 8 PASS, downed FAIL as before; the outside reads rose with thread stacks
  and our DLL's own memory, read as before.
- **Step 2.2, first part done (session 97, 2026-12-05; 585c8a6-feb9f0a):** `ReadExe<T>(offset)` in `common.hpp` reads
  through `ReadAny` (T{} on a failed read); the 11 exe-offset files and `kh2coop.cpp`'s own `ReadExe` now use it
  (218 uses). One bench set on `bcd750c77333`: skip, pause_race, mickey_coop, cup_retry, room_smoke PASS, downed FAIL
  as on the old build (the save's Second Chance); the safe read's outside counts as before. Left: 19 helpers, 17 of
  them a full address with a raw read, for `ReadAt<T>`. Before it: the 30 helpers (2026-12-04): 11 took an
  exe offset (coop_save, downed, follow, fx_pool, game_over, link_menu, link_watch, mickey_sync, pause_sync, skip_sync,
  title_menu), 17 a full address with a raw read, 2 use `ReadAny` (copy_blade, form_look).
- **Step 3:** TODO 8.15, built (session 97, steps 2-5, the last `46b657d`; the stand-in's Keyblade `1b13c7f`): the
  registry `live::` (`liveness.hpp`, [`LIVENESS_REGISTRY.md`](LIVENESS_REGISTRY.md)) stamps held objects against the
  game's frees and makes; its inventory [`LIVENESS_INVENTORY.md`](LIVENESS_INVENTORY.md) stays as the map of every
  holder and its check (your pick). Benched (F1151-F1157, F1165-F1167); the two-PC run is open (registry section 9).
  By the inventory's Try column as it stands, 21 rows are still guarded only by `__try` at their weakest use and 3 by
  nothing (8 at the inventory's start).
- **Step 2.1, the field offsets (session 97, 2026-12-07, 50cd2d8 to 51e1127):** the five actor field offsets
  whose `game.hpp` comments listed private copies lost all 21, in 15 files: `kActorParent` 0x6A0, `kActorVelocity` 0xB98,
  `kActorFlags` 0x9B8, `kActorRotVec` 0x680, `kNextActor` 0xA90. `mission_sync.cpp`'s `kMissionGaugeHold` = 0x6A0
  stays: a mission object's field. Proof: the first step byte-identical; from the second, `puppet.cpp`'s
  `kSaveCandidates` sits 0x240 bytes later in `.rdata`, the code otherwise the same: `build/local_tools/layout_proof.py`
  checked every RIP-relative operand and relocated pointer (four forced broken copies each fail it; a local script,
  not in the repo), then a hud2 smoke bench (your pick). Left: about 25 private copies of other offsets `game.hpp` names, read by name and not checked one
  by one (`kActorMotion` 0x180 nine, `kActorMotionBank` 0x2B8 five, 0x18C, `kActorPlace` 0x670 and `kActorWeapons`
  0xD60 three each, the collision groups 0x5A8/0x5AC two), and offsets it doesn't name (0x690, 0xA48, 0x918).
- **Counts again (2026-12-07, 51e1127, section 5's commands):** lines 51,881; `__try` 391; hook calls 171;
  `shortcut:` 74 (24 on `network` at ce73974); private `Read` 0; exe addresses declared in 2+ files 0, by literal 8
  (17 extra copies: masks, sizes, the BAR magic). The rises since 2026-11-05 aren't traced here: each session's
  MODLOG entry gives its own line.
- **Counts again (2026-12-09, 26eac88, section 5's commands):** lines 52,680; `__try` 393; hook calls 174;
  `shortcut:` 78; private `Read` 0; exe addresses declared in 2+ files 0, by literal 8 (17 extra copies). The rises
  since 51e1127 have their lines in MODLOG sessions 97 and 98 (session 98's 'hooks 176' was the raw count; this
  method gives 174). A debt audit of the same day (MODLOG session 99) kept its full lists out of git.
- **Actor offsets, the rest (2026-12-22, session 118; bfa1f58 to 0263ca6, 836fb83 to bd08466):** 141 copies of 36 offsets gone in 20
  steps, each byte-identical (the 25 left above among them; +0x918, +0x690 and +0xA48 have names now). `game.hpp` also
  names the hook thread +0xD48, target +0xBF8, motion controller +0x158, team +0x4DC, the flags +0x6C8 and +0x124,
  form +0xDE0, spawn record +0x9F0, a thread's actor +0x60 and the stat sheet's fields. Left: numbers two files write for
  different things (0x40, 0x54, 0x180 on other structures), sizes (0x278, 0x114), and offsets written inline.
- **Counts again (2026-12-22, session 118):** lines 59,732; `__try` 387; hook calls 196 (raw); `shortcut:` 79; private
  `Read` 0. `__try` fell by five: kept objects are asked in the liveness registry instead (TODO 8.16).
- **The code added since session 118, checked (2026-12-27, session 125, `main` at 48e8f5d):** six readers and three
  skeptics over about 3,600 new lines, the old audits' leftovers and the bench tools: 37 findings, 31 hold, 6 in part.
  Of the older audits' 105 items 41 are fixed, 55 harmless, 6 gone, 3 matter. Faults players could meet: TODO 1.468 to
  1.476 and 5.52. Done with the code bytes unchanged: seven inline offsets by name, an unused loader check, three
  timers marked, four rows in the inventory. The bench tools: TODO 8.17.
- **Left from it (TODO 8.18), none shows in play:** (1) `puppet`, `story_sync`, `copy_blade`, `crowd_sync`, `party_hud` and
  `stand_in` look a handle up with the game's unchecked call: `DecodeHandle` gives the same answer for every valid one;
  (2) an object's model and class are read raw in `aggro`, `watch`, `mickey_sync` and `puppet` (one `ObjRow` in `common.hpp`);
  (3) about 55 checks of the game's code bytes, nine of them private helpers, can't be forced to fail
  (`KH2COOP_TEST_FAIL_HOOK` only reaches hooks), and Mickey's HUD check is too short; (4) `world_census.cpp` `Called` has
  its 13 after-call steps twice: 15 commits had to change both; (5) `ActorArg` three times, and a fourth with another rule;
  (6) 'is this actor going away' asked in five ways (L2558), one of which can never be true (`companion_sync.cpp`, TODO 1.210);
  (7) seven counters nobody reads. Of the eight functions over 200 lines only `Called` is worth a split.
- **Counts again (2026-12-27, session 125):** lines 63,337; `__try` 392; hook calls 206 (raw); `shortcut:` 84; private `Read` 0.
- **Session 126 (four fixes, not committed yet):** lines 63,480; `__try` 393; hook calls 206 (raw); `shortcut:` 84; private `Read` 0.
