def knapsack01(items, capacity):
    """items: [(weight, value)] with integer weights. Returns (best value, chosen indexes)."""
    best = [0] * (capacity + 1)
    took = []
    for w, v in items:
        row = [False] * (capacity + 1)
        for c in range(capacity, w - 1, -1):
            if best[c - w] + v > best[c]:
                best[c] = best[c - w] + v
                row[c] = True
        took.append(row)
    chosen, c = [], capacity
    for i in range(len(items) - 1, -1, -1):
        if took[i][c]:
            chosen.append(i)
            c -= items[i][0]
    return best[capacity], chosen[::-1]

# --- tests ---
import random
for _ in range(1000):
    items = [(random.randrange(10), random.randrange(20)) for _ in range(random.randrange(9))]
    cap = random.randrange(30)
    value, chosen = knapsack01(items, cap)
    want = 0
    for mask in range(1 << len(items)):
        sel = [items[i] for i in range(len(items)) if mask >> i & 1]
        if sum(w for w, _ in sel) <= cap:
            want = max(want, sum(v for _, v in sel))
    assert value == want == sum(items[i][1] for i in chosen)
    assert sum(items[i][0] for i in chosen) <= cap
print("ok")
