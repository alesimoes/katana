---
title: A person, dressed and animated
for: a character with clothes, hair and movement, for a game or FiveM
ask: "um personagem de terno que luta capoeira", "uma guerreira com espada", NPC, boneco, ped
needs: StudioCharacter
---
1. The person, dressed, from the words of the user (about 2 minutes or more):
> StudioCharacter {"description": "um homem forte de 30 anos, cabelo preto curto, camiseta branca e jeans", "out": "people/joao"}
2. Look at the portrait and the sheet. To change something, describe the whole person again.
3. Movement: standing, walking and running are already there. For fighting, weapons and the rest:
> StudioMotion {"file": "people/joao/joao.glb", "request": "capoeirista com faca", "sheet": "moves.png"}
4. Look at moves.png. The animated file is people/joao/joao-live.glb.
5. FiveM: ask for it in step 1 with fivem=true and kind ped, clothes or both. There the person uses the movements of the game, so step 3 is not needed.
6. Godot or Unreal:
> StudioExport {"engine": "godot", "project": "godot-game", "file": "people/joao/joao-live.glb", "kind": "person"}
In a game with a story do not do any of this by hand: GameThing with type character and `look`, and GameProject makes it.
