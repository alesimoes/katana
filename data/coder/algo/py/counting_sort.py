def counting_sort(v, k):
    """Sorts integers in [0, k)."""
    count = [0] * k
    for x in v:
        count[x] += 1
    return [x for x in range(k) for _ in range(count[x])]

def radix_sort(v):
    """Sorts non-negative integers, one byte per pass."""
    shift = 0
    while v and max(v) >> shift:
        buckets = [[] for _ in range(256)]
        for x in v:
            buckets[(x >> shift) & 255].append(x)
        v = [x for b in buckets for x in b]
        shift += 8
    return v

# --- tests ---
import random
for _ in range(200):
    v = [random.randrange(30) for _ in range(random.randrange(40))]
    assert counting_sort(v, 30) == sorted(v)
    u = [random.randrange(1 << 40) for _ in range(random.randrange(40))]
    assert radix_sort(u) == sorted(u)
print("ok")
