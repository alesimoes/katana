---
title: A real city
for: a neighbourhood that exists, in 3D, for a game, FiveM or pictures
ask: "faz a Savassi em 3D", "meu bairro no FiveM", rua, cidade real, mapa
needs: StudioCity
---
1. Know the neighbourhood, the city and the state. If the user gave only a big city, ask which neighbourhood.
2. One call; it downloads and models:
> StudioCity {"place": "Savassi, Belo Horizonte, MG", "size": [400, 0, 400], "previews": 2, "out": "places/savassi.glb"}
3. If it lists several places, ask the user which and repeat with state and country.
4. Look at the previews. Tell what came from the map and what was assumed, with the numbers of the answer.
5. FiveM: make it a map, in a free place of the world:
> StudioFivem {"file": "places/savassi.glb", "kind": "map", "name": "savassi", "at": "-2000,6000,2", "out": "resources/savassi"}
6. A game there with people and missions is another path: start with GameProject and `city`, not with this file.
The credits file must go with whatever is published.
