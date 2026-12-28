// undirected edges [u, v, weight]; returns { total, edges }
function kruskal(n, edges) {
  const parent = Array.from({ length: n }, (_, i) => i);
  const find = (x) => {
    while (parent[x] !== x) x = parent[x] = parent[parent[x]];
    return x;
  };
  let total = 0;
  const chosen = [];
  for (const e of edges.slice().sort((a, b) => a[2] - b[2])) {
    const a = find(e[0]), b = find(e[1]);
    if (a !== b) { parent[a] = b; total += e[2]; chosen.push(e); }
  }
  return { total, edges: chosen };
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const r = kruskal(4, [[0, 1, 10], [0, 2, 6], [0, 3, 5], [1, 3, 15], [2, 3, 4]]);
assert.strictEqual(r.total, 19);
assert.strictEqual(r.edges.length, 3);
assert.strictEqual(kruskal(4, [[0, 1, 1]]).total, 1);
assert.strictEqual(kruskal(1, []).total, 0);
console.log('ok');
