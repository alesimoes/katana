---
title: The asset library, what the neural network makes and what it does not
for: any weapon, armor, clothing, prop or character piece that goes into a game, and the rule that keeps them looking alike
ask: "crie as armas do jogo", "uma armadura para o personagem", "roupas para os personagens", "monte a biblioteca do jogo"
words: biblioteca library inventario arma weapon espada sword armadura armor roupa clothes capacete helmet escudo shield arco bow aljava quiver objeto prop
needs: StudioMake
---
Owner's rule: the player must not see which tool made a piece. Shape, textures, colors, light and reflections come from one source: the neural route (drawing or photo, 3D network, one finishing step), then one engine lighting the whole scene.

## Through the neural network

Made once, kept in the library, reused.
- Characters, creatures and animals, in parts: head with all its hair and beard; body with the arms wide open; each weapon and accessory on its own.
- Solid weapons: sword, axe, knife, dagger, mace, hammer, shield, firearms.
- Rigid armor: helmet, pauldrons, breastplate, bracers, greaves, boots.
- Furniture, props, vehicles as objects, statues, rocks, containers.
> StudioMake {"request": "espada viking", "look": "a viking sword with a leather wrapped grip and a steel blade", "size": 0.9, "way": "image"}

## Neural network plus code

The network makes the solid body; code draws what is thinner than about 5 mm, which the network fattens, glues or loses: bow strings, arrow shafts, chains, ropes, nets, antennas, wires.

## Not through the neural network

- Soft clothing as a separate swappable piece (shirt, trousers, cape, skirt): it comes out as one shell with no inside. A generated character wears the clothes of its own drawing.
- Terrain, streets, buildings, cities, interiors: StudioWorld and the city tools.
- Movements, skeletons, places where hands grip: code.
- Effects (fire, smoke, water, light): the engine.

## What is not true yet (say so, never promise it)

- Sword, dagger and axe used by a character are made by the neural route once and replace the library ones (grip and size copied from the code model). Bow, arrows and the others are still modelled by code; a weapon asked alone is code made unless `"way": "image"` is passed.
- Generated pieces are drawn with flat light and get a floor of roughness (0.62, metal 0.35), but some painted shade stays in the color.
- Code made pieces still use their own materials, not the same table.
