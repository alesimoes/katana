# @@TITLE@@ (browser)

Made by the game project one folder up. The story, the people and the places change there (`design/`), never here: building again writes these files again.

- `katana game run .` serves this folder to this machine only and opens the browser. `katana game check .` plays the whole story in node, then opens the page without a screen.
- `js/game.js`, `people.js`, `life.js`, `shot.js`, `car.js`, `ground.js`, `story.js`: the rules, without anything drawn. `js/view.js`, `actor.js`, `gl.js`, `gltf.js`, `hud.js`, `input.js`: the screen, in WebGL 2. No library, nothing from the internet.
- `js/sway.js`: cape, long skirt and long hair swinging; numbers and wind in `data/rules.json`, `sway`.
- `js/far.js`: the lighter copies (`assets/<id>_lodN.glb`) for when something is far; distances in `data/rules.json`, `far`.
- `js/extra.js`: yours. Rules only of this game; building again keeps it.
- `data/`: the game as data. `assets/`: the models in .glb.
- `?play=bot` in the address: the automatic player plays on the screen.

To publish it, put this folder on any web server (https). Check `CREDITS.txt` first: maps and photos ask for their credit.
