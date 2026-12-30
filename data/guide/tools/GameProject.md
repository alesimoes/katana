---
for: a whole game with city, cast, cars, chapters and missions, for Godot, the browser or Unreal, that grows by conversation
ask: "quero um jogo em Belo Horizonte", "um jogo medieval com missões", "faz esse jogo rodar no navegador"
words: jogo game
acts: continua|continue|compila|build+jogo|game
group: games
---
When: the user wants a game with a story, characters or missions, now or later.
Not: a small arcade game with levels (maze, arena, platformer) is Studio.
Not: one place, person or object without a game has its own tool.
> GameProject {"op": "new", "city": "Belo Horizonte, MG", "language": "pt"}
> GameProject {"op": "new", "era": "medieval", "title": "O Reino", "language": "pt"}
> GameProject {"op": "continue", "area": "Savassi"}
> GameProject {"op": "build", "target": "web"}
- `op`: new; continue (does everything missing, in order, and goes on from where it stopped); show; check (missions nobody can reach); make (try again a model that failed); build; test; fivem.
- `target`: godot (default), web, unreal or all; with op new, continue or build. The project keeps it.
- `area`: the neighbourhood the user chose, or "any".
- `folder`: may be left out while there is only one project in the folder.
- `only`: show, make: one thing, by name.
Back: a question for the user, or `working, step 2 of 5: ...`, or the report, always with a `next:` line. While it says working, tell the user in one line and call continue again. The end is `project build: ok`.
Time: long the first time: download, city, each person, each car, game, one after the other. A call answers after at most 90 s and the work goes on by itself.
Error: do only what `next:` says. Never edit the map, the models or the folders game, godot, web and unreal by hand.
Limit: Unreal gets a C++ project that was never opened in the engine: say so. The user opens the game with `katana game play FOLDER`, never from disk.
Limit: one player, no traffic, no police, no firearms, no recorded voices. Without Godot on the machine the game is written but not played; without Blender with MPFB people are stand-ins; the report lists them.
