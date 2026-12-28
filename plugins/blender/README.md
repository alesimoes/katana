# blender: a katana plugin to make 3D models

A local MCP server (Python 3, standard library only) that gives the agent Blender without a window. Nothing from it is
compiled into katana, and Blender itself is not included: install it, or unpack the official archive anywhere. Nothing leaves
the machine.

| Tool | What it does |
|---|---|
| `blender__run` | runs a `bpy` script (a file, or short code) and returns what it printed, or the exception with the script line and, for known API changes, the fix |
| `blender__photo` | renders views of a model on one sheet, saves it and returns the picture, so a model with vision sees it |
| `blender__convert` | reads GLB, glTF, FBX, OBJ, STL, PLY or .blend; sets height in metres, ground, direction, triangle count; writes GLB, FBX, OBJ, STL or .blend |
| `blender__info` | size in metres, triangles, materials, textures, bones, animations and warnings of a GLB, read directly, without opening Blender |
| `blender__human` | a realistic person as a GLB: sex, age, height, build, face, skin, outfit; textured, with a skeleton (needs MPFB, below) |
| `blender__job` | waits for a long job, lists jobs, cancels one |

## Install

Run from the katana repository root:

```sh
katana mcp add blender --env KATANA_BLENDER=/path/to/blender -- python3 "$PWD/plugins/blender/server.py"
mkdir -p ~/.katana/mcp ~/.katana/skills
cp plugins/blender/card.md ~/.katana/mcp/blender.md
ln -s "$PWD/plugins/blender/skill/blender-model" ~/.katana/skills/blender-model
katana mcp test blender
```

Leave out `--env ...` when `blender` is on PATH. Keep the folder `plugins/common` beside this one. To remove it:
`katana mcp remove blender` and delete the link.

Then ask for a model, or use `/blender-model name=chair a wooden kitchen chair`.

## People: the MPFB extension

`blender__human` (and `katana body make`) needs two more things in Blender, installed by you:

1. the extension **MPFB** (Preferences, Get Extensions, search "MPFB"). It is GPL and stays inside Blender: this plugin only calls it;
2. the asset pack **MakeHuman system assets** (CC0), loaded from the MPFB panel.

`bl_human.py` contains no mesh, texture or code of either. Hair, eyebrows and lashes are left out on purpose: they are strands of the
studio ([`docs/studio/hair.md`](../../docs/studio/hair.md)), never a mesh. `blender__human(list=true)` shows the installed clothes and skins. The keys are in
[`docs/body/models.md`](../../docs/body/models.md). Without these two, the tool says so and the others keep working.

## Vehicle: a script to run

`bl_truck.py` models an angular electric pickup, black with flames on the sides, by code: panels, doors, glass, lamps, wheels, simple interior, with the bones
of the GTA V vehicle, copies for distance and collision. It is not a tool of the server; `blender__run` or the command line runs it:

`blender -b --factory-startup --python plugins/blender/bl_truck.py -- '{"out":"folder","name":"wedge","shots":["front34","side","rear34"]}'`

`bl_vehicle.py` has the pieces for another vehicle (sheet, box, loft, tube, tire). What to do with the result: [`docs/studio/fivem.md`](../../docs/studio/fivem.md).

## Settings

| Variable | Meaning | Default |
|---|---|---|
| `KATANA_BLENDER` | full path of the program | `blender` on PATH |
| `KATANA_BLENDER_THREADS` | processor threads for rendering | half of them |
| `KATANA_BLENDER_NICE` | priority, 0 to 19 (19 yields the most) | 10 |
| `KATANA_BLENDER_TIMEOUT` | seconds before a job is stopped | 1800 |

## Behaviour to know

- One Blender at a time per session: a second request is refused with the id of the job that is running.
- A call returns within the client's limit (`KATANA_MCP_TIMEOUT`, 60 s by default). A longer job goes on, and `job` waits for it.
  Jobs end with the session.
- `run` executes any Python with your user's rights, as the agent's `Bash` tool does. It uses your Blender preferences, so
  your extensions work, and so does `human`; `photo` and `convert` use factory settings. Scripts embedded in .blend files are not run.
- `photo` renders on the processor (Cycles), with neutral light and an orthographic camera. It is a check, not a beauty shot.
- `photo` shows the picture only when the language model has its vision projector loaded. Otherwise the agent gets the path and,
  per view, how much of the frame the model covers and its mean colour.

## Test

`python3 plugins/blender/test/test.py` checks the server with a stand-in for Blender. With `--real /path/to/blender` it also
builds, converts and photographs one tiny model, and makes one person when MPFB is installed.
