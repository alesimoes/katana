# Studio: which technique draws what

**Design, 2026-12-27 (owner's request). Built: the choice per part and the comparison (section "Tools"); D, G, V, P, A and
simulated cloth exist on the processor (`techniques.md`, `katana studio-tech`); hair is in `hair.md`.
The tools of D, A, cloth, G, V and P are joined (section "Tools"); clusters and curves on a part are not. No speed is measured.** There is
no single technique: each model, and each part of a model, uses what looks best on it. Most objects mix two or three.

## The techniques

| Code | Technique | Good at | Bad at |
|---|---|---|---|
| T | triangle clusters, millions per scene, continuous level of detail | solid and skinned surfaces, sharp edges, lighting | very thin things, fuzz |
| D | micro displacement over T | pores, stitches, scratches, stone grain in the silhouette | thin parts |
| C | curves rasterized in compute | hair, fur, threads, grass, whiskers | wide surfaces |
| G | Gaussian splats | captured places and distant detail from photos | animation, relighting, collision |
| V | volumes (density grids) | smoke, fog, fire, clouds, dust | hard surfaces |
| P | particles | sparks, debris, rain, spray | continuous surfaces |
| A | analytic layered shading | eyes, water surface, glass, car paint | shape (needs T under it) |

## By kind of thing

| Thing | Main | Added |
|---|---|---|
| Human body and face | T, skinned | D for pores and wrinkles, subsurface skin, C for peach fuzz, A for eyes; teeth and tongue in T |
| Hair, beard, brows, lashes | C | inner mass in T (`hair.md`) |
| Clothes | T, simulated cloth with real thickness at the edges | D for weave, seams and folds, C for loose threads, fringe, wool and fleece |
| Leather, armor | T at high density | D for hammering, scratches and stitching, layered wear (dirt, rust, edge polish) |
| Weapons, tools | T with exact hard edges | D for grip and engraving, A for lenses and lacquer |
| Vehicles | T | A for paint and glass, V and P for exhaust and dust |
| Furry animals | T skinned body | C for fur, mane and tail, A for eyes, D for nose and paws |
| Birds | T body | C for down and barbs, T vanes only for large flight feathers |
| Reptiles, fish | T | D for scales, A for wet shine |
| Ground, rock, buildings | T clusters with streaming | D near the camera |
| Trees and plants | T for trunk, branches and near leaves | C for grass and needles; far trees as G or image based stand ins |
| Far scenery from photos | G | T proxy for collision and shadows |
| Sky, weather, fire | V | P |
| Water | T simulated surface | A for reflection and refraction, P for spray |

## How the choice is made

1. Each asset carries, per part, a **material class** (skin, hair, cloth, metal, fur, foliage, and so on). The class gives the
   default technique from the table above.
2. The default can be changed per asset. The studio renders both options from the same cameras and lights and keeps the one
   closer to the reference picture (path traced or photographed); the owner has the last word on looks.
3. Far levels reduce the count inside the same technique, or move to G or stand ins when the difference cannot be seen.
4. No generated low-poly shapes as game assets.

## Tools

The choice is kept inside the `.glb`, per material, which is what this document calls a part. Import and its copies for distance keep it; other programs ignore it:

```json
"materials": [{"name": "Jacket", "extras": {"katana": {"class": "leather", "technique": "clusters", "also": "displacement,layers"}}}]
```

`class` alone is enough: the technique comes from the table in `src/studio/parts.c`. Without a class, one is guessed from the material's name and marked as a guess.

| Tool | Command | Does |
|---|---|---|
| `StudioParts` | `katana studio parts` | lists the parts with class, technique and triangles; sets class or technique; lists what works now |
| `StudioCompare` | `katana studio compare` | two techniques, or two pictures, against a reference: structural similarity, color error, and the three side by side. Same camera and light for what is drawn here |
| `StudioClusters`, `StudioDisplacement`, `StudioCurves`, `StudioSplats`, `StudioVolume`, `StudioParticles`, `StudioLayers`, `StudioCloth` | `katana studio part <technique>` | one per technique |

**Plug for a technique.** A module offers `{"studio.tech", &X}`, where `X` is a `StTech` (`src/studio/api.h`): its name, a function that makes the data and one that draws a picture from a given camera and light. Nothing else changes:
the tool of that technique starts to work, `StudioParts` lists it as available and `StudioCompare` can draw it. `hair`, `light` and `render` use the same plug for `StudioHair`, `StudioLight` and `StudioRender(quality="final")`.
Until then those tools answer `not available`.

The module `studio_tech` offers six of them (`src/studio/tech/plug.c`, quality numbers in its head). Without `part`, the class of each material says who gets the technique:

| Tool | Writes | Limits |
|---|---|---|
| `StudioLayers` | the `.glb` with the material extensions clearcoat, transmission and ior (eye, glass, water, paint, leather, scales, skin) | a viewer without the extensions shows the base material; `studio generate` applies it by itself |
| `StudioDisplacement` | the `.glb` with the part as real relief (skin, leather, cloth, scales, stone, wood, metal); textures, skeleton and animations kept | at most 800 thousand triangles per primitive: fine grain on a large part is left out and said; shape keys refused |
| `StudioCloth` | the `.glb` with the garment settled on the body, thickness added at open borders; skeleton kept | one pose (the rest pose), not motion in the game; shape keys refused; minutes |
| `StudioSplats` | `.ply` from a `.glb`, light baked in | no training from photos |
| `StudioVolume` | a ready fire, smoke or cloud scene: `.kvol` and picture | not shaped by the description beyond the kind; minutes |
| `StudioParticles` | a picture of sparks or rain | nothing a game plays | The one exception is `clusters` in a comparison: without a renderer, the CPU preview draws the triangles, square and with its fixed light.

The measures say which picture is closer to the reference, not which looks better: the user has the last word.
