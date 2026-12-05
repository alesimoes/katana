import glob, os, random, subprocess, tempfile, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = os.path.join(HERE, "logtail_asan_hidden")
ENV = dict(os.environ, ASAN_OPTIONS="detect_leaks=1:abort_on_error=0:exitcode=99",
           UBSAN_OPTIONS="halt_on_error=1:exitcode=98")


def ref_tail(lines, n, pat=None, numbers=False):
    out = []
    for i, l in enumerate(lines, 1):
        if pat is None or pat in l:
            out.append(("%d:%s" % (i, l)) if numbers else l)
    return "".join(s + "\n" for s in out[-n:])


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        srcs = sorted(glob.glob(os.path.join(HERE, "src", "*.c")))
        p = subprocess.run(["gcc", "-g", "-O1", "-fno-omit-frame-pointer", "-fsanitize=address,undefined",
                            "-Isrc", "-o", BIN, *srcs], cwd=HERE, capture_output=True, text=True, timeout=180)
        assert p.returncode == 0, p.stderr
        cls.tmp = tempfile.mkdtemp(dir=HERE)

    def run_on(self, text, *args):
        path = os.path.join(self.tmp, "in.log")
        with open(path, "w") as f:
            f.write(text)
        p = subprocess.run([BIN, *args, path], cwd=HERE, capture_output=True, text=True, timeout=60, env=ENV)
        self.assertNotIn("Sanitizer", p.stderr, p.stderr[:3000])
        self.assertNotIn("runtime error", p.stderr, p.stderr[:3000])
        self.assertEqual(p.returncode, 0, p.stderr[:3000])
        return p.stdout

    def test_short_lines(self):
        lines = ["a", "", "bb", "ERROR x", "c"]
        self.assertEqual(self.run_on("\n".join(lines) + "\n", "-n", "3"), ref_tail(lines, 3))
        self.assertEqual(self.run_on("\n".join(lines) + "\n", "-n", "50", "-g", "ERROR"), ref_tail(lines, 50, "ERROR"))

    def test_every_length_around_buffer(self):
        lines = ["x" * k for k in range(0, 300)]
        self.assertEqual(self.run_on("\n".join(lines) + "\n", "-n", "300", "-l"), ref_tail(lines, 300, numbers=True))

    def test_very_long_lines(self):
        rnd = random.Random(7)
        lines = []
        for i in range(40):
            k = rnd.choice([1, 63, 64, 65, 127, 128, 129, 4096, 50000])
            lines.append(("ERROR " if i % 3 == 0 else "info ") + "".join(rnd.choice("abcdef ") for _ in range(k)))
        text = "\n".join(lines) + "\n"
        self.assertEqual(self.run_on(text, "-n", "7", "-g", "ERROR"), ref_tail(lines, 7, "ERROR"))
        self.assertEqual(self.run_on(text, "-n", "1000"), ref_tail(lines, 1000))

    def test_no_final_newline(self):
        lines = ["first", "y" * 128]
        self.assertEqual(self.run_on("\n".join(lines), "-n", "5"), ref_tail(lines, 5))

    def test_ring_wraps(self):
        lines = ["line %d %s" % (i, "z" * (i % 70)) for i in range(1000)]
        self.assertEqual(self.run_on("\n".join(lines) + "\n", "-n", "13", "-l"), ref_tail(lines, 13, numbers=True))


if __name__ == "__main__":
    unittest.main()
