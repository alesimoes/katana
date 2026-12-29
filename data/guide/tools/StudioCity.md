---
for: a real place by its name: streets, buildings, relief, water, shop names; or only its map and photos
ask: "faz a Savassi em 3D", "quero o mapa real de Ouro Preto"
words: cidade bairro centro rua avenida praca quarteirao city town neighborhood neighbourhood downtown street
acts: mapa|map+real|ruas|bairro|cidade|city
group: places
---
When: a neighbourhood or city that exists.
Not: an invented place is StudioWorld.
Not: for a whole game in a real city start with GameProject, which calls this by itself.
> StudioCity {"place": "Savassi, Belo Horizonte, MG", "size": [400, 0, 400], "previews": 2, "out": "places/savassi.glb"}
> StudioCity {"op": "fetch", "place": "Savassi, Belo Horizonte, MG", "size": [400, 0, 400], "out": "maps/savassi"}
- `place`: neighbourhood, city, state or country, separated by commas.
- `size`: [x, 0, z] in metres, 40 to 2000, default 300.
- `previews`: 0 to 6 street pictures; without them none is made.
- `op`: fetch only downloads into the folder in `out`.
- `interiors`: how many buildings near the center get rooms.
- `map`: an .osm file of the user, instead of `place`; nothing is downloaded.
Back: the .glb, -places.json (named points), -credits.txt, the previews, and counts of what came from the map and what was assumed.
Time: minutes; the first time in a region it downloads up to some hundreds of MB, kept in a cache.
Error: several places with the same name are listed: show the list, ask the user, repeat with state and country. No network: only a place already in the cache works.
Limit: the plan, names and heights are real where the map has them; facades, windows and missing houses are assumed. It is not a photo copy. The credits must go with the game.
