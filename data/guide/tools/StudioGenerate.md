---
for: more detail on a realistic model that exists: subdivision, relief, materials by part, copies
ask: "melhora esse baú para ficar bem de perto"
group: objects
---
When: a good model of an object, vehicle or scene must hold up close to the camera.
Not: without a model file it answers `not available`; from words use StudioMake.
Not: a car from words is StudioVehicle.
Not: a person is StudioCharacter.
> StudioGenerate {"kind": "object", "model": "art/chest.glb", "out": "parts/chest"}
- `kind`: object, vehicle or scene.
- `role`: main (seen close, default), medium or distant.
Back: the finished .glb, copies for distance, a picture sheet. `pending:` lines say what was not done.
Time: a minute or more; large textures take longer.
Error: "needs model": give a .glb .gltf .obj or .fbx.
Limit: metal, glass and wood are not subdivided.
