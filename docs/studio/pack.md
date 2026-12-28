# Studio: the shared header and the pack format (`.kpak`)

`src/studio/play/play.h` is the only header shared by the parts that run a game: `sim`, `draw`, `see`, `bot`, `actor` and `pack` (tasks T1 to T12 of `docs/studio.md`). It holds the pack records, the state block, the input and the functions between parts. **Frozen on 2026-12-27, format 1.** The sizes are checked at compile time.

**Changing it.** A new section is not a format change: a reader ignores a tag it does not know. Any other change raises `PL_FORMAT` and updates the header, this page and all readers in one commit, made by whoever joins the parts. There is no reader for old formats: a pack is built again.

`src/studio/play/` depends only on the C library, has no command and holds nothing while idle.

## File

Little-endian. Header (32 bytes), section table (32 bytes each, at most 64), then sections, each at a multiple of 256 bytes with zeros between.

| Header | | Section entry | |
|---|---|---|---|
| `magic` | `KPAK` | `tag` | four letters |
| `format` | 1 | `stride` | bytes of one item |
| `nsec`, `reserved` | sections, 0 | `off`, `count` | place, number of items |
| `bytes` | size of the file | `hash` | `pl_hash64` of the section |
| `hash` | `pl_hash64` of the table: identifies the whole content | | |

| Section | Item | Holds |
|---|---|---|
| `MESH`, `PART`, `CLUS` | 48, 32, 80 | a piece; one material at one level of detail; up to 128 triangles and 256 vertices with sphere, cone and the errors for continuous detail |
| `VERT`, `SKIN`, `TRIS` | 32, 16, 3 | vertices of the clusters, joints and weights, indices inside the cluster |
| `MATL`, `TEXT`, `TDAT` | 128, 40, 1 | materials; one entry per distinct image (RGBA8, BC7, BC5); image bytes, smallest level first |
| `SKEL`, `JONT`, `CLIP`, `CKEY` | 16, 96, 24, 32 | skeletons, joints (parent first), clips at a fixed rate, one key per joint and frame |
| `COLL`, `CTRI` | 48, 36 | colliders in whole units, with the scale of the instance applied; their triangles |
| `INST`, `MARK`, `LGHT`, `WRLD` | 72, 32, 56, 88 | what is in the world, named places, lights, sun and limits (`WRLD` exactly one) |
| `RULE`, `STRS` | 1, 1 | rules of the game as JSON; names, ending in zero, offset 0 empty |

Rules: 1 metre is 8192 units (the unit of the mechanics), 1.0 of a quaternion is 2^30, a piece faces +Z. The same input gives the same bytes: no date, path or machine name inside. Unused fields are zero.

`pl_pack_open` maps the file and checks header, table and every index between sections, so a reader needs no range check of its own. It does not look for NaN: the packer must refuse it. `pl_pack_verify` also checks the hash of every section and reads the whole file. `pl_pack_write` writes beside the target and renames.

## State, input, picture

`PlState` is one block without pointers: `memcpy` copies it, `pl_hash` covers all of it. The renderer reads only the header and `PlActor`; the rules area belongs to `sim`. `pl_state_size` was added to the proposal, since the size depends on the pack. A recording is an array of `PlInput`, 12 bytes per step of 1/60 s.

`pl_draw` writes sRGB, ids (instance + 1, 0 for nothing) and depth in metres along the view. The simulation functions (T4) and `pl_draw` (T3) are not written. The header fixes their types: a part writes `PL_API PlStepFn pl_step;` before using or defining the function, and the compiler refuses another signature. The CPU version over the view module is also missing.

## GLB: one reader, one writer

- **Read for the runtime: `src/studio/view/gltf.c`** (`vw_load`). It keeps vertices as in the file, decodes PNG and JPEG, and reads UV transforms, emissive strength, skins, morph targets and cubic keys. It does not read clear coat, specular or anisotropy yet: T1 adds the first two there.
- **Write: `src/studio/geo/glb.c`** (`geo_glb_save`). Its reader is for changing geometry: it merges vertices by position.
- `src/studio/glb.c` only validates parts for the spine. `src/studio/mat/glb.c` puts materials into an existing file. No new reader should be written.

## Stand-in block

`sh tools/standin/build.sh && tools/standin/standin <folder>` writes 80 pieces and 12 skinned people (15 joints, clips `idle` and `walk`) as GLB, plus `scene.json` with 126 instances, a start, a goal and 8 places. 12 distinct textures are repeated inside the files, as in the real assets. The folder has about 70 MB and stays out of git; two runs give the same bytes.

`scene.json` is the input of T1 until the spine writes scenes: `instances` with `id`, `glb`, `pos` (metres), `yaw` (degrees), and optionally `clip`, `actor`, `stair`; `marks` with `id`, `kind` (`start`, `goal`, `place`), `pos`, `radius`.

## Checks

`sh tools/playtest/run.sh`: write, open, compare, 4,000 packs with one damaged byte, cut packs, and one wrong index of each kind.
