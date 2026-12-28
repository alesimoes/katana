class Trie:
    def __init__(self):
        self.children = {}
        self.end = False

    def insert(self, word):
        node = self
        for ch in word:
            node = node.children.setdefault(ch, Trie())
        node.end = True

    def _walk(self, prefix):
        node = self
        for ch in prefix:
            node = node.children.get(ch)
            if node is None:
                return None
        return node

    def __contains__(self, word):
        node = self._walk(word)
        return node is not None and node.end

    def with_prefix(self, prefix):
        """All words starting with prefix, in order (autocomplete)."""
        start = self._walk(prefix)
        out, stack = [], [(prefix, start)] if start else []
        while stack:
            word, node = stack.pop()
            if node.end:
                out.append(word)
            for ch in sorted(node.children, reverse=True):
                stack.append((word + ch, node.children[ch]))
        return out

# --- tests ---
import random
for _ in range(200):
    words = ["".join(random.choice("abc") for _ in range(random.randrange(1, 5))) for _ in range(8)]
    t = Trie()
    for w in words:
        t.insert(w)
    q = "".join(random.choice("abc") for _ in range(random.randrange(3)))
    assert t.with_prefix(q) == sorted({w for w in words if w.startswith(q)})
    assert (q in t) == (q in words)
print("ok")
