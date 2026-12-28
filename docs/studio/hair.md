# Studio: hair

**Design, 2026-12-27. Built from it: styles, guides, strands, inner mass and the CPU reference picture (`src/studio/gpu/`, module `studio_gpu`, `katana studio draw`, tool `StudioHair`), used by [generate.md](generate.md). The drawing on the graphics card is not connected to the command yet, and hair does not move. Nothing was measured.** Methods are cited from memory and have to be checked against the
sources before they are coded. Numbers marked *target* are goals.

## Rule 1 (owner)

**Hair is a mix of triangles and curves** (owner, 2026-12-27, replaces the earlier "never triangles"). Triangles give the
inner mass: a filling layer near the scalp and inside the volume, shaded with the fiber model along the strand direction.
Curves make everything that is seen: outer layer, silhouette, fringe, loose strands, eyebrows, lashes. The mass never
reaches the silhouette and never reads as a card or a helmet, at any level.

## Representation

- A groom is a set of strands; each strand is a chain of control points (cubic, Catmull-Rom) with a radius per point.
- Two sets: *guides* (hundreds, simulated) and *render strands* (*target* 100,000 to 150,000 on a main character), each one
  placed on the scalp and interpolated from nearby guides. Clumping, curl and frizz are applied in the interpolation, so
  straight, wavy, curly and coily hair are parameters of one system.
- Compact storage: quantized points relative to the strand root; render strands are rebuilt on the card each frame.
- Own file block in the game pack. Sources: our generator, or curves imported from Blender (Alembic or glTF line data).

## Drawing

The card has no useful hardware path for lines thinner than a pixel, so strands are rasterized by our compute shaders, which
fits the compute-only Vulkan layer the project already has.

1. Cull strands and segments against the view and the depth of the opaque scene.
2. Split the screen into tiles and bin the segments.
3. Per tile, compute analytic coverage of each segment and blend front to back, stopping when the pixel is opaque.
4. Shade per control point, not per pixel, and interpolate along the strand.

## Light

- Fiber scattering model with the three lobes (reflection, transmission, internal reflection) of Marschner and the later
  energy-conserving form by Chiang et al.; colour from melanin concentration.
- Self shadowing by deep opacity maps (depth layers of accumulated density seen from each light).
- Multiple scattering approximated from the density map; without it light hair looks dark.
- The groom casts shadows on the face and receives them from the body.

## Motion

Position based dynamics on the guides only: inextensible segments, bending toward the styled shape, collision with capsules of
head and shoulders, wind, and a density grid for hair to hair friction and volume. Fixed step, on the card.

## Levels

Every level keeps curves on what is seen. Going down changes how many and how they are lit; the inner mass may take more of the filling.

| Level | Render strands (*target*) | Guides simulated | Shadows and scattering |
|---|---|---|---|
| L0, target of the design | all | all | full |
| L1 | about half, wider to keep the coverage | half | fewer depth layers |
| L2, far away | about a tenth, much wider | few | one density sample |

The 4 GB card is served by optimization (culling, compact storage, shading per point, smaller shadow maps, temporal
reconstruction), not by a lower design target.

## Order of work

1. Groom format and generator, with a CPU reference rasterizer that the card version is compared against.
2. Compute rasterizer: binning, coverage, blending.
3. Fiber shading and self shadows.
4. Guide simulation and collision.
5. Levels, then measurement on this notebook and on any better card available.
