def merge_sort(v, key=lambda a: a):
    """Returns a new sorted list; stable. sorted() is the stdlib equivalent."""
    if len(v) < 2:
        return list(v)
    m = len(v) // 2
    left, right = merge_sort(v[:m], key), merge_sort(v[m:], key)
    out, i, j = [], 0, 0
    while i < len(left) and j < len(right):
        if key(right[j]) < key(left[i]):
            out.append(right[j])
            j += 1
        else:
            out.append(left[i])
            i += 1
    return out + left[i:] + right[j:]

# --- tests ---
import random
for _ in range(300):
    v = [(random.randrange(5), i) for i in range(random.randrange(30))]
    assert merge_sort(v, key=lambda a: a[0]) == sorted(v, key=lambda a: a[0])
print("ok")
