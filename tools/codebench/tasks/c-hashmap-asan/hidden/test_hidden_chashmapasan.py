import os, random, shutil, subprocess, tempfile, unittest
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))


def ref(text, stop, n):
    ws, cur = [], ""
    for ch in text:
        if ch.isascii() and ch.isalpha():
            cur += ch.lower()
        elif cur:
            ws.append(cur); cur = ""
    if cur:
        ws.append(cur)
    c = Counter(w for w in ws)
    for s in stop:
        c.pop(s, None)
    items = sorted(c.items(), key=lambda kv: (-kv[1], kv[0]))[:n]
    return "".join("%d %s\n" % (v, k) for k, v in items)


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()
        cls.exe = os.path.join(cls.tmp, "wc_asan")
        p = subprocess.run(["gcc", "-fsanitize=address", "-fno-omit-frame-pointer", "-g", "-O1", "-o", cls.exe,
                            os.path.join(HERE, "wordcount.c"), os.path.join(HERE, "hashmap.c")], capture_output=True, text=True)
        cls.build = p

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def run_case(self, text, stop, n):
        self.assertEqual(self.build.returncode, 0, self.build.stderr)
        sf = os.path.join(self.tmp, "stop.txt")
        with open(sf, "w") as f:
            f.write("".join(s + "\n" for s in stop))
        env = dict(os.environ, ASAN_OPTIONS="detect_leaks=1:abort_on_error=0:exitcode=23")
        p = subprocess.run([self.exe, "-n", str(n), "-s", sf], input=text, capture_output=True, text=True, env=env, timeout=60)
        self.assertEqual(p.returncode, 0, p.stderr[-1500:])
        self.assertNotIn("AddressSanitizer", p.stderr)
        self.assertEqual(p.stdout, ref(text, stop, n))

    def test_small(self):
        self.run_case("um dois dois tres tres tres\n", ["um"], 10)

    def test_many_words_resize(self):
        rnd = random.Random(11)
        words = ["w" + "".join(rnd.choice("abcdefghij") for _ in range(rnd.randint(2, 6))) for _ in range(900)]
        text = " ".join(rnd.choice(words) for _ in range(20000))
        self.run_case(text, words[:50], 25)

    def test_delete_many(self):
        rnd = random.Random(5)
        words = ["k" + "".join(rnd.choice("xyz") for _ in range(5)) for _ in range(200)]
        text = "\n".join(rnd.choice(words) for _ in range(5000))
        self.run_case(text, sorted(set(words))[::2], 30)

    def test_make_still_builds(self):
        subprocess.run(["make", "clean"], cwd=HERE, capture_output=True)
        p = subprocess.run(["make"], cwd=HERE, capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stderr)


if __name__ == "__main__":
    unittest.main()
