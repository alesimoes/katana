// Carrega o jogo no node, na mesma ordem de index.html, para tests.js e playtest.js.
["core", "control", "combat", "items", "economy", "progress", "puzzle", "story", "save", "camera", "nav", "ai", "sense", "crowd", "brain", "world", "net"].forEach(function (m) { require("./src/mech/" + m + ".js"); });
require("./src/rules.js");
require("./src/levels.js");
require("./src/logic.js");
module.exports = globalThis.Game;
