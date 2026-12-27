def kmp_search(text, pattern):
    """Start positions of every occurrence, overlaps included. O(n + m)."""
    if not pattern:
        return []
    fail, k = [0] * len(pattern), 0
    for i in range(1, len(pattern)):
        while k and pattern[i] != pattern[k]:
            k = fail[k - 1]
        k += pattern[i] == pattern[k]
        fail[i] = k
    out, k = [], 0
    for i, ch in enumerate(text):
        while k and ch != pattern[k]:
            k = fail[k - 1]
        k += ch == pattern[k]
        if k == len(pattern):
            out.append(i - k + 1)
            k = fail[k - 1]
    return out

# --- tests ---
import random
for _ in range(3000):
    s = "".join(random.choice("abc") for _ in range(random.randrange(40)))
    p = "".join(random.choice("abc") for _ in range(random.randrange(1, 6)))
    assert kmp_search(s, p) == [i for i in range(len(s)) if s.startswith(p, i)]
print("ok")
