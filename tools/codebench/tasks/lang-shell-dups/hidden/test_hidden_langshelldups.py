import os
import shutil
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "dups.sh")


class T(unittest.TestCase):
    def setUp(self):
        self.base = tempfile.mkdtemp()
        self.tmp = os.path.join(self.base, "tmp")
        self.d = os.path.join(self.base, "my dir")
        os.mkdir(self.tmp)
        os.mkdir(self.d)

    def tearDown(self):
        self.assertEqual(os.listdir(self.tmp), [], "temporary files left")
        shutil.rmtree(self.base)

    def put(self, name, text):
        p = os.path.join(self.d, name)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w", encoding="utf-8") as f:
            f.write(text)

    def go(self, *args, cwd=None):
        p = subprocess.run([SCRIPT, *args], cwd=cwd or self.base, capture_output=True, timeout=60, stdin=subprocess.DEVNULL, env=dict(os.environ, TMPDIR=self.tmp))
        return p.returncode, p.stdout.decode("utf-8"), p.stderr.decode("utf-8", "replace")

    def files(self):
        return sorted(os.path.relpath(os.path.join(r, f), self.d) for r, _, fs in os.walk(self.d) for f in fs)

    def test_groups(self):
        for name in ("b b.txt", "-x", "sub/a*", "it's \"q\"", "back\\slash", "ação"):
            self.put(name, "one")
        self.put("Z", "two")
        self.put("a/2", "two")
        self.put("only", "three")
        self.put("e1", "")
        self.put("e2", "")
        os.symlink("only", os.path.join(self.d, "link"))
        one = sorted(["b b.txt", "-x", "sub/a*", "it's \"q\"", "back\\slash", "ação"], key=lambda s: s.encode())
        want = "".join(n + "\n" for n in one) + "\nZ\na/2\n\n"
        before = self.files()
        for arg, cwd in ((self.d, None), ("my dir", None), (".", self.d)):
            self.assertEqual(self.go(arg, cwd=cwd), (0, want, ""))
        self.assertEqual(self.files(), before)

    def test_nothing(self):
        self.assertEqual(self.go(self.d), (0, "", ""))
        self.assertEqual(self.go("-d", self.d), (0, "deleted 0\n", ""))

    def test_delete(self):
        for name in ("a 1", "-rf", "b*", "ba", "c/d"):
            self.put(name, "same" if name != "ba" else "other")
        rc, out, err = self.go("-d", self.d)
        self.assertEqual((rc, out, err), (0, "-rf\na 1\nb*\nc/d\n\ndeleted 3\n", ""))
        self.assertEqual(self.files(), ["-rf", "ba"])

    def test_line_break(self):
        self.put("x\ny", "s")
        self.put("z", "s")
        rc, out, err = self.go("-d", self.d)
        self.assertEqual((rc, out), (0, "deleted 0\n"))
        self.assertTrue(err.startswith("skipped"), err)
        self.assertEqual(len(self.files()), 2)

    def test_usage(self):
        self.put("a", "s")
        self.put("b", "s")
        for args in ([], ["-d"], ["-x", self.d], [self.d, self.d], ["-d", self.d, "x"], [self.d + "/none"], [self.d + "/a"]):
            rc, out, err = self.go(*args)
            self.assertEqual((rc, out), (2, ""), args)
            self.assertTrue(err, args)
        self.assertEqual(len(self.files()), 2)

    @unittest.skipIf(os.geteuid() == 0, "root reads everything")
    def test_unreadable(self):
        for n in ("a", "b", "c"):
            self.put(n, "s")
        os.chmod(os.path.join(self.d, "a"), 0)
        rc, out, err = self.go(self.d)
        self.assertEqual((rc, out), (1, "b\nc\n\n"))
        self.assertTrue(err)

    def test_lint(self):
        self.assertTrue(os.access(SCRIPT, os.X_OK))
        self.assertEqual(subprocess.run(["bash", "-n", SCRIPT]).returncode, 0)
        if shutil.which("shellcheck"):
            p = subprocess.run(["shellcheck", "-S", "warning", SCRIPT], capture_output=True, text=True)
            self.assertEqual(p.returncode, 0, p.stdout)


if __name__ == "__main__":
    unittest.main()
