const assert = require("assert"), vm = require("vm"), fs = require("fs");
const T = require("./ai.js");
const L = [[0, 1, 2], [3, 4, 5], [6, 7, 8], [0, 3, 6], [1, 4, 7], [2, 5, 8], [0, 4, 8], [2, 4, 6]];
const win = (b) => { for (const [a, c, d] of L) if (b[a] && b[a] === b[c] && b[a] === b[d]) return b[a]; return b.includes(null) ? null : "draw"; };
const other = (p) => (p === "X" ? "O" : "X"), put = (b, i, p) => b.map((c, k) => (k === i ? p : c));
const memo = new Map();
const value = (b, p) => {            // best result for p, who moves now: 1, 0 or -1
  const w = win(b); if (w) return w === "draw" ? 0 : w === p ? 1 : -1;
  const k = p + b.map((c) => c || ".").join(""); if (memo.has(k)) return memo.get(k);
  let v = -1; b.forEach((c, i) => { if (!c) v = Math.max(v, -value(put(b, i, p), other(p))); });
  memo.set(k, v); return v;
};
const seen = new Set(); let n = 0;
(function walk(b, p) {
  const k = b.map((c) => c || ".").join(""); if (seen.has(k)) return; seen.add(k);
  assert.strictEqual(T.winner(b), win(b), k);
  const copy = b.slice(), m = T.bestMove(b, p); assert.deepStrictEqual(b, copy, "the board was changed");
  if (win(b)) { assert.strictEqual(m, null, "game over " + k); return; }
  n++;
  assert.ok(Number.isInteger(m) && m >= 0 && m < 9 && b[m] === null, "illegal move " + m + " in " + k);
  assert.ok(-value(put(b, m, p), other(p)) >= Math.min(0, value(b, p)), "loses a position that was not lost: " + k);
  const now = (q) => b.map((c, i) => (!c && win(put(b, i, q)) === q ? i : -1)).filter((i) => i >= 0);
  if (now(p).length) assert.ok(now(p).includes(m), "missed the win in " + k);
  else if (now(other(p)).length) assert.ok(now(other(p)).includes(m), "did not block in " + k);
  b.forEach((c, i) => { if (!c) walk(put(b, i, p), other(p)); });
})(Array(9).fill(null), "X");
assert.ok(n > 4000);
const t = Date.now(); T.bestMove(Array(9).fill(null), "X"); assert.ok(Date.now() - t < 1000);
const box = {}; box.window = box; vm.createContext(box); vm.runInContext(fs.readFileSync("ai.js", "utf8"), box);
assert.strictEqual(vm.runInContext('TicTacToe.winner(["X","X","X",null,null,null,"O","O",null])', box), "X");
