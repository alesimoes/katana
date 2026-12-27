# Confere o RunAlgorithm contra solucoes ingenuas em entradas aleatorias (chamado por algo.sh).
import itertools, json, random, re, subprocess, sys

K = sys.argv[1]

def run(name, data):
    p = subprocess.run([K, "tool", "RunAlgorithm", json.dumps({"algorithm": name, "input": data})],
                       capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
    return p.stdout

def num(out, label):
    m = re.search(re.escape(label) + r"\s*(-?[\d.]+)", out)
    assert m, (label, out)
    return float(m.group(1))

random.seed(5)
for it in range(40):
    n = random.randrange(2, 7)
    edges = [[random.randrange(n), random.randrange(n), random.randrange(0, 10)] for _ in range(random.randrange(1, 12))]
    nodes = list(range(n))
    inf = float("inf")
    d = {(i, j): 0 if i == j else inf for i in nodes for j in nodes}
    for u, v, w in edges:
        d[u, v] = min(d[u, v], w)
    for k in nodes:
        for i in nodes:
            for j in nodes:
                d[i, j] = min(d[i, j], d[i, k] + d[k, j])
    out = run("shortest_path", {"edges": edges, "nodes": nodes, "directed": True, "from": 0, "to": n - 1})
    if d[0, n - 1] == inf:
        assert "no path" in out, out
    else:
        assert num(out, "distance:") == d[0, n - 1], (edges, out)

    cut = min(sum(w for u, v, w in edges if s >> u & 1 and not s >> v & 1)
              for s in range(1 << n) if s & 1 and not s >> (n - 1) & 1)
    out = run("max_flow", {"edges": edges, "nodes": nodes, "source": 0, "sink": n - 1})
    assert num(out, "maximum flow:") == cut, (edges, out)

    reach = {(i, j): d[i, j] < inf for i in nodes for j in nodes}
    comps = {tuple(j for j in nodes if reach[i, j] and reach[j, i]) for i in nodes}
    out = run("components", {"edges": edges, "nodes": nodes, "directed": True})
    assert num(out, "strongly connected components:") == len(comps), (edges, out)

    items = [[random.randrange(8), random.randrange(30)] for _ in range(random.randrange(1, 8))]
    cap = random.randrange(20)
    best = max(sum(v for _, v in c) for k in range(len(items) + 1) for c in itertools.combinations(items, k)
               if sum(w for w, _ in c) <= cap)
    assert num(run("knapsack", {"items": items, "capacity": cap}), "best value:") == best

    iv = []
    for _ in range(random.randrange(1, 7)):
        a = random.randrange(10)
        iv.append([a, a + random.randrange(1, 5), random.randrange(1, 20)])
    best = max(sum(x[2] for x in c) for k in range(len(iv) + 1) for c in itertools.combinations(iv, k)
               if all(x[1] <= y[0] or y[1] <= x[0] for x, y in itertools.combinations(c, 2)))
    assert num(run("interval_scheduling", {"intervals": iv}), "best total weight:") == best, (iv,)

    s = "".join(random.choice("abç") for _ in range(random.randrange(1, 12)))
    pal = max(j - i for i in range(len(s)) for j in range(i + 1, len(s) + 1) if s[i:j] == s[i:j][::-1])
    assert num(run("palindrome", {"text": s}), "length") == pal, s

    a = [random.randrange(9) for _ in range(random.randrange(1, 9))]
    lis = max(k for k in range(len(a) + 1) for c in itertools.combinations(a, k) if all(x < y for x, y in zip(c, c[1:])))
    assert num(run("longest_increasing_subsequence", {"values": a}), "length") == lis, a
print("cross-check ok")
