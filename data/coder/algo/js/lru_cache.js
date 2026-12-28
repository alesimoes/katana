// Map keeps insertion order, so the first key is the least recently used
class LRUCache {
  constructor(capacity) { this.capacity = capacity; this.data = new Map(); }
  get(key) {
    if (!this.data.has(key)) return undefined;
    const v = this.data.get(key);
    this.data.delete(key);
    this.data.set(key, v);
    return v;
  }
  put(key, value) {
    this.data.delete(key);
    this.data.set(key, value);
    if (this.data.size > this.capacity) this.data.delete(this.data.keys().next().value);
  }
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const c = new LRUCache(2);
c.put(1, 'a'); c.put(2, 'b');
assert.strictEqual(c.get(1), 'a');
c.put(3, 'c');
assert.strictEqual(c.get(2), undefined);
assert.strictEqual(c.get(1), 'a');
assert.strictEqual(c.get(3), 'c');
c.put(1, 'z'); c.put(4, 'd');
assert.strictEqual(c.get(3), undefined);
assert.strictEqual(c.get(1), 'z');
console.log('ok');
