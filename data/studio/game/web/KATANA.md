# @@TITLE@@: browser game made of ready mechanics, no dependencies
test: node tests.js
run: open index.html in a browser
layout:
  game.json  the description: things, items, quests, talks, enemies, levels
  src/mech/  ready mechanics, one file each
  src/rules.js  generated from game.json: every value filled in, in game units
  src/levels.js  generated levels, each with the keys that finish it
  src/logic.js  rules of this game on top of the mechanics
  src/draw.js  draws a state, never changes it
  src/keys.js  keys and tones
  tests.js  proof of every level, saving, network
  playtest.js  a simulated player against the real enemies
rules:
  - Change numbers, enemies, items, quests and talks in game.json, then run `katana game new . --mechanics game.json`.
  - Put a new rule in src/logic.js, with whole numbers only and without DOM, clock or Math.random.
  - Write the test in tests.js together with each new rule.
  - Use classic scripts; modules do not load from a file opened on disk.
never:
  - edit generated files `src/rules.js` or `src/levels.js`
done: `katana game check .` passes
