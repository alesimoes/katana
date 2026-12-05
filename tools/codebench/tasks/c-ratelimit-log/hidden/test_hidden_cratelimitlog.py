import os, random, subprocess, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def ref(trace, limit, window):
    st, out = {}, []
    for t, c in trace:
        k = st.get(c)
        if k is None or ((t - k[0]) % 2**32) >= window:
            k = [t, 0]; st[c] = k
        if k[1] >= limit:
            out.append("%d %s DENY" % (t, c))
        else:
            k[1] += 1
            out.append("%d %s ALLOW" % (t, c))
    a = sum(1 for x in out if x.endswith("ALLOW"))
    out.append("allowed=%d denied=%d" % (a, len(trace) - a))
    return "\n".join(out) + "\n"


def make_trace(seed, start, n, clients, step):
    rnd = random.Random(seed)
    t, tr = start, []
    for _ in range(n):
        t = (t + rnd.randint(*step)) % 2**32
        tr.append((t, rnd.choice(clients)))
    return tr


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["make", "clean"], cwd=HERE, capture_output=True)
        cls.b = subprocess.run(["make"], cwd=HERE, capture_output=True, text=True)

    def check(self, tr, limit, window):
        self.assertEqual(self.b.returncode, 0, self.b.stderr)
        inp = "".join("%d %s\n" % x for x in tr)
        p = subprocess.run(["./gatelimit", "-l", str(limit), "-w", str(window)], cwd=HERE, input=inp,
                           capture_output=True, text=True, timeout=30)
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(p.stdout, ref(tr, limit, window))

    def test_normal_time(self):
        self.check(make_trace(1, 1000000, 400, ["a", "b", "c"], (5, 60)), 5, 1000)

    def test_wrap_incident_like(self):
        self.check(make_trace(2, 4294966000, 400, ["cam-07", "cam-07", "x"], (10, 50)), 5, 1000)

    def test_wrap_big_window(self):
        self.check(make_trace(3, 4294900000, 600, ["p", "q"], (100, 900)), 20, 60000)

    def test_wrap_exact_edges(self):
        s = 2**32 - 500
        tr = [((s + d) % 2**32, "e") for d in (0, 100, 200, 300, 400, 499, 500, 999, 1000, 1001, 1500, 1999, 2000)]
        self.check(tr, 2, 1000)

    def test_incident_trace_respects_limit(self):
        tr = []
        with open(os.path.join(HERE, "traces", "incident-2026-11-30.trace")) as f:
            for line in f:
                if line.strip() and not line.startswith("#"):
                    a, b = line.split()
                    tr.append((int(a), b))
        self.check(tr, 5, 1000)


if __name__ == "__main__":
    unittest.main()
