def edit_distance(a, b):
    """Levenshtein distance, one row of memory."""
    row = list(range(len(b) + 1))
    for i, x in enumerate(a, 1):
        diag, row[0] = row[0], i
        for j, y in enumerate(b, 1):
            diag, row[j] = row[j], min(diag + (x != y), row[j] + 1, row[j - 1] + 1)
    return row[-1]

# --- tests ---
import random
from functools import lru_cache

@lru_cache(None)
def naive(a, b):
    if not a or not b:
        return len(a) + len(b)
    return min(naive(a[1:], b[1:]) + (a[0] != b[0]), naive(a[1:], b) + 1, naive(a, b[1:]) + 1)

for _ in range(1000):
    a = "".join(random.choice("abc") for _ in range(random.randrange(8)))
    b = "".join(random.choice("abc") for _ in range(random.randrange(8)))
    assert edit_distance(a, b) == naive(a, b)
assert edit_distance("kitten", "sitting") == 3
print("ok")
