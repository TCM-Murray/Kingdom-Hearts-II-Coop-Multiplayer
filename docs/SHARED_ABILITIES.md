# Sora's support abilities with two players: list and proposal

Asked for by both players on 2026-12-27. **Not built, and the numbers aren't picked yet.** Where they come from: L2584,
L2585 (Ghidra and this PC's game files), F84, F916. D = the row in `docs/DECISIONS.md`.

## The proposed rule
Each equipped copy of an ability counts **half, for both players**. If both have it, both get what the original game
gives; if one has it, both get half. Nobody ever gets more than the original for the same abilities. Copies from a
Keyblade count as the game counts them (they add up).

The cost: a player who has an ability the other lacks gets half of what it gives them today. The other way (the owner
keeps it whole, the other player gets half) takes nothing away, but with two copies both get one and a half times the
original.

## Counts for the whole party in the original (today: only the party of the player who has it)
| Ability | Original | Shared, per copy |
|---|---|---|
| Experience Boost | EXP x2 while that player is at half HP or less | +50% for both while that player is low |
| Lucky Lucky | item drop chance +50% | +25% |
| Jackpot | more munny and orbs, +50% | +25% |
| Drive Converter | half of the munny drops as Drive orbs | a quarter |
| No Experience | no EXP at all | **not shared**: one player would stop the other's EXP |

## Sora only, with a number: can be shared by the same rule
| Ability | Original | Shared, per copy |
|---|---|---|
| Draw | pick-up reach +125 | +62 |
| MP Haste / Hastera / Hastega | MP comes back 25 / 50 / 75% faster | 12 / 25 / 37% |
| MP Rage | MP from damage taken: 75 x the share of max HP lost | 37 |
| Damage Drive | Drive from damage taken: 50 x that share | 25 |
| Drive Boost | more Drive while MP recharges, +20% | +10% |
| Form Boost, Summon Boost, Combination Boost | forms, summons and Limits drain 20% slower | 10% |
| Fire, Blizzard, Thunder Boost | +20% damage | +10% |
| Item Boost | items heal 50% more | +25% |
| Reaction Boost | RC damage +50% | +25% |
| Combo Boost, Air Combo Boost | finishers +10% per hit of the combo | +5% |
| Berserk Charge | Strength +2 while MP recharges | +1 |
| Defender | Defense +3 at a quarter of HP or less | +2 with one copy, +3 with two (rounded after adding) |
| Damage Control | half damage at a quarter of HP or less | three quarters of the damage |

## Sora only: better left to each player
- **Whole steps, no half:** Combo Plus, Air Combo Plus, Finishing Plus, Negative Combo (they change the other player's combo).
- **On or off:** Second Chance, Once More, Leaf Bracer, Aerial Recovery, Combo Master, Scan, Magic Lock-On, Light & Darkness.
- **Moves and automatic commands:** Guard, Upper Slash, Explosion and the other attacks; High Jump, Quick Run, Dodge
  Roll, Aerial Dodge, Glide; Auto Valor to Auto Final, Auto Limit, Auto Summon; the Limits.
- **Donald and Goofy:** their abilities are one shared set already (TODO 3.27). Hyper Healing and Auto Healing are theirs.

## How it could be built
The numbers sit together in one block of each Sora's stat sheet, and each game already holds the other player's record
(`copy_sheet.cpp`). So one place, after the game fills our Sora's block: halve our own part and add half of theirs, from
one table. Experience Boost apart, in the kill grant (`HookKillGrant`): it asks for that player's HP at the kill.
Both games need the same build. Bench: each number read in both games with the ability on in one, in both and in none.
