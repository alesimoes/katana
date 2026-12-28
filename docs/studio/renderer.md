# Studio: the renderer on the card

**Built, 2026-12-27**, in `src/studio/gpu/`: C and our own shaders over Vulkan, loaded at run time, in its own process. Tested on
the software driver and on the RTX 3050 Laptop (one run each, 8 frames, about 120,000 wavy strands, no model on the card):

| Picture | Card time per frame | Wall time per frame | Preparation per pose | Memory |
|---|---|---|---|---|
| 1080 x 1350 | 60 ms, of which hair 48 and surfaces 11 | 68 ms | 1.4 s | 788 MB |
| 700 x 860, after 1.1 s of wind | 41 ms, of which hair 32 and surfaces 8 | 46 ms | 1.4 s | 705 MB |

**This makes pictures, not real time**: a moving groom also pays the preparation (shadows, hair shading, level choice) every frame.

## Use

```
katana studio draw --card 1 --glb person.glb --style wavy --out picture.png
```

| Option | Meaning |
|---|---|
| `--card` | 1 draw with Vulkan, 2 the card or, if it fails, the CPU, 0 the CPU reference |
| `--sheet 1` | six views in one picture: head from the front, side and back, and the whole body |
| `--glb` | a person with a skeleton; without it, a neutral shape with no face |
| `--style` | straight, wavy, curly, coily, back, crop, fade, buzz |
| `--wind`, `--time` | wind in m/s and seconds of motion before the picture |
| `--size`, `--az`, `--el`, `--dist`, `--fov`, `--up` | picture and camera |
| `--frames` | shifted frames averaged into the picture |
| `--lod`, `--error` | levels of detail on or off, and the accepted error in pixels |
| `--check 1` | runs the hair on the CPU and in compute and prints the difference of each step |
| `--show` | 1 inner mass in magenta, 2 hair coverage, 3 clusters, 4 levels |
| `--groom`, `--save-groom` | read or write the hair file |

The agent has the same as `Studio(op="draw", file=..., style=..., out=...)`. When the context of its model lives in RAM, the agent
releases the card first and takes it back afterwards (`src/engine/gpu_suspend.c`).
To test without a card, set `VK_ICD_FILENAMES` to the software driver. `tools/studiogpu/build.sh` builds the renderer alone.
After a shader changes, `tools/genshaders.sh` rewrites `spv.inc`.

## One frame

1. **Choice** (`cull.comp`): clusters of up to 128 triangles, by level, frustum, cone and depth pyramid, in two passes.
2. **Visibility**: cluster and triangle per pixel, with an indirect draw.
3. **Light** (`surface.comp`): textures of the GLB in BC7 and BC5, with only the mip levels the frame asked for; GGX; sun maps with
   a penumbra; the shadow of the hair, including the light the strands scatter forward.
4. **Skin** (`sss.comp`): scattering under the surface, sampled in screen space. Eyes have a refracting cornea, lid shadow and tear line.
5. **Hair**: `hair.md`.
6. **Sum**: frames shifted by a fraction of a pixel.

**Levels** (`mesh.c`): groups of clusters are simplified with their shared border locked, and each keeps an error that only grows
towards the root, so neighbours agree without cracks. Texture sliding over the surface counts as error, not only shape.

## Material classes

Each part has a class (`mat.c`) that picks its techniques from `representation.md`; `klass:<name>` in the name of the material overrides it.
Triangles, curves, and the layers of skin and eye are drawn. **Displacement, splats, volumes, particles, and the layers of cloth and
car paint have a place in the table and no drawing code.**

## Limits

One person per picture, in the pose of the file; no window, no scene, no animation over time, no indirect light beyond the sky term.
