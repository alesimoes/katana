import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = os.path.join(HERE, "target", "debug", "logstats")


def run(*a):
    return subprocess.run([BIN, *a], cwd=HERE, capture_output=True, text=True, timeout=30)


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        p = subprocess.run(["cargo", "build", "--offline"], cwd=HERE, capture_output=True, text=True, timeout=600)
        assert p.returncode == 0, p.stderr[-3000:]

    def log(self, text):
        p = os.path.join(HERE, "hidden.log")
        with open(p, "w") as f:
            f.write(text)
        return p

    def test_sample(self):
        p = run("samples/access.log")
        self.assertEqual((p.returncode, p.stdout, p.stderr), (0, "/ 3 0 8\n/items 2 1 24\n/login 2 1 60\n", ""))

    def test_bad_lines(self):
        p = run(self.log("GET /a 200 5\n\nGET /a\nGET /a xx 5\nGET /b 200 -1\nlixo\nGET /a?x=1 500 6\n"))
        self.assertEqual((p.returncode, p.stdout), (0, "/a 2 1 5\n"))
        self.assertEqual(p.stderr.strip(), "4 linhas ignoradas")

    def test_ties(self):
        path = self.log("".join("GET /%s 200 1\n" % c for c in "qwertyuiopasdfghjklzxcvbnm"))
        want = "".join("/%s 1 0 1\n" % c for c in "abcdefghijklmnopqrstuvwxyz")
        for _ in range(5):
            self.assertEqual(run(path).stdout, want)

    def test_top(self):
        for a in (("--top", "2", "samples/access.log"), ("samples/access.log", "--top", "2")):
            self.assertEqual(run(*a).stdout, "/ 3 0 8\n/items 2 1 24\n", a)
        self.assertEqual(run("--top", "99", "samples/access.log").stdout.count("\n"), 3)

    def test_errors(self):
        for a in ((), ("--top", "x", "samples/access.log"), ("samples/access.log", "--top"), ("--top", "-1", "samples/access.log")):
            p = run(*a)
            self.assertEqual((p.returncode, p.stdout), (2, ""), a)
            self.assertTrue(p.stderr.strip())
        p = run("nao-existe.log")
        self.assertEqual((p.returncode, p.stdout), (1, ""))
        self.assertNotIn("panicked", p.stderr)


if __name__ == "__main__":
    unittest.main()
