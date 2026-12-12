# Shared Donald and Goofy gear: plan (TODO 3.26)

Your picks are in `docs/DECISIONS.md` (the row 'Donald's and Goofy's weapons, armor and accessories are one set').
Addresses are leads until a bench confirms them: L2300-L2319 in `VERIFIED_OFFSETS.md` (Ghidra, 2026-12-10); the
probes and benches of 2026-12-11 confirmed F1276-F1287.

## Status (2026-12-12, session 102; committed 6479a76 on benches, counted as the two-PC run by your word; two real PCs not run yet)
- **Built and benched:** A1, the guards (`gear_hooks` PASS); A2, the packet and rules 1-4, 6, 8 (`gear_share` PASS:
  normal, `--title`, `--friend-slot 20`; regressions `gear_hooks`, `shared_pause`, `party_menu`, `companion_weapons`
  with `GEAR_SHARE=0` PASS).
- **Built and benched since (part 2, packet version 2):** B, the look (your pick: his name dimmed live by the row's
  colour floats, F1292; the cursor may land on him and the help bar says who is changing his gear, F1297; a pick
  buzzes; no skip); D, the other player's change shows here (stats: the game rebuilds them at our menu's close, F1291,
  and with no menu open we rebuild his sheet, F1296; the weapon model through the menu's own swap rows, F1294; over
  his AP his last abilities are turned off, your pick); C1, the tags (rule 10): a resync refunds only the player's own
  pieces, and the other game's tags never make our own pieces its (`--zero-tags`). Item-slot confirms always go through (your pick). Benches: `gear_hooks`, `gear_share` normal, `--over-ap`,
  `--title`, `--friend-slot 20` PASS; regressions `shared_pause`, `party_menu`, `companion_weapons` (sharing off PASS;
  on, only 'records unchanged' fails, by design) on the C1 build.
- **C2, the strip's take-back (rule 9), built 2026-12-12:** found by its effect right after an in-play frame (every armor
  and accessory gone, weapon and counts kept, each gone item's bag count up by its pieces or stopped at 99); the
  other player's pieces leave our bag by the bag take (F1301); the client, if its strip comes first, waits for the
  host's next epoch (15 s at most: past that, our own pieces may be twice). Scripted benches `--strip host`, `friend`
  (with the epoch hold), `99`, `reload`, `load`, `alone` PASS; your two interactive Demyx runs PASS (2026-12-12, both orders). Still, a resync can leave a piece twice (a piece taken off during a lost edit comes back in the slot): never
  none.
- **What changed from the plan:** the packet is "KH2e" ("KH2E" is the friend's enemy hits); nothing is sent or applied
  unless the save is in play: the in-field byte 1 for half a second (at the title the records hold the new-game set
  while the room byte keeps the last room, F1286); 'editing' is camp screens 2-9 (4 is a pick list's INFORMATION
  dialog, F1287); a host epoch starts from the clock, so a restarted host's always differs; the client asks to edit
  only while in step with the host (synced, no edit of its own unechoed).
  Rule 8 narrowed: 3.22's room-load pick stays on (its host item is the shared set's, and it covers the first room
  after first contact); only its menu-swap override steps aside (`companion_weapons` with sharing on, session 102).

## What moves
- **The gear block:** per companion (record 2 Donald, 3 Goofy): weapon +0, armor count +0x10, accessory count
  +0x11, armors +0x14 (8 x u16), accessories +0x24 (8 x u16). 36 bytes each. Item slots (+0x34) and abilities stay
  each save's own.
- **Who pays:** only the player whose own menu makes a change. The game's writer `exe+0x354EA0` already moves the
  old piece into that player's bag and takes the new one out (L2303). The other game only writes the slots, its bag
  untouched (a 'cheat-like' write, your words).

## The packet (new file `gear_share.cpp`, "KH2e", both ways, raw)
Sent when anything in it changes and again every second, so a lost packet heals by the next one (a reliable message
gives up after 10 s: an item must never depend on one message).
- **editing**: the companion this game's player has picked for gear (0 none, 2, 3): camp screen 2 or 5-9 (L2300) and
  the picked member's record id (L2301);
- each companion's **block** (the host's: the shared set; the client's: its own records);
- client: an **edit counter** per companion, raised each time its own menu changes that block (compaction included);
- host: per companion the **owner** (none, host, client), the client edit counter it has applied (the echo) and an
  **epoch** that changes whenever its block changes while nobody owns it (a Game Over reload, a Continue, a restart,
  the story's strip: any cause, no load hooks);
- client: per companion the host epoch it has resynced to;
- both: a **packet counter**: a packet older than the last one taken is dropped (they're raw, so they can come late).
- **What comes from the other PC is checked** before a slot is written: the item exists (`exe+0x3E39A0`), its type
  fits the slot (staff for Donald's weapon, shield for Goofy's, armor, accessory) and the slot is under the host's
  count (at most 8).

## Rules
1. **Ownership (one editor at a time).** The host decides who owns each companion. Its own player picking it makes
   the host the owner at once (its game is the referee, so a tie goes to the host). A client 'editing' it makes the
   client the owner when nobody owns it and the client names the host's current epoch for it (a client that hasn't
   resynced yet can't own it, so its own unsynced set never lands on the host's companion). An owner keeps it until
   it stops editing (screen 1 running again, after the compaction, L2314); a client owner keeps it until the host
   has echoed its last edit counter. A new epoch drops a client's ownership.
2. **While the client owns a companion,** the host copies the client's block into its record (the slots only, never
   the slot counts) each time it differs, and echoes the edit counter. Until the host's packet names the client as
   owner, the client's pick-list confirms for that companion are refused with the buzzer (hook `exe+0x356760`).
3. **Otherwise the host's block is the shared set,** and the client writes it into its records (slots and slot
   counts: the counts are always the host's) when the client doesn't own that companion. A plain host change is just
   written: the host's own menu already moved the pieces in the host's bag.
4. **Resync, the only time the client's bag gets anything from us:** the first host block of a session, a new host
   epoch, and the client's records changing while it doesn't own that companion (its own Game Over reload; not its own
   strip, which is rule 9's). Then the client's own pieces (over its own slot counts) that the host's
   block lacks and that are tagged its own (rule 10) go into the client's bag (`exe+0x3C3F00(item, 100, 0)`), then the
   host's block is written; a piece tagged the host's that the host's block lacks went with the host's own revert. A piece
   that doesn't fit (99 already, L2315) is lost, the set shared anyway (your pick). Known side effect: after a Game Over reload or a link
   lost mid-edit a piece can end up twice; one is never lost.
5. **The look of a companion the other player owns,** in my member list (screen 1): its name dimmed live (row text
   colour +0x208, L2310), the cursor skips it (skip mask, L2309), a pick of it refused with the buzzer (hook
   `exe+0x34EE00`, L2302), and the help bar on its row says 'The Host is changing Donald's gear.' / 'The Client ...'
   (after `exe+0x3508C0`, L2312). On screen 2, L1 / R1 can't switch to it (hook `exe+0x356760`). The box has no grey
   art (none found): it stays as it is.
6. **The client losing a tie** (it is on that companion's slot screen while the host owns it) steps back to the
   member list by itself: a Circle at `exe+0x2F9440`'s return (two from a pick list, L2313, L2314).
7. **Live updates in the receiving game:** stats through `exe+0x3D6850` (kSheetRecalc, already used by `puppet.cpp`)
   on that companion's actor when it is in the field (looked up each time, never kept); the weapon model as a pending
   swap row (`exe+0x36AFA0(id, 0, item, 0)`, L2010) when its camp menu is open (the shared pause opens both), swapped
   at its close; with no menu open, at the next room load (TODO 3.25 stays open for a live field swap).
8. **3.22's weapon hooks** (`companion_sync.cpp` `HostWeapon`) step aside while gear sharing runs: the records already
   are the shared set, and its pick would otherwise show the host's old staff after a client's change.
9. **The story's strip of Goofy at Hollow Bastion (F1250):** both games run it and bank all his pieces. Each game
   then takes back out of its own bag every piece that was tagged the other player's (`exe+0x3C4A40(item, 1)`), so
   each player keeps exactly their own. Found by its effect, no hook: on a change of record 2 or 3 nobody of ours
   made, right after an in-play frame (the snapshot of his gear, tags and bag counts is dropped on any frame out of
   play, so never across a load), every armor and accessory slot empty, the weapon and slot counts kept, and each
   gone item's bag count up by its pieces or stopped at 99 (the add fails there, L2315). Our own pieces are counted
   first against what the bag got: at the cap a doubt stays ours. After its own strip the client applies no host
   block of the old epoch for that companion until the host's next epoch, 15 s at most; past that its own pieces
   may be twice, never none (both orders benched, the timeout scripted only). Donald's record goes through the same
   code; no Donald strip is known or benched. The trigger: the jump after Demyx's fight (04/04 program 55 to 04/10 program 62, mode 2, F1299), in
   each game at its own jump (F1300). Your interactive run (2026-12-12): the host's strip first, its new epoch, the
   friend's resync refunding its own pieces, then the friend's own strip finding only item slots and abilities; the
   one duplicate was the friend's gift in the host's bag (tagged the friend's there): what this rule takes back.
10. **Per-player tags (your pick, feasible: L2321).** In Donald's and Goofy's records, bytes +0x100..+0x102 (never
   used by the game as far as Ghidra shows; saved and reloaded with the gear): bit 0 the weapon, bits 1-8 the armor
   slots, bits 9-16 the accessory slots; a set bit = the other player's piece, from this save's point of view, so a
   role swap changes nothing and every piece from before co-op reads as the save's own. Each game keeps its own:
   a piece its own menu puts in = its own; a piece written from the other game = the other game's bit flipped (the
   blocks carry their tags); the compaction on leaving the slot screen (L2314) shifts pieces to the earliest empty
   slots, so the tags are re-matched by item id (only identical pieces could swap, and those are interchangeable).
   A piece taken off goes to the taker's bag: theirs now. **Stale tags:** the tags are kept up whenever a co-op save is
   in memory, linked or not, and +0x103..+0x104 hold a check of the gear they describe; when it doesn't match (a session
   on an older build, `GEAR_SHARE=0`, a save edited elsewhere), every piece is the save's own: the 'both keep a copy'
   fallback, never a loss.
   Left over: one game reverting alone after a take (the taker banked a piece that game's older save still shows on
   the companion): both keep a copy.

## Settings
`GEAR_SHARE=1` (on) in both packages; both PCs must match (a changed packet needs both builds anyway).

## Risks known now
- The strip runs in the mode-2 jump (F1299); `exe+0x3FD8D0` (L2318) is only likely to be the function. No other
  emptying of Donald or Goofy shows in two playthroughs' saves.
- The mouse paths and the up move were not read (L2309): the pick refusals (rule 4) are the guard, not the mask.

## Benches (each asked first; `tasklist` first)
0. `gear_probe` (one copy, you at the pad): the menu shows a record written in memory, the bag follows a swap, the
   slot screen shows a copy (L2305), the camp screen and member addresses (L2300, L2301); `--grey`: Donald's row
   dimmed and skipped from memory (L2309, L2310), your look while moving the cursor and the mouse.
1. Two copies, you on B (the client): give and take on both sides, and the host taking the client's gift off; checked from memory: each item's count over both
   bags plus the shared set stays the same, both games' blocks equal after each menu close, stats on the host's
   companion after a client gift.
2. The lock: the greyed row live on the other copy (screenshots, your look), the buzzer, L1 / R1, the help line.
3. Forced runs: the tie (both pick Donald at once); a packet loss burst mid-edit (`KH2COOP_NET_SIM`); 99 of a piece in
   the client's bag at join; the client's Game Over reload; Hollow Bastion's strip of Goofy from save 26 with pieces
   from both players.
4. **First, in your interactive run:** tag bits written from Python into +0x100..+0x104 on the bench copy, then a save,
   a load, a room and the Customize menu: the bits survive and nothing else changes (L2321). No DLL change needed.
5. Regressions: `companion_weapons` (3.22), `party_menu` (1.51), `shared_pause`.
Then a two-PC run before any commit (a packet change, your 12-08 rule).

## Your picks (2026-12-10, DECISIONS)
- A piece the client's bag can't take at a resync (99 already): lost, the set shared anyway.
- The look: dimmed name, the cursor skips it, the buzzer, the help line; no grey box.
- Who keeps a piece when the mod can't tell (F1250's strip, a Game Over or a lost link mid-change): each player's own
  pieces, through per-player tags (rule 10): planned, rests on L2321 (bench 4). What it costs: 5 bytes written into
  Donald's and Goofy's records in both players' saves, inside each save's fixed 0x10FC0 bytes, so no save slot lost
  (F688's 98 is a count of entries, F686, F697); it buys the strip and narrower refunds; the one-game-revert
  duplicate stays.
