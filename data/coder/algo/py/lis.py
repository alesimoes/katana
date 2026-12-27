from bisect import bisect_left

def longest_increasing_subsequence(v):
    """One strictly increasing subsequence of maximum length, O(n log n)."""
    tails, index, prev = [], [], [-1] * len(v)
    for i, x in enumerate(v):
        k = bisect_left(tails, x)
        prev[i] = index[k - 1] if k else -1
        if k == len(tails):
            tails.append(x)
            index.append(i)
        else:
            tails[k], index[k] = x, i
    out, i = [], index[-1] if index else -1
    while i >= 0:
        out.append(v[i])
        i = prev[i]
    return out[::-1]

# --- tests ---
import random
for _ in range(1000):
    v = [random.randrange(10) for _ in range(random.randrange(20))]
    out = longest_increasing_subsequence(v)
    best = []
    for i, x in enumerate(v):
        best.append(1 + max((best[j] for j in range(i) if v[j] < x), default=0))
    assert len(out) == max(best, default=0)
    assert all(a < b for a, b in zip(out, out[1:]))
    it = iter(v)
    assert all(x in it for x in out)
print("ok")
