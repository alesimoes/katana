# godot: a katana plugin for Godot 4 projects

Lets `katana game` create, check, run and photograph a Godot project without opening the editor. It is a Python 3 program (standard library only) that calls the Godot you installed; it does not include or install the engine.

```sh
katana game setup                                  # links the plugin into ~/.katana/plugins (not needed when katana runs from its repository)
export KATANA_GODOT=/path/to/Godot_v4.x            # only if `katana game engines` does not find it
katana game new mygame --engine godot --title "My game"
katana game check mygame
katana game run mygame main.tscn --frames 300      # one scene, no window
katana game shot mygame --shot screen.png          # last frame of a short run, on a virtual screen
katana game script mygame tools/make_level.gd      # a script that extends SceneTree
```

`check` stops at the first step that fails: import, load every script and scene, `tests/run_tests.gd`, 120 frames of the main scene, a picture. Options: `--no-shot`, `--frames N`, `--timeout S`, and `--display` to use the real screen and video card.

The contract with katana, and what was and was not tested, are in `docs/games.md`, section 8.
