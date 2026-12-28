class Heap:
    """Min-heap. The stdlib equivalent is heapq (heappush, heappop, heapify)."""

    def __init__(self, items=()):
        self.v = list(items)
        for i in range(len(self.v) // 2 - 1, -1, -1):
            self._down(i)

    def push(self, x):
        v = self.v
        v.append(x)
        i = len(v) - 1
        while i and v[(i - 1) // 2] > x:
            v[i] = v[(i - 1) // 2]
            i = (i - 1) // 2
        v[i] = x

    def pop(self):
        top = self.v[0]
        last = self.v.pop()
        if self.v:
            self.v[0] = last
            self._down(0)
        return top

    def _down(self, i):
        v, n = self.v, len(self.v)
        x = v[i]
        while 2 * i + 1 < n:
            c = 2 * i + 1
            if c + 1 < n and v[c + 1] < v[c]:
                c += 1
            if v[c] >= x:
                break
            v[i] = v[c]
            i = c
        v[i] = x

    def __len__(self):
        return len(self.v)

# --- tests ---
import random
for _ in range(200):
    a = [random.randrange(50) for _ in range(random.randrange(40))]
    b = [random.randrange(50) for _ in range(random.randrange(40))]
    h = Heap(a)
    for x in b:
        h.push(x)
    assert [h.pop() for _ in range(len(h))] == sorted(a + b)
print("ok")
