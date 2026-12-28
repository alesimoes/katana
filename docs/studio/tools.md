# Studio: the tools the model calls

**State on 2026-12-27: built; checked with `tools/tooltest/studio_tools.sh`, without a model. No model has used them yet.**

One tool per capability. The model fills arguments; it does not write the code. Each tool belongs to a module (`docs/modules.md`): module off, tool gone. The work runs in another process
(`katana studio ...`), so a fault in a part does not end the conversation. What is not built says `not available:`, writes nothing and names what can be used today.

| Tool | Module | Does | Behind it |
|---|---|---|---|
| `Studio` | `studio` | a whole game from a description: make, status, catalog | `katana studio make` |
| `StudioTest` | `studio` | plays and checks a game folder; engine projects run their own check | `katana studio make`, `katana game check` |
| `StudioCharacter` | `studio` | a realistic person, through the module `body` and Blender with MPFB. **Not available** in a build without that module. `op=style`: colors of hair and clothes of a photo | `katana body make`, `katana studio import style` |
| `StudioMechanics` | `studio`, with `studio_mechanics` on | mechanics, enemy AI, proved levels, balance, or a whole web or Godot project | `level`, `mechanics`, `balance`, `katana game new --mechanics` |
| `StudioParts` | `studio` | material class and drawing technique of each part of a `.glb` ([representation.md](representation.md)) | `katana studio parts` |
| `StudioCompare` | `studio` | two techniques or pictures against a reference picture | `katana studio compare` |
| `StudioClusters`, `StudioDisplacement`, `StudioCurves`, `StudioSplats`, `StudioVolume`, `StudioParticles`, `StudioLayers`, `StudioCloth` | `studio` | one per technique: **not available yet** | plug `studio.tech` |
| `StudioHair` | `studio` | **not available yet** ([hair.md](hair.md)) | plug `studio.tech`, name `hair` |
| `StudioLight` | `studio` | lights and cameras of a scene: **not available yet**, needs the renderer | plug `studio.tech`, name `light` |
| `StudioModel` | `studio_import` | imports a model whole, with copies for distance; lists defects | `katana studio import` |
| `StudioAnimation` | `studio_import` | idle, walk and run on a person; a picture sheet of an animation. Other actions are not made | `import person`, `animation` |
| `StudioScene` | `studio_import` | places a model in a Godot scene. Terrain, vegetation and weather: not available | `import --godot --place` |
| `StudioExport` | `studio_import` | a model to a Godot or Unreal project. A whole Studio game: not available | `import --godot`, `--unreal` |
| `StudioMaterial` | `studio_materials` | a PBR material on a model or alone | `material`, `ground`, `card`, `atlas` |
| `StudioPhysics` | `studio_physics` | shatter, collapse, splash, smoke, sparks, baked in a `.glb` | the maker, without its simple car and jointed body, which are for tests |
| `StudioSound` | `studio_audio` | sound effects and instrumental music | the ten kinds of [audio.md](audio.md) |
| `StudioRender` | `studio_view` | preview pictures and a 3D page. `quality=final`: not available yet (plug `studio.tech`, name `render`) | the four kinds of [view.md](view.md) |

`StudioPhysics`, `StudioSound`, `StudioMaterial`, `StudioRender` and most of `StudioMechanics` go through one command, which makes a single file and checks it:

```
katana studio part <kind> <file> [JSON | @file]
```

The argument object is the maker's description, so keys that the schema does not list (`weight`, `bpm`, `drops`...) still work. `file` becomes `glb` or `on`, the name the maker uses.

To make an unavailable tool real, a module offers the implementation in the plug `studio.tech` (`StTech`, `src/studio/api.h`); no tool has to be edited. The answer `not available` must disappear only when the thing works.
