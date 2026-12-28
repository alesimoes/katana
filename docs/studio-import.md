# Studio import: models from outside become game parts

`katana studio import` takes a 3D model made elsewhere (Tripo, Blender, a store) and delivers a part that a game can use: a person
with a skeleton that walks and runs, a vehicle whose wheels turn and steer, or a clean, reduced object. The output goes to a Godot 4
or Unreal 5 project, or stays as a GLB that the Studio's own engine reads. Everything is C, in `src/studio/import/`, without
external programs and without a model running.

```sh
katana studio import person  hero.glb  -o parts --height 1.80 --godot mygame --place main.tscn --at 3,0,0
katana studio import vehicle car.glb   -o parts --class hatch --godot mygame --place main.tscn
katana studio import model   crate.obj -o parts --height 0.8
katana studio import check   parts/hero.glb person
katana studio import --help
```

**Every triangle is kept.** `<name>.glb` is the mesh of the file, whatever its size, with its UV, normals, vertex colours and bone weights; only what cannot be drawn
(broken coordinates, triangles without area) is left out, and the report says so. For the distance there are three smaller copies, with about 50%, 20% and 8%
of the triangles (`--lods 0` to `5`). `--tris N` reduces the main file too, only when you ask. The number parameters of the glTF material extensions
(specular, clearcoat, anisotropy, ...) are kept; their textures, a second UV set and more than four bones per vertex are not, and the report says so. Shape keys (morph targets) of a glTF are kept, up to 400.

Each run writes `<name>.glb`, `<name>_lod1.glb`, `<name>_lod2.glb`, `<name>_lod3.glb` and `<name>.png` (a sheet with several views, back faces in red), then
reads the GLB again from the disk and lists its defects. Look at the picture: the check measures, it does not judge beauty.

It is the module `studio_import` (`docs/modules.md`): `katana module off studio_import` turns it off, `KATANA_WITHOUT=studio_import` leaves it out of the build. For the Studio's builder it announces the kinds `import_person`,
`import_vehicle` and `import_model` (`ST_MAKER_IMPORT`). It does not run on Windows yet.

## What it reads

| Format | Read | Not read |
|---|---|---|
| glTF, GLB | mesh, materials, textures, skeleton, animations | Draco and meshopt compression: refused with an explanation |
| OBJ + MTL | mesh, materials, color and normal textures | |
| FBX, binary 7.x | mesh, materials, textures (also embedded), units, up axis | skeleton and animations (it says so); text FBX |

External files are only opened inside the folder of the model. The common result is metres, Y up, facing +Z, origin on the ground.

## Person

1. The mesh stays as it is; closed pieces that are inside out by mistake are turned. Loose crumbs, faceted normals and repeated triangles are cleaned only in
   the distance copies and with `--tris`.
2. A skeleton of 22 joints is placed from the shape alone, and each vertex gets up to four weights by distance measured *through the
   body*, so that an arm near the hip does not pull it. If the file already has a skeleton with known bone names, it is kept
   (`--rig new` replaces it). Bones have the names of Godot's humanoid profile, or of Unreal's mannequin when only `--unreal` is given.
3. `idle`, `walk` and `run` are made for that body. The planted foot is held to the ground by inverse kinematics, and the game code
   moves the character at the speed of the feet.

`--realistic` moves the proportions towards an adult's and derives relief and roughness from the color texture, so that skin does not
look like plastic. **It does not make a new face, eyes, mouth, hair strands or fingers**: a stylized head stays stylized. For a
realistic human, build the character with the Studio's own bodies instead (see below).

It works best with a model standing in an A pose, arms away from the body, legs apart. A model in the middle of a step, with a skirt,
or holding an object against an arm gets a worse skeleton; the report says when joints were placed by proportion.

## Vehicle

The wheels are searched from the side as circles that touch the ground and whose tread faces outwards. A wheel that is a separate piece is
moved whole. In a single fused mesh, which is what generators usually deliver, the wheel is cut out of the body and the hidden part is
closed with a dark filler. Result: nodes `body`, `wheel_fl`, `wheel_fr`, `wheel_rl`, `wheel_rr` (`wheel_f`, `wheel_r` on two-wheelers),
each with its origin on the axle, and `extras.vehicle` with position, radius, width, steering and drive for our own engine.

The front is guessed from the mirrors or handlebar, then from the cabin; when it is not clear the report says so and `--front -z` turns
it. Generators do not know real sizes: pass `--class` or `--length`. The front wheel of a motorcycle steers, the fork does not.

## Godot and Unreal

- **Godot 4**: `models/<name>/` receives the GLB, a scene and a script. Person: `CharacterBody3D`. Car: `VehicleBody3D` with one
  `VehicleWheel3D` per wheel. Two-wheeler: a simple ride that leans and does not fall. `--place` adds an instance to a scene that exists and
  leaves the rest of it as it was. The arrow keys drive; set `player` to false to drive from other code.
- **Unreal 5**: the GLB (a vehicle becomes a skeletal mesh with one bone per wheel), an import script for the editor and C++ classes
  (`ACharacter`, or `AWheeledVehiclePawn` of Chaos Vehicles). **These files were never compiled or run**: there is no Unreal on the
  development machine. Expect to adjust them.

## From a photo of a car

`katana studio import photo car.jpg` checks the size, the sharpness and the background and prints the next step, the
`tripo__image_to_model` tool of the [Tripo plugin](../plugins/tripo/README.md). That service is paid, receives the picture, and asks you
before each request. Then use `vehicle` on the file it returns.

## From a photo of a person: style only

The photo is a reference of **style** (hair, colors, clothes, accessories). It never serves to remake the person.

```sh
katana studio import style photo.jpg -o style.json          # measures colors; you or the agent fix the words
katana studio import character style.json -o character.json # an invented adult who wears that style
```

How this is held:

- The band of the face is skipped when colors are measured.
- The style file only takes words from closed lists. A face, a name, a likeness, a photo or free text is refused.
- Body, age, height, skin and facial features come from your options or from the seed, never from the photo.
- The photo is not copied, its path is not written anywhere, and it is not sent. The Tripo plugin refuses `subject: person`.

The bands assume one person, standing, whole (`--framing waist` for half); with another framing part of the face could fall inside a
band, which would only spoil a color. The words are filled in by whoever looks at the photo, and neither program can know that a
picture sent as "drawing" is a photo of someone.

`character.json` has two ways out: `studio`, the description for the Studio's own bodies (free, on this machine), and `text_to_model`, a
text for `tripo__text_to_model` (paid; only the text leaves). Hairstyles and clothes that our bodies do not have are mapped to the
nearest one (a hoodie to a jacket, braids to long hair); the text keeps the original words.

## A local model for image to 3D

The question was whether an open-weights model could replace the paid service on a card with 4 GB. Read on 2026-12-27 on the projects' own
pages; no weights were downloaded and nothing was run.

| Model | License | Memory stated by the authors | Output |
|---|---|---|---|
| [TripoSR](https://github.com/VAST-AI-Research/TripoSR) | MIT, code and weights | about 6 GB | vertex colors or a baked texture |
| [Stable Fast 3D](https://github.com/Stability-AI/stable-fast-3d) | Stability AI Community License: free up to US$ 1M of yearly revenue; gated | about 6 GB | UV texture, material values |
| [Hunyuan3D-2 mini](https://huggingface.co/tencent/Hunyuan3D-2mini) | Tencent community license: not valid in the EU, the UK and South Korea | 6 GB shape, 16 GB with texture | shape, texture in a second model |
| [TripoSG](https://github.com/VAST-AI-Research/TripoSG) | MIT | 8 GB or more | shape, no texture mentioned |
| [TRELLIS.2](https://github.com/microsoft/TRELLIS.2) | MIT; some dependencies have their own license | 24 GB or more | GLB with PBR materials |
| [Pixal3D](https://github.com/TencentARC/Pixal3D) | code MIT; license of the weights not stated on the page | not stated | |

None states that it fits in 4 GB. **TripoSR is the only realistic candidate**: its license is permissive and its file is 1.68 GB in 32-bit floats,
so about half in 16 bits. Running it in 4 GB would need the stages one at a time and the field evaluated in blocks; that is an
expectation, not a measurement. Its quality is that of 2024: soft shapes, a poor back side, wheels fused to the body.

What the engine would need, from [the paper](https://arxiv.org/html/2403.02151v1):

1. an image encoder (ViT, 12 layers, 768 channels, 16-pixel patches at 512 x 512);
2. a transformer of 16 layers, 1024 channels, with cross-attention to the image, over 3 x 32 x 32 tokens;
3. a transposed convolution that takes them to three planes of 64 x 64 with 40 channels;
4. sampling of the planes and a small network (10 layers of 64) for density and color;
5. marching cubes, and color baked to a texture;
6. background removal, with a model whose license allows it;
7. a converter for the weights.

The attention, convolution and image pieces exist in `src/render/`; 3, 4 and 5 are new. The importer here already does what comes after:
cleaning, reduction, skeleton, wheels.

## What was tested

- `katana studio import selftest`: generated shapes with known joints and wheels, OBJ, 400 damaged GLB files, the style rules, the
  exported files. It also runs under the address and undefined-behavior sanitizers through `tools/importtest`.
- Skeletons against about 40 characters whose real skeleton is known: joints off by 3 to 6 cm on average for a height of 1.75 m, up to
  13 cm at a shoulder. The last adjustments were compared on 9 of them.
- Wheels against 15 vehicles whose axles are known: all wheels found; wheelbase within 1 cm on the 14 compared.
- One car and one motorcycle fused into a single shell, as a stand-in for generated models.
- FBX and OBJ written by Blender.
- Godot 4.7.2, headless and with a picture: two cars, a bus and a motorcycle rest on the ground within 1 mm, accelerate (28 m in 4 s for
  the cars), steer, brake and stay upright; the person walks at the speed of the clip. In that run one of the cars was the fused shell.
- **Not tested**: a real file from the Tripo service, Unreal, a photograph of a real person, FBX from programs other than Blender.
