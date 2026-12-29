---
for: clear coat and transparency for paint, glass, water, eyes, leather and skin of a .glb
ask: "o vidro precisa parecer vidro"
group: surfaces
---
When: a model from elsewhere has flat glass, paint or eyes.
Not: StudioVehicle and StudioCharacter already do it.
> StudioLayers {"file": "parts/car.glb", "out": "parts/car_layers.glb"}
- `part`: only this one; without it, each material by its class.
Back: the .glb and the materials that changed.
Time: seconds.
Error: if nothing asks for it, set the class with StudioParts.
Limit: a viewer without these extensions shows the plain material.
