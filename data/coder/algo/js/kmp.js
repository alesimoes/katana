// start positions of every occurrence, overlaps included
function kmpSearch(text, pattern) {
  if (!pattern) return [];
  const fail = new Array(pattern.length).fill(0), out = [];
  for (let i = 1, k = 0; i < pattern.length; i++) {
    while (k && pattern[i] !== pattern[k]) k = fail[k - 1];
    if (pattern[i] === pattern[k]) k++;
    fail[i] = k;
  }
  for (let i = 0, k = 0; i < text.length; i++) {
    while (k && text[i] !== pattern[k]) k = fail[k - 1];
    if (text[i] === pattern[k]) k++;
    if (k === pattern.length) { out.push(i - k + 1); k = fail[k - 1]; }
  }
  return out;
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const word = (k) => Array.from({ length: rnd(k) }, () => 'abc'[rnd(3)]).join('');
for (let t = 0; t < 3000; t++) {
  const s = word(40), p = word(5) + 'a';
  const want = [];
  for (let i = 0; i < s.length; i++) if (s.startsWith(p, i)) want.push(i);
  assert.deepStrictEqual(kmpSearch(s, p), want);
}
console.log('ok');
