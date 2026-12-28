from random import random as _priority

class _Node:
    __slots__ = ("key", "pri", "l", "r")

    def __init__(self, key):
        self.key, self.pri, self.l, self.r = key, _priority(), None, None

def _split(t, key):
    if t is None:
        return None, None
    if t.key < key:
        t.r, right = _split(t.r, key)
        return t, right
    left, t.l = _split(t.l, key)
    return left, t

def _join(a, b):
    if a is None or b is None:
        return a or b
    if a.pri > b.pri:
        a.r = _join(a.r, b)
        return a
    b.l = _join(a, b.l)
    return b

class Treap:
    """Ordered set with expected O(log n) operations."""

    def __init__(self):
        self.root = None

    def __contains__(self, key):
        t = self.root
        while t and t.key != key:
            t = t.l if key < t.key else t.r
        return t is not None

    def add(self, key):
        if key not in self:
            left, right = _split(self.root, key)
            self.root = _join(_join(left, _Node(key)), right)

    def discard(self, key):
        if key in self:
            left, right = _split(self.root, key)
            t, parent = right, None
            while t.l:                      # the key is the smallest of the right part
                parent, t = t, t.l
            if parent:
                parent.l = t.r
            else:
                right = t.r
            self.root = _join(left, right)

    def ceiling(self, key):
        t, best = self.root, None
        while t:
            if t.key >= key:
                best, t = t.key, t.l
            else:
                t = t.r
        return best

# --- tests ---
import random
s, ref = Treap(), set()
for _ in range(20000):
    k, op = random.randrange(200), random.randrange(3)
    if op == 0:
        s.add(k)
        ref.add(k)
    elif op == 1:
        s.discard(k)
        ref.discard(k)
    else:
        assert (k in s) == (k in ref)
        assert s.ceiling(k) == min((a for a in ref if a >= k), default=None)
print("ok")
