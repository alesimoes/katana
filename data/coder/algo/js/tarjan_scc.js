// graph: array of neighbour arrays; components in reverse topological order
function tarjanScc(graph) {
  const n = graph.length, index = new Array(n).fill(-1), low = new Array(n), on = new Array(n).fill(false);
  const stack = [], out = [];
  let clock = 0;
  const open = (v) => { index[v] = low[v] = clock++; stack.push(v); on[v] = true; return [v, 0]; };
  for (let root = 0; root < n; root++) {
    if (index[root] >= 0) continue;
    const work = [open(root)];
    while (work.length) {
      const frame = work[work.length - 1], u = frame[0];
      if (frame[1] < graph[u].length) {
        const v = graph[u][frame[1]++];
        if (index[v] < 0) work.push(open(v));
        else if (on[v]) low[u] = Math.min(low[u], index[v]);
        continue;
      }
      work.pop();
      if (work.length) { const p = work[work.length - 1][0]; low[p] = Math.min(low[p], low[u]); }
      if (low[u] === index[u]) {
        const comp = stack.splice(stack.indexOf(u));
        comp.forEach((v) => { on[v] = false; });
        out.push(comp);
      }
    }
  }
  return out;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 2000; t++) {
  const n = 1 + rnd(7);
  const g = Array.from({ length: n }, () => Array.from({ length: rnd(3) }, () => rnd(n)));
  const reach = g.map((vs, u) => new Set([u, ...vs]));
  for (let k = 0; k < n; k++) reach.forEach((s) => [...s].forEach((v) => reach[v].forEach((w) => s.add(w))));
  const id = new Array(n);
  tarjanScc(g).forEach((c, i) => c.forEach((v) => { id[v] = i; }));
  for (let u = 0; u < n; u++) for (let v = 0; v < n; v++) assert.strictEqual(id[u] === id[v], reach[u].has(v) && reach[v].has(u));
}
console.log('ok');
