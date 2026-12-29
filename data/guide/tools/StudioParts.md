---
for: list or set what each part of a .glb is made of (skin, leather, metal...)
ask: "essa jaqueta é de couro, corrige"
group: look
---
When: a part was guessed wrong, before StudioLayers, StudioDisplacement or StudioCloth.
Not: to change how it looks: StudioMaterial.
>> StudioParts {"op": "list", "file": "parts/bat.glb"}
> StudioParts {"op": "set", "file": "parts/hero.glb", "part": "jacket", "class": "leather"}
- `op`: list, set, or techniques (what works now).
- `part`: a name or #number of the list, or * for all.
Back: one line per part, with triangles; a guess is marked.
Time: at once.
Error: a wrong class or part is said, with the valid ones.
Limit: it only writes the choice in the file.
