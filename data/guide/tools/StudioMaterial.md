---
for: a material on a model: wood, leather, steel, brick, denim, cobblestone...
ask: "deixa essa cadeira de couro marrom"
acts: material|textura|couro|madeira|metal|texture|leather|wood+glb|modelo|objeto
group: surfaces
---
When: a model needs another surface, or you need a sample of a material.
Not: StudioMake already gives materials; say them in its request.
>> StudioMaterial {"material": "leather", "file": "parts/bat.glb", "px": 256, "out": "parts/bat_leather.glb"}
- `material`: a name or words, Portuguese or English; an unknown one is answered with the names.
- `target`: the material or part to replace; without it, all.
- `color`: #rrggbb. `tiles`: repetitions of the texture.
- `px`: texture side, a power of two from 64 to 2048.
Back: the new .glb and what was changed.
Time: seconds.
Error: a target that does not exist is said: see StudioParts.
Limit: it covers what it replaces: painted details of the old texture are lost.
