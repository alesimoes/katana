// edges [u, v, capacity], nodes 0..n-1, source != sink. Edmonds-Karp
function maxFlow(n, edges, source, sink) {
  const cap = Array.from({ length: n }, () => new Map());
  for (const [u, v, c] of edges) {
    cap[u].set(v, (cap[u].get(v) || 0) + c);
    if (!cap[v].has(u)) cap[v].set(u, 0);
  }
  let total = 0;
  for (;;) {
    const parent = new Array(n).fill(-1);
    parent[source] = source;
    const queue = [source];
    for (let h = 0; h < queue.length && parent[sink] < 0; h++) {
      for (const [v, c] of cap[queue[h]]) if (c > 0 && parent[v] < 0) { parent[v] = queue[h]; queue.push(v); }
    }
    if (parent[sink] < 0) return total;
    let push = Infinity;
    for (let v = sink; v !== source; v = parent[v]) push = Math.min(push, cap[parent[v]].get(v));
    for (let v = sink; v !== source; v = parent[v]) {
      cap[parent[v]].set(v, cap[parent[v]].get(v) - push);
      cap[v].set(parent[v], cap[v].get(parent[v]) + push);
    }
    total += push;
  }
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 500; t++) {
  const n = 2 + rnd(5);
  const e = Array.from({ length: rnd(12) }, () => [rnd(n), rnd(n), rnd(10)]);
  let cut = Infinity;
  for (let mask = 1; mask < 1 << n; mask += 2) {
    if ((mask >> (n - 1)) & 1) continue;
    let c = 0;
    for (const [u, v, w] of e) if ((mask >> u) & 1 && !((mask >> v) & 1)) c += w;
    cut = Math.min(cut, c);
  }
  assert.strictEqual(maxFlow(n, e, 0, n - 1), cut);
}
console.log('ok');
