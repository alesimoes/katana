---
for: a medieval place: castle with moat and drawbridge, village, church, tavern, smithy, all furnished
ask: "um castelo medieval com vila", "uma taverna medieval"
words: castelo taverna vila aldeia igreja ferraria moinho reino castle tavern village church smithy windmill kingdom
group: places
---
When: an invented place of the Middle Ages, whole or one building.
Not: a building of today is StudioWorld.
Not: a sword, a barrel or a shield is StudioMake.
Not: for a whole medieval game start with GameProject and `era`, which calls this by itself.
> StudioEra {"kind": "realm", "era": "medieval", "size": [240, 0, 240], "previews": 3, "out": "places/realm.glb"}
>> StudioEra {"kind": "tavern", "era": "medieval", "seed": 7, "out": "places/tavern.glb"}
- `kind`: realm (all of it), castle, village, or one of cottage, townhouse, tavern, smithy, church, windmill, great_hall, keep.
- `size`: [x, 0, z] in metres; realm 200 to 420.
- `previews`: 0 to 6 pictures.
- `river`, `relief`, `vegetation`: the land.
- `seed`: another number, another layout.
Back: one .glb to walk in, with collision, fires that light, and named points (gate, great_hall, tavern, market...).
Time: a minute for one building, some minutes for a realm; each preview adds time.
Error: the text names the key and a value that works.
Limit: medieval is the only age. The drawbridge does not move. No animals, horses, armour or period clothes.
