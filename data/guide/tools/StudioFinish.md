---
for: a model file that exists (downloaded, scanned, made from a photo) becomes a game asset
ask: "deixa este modelo pronto para o jogo", "esse arquivo está pesado, arruma"
acts: arruma|arrume|limpa|limpe|otimiza|otimize|prepara|prepare|pesado|optimize|clean+glb|gltf|obj|fbx
group: objects
---
When: a heavy or messy .glb .gltf .obj .fbx of a thing, building or vehicle needs real size, fewer triangles, clean textures, copies and collision.
Not: to keep every triangle, or for a person or animal with a skeleton (it is lost here), use StudioModel.
Not: something made by StudioMake or StudioVehicle is already finished.
>> StudioFinish {"file": "fx/window.glb", "class": "crate", "texture": 512, "out": "parts"}
> StudioFinish {"file": "art/truck.glb", "class": "truck", "out": "parts", "fivem": true}
- `class`: what it is, one word: pistol, rifle, sword, shoe, chair, table, crate, door, house, building, tree, rock, statue, sedan, suv, truck, moto. It gives size, direction, pivot and triangles.
- `front`: +z, -z, +x or -x, only when the picture shows it turned.
- `size`, `axis`: real size in metres and what it measures, when it is not usual for the class.
- `mesh`: shell for a broken mesh.
- `parts`: loose keeps large separate pieces apart.
Back: <name>.glb, _lod copies, _col.glb, a before-and-after picture. Lines with DEFECT say what did not work.
Time: seconds for a small model, minutes for a heavy one; a 4096 texture takes most of it.
Error: an unknown class is answered with the list. Wrong direction: call again with `front`.
Limit: only wheels are cut out of a fused mesh; doors and triggers stay fused.
