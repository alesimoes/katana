---
for: any object from one sentence or one photo (bat, sword, chair, crate, toy), and special characters that move: armor, orc, demon, robot
ask: "faça um taco de beisebol e exporte para o FiveM", "uma cadeira vermelha de madeira", "transforme esta foto em 3D"
words: taco espada katana faca machado lanca escudo arco besta cajado caixa caixote barril tambor cadeira mesa sofa cama armario porta capacete garrafa caneca copo arvore arma pistola rifle brinquedo objeto prop movel estatua caminhao onibus moto barco bicicleta skate bola saco supino esteira corda rede trave bat sword knife axe spear shield bow crossbow crate barrel drum chair table helmet bottle mug tree weapon toy object truck bus boat
acts: foto|imagem|photo|image+3d|glb
group: objects
---
When: one object, prop, weapon or piece of furniture, from words or from a photo.
Not: a car is StudioVehicle (a request for a car is forwarded there by itself).
Not: an ordinary person is StudioCharacter. A special figure (tech armor, orc, demon, robot, monster with a human shape) is made here and comes with a skeleton and movements (recipe figure).
Not: a building is StudioWorld.
Not: a model file that already exists is StudioFinish.
>> StudioMake {"request": "taco de beisebol"}
> StudioMake {"request": "cadeira vermelha de madeira", "fivem": true}
> StudioMake {"request": "capacete", "photo": "photos/helmet.jpg"}
> StudioMake {"request": "orc guerreiro", "rig": true, "size": 2.1}
- `request`: the words of the user, unchanged. One object per call.
- `fivem`: true also makes the resource, and installs it when the server folder is configured.
- `photo`: only a photo the user gave, inside the working folder. A crowded background is redrawn by the image model.
- `size`: metres of the longest side; needed when the answer asks for it.
- `look`: the whole object in one English phrase, for something unusual.
- `seed`: another number, another version.
- `rig`: true for a standing figure: drawn from the front, gets a skeleton and movements, <name>_rig.glb and <name>_live.glb. On by itself when the words name one. `size` is then the height (1.8 m if not given).
Back: objects/<name>/<name>.glb in real size, copies for distance (_lod1..3), collision (_col), a picture, a studio photo (_photo.png); for things to use also _rig.glb, with the parts that move and the places of hands, feet and seat; `studio make-object: ok`.
Time: one to five minutes for what the code can shape: bat, wooden crate, barrel, steel drum, sword, katana, machete, knife, axe, spear, staff, shield, bow, crossbow, arrow, bolt, motorcycle, bicycle, skateboard, football, volleyball, basketball, punching bag, weight bench, pull up bar, treadmill, skipping rope, net, goal, with a color, metal or wood, old. Everything else, or one more detail ("com pregos", "longa"), is drawn and turned into 3D by neural networks: about half an hour, one at a time, on the graphics card.
Answer: repeat to the user every `NOT DONE` and `not certain` line, in the language of the user.
Error: "real size" asks for `size`. If it stops, the same call goes on from there. If a network file is missing, say so and offer an object made by code.
Limit: thin open work is filled in, the 3D network can invent a part the picture does not show (look at the photo before saying it is ready), collision is coarse, and a weapon enters FiveM as an object that can be held, not one that shoots or hits.
