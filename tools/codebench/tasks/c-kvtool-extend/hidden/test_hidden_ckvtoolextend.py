import json, os, subprocess, tempfile, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["make", "clean"], cwd=HERE, capture_output=True)
        cls.b = subprocess.run(["make"], cwd=HERE, capture_output=True, text=True)

    def setUp(self):
        self.assertEqual(self.b.returncode, 0, self.b.stderr)
        self.d = tempfile.mkdtemp()
        self.db = os.path.join(self.d, "db")

    def kv(self, *a):
        return subprocess.run([os.path.join(HERE, "kvtool"), "-f", self.db, *a], capture_output=True, text=True, timeout=20)

    def test_project_tests_still_pass(self):
        p = subprocess.run(["sh", "tests/run.sh"], cwd=HERE, capture_output=True, text=True, timeout=60)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)

    def test_rename(self):
        self.kv("set", "a", "um valor")
        p = self.kv("rename", "a", "b")
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(self.kv("get", "b").stdout, "um valor\n")
        self.assertEqual(self.kv("get", "a").returncode, 1)
        self.assertEqual(self.kv("list").stdout, "b=um valor\n")

    def test_rename_conflict_and_missing(self):
        self.kv("set", "a", "1"); self.kv("set", "b", "2")
        self.assertEqual(self.kv("rename", "a", "b").returncode, 2)
        self.assertEqual(self.kv("list").stdout, "a=1\nb=2\n")
        self.assertEqual(self.kv("rename", "zz", "c").returncode, 1)
        self.assertEqual(self.kv("rename", "a", "bad key").returncode, 64)
        self.assertEqual(self.kv("rename", "a").returncode, 64)
        self.assertEqual(self.kv("rename", "a", "a").returncode, 0)
        self.assertEqual(self.kv("get", "a").stdout, "1\n")

    def test_rename_keeps_order(self):
        for k in ("m", "c", "x"):
            self.kv("set", k, k.upper())
        self.kv("rename", "x", "a")
        self.assertEqual(self.kv("list").stdout, "a=X\nc=C\nm=M\n")

    def test_list_json(self):
        self.assertEqual(json.loads(self.kv("list", "--json").stdout), {})
        self.kv("set", "app.b", 'aspas " e \\ barra')
        self.kv("set", "app.a", "linha1\nlinha2\ttab")
        self.kv("set", "z", "fim")
        p = self.kv("list", "--json")
        self.assertEqual(p.returncode, 0)
        self.assertEqual(len(p.stdout.strip().splitlines()), 1)
        d = json.loads(p.stdout)
        self.assertEqual(d, {"app.a": "linha1\nlinha2\ttab", "app.b": 'aspas " e \\ barra', "z": "fim"})
        self.assertEqual(list(d), ["app.a", "app.b", "z"])
        self.assertEqual(json.loads(self.kv("list", "--json", "app.").stdout), {"app.a": "linha1\nlinha2\ttab", "app.b": 'aspas " e \\ barra'})
        self.assertEqual(self.kv("list").stdout, "app.a=linha1\\nlinha2\\ttab\napp.b=aspas \" e \\\\ barra\nz=fim\n")


if __name__ == "__main__":
    unittest.main()
