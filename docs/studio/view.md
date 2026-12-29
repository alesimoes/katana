# Studio: looking at what was made

`src/studio/view/` lets katana look at a model file with no other program: a renderer on the CPU, written here, turns a GLB into a picture that a model with vision reads (`Read` on the PNG) and a person opens; or into one HTML page that shows the model in 3D. It follows the maker contract of `architecture.md` (`ST_MAKER_VIEW`, function `view_make`), adds no tool and no command, and needs no graphics card, network or library.

It differs from the other makers in one point: it does not make a part. `out` is a `.png` or an `.html`, never a `.glb`, so its kinds do not belong in a thing's `"look"`.

## Request

| `kind` | Writes | Shows |
|---|---|---|
| `sheet` | PNG | six views: three quarter, front, left, back three quarter, back, top |
| `turntable` | PNG | one full turn, 8 pictures |
| `animation` | PNG | one animation, from the first to the last instant, 8 pictures |
| `page` | HTML | the model inside a page: turn, zoom, play animations, skeleton, same display modes |

| Key | Default | Meaning |
|---|---|---|
| `glb` | required | the model file |
| `views` | per kind | names (`front`, `left`, `back`, `right`, `top`, `bottom`, `three_quarter`, `back_three_quarter`) or `[yaw, pitch]` in degrees. Left is the character's left. `animation` uses the first |
| `mode` | `shaded` | `clay` shape only; `normals`; `uv` checkerboard, magenta where there is none; `wire`; `weights` one colour per bone; `faces` red where a surface is inside out |
| `focus` | whole model | bone or part to frame, with everything below it: `"head"` |
| `bones` | false | draws the skeleton on top |
| `animation`, `time` | pose in the file | name or number, and seconds |
| `frames` | 8, or 24 if moving | 2 to 36 |
| `moving` | false | `turntable` and `animation` write an animated PNG instead of a sheet |
| `plain` | false | no names, no ruler, no ground: only the model, for comparing pictures |
| `tile` | 448 | pixels of one view, 96 to 1024 |

`page` uses only `glb`. The named straight views have no perspective and share one scale, so proportions can be compared between them. A line or grid marks the ground.

`got->note` says in text what a model without vision would miss: size in metres, triangles, how much of the picture is filled, and warnings: surface inside out, weights that do not add to 1 or point to missing bones, an animation that does not move, a model that floats or sinks, images that could not be read. It is 200 characters, so later warnings can be cut; the count is always there.

## How it works

`gltf.c` reads the file and checks every index and size; `pose.c` applies animation, morph targets and skin; `raster.c` finds the nearest triangle of each point; `shade.c` computes colour (metal and roughness, one light with shadow, a rim light, a sky); `sheet.c` writes labels and PNG. Pictures are computed at twice the size and reduced. The light is fixed to the camera, except inside a lit room (below). The same request gives the same bytes, with any number of threads.

**Inside a room**: a free camera inside the model, in `shaded` mode, without `cut`, when the file has point lights (`KHR_lights_punctual`). `light.c` then follows rays through a tree of boxes: shadow of every lamp,
late-afternoon sun and sky through the windows, two bounces of indirect light (filtered, 32 samples for every four points of the picture) and mirrors. Exposure comes from the picture, so brightness cannot be compared between pictures. It is much slower than a view from outside.

## Limits

- Not read: Draco, meshopt, WebP and KTX2 images, points, lines, cameras of the file, directional lights, the cone of spot lights (read as points), a second set of four bones. A file that *requires* one of the unknown extensions is refused; otherwise it is a warning.
- Not drawn: transmission, clear coat, subsurface, reflections of the scene, ambient occlusion other than the one in the material.
- Transparent triangles are sorted by their centre, so ones that cross can be drawn in the wrong order.
- Files up to 512 MB, 8 million vertices per part. The page repeats the whole model inside it, one third larger.
- An animated PNG plays in browsers; some image viewers show only the first frame.

## Checks

```
sh tools/viewtest/build.sh && python3 tools/viewtest/check.py    # models made on the spot, one per feature
tools/viewtest/viewtest fuzz file.glb 400                        # damaged files; build with -fsanitize=address,undefined
```
