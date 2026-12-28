// length of the longest substring without repeated characters
function longestUnique(s) {
  const last = new Map();
  let start = 0, best = 0;
  for (let i = 0; i < s.length; i++) {
    start = Math.max(start, last.get(s[i]) || 0);
    last.set(s[i], i + 1);
    best = Math.max(best, i + 1 - start);
  }
  return best;
}

// maximum of every window of size k, O(n)
function windowMax(v, k) {
  const q = [], out = [];
  let h = 0;
  for (let i = 0; i < v.length; i++) {
    while (q.length > h && v[q[q.length - 1]] <= v[i]) q.pop();
    q.push(i);
    if (q[h] <= i - k) h++;
    if (i >= k - 1) out.push(v[q[h]]);
  }
  return out;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const word = (k) => Array.from({ length: rnd(k) }, () => 'abc'[rnd(3)]).join('');
for (let t = 0; t < 2000; t++) {
  const s = word(20);
  let want = 0;
  for (let i = 0; i < s.length; i++) {
    for (let j = i + 1; j <= s.length; j++) if (new Set(s.slice(i, j)).size === j - i) want = Math.max(want, j - i);
  }
  assert.strictEqual(longestUnique(s), want);
  const v = Array.from({ length: 1 + rnd(20) }, () => rnd(50));
  const k = 1 + rnd(v.length);
  assert.deepStrictEqual(windowMax(v, k), v.slice(0, v.length - k + 1).map((_, i) => Math.max(...v.slice(i, i + k))));
}
console.log('ok');
