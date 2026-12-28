# @@TITLE@@: Unreal Engine 5 game in C++, map built by a Python script
build: katana game check .
test: g++ -std=c++17 -o /tmp/rules_test Tests/rules_test.cpp && /tmp/rules_test
layout:
  Source/@@NAME@@/Rules.h  rules only, plain C++ without the engine
  Source/@@NAME@@/GameBoard.cpp  joins input, rules and drawing
  Tests/rules_test.cpp  tests of the rules, run without the engine
  Content/Python/build_map.py  builds the main map
rules:
  - Put every rule in Rules.h, without engine headers or a clock.
  - Write the test in Tests/rules_test.cpp together with each new rule.
  - Change the map in build_map.py and run it again; .umap files are binary.
  - Run it with `katana game script . Content/Python/build_map.py --editor`.
  - Keep each file under 200 lines.
  - Add one mechanic at a time and check before the next.
  - Record the prompt, style line and seed of each image in art/prompts.txt.
never:
  - write binary assets by hand `*.uasset`
  - write binary maps by hand `*.umap`
done: `katana game check .` passes
