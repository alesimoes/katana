---
for: a model goes to a Godot or Unreal project, with collision and code to use it
ask: "coloca esse carro no meu projeto do Godot", "manda para o Unreal"
acts: exporta|exporte|coloca|coloque|manda|mande|export|put|send+godot|unreal
group: export
---
When: the user has an engine project and wants one model in it.
Not: FiveM is StudioFivem.
Not: a whole game with a story goes to an engine by GameProject, with target.
Not: to put it at a point of a Godot scene use StudioScene.
>> StudioExport {"engine": "godot", "project": "godot-game", "file": "parts/bat.glb", "name": "bat"}
> StudioExport {"engine": "unreal", "project": "MyGame", "file": "people/joao/joao.glb", "kind": "person"}
- `engine`: godot or unreal.
- `project`: its folder: with project.godot, or with a .uproject.
- `kind`: person or vehicle also brings controls; default model.
Back: the files written inside the project and what to do next. For Unreal it writes the model and a script: run the command that the answer gives, which imports it in the editor.
Time: seconds.
Error: "not a project": give the folder that holds the project file.
Limit: one model per call; a whole game folder is refused. For the web, the .glb itself is the file to load.
