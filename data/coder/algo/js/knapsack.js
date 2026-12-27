// items: [weight, value] with integer weights; best total value within capacity
function knapsack01(items, capacity) {
  const best = new Array(capacity + 1).fill(0);
  for (const [w, v] of items) {
    for (let c = capacity; c >= w; c--) best[c] = Math.max(best[c], best[c - w] + v);
  }
  return best[capacity];
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const word = (k) => Array.from({ length: rnd(k) }, () => 'abc'[rnd(3)]).join('');
for (let t = 0; t < 1000; t++) {
  const items = Array.from({ length: rnd(9) }, () => [rnd(10), rnd(20)]);
  const cap = rnd(30);
  let want = 0;
  for (let mask = 0; mask < 1 << items.length; mask++) {
    const sel = items.filter((_, i) => (mask >> i) & 1);
    if (sel.reduce((a, x) => a + x[0], 0) <= cap) want = Math.max(want, sel.reduce((a, x) => a + x[1], 0));
  }
  assert.strictEqual(knapsack01(items, cap), want);
}
console.log('ok');
