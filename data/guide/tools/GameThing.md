---
for: add or change one place, character, vehicle or item of a game project
ask: "a Maria é dona da padaria e tem 60 anos"
acts: adiciona|adicione|coloca|coloque|add|muda|mude|change+jogo|game
group: games
---
When: the user names a person, car, place or object of the game.
Not: outside a game project; a single person is StudioCharacter, a car StudioVehicle.
>> GameThing {"type": "place", "name": "Padaria", "kind": "shop"}
>> GameThing {"type": "character", "name": "Maria", "role": "friend", "place": "Padaria", "look": "a 60-year-old woman with short grey hair, in a white apron"}
>> GameThing {"type": "item", "name": "Pão", "kind": "object", "place": "Padaria"}
> GameThing {"type": "vehicle", "name": "Fusca azul", "look": "hatch azul"}
- `type`: place, character, vehicle or item. A horse is a vehicle: say "cavalo" or "horse" in the look; the player mounts and rides it.
- `look`: age, body, hair and clothes of a person; body and color of a car.
- `role`: player (the hero), friend, enemy, civil.
- `real`: a place: a real neighbourhood to add.
- `model`: a .glb of the user, instead of making one.
- `remove`: true takes it out.
Back: what was saved and a `next:` line. Send only what changes. Nothing is modelled until GameProject continues.
Time: at once.
Error: a refusal saves nothing and says what to write.
Limit: an item without `model` is a point of light in the game.
