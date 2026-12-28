// Replays the recorded win of each level: node tests.js. The recordings are made by the studio's automatic player.
var S = require("./runtime/load.js")(__dirname), wins = require("./data/wins.json"), bad = 0, n = 0;
var A = S.game.side
  ? [{ right: true }, { right: true, jump: true }, { left: true }, { left: true, jump: true }, { jump: true }, {}]
  : [{ right: true }, { down: true }, { left: true }, { up: true }, {}];
A.push({ attack: true });
S.levels.forEach(function (l, i) {
  var w = wins[i + 1], s = S.create(i);
  if (w) w.forEach(function (q) { if (S.game.side) s.p.held = false; for (var k = 0; k < q[1]; k++) S.step(s, A[q[0]]); });
  if (s.over === 1) n++; else { bad++; console.log("FAIL level " + (i + 1) + (w ? ": the recorded win no longer wins" : ": no recorded win") + "; run Studio make again"); }
});
console.log(n + " passed, " + bad + " failed");
process.exit(bad ? 1 : 0);
