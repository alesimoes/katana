from graphlib import TopologicalSorter, CycleError

def topological_sort(dependencies):
    """dependencies: {node: [nodes that must come first]}. Raises CycleError on a cycle.
    graphlib (stdlib) also offers get_ready()/done() to run independent tasks in parallel."""
    return list(TopologicalSorter(dependencies).static_order())

# --- tests ---
import random
for _ in range(500):
    n = random.randrange(1, 9)
    deps = {v: [u for u in range(v) if random.random() < 0.3] for v in range(n)}
    order = topological_sort(deps)
    assert sorted(order) == list(range(n))
    assert all(order.index(u) < order.index(v) for v in deps for u in deps[v])
try:
    topological_sort({1: [2], 2: [1]})
    raise AssertionError("cycle not detected")
except CycleError:
    pass
print("ok")
