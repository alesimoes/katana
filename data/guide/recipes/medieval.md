---
title: A medieval place
for: castle, village, tavern, church, and what goes in them
ask: "um castelo medieval com vila", "uma taverna", espada, reino, idade média
needs: StudioEra
---
1. The whole place, or one building:
> StudioEra {"kind": "realm", "era": "medieval", "size": [240, 0, 240], "previews": 3, "out": "places/realm.glb"}
> StudioEra {"kind": "tavern", "era": "medieval", "out": "places/tavern.glb"}
2. Look at the previews; another `seed` gives another layout.
3. Weapons and barrels, about a minute each. Say only the object, a color and a material:
> StudioMake {"request": "espada"}
4. Someone who fights with them:
> StudioMotion {"file": "people/joao/joao.glb", "request": "guerreiro com espada e escudo", "sheet": "moves.png"}
5. FiveM: the realm as a map.
> StudioFivem {"file": "places/realm.glb", "kind": "map", "name": "realm", "at": "-2000,6000,2", "out": "resources/realm"}
6. A medieval game: do not put the pieces together by hand; start with GameProject and `era`.
A horse, with or without its rider, is StudioHorse. Period clothes are not made: say so.
