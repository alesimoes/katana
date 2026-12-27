from random import choice

def quick_select(v, k):
    """k-th smallest (k from 0) in expected O(n)."""
    while True:
        p = choice(v)
        lo = [a for a in v if a < p]
        eq = sum(1 for a in v if a == p)
        if k < len(lo):
            v = lo
        elif k < len(lo) + eq:
            return p
        else:
            k -= len(lo) + eq
            v = [a for a in v if a > p]

def quick_sort(v):
    """Returns a new sorted list (in-place partitioning is in the C version)."""
    if len(v) < 2:
        return list(v)
    p = choice(v)
    return (quick_sort([a for a in v if a < p]) + [a for a in v if a == p]
            + quick_sort([a for a in v if a > p]))

# --- tests ---
import random
for _ in range(300):
    v = [random.randrange(15) for _ in range(1 + random.randrange(40))]
    assert quick_sort(v) == sorted(v)
    k = random.randrange(len(v))
    assert quick_select(v, k) == sorted(v)[k]
print("ok")
