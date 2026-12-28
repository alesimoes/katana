# Game studio: mechanics, character AI, levels and balance

The mechanics module of the studio (`docs/studio/architecture.md`). It turns one small JSON description into a game that already runs: rules, enemies that decide, levels proved to be finishable, and difficulty measured by simulated players. Code: `src/studio/game/` (C), `data/studio/game/` (the mechanics themselves, in JavaScript and in GDScript), embedded in the binary by `tools/gengameplay.sh`.

It adds no tool and no command. It is one pluggable module: `src/studio/game/all.c` is its only entry point, and the core refers to it only through the macros it defines (`ST_MAKER_GAME`, `GAME_MECHANICS`), so a build without that include still works. It is not yet in the module registry (`docs/modules.md`), so it cannot be turned off at run time.

It is reached in two ways:

| Way | Use |
|---|---|
| `ST_MAKER_GAME` (`game_make` in `src/studio/game/all.c`) | the studio asks for a part of kind `level` (`.json`), `mechanics` (one `.js` file) or `balance` (`.json`) |
| `katana game new <folder> --mechanics WHAT [--engine web\|godot]` | an option of the existing command: writes the whole game on the browser skeleton, or as a Godot 4 project |

`WHAT` is a `game.json`, a JSON object, or plain words in Portuguese or English ("dungeon with quests and a shop"). Words are matched against `data/studio/game/presets/about.json`: one kind of game plus the parts whose words appear. This is a lookup, not a language model; the result is a `game.json` to edit. Running the command again on the same folder rewrites only the generated files (`mech/`, rules, levels, `game.json`) and keeps the others.

## 1. The description

The same `game.json` as the studio, with more keys. Lengths are in cells (1 cell = 1 m), times in seconds, percentages as whole numbers. Everything has a default.

| Key | Holds |
|---|---|
| `kind`, `size`, `levels`, `seed`, `difficulty` | `rooms`, `maze`, `caves`, `arena` (from above), `platformer` (from the side), `puzzle` (push blocks) |
| `player` | `speed`, `health`, `power`, `defense`, `attack`, `aim`, `jump`, `lives`, `bag`, `money`, `resist` |
| `control` | `accel`, `friction`, `air_accel`, `jump`, `jump_time`, `jump_cut`, `coyote`, `buffer`, `air_jumps`, `wall_jump`, `dash`, `dash_time`, `dash_every`, `fall` |
| `combat`, `effects` | variation, critical hits, time of safety; poison, slow, stun |
| `items`, `kit`, `recipes`, `shops` | consumables, weapons, armor, materials; what the player starts with; crafting; stock, `markup`, `payout`, `swing`, `restock` |
| `progress`, `skills` | experience curve, growth per level, skill tree with `needs`, `level`, `cost`, `mod` |
| `quests`, `talks` | goals `kill`, `collect`, `talk`, `reach`; conversations as a graph with conditions and effects |
| `things` | the roles of the studio plus `npc`, `shop`, `chest`, `checkpoint`, `spawn`, `block`, `target` |
| `waves`, `win`, `maps`, `camera` | waves of enemies; condition of victory; hand-drawn levels; camera |

One set of **conditions** (`item`, `flag`, `quest`, `level`, `money`, `kill`, `got`, `all`, `clear`, `reach`, `solved`, `not`, `any`) serves conversations and victory, and one set of **effects** (`give`, `take`, `flag`, `clear`, `money`, `xp`, `heal`, `quest`) serves conversations and rewards.

`spec.c` checks the description before anything is written: names that do not exist, a quest for an item nothing gives, quests or skills that need each other in a circle, a shop that pays more than it charges, brains with unknown words. An error names the key and gives a value that works. Unused keys are warnings with the closest valid name.

## 2. What is in the mechanics

| File (`js/`, `gd/`) | Contents |
|---|---|
| `core` | whole numbers, seeded random numbers, copy and checksum of a state |
| `control` | movement from above and from the side: variable jump, coyote time, jump buffer, air and wall jump, dash, one-way platforms |
| `combat` | damage with defense, variation, critical hits, resistance; knockback, windup, melee, shots, effects |
| `items`, `economy`, `progress` | stacks, equipment, crafting, loot; prices that follow stock; levels and skills |
| `story` | conditions, effects, quests, conversations |
| `save` | version, game mark, checksum, previous copy kept |
| `camera` | dead zone, look-ahead, limits, shake |
| `net` | rollback for 2 to 4 players; authoritative server with client prediction and correction |
| `ai` | state machine, behavior tree, utility, GOAP, all as data |
| `sense` | cone of sight with walls, hearing, memory |
| `nav`, `crowd` | A*, mesh of rectangles with funnel, flow field; separation of neighbors |
| `brain` | joins decisions to the world; built-in moves `patrol`, `chase`, `guard`, `shoot`, `hunt`, `swarm`, `flee` in `presets/brains.json` |
| `puzzle`, `world` | block pushing with undo; the step that joins everything |

**The rules use whole numbers only** (one cell is 8192 units, one step is 1/60 s). This is what lets a state be replayed on another browser, in Godot, or over the network with the same result. The camera and the drawing may use fractions because nothing depends on them.

A brain in the description is either a name (`"move": "hunt"`) or data: `"brain": {"kind": "tree", "def": ["sel", ["seq", "inreach?", "attack"], ["seq", "knows?", "chase"], "patrol"]}`.

**Network.** `net` opens no connection: `advance` returns a message, `receive` takes one. The browser game joins two tabs with `index.html?room=x&me=0` and `me=1`, and `Game.connect(channel, me, players, seed)` takes any object with `send` and `onmessage`, such as a WebSocket or an RTCDataChannel. The Godot game uses direct UDP (`-- me=0 port=7000 peer=HOST:PORT seed=N`). There is no lobby, no relay server and no encryption.

## 3. Levels that can be finished

Every generated level with a goal carries a **proof**: the list of keys, as `[mask, steps]`, that takes the required things and reaches the goal under the real movement rules. The C solver uses the same arithmetic as the exported game, and the game's own tests replay the proof. No proof, no level: the generator tries other layouts and then fails with a suggestion.

- *From above*: doors go in cells that are the only way to the goal, each key is placed in the part reached before its door, and hazards never close a passage.
- *From the side*: the solver searches with the player's own jumps. It also reports places from which it found no way back.
- *Puzzles*: built backward from the solution, then solved again with the fewest pushes. Up to 255 cells and 8 blocks.
- *Drawn maps* (`maps`) are solved in the same way; if they cannot be finished, the message says what is out of reach and from where.

**What the proof does not cover:** enemies, boost items, quests, and any condition other than place and collection. An arena without a goal has no proof.

## 4. Balance

`playtest.js` plays the exported game with its real rules, map and enemies. Three simulated players (careful, average, careless) differ in reaction time, error rate and how often they back away. `game new --mechanics` runs it in node with 10 games each. If the average player falls outside the band (easy 85 to 100%, normal 65 to 90%, hard 40 to 70%), it searches for a strength of the enemies that fits, writes it into `game.json`, sets `"balance": "done"` and prints the change. `"balance": "off"` skips this. For Godot the same JavaScript rules are used.

The limit is in simulated steps, so the same description gives the same change. A separate limit of 45 s of processor stops very heavy games, which are then reported as not measured.

`balance.c` runs duels without a map, for what needs no space: seconds to kill, level and money at the end, items nobody can afford, skills out of reach, and money for free through shops or recipes. Its win rate is far too optimistic and is not used for difficulty.

**The simulated players are not people.** They order games and find extremes. In a platformer they replay the proof while attacking, without knockback, which is a weak player who never dodges. Ten games give a coarse percentage.

## 5. Tests

`sh tools/studiotest/gameplay.sh` compiles only this module and needs node; with Godot on the machine it also compares the two versions.
