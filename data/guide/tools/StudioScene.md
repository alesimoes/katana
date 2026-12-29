---
for: place a model at a position of a Godot scene
ask: "coloca a árvore na cena, 4 metros à direita"
group: export
---
When: a Godot project has a scene and the model must appear at a point.
Not: Unreal, or only the files without placing: StudioExport.
>> StudioScene {"project": "godot-game", "scene": "main.tscn", "file": "parts/bat.glb", "name": "bat", "at": "2,0,-3"}
- `scene`: the .tscn inside the project.
- `at`: "x,y,z" in metres.
- `kind`: person, vehicle or model.
Back: the scene changed, with the model, its collision and, for a person or vehicle, controls.
Time: seconds.
Error: a scene that does not exist is said.
Limit: Godot only; no lights and no weather.
