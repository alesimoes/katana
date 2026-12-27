// edges: [u, v, weight]; returns distances, or null if a negative cycle is reachable
function bellmanFord(n, edges, source) {
  const dist = new Array(n).fill(Infinity);
  dist[source] = 0;
  for (let round = 0; round <= n; round++) {
    let changed = false;
    for (const [u, v, w] of edges) {
      if (dist[u] + w < dist[v]) { dist[v] = dist[u] + w; changed = true; }
    }
    if (!changed) return dist;
  }
  return null;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
assert.deepStrictEqual(bellmanFord(3, [[0, 1, 4], [0, 2, 5], [2, 1, -3]], 0), [0, 2, 5]);
assert.strictEqual(bellmanFord(2, [[0, 1, 1], [1, 0, -2]], 0), null);
assert.deepStrictEqual(bellmanFord(3, [[1, 2, -1], [2, 1, -1]], 0), [0, Infinity, Infinity]);
for (let t = 0; t < 500; t++) {
  const n = 1 + rnd(6);
  const e = Array.from({ length: rnd(10) }, () => [rnd(n), rnd(n), rnd(9)]);
  const want = new Array(n).fill(Infinity);
  want[0] = 0;
  for (let k = 0; k < n; k++) e.forEach(([u, v, w]) => { want[v] = Math.min(want[v], want[u] + w); });
  assert.deepStrictEqual(bellmanFord(n, e, 0), want);
}
console.log('ok');
