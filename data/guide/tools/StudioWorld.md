---
for: an invented place: city block, hillside homes, farm, terrain, or a furnished house, shop or apartments
ask: "uma casa moderna de dois andares", "uma fazenda com rio", "interior de loja para o FiveM"
words: casa fazenda loja apartamento predio celeiro terreno paisagem house home farm shop building apartment barn landscape terrain
group: places
---
When: a place that does not exist in reality, of today.
Not: a real place is StudioCity.
Not: a castle, tavern or medieval village is StudioEra.
Not: a single piece of furniture is StudioMake.
>> StudioWorld {"kind": "shop", "style": "brick", "seed": 3, "out": "places/shop.glb"}
> StudioWorld {"kind": "house", "style": "modern", "storeys": 2, "rooms": ["living", "kitchen", "bathroom"], "fivem": true, "name": "home", "out": "places/home.glb"}
> StudioWorld {"kind": "farm", "river": true, "models": {"tree": ["art/oak.glb"], "car": "art/van.glb"}, "out": "places/farm.glb"}
- `kind`: city, hillside, farm, landscape, house, apartments, shop, barn.
- `style`, `roof`, `color`, `storeys`, `rooms`: only for one building.
- `models`: .glb files for trees, cars, lamps and furniture. Outdoors, a kind without a file is a plain test shape, and the answer lists them.
- `seed`: another number, another layout.
- `fivem`, `at`: a building becomes an interior with rooms and doors, the others a map; without `at` a free place is chosen.
Back: one .glb in metres with exact collision; the answer says how many rooms can be reached. No picture: take one with StudioRender.
Time: a minute or two.
Error: the text names the key and a value that works.
Limit: a house alone is furnished and lit; the houses of a city have simple rooms. Good looks outdoors need the files in `models`.
