---
title: Everything for FiveM (GTA V)
for: objects, cars, people, clothes, interiors, maps and missions as server resources
ask: "exporta para o FiveM", "instala no meu servidor", resource, GTA, ensure, MLO, ped
needs: StudioFivem
---
1. Something new: ask the tool that makes it with fivem=true; one call makes, checks and installs.
> StudioMake {"request": "taco de beisebol", "fivem": true}
> StudioVehicle {"request": "carro preto com chamas", "fivem": true}
> StudioWorld {"kind": "house", "style": "modern", "fivem": true, "name": "home", "out": "places/home.glb"}
> StudioCharacter {"description": "uma policial de 35 anos", "out": "people/ana", "fivem": true, "kind": "ped"}
2. Something that exists as a finished .glb:
> StudioFivem {"file": "parts/bat.glb", "kind": "prop", "name": "bat", "out": "resources/bat"}
3. A heavy or messy file goes first through StudioFinish, also with fivem=true.
4. Missions of a game project: GameProject with op fivem.
5. Installing: when the user has written `fivem-resources=/path/to/resources` in ~/.katana/katana.cfg it goes to [katana]/<name> there; else give the folder and the line `ensure <name>` for server.cfg. Never edit server.cfg yourself.
6. Say what was not proved: files were read back and checked, not opened inside GTA V. Weapons are carried, they do not shoot.
