// Loads the game in node with the same files the page uses, in the order of index.html. Used by tests.js and bot.js.
var fs = require("fs"), path = require("path"), vm = require("vm");
module.exports = function (root) {
  ["runtime/rules.js", "data/game.js", "extra.js"].forEach(function (f) {
    var p = path.join(root, f);
    if (fs.existsSync(p)) vm.runInThisContext(fs.readFileSync(p, "utf8"), { filename: f });
  });
  return vm.runInThisContext("Studio");
};
