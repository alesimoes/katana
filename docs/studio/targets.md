# Studio: one game, three engines

**State on 2026-12-29. What was run and what was not is in the last section; nothing here was opened in Unreal, because there is no Unreal on this machine.**

A game project ([director.md](director.md)) is built for Godot, for the browser or for Unreal from the same data. The engine is one key, `target`, in the project or in the request:

```
GameProject(op="new", city="...", target="web")
GameProject(op="build", target="web, unreal")        changes the target of the project and builds
katana studio project build my-game '{"target":"all"}'
```

`target` is `godot` (default), `web`, `unreal`, several separated by a comma, or `all`. The words people use also work: browser, navegador, html5, ue5.

## The neutral game

`build` first writes `<project>/game/`, which belongs to no engine. Each target is its own program plus a copy of this.

| File | Has |
|---|---|
| `data/game.json` | the story: places, characters, vehicles, items, chapters, missions, with positions already chosen |
| `data/rules.json` | the rules of moving and fighting: states and what each accepts, speeds, gravity, stamina, block, parry, dodge, projectiles, distances of the missions |
| `data/motion/<id>.json` | the movements of a person: for each clip its time, travel, hit window, the path of fist, foot or blade measured in the animation, damage, which strikes may follow; the weapons with their place in the hand and in the holster; the fighting style |
| `data/<place>.ground` | collision and walkable grid (format in [director.md](director.md)) |
| `data/credits.txt` | credits of maps and photos |
| `assets/<id>.glb`, `assets/weapons/<name>.glb` | the models; people carry skeleton and animations |
| `assets/<id>_lod1.glb` ... | the lighter copies for when it is far; `lods` in `game.json` says how many |

Units are metres, seconds and degrees, +Y up, a person faces -Z. In `<project>/godot`, `web` and `unreal` the large models are hard links where the disk allows it, so three targets do not take three times the space.

**Rules of one game**: `design/rules.json` has only what changes, for example `{"move": {"run": 6.5}, "block": {"parry": 0.25}}`. It is laid over `data/motion/rules.json` and reaches every target.

To move only one person: `katana studio life data <live.glb> <folder> <id>` writes the neutral files of that person; `katana studio life scripts <godot folder>` writes the Godot scripts.

## What each target is

| | Godot | Web | Unreal |
|---|---|---|---|
| Folder | `godot/` | `web/` | `unreal/` |
| Rules in | GDScript, `scripts/` | JavaScript, `js/` | C++17 without the engine, `Source/Katana/Rules/` |
| Drawn by | Godot | own WebGL 2 renderer | the engine, `KatanaWorld.cpp` |
| Yours, kept by `build` | `scripts/extra.gd`, `project.godot`, `main.tscn` | `js/extra.js` | `Source/Katana/KatanaExtra.cpp`, `Config/*.ini` |
| Open it | `katana game play <project> godot` | `katana game play <project> web` | `Katana.uproject`, then the import script once |
| Check it | `katana game check <project>/godot` | `katana game check <project>/web` | `katana game check <project>/unreal` |

Keys and pad are the same in all ([motion.md](motion.md)). A rule changed in one language must be changed in the three; the same fight checks (`tools/movetest/fight.gd`, `fight.mjs`, `fight.cpp`) hold them together.

Cape, long skirt and long hair swing in real time in the three, with weight, wind of the weather and collision with the body; `sway.gd`, `sway.js` and `KSway.h` are the same rule, held together by `tools/movetest/sway.*` ([motion.md](motion.md)).
In Unreal, `UKatanaBody` changes the bones after the animation of the frame. The cloth of the engine itself needs assets painted in its editor, which an import script cannot make.

### Copies for distance

Every target draws a lighter copy of a person, horse, car or object when it is far. The distances are in `data/rules.json`, `far`: `at` has the end of each level counted in sizes of the thing (its longest side), so a person of 1.8 m changes at 12, 29 and 76 m and a car of 5 m at 33, 80 and 210 m; `back` is how much closer it must come before the finer one returns, so that it does not flicker on the border. `"on": false` keeps the full models.
`build` makes the copies of each person from the file with the movements (`studio finish lods`, again only when that file changes), so bones and hair are the same and only the mesh changes: animation, weapons and swinging hair go on. Vehicles and objects use the `_lodN.glb` beside their model; places have none.

| | Who does it | How |
|---|---|---|
| Godot | `scripts/far.gd`, also in `studio life scripts` and `studio life game` | the copy's meshes hang on the same `Skeleton3D`; a rigid piece takes the mesh of the piece with the same name |
| Web | `js/far.js` | a copy is downloaded the first time it is needed and uses the same bones |
| Unreal | `Rules/KFar.h`, `KatanaWorld.cpp` | the import script brings the copies as models of their own; on people they follow the pose of the body (`SetLeaderPoseComponent`) |
| FiveM | the game itself | `studio fivem` writes the levels inside the file ([fivem.md](fivem.md)) |

### Web

Nothing is installed and nothing comes from the internet: no library, no CDN. `js/game.js`, `people.js`, `life.js`, `shot.js`, `car.js`, `ground.js` and `story.js` are the rules and do not touch the page, so node runs them. `gltf.js`, `gl.js`, `actor.js`, `view.js`, `hud.js` and `input.js` are the screen: skeletons on the video card, blending of clips, feet and aim corrected on the skeleton, sun with shadows, sky, fog, rain.

A page that loads models cannot be opened from disk, so `katana game run <folder> [--port N] [--no-open]` serves it. The server listens only on 127.0.0.1, refuses other host names, `..`, hidden files and links that leave the folder. To publish the game, put the folder on any web server; look at `CREDITS.txt` first.

In the address: `?play=bot` lets the automatic player play on the screen, `?choice=N` says which option it takes, `?seed=N` changes the luck.

### Unreal

`build` writes a C++ project: the rules, the glue that shows them, the models in `Import/` and an editor script that imports them. The engine does not decide anything of the game: `KatanaWorld` calls the rules 60 times a second and places meshes, animations, weapons, camera, light and texts where they say.

1. Open `Katana.uproject`; it offers to compile the C++ (needs the compiler the engine asks for).
2. Tools > Execute Python Script > `Content/Python/katana_import.py`. It imports each `.glb`, writes `Content/Katana/data/assets.json` with the path of each mesh and clip, and measures the result: a person or a car with the wrong size or axis, or a movement without animation, ends in an error that names it.
3. Play.

After another `build`, run the import again; only changed files are imported.

Simpler than the other two targets: weather is only light and fog (no rain drops), clips change without blending, there is no correction of feet and aim on the skeleton, there is no sound and no map, a horse is a plain vehicle that nobody mounts, and Continue starts the mission again.

## Checked, and not checked

`sh tools/tooltest/studio_targets.sh ./katana` builds one small project for the three targets and runs what follows; `KATANA_GODOT` adds Godot. `sh tools/directortest/run.sh` checks the choice of target and the files.

Run on 2026-12-29:

- **The same fight checks in GDScript, JavaScript and C++**, on the same people: 86 of 86 in JavaScript and C++ with a person who carries every weapon, and the shorter set for the two people of the small project in all three.
- **A whole story played by the automatic player** in each target, once for each choice, with walking, driving, talking, taking, fighting and choosing: in node, in C++ (`Tests/rules_test.cpp`, without the engine) and in Godot 4.7.2.
- **Web in a real browser**: headless Chrome, by `katana game check` (drawn by the processor) and on the video card of this machine (Intel UHD). Pictures were looked at: people with weapons, bow and crossbow drawn, city with shadows, night with rain, dialogue. The server was asked for files outside the folder, hidden files and another host name, and refused.
- **Unreal, only what needs no engine**: the rules compile without warnings and play the story; every `.glb` in `Import/` is read back and has the skeleton, the animations and the weapon bones the data names; the project file and the Python script parse. The glue (`KatanaWorld.cpp`) passed the syntax check of `g++` only against stand-in headers written from memory of the interface.

Not checked:

- **Unreal itself.** Compiling in the engine, the import script, axes and scale after the import, the picture, the keys and the packaged game were never tried. Expect to fix something the first time; the import script names what is wrong.
- Web in Firefox, Safari and phones, and a pad in any target.
- Whether fights are fun or fair: the automatic player only proves that they can be won.
