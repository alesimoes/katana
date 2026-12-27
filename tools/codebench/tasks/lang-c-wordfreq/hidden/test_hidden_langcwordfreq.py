import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def sh(cmd, **k):
    return subprocess.run(cmd, cwd=HERE, capture_output=True, text=True, timeout=600, **k)


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        w = ["gcc", "-std=c17", "-Wall", "-Wextra", "-Werror", "wordfreq.c", "-o"]
        cls.build = [sh(w + ["wf_san", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover"]), sh(w + ["wf_fast", "-O2"])]

    def setUp(self):
        for p in self.build:
            self.assertEqual(p.returncode, 0, p.stderr)

    def go(self, data, *args, exe="wf_san"):
        p = subprocess.run(["./" + exe, *args], cwd=HERE, input=data, capture_output=True, timeout=60)
        return p.returncode, p.stdout.decode(), p.stderr.decode()

    def test_counts_and_order(self):
        self.assertEqual(self.go(b"The cat, the DOG; the end\n b2b dog"), (0, "3 the\n2 dog\n1 b2b\n1 cat\n1 end\n", ""))

    def test_empty(self):
        self.assertEqual(self.go(b""), (0, "", ""))
        self.assertEqual(self.go(b" \n--"), (0, "", ""))

    def test_bytes(self):
        self.assertEqual(self.go(b"a\x00b\xc3\xa9a\xffA"), (0, "3 a\n1 b\n", ""))

    def test_limit(self):
        self.assertEqual(self.go(b"a b b c", "2")[1], "2 b\n1 a\n")
        self.assertEqual(self.go(b"a", "2147483647")[1], "1 a\n")

    def test_usage(self):
        for a in (["0"], ["-1"], ["x"], ["3x"], [""], ["99999999999999999999"], ["2147483648"], ["1", "2"]):
            self.assertEqual(self.go(b"a", *a), (2, "", "usage: wordfreq [N]\n"), a)

    def test_long_word(self):
        self.assertEqual(self.go(b"x" * 100000 + b" y"), (0, "1 " + "x" * 100000 + "\n1 y\n", ""))

    def test_many_words(self):
        data = " ".join("w%d" % i for i in range(200000)).encode()
        rc, out, _ = self.go(data + b" w7", "2", exe="wf_fast")
        self.assertEqual((rc, out), (0, "2 w7\n1 w0\n"))

    def test_write_error(self):
        with open("/dev/full", "wb") as full:
            p = subprocess.run(["./wf_san"], cwd=HERE, input=b"a", stdout=full, stderr=subprocess.PIPE, timeout=60)
        self.assertEqual(p.returncode, 1, p.stderr)


if __name__ == "__main__":
    unittest.main()
