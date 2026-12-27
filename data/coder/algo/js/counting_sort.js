// integers in [0, k)
function countingSort(v, k) {
  const count = new Array(k).fill(0);
  for (const x of v) count[x]++;
  const out = [];
  for (let x = 0; x < k; x++) for (let i = 0; i < count[x]; i++) out.push(x);
  return out;
}

// unsigned 32-bit integers, one byte per pass
function radixSort(v) {
  let a = Uint32Array.from(v), b = new Uint32Array(a.length);
  for (let shift = 0; shift < 32; shift += 8) {
    const count = new Array(257).fill(0);
    for (const x of a) count[((x >>> shift) & 255) + 1]++;
    for (let i = 0; i < 256; i++) count[i + 1] += count[i];
    for (const x of a) b[count[(x >>> shift) & 255]++] = x;
    [a, b] = [b, a];
  }
  return Array.from(a);
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
for (let t = 0; t < 200; t++) {
  const v = Array.from({ length: rnd(40) }, () => rnd(30));
  assert.deepStrictEqual(countingSort(v, 30), v.slice().sort((a, b) => a - b));
  const u = Array.from({ length: rnd(40) }, () => (rnd(1000000) * 4001) >>> 0);
  assert.deepStrictEqual(radixSort(u), u.slice().sort((a, b) => a - b));
}
console.log('ok');
