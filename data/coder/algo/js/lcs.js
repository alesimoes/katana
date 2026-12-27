// longest common subsequence of two strings or arrays, as an array
function lcs(a, b) {
  const n = a.length, m = b.length;
  const d = Array.from({ length: n + 1 }, () => new Array(m + 1).fill(0));
  for (let i = n - 1; i >= 0; i--) {
    for (let j = m - 1; j >= 0; j--) d[i][j] = a[i] === b[j] ? d[i + 1][j + 1] + 1 : Math.max(d[i + 1][j], d[i][j + 1]);
  }
  const out = [];
  for (let i = 0, j = 0; i < n && j < m;) {
    if (a[i] === b[j]) { out.push(a[i]); i++; j++; } else if (d[i + 1][j] >= d[i][j + 1]) i++; else j++;
  }
  return out;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const word = (k) => Array.from({ length: rnd(k) }, () => 'abc'[rnd(3)]).join('');
const sub = (s, of) => { let k = 0; for (const ch of of) if (k < s.length && ch === s[k]) k++; return k === s.length; };
for (let t = 0; t < 1000; t++) {
  const a = word(9), b = word(9);
  let best = 0;
  for (let mask = 0; mask < 1 << a.length; mask++) {
    const s = [...a].filter((_, i) => (mask >> i) & 1);
    if (s.length > best && sub(s, b)) best = s.length;
  }
  const out = lcs(a, b);
  assert(out.length === best && sub(out, a) && sub(out, b));
}
console.log('ok');
