# Night Run: browser game on a canvas, no dependencies
test: node tests.js
run: open index.html in a browser
layout:
  src/logic.js  rules only: state, step(state, input), seeded random numbers
  src/input.js  table of keys to actions
  src/draw.js  draws a state, never changes it
  src/sound.js  table of tones
  src/main.js  fixed-step loop that joins the parts
  tests.js  tests of the rules, run by node
rules:
  - Put every rule in src/logic.js, without DOM, clock or Math.random.
  - Write the test in tests.js together with each new rule.
  - Keep each file under 200 lines; add a file and a script tag instead.
  - Use classic scripts; modules do not load from a file opened on disk.
  - Add one mechanic at a time and check before the next.
  - Draw shapes first; make sprites with `katana game sprite` when the rules work.
  - Record the prompt, style line and seed of each image in art/prompts.txt.
done: `katana game check .` passes
