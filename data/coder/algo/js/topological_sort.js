// edges: [before, after]; returns the order, or null if there is a cycle
function topologicalSort(n, edges) {
  const out = Array.from({ length: n }, () => []), degree = new Array(n).fill(0);
  for (const [u, v] of edges) { out[u].push(v); degree[v]++; }
  const order = [];
  for (let i = 0; i < n; i++) if (!degree[i]) order.push(i);
  for (let h = 0; h < order.length; h++) {
    for (const v of out[order[h]]) if (--degree[v] === 0) order.push(v);
  }
  return order.length === n ? order : null;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 500; t++) {
  const n = 1 + rnd(8), e = [];
  for (let v = 0; v < n; v++) for (let u = 0; u < v; u++) if (!rnd(3)) e.push([u, v]);
  const order = topologicalSort(n, e);
  assert.strictEqual(new Set(order).size, n);
  e.forEach(([u, v]) => assert(order.indexOf(u) < order.indexOf(v)));
}
assert.strictEqual(topologicalSort(2, [[0, 1], [1, 0]]), null);
console.log('ok');
