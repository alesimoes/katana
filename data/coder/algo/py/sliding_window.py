from collections import deque

def longest_unique(s):
    """Length of the longest substring without repeated characters."""
    last, start, best = {}, 0, 0
    for i, ch in enumerate(s):
        start = max(start, last.get(ch, 0))
        last[ch] = i + 1
        best = max(best, i + 1 - start)
    return best

def window_max(v, k):
    """Maximum of every window of size k, O(n)."""
    q, out = deque(), []
    for i, x in enumerate(v):
        while q and v[q[-1]] <= x:
            q.pop()
        q.append(i)
        if q[0] <= i - k:
            q.popleft()
        if i >= k - 1:
            out.append(v[q[0]])
    return out

# --- tests ---
import random
for _ in range(2000):
    s = "".join(random.choice("abcd") for _ in range(random.randrange(20)))
    want = max((j - i for i in range(len(s)) for j in range(i + 1, len(s) + 1) if len(set(s[i:j])) == j - i), default=0)
    assert longest_unique(s) == want
    v = [random.randrange(50) for _ in range(random.randrange(1, 20))]
    k = random.randrange(1, len(v) + 1)
    assert window_max(v, k) == [max(v[i:i + k]) for i in range(len(v) - k + 1)]
print("ok")
