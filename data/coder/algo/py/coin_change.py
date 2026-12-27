def min_coins(coins, amount):
    """Fewest coins (positive integers) that make amount, as a list; None if impossible."""
    best = [0] + [None] * amount
    last = [0] * (amount + 1)
    for a in range(1, amount + 1):
        for c in coins:
            if c <= a and best[a - c] is not None and (best[a] is None or best[a - c] + 1 < best[a]):
                best[a], last[a] = best[a - c] + 1, c
    if best[amount] is None:
        return None
    out = []
    while amount:
        out.append(last[amount])
        amount -= last[amount]
    return out

def count_ways(coins, amount):
    """Number of multisets of coins (distinct values) that make amount."""
    ways = [1] + [0] * amount
    for c in coins:
        for a in range(c, amount + 1):
            ways[a] += ways[a - c]
    return ways[amount]

# --- tests ---
import random
from itertools import combinations_with_replacement

for _ in range(500):
    coins = random.sample(range(1, 9), random.randrange(1, 4))
    a = random.randrange(20)
    sols = [c for k in range(a + 1) for c in combinations_with_replacement(coins, k) if sum(c) == a]
    got = min_coins(coins, a)
    assert count_ways(coins, a) == len(sols)
    if sols:
        assert len(got) == len(sols[0]) and sum(got) == a
    else:
        assert got is None
print("ok")
