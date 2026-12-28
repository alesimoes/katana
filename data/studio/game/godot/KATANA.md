# @@TITLE@@: Godot 4 game made of ready mechanics, in GDScript
test: katana game check . --no-shot
run: godot --path .
layout:
  game.json  the description: things, items, quests, talks, enemies, levels
  scripts/mech/  ready mechanics, one file each
  data/rules.json  generated from game.json: every value filled in, in game units
  data/levels.json  generated levels, each with the keys that finish it
  scripts/main.gd  joins input, rules, camera, saving, network and drawing
  tests/run_tests.gd  proof of every level, saving, network
rules:
  - Change numbers, enemies, items, quests and talks in game.json, then run `katana game new . --engine godot --mechanics game.json`.
  - Put a new rule in a script of its own in scripts/, with whole numbers only and without nodes, clock or randi().
  - Write the test in tests/run_tests.gd together with each new rule.
never:
  - edit generated files `data/rules.json` or `data/levels.json`
done: `katana game check .` passes
