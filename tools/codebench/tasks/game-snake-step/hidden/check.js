const assert = require("assert");
const { create, step } = require("./snake.js");
const at = (a, b) => a.x === b.x && a.y === b.y;
const freeze = (o) => { if (o && typeof o === "object") { Object.values(o).forEach(freeze); Object.freeze(o); } return o; };
let s = freeze(create({ width: 11, height: 7, seed: 1 }));
assert.deepStrictEqual(s.snake, [{ x: 5, y: 3 }, { x: 4, y: 3 }, { x: 3, y: 3 }]);
assert.deepStrictEqual([s.dir, s.score, s.over], ["right", 0, false]);
const away = (st) => ({ ...st, food: { x: 0, y: 0 } });
s = freeze(away(s));
let t = step(s, "left"); assert.deepStrictEqual(t.snake[0], { x: 6, y: 3 }, "no U turn");
t = step(s, "up"); assert.deepStrictEqual([t.snake[0], t.dir, t.snake.length], [{ x: 5, y: 2 }, "up", 3]);
t = step(s); assert.deepStrictEqual(t.snake, [{ x: 6, y: 3 }, { x: 5, y: 3 }, { x: 4, y: 3 }]);
// eats and grows
t = step(freeze({ ...s, food: { x: 6, y: 3 } }));
assert.deepStrictEqual([t.snake.length, t.score, t.snake[3]], [4, 1, { x: 3, y: 3 }]);
assert.ok(!t.snake.some((c) => at(c, t.food)));
// wall
t = s; for (let i = 0; i < 5; i++) t = freeze(step(t)); assert.strictEqual(t.over, false);
const hit = freeze(step(t)); assert.strictEqual(hit.over, true); assert.deepStrictEqual(hit.snake, t.snake); assert.deepStrictEqual(step(hit, "up"), hit);
// the cell of the tail is free, the body is not
const ring = [{ x: 4, y: 2 }, { x: 4, y: 3 }, { x: 5, y: 3 }, { x: 5, y: 2 }];
t = step(freeze({ ...s, snake: ring, dir: "up" }), "right"); assert.strictEqual(t.over, false); assert.deepStrictEqual(t.snake[0], { x: 5, y: 2 });
t = step(freeze({ ...s, snake: [...ring, { x: 6, y: 2 }], dir: "up" }), "right"); assert.strictEqual(t.over, true);
// the same seed gives the same game; the food never lands on the snake
const play = (seed) => {
  let g = create({ width: 6, height: 6, seed }), log = []; const loop = [];
  for (let y = 0; y < 6; y++) for (let k = 1; k < 6; k++) loop.push({ x: y % 2 ? 6 - k : k, y });
  for (let y = 5; y >= 0; y--) loop.push({ x: 0, y });
  loop.reverse();                // the first move goes on to the right
  for (let i = 0; i < 3000 && !g.over; i++) {
    const h = g.snake[0], n = loop[(loop.findIndex((c) => at(c, h)) + 1) % loop.length];
    g = freeze(step(g, n.x > h.x ? "right" : n.x < h.x ? "left" : n.y > h.y ? "down" : "up"));
    if (g.food) { assert.ok(!g.snake.some((c) => at(c, g.food)), "food on the snake"); assert.ok(g.food.x >= 0 && g.food.x < 6 && g.food.y >= 0 && g.food.y < 6); log.push(g.food.x + "," + g.food.y); }
  }
  return [g, log.join(" ")];
};
const [a, la] = play(7), [b, lb] = play(7), [, lc] = play(8);
assert.deepStrictEqual(a, b); assert.strictEqual(la, lb); assert.notStrictEqual(la, lc);
assert.deepStrictEqual([a.over, a.won, a.food, a.snake.length, a.score], [true, true, null, 36, 33]);
assert.ok(!/Math\.random|Date\b/.test(require("fs").readFileSync("snake.js", "utf8").replace(/\/\/.*|\/\*[^]*?\*\//g, "")));
