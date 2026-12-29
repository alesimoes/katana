# Studio: a building becomes a FiveM interior (MLO)

**State on 2026-12-28: `katana studio fivem make --kind interior` turns a building of `StudioWorld` into a whole resource, in C and with no external program. No file made here has been
loaded in the game: there is no GTA V on this machine.** The layout of `.ytyp`, `.ymap` and `_manifest.ymf` was learned from the source of open tools, not compared with a real file. Facts only: no code was copied and no
file of others is kept here.

```
katana studio part house home.glb '{"style":"classic","storeys":2,"seed":3}'
katana studio fivem make home.glb -o resources/home --kind interior --name home --at 1520.5,3100,40.2,90
katana studio fivem check resources/home
katana studio fivem open resources/home -o inside.glb
StudioFivem(file="home.glb", name="home", out="resources/home", kind="interior", at="1520.5,3100,40.2,90")
```

`--at` is x, y, z and heading (degrees) of the origin of the building, whose ground is at height 0. Accepted: `house`, `shop`, `apartments` and `barn`, up to 31 rooms (the floor has 5 bits for the number of
the room). The `.glb` has to be made by this version, which writes `extras.world.spaces` and `openings` ([world.md](world.md)).

## What comes out

| File | Holds |
|---|---|
| `stream/N.ytyp` | one archetype per model, and the interior (`CMloArchetypeDef`): objects, rooms, portals |
| `stream/N_milo.ymap` | the interior (`CMloInstanceDef`) and the outside of the building (`CEntityDef`), at the same place |
| `stream/N_ext.ydr` | facade, roof, ground: an ordinary object of the map, seen from far away |
| `stream/N_r1.ydr`... | what is inside each room, with its lights |
| `stream/N_d1.ydr`... | each different door leaf, hinge at the origin, one bone, its own collision |
| `stream/N.ybn`, `N.ytd` | collision of the whole building; textures |
| `stream/_manifest.ymf` | ties the map to the `.ytyp` and the interior to its `.ybn` |
| `fxmanifest.lua`, `interior.lua` | `/N` takes the player there; `/N_room` prints the interior and the room the game sees |

## How it is made (`src/studio/fivem/mlo.c`, `map.c`)

- **Rooms.** Room 0 is `limbo`, the outside. One room per space of the plan; the stairs, or the elevator, of all storeys are one tall room. Flags 96 (fewer cars and people), no timecycle modifier.
- **Shell.** Every triangle is cut by the boxes of the rooms, grown 6 cm into the walls. The pieces go to their room and the rest to the outside, so nothing is drawn twice.
- **Portals.** One per opening between two different spaces, in the middle of the wall. To the street always from the room to limbo. Flags 0.
- **Doors.** Attached to the portal of their opening. Elevator doors do not move.
- **Collision.** The solids of `extras.world.colliders`, with the material of each surface. Faces that look up carry the number of the room; walls and ceilings carry 0.
- **Lights.** The lamps of the `.glb` (`KHR_lights_punctual`), each in its room: those of one chandelier become one, at most 16 per room, the strongest. A room without lamps gets one point of light per 5 m of
  ceiling (at most 4 per storey). The strength of a room is the same in both cases, shared by how strong each lamp is. Inside only, all day: without them an interior is black. Strength and reach are starting values.

## What the check looks at

`make` and `check` read the files from zero, with the field positions that the files themselves describe:

- every pointer; edition of each structure; every object in exactly one room or portal, described, with its `.ydr`, inside its box, with its textures;
- portals flat, between the two rooms they name, corners turned to the destination, exits to limbo; portal counts; a chain of portals from every room to the outside;
- doors with a bone, collision and flags, and in the place of their portal once turned; the outside in the same place and rotation as the interior;
- the box and exit count of the map; the `.ymf` naming the map and the collision; floor of every room in the `.ybn`, inside the box of that room.

After `make` it also puts all the pieces back in place and compares surface area and corners with the `.glb`.

## What was found out

| Question | Answer | Evidence |
|---|---|---|
| Rotation in the `.ymap` | the interior (`CMloInstanceDef`) is stored as is; every other object, in the map or inside the interior, stored inverted | two independent open tools agree [1][2] |
| Corners of a portal | `(c2-c1) x (c3-c1)` points from `roomFrom` to `roomTo`: anticlockwise seen from the destination | the arrow and the flip of one tool [2]; its guide asks for exits from the room to limbo and says the direction does not matter between two rooms [3] |
| How a door turns | special attribute 7, archetype flags `Dynamic` and `Enable Door Physics` (67239936), a drawable with a bone, collision inside, origin on the hinge | game modding documentation [4] and a forum value that matches [5]. Other attributes: 5 garage, 8 sliding, 9 barrier, 10 vertical |
| Side, angle and latch of a door | come from `doortuning` of the game, by model name | community page [6]; the default for an unknown model is not documented |
| `interiorproxies.meta` | not written: advice on it disagrees, and overlapping orders can crash | forum [7] |
| `_manifest.ymf` | FiveM loads every `.ymf` of a resource by itself | its source [8] |

## What only the game can confirm

- That it accepts the `.ytyp`, `.ymap`, `.ymf` and the drawables with light lists.
- That the game reads the corners of a portal as the tools draw them. Wrong: rooms vanish when looking through an opening.
- That doors swing at all without a `doortuning` entry, to which side, how far, and whether they close.
- That the collision loads without `interiorproxies.meta`, and that the player keeps the room (`/N_room`) on stairs and at doorways.
- Strength and reach of the lights; look without a timecycle modifier; distances at which the inside appears.
- That the world around does not pass through the building: an occluder or a building of the map at that place has to be removed by hand.
- Portal flag 6 (hide when the door is closed) is off: on, it saves drawing, but a door that does not move would leave the room invisible.

**Textures.** One `.ytd` for the whole building, kept under 16 MB of video memory. The size of each texture comes from how many metres it covers, so a cloth that repeats every 16 cm does not take the space of a wall; the
number of points per metre (up to 1024) goes down until all fit, and `make` says it. Relief and gloss get half the points of the color. The color of a material multiplies its image, because the shaders of the game have no place for it.

Not made: elevators that work, entity sets, mirrors, sound of the rooms (audio occlusion), a lighter copy of the outside for distance.

## Reference: flags

Bit positions as named in an open tool [2] (bit 0 = value 1):

| Set | Bits |
|---|---|
| Portal | 0 one way, 1 link interiors, 2 mirror, 3 no timecycle modifier, 4 expensive mirror, 5 low LOD only, 6 hide when door closed, 7 to 10 mirror options, 11 and 12 water surface, 13 light bleed |
| Room | 0 freeze vehicles, 1 freeze peds, 2 no directional light, 3 no exterior lights, 4 force freeze, 5 reduce cars, 6 reduce peds, 7 force directional light, 8 do not render exterior, 9 mirror potentially visible |
| Interior (MLO) | 8 subway, 9 office, 10 allow run, 11 cutscene only, 12 LOD when locked, 13 no water reflection, 15 has low LOD portals |

## Sources

1. CodeWalker, map and meta files: <https://github.com/dexyfex/CodeWalker>
2. Sollumz, flags, portal arrow, map export: <https://github.com/Sollumz/Sollumz>
3. Sollumz documentation: <https://docs.sollumz.org/tutorials/creating-interiors/create-ytyp>, <https://docs.sollumz.org/documentation/archetype-definition.ytyp>, collisions: <https://docs.sollumz.org/documentation/collisions.ybn>
4. Cfx.re, assets manual, doors: <https://docs.fivem.net/docs/assets-manual/beginner-series/part-8/>
5. Door flags: <https://forum.cfx.re/t/help-looking-for-guidance-on-creating-custom-doors-and-rooms-in-gta/5280348>
6. Door tuning: <https://octavista-development.gitbook.io/octavista-development/information/toturials/proper-door-barrier-configuration>
7. Interior proxies: <https://forum.cfx.re/t/onesync-people-stuttering-blinking-and-going-invisible-inside-interiors-mlos/778397>
8. FiveM streaming: <https://github.com/citizenfx/fivem>
9. Room limits (community): <https://gtahash.com/guides/room-optimizer>; empty collision crash: <https://github.com/Sollumz/Sollumz/pull/1244>
