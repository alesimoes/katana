---
for: a finished .glb becomes a FiveM (GTA V) resource; check or open a resource
ask: "exporta para o FiveM", "confere esse resource"
acts: exporta|exporte|exportar|export|instala|instale|install|confere|confira|check+fivem|gta|resource
group: export
---
When: the model exists. If you are about to make it, use `fivem` true in StudioMake, StudioVehicle, StudioWorld, StudioCharacter or StudioFinish instead: that also installs it.
Not: the missions of a game project are GameProject with op fivem.
>> StudioFivem {"file": "objects/taco_de_beisebol/taco_de_beisebol.glb", "kind": "prop", "name": "bat", "hold": "yes", "out": "resources/bat"}
>> StudioFivem {"op": "check", "file": "resources/bat"}
> StudioFivem {"file": "places/shop.glb", "kind": "interior", "name": "shop", "at": "1520.5,3100,40.2,90", "out": "resources/shop"}
- `kind`: vehicle (the default: always say it), prop, interior, map, ped, clothes.
- `name`: the spawn name, a-z 0-9 _.
- `at`: interior and map: x,y,z,heading in the world of the game.
- `hold`: yes adds a command that puts a prop in the right hand.
- `slot`, `only`, `sex`: clothes: where it is worn, which garments, for whom.
- `op`: make, check, or open (a game file back into a .glb).
Back: the resource folder with stream files, fxmanifest.lua and scripts, read back and checked. The user adds `ensure NAME` to server.cfg; /NAME in the chat shows it.
Time: seconds to a few minutes.
Error: a vehicle needs its collision file (_col.glb) and bones: use StudioVehicle or StudioFinish.
Limit: checked by reading the files, never opened inside GTA V. A weapon does not shoot. Clothes may not sit exactly on the body.
