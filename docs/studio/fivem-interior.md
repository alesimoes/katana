# Studio: what a FiveM interior (MLO) needs

**State on 2026-12-28.** Research only, from public pages. No exporter for this exists, nothing was opened in the game or in FiveM, and no
file of another project was saved or copied. Items marked **unconfirmed** come from a single community page, or the sources disagree.

## Files of one interior

| File | Holds |
|---|---|
| `.ytyp` | `CMapTypes`: the archetypes. One per model (shell, door, prop) and one `CMloArchetypeDef` for the interior: entities, rooms, portals, entity sets |
| `.ymap` | `CMapData` with one `CMloInstanceDef`, which places the interior in the world |
| `.ydr` (or `.ydd`, `.yft`) | drawables: the shell, the exterior, the doors; textures in `.ytd` or embedded |
| `.ybn` | collision of the interior, separate from the drawables; a second one for the outside if the world collision changes |
| `_manifest.ymf` | ties the interior to its `.ybn`; CodeWalker generates it. Without the collision the player falls through [4] |
| `fxmanifest.lua` + `stream/` | `this_is_a_map 'yes'` [8]; one `data_file 'DLC_ITYP_REQUEST'` for each `.ytyp` [9] |
| `interiorproxies.meta` | order of the interior proxies; without it parts may not show from outside [4] (**unconfirmed**) |

A streamed file above 16 MiB crashes the client [4] (**unconfirmed**): a large shell has to be split.

## The interior archetype (`CMloArchetypeDef`)

**Entities** (`CEntityDef`): archetype name, position in the interior's own space, rotation quaternion, scale (the game's own maps use 1 [4]),
draw distance (`lodDist`), flags. They live in the `.ytyp`, not in the `.ymap` [1]. Each entity belongs to a room or to a portal (doors and
windows belong to the portal of their opening).

**Rooms** (`CMloRoomDef`): name, box (min and max), flags, timecycle modifier (the look of the light inside), portal count, indices of the
entities it holds [4]. **Room 0 is `limbo`**, the outside world, with the box of the whole interior [1][4]. At most 31 rooms [4].

**Portals** (`CMloPortalDef`): four corners in one plane, `roomFrom`, `roomTo`, flags, indices of the attached entities [4][5]. At most 255, and
a warning above 30 per room [4]. A door or window to the street goes from the interior room to limbo [1][7]. **Corner order is unconfirmed**:
one guide says anticlockwise seen so the normal points to the destination, another gives different orders for inside and outside [7]; the
exporter must be checked against the arrow that Sollumz or CodeWalker draws.

**Entity sets** (`CMloEntitySet`): named groups that a script turns on or off (furniture variants) [4]. Not needed for a first house.

### Flags

Bit positions as named in Sollumz [3] (bit 0 = value 1):

| Set | Bits |
|---|---|
| Portal | 0 one way, 1 link interiors, 2 mirror, 3 no timecycle modifier, 4 expensive mirror, 5 low LOD only, 6 hide when door closed, 7 to 10 mirror options, 11 and 12 water surface, 13 light bleed |
| Room | 0 freeze vehicles, 1 freeze peds, 2 no directional light, 3 no exterior lights, 4 force freeze, 5 reduce cars, 6 reduce peds, 7 force directional light, 8 do not render exterior, 9 mirror potentially visible |
| Interior (MLO) | 8 subway, 9 office, 10 allow run, 11 cutscene only, 12 LOD when locked, 13 no water reflection, 15 has low LOD portals |

## Placement (`CMloInstanceDef` in the `.ymap`)

It is a `CEntityDef` (archetype name = the interior's, position, rotation, draw distance) plus `groupId`, `floorId`, `defaultEntitySets`,
`numExitPortals` (portals that reach limbo) and `MLOInstflags` [6]. The map needs its streaming extents computed [1]. A draw distance of 0, or
the priority `PRI_OPTIONAL_LOW`, means it never appears [4]. **Unconfirmed:** whether the rotation here is stored as is or conjugated [10].

## Collision (`.ybn`)

`BoundComposite` > `BoundGeometryBVH` > polygon mesh or boxes [2]. The collision **flags** are set on the BVH level (forgetting them leaves no
collision), and each polygon has a **material** (footstep sound, friction, bullet effect) [2]. In an interior the material also carries the
**room id**: walls and ceilings 0, floors the number of their room [1]. A BVH child with no polygons can crash the game [11]. An occluder of the
world that crosses the interior has to be removed, or geometry vanishes from inside [1].

## Doors

A door is its own entity, attached to the portal of its opening, so that the portal can hide what is behind it when closed (portal flag 6). It
needs its own drawable with the origin on the hinge and its own collision. **Not researched enough:** the archetype flags, physics and
fragment data that make the game swing it. That is the first thing to find out before writing the exporter.

## What `StudioWorld` already gives, and what is missing

| Needed | In the `.glb` today | To do |
|---|---|---|
| Shell drawable | mesh `static`, one primitive per material | split into shell (inside) and exterior; write `.ydr` |
| Rooms | `extras.world.rooms`: type and floor box | height of each box, one room per stair well and elevator shaft, limbo |
| Portals | not written; the generator knows every opening | four corners of each door and window with the two rooms |
| Doors | nodes `door_N`, origin on the hinge, `extras.open` | one archetype per distinct leaf, attached to its portal |
| Collision | `extras.world.colliders`: exact boxes with surface | boxes to `.ybn`, surface to game material, room id on floors |
| Lights | none | interiors are black without lights or a timecycle modifier: put light entries in the drawable |
| Placement | none | `.ymap` at coordinates chosen by the owner, `.ytyp`, manifests |

Also: the game is Z up and our scene is Y up (rotate on export), and the vehicle and prop exporter of the branch `fivem-export` is the place for
the binary formats; this document does not change it.

## Sources

1. Sollumz wiki, MLO (Interior) Tutorial: <https://github.com/Sollumz/Sollumz/wiki/MLO-(Interior)-Tutorial>
2. Sollumz documentation, Collisions: <https://docs.sollumz.org/documentation/collisions.ybn>
3. Sollumz, flag names (`ytyp/properties/flags.py`): <https://github.com/Sollumz/Sollumz>
4. Room Optimizer guide (community): <https://gtahash.com/guides/room-optimizer>
5. Field names read by gtav-audio-occlusion: <https://github.com/pedr0fontoura/gtav-audio-occlusion>
6. Game structure dump cited for `CMloInstanceDef`: <https://alexguirre.github.io/rage-parser-dumps/dumps/gta5/b372.html> (seen through a search summary)
7. Portal guides: <https://dekurwinator-mods.bitrix24.site/portals/>, <https://starboys.gitbook.io/starboys-docs/resources/premium-resources/sb-or-studio/mlo-creator>
8. Cfx.re, resource manifest: <https://docs.fivem.net/docs/scripting-reference/resource-manifest/>
9. Community install guides: <https://zap-hosting.com/en/help/articles/install-fivem-mlos-and-maps>
10. Note on the unconfirmed rotation: <https://github.com/ItsNotRexed/Leonida/pull/1981>
11. Sollumz, empty collision crash: <https://github.com/Sollumz/Sollumz/pull/1244>
