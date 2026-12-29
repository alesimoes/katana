---
for: a physical effect baked in a .glb: glass breaking, wall falling, splash, smoke, sparks
ask: "uma janela quebrando"
acts: quebrando|estilhacando|desabando|explodindo|explosao|shattering|explosion+janela|vidro|parede|muro|glb|3d|glass|wall|jogo|game
group: sound and effects
---
When: a game needs such an effect as an animation to play.
Not: to break or drop a model of yours: it uses its own simple shapes.
>> StudioPhysics {"kind": "shatter", "material": "glass", "pieces": 20, "out": "fx/window.glb"}
- `kind`: shatter, collapse, splash, smoke, burst.
- `material`: glass, stone, concrete, brick, wood, ice, clay.
- `size`: [x, y, z] in metres. `force`: m/s. `pieces`: 2 to 80.
Back: the .glb with one animation: die (shatter, collapse), hit (splash, burst), idle (smoke).
Time: seconds.
Error: the text names the key and a value that works.
Limit: the result is fixed: it does not react to the game.
