# Finishing a model for a game (`studio finish`)

A mesh made from a photo is one heavy, messy surface: hundreds of thousands of triangles, holes, pieces inside other pieces, no real size, no parts. `katana studio finish` turns it, or any `.glb`, `.gltf`, `.obj` or `.fbx`, into a game asset with one command. It is the module `studio_finish`, in C, on the CPU, with no outside program.

```
katana studio finish chair.glb -o parts --class chair
katana studio finish van.glb -o parts --class van --name van
katana studio finish classes        # the classes, with size, pivot and triangles
```

The agent has it as the tool `StudioFinish(file, class, out, ...)`.

## What it writes

| File | Content |
|---|---|
| `N.glb` | the asset: front at +Z, metres, tangents, one material per kind of surface (`baked_N`, `cutout_N`, `glass_N`), node extras with collision box, mass and wheels |
| `N_lod1.glb` ... | copies for distance (4 for a vehicle, 3 for the rest; fewer when there is nothing left to remove), textures halved at each level |
| `N_col.glb` | collision: convex solids (`-convcolonly` nodes), or the reduced mesh itself for a house or building (`-colonly`) |
| `N.png` | before and after, from the same directions, plus two copies, the collision and a view from below |
| `fivem/` | vehicles with wheels only: the same files with the front at -Z and the bones `chassis`, `wheel_lf`, `wheel_rf`, `wheel_lr`, `wheel_rr` (`wheel_lm1`... for more axles) |

## What it does, in order

1. **Place.** Up, front, size and pivot come from the class: a rifle lies along Z with the pivot at the grip, a chair stands on the ground, a door turns at its hinge. A vehicle gets its yaw squared, the front found from its shape, the length of its class, and its wheels cut out as parts with the pivot at the axle. `--up`, `--front`, `--size`, `--axis` and `--pivot` override.
2. **Look.** The model is seen from 48 directions. A piece nobody sees is dropped, a piece that shows only its back is turned, and a surface seen from both sides becomes double sided. Glass and cutouts are told apart by the alpha of the texture, not by the flag of the material, which generators often set on everything.
3. **Clean.** Weld, degenerate faces, T-junctions, direction, edges with more than two faces, small holes. If more than 6% of the edges are still broken, or the object is a blade or a strap from the 3D network, a new closed surface is made around what can be reached from outside (`--mesh shell` forces it, `--mesh keep` forbids it) and pulled back to the original. Each hole through an object costs triangles that the reduction cannot take back, so when there are more holes than the triangle budget can draw (cane work, mesh, filigree) the small ones are closed: whatever a ball of a growing radius cannot pass through. The report says up to which size. A long thin object (blade, strap) gets a finer grid, up to 900 cells along it; on a sword, knife or axe from the network the burrs of the edge are then smoothed without shrinking the blade. On a mesh from the 3D network, small specks floating around the object are dropped first, before the size and the pivot are taken.
4. **Reduce** by quadric error: it stops when the surface would move more than 0.04% of the size, or at the triangles of the class, which are a ceiling. `--tris` sets an exact number. The report gives how far the surface moved.
5. **UV** without overlap, checked triangle by triangle, then normals and tangents.
6. **Bake** from the heavy mesh, from its textures or from the color, metal and roughness of each vertex (`COLOR_0`, `_METALLIC`, `_ROUGHNESS`, what `katana trellis` writes): base color with alpha, roughness and metal, tangent normal map, emission when there is any. Rays go out and in from each texel and only reach the same part and the same kind of surface. When a new surface was made the directions of the heavy faces are not trusted: the ray comes from outside and the first touch counts. Closed cane work stays in the normal map. The space between UV pieces is filled from the nearest color. Metal from the network comes with the color of the picture, which is what the steel reflected (about 0.1), not how much it reflects; in a game that turns a blade black. The metal of the object is brought to the reflectance of steel (0.52 on average), keeping its drawing; metal that is black by design (average under 0.04, such as a gun) stays. The red channel of the roughness and metal texture is the ambient occlusion. With `--photo cut.png` (the picture the object was made from, with a transparent background) the camera of the picture is found from the outline and the colors; the color of the whole object is corrected to the one in the picture, and the fine drawing of the picture goes on the faces it shows, and mirrored on the other side when the object is symmetric. If the outlines match less than 86% the picture is not used, and the report says so. With `--opaque 1` (a person), points the network made see-through by mistake, which come out black, first take the color of the opaque points around them; otherwise the face is stained and the color table of the photo learns that black is skin. The photo is then pulled onto the features the network drew (a smooth field of small shifts, found by correlation from coarse to fine): the camera only matches the outline, and the eyes, nose and mouth of the network sit a little away from the ones in the photo. With `--carry 1` (people, set by `make-object`) the fine drawing of the photo also covers the surface the photo does not show: small pieces of each material, told apart by the color the network gave them, without their light or color, are mixed over it without repeating (`src/studio/finish/carry.c`). Only a material whose drawing is small and the same everywhere is carried, which is fur: in a piece of it even the calmest corners keep over 54% of the contrast. Creased or stitched leather, cloth and skin stay as the network made them, because their seams would repeat as a patchwork. A hue the picture does not have anywhere (a green heel on a brown boot) is an invention of the network and takes a hue the picture has. Small lone shreds that stand out of the surface (rivets the network tore) are smoothed away; the edge of a flap is a long patch and stays. The network also gives leather and cloth a third of metal, which is noise: on people only what is clearly metal stays metal. For people, how squarely the photo sees a point comes from the depth of the picture and not from the normal of each triangle, so the edge of a jacket over a shirt has no fringe, and a figure with over 2% of broken edges gets a new closed surface (6% for objects). On those textured materials the relief of the network, which is only the steps of its grid, is mostly left out of the normal map.
7. **Copies, collision, files, picture.** A copy uses the same UV while the seams allow it; when they block the reduction it gets its own UV and textures. The farthest copies of a model with many pieces are one closed surface around it, otherwise the pieces fall apart. Every wheel keeps a share of the triangles.

Lines that start with `DEFECT` say what did not work. Look at the picture before using the asset.

## Limits

- The front of a class without a clear shape (chair, statue, sneaker) is a guess from the direction of the file; `--front` fixes it.
- Only wheels are cut out of a fused mesh. Doors, a magazine or a trigger stay fused unless the file has them as nodes; `--parts loose` separates large loose pieces.
- The farthest copies are rough up close: use them only at a distance.
- `katana studio finish lods person-live.glb folder/name` makes `name_lod1.glb` to `_lod3.glb` of a figure that already has its skeleton (40%, 12% and 4% of the triangles). They come from the finished figure: same head, hands and bones in the same order, no animations, because the skeleton of the whole file moves them. The mesh is reduced without its UV, gets a new one, and color, relief and roughness are baked from the figure, one set of pictures for the head and one for the body (`src/studio/finish/far.c`); a head made of layers (face, hair over it, neck skin below) loses what nobody sees from outside, and from the second copy on becomes one surface, without its inner side. Hair made of strands becomes one surface with the color of the strands in every copy. The rest is reduced together: the head counts double and the hands one and a half times, and from the second copy on skin under clothes and teeth are left out. `studio make-object` runs it for every person; the generated games swap them by distance ([targets.md](targets.md), "Copies for distance").
- Lights and reflections painted into the source texture stay in the color map.
- A person or an animal loses the skeleton here: use `StudioModel`.
- Baking is on the CPU, 4 threads; a 4096 texture takes the most time.

## Code and checks

`src/studio/finish/`: `class.c` (classes, direction, scale, pivot), `prep.c` (visibility, cleaning, new surface), `bake.c`, `solid.c` (convex collision), `cmd.c` (the chain and the files), `tool.c`. The mesh operations are in `src/studio/geo` (`docs/studio/geometry.md`), reading and wheels in `src/studio/import`.

`sh tools/tooltest/studio_finish.sh ./katana` runs a small object through everything. `sh tools/finishtest/build.sh <out>` builds only this part, in seconds.
