class HashMap:
    """How a hash map works (open addressing). In real Python code use dict."""
    _EMPTY = object()

    def __init__(self):
        self.slots = [self._EMPTY] * 16
        self.n = 0

    def _find(self, key):
        mask = len(self.slots) - 1
        i = hash(key) & mask
        while self.slots[i] is not self._EMPTY and self.slots[i][0] != key:
            i = (i + 1) & mask
        return i

    def set(self, key, value):
        if 4 * (self.n + 1) > 3 * len(self.slots):
            old = [s for s in self.slots if s is not self._EMPTY]
            self.slots = [self._EMPTY] * (2 * len(self.slots))
            for k, v in old:
                self.slots[self._find(k)] = (k, v)
        i = self._find(key)
        self.n += self.slots[i] is self._EMPTY
        self.slots[i] = (key, value)

    def get(self, key, default=None):
        s = self.slots[self._find(key)]
        return default if s is self._EMPTY else s[1]

    def delete(self, key):
        mask = len(self.slots) - 1
        i = self._find(key)
        if self.slots[i] is self._EMPTY:
            return False
        j = (i + 1) & mask
        while self.slots[j] is not self._EMPTY:
            home = hash(self.slots[j][0]) & mask
            if (j - home) & mask >= (j - i) & mask:
                self.slots[i] = self.slots[j]
                i = j
            j = (j + 1) & mask
        self.slots[i] = self._EMPTY
        self.n -= 1
        return True

# --- tests ---
import random
m, ref = HashMap(), {}
for t in range(20000):
    k, op = "k%d" % random.randrange(300), random.randrange(3)
    if op == 0:
        m.set(k, t)
        ref[k] = t
    elif op == 1:
        assert m.delete(k) == (ref.pop(k, None) is not None)
    else:
        assert m.get(k) == ref.get(k)
    assert m.n == len(ref)
print("ok")
