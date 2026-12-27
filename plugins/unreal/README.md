# unreal: a katana plugin for Unreal Engine 5 projects

Lets `katana game` create, check and run an Unreal project from the command line, and run Python scripts of the editor. It is a Python 3 program (standard library only) that calls the engine you installed; it does not include or install the engine.

**It has never run with a real engine.** It was tested only with a stand-in (`test/fake_engine.sh`); expect to adjust options and error patterns on first use.

```sh
katana game setup                                  # links the plugin into ~/.katana/plugins (not needed when katana runs from its repository)
export KATANA_UNREAL=/path/to/UnrealEngine         # the folder that contains Engine/, or UnrealEditor-Cmd itself
katana game new mygame --engine unreal --title "My game"
katana game check mygame                           # project file, rules tests, C++ build, blueprints
katana game script mygame Content/Python/build_map.py --editor     # builds the main map
katana game run mygame --seconds 60                # the game without a picture, stopped at the limit
katana game shot mygame --shot screen.png          # needs the video card: free the language model first
```

The editor needs many gigabytes of memory: do not run it while a language model is loaded on a small machine. `script` without `--editor` uses the faster commandlet, which has no editor windows. The Python and editor scripting plugins must be enabled in the project; the skeleton enables them.

The contract with katana, and what was and was not tested, are in `docs/games.md`, section 8.
