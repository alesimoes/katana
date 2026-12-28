import csv, heapq, os, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
rd = lambda p: open(os.path.join(HERE, p)).read()


class T(unittest.TestCase):
    def test_route(self):
        g = {}
        for r in csv.DictReader(rd("roads.csv").splitlines()):
            g.setdefault(r["from"], {})[r["to"]] = g.setdefault(r["to"], {})[r["from"]] = int(r["minutes"])
        dist, heap = {}, [(0, "port")]
        while heap:
            d, a = heapq.heappop(heap)
            if a not in dist:
                dist[a] = d
                for b, w in g[a].items():
                    heapq.heappush(heap, (d + w, b))
        first, path = rd("route.txt").strip().splitlines()[:2]
        path = path.split()
        self.assertEqual(int(first), dist["gate"])
        self.assertEqual((path[0], path[-1]), ("port", "gate"))
        self.assertEqual(sum(g[a][b] for a, b in zip(path, path[1:])), dist["gate"])

    def test_order(self):
        need = {l.split(":")[0]: l.split(":")[1].split() for l in rd("deps.txt").splitlines() if l.strip()}
        order = rd("order.txt").split()
        self.assertEqual(sorted(order), sorted(need))
        for a in need:
            for b in need[a]:
                self.assertLess(order.index(b), order.index(a))


if __name__ == "__main__":
    unittest.main()
