// fixed capacity FIFO; push returns false when full
class RingBuffer {
  constructor(capacity) { this.v = new Array(capacity); this.head = 0; this.length = 0; }
  push(x) {
    if (this.length === this.v.length) return false;
    this.v[(this.head + this.length++) % this.v.length] = x;
    return true;
  }
  shift() {
    if (!this.length) return undefined;
    const x = this.v[this.head];
    this.v[this.head] = undefined;
    this.head = (this.head + 1) % this.v.length;
    this.length--;
    return x;
  }
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const r = new RingBuffer(5), ref = [];
for (let t = 0; t < 2000; t++) {
  if (rnd(3)) {
    assert.strictEqual(r.push(t), ref.length < 5);
    if (ref.length < 5) ref.push(t);
  } else assert.strictEqual(r.shift(), ref.shift());
  assert.strictEqual(r.length, ref.length);
}
console.log('ok');
