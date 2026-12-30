---
title: A whole game with story and missions
for: a game with city or castle, characters, cars, chapters and missions, for Godot, the browser or Unreal
ask: "quero um jogo em Belo Horizonte", "um GTA na minha cidade", "um jogo medieval", missão, história
needs: GameProject, GameThing, GameMission
---
1. Start it. For the browser or Unreal add `target` web or unreal; without it, Godot. For a real city:
> GameProject {"op": "new", "city": "Belo Horizonte, MG", "language": "pt"}
2. For the Middle Ages. It already comes with one whole mission (talk, sword, fight, castle, reward): if the user asked for no story of his own, it is finished at `project build: ok`, add nothing:
> GameProject {"op": "new", "era": "medieval", "title": "O Reino", "language": "pt"}
3. If the answer has a question, ask the user and stop. Then give the choice:
> GameProject {"op": "continue", "area": "Savassi"}
4. While the answer says working, tell the user in one line and call op continue again. The first time is long, because every model is made one after the other. It is ready at `project build: ok`.
5. Ask who the hero is, what he wants and who is in the way. One GameThing per person, car, place and item:
> GameThing {"type": "character", "name": "Maria", "role": "friend", "look": "a 60-year-old woman with short grey hair, in a white apron"}
6. One GameMission per mission, 3 to 6 steps, talk between the action; GameChapter first when time passes.
> GameMission {"title": "O recado", "giver": "Maria", "steps": [{"do": "talk", "to": "Maria", "say": ["maria: Preciso de ajuda."]}, {"do": "survive", "seconds": 30}]}
7. op continue again: it makes what is missing, builds, and plays every mission to the end.
8. Tell how to open it, what is still a stand-in, and ask what comes next.
9. Another engine later: op build with `target` web, unreal or all. The user opens the game with `katana game play FOLDER web`; the Unreal one was never opened in the engine, say so.
10. FiveM, only when asked: op fivem writes the missions as a resource.
