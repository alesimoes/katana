def lcs(a, b):
    """Longest common subsequence of two sequences, as a list. For line diffs see difflib."""
    n, m = len(a), len(b)
    d = [[0] * (m + 1) for _ in range(n + 1)]
    for i in range(n - 1, -1, -1):
        for j in range(m - 1, -1, -1):
            d[i][j] = d[i + 1][j + 1] + 1 if a[i] == b[j] else max(d[i + 1][j], d[i][j + 1])
    out, i, j = [], 0, 0
    while i < n and j < m:
        if a[i] == b[j]:
            out.append(a[i])
            i += 1
            j += 1
        elif d[i + 1][j] >= d[i][j + 1]:
            i += 1
        else:
            j += 1
    return out

# --- tests ---
import random
from itertools import combinations

def sub(s, of):
    it = iter(of)
    return all(ch in it for ch in s)

for _ in range(1000):
    a = [random.choice("abc") for _ in range(random.randrange(9))]
    b = [random.choice("abc") for _ in range(random.randrange(9))]
    out = lcs(a, b)
    best = max(k for k in range(len(a) + 1) if any(sub(c, b) for c in combinations(a, k)))
    assert len(out) == best and sub(out, a) and sub(out, b)
print("ok")
