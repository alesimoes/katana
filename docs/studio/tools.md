# Studio: the tools the model calls

**State on 2026-12-27: built; checked with `tools/tooltest/studio_tools.sh`, without a model. No model has used them yet.**

How to use them, for the local model and for any other agent: the guide, [guide.md](guide.md). Each tool needs a page there; a test asks for it.

The same tools serve other assistants (Claude, ChatGPT, Grok...) through `katana mcp serve --studio`: [mcp.md](mcp.md).

One tool per capability. The model fills arguments; it does not write the code. Each tool belongs to a module (`docs/modules.md`): module off, tool gone. The work runs in another process
(`katana studio ...`), so a fault in a part does not end the conversation. What is not built says `not available:`, writes nothing and names what can be used today.

| Tool | Module | Does | Behind it |
|---|---|---|---|
| `Studio` | `studio` | a whole game from a description: make, status, catalog | `katana studio make` |
| `GameProject`, `GameThing`, `GameChapter`, `GameMission` | `studio_director` | a game project that grows by conversation: city, cast, cars, chapters and missions, checked, played from beginning to end, for Godot, the browser or Unreal ([targets.md](targets.md)), exported as a FiveM resource ([director.md](director.md)) | `katana studio project` |
| `StudioMake` | `studio_make` | any object from one sentence or one photo: picture, 3D, finish, and with `fivem=true` the resource checked and installed ([make-object.md](make-object.md)) | `katana studio make-object` |
| `StudioWear` | `studio_wear` | dresses a person in any garment from words, saves the piece, puts it on another body, exports it ([wardrobe.md](../body/wardrobe.md)) | `katana studio wear` |
| `StudioTest` | `studio` | plays and checks a game folder; engine projects run their own check | `katana studio make`, `katana game check` |
| `StudioCharacter` | `studio_gen` | a finished realistic person from a few plain words, all optional: body, clothes, relief, movement, hair, beard, copies, check, pictures, and with `fivem=true` the FiveM resource, `kind` ped, clothes or both ([generate.md](generate.md)). **Not available** without the module `body`; the first person downloads its data once ([models.md](../body/models.md)). `op=style`: colors of hair and clothes of a photo | `katana studio generate person`, `katana studio import style` |
| `StudioGenerate` | `studio_gen` | the same finish for an object, a vehicle or a scene; it needs a realistic `model` | `katana studio generate` |

| `StudioVehicle` | `studio_vehicle` | a car or pickup modelled by the engine from one sentence, English or Portuguese, and with `fivem=true` the resource checked and installed in the server; no model file: separate doors, lamps, cabin, flames or stripes, bones of the game, copies, collision, pictures ([vehicle.md](vehicle.md)) | `katana studio vehicle` |
| `StudioHorse` | `studio_horse` | a horse from one sentence, with coat, mane, saddle, armor, skeleton and gaits, and with `rider` the movements of a person on that saddle, sword and bow included ([horse.md](horse.md)) | `katana studio horse` |

| `StudioFivem` | `studio_fivem` | a finished FiveM (GTA V) resource from a `.glb`: game files, collision, manifest, metas, read back and checked; vehicles, props, interiors, open-world maps, people and clothes ([fivem.md](fivem.md)) | `katana studio fivem` |
| `StudioMechanics` | `studio`, with `studio_mechanics` on | mechanics, enemy AI, proved levels, balance, or a whole web or Godot project | `level`, `mechanics`, `balance`, `katana game new --mechanics` |
| `StudioParts` | `studio` | material class and drawing technique of each part of a `.glb` ([representation.md](representation.md)) | `katana studio parts` |
| `StudioCompare` | `studio` | two techniques or pictures against a reference picture | `katana studio compare` |
| `StudioDisplacement`, `StudioSplats`, `StudioVolume`, `StudioParticles`, `StudioLayers`, `StudioCloth` | `studio`, with `studio_tech` on | one per technique, chosen by class when no part is given ([representation.md](representation.md)) | plug `studio.tech` |
| `StudioClusters`, `StudioCurves` | `studio` | **not available yet** | plug `studio.tech` |
| `StudioHair` | `studio`, with `studio_gpu` on | another hair for a character that exists: a `.kgroom` and a portrait ([hair.md](hair.md)) | plug `studio.tech`, name `hair` |
| `StudioLight` | `studio` | lights and cameras of a scene: **not available yet**, needs the renderer | plug `studio.tech`, name `light` |
| `StudioModel` | `studio_import` | imports a model whole, with copies for distance; lists defects | `katana studio import` |
| `StudioFinish` | `studio_finish` | any model, also a heavy mesh made from a photo, ready for a game or FiveM: clean, UV, baked textures, copies, collision, scale, pivot, wheels (`finish.md`) | `katana studio finish` |
| `StudioAnimation` | `studio_import` | idle, walk and run on a person; a picture sheet of an animation. Other actions: `StudioMotion` | `import person`, `animation` |
| `StudioScene` | `studio_import` | places a model in a Godot scene. Places come from `StudioWorld`; weather: not available | `import --godot --place` |
| `StudioExport` | `studio_import` | a model to a Godot or Unreal project. A whole Studio game: not available | `import --godot`, `--unreal` |
| `StudioWorld` | `studio_world` | a place to walk in: city, hillside homes, farm, terrain, a building with rooms; your models and textures in it, exact collision ([world.md](world.md)) | the kinds of `world.md` |
| `StudioCity` | `studio_city` | any real place by its name: open map, relief, outlines, measured heights and photos (`op="fetch"` only downloads them) become streets, bridges, water, trees and buildings ([city.md](city.md)) | `city` |
| `StudioEra` | `studio_era` | an invented place of another age, medieval first: castle, village, or one furnished building ([medieval.md](medieval.md)) | the kinds of `medieval.md` |
| `StudioMotion` | `studio_motion` | every movement of a person from one request: gaits, boxing, kicks, capoeira, weapons, ready for the game ([motion.md](motion.md)); gaits of animals and a walk through a scene with collision ([engines.md](../body/engines.md), section 7) | `katana studio life`, the kind `motion`, `katana studio walk` |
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
