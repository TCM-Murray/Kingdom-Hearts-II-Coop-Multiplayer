# Bandwidth: what the mod sends

A snapshot of the mod's upload, measured from the kept play logs on 2026-12-12 (MODLOG session 102 part 8), and the
decision taken on it. To update it, measure again with the same method and add a dated row; never edit old rows.

## How it is measured

- About every 10 s, `avatar_link.cpp` logs `upload at most N B/s`: the busiest second of that window, counting
  every byte we hand to Steam (poses, events, resends). The average is lower and is not logged.
- The logs are the kept ones in `logs/host` and `logs/client` (git-ignored). Bench-script logs are left out: they
  name the bench's virtual pad or a test setting. What remains are play logs: two-PC sessions, plus from 2026-12-07
  the one-PC `start_pair` runs (not told apart).
- The figures are split at 2026-12-01: the resend budget (TODO 1.351, 2026-11-30) changed the host's peaks.

## Figures

The busiest second of each 10-s window, in KB/s.

| Side | Period | Windows | Median | p90 | p99 | Highest | Windows over 128 KB/s |
|---|---|---|---|---|---|---|---|
| Host | 2026-12-01 to 12-07 | 1372 | 43 | 82 | 153 | 210 | 2.0% |
| Client | 2026-12-01 to 12-07 | 1041 | 17 | 19 | 29 | 42 | 0% |
| Host | 2026-11-12 to 11-30 | 6091 | 39 | 76 | 232 | 2654 | 2.6% |
| Client | 2026-11-12 to 11-30 | 6569 | 10 | 16 | 27 | 74 | 0% |

- The client sends its pose 60 times a second, about 290 bytes each. The host sends about 2.5 times as much: enemies,
  effects and script events on top of its own pose.
- The highest second since the budget is 210 KB/s, in the 12/17 boss fight (`B_EX180` with `B_EX260`) on 2026-12-04.
  Before the budget: 2.65 MB/s, the MCP fight's resend flood on 2026-11-30 (the reason for the budget), then
  712 KB/s on 11-17 and 576 KB/s on 11-22.
- Since 2026-12-01, Steam refused our sends in one play log: on 2026-12-05 the host saw 1148 refusals, all
  "send queue full". They came while the Steam connection had failed and was reconnecting (three times in 20 s),
  with our upload at 79 KB/s. That was a connection drop, not our send rate.

- **2026-12-31, two PCs, the 1000 Heartless (`42dad414`):** the Host's busiest seconds 280 to 389 KB/s whenever 50 to 60 enemies are out; Steam
  refused 4,551 sends and the round trip rose from 0.08 to 2.1 s. This is our send rate, not a drop, so the 2026-12-12 decision is open again (TODO 1.569).
  Upload against enemies out: correlation 0.78; against the distance between the players: 0.06. Of it, by the packet sizes in the code: enemies about
  195 KB/s at 55 (59 bytes each, 60 times a second), repeats up to 64, the crowd about 13, the pose 17, the rest script events.
- **Other crowds, two PCs, no lag (you):** the Land of Dragons summit (08/07, 2026-12-23) 279 KB/s at its busiest, worst round trip 68 ms; the Coliseum's swarm (06/09, 2026-12-31) 283 for about 30 s, 200 ms. The limit is felt only when the sends stay over it.
- **2026-12-31, bench `crowd_link` (about 55 enemies, KB a second over 10 s):** enemies 180 to 210 before, 118 to 140 now (their spawn data goes only when new); the Host's own Sora 14; script events 2 to 8 and as much again repeated; repeats on a full link 65 to 75 before. The busiest second: 290 before, 205 to 250 now.

## The limits

- **Steam's send rate:** 256 KB/s per connection by default (L2181). Faster sends wait in Steam's queue, which feels
  like lag; when the queue is full, sends are refused.
- **Our resend budget:** 48 KB/s for resends; messages with their own give-up, such as RC presses, have 16 KB/s
  (DECISIONS, "Connection and saves").
- **Message size:** one network packet carries about 1.2 to 1.4 KB, and a world packet can reach about 1.9 KB in one
  frame (`docs/WORLD_MIRROR_RESEARCH.md`). Steam splits it, and losing either piece loses the whole message.

## Other games

These are rough public estimates, for comparison only.

| Game | What it uses | Notes |
|---|---|---|
| Fortnite, Overwatch, Call of Duty Warzone | 40 to 175 MB an hour, about 10 to 50 KB/s | Both directions together, one player on a dedicated server; their data is tightly packed |
| Warframe, a player hosting 4 | 30 to 80 KB/s out | A peer-hosted action co-op game, the closest match |
| Don't Starve Together host | about 50 KB/s up | |
| Glenn Fiedler's netcode articles | a 32 KB/s (256 kbit/s) budget | A deliberately tight target |

Sources: [Kotaku](https://kotaku.com/how-much-data-fortnite-minecraft-league-of-legends-d-1844709366),
[Mein-MMO](https://mein-mmo.de/en/23-top-games-in-comparison-how-much-data-do-your-favorite-games-consume-per-hour,536714),
[Warframe forums](https://forums.warframe.com/topic/318478-bandwidth-usage/),
[Steam discussion on Don't Starve Together](https://steamcommunity.com/app/892970/discussions/0/4939856028569039376),
[Gaffer on Games](https://gafferongames.com/post/snapshot_compression/).

## Decision

- **2026-12-12:** the current figures are tolerable for two players, so there is no work to cut the sends for now
  (your word).
- **When to look again (proposed, to confirm):** a play log with a 10-s window over about 230 KB/s (90% of Steam's
  rate); Steam refusing sends while the connection is up; the host's p99 over about 200 KB/s; a third player, or
  someone playing over mobile data.
- **The first steps then:** log which message kinds fill the host's busiest seconds (**done 2026-12-31**: 'upload by kind', every 10 s); skip enemy
  states that didn't change; fewer bytes per position and angle; split the world packet so no message is bigger than
  one network packet.
