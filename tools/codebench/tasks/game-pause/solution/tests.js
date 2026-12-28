// Tests of the rules: node tests.js
const assert = require("assert");
const Game = require("./src/logic.js");

const tests = {
  "the same seed gives the same game"() {
    const a = Game.create(7), b = Game.create(7);
    for (let i = 0; i < 300; i++) { Game.step(a, { right: true }); Game.step(b, { right: true }); }
    assert.deepStrictEqual(a, b);
  },
  "the player moves and stays inside the field"() {
    const s = Game.create(1), x = s.player.x;
    Game.step(s, { left: true });
    assert.ok(s.player.x < x);
    for (let i = 0; i < 600; i++) Game.step(s, { left: true, up: true });
    assert.strictEqual(s.player.x, s.player.r);
    assert.strictEqual(s.player.y, s.player.r);
  },
  "a spark gives a point and light"() {
    const s = Game.create(3);
    s.light = 0.5;
    s.spark = { x: s.player.x, y: s.player.y, r: 8 };
    Game.step(s, {});
    assert.strictEqual(s.score, 1);
    assert.ok(s.light > 0.7);
    assert.deepStrictEqual(s.events, ["spark"]);
  },
  "nothing moves while paused"() {
    const s = Game.create(3), x = s.player.x;
    Game.togglePause(s);
    Game.step(s, { left: true });
    assert.strictEqual(s.player.x, x);
    assert.strictEqual(s.light, 1);
    Game.togglePause(s);
    Game.step(s, { left: true });
    assert.ok(s.player.x < x);
  },
  "the game ends when the light is gone"() {
    const s = Game.create(3);
    s.spark = { x: 30, y: 30, r: 8 };
    for (let i = 0; i < 60 * 13; i++) Game.step(s, {});
    assert.strictEqual(s.over, true);
  }
};

let failed = 0;
for (const name of Object.keys(tests)) {
  try { tests[name](); } catch (e) { failed++; console.log("FAIL " + name + ": " + e.message); }
}
console.log(Object.keys(tests).length - failed + " passed, " + failed + " failed");
process.exit(failed ? 1 : 0);
