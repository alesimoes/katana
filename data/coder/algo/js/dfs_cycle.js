// graph: array of neighbour arrays; returns one cycle as a list of nodes, or null
function findCycle(graph) {
  const colour = new Array(graph.length).fill(0), path = [], next = [];
  for (let root = 0; root < graph.length; root++) {
    if (colour[root]) continue;
    colour[root] = 1; path.push(root); next.push(0);
    while (path.length) {
      const u = path[path.length - 1];
      if (next[next.length - 1] === graph[u].length) { colour[u] = 2; path.pop(); next.pop(); continue; }
      const v = graph[u][next[next.length - 1]++];
      if (colour[v] === 1) return path.slice(path.indexOf(v));
      if (!colour[v]) { colour[v] = 1; path.push(v); next.push(0); }
    }
  }
  return null;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 2000; t++) {
  const n = 1 + rnd(6);
  const g = Array.from({ length: n }, () => Array.from({ length: rnd(3) }, () => rnd(n)));
  const reach = g.map((vs) => new Set(vs));
  for (let k = 0; k < n; k++) reach.forEach((s) => [...s].forEach((v) => reach[v].forEach((w) => s.add(w))));
  const c = findCycle(g);
  assert.strictEqual(c !== null, reach.some((s, u) => s.has(u)));
  if (c) c.forEach((u, i) => assert(g[u].includes(c[(i + 1) % c.length])));
}
console.log('ok');
