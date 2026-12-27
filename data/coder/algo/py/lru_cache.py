from collections import OrderedDict

class LRUCache:
    """For memoising a function use functools.lru_cache."""

    def __init__(self, capacity):
        self.capacity = capacity
        self.data = OrderedDict()

    def get(self, key, default=None):
        if key not in self.data:
            return default
        self.data.move_to_end(key)
        return self.data[key]

    def put(self, key, value):
        self.data[key] = value
        self.data.move_to_end(key)
        if len(self.data) > self.capacity:
            self.data.popitem(last=False)

# --- tests ---
import random
c, ref = LRUCache(4), []          # ref: (key, value), most recent last
for t in range(5000):
    k = random.randrange(9)
    old = next((p for p in ref if p[0] == k), None)
    if random.randrange(2):
        c.put(k, t)
        ref = ([p for p in ref if p[0] != k] + [(k, t)])[-4:]
    else:
        assert c.get(k) == (old[1] if old else None)
        if old:
            ref.remove(old)
            ref.append(old)
print("ok")
