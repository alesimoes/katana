# @@TITLE@@: Godot 4 game in GDScript
test: katana game check . --no-shot
run: godot --path .
layout:
  scripts/rules.gd  rules only: state, step(direction), seeded random numbers
  scripts/main.gd  joins input, rules and drawing
  tests/run_tests.gd  tests of the rules, run without a window
  main.tscn  main scene
rules:
  - Put every rule in scripts/rules.gd, without nodes, clock or randi().
  - Write the test in tests/run_tests.gd together with each new rule.
  - Keep each script under 200 lines; one script per scene.
  - Give types to variables, arguments and results.
  - Write .tscn files small; build repeated nodes in a script.
  - Add one mechanic at a time and check before the next.
  - Make sprites with `katana game sprite` when the rules work.
  - Record the prompt, style line and seed of each image in art/prompts.txt.
never:
  - edit the engine cache `*.godot/*`
done: `katana game check .` passes
