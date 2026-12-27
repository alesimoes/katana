// first index i with v[i] >= x (v.length if none)
function lowerBound(v, x) {
  let lo = 0, hi = v.length;
  while (lo < hi) {
    const mid = (lo + hi) >>> 1;
    if (v[mid] < x) lo = mid + 1; else hi = mid;
  }
  return lo;
}

function binarySearch(v, x) {
  const i = lowerBound(v, x);
  return i < v.length && v[i] === x ? i : -1;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 300; t++) {
  const v = Array.from({ length: rnd(12) }, () => rnd(20)).sort((a, b) => a - b);
  const x = rnd(22) - 1;
  assert.strictEqual(lowerBound(v, x), v.filter((a) => a < x).length);
  assert.strictEqual(binarySearch(v, x), v.indexOf(x));
}
console.log('ok');
