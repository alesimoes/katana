const assert = require("assert");
const { move } = require("./tiles.js");
const map = Object.freeze({ size: 16, rows: Object.freeze(["########", "#......#", "#..#...#", "#......#", "########"]) });
const is = (box, dx, dy, want) => {
  const got = move(map, Object.freeze(box), dx, dy);
  for (const k of ["x", "y"]) assert.ok(Math.abs(got[k] - want[k]) < 1e-6, JSON.stringify({ box, dx, dy, got, want }));
  assert.deepStrictEqual([got.hitX, got.hitY], [want.hitX, want.hitY], JSON.stringify({ box, dx, dy, got, want }));
};
is({ x: 20, y: 52, w: 12, h: 12 }, 5, 0, { x: 25, y: 52, hitX: 0, hitY: 0 });
is({ x: 20, y: 52, w: 12, h: 12 }, 5, 3, { x: 25, y: 52, hitX: 0, hitY: 1 });
is({ x: 20, y: 34, w: 12, h: 12 }, 500, 0, { x: 36, y: 34, hitX: 1, hitY: 0 });
is({ x: 100, y: 34, w: 12, h: 12 }, -500, 0, { x: 64, y: 34, hitX: -1, hitY: 0 });
is({ x: 50, y: 20, w: 10, h: 10 }, 0, 1000, { x: 50, y: 22, hitX: 0, hitY: 1 });
is({ x: 50, y: 50, w: 10, h: 10 }, 0, -1000, { x: 50, y: 48, hitX: 0, hitY: -1 });
is({ x: 36, y: 34, w: 12, h: 12 }, 0, 10, { x: 36, y: 44, hitX: 0, hitY: 0 });       // touches the side of a tile and slides
is({ x: 36, y: 34, w: 12, h: 12 }, 1, 0, { x: 36, y: 34, hitX: 1, hitY: 0 });
is({ x: 20.25, y: 20.5, w: 6, h: 6 }, 0.5, -0.25, { x: 20.75, y: 20.25, hitX: 0, hitY: 0 });
const open = Object.freeze({ size: 10, rows: ["...", "...", "..."] });
assert.deepStrictEqual(move(open, { x: 5, y: 5, w: 4, h: 4 }, 100, -100), { x: 26, y: 0, hitX: 1, hitY: -1 });
// against a slow reference, one tile at a time
let seed = 9; const rnd = (n) => { seed = (Math.imul(seed, 1103515245) + 12345) >>> 0; return (seed >>> 8) % n; };
for (let c = 0; c < 3000; c++) {
  const W = 6 + rnd(6), H = 6 + rnd(4), size = 8, rows = Array.from({ length: H }, () => Array.from({ length: W }, () => (rnd(5) ? "." : "#")).join(""));
  const solid = (x, y) => x < 0 || y < 0 || x >= W || y >= H || rows[y][x] === "#";
  const w = 1 + rnd(20), h = 1 + rnd(20);
  const clear = (x, y) => { for (let j = Math.floor(y / size); j * size < y + h; j++) for (let i = Math.floor(x / size); i * size < x + w; i++) if (solid(i, j)) return false; return true; };
  let x = rnd(W * size), y = rnd(H * size); if (!clear(x, y)) continue;
  const dx = rnd(121) - 60, dy = rnd(121) - 60, box = { x, y, w, h }; let hx = 0, hy = 0;
  for (let k = 0; k < Math.abs(dx); k++) { if (!clear(x + Math.sign(dx), y)) { hx = Math.sign(dx); break; } x += Math.sign(dx); }
  for (let k = 0; k < Math.abs(dy); k++) { if (!clear(x, y + Math.sign(dy))) { hy = Math.sign(dy); break; } y += Math.sign(dy); }
  const g = move({ size, rows }, box, dx, dy);
  assert.deepStrictEqual([g.x, g.y, g.hitX + 0, g.hitY + 0], [x, y, hx, hy], JSON.stringify({ rows, box, dx, dy, g }));
}
