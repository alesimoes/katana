const assert = require("assert"), fs = require("fs");
const Game = require("./src/logic.js"), open = require("./page.js");
for (let seed = 0; seed < 300; seed++) {
  const s = Game.create(seed); assert.strictEqual(s.thorns.length, 3);
  for (const t of s.thorns) { assert.strictEqual(t.r, 10); assert.ok(t.x >= 10 && t.x <= 630 && t.y >= 10 && t.y <= 390); assert.ok(Math.hypot(t.x - s.player.x, t.y - s.player.y) >= 80); }
  assert.deepStrictEqual(s, Game.create(seed));
}
assert.notDeepStrictEqual(Game.create(1).thorns, Game.create(2).thorns);
const start = () => { const s = Game.create(3); s.spark = { x: 30, y: 30, r: 8 }; s.thorns = [{ x: 600, y: 380, r: 10 }, { x: 600, y: 30, r: 10 }, { x: 30, y: 380, r: 10 }]; return s; };
const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-6, a + " is not " + b), fade = 0.08 / 60;
let s = start(); Game.step(s, {}); near(s.light, 1 - fade); assert.deepStrictEqual(s.events, []);
s = start(); s.thorns[1] = { x: s.player.x, y: s.player.y, r: 10 }; Game.step(s, {}); near(s.light, 0.8 - fade); assert.deepStrictEqual(s.events, ["thorn"]);
let hits = 1; for (let i = 1; i <= 57; i++) { Game.step(s, {}); hits += s.events.filter((e) => e === "thorn").length; } assert.strictEqual(hits, 1, "safe for one second");
for (let i = 0; i < 5; i++) { Game.step(s, {}); hits += s.events.filter((e) => e === "thorn").length; } assert.strictEqual(hits, 2, "hurts again after one second");
s = start(); s.light = 0.1; s.thorns[0] = { x: s.player.x, y: s.player.y, r: 10 }; Game.step(s, {}); assert.deepStrictEqual([s.light, s.over], [0, true]); assert.ok(s.events.includes("over"));
const page = open(); page.frames(5);
assert.strictEqual(page.circles().filter((c) => c.r === 10 && String(c.color).toLowerCase() === "#ff5a5a").length, 3, "three red thorns on the canvas");
assert.ok(Array.isArray(page.Game.TONES.thorn) && page.Game.TONES.thorn.length > 0);
page.key("keydown", "ArrowRight"); page.frames(30); page.key("keyup", "ArrowRight"); page.frames(30);
assert.ok(/thorn/i.test(fs.readFileSync("tests.js", "utf8")), "tests.js has no test of the thorns");
