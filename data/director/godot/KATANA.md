# @@TITLE@@

A Godot 4.4+ project written by katana from the game project one folder above (`../design/`). Open it in Godot and press play, or `katana game check .` to have it played without a screen.

- `data/`, `assets/` and `scripts/` are written again by every `GameProject(op="build")`. Change the story, the cast and the places with GameThing, GameChapter and GameMission, not here.
- `scripts/extra.gd`, `project.godot` and `main.tscn` are yours: build never touches them once they exist. `extra.gd` has hooks (game started, place opened, mission started and done, every frame) for rules that only this game has.
- `data/game.json` holds the story with every position in metres; `data/*.ground` holds collision and where one can walk or drive.
- `tests/run_tests.gd` is an automatic player: it walks, drives, talks, fights and chooses until the story ends.
- Keys: WASD walk, Shift run, Space jump, C crouch, E talk, take, enter or drive, Esc menu. Fight: left mouse button attacks (again and again makes a combo), right one blocks or aims, Q heavy hit, Alt dodge, Tab next weapon, G throw.
- `scripts/life.gd` moves the people and decides every hit; its numbers (when a hit lands, reach, damage, combos, weapons) are in `data/motion/<id>.json`.
- `scripts/sway.gd` makes the cape, the long skirt and the long hair swing; its numbers and the wind of each weather are in `data/rules.json`, `sway`.
- `scripts/far.gd` swaps people, horses, cars and objects for their lighter copies (`assets/<id>_lodN.glb`) when they are far; distances in `data/rules.json`, `far`.
- To export, add `data/*` to the filter of non-resource files in the export window: the story, the ground and the credits of the maps are there.
