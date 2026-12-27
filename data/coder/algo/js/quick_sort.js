function partition3(v, lo, hi) {
  const p = v[lo + Math.floor(Math.random() * (hi - lo))];
  let a = lo, i = lo, b = hi;
  while (i < b) {
    const x = v[i];
    if (x < p) { v[i++] = v[a]; v[a++] = x; }
    else if (x > p) { v[i] = v[--b]; v[b] = x; }
    else i++;
  }
  return [a, b];
}

// sorts in place
function quickSort(v, lo = 0, hi = v.length) {
  while (hi - lo > 1) {
    const [lt, gt] = partition3(v, lo, hi);
    if (lt - lo < hi - gt) { quickSort(v, lo, lt); lo = gt; }
    else { quickSort(v, gt, hi); hi = lt; }
  }
  return v;
}

// k-th smallest (k from 0); reorders v
function quickSelect(v, k) {
  let lo = 0, hi = v.length;
  for (;;) {
    const [lt, gt] = partition3(v, lo, hi);
    if (k < lt) hi = lt;
    else if (k >= gt) lo = gt;
    else return v[k];
  }
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 300; t++) {
  const v = Array.from({ length: 1 + rnd(40) }, () => rnd(15));
  const want = v.slice().sort((a, b) => a - b);
  assert.deepStrictEqual(quickSort(v.slice()), want);
  const k = rnd(v.length);
  assert.strictEqual(quickSelect(v.slice(), k), want[k]);
}
console.log('ok');
