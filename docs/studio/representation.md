# Studio: which technique draws what

**Design, 2026-12-27 (owner's request). D, G, V, P, A and simulated cloth exist as reference pictures on the processor
(`techniques.md`, `katana studio-tech`); hair is in `hair.md`. No speed is measured.** There is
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
