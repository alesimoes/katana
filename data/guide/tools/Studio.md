---
for: a small complete game in the browser: maze, arena, caves, platformer, puzzle, played and repaired by itself
ask: "um joguinho de labirinto com fantasmas"
words: joguinho labirinto plataforma puzzle arcade maze platformer minigame
group: games
---
When: a short game with levels, collecting, enemies and a goal, that opens in a browser.
Not: a game with a city, story or missions is GameProject.
Not: inventory, quests, shops or a Godot start are StudioMechanics.
>> Studio {"op": "make", "folder": "vault", "game": {"title": "Ember Vault", "kind": "maze", "levels": 1, "things": {"ember": {"role": "collect", "count": 3}, "stairs": {"role": "goal"}}, "win": {"collect": "ember", "reach": "stairs"}}}
>> Studio {"op": "status", "folder": "vault"}
- `op`: catalog says everything a game can have (read it once), make, status, draw (a portrait of a person file).
- `game`: only what differs from the defaults or from the last call; null removes a key.
Back: `studio make: ok` or a `next:` line with the one action to take; index.html opens the game.
Time: from seconds to some minutes, because every level is played.
Error: do the `next:` line and call make with only the keys that change.
Limit: the parts it makes are simple shapes; give real models in the description for looks.
