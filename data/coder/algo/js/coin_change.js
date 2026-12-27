// fewest coins that make amount, or -1
function minCoins(coins, amount) {
  const best = [0];
  for (let a = 1; a <= amount; a++) {
    best[a] = Math.min(Infinity, ...coins.filter((c) => c <= a).map((c) => best[a - c] + 1));
  }
  return best[amount] === Infinity ? -1 : best[amount];
}

// number of multisets of coins (distinct values) that make amount; BigInt
function countWays(coins, amount) {
  const ways = new Array(amount + 1).fill(0n);
  ways[0] = 1n;
  for (const c of coins) for (let a = c; a <= amount; a++) ways[a] += ways[a - c];
  return ways[amount];
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const word = (k) => Array.from({ length: rnd(k) }, () => 'abc'[rnd(3)]).join('');
assert.strictEqual(minCoins([1, 3, 4], 6), 2);
assert.strictEqual(minCoins([2], 3), -1);
assert.strictEqual(minCoins([5], 0), 0);
assert.strictEqual(countWays([1, 2, 5], 5), 4n);
assert.strictEqual(countWays([2], 3), 0n);
for (let a = 0; a < 60; a++) {
  let ways = 0, best = -1;
  for (let x = 0; x <= a; x++) for (let y = 0; x + 3 * y <= a; y++) {
    const rest = a - x - 3 * y;
    if (rest % 4) continue;
    ways++;
    const n = x + y + rest / 4;
    if (best < 0 || n < best) best = n;
  }
  assert.strictEqual(minCoins([1, 3, 4], a), best);
  assert.strictEqual(countWays([1, 3, 4], a), BigInt(ways));
}
console.log('ok');
