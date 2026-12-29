# Geometry core

The parts this module generates are test data and placeholders, not game assets: low-poly is out of the studio (asset rule in [studio.md](../studio.md)). Vehicles are the exception, made by another module on top of this core: [vehicle.md](vehicle.md).

`src/studio/geo/` is the geometry module of the game studio (`docs/studio/architecture.md`). It has two users:

- **the model**, through the kinds of its maker (`ST_MAKER_GEO`): it names an object and the program builds the mesh;
- **the code inside this folder**, through the C API in `src/studio/geo/geo.h`, which is the reference for every signature.

**It is the katana module `studio_geo`: it can be on or off.** Its kinds are not in the catalog; they work when a test asks for them by name. `ST_MAKER_GEO` (the function `geo_make`) is its only entry point. The core and the other modules never call a `geo_` function directly: they ask for a part by `kind` and receive a GLB, so everything else keeps working without this folder. Nothing runs and no memory is used until a part is asked for.

It depends only on libc, so a module's isolated test can include `src/studio/geo/all.c` alone.

## Conventions

- Metres, Y up, right-handed, counter-clockwise from outside. The same input always gives the same bytes.
- All functions are `static`, with the prefix `geo_` or `Geo`.
- A function that creates returns a `GeoMesh *` (release it with `geo_free`), or `NULL` with the reason in `geo_err()`. A function that changes a mesh returns 1 or 0.
- **A vertex is a position.** UV, normal and tangent belong to the *corner* (three per triangle). A seam or a hard edge therefore never opens the mesh. Vertices are duplicated only when a GLB is written.
- Colour and skin weights belong to the vertex. The material is one integer per triangle.

## Quick start

```c
GeoMesh *wall = geo_box(4, 3, 0.2, 1);
GeoMesh *door = geo_box(1, 2.1, 1, 1);
GeoMesh *m = geo_bool(wall, door, GEO_DIFF);          /* exact, closed */
geo_unwrap(m, NULL, NULL);                            /* UV atlas in [0,1] */
geo_normals(m, 40);                                   /* smooth below 40 degrees */
geo_tangents(m);
GeoScene *s = geo_scene();
float grey[4] = {.6f, .6f, .6f, 1};
geo_scene_mat(s, "stone", grey, 0, .9f);
geo_scene_node(s, "wall", -1, geo_scene_mesh(s, m, "wall"));   /* the scene owns m */
geo_glb_save(s, "wall.glb");
geo_scene_free(s); geo_free(wall); geo_free(door);
```

Order that works: shape, booleans, `geo_simplify`, UV, normals, tangents, GLB. Booleans, remesh and voxel discard normals, and remesh and voxel also discard UV.

## What each part does

| File | Contents | Notes |
|---|---|---|
| `core.c` | mesh, edge map, transforms, `geo_check` | `geo_check` counts open edges, edges with more than two faces, pinched vertices, flipped neighbours, zero-area and repeated triangles, and (when asked) crossings |
| `cdt.c`, `poly.c` | triangulation with fixed edges; polygons with holes, extrusion (bevel, twist, taper), lathe, sweep, loft | contours that cross are refused, never silently repaired |
| `prim.c` | box, rounded box, plane, spheres, cone, cylinder, capsule, torus, tube, wedge, stairs, height field | all closed except `geo_plane`; they stand on y = 0, except spheres and torus, which are centred. UV: 1 unit = 1 metre, with whole repeats around an axis |
| `bvh.c` | ray, nearest point, box query, winding number, signed distance, crossings | the tree keeps a copy of the positions |
| `boolean.c` | union, difference, intersection, exclusive or; `geo_union_self` | see below |
| `subdiv.c` | plain split, Loop, Catmull-Clark on n-sided faces, creases by angle | |
| `remesh.c` | even triangles (`geo_remesh`), surface of a field (`geo_from_field`), voxel solid (`geo_voxel`) | a field surface is always closed; it is the way to blend organic shapes |
| `simplify.c` | edge collapse by quadric error, levels of detail | keeps only original vertices, so skin weights stay exact; UV seams, hard edges and material borders are kept as lines |
| `uv.c` | charts, conformal flattening, packing; box projection | a chart that folds or overlaps is split and tried again |
| `normal.c` | corner normals by angle and smoothing group, tangents | |
| `repair.c` | weld, T-junctions, orientation, holes, non-manifold edges, crossings, voxel as the last resort | `GeoFix` says what was done |
| `glb.c` | scene (nodes, materials, images, skins, animations), GLB reading and writing | |
| `kinds.c` | the kinds the model asks for | |

## Booleans

Positions are placed on a grid of 2^23 to 2^24 steps along the longest axis. Every decision after that (which side, do they cross, in what order around an edge) is made with integers of fixed size, so there is no tolerance to tune and touching faces, shared edges and equal solids are ordinary cases. Inside and outside come from winding numbers, so an input may have parts that overlap.

- Input must be closed. An open mesh is refused with the place of the first gap; call `geo_repair` first.
- The output is always closed and manifold. Where solids meet only along an edge or at a vertex, positions are duplicated so that each part keeps its own surface.
- Input vertices keep their exact position; material, UV, colour and skin weights are carried from the face they came from. Input vertices are not removed, even when they end up in the middle of a flat face; use `geo_simplify` for that.
- Only the final rounding of new vertices is inexact. The result is searched for crossings, and rebuilt without clean-up if one is found.

## Kinds for the model

`crystal` (`sides`, `count`, `glow`), `rock` (`rough`, `cuts`, `detail`), `crate` (`frame`), `barrel` (`sides`, `hoops`), `pillar` (`flutes`), `tower` (`sides`, `floors`, `windows`, `merlons`, `roof` colour), `wall` (`length`, `height`, `thick`, `doors`, `windows`), `arch` (`open`), `stairs` (`steps`), `coin`, `key` (`teeth`), `gear` (`teeth`, `hole`), `vase` (`neck`, `belly`), `chest`, `terrain` (`cells`, `height`, `hills`, `octaves`), `solid` (`parts`). All take `color`, `metallic`, `roughness`; `crate`, `barrel` and `chest` also take `trim`. No key is required, except `parts` in `solid`:

```json
{"kind": "solid", "color": "#888888", "parts": {
  "body": {"shape": "box", "size": [1, 1, 1]},
  "hole": {"shape": "cylinder", "size": [0.4, 2, 0.4], "at": [0, -0.5, 0], "op": "cut", "color": "#ff0000"}}}
```

Parts are applied in order; `op` is `add` (default), `cut` or `keep`; `at` is the centre of the base and `turn` is in degrees. Shapes: `box`, `round`, `cylinder`, `cone`, `sphere`, `capsule`, `torus`, `tube`, `wedge`, `stairs`.

The part is scaled to the size asked for (a free axis follows the others), simplified if it is above the triangle limit, and written with normals, metric UV (one repeat per metre) and `extras.collision`, whose mass is the measured volume times the density of the kind.

## Limits

- Booleans: details below about one ten-millionth of the size of the pair vanish. Two surfaces almost in the same plane (a gap near that size) give a closed result with needle triangles, and two sheets can be closer than the crossing test can tell apart.
- `geo_remesh`, `geo_simplify`, `geo_subdivide` and `geo_voxel` refuse a flip of a face, but do not search for crossings between distant parts. Run `geo_check(m, 1)` when thin walls face each other.
- `geo_voxel` rounds edges at the size of the cell.
- Tangents are orthogonal and consistent across a chart, but are not bit-identical to those of other baking tools. Bake normal maps with these tangents.
- UV packing uses rectangles, so concave charts leave space unused.
- GLB reading: no morph targets, no compressed geometry (draco, meshopt), no external files, one UV set, cubic animation read as linear. Points and lines are skipped.
- All work runs on one CPU core.

## Test

`sh tools/geotest/build.sh && ./geotest [folder for the GLB files] [part] [repeats]`. It checks invariants, not stored pictures: closed and manifold, no crossings, expected volume and Euler number, the volume identities of the booleans on random, grid-aligned and almost coplanar pairs, search tree against brute force, UV without flips or overlaps, unit normals and tangents, GLB round trip and damaged files, and equal bytes for an equal seed.
