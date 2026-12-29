# @@TITLE@@

A Godot 4.4+ project written by katana from the game project one folder above (`../design/`). Open it in Godot and press play, or `katana game check .` to have it played without a screen.

- `data/`, `assets/` and `scripts/` are written again by every `GameProject(op="build")`. Change the story, the cast and the places with GameThing, GameChapter and GameMission, not here.
- `scripts/extra.gd`, `project.godot` and `main.tscn` are yours: build never touches them once they exist. `extra.gd` has hooks (game started, place opened, mission started and done, every frame) for rules that only this game has.
- `data/game.json` holds the story with every position in metres; `data/*.ground` holds collision and where one can walk or drive.
- `tests/run_tests.gd` is an automatic player: it walks, drives, talks, fights and chooses until the story ends.
- To export, add `data/*` to the filter of non-resource files in the export window: the story, the ground and the credits of the maps are there.
