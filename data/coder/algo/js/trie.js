class Trie {
  constructor() { this.children = new Map(); this.end = false; }
  insert(word) {
    let node = this;
    for (const ch of word) {
      if (!node.children.has(ch)) node.children.set(ch, new Trie());
      node = node.children.get(ch);
    }
    node.end = true;
  }
  walk(prefix) {
    let node = this;
    for (const ch of prefix) {
      node = node.children.get(ch);
      if (!node) return null;
    }
    return node;
  }
  has(word) {
    const node = this.walk(word);
    return !!node && node.end;
  }
  // all words starting with prefix, in order (autocomplete)
  withPrefix(prefix) {
    const start = this.walk(prefix);
    const out = [], stack = start ? [[prefix, start]] : [];
    while (stack.length) {
      const [word, node] = stack.pop();
      if (node.end) out.push(word);
      for (const ch of [...node.children.keys()].sort().reverse()) stack.push([word + ch, node.children.get(ch)]);
    }
    return out;
  }
}

// --- tests ---
const assert = require('assert');
let seed = 7;
const rnd = (n) => (seed = (seed * 48271) % 2147483647) % n;
const word = () => Array.from({ length: 1 + rnd(4) }, () => 'abc'[rnd(3)]).join('');
for (let t = 0; t < 200; t++) {
  const words = Array.from({ length: 8 }, word);
  const trie = new Trie();
  words.forEach((w) => trie.insert(w));
  const q = word().slice(0, rnd(3));
  assert.deepStrictEqual(trie.withPrefix(q), [...new Set(words.filter((w) => w.startsWith(q)))].sort());
  assert.strictEqual(trie.has(q), words.includes(q));
}
console.log('ok');
