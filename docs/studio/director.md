# Studio: the game project

**State on 2026-12-28: built. Checked without a language model by `tools/directortest/run.sh` and `tools/tooltest/studio_director.sh`; no model has used the tools yet, and the FiveM resource was run only against fake natives, never on a server.**

A game that grows by conversation: the user asks for a city, people, cars, a story; the model records one thing per call; the program chooses positions, makes the 3D models with the studio parts that exist, writes a playable game for Godot, the browser or Unreal (`target`, [targets.md](targets.md)) and plays it to the end. Module `studio_director`, code in `src/studio/director/`, the files of the game in `data/director/`.

## Tools

| Tool | Does |
|---|---|
| `GameProject` | `op`: new, continue, show, check, make, build, test, fivem |
| `GameThing` | creates, changes or removes a place, character, vehicle or item |
| `GameChapter` | a chapter of the timeline: title, date shown, hour, weather |
| `GameMission` | a mission: steps, dialogue, who offers it, what comes before, what it gives |

## From one sentence to a game

"I want a game in Belo Horizonte, MG" needs one call, `GameProject(op="new", city="Belo Horizonte, MG", language="pt")`, and then always the same one, `GameProject(op="continue")`. The order of the work is in `run.c`, not in the memory of the model:

1. **Area.** The city is looked up (`studio city find`). A big one does not fit in one map: the answer is a question for the user with the neighbourhoods, and the program waits for `area` ("any" when the user does not mind). The cut is 600 x 600 m around the center of the neighbourhood; `size` of the place changes it.
2. **Start.** A plain hero, a car and one small mission, so that the city can be walked at once. The first real mission removes the small one; the hero is changed with `GameThing`.
3. **Models**, the city first. What fails with the same request is not tried again by itself (`make` does), and the game uses a stand-in; without the city it stops and says why.
4. **Game**, built and played to the end.

The work runs in a separate process, one per project. In a conversation with the local model the call waits until the game is ready and shows each step on the screen (the model stopped waiting when it was answered every minute). Elsewhere (MCP, terminal) it waits up to 90 s (`KATANA_PROJECT_WAIT` changes both) and answers `working, step 2 of 5: ...` with the last line of the part that is running, or the final report. It goes on when the conversation closes. After an interruption, `continue` starts from what is missing: what is ready is known by the files, and maps and photos stay in `work/map/`. A place that is made again replaces the old one only when the new one is whole.

Another neighbourhood is another place: `GameThing(type="place", name="Lourdes", real="Lourdes, Belo Horizonte, MG")`. It is entered by a passage from the main one; cars do not cross.

The instructions for the local model are the skill `game-project`, the descriptions of the tools and the `next:` lines.

The same from the terminal: `katana studio project help`. The skill `game-project` gives the order of work. Every answer ends with a `next:` line; every refusal says what to write instead and saves nothing.
`folder` may be left out when the current folder is a project or holds only one.

## Files

```
my-game/
  design/project.json               title, about, language (pt, en), target, city, area, place (the main one), fivem_at
  design/rules.json                 optional: the rules of moving and fighting that this game changes
  design/<places|characters|vehicles|items|chapters|missions>/<id>.json
  work/                             progress, report, maps and photos already downloaded
  assets/<id>/                      the model, its copies, request.json (what it was made from), <id>.ground for places
  game/                             the game as data, for any engine (build)
  godot/, web/, unreal/             the game in each target asked for (build)
  fivem/<title>_story/              the FiveM resource (fivem), and one resource per converted model beside it
```

`design/` is the only source; the rest can be deleted and made again. An id is the name in a-z 0-9 _ and is unique in the whole project. `set` merges: only what changes is sent, `null` removes a key.

- **place**: `kind` (city, house, shop, ... any kind of [world.md](world.md)), `real` ("Savassi, Belo Horizonte, MG": a real place), `center`, `size`, `look`, `model`, `in` (the place whose door leads here), `at`, `spots` (`{"church": [x, z]}`), `fivem_at` (`[x, y, z]` on the map of the game). Other keys go to the part that makes the place.
- **character**: `role` player, friend, enemy, civil; `look`, `model`, `place`, `at`, `count` (a group; up to three different bodies take turns in it), `health`, `damage`, `style` boxing, kick, capoeira, mix, `weapon` ("espada, arco"), `mood`, `ped` (a model of the game, for FiveM). How they move and fight: [motion.md](motion.md).
- **vehicle**: `look` (body, color and drawing are read from the words, in Portuguese or English), `model`, `place`, `at`, `gta`; other keys go to [vehicle.md](vehicle.md). A horse is a vehicle too: "cavalo", "pony" or `kind` "horse" in it, and the player rides it ([horse.md](horse.md)).
- **item**: `kind` object, key, weapon, heal; `model`, `place`, `at`, `damage`, `amount`.
- **chapter**: `title`, `order`, `when`, `text`, `hour`, `weather` clear, cloudy, rain, fog.
- **mission**: `title`, `chapter`, `order`, `giver` (without one it starts alone, or on reaching `at`), `place`, `at`, `after` (default: the mission before it), `any` (one of `after` is enough), `if` (flags of choices), `steps`, `say`, `seconds`, `money`, `gives`, `hour`, `weather`, `text`.
- **steps**: go, talk, get, deliver, drive, defeat, escape, survive, choose. `at` is a name, a spot or `[x, z]` in metres.

## Another age

`GameProject(op="new", era="medieval")` takes the place of `city`: the place is invented (kind `realm` of the module `studio_era`, [medieval.md](medieval.md)), so nothing is asked and nothing is downloaded. The starting hero has plain clothes and there is no car. The first mission is a whole small game: the innkeeper tells that two bandits took the bridge, the hero takes the sword at the smithy, fights them, goes to the castle hall and comes back for the reward; five villagers walk around the market.

## Map, save and sound

Every game has them, in Godot and in the browser.

- **Map.** A small one in the corner and the whole place with M (Back on a pad). It is painted from the `.ground` file: paths, ground, insides of buildings; what nobody can walk on stays dark. It shows the player, people, enemies, doors and the objective, and names the points it knows (`SPOTS` in `words.gd` and `words.js`).
- **Save.** By itself at each objective, and with Save in the pause menu. Continue goes back to the same objective and the same point; a mission against the clock starts again. One save for each game.
- **Sound.** `build` asks the audio part ([audio.md](audio.md)) for 16 files in `game/assets/sounds`: calm music, fight music, the air of the place, steps, blows, a stopped blow, notices. The music changes when an enemy is within 16 m. What cannot be made is silent, and the report says so. To change one, put another `.wav` with the same name there: it is only made again when its request changes.

## What check proves

References exist; no mission waits for itself; the order agrees with the chapters; what is delivered was obtained before; nobody is needed after being beaten; every mission is reached by some combination of choices (up to 4096 combinations) and no combination ends in a dead end; every target is a point one can walk to, and a car can drive to; the time limits are enough for the distance. Taste, difficulty and pace are for the user.

`build` then has each target played without a screen ([targets.md](targets.md) says what each one proves). In Godot, `tests/run_tests.gd` walks, drives, talks, fights and chooses, once for each option, until every mission was finished. No picture is taken in this step: drawn by the processor, a whole city takes longer than the check allows.

## What is a stand-in

A model that does not exist does not stop the game. A place without a model is a flat field, a person a capsule with the name over it, a car a plain body, an item a point of light, and `build` lists them. `make` asks: places from `studio.part`, people from `studio generate person` (needs Blender with MPFB), vehicles from `studio vehicle`. An item needs a file in `model`. A model of the user in `model` always wins.

## Interfaces

**The maker of real cities** is the `studio.part` with the verb `city` (module `studio_city`, made in another branch; here it was checked only against a fake one):

- `katana studio city find "<name>"` prints `{"name", "center":[lat,lon], "size":[x,0,z] or [x,z] in metres, "areas":[{"name","center"}]}`, best-known areas first; an unknown name or no network gives a line `error: ...` and an exit code other than 0;
- `katana studio city make <out.glb> @request.json`, request `{"place", "size", "center", "cache", "seed", "previews"}`: downloads what is missing into `cache`, models, writes the file; prints a line when each stage begins, shown as progress. Beside the file it may leave `<name>-credits.txt`, `<name>-places.json` and `<name>-1.png`, ...: the credits go to the menu, the corner of the screen and `CREDITS.txt` of the game, the pictures are offered to the user.

The file follows the rules below. **Any other part that makes places** only has to be a `studio.part` maker (`src/studio/api.h`) whose `kinds` contain the `kind` of the place. It is called as `katana studio part <kind> <out.glb> @request.json`; the request is the place itself: `kind`, `description` (from `look`), `title` and every key this module does not know. The `.glb` is in metres, +Y up, with:

- `extras.world` on the root node: `spawn` `[x, y, z]`, `colliders` (as [world.md](world.md)) and, optional, `spots` `{"name": [x, y, z]}`, names the missions can use as targets (streets, squares, churches);
- `extras.solid` on mesh nodes that are solid without a collider. With neither, the whole mesh is the ground.

**A converter for FiveM** is tried as `katana studio fivem make <file.glb> -o <dir> --name <id> --kind <kind>`, with kind `vehicle`, `ped`, `city` or `interior` and, for places, `--at x,y,z,0`. While a kind is refused, a model or the map of the game stands in and the answer says so; nothing here changes when the kind starts to exist.

**The Godot game** is written again by every build, except `scripts/extra.gd` (rules only this game has), `project.godot` and `main.tscn`.

**The FiveM resource** keeps progress per player on the client; people, cars and enemies are local, not shared. Missions run side by side with the server's own: `katana:mission` (resource, mission id, money) is triggered when one ends, for a server script to pay. `/story` shows the current mission, `/story reset` starts again. Place metres (x, y up, z) become (x, -z, y) plus the origin of the place.

### The `.ground` file

Collision and walkable grid of a place, read by the C code and by `scripts/ground.gd`. Little endian; a 64-byte header, then the blocks in this order:

| Offset | Field |
|---|---|
| 0 | `KGR1` |
| 4 | key of the source file and of the format |
| 8, 12, 16 | number of collision tiles, of floats, of nodes |
| 20, 24, 28 | cell in metres, x and z of the corner |
| 32, 36, 40 | cells in x, cells in z, bytes of JSON |
| 44 | spawn x, y, z |

Then: floats per tile (int32), the triangles (float32), cell of each node (int32), its height (float32), its 4 links (int32, -1 = none), the JSON of spots, and one byte of flags per node (1 road, 2 a car fits, 4 with room to spare, 8 under a roof).

## Limits

One player, no traffic, no police, no firearms; people fight with the hands, blades, clubs, spear, shield, bow and crossbow ([motion.md](motion.md)). In FiveM they use the movements and weapons of that game. A vehicle stays in its place. No recorded voice: the dialogue is text.
