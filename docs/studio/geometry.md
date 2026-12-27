# Geometry core

`src/studio/geo/` is the geometry module of the game studio (`docs/studio/architecture.md`). It serves two callers:

- **the model**, through the kinds of its maker (`ST_MAKER_GEO`): it names an object and the program builds the mesh;
- **the other modules**, through the C API in `src/studio/geo/geo.h`, which is the reference for every signature.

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
