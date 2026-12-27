# Blender conventions for scripts that make models

## Script

- Runs without a window: no `bpy.context.area`, no viewport, no `INVOKE_DEFAULT`. Arguments: `sys.argv[sys.argv.index("--") + 1:]`.
- Start from an empty scene: `for o in list(bpy.data.objects): bpy.data.objects.remove(o, do_unlink=True)`.
- One generator script per model, kept in the project. To change the model, change the script and run it again; do not
  patch the GLB. Put sizes and colours in constants at the top and use a fixed random seed.
- Prefer `bpy.data`, `bmesh` and `from_pydata` to `bpy.ops`. An operator needs the right active object and mode.
- Print one short line per finished part. That is all you see of the run.
- Fail loudly: do not wrap the script in `try/except`.

## Space

- 1 unit = 1 metre. An adult is 1.6 to 1.9, a door 2.1, a table 0.75.
- Z is up. The lowest point is at z = 0 and the model is centred on x = y = 0.
- The front of the model looks at -Y. Its left side is then +X. The exporter turns this into the glTF axes (Y up, front +Z).

## Shape

- Never leave a raw cube or cylinder where the real thing has soft edges: add a Bevel modifier (2 segments, 1 to 3% of the size).
- Build symmetric things as one half with a Mirror modifier.
- Parts that touch must overlap a little, so that no gap shows. Two faces in the same plane flicker: separate them by 1 mm.
- Smooth shading: `mesh.shade_smooth()` for round parts, flat for hard ones.
- Triangle budgets for real-time use: small prop 200 to 2,000; large prop 2,000 to 10,000; character 10,000 to 40,000.

## Material

- Use Principled BSDF and find it by type: `next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")`.
- Only these survive in a GLB: Base Color, Metallic, Roughness, Normal, Emission, Alpha, each a value or an image texture with
  a UV map. Procedural nodes (noise, ramps, mixes) are lost: bake them to an image first.
- Roughness is rarely 0 or 1: skin 0.5, cloth 0.9, painted metal 0.4, plastic 0.35. Metallic is 0 or 1.
- Give each material a name that says what it is. Normal and roughness images use the `Non-Color` colour space.

## Skeleton and animation

- One armature, meshes parented to it with an Armature modifier, at most 4 bones per vertex, weights that add up to 1.
- Each animation is one action in its own NLA track named after it (`idle`, `walk`), 30 frames per second. The last frame of a
  loop equals the first.
- The importer adds a small mesh that draws the bones. It is not part of the model: delete it before exporting again.

## Export

    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_apply=True, export_image_format="AUTO")

With animations add `export_animations=True, export_animation_mode="NLA_TRACKS"`. `export_apply=True` is ignored for meshes with
shape keys: apply their modifiers before.

## Looking at the result

- Look at `front` first. If you see a side or the back, the model faces the wrong way: fix the script, or use convert with
  `rotate_z`.
- Then check, in this order: whole silhouette, proportions between parts, gaps and parts that float, colours, small details.
- For a character also ask for `head`, and for a frame in the middle of each animation (`animation="walk", frame=8`).
- If the picture is not shown to you (a model without vision), do not claim how the model looks. Use the coverage lines and
  `info`, and ask the user to look at the saved picture.
