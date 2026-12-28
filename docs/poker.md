# Poker study (`src/games/poker_*.c`, tool `Poker`)

A study tool for No Limit Hold'em: exact odds, strategy for reduced situations, review of a session after it ended, and practice against
bots. One tool, `Poker(op, ...)`, called by name; a call with no `op` lists the operations, so the prompt carries only the short signature.
It is the module `poker` (needs `math`): `katana module off poker` turns it off.

```
katana poker equity '{"hands":["AhKh","QQ+, AKs"],"board":"2h 7h Kd"}'
katana poker push_fold '{"stack":10,"hand":"K2o"}'
katana poker review '{"file":"/path/to/session.txt"}'
katana poker train '{"action":"start","bots":["tag","station"],"hints":true}'
katana poker selftest
```

## What it does not do

These limits are firm. They are not options and there is no switch for them.

- **No real table.** It does not capture or read a screen, a window or a picture of a table, does not follow a game in progress, and does
  not put advice over a poker client. Assistance during real play breaks the rules of poker rooms and is unfair to the other players.
- **Only finished sessions that you played.** `review` takes one history file. The newest hand in it must be at least 12 hours old (a time
  zone it does not know counts as the latest possible time). Hands without a date, without their final summary, or without your own hole
  cards are left out; from a hand you only watched, no player is counted.
- **No player identification.** Opponents get a label that is valid for one table in one session (`T1-P3`). The same name at another table
  or in another session becomes another label. Names are not shown, nothing about them is saved, and there is no database.
- **Live advice only against bots.** `train` deals its own cards and every opponent is a bot of this program. It accepts no cards, board or
  actions from outside, so its advice cannot be pointed at a real game.

The code cannot see how a person uses a calculator: `equity` or `pot_odds` can be typed at any time, as with any odds table. The tool
description tells the model to refuse help with a game in progress; the date check trusts the dates written in the file.

## Operations

| Area | Op | What it gives |
|---|---|---|
| hands | `evaluate` | name of the best hand, who wins or splits |
| | `equity` | 2 to 10 hands or ranges, optional board and dead cards. Exact when the enumeration is small enough, or before the flop from the exact 169x169 table; otherwise Monte Carlo with its 95% error |
| | `odds` | exact chance of each made hand on the flop, turn and river |
| | `outs` | cards that improve the hand; with `villain`, the exact equity after each next card and the outs that put you ahead |
| | `frequencies` | exact count of every category over all 5, 6 or 7 card hands |
| decisions | `pot_odds`, `ev` | equity needed, minimum defence, implied odds; EV of a call, a bet, a bluff |
| | `bet_size` | common preflop sizes by position and stack; after the flop, stack to pot ratio, geometric sizes, bluff to value ratio |
| tournaments | `icm` | Malmuth-Harville prize value (up to 20 players), equity needed for an all-in, bubble factor |
| | `push_fold` | all-in or fold equilibrium for 2 to 9 players, in chips or with prizes |
| solver | `solve` | turn or river, two ranges, few bet sizes: CFR+ with the measured exploitability; `path` walks the tree |
| review | `review` | result with its confidence interval, all-in luck, tendencies, decisions by estimated cost, habits, tendencies of that table |
| practice | `train` | `start`, `act` (with `move`), `hint`, `status`, `next`, `end`; bots: nit, tag, lag, station, maniac, balanced |

Cards are written `Ah Kd Tc`. Ranges: `22+`, `QQ-88`, `ATs+`, `KQo`, `A5s-A2s`, `T9s-65s`, `AhKh`, `20%`, `random`, with an optional weight
(`AKo:0.5`).

## What is exact and what is an estimate

- Exact: the evaluator, `odds`, `outs`, `frequencies`, `icm`, the arithmetic of `pot_odds` and `ev`, and every equity printed as exact. The
  preflop table comes from all 2,598,960 boards (`tools/pokertest/genpre.c`).
- An equilibrium of a simplified game: `push_fold` is exact for two players; with more it ignores two callers in the same hand, so the
  opening range comes out slightly wide. With prizes, a caller compares against everyone else folding. `solve` is an equilibrium of the
  small tree you gave it, not of the full game, and it does not cover the flop.
- Estimates: opening percentages by position, preflop sizes, and all of `review` that compares your equity against an assumed range. The cost
  in big blinds orders what to study; it is not a verdict. A few hundred hands say little about a win rate, and the report prints the interval.
- The advice in `train` is a heuristic over equity, pot odds and the known profile of each bot. Under 12 big blinds, first to act, it uses the
  push/fold equilibrium. It is not a solver.

## History format

Text, one hand after another, in the common layout: a header `... Hand #123: Hold'em No Limit ($0.50/$1.00) - 2026/12/01 20:11:02 ET`, `Table
'...'`, `Seat 1: name ($100 in chips)`, the blinds, `Dealt to name [Ah Kd]`, the actions, `*** FLOP ***`, and `*** SUMMARY ***`. Other games, hands run
twice and other layouts are skipped and counted. Only an invented sample (`tools/pokertest/fixtures/session.txt`) was tried so far: exports from
real rooms may need adjustments.

## Files

- `poker_core.c`: pure functions with no libc (evaluator, percentiles, seeded Monte Carlo, pot arithmetic, shrunk statistics, profiles); it also
  compiles to WebAssembly for the browser game against bots.
- `poker_range.c`, `poker_equity.c`, `poker_push.c`, `poker_solve.c`, `poker_train.c`, `poker_review.c`: the operations. `poker_all.c` has the table and
  the refusals; `poker_test.c` the known answers. Argument reading, time limit and memory cap come from `src/math/`.
- `poker_pre.inc`, `poker_rank.inc`: generated tables.
- State: `train` keeps the current hand in `~/.katana/poker-train.txt` (`KATANA_POKER_DIR` changes the folder). `review` writes nothing.
- Tests: `sh tools/pokertest/build.sh && tools/pokertest/pokertest selftest` without the rest of katana; `sh tools/tooltest/poker.sh ./katana`.
