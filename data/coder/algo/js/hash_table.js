// In real code use Map. Counting and grouping with it:
function countBy(items, key = (x) => x) {
  const m = new Map();
  for (const x of items) {
    const k = key(x);
    m.set(k, (m.get(k) || 0) + 1);
  }
  return m;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const c = countBy(['a', 'b', 'a', 'constructor', 'a']);
assert.strictEqual(c.get('a'), 3);
assert.strictEqual(c.get('constructor'), 1);
assert.strictEqual(c.size, 3);
assert.strictEqual(countBy([1, 2, 3], (x) => x % 2).get(1), 2);
console.log('ok');
