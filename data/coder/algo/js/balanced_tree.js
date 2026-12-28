// ordered set (treap): expected O(log n)
class Treap {
  constructor() { this.root = null; }
  static split(t, key) {
    if (!t) return [null, null];
    if (t.key < key) { const [a, b] = Treap.split(t.r, key); t.r = a; return [t, b]; }
    const [a, b] = Treap.split(t.l, key); t.l = b; return [a, t];
  }
  static join(a, b) {
    if (!a || !b) return a || b;
    if (a.pri > b.pri) { a.r = Treap.join(a.r, b); return a; }
    b.l = Treap.join(a, b.l); return b;
  }
  has(key) {
    let t = this.root;
    while (t && t.key !== key) t = key < t.key ? t.l : t.r;
    return !!t;
  }
  add(key) {
    if (this.has(key)) return false;
    const [a, b] = Treap.split(this.root, key);
    this.root = Treap.join(Treap.join(a, { key, pri: Math.random(), l: null, r: null }), b);
    return true;
  }
  delete(key) {
    let parent = null, side = null, t = this.root;
    while (t && t.key !== key) { parent = t; side = key < t.key ? 'l' : 'r'; t = t[side]; }
    if (!t) return false;
    const rest = Treap.join(t.l, t.r);
    if (parent) parent[side] = rest; else this.root = rest;
    return true;
  }
  ceiling(key) {
    let t = this.root, best;
    while (t) {
      if (t.key >= key) { best = t.key; t = t.l; } else t = t.r;
    }
    return best;
  }
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const s = new Treap(), ref = new Set();
for (let i = 0; i < 20000; i++) {
  const k = rnd(200), op = rnd(3);
  if (op === 0) { assert.strictEqual(s.add(k), !ref.has(k)); ref.add(k); }
  else if (op === 1) assert.strictEqual(s.delete(k), ref.delete(k));
  else {
    assert.strictEqual(s.has(k), ref.has(k));
    const above = [...ref].filter((a) => a >= k);
    assert.strictEqual(s.ceiling(k), above.length ? Math.min(...above) : undefined);
  }
}
console.log('ok');
