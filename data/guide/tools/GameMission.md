---
for: one mission of a game project: steps, dialogue, who gives it, choices
ask: "a primeira missão é entregar um pacote para a Maria"
words: missao mission quest
group: games
---
When: the user tells something the player does. One call per mission, 3 to 6 steps.
Not: before the people, places and items it mentions exist: GameThing first.
>> GameMission {"title": "O primeiro pão", "giver": "Maria", "steps": [{"do": "talk", "to": "Maria", "say": ["maria: Leva este pão, por favor."]}, {"do": "get", "item": "Pão", "count": 1}, {"do": "deliver", "item": "Pão", "to": "Maria"}]}
- `steps`: do is go {to}, talk {to, say}, get {item, count}, deliver {item, to}, drive {vehicle, to}, defeat {who, count}, escape {who}, survive {seconds, who}, choose {ask, options: [{text, flag}]}. Any step takes text, seconds and at.
- `giver`: who offers it; without one it starts alone.
- `after`: missions that come before; without it, the one created before.
- `if`: the flag of a choice made before.
- `chapter`, `gives`, `money`: when it happens and what the player gets.
Back: what was saved, what is still open, and a `next:` line.
Time: at once.
Error: a refusal saves nothing: a name that does not exist, or an item nobody gives, is said.
Limit: the check proves that it can be finished, not that it is fun.
