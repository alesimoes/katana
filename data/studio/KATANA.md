# @@TITLE@@: a game made with the katana studio
test: node tests.js
run: open index.html in a browser
layout:
  game.json  the description of the game: change it with the Studio tool, op make
  extra.js  rules that the description cannot express; the only code to write
  runtime/, data/, parts/, index.html, tests.js  written by the studio; changes there are lost
rules:
  - Change the game with Studio(op="make", folder=".", game={only the keys that change}).
  - After any change to extra.js call Studio(op="make", folder=".") again.
  - In extra.js keep changing data in state.x and use Studio.random(state).
  - Studio(op="status", folder=".") says where the work stopped and the next action.
done: Studio make ends with "studio make: ok"
