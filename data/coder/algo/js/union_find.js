class UnionFind {
  constructor(n) {
    this.parent = Array.from({ length: n }, (_, i) => i);
    this.size = new Array(n).fill(1);
  }
  find(x) {
    const p = this.parent;
    while (p[x] !== x) x = p[x] = p[p[x]];
    return x;
  }
  union(a, b) {
    a = this.find(a); b = this.find(b);
    if (a === b) return false;
    if (this.size[a] < this.size[b]) [a, b] = [b, a];
    this.parent[b] = a;
    this.size[a] += this.size[b];
    return true;
  }
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const u = new UnionFind(40);
let label = Array.from({ length: 40 }, (_, i) => i);
for (let t = 0; t < 200; t++) {
  const a = rnd(40), b = rnd(40), la = label[a], lb = label[b];
  assert.strictEqual(u.union(a, b), la !== lb);
  label = label.map((x) => (x === lb ? la : x));
  for (let i = 0; i < 40; i++) assert.strictEqual(u.find(i) === u.find(a), label[i] === label[a]);
}
console.log('ok');
