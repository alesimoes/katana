---
title: An object, from the sentence to FiveM or an engine
for: one object, weapon, prop or piece of furniture, and then FiveM, Godot, Unreal or the web
ask: "faça um taco de beisebol e exporte para o FiveM", "crie um capacete", "uma espada para o meu jogo", caneca, cadeira, arma
needs: StudioMake
---
1. Tell the user how long it takes: about a minute for a bat, crate, barrel, drum or medieval weapon with only a color or material; about half an hour for the rest.
2. One call with the words of the user. For FiveM add fivem=true, and nothing else is needed.
> StudioMake {"request": "faça um taco de beisebol e exporte para o FiveM", "fivem": true}
3. Look at the picture. If the object is wrong, call again once with `look` (the whole object in one English phrase) or another `seed`.
> StudioMake {"request": "caneca", "look": "a brown ceramic beer mug with a thick handle", "seed": 2}
4. For Godot or Unreal send the finished file to the project; for the web the .glb is the file.
> StudioExport {"engine": "godot", "project": "godot-game", "file": "objects/taco_de_beisebol/taco_de_beisebol.glb", "name": "bat"}
5. Tell the user the folder, the `ensure` line and the chat command as the answer gives them, and that it was not opened inside GTA V.
Several objects: one call each, one after the other.
