// graph: array of [to, weight >= 0] lists; returns distances (Infinity = unreachable)
function dijkstra(graph, source) {
  const dist = new Array(graph.length).fill(Infinity), heap = [[0, source]];
  dist[source] = 0;
  const push = (item) => {
    let i = heap.length;
    heap.push(item);
    while (i && heap[(i - 1) >> 1][0] > item[0]) { heap[i] = heap[(i - 1) >> 1]; i = (i - 1) >> 1; }
    heap[i] = item;
  };
  const pop = () => {
    const top = heap[0], x = heap.pop();
    if (heap.length) {
      let i = 0;
      for (;;) {
        let c = 2 * i + 1;
        if (c >= heap.length) break;
        if (c + 1 < heap.length && heap[c + 1][0] < heap[c][0]) c++;
        if (heap[c][0] >= x[0]) break;
        heap[i] = heap[c]; i = c;
      }
      heap[i] = x;
    }
    return top;
  };
  while (heap.length) {
    const [d, u] = pop();
    if (d > dist[u]) continue;
    for (const [v, w] of graph[u]) {
      if (d + w < dist[v]) { dist[v] = d + w; push([d + w, v]); }
    }
  }
  return dist;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 1000; t++) {
  const n = 1 + rnd(9);
  const g = Array.from({ length: n }, () => Array.from({ length: rnd(4) }, () => [rnd(n), rnd(10)]));
  const want = new Array(n).fill(Infinity);
  want[0] = 0;
  for (let k = 0; k < n; k++) g.forEach((es, u) => es.forEach(([v, w]) => { want[v] = Math.min(want[v], want[u] + w); }));
  assert.deepStrictEqual(dijkstra(g, 0), want);
}
console.log('ok');
