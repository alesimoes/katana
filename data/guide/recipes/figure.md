---
title: A special character (armor, orc, demon, robot), moving, in the game
for: a character the person maker cannot dress: tech armor, orc, demon, robot, monster with a human shape
ask: "um homem com armadura moderna que voa no meu jogo", "cria um orc guerreiro", "um ciborgue"
words: armadura armor orc orco demonio demon robo robot ciborgue cyborg monstro monster ogro troll zumbi zombie mago wizard voar fly
needs: StudioMake
---
1. Describe the figure in one call. Say first that it takes about 15 to 30 minutes on the graphics card (the face is made on its own unless the head is covered), one at a time:
> StudioMake {"request": "guerreiro com armadura moderna vermelha e dourada que voa", "look": "a man in a full body high-tech flying armor, red and gold metal plates, closed helmet", "rig": true, "size": 1.9}
2. Open the pictures it names (objects/<name>/<name>.png) and compare with what the user asked. Wrong shape or colors: call again with a better `look` or another `seed`. Never say it is ready without looking.
3. The animated file is objects/<name>/<name>_live.glb: standing, walk, run, jump, punch, kick, open and close the hands; take off, hover, flight and landing when the request speaks of flying. More movements:
> StudioMotion {"file": "objects/name/name_rig.glb", "request": "espadachim que voa", "sheet": "moves.png"}
4. Into the game. In a game project with a story:
> GameThing {"type": "character", "name": "Vega", "role": "player", "model": "objects/name/name_live.glb"}
In a Godot or Unreal project of the user:
> StudioExport {"engine": "godot", "project": "godot-game", "file": "objects/name/name_live.glb", "kind": "person"}
Ordinary people (clothes of today, a face up close) are StudioCharacter, not this: the neural figure has a smoother, plastic looking skin.
Limit: the fingers bend only as far as the mesh keeps them apart; the face does not move and the eyes are the weakest part; the copies for distance have no skeleton; metal shine and lights of armor come out weak.
Rules of the studio for every character (the command follows them; tell the user when a request goes against one):
- Each thing belongs to one part. Head: face, neck, hair and beard. Body: clothes and armor. Weapons, quiver, bags and other gear: pieces of their own.
- No hair on the body part. Long hair and braids belong to the head and swing with their own bones in every movement; the rest of the head moves as one block.
- The body is drawn with the arms wide open and without weapons; skin colored hands are replaced by ours.
