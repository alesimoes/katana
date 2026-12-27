// returns a new sorted array; stable
function mergeSort(v, cmp = (a, b) => (a < b ? -1 : a > b ? 1 : 0)) {
  if (v.length < 2) return v.slice();
  const m = v.length >> 1;
  const left = mergeSort(v.slice(0, m), cmp), right = mergeSort(v.slice(m), cmp);
  const out = [];
  let i = 0, j = 0;
  while (i < left.length && j < right.length) out.push(cmp(right[j], left[i]) < 0 ? right[j++] : left[i++]);
  return out.concat(left.slice(i), right.slice(j));
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 300; t++) {
  const v = Array.from({ length: rnd(30) }, (_, i) => [rnd(5), i]);
  const want = v.slice().sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  assert.deepStrictEqual(mergeSort(v, (a, b) => a[0] - b[0]), want);
}
console.log('ok');
