"""Five-card poker hands: the category and the winner."""
from collections import Counter

NAMES = ["high card", "pair", "two pair", "three of a kind", "straight", "flush", "full house", "four of a kind", "straight flush"]
SHAPES = {(1, 1, 1, 1, 1): 0, (2, 1, 1, 1): 1, (2, 2, 1): 2, (3, 1, 1): 3, (3, 2): 6, (4, 1): 7}


def _rank(hand):
    cards = hand.split()
    if len(cards) != 5 or len(set(cards)) != 5 or any(len(c) != 2 or c[0] not in "23456789TJQKA" or c[1] not in "cdhs" for c in cards):
        raise ValueError("bad hand: %r" % hand)
    groups = sorted(((n, v) for v, n in Counter("23456789TJQKA".index(c[0]) + 2 for c in cards).items()), reverse=True)
    values, shape = [v for _, v in groups], SHAPES[tuple(n for n, _ in groups)]
    if values == [14, 5, 4, 3, 2]:
        values = [5, 4, 3, 2, 1]
    straight, flush = len(values) == 5 and values[0] - values[4] == 4, len({c[1] for c in cards}) == 1
    return 8 if straight and flush else max(shape, 5 * flush, 4 * straight), values


def category(hand):
    return NAMES[_rank(hand)[0]]


def winners(hands):
    ranks = [_rank(h) for h in hands]
    best = max(ranks)
    return [i for i, r in enumerate(ranks) if r == best]
