// Levenshtein distance, one row of memory
function editDistance(a, b) {
  const row = Array.from({ length: b.length + 1 }, (_, j) => j);
  for (let i = 1; i <= a.length; i++) {
    let diag = row[0];
    row[0] = i;
    for (let j = 1; j <= b.length; j++) {
      const up = row[j];
      row[j] = Math.min(diag + (a[i - 1] === b[j - 1] ? 0 : 1), up + 1, row[j - 1] + 1);
      diag = up;
    }
  }
  return row[b.length];
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const word = (k) => Array.from({ length: rnd(k) }, () => 'abc'[rnd(3)]).join('');
const naive = (a, b) => (!a || !b ? a.length + b.length
  : Math.min(naive(a.slice(1), b.slice(1)) + (a[0] === b[0] ? 0 : 1), naive(a.slice(1), b) + 1, naive(a, b.slice(1)) + 1));
for (let t = 0; t < 500; t++) {
  const a = word(7), b = word(7);
  assert.strictEqual(editDistance(a, b), naive(a, b));
}
assert.strictEqual(editDistance('kitten', 'sitting'), 3);
console.log('ok');
