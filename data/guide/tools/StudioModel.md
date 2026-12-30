---
for: import a finished model with every triangle, texture and bone kept, plus lighter copies; or only check a file
ask: "importa esse personagem", "confere se esse glb está bom"
acts: importa|importe|confere|confira|import|check+glb|gltf|obj|fbx
group: objects
---
When: the file is good and must stay as it is, or you want its list of defects.
Not: a messy or heavy mesh of a thing is StudioFinish.
Not: words without a file are StudioMake.
>> StudioModel {"file": "objects/taco_de_beisebol/taco_de_beisebol.glb", "name": "bat", "out": "parts"}
>> StudioModel {"op": "check", "file": "parts/bat.glb"}
> StudioModel {"file": "art/hero.fbx", "kind": "person", "height": 1.8, "out": "parts"}
- `kind`: person (skeleton if missing, idle, walk, run), vehicle (wheels that turn) or model.
- `height`, `length`: metres, when the file has no real size.
- `lods`: copies for distance, 0 to 5, default 3.
Back: <name>.glb, copies, a picture, and the defects found.
Time: seconds to a minute.
Error: DEFECT lines name the problem in the file; fix the file or use StudioFinish.
Limit: it does not improve the model: a bad mesh stays bad.
