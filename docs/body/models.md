# Bodies: where they come from

No body is drawn by code. A person is made by Blender with the MPFB extension and the MakeHuman assets; an animal, or any other
character, is a realistic model the user already has. Both end as one GLB that the character check
([`check.md`](check.md)) reads and that the clothes module ([`deform.md`](deform.md)) can add to. Stylized packs are not used.

```
katana body make '{"kind":"human","sex":"female","age":45,"outfit":"elegant"}' woman.glb [triangles]
katana body make '{"kind":"dog","model":"my_dog.glb"}' dog.glb
katana body check woman.glb
```

The same requests come from the studio (`ST_MAKER_BODY`, [`architecture.md`](../studio/architecture.md) section 4) and, for people,
from the tool `blender__human` of the plugin.

## People

| Key | Values |
|---|---|
| `kind` | `human`, `man`, `woman`, `child` (8 years unless `age` says otherwise) |
| `sex`, `age` | `male`, `female`; 1 to 90 years |
| `height` | 0.5 to 2.4 m; without it, the usual height for the age |
| `build` | `slim`, `average`, `athletic`, `strong`, `heavy` |
| `ancestry` | `african`, `asian`, `caucasian`, `mixed`: face and skin |
| `skin` | `"#rrggbb"`, replaces the tone of the ancestry |
| `eyes` | `brown`, `brownlight`, `blue`, `deepblue`, `lightblue`, `bluegreen`, `green`, `grey`, `ice` |
| `outfit` | `casual`, `work`, `elegant`, `sport`, `none`, with shoes; a person under 18 is always dressed |
| `top`, `bottom`, `top_color`, `bottom_color`, `pattern` | garments, colours and pattern instead of the ones drawn for the `outfit`; `"list": true` in the plugin prints the names ([generate.md](../studio/generate.md), Clothes) |
| `expression` | `relaxed` (default), `neutral`, `smile`, `laugh`, `serious`, `angry`, `sad`, `surprised`, `tired`: starting weight of the shape keys |
| `seed` | another face and other clothes for the same words; without it, it comes from the request |
| `clothes` | installed pieces by name, instead of `outfit` |
| `texture`, `guides` | largest side of a texture in pixels (default 2048); `true` adds the brow and lash meshes that only mark where strands start, for `docs/studio/generate.md` |
| `wear`, `armor` | pieces of [`deform.md`](deform.md) added over the clothes, with 40% of the triangles |

`plugins/blender/bl_human.py` calls the extension, rebuilds the materials in what glTF can hold, removes skin hidden by clothes,
reduces to the triangle budget, renames the bones to [`rig.md`](rig.md) and sets metres, ground and direction. It carries no
animation, and no hair, eyebrows or lashes: those are strands of the studio (`docs/studio/hair.md`), never a mesh. Without a triangle limit the
person is not reduced. Without Blender, the extension or its assets, the request fails and says what to install.

**Licences.** MPFB is GPL and runs only inside Blender, as a separate program; nothing of it is in katana or in this repository. The
MakeHuman system assets are CC0, and so is what is made with them. Neither is downloaded by katana.

## Animals and other models

`dog`, `cat`, `horse` and `bird` need `"model"`: a `.glb` with a realistic mesh, skeleton and weights (other formats: `blender__convert`).
With `wear`, `armor`, `feathers` or `simulate` the pieces are added; otherwise the file is imported as it is. The note of
the request ends with the result of the check.

An imported model keeps its own bone names. The check and the clothes module find the function of each bone from `extras.role`, or
from the usual naming schemes. Neither creates a skeleton or skin weights for a mesh that has none.
