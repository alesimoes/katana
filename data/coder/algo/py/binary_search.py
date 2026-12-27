def lower_bound(v, x):
    """First index i with v[i] >= x (len(v) if none). The stdlib has bisect.bisect_left."""
    lo, hi = 0, len(v)
    while lo < hi:
        mid = (lo + hi) // 2
        if v[mid] < x:
            lo = mid + 1
        else:
            hi = mid
    return lo

def binary_search(v, x):
    i = lower_bound(v, x)
    return i if i < len(v) and v[i] == x else -1

# --- tests ---
import random
for _ in range(300):
    v = sorted(random.randrange(20) for _ in range(random.randrange(12)))
    x = random.randrange(-1, 22)
    assert lower_bound(v, x) == sum(1 for a in v if a < x)
    assert binary_search(v, x) == (v.index(x) if x in v else -1)
print("ok")
