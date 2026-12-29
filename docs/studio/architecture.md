# Game studio: architecture and contracts

**State on 2026-12-27.** The spine is built (sections 5 to 7); geometry (`geometry.md`), materials (`materials.md`), mechanics (`gameplay.md`) and view (`view.md`) are joined with it; the others are on their own branches, written against the contract of section 4, whose header is `src/studio/api.h`. Section 8 says what was checked and what was not.

The studio is a module of katana with which **katana makes its own games**. The only operator is the local model running inside katana (today Qwen4-35B-A3B). No other AI is used, no service is called, and nothing is copied from an existing game or engine. A person can run the same commands, but nothing is designed around that.

## 1. Rules that follow from the operator

A local model has a short context, reads slowly, and is weak at long numeric work. So:

1. **Describe, do not construct.** The model writes what the game *is* in one small JSON object. The engine makes geometry, textures, physics, levels and sound. No module may ask the model for vertices, matrices, bone weights or coordinates it could compute itself.
2. **Few calls.** One tool, `Studio`, and one main operation, `make`. It builds, checks, plays and repairs in one call. A module adds *kinds* to the description, never a tool.
3. **Everything has a default.** An empty description already makes a game that can be won.
4. **Small changes are small calls.** A change is a merge patch (RFC 7386): send only the keys that change; `null` removes one. Collections are objects keyed by name, not arrays, so one item can be changed alone.
5. **Short answers.** At most 25 lines. The first line is the verdict, the last is `next: ` with one concrete action. Details go to a file whose path is given.
6. **An error is an instruction.** It names the key, says what is wrong, and gives a value that works.
7. **State is on disk.** After the context is compacted, `Studio(op="status", folder=...)` restores everything needed to continue.
8. **The program judges, not the model.** Each part is validated by code that did not make it. "Done" is a result of the automatic player.
9. **Same input, same bytes.** Every maker is deterministic for a description and a seed.

## 2. Parts of the module

| Part | Folder | Makes | Contract |
|---|---|---|---|
| Spine | `src/studio/*.c`, `data/studio/` | project, build, validation, automatic play, repair, tool, flow | this document |
| Bodies | `src/body/` ([models.md](../body/models.md)) | people through the Blender plugin, animals from a model of the user, clothing and armor, a character check | GLB, section 4 |
| Geometry | `src/studio/geo/` | mesh processing; its generated props, terrain and buildings are test data, not game assets ([asset rule](../studio.md)) | GLB |
| Materials | `src/studio/mat/` | PBR materials and textures | GLB with embedded images |
| Physics | `src/studio/phys/` | collision shapes, solver | `extras.collision`, section 3 |
| Mechanics | `src/studio/game/` | rules and level generators beyond the built-in ones | section 5 |
| Audio | `src/studio/audio/` | effects, ambience | WAV |
| Import | `src/studio/import/` | models made elsewhere: skeleton and walk for people, wheels for vehicles ([studio-import.md](../studio-import.md)) | GLB |
| View | `src/studio/view/` | renderer, pictures of a part | reads the common format |

The spine has its own simple maker, `shape` (boxes, balls, cones, cylinders), and its own level generators and renderer. The studio therefore works with no other module present, and each module replaces something that already runs.

## 3. Common format

- **Models: GLB (glTF 2.0)**, one self-contained file. No external files, no required extensions.
- **Units: metres, kilograms, seconds, radians. Y is up, right-handed, a character faces +Z.** Origin: centre of the base for anything that stands on the ground.
- Triangles, counter-clockwise from outside. `POSITION` and `NORMAL` always; `TEXCOORD_0` if textured; `COLOR_0` optional; `JOINTS_0`/`WEIGHTS_0` with weights that add up to 1 if skinned. `min`/`max` on the `POSITION` accessor, as the standard requires.
- Materials: metallic-roughness. Base colour is sRGB; the other maps are linear.
- Animation names: `idle`, `walk`, `run`, `jump`, `fall`, `hit`, `die`, `attack`. In place, without root motion, and looped ones end where they begin.
- Collision: `extras.collision` on the root node: `{"shape":"box|sphere|capsule|hull","size":[x,y,z],"mass":kg}`. Missing means the box of the mesh.
- Sound: WAV, PCM 16 bit, mono, 44100 Hz, peak at most -1 dBFS.

## 4. Contract of a maker (C)

```c
#include "studio/api.h"
static int geo_make(const StAsk *ask, StGot *got);   /* 1 = wrote ask->out; 0 = got->error and got->next are filled */
#define ST_MAKER_GEO geo_make, "crystal|rock|tower", "props", "{\"kind\":\"crystal\",\"sides\":6}"
```

- One entry file per part, `src/studio/<part>/all.c`, and one katana module that includes it, `src/modules/studio_<part>.c`. The module puts a `StMaker` (the macro plus three fields) in the plug `studio.part`; the spine asks the registry for the parts that are on (`mod_plug`, `docs/modules.md`), so a part that is off or left out breaks nothing. `test = 1` marks shapes for tests: they work when asked for by name but the catalog does not offer them.
- Functions are `static` with a prefix of the module, because katana is one compilation unit.
- What it writes depends on who asks: `.glb` for a `look`, `.wav` for a `sounds` entry, `.json` for a level in `maps` (section 5). The extension of `ask->out` says which.
- It writes one file, prints nothing, calls no network, and never exits the process. `ask->spec` may hold keys of others: ignore them, but reject a bad value in a key of your own.
- It does not validate itself for the spine. Its own tests are separate.
- Triangles: `ask->max_tris` is what the description asked for; 0 means no limit, and an imported model then keeps all its triangles. A maker that cannot respect a limit fails and says which value fits.

A thing in the game asks for a part with `"look"`: `{"kind":"crystal","color":"#66ccff","size":[0.6,1,0.6]}`. The spine finds the maker by `kind`, calls it, validates the file, and only then puts it in the game. If it fails, the game is still built with a `shape` part, and the answer says so: a bad model never stops the work on the rules.

**What the validator checks** (`katana studio glb <file>`): container and chunk lengths, JSON, buffer views and accessors inside the buffer, indices inside the vertices, no NaN or infinity, unit normals, declared `min`/`max`, weights adding to 1, joints that exist, degenerate triangles, size within 1 cm and 1 km, triangle budget.

## 5. The project

```
game.json            the description: the source of everything below
sounds/*.wav         one file per event, when a sound module made them
extra.js             optional rules written by the model; the build never overwrites it
index.html runtime/  the player's program, copied from the binary
data/                levels and parts, generated
parts/*.glb          one file per part
tests.js             replays the recorded wins; run by node
KATANA.md            rules of the project for the agent
.katana/studio/      state.json (progress), report.txt (last full report)
```

`index.html` opens from disk with no server and no download.

### game.json

```json
{
  "format": 1, "title": "Ember Vault", "kind": "maze", "seed": 7, "levels": 3,
  "size": [21, 15], "difficulty": "normal",
  "player": {"speed": 4, "health": 3, "attack": "shoot"},
  "things": {
    "ember": {"role": "collect", "count": 5, "look": {"kind": "ball", "color": "#ff9944"}},
    "vaultkey": {"role": "key", "count": 1},
    "gate": {"role": "door", "needs": "vaultkey"},
    "wisp": {"role": "enemy", "move": "chase", "count": 3, "speed": 1.5},
    "stairs": {"role": "goal"}
  },
  "win": {"collect": "ember", "reach": "stairs"}
}
```

- `kind`: `maze`, `rooms`, `arena` (seen from above), `platformer` (seen from the side).
- `role`: `collect`, `key`, `door`, `enemy`, `hazard`, `heal`, `boost`, `goal`.
- `maps` replaces the generator: `{"1": ["#####", "#P.S#", "#####"]}`, with `#` wall, `.` empty, `P` player, and the `symbol` of a thing.
- `maps` can also hand a level to a module: `{"2": {"kind": "level", ...}}`. `sounds` does the same for one event each: `{"collect": {"kind": ...}, "music": {...}}`. Without a sound module the game plays short synthesised notes.
- `"look": {"kind": "file", "path": "art/hero.glb"}` takes a model made elsewhere, after the same validation. In any look, `path` and `on` are relative to the project folder.
- `extra.js` is the way out of the vocabulary: functions on the start of a level and on each step, over a state that can be copied. The automatic player runs them too.

`katana studio catalog` prints this vocabulary from the program itself, so it cannot drift from the code.

### state.json

`{"format":1, "stage":"describe|build|parts|solve|balance|page|done", "ok":bool, "hash":..., "rounds":n, "error":"...", "next":"..."}`

### Contract of the mechanics module

A level is plain data, one file: `{"w":9,"h":3,"rows":["#########","#.......#","#########"],"start":[1,1],"things":[{"id":"gem","x":3,"y":1}]}`. Rows go from the top (or from the far side) down, columns and rows count from 0, one cell is one metre, `#` is wall, and every `id` is a name in `things` of the game. A generator that produces this gets validation, automatic play and repair for free. Rules must keep all changing data inside the state, use only its seeded random numbers, and advance with `step(state, input)` of 1/60 s. The automatic player depends on copying and replaying a state.

## 6. The cycle

```
describe -> build -> validate each part -> play every level -> repair -> play again -> page check -> done
```

**Automatic player** (`runtime/bot.js`, in node, the same rules file as the browser):

- *Exploration.* It keeps an archive of distinct situations (place, items held, doors, progress), returns to rarely visited ones and tries actions from there. A win is a list of inputs, kept in `tests.js` and replayed after each change: a level with a recorded win is proved winnable.
- *Dead ends.* A situation from which the exploration never reached a win is searched again on its own. If there is still no way out it is reported as a **suspected** softlock with its place. A search that fails is evidence, not proof.
- *Freezes and faults.* Exceptions, NaN, leaving the level, or a start from which no input moves the player.
- *Same verdict everywhere.* The searches stop after a number of rule steps, not after a time, so a slow or busy machine gives the same answer.
- *Difficulty.* Three simulated players (careful, average, careless) play from the start. They differ in reaction delay and in how often they do something wrong. Their win rate is compared with the band of the chosen `difficulty`. They are not people: the number orders levels and finds extremes, and does not predict how a person feels.
- *Performance.* Time of one rules step in node, triangles and parts per level. The frame rate on the player's machine is not known from this.

If the rules did not change since the last call (only looks, colours or sounds did), the last result is kept and nothing is played again.

**Repair**, at most 6 rounds for a level, only on what the program itself generated: another seed for a level that cannot be won or has a dead end; fewer or slower enemies, or more, when the difficulty is outside the band. Each change is printed. A map drawn by the model and rules in `extra.js` are never changed: the answer names the place and the action.

**Page check**: `katana game check` (`src/app/game.c`) opens the result in a headless browser for errors, frames and drawn pixels.

## 7. Tool, command and flow

| Tool call | Command | Does |
|---|---|---|
| `Studio(op="make", folder, game={...})` | `katana studio make <folder> [--game JSON or @file]` | creates or changes the game, then runs the whole cycle |
| `Studio(op="status", folder)` | `katana studio status <folder>` | the description in short form, the last verdict and the next action |
| `Studio(op="catalog")` | `katana studio catalog` | the vocabulary, with the kinds of every module present |
| | `katana studio glb <file>` | validates one model file |

The tool drives the existing `game` flow (`src/agent/flow.c`): `make` that passes gives the event `game_ok`, one that fails gives `game_bad` with the first error. `katana module off studio` turns everything off; `katana module off studio_audio` (or `_geo`, `_import`, `_materials`, `_mechanics`, `_physics`, `_view`) takes one part away.

## 8. State (2026-12-27)

Built: the project format, four kinds of game, the validator, the `shape` maker, level generators, the WebGL page (metallic-roughness base colour and embedded base-colour textures; no other maps), the automatic player, repair, status on disk, the tool, the skill `studio`, the flow.

Checked, all without a model: `sh tools/studiotest/run.sh` (the studio alone, compiled with the address and undefined-behaviour checkers, with stand-in modules for sound and levels) and `sh tools/tooltest/studio.sh ./katana` (tool, flow, skill, page in headless Chrome).

Not checked or not there:

- **No language model has used it.** Whether the local model writes good descriptions is unknown.
- Joined and reachable from a description: geometry, materials, physics, mechanics, audio, view and import (`sh tools/tooltest/studio_join.sh ./katana` makes one game with parts from them). Bodies are the module `body`, joined through the same plug.
- Skinned models are drawn in their rest pose; animations inside a GLB are validated but not played.
- The dead-end search and the simulated players have no comparison with people. Whether a game is fun or good looking is for the owner to judge.
- Frame rate was not measured. Touch input was not tried on a device. Sound was not listened to.
- It needs `node` to play and Chrome or Chromium to open the page. Without them the game is written and the answer says `NOT RUN`.

## 9. Compared with a studio of people

What a studio does, and where this one stands. "Here" is on this branch; "module" is the work of another branch and says nothing about its quality.

| Work in a studio | Here | Missing |
|---|---|---|
| Game design | vocabulary of 4 kinds, 8 roles, 4 wins; `extra.js` for the rest | economy, dialogue, quests, branching story (part: mechanics module) |
| Level design | generators, maps drawn as text, levels from a module | large open worlds with streaming, pacing across a campaign |
| Characters and creatures | simple figures | bodies, clothing, hair (module) |
| Props, cities, nature | simple solids | geometry, world (modules); levels of detail |
| Materials and textures | plain colours, embedded base colour | full PBR with normal maps and shadows in the page (modules mat and view) |
| Animation | bobbing and turning | skeletal animation in the page; blending by the state of the rules |
| Physics | own movement and collision on a grid | rigid bodies, vehicles, cloth in play (module) |
| Sound and music | notes; WAV from a module | mixing, music that follows the action |
| Quality assurance | automatic play of every level on every change, recorded wins | visual defects, tests by people |
| Multiplayer, saving, menus, languages, accessibility | none | all of it |
| Release | a folder that opens in a browser | packages for desktop, mobile and stores; the engine plugins of `docs/games.md` as a target |

Next, in order:

1. Join the modules one at a time. For each: add its `#include` before `studio/all.c`, run both tests, make one game that uses it.
2. Play skeletal animation in the page, chosen by the state of the rules (`idle`, `walk`, `jump`, `hit`, `die`).
3. Run the local model on ten one-line requests and record how many end in `studio make: ok`, in how many calls. Only then change the vocabulary or the messages.
4. Saving and a menu, as they are needed by every game.
5. Export of the same description to the engine plugins.

What may be different from the usual tools is one thing: a change is not finished until a player inside the program has won every level again, and the operator is a model on the user's own machine. Whether that produces better games is not known yet.

## The studio as a katana module

The spine is the module `studio` (`src/modules/studio.c`) and each part is a module that needs it: `studio_audio`, `studio_finish`, `studio_fivem`, `studio_gen`, `studio_geo`, `studio_gpu`, `studio_import`, `studio_make`, `studio_materials`,
`studio_physics`, `studio_motion`, `studio_view`, `studio_world`. `studio_mechanics` needs nothing, because `katana game new --mechanics` uses it too (plug `game.mechanics`). `docs/modules.md` says how

The spine is the module `studio` (`src/modules/studio.c`) and each part is a module that needs it: `studio_audio`, `studio_gen`, `studio_geo`, `studio_gpu`, `studio_import`, `studio_make`, `studio_materials`,
`studio_physics`, `studio_motion`, `studio_vehicle`, `studio_director` (`director.md`), `studio_view`, `studio_world`. `studio_mechanics` needs nothing, because `katana game new --mechanics` uses it too (plug `game.mechanics`). `docs/modules.md` says how
to turn them on and off and how to leave them out of the build. The core has no line about the studio, except the texts of the `game` flow (`src/agent/flow.c`), which name
the tool `Studio` in `katana flow list`, and the reading of its last line.
