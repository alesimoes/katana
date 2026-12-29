---
title: Godot, Unreal and the web
for: take what was made to a game engine or to a page
ask: "coloca no meu projeto do Godot", "manda para o Unreal", "quero ver no navegador", exportar, site, three.js
needs: StudioExport
---
1. A project to put it in: the folder of the user, or a new Godot one:
> StudioMechanics {"kind": "project", "game": {"kind": "caves"}, "engine": "godot", "out": "godot-game"}
2. Each model, one call, with kind person, vehicle or model. For Unreal the answer ends with a command that imports it in the editor: give it to the user.
> StudioExport {"engine": "godot", "project": "godot-game", "file": "parts/bat.glb", "name": "bat"}
> StudioExport {"engine": "unreal", "project": "MyGame", "file": "parts/bat.glb", "name": "bat"}
3. Godot only: put it at a point of a scene.
> StudioScene {"project": "godot-game", "scene": "main.tscn", "file": "parts/bat.glb", "name": "bat", "at": "2,0,-3"}
4. Check the project:
> StudioTest {"folder": "godot-game"}
5. The web: every .glb here is glTF 2.0 and loads in web engines as it is. To only look at one, a page that turns it:
> StudioRender {"file": "parts/bat.glb", "kind": "page", "out": "bat.html"}
6. A game that is born in the browser is Studio; one with a story is GameProject, with target web, godot or unreal.
