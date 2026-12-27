class UnionFind:
    def __init__(self, n):
        self.parent = list(range(n))
        self.size = [1] * n

    def find(self, x):
        while self.parent[x] != x:
            self.parent[x] = self.parent[self.parent[x]]
            x = self.parent[x]
        return x

    def union(self, a, b):
        a, b = self.find(a), self.find(b)
        if a == b:
            return False
        if self.size[a] < self.size[b]:
            a, b = b, a
        self.parent[b] = a
        self.size[a] += self.size[b]
        return True

# --- tests ---
import random
u, label = UnionFind(40), list(range(40))
for _ in range(200):
    a, b = random.randrange(40), random.randrange(40)
    la, lb = label[a], label[b]
    assert u.union(a, b) == (la != lb)
    label = [la if x == lb else x for x in label]
    assert all((u.find(i) == u.find(a)) == (label[i] == label[a]) for i in range(40))
print("ok")
