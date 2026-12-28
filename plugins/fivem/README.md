# fivem: a 3D model becomes game files (GTA V, FiveM)

`katana studio fivem` checks a `.glb` and writes the resource (manifest and metas, [`docs/studio/fivem.md`](../../docs/studio/fivem.md)).
The model itself goes into the game as `.yft` and `.ytd`, which third-party programs make. None of them comes with katana, and none
was installed on the machine where this was written: **the export steps below have never been run**. What was run is marked.

| File here | What it does | State |
|---|---|---|
| `export.py` | Blender script: `.glb` with its copies and collision becomes the armature, weights, levels, wheel, solids and textures the game wants; then exports through Sollumz | assembly run (`"dry": true`); export written from the published source of Sollumz 2.9.1, not run |
| `textures.py` | BC1/BC3 compression with mipmaps, `.dds` and `<name>.ytd.xml`; numpy only | run; Pillow and its own reader open the files with the same pixels; not tried in the game |
| `tobinary/` | small .NET program: CodeWalker XML to `.yft` and `.ytd` | not compiled |

## What to install

| What | For | File | Size | Licence |
|---|---|---|---|---|
| Sollumz 2.9.1 | both ways | `Sollumz.zip`, https://github.com/Sollumz/Sollumz/releases/tag/v2.9.1 (Blender 4.2 or newer) | 939,086 bytes | GPL-3.0-or-later |
| szio 1.4.0 | used by Sollumz, which offers to install it | `szio-1.4.0-py3-none-any.whl`, https://pypi.org/project/szio/1.4.0/ | 175,053 bytes | MIT |
| PyMateria 0.2.1 | binary files, **Windows only** | `pymateria-0.2.1-cp313-cp313-win_amd64.whl`, https://static.cfx.re/whl/ (Blender 5.2 has Python 3.13) | not told by the server | proprietary, Cfx.re |
| CodeWalker source | binary files on Linux | https://github.com/dexyfex/CodeWalker, folder `CodeWalker.Core`; brings SharpDX 4.2.0 from NuGet | not checked | **the repository has no licence file** |
| .NET SDK 8 | builds the previous one | https://dotnet.microsoft.com/download/dotnet/8.0 | not checked | MIT |

Sollumz writes `.yft`/`.ytd` directly only where PyMateria exists, and PyMateria is published for Windows only. On Linux it writes
CodeWalker XML, which CodeWalker.Core turns into the binary; no key or file of the game is needed for that.

## Windows

```sh
blender -b --python plugins/fivem/export.py -- "{\"glb\":\"wedge.glb\",\"name\":\"wedge\",\"out\":\"game\",\"format\":\"NATIVE\",\"mass\":3100}"
```

This gives `wedge.yft` and `wedge_hi.yft`. The textures still come out as `wedge.ytd.xml`: use `tobinary`, or open it in CodeWalker.

## Linux

```sh
blender -b --python plugins/fivem/export.py -- '{"glb":"wedge.glb","name":"wedge","out":"game","format":"CWXML","mass":3100}'
export CODEWALKER=/path/to/CodeWalker
dotnet run --project plugins/fivem/tobinary -- stream game/wedge.yft.xml game/wedge_hi.yft.xml game/wedge.ytd.xml
katana studio fivem make wedge.glb -o resources/wedge --name wedge --mass 3100 --stream stream
```

Do not pass `--factory-startup`: Blender would not load Sollumz. Without Sollumz the script assembles the scene, writes
`<name>.blend`, `<name>.ytd.xml` and the `.dds`, says `NOT EXPORTED` and ends with code 3.

## The model it accepts

Nodes named after the bones of the game (`chassis`, `wheel_lf`, `door_dside_f`, `window_lf`...), front at -Z in the GLB, metres. Copies for
distance in `<model>_lod1.glb` to `_lod4.glb`, solids in `<model>_col.glb`. Each material may carry in its extras
`katana: {gta: "vehicle_paint4", layer: "PRIMARY", light_id: 1, gta_collision: "CAR_METAL"}`; without it, `vehicle_generic` and `CAR_METAL`.
`plugins/blender/bl_vehicle.py` writes all of that; `plugins/blender/bl_truck.py` is a full example.
