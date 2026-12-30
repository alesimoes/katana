---
for: ready rules: inventory, quests, shops, skills, enemy AI, proved levels, balance; or a started web or Godot project
ask: "começa um RPG de caverna no Godot", "gera três fases que dá para terminar"
acts: inventario|inventory|loot|balanceamento|rpg+jogo|game|godot
group: games
---
When: the user has or wants a game of his own code and needs its rules, levels or numbers.
Not: a finished small game is Studio; a story in a city is GameProject.
>> StudioMechanics {"kind": "project", "game": {"kind": "caves", "levels": 2}, "engine": "godot", "out": "godot-game"}
>> StudioMechanics {"kind": "level", "game": {"kind": "rooms"}, "out": "level.json"}
- `kind`: project (a folder that runs), level (.json), mechanics (one .js), balance (.json).
- `game`: only what differs; its kind is rooms, maze, caves, arena, platformer or puzzle.
- `engine`: for project: web (default) or godot.
Back: the files and a line of checks: levels can be finished, simulated players win so many times.
Time: seconds.
Error: a wrong value is answered with the valid ones.
Limit: simple drawings; the looks come from your models.
