// graph: array of neighbour arrays; returns distances (-1 = unreachable)
function bfs(graph, source) {
  const dist = new Array(graph.length).fill(-1);
  dist[source] = 0;
  const queue = [source];
  for (let h = 0; h < queue.length; h++) {
    const u = queue[h];
    for (const v of graph[u]) {
      if (dist[v] < 0) { dist[v] = dist[u] + 1; queue.push(v); }
    }
  }
  return dist;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 500; t++) {
  const n = 1 + rnd(9);
  const g = Array.from({ length: n }, () => Array.from({ length: rnd(3) }, () => rnd(n)));
  const want = new Array(n).fill(99);
  want[0] = 0;
  for (let k = 0; k < n; k++) g.forEach((vs, u) => vs.forEach((v) => { want[v] = Math.min(want[v], want[u] + 1); }));
  assert.deepStrictEqual(bfs(g, 0), want.map((x) => (x >= 99 ? -1 : x)));
}
console.log('ok');
