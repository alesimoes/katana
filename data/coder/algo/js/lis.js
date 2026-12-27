// one strictly increasing subsequence of maximum length, O(n log n)
function longestIncreasingSubsequence(v) {
  const tails = [], prev = new Array(v.length).fill(-1);    // tails: indexes into v
  v.forEach((x, i) => {
    let lo = 0, hi = tails.length;
    while (lo < hi) { const m = (lo + hi) >> 1; if (v[tails[m]] < x) lo = m + 1; else hi = m; }
    prev[i] = lo ? tails[lo - 1] : -1;
    tails[lo] = i;
  });
  const out = [];
  for (let i = tails.length ? tails[tails.length - 1] : -1; i >= 0; i = prev[i]) out.push(v[i]);
  return out.reverse();
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const word = (k) => Array.from({ length: rnd(k) }, () => 'abc'[rnd(3)]).join('');
for (let t = 0; t < 1000; t++) {
  const v = Array.from({ length: rnd(20) }, () => rnd(10));
  const best = [];
  v.forEach((x, i) => { best[i] = 1 + Math.max(0, ...best.slice(0, i).filter((_, j) => v[j] < x)); });
  const out = longestIncreasingSubsequence(v);
  assert.strictEqual(out.length, Math.max(0, ...best));
  out.forEach((x, i) => assert(i === 0 || out[i - 1] < x));
}
console.log('ok');
