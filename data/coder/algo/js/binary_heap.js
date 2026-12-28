// min-heap with an optional comparator
class Heap {
  constructor(cmp = (a, b) => a - b) { this.v = []; this.cmp = cmp; }
  get size() { return this.v.length; }
  push(x) {
    const v = this.v;
    let i = v.length;
    v.push(x);
    while (i > 0) {
      const p = (i - 1) >> 1;
      if (this.cmp(v[p], x) <= 0) break;
      v[i] = v[p]; i = p;
    }
    v[i] = x;
  }
  pop() {
    const v = this.v;
    const top = v[0], x = v.pop();
    if (v.length) {
      let i = 0;
      for (;;) {
        let c = 2 * i + 1;
        if (c >= v.length) break;
        if (c + 1 < v.length && this.cmp(v[c + 1], v[c]) < 0) c++;
        if (this.cmp(v[c], x) >= 0) break;
        v[i] = v[c]; i = c;
      }
      v[i] = x;
    }
    return top;
  }
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 200; t++) {
  const a = Array.from({ length: rnd(60) }, () => rnd(50));
  const h = new Heap();
  a.forEach((x) => h.push(x));
  const out = [];
  while (h.size) out.push(h.pop());
  assert.deepStrictEqual(out, a.slice().sort((x, y) => x - y));
}
console.log('ok');
