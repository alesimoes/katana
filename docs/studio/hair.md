# Studio: hair

**Built, 2026-12-27**, in `src/studio/gpu/` (module `studio_gpu`; [renderer.md](renderer.md) describes the whole frame and how to run it), used by `StudioHair` and [generate.md](generate.md). Methods are cited
from memory. Numbers marked *target* are goals.

One run on the RTX 3050 Laptop (one sample, 800 x 1000, 120,000 straight strands, an earlier version of the style): 686 ms of card
time for a whole pose, of which 381 ms shading and 246 ms opacity maps, done once per pose, and 27 ms drawing; 501 MB; longest
submission 70 ms. Against the CPU reference: 40.1 dB, mean point difference 0.00003 mm, largest 9.6 mm (a few strands). **A moving
groom is therefore far from real time.** What is still missing is at the end.

## Rule 1 (owner)

(A game that only draws triangles gets another version of the same hair, made on export: `--triangles`, [fivem-ped.md](fivem-ped.md#hair).)

**Every visible hair is a curve, and triangles are only a hidden filling.** The contour, fringe, loose hairs, eyebrows and lashes
are curves from the asset to the pixel, at every distance and quality level: no cards, shells, tubes or strips. Under them there
may be an inner mass of triangles, close to the scalp and in the core of the style, shaded with the same fiber model and the
direction of the strands. The mass must never be seen as a surface: `--show 1` paints it magenta, and no magenta pixel may appear.
An imported character that carries hair as a mesh has that mesh replaced, not drawn.

## Representation

- A groom is a set of strands; each strand is a chain of control points (cubic, Catmull-Rom) with a radius per point.
- Two sets: *guides* (hundreds, simulated) and *render strands* (*target* 100,000 to 150,000 on a main character), each one
  placed on the scalp and interpolated from nearby guides. Clumping, curl and frizz are applied in the interpolation, so
  straight, wavy, curly and coily hair are parameters of one system.
- Compact storage: quantized points relative to the strand root; render strands are rebuilt on the card each frame.
- Own file (`--save-groom`); the block in the game pack is not written yet. Sources: our generator. Planned: curves imported from Blender (Alembic or glTF line data).

## How long hair falls

`sg_fall` (`groom.c`) grows every guide of the parted and combed-back styles as a heavy rod, in steps of about 2 mm. The style gives the numbers, so a
caller only names the style.

- **Weight and stiffness** (`grav`, `bend`): the direction turns down within a radius of `bend` metres: straight bends soonest, curly last.
- **Layer** (`vol`): the thickness the hair may have over the head. Hair rooted higher lies on top. A damped spring holds the guide at
  that height, so it follows the skull and is pulled back when it stands off.
- **Collision** with head, shoulders and clothes removes only the part of the direction that goes into the body; it adds no outward speed.
- **Face**: guides pass over the temple and come down by the ear, so the face is free from the front and in profile.
- **Parting**: slightly irregular, and it ends at the crown; behind it the hair fans down.
- **Locks in two levels**: strands close into small locks and those into about nine times fewer large ones, tighter toward the tip.
  Waves share their phase inside a large lock. Strands thin at the tip; `frizz` is per style.

- **At the parting** hair is born lying down (`by`), and a lock only gathers strands that fall to the same side, so nothing is pulled across it.

Short cuts shrink gradually to the nape and lie on the skull behind the crown. Collision there only turns the direction along the skin:
pushing the point outward made every short hair stand up.

## In a game

Another engine does not read `.kgroom`. `katana studio draw --glb person.glb --groom person.kgroom --bake game.glb [--lines 9000]` puts the hair into the model of the game: a part of the
strands (hair, beard, brows, lashes) as lines one pixel wide, so what is seen is still a curve, over the inner mass and the scalp under them, in triangles. It follows the
head, and below the chin the chest. Hair that passes the chin also gets 6 chains of 4 bones (`hair_c_e`), and swings in the game ([motion.md](motion.md)). A game project does this for everyone by itself.

**Skin under the hair** (`paint.c`): a game has far fewer strands than ours, and clean skin showed between them. So every strand of the groom, not only the ones the game draws, leaves its
first millimetres in the color texture of the skin, at its real width, in its place and direction. That is the shade under a beard, the eyebrows and the hairline; a stubble is almost only this.
Loose strands go over it. `--bake` does it in the skin of the game model, and the FiveM exporter gets the same picture with `--paint`. A skin without a color texture is left as it is.
Lashes, eyebrows and stubble are transparent lines: a line is always one pixel wide, many times a lash, and opaque ones looked like a black stroke.
Lashes are a little darker than the hair, so they are brown on blond and gray people, not black on everyone. Gray hair is a mix of dark and light strands, not one middle tone.

## Styles, length, beard

`straight wavy curly coily braids back crop fade buzz none`. `--length` (metres) changes the length of the first five and of `back`. `none` leaves a bald head
with brows and lashes.

- **Braids** (`sg_braids`): the scalp is split into about 125 squares. The hair of a square runs along the skin to its middle, where a braid of three legs
  starts and falls as a guide does. A leg is a row of short guides joined end to end, because one guide has too few points for the turns, and a strand is the
  guide plus a fixed offset. Braids do not swing with the wind, and they are not kept from crossing each other.
- **Beard** (`sg_beard`, `--beard stubble|short|full|goatee|mustache`): curves born on the skin of the face, with the density that `body/human_make.c` writes per
  vertex on the base mesh, where the place of the mouth, jaw and neck is the same for everyone. A model of your own has no such guide and gets no beard.
  The mustache comes down past the corners of the mouth into the beard; ears and earlobes stay clean. The skin under a beard is shaded like the scalp
  (`sg_beard_cover`, counted from the roots), and a light hair gets a beard somewhat darker and warmer than the hair: in the same colour, light strands over light
  skin looked like sprinkled salt. In the game version (`--bake`) it has up to 24,000 lines over the painted skin, and a full beard also has a hidden core in the volume that
  stands away from the skin. Only a skin without a color texture gets the older core, the covered skin raised under the strands. Hair colour there is fitted to how each
  colour looks from afar (`sg_hair_mat`), because the absorption of one strand alone turned brown and red into dark blonde.

## Hairline

`sg_density` says how many strands are born at a place. Toward the forehead and temples it falls over a wide, irregular band with a long
thin tail. Most strands in that band are baby hairs (`sg_baby`): 1 to 7 cm, thinner, less combed and outside the locks. The scalp under
the roots is darkened and has almost no shine, so it does not read as a stripe.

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
- Hair that lies flat hides behind itself, so the strand count for scattered light saturates (`SG_NSAT`) and the scattered lobes are wider
  than one fiber's. This is a correction by eye, not a physical model: without it a settled style turned almost black.
- Self shadowing by deep opacity maps (depth layers of accumulated density seen from each light).
- Multiple scattering approximated from the density map; without it light hair looks dark.
- The groom casts shadows on the face and receives them from the body.
- Hair takes sky light from the skin and clothes near it; the effect fades with distance (`SG_FAR`), so long hair does not darken the whole chest.
- The portrait sets its exposure from the skin tone, partly: light skin does not wash out and dark skin does not disappear.
- Gray and white hair have little pigment and a small negative yellow term: a neutral gray, tuned by eye.

## Motion

Position based dynamics on the guides (`sim.c`, `shaders/sim.comp`): segments that do not stretch, return to the styled shape, wind
with gusts, and collision with the distance field of the body. Fixed step of 1/120 s. The strands are interpolated again from the
moved guides. Hair to hair friction and head motion as an input are not built.

## Levels

Every level keeps curves on what is seen. Going down changes how many and how they are lit; the inner mass may take more of the filling.

The count falls continuously with the projected width of a strand, and the width grows by the same factor, so the coverage is kept.
Fewer simulated guides and fewer shadow layers at a distance are not built.

The 4 GB card is served by optimization (culling, compact storage, shading per point, smaller shadow maps, temporal
reconstruction), not by a lower design target.

## Missing

1. Speed: shading and opacity maps for a moving groom, today redone in full for each pose (figures of the whole frame in `renderer.md`).
2. Curves imported from other programs, and the block in the game pack.
3. Hair to hair friction, head motion, and an inner mass built on the card (today the CPU builds it for each pose).
4. Fewer guides, points per strand and shadow layers at a distance.
5. Looks: one cut each of `crop` and `fade`; the parted styles have one hem and no fringe.
