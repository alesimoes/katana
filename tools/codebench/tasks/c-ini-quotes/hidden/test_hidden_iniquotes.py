import os, subprocess, tempfile, unittest

HERE = os.path.dirname(os.path.abspath(__file__))

GOOD = r'''; topo
[server]
host = 0.0.0.0   ; escuta em tudo
port = 8080      # porta padrao
banner = "Bem-vindo; digite \"help\""
motd = "linha 1\nlinha 2"
tab = "a\tb\\c"
spaced = "  dois espacos  "   ; comentario depois da aspa
hash = a#b
empty =
[Paths]
root = /srv/www
pattern = "*.log # nao e comentario"
root = /var/www
'''


def run(path, sec, key):
    return subprocess.run(["./iniget", path, sec, key], cwd=HERE, capture_output=True, text=True, timeout=20)


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["make", "clean"], cwd=HERE, capture_output=True)
        p = subprocess.run(["make"], cwd=HERE, capture_output=True, text=True, timeout=120)
        assert p.returncode == 0, p.stderr
        cls.tmp = tempfile.mkdtemp(dir=HERE)

    def write(self, name, text):
        p = os.path.join(self.tmp, name)
        with open(p, "w") as f:
            f.write(text)
        return p

    def get(self, sec, key, text=GOOD):
        p = run(self.write("good.ini", text), sec, key)
        self.assertEqual(p.returncode, 0, (sec, key, p.stderr))
        self.assertTrue(p.stdout.endswith("\n"))
        return p.stdout[:-1]

    def test_inline_comments(self):
        self.assertEqual(self.get("server", "host"), "0.0.0.0")
        self.assertEqual(self.get("server", "port"), "8080")
        self.assertEqual(self.get("server", "hash"), "a#b")
        self.assertEqual(self.get("server", "empty"), "")

    def test_quotes_and_escapes(self):
        self.assertEqual(self.get("server", "banner"), 'Bem-vindo; digite "help"')
        self.assertEqual(self.get("server", "motd"), "linha 1\nlinha 2")
        self.assertEqual(self.get("server", "tab"), "a\tb\\c")
        self.assertEqual(self.get("server", "spaced"), "  dois espacos  ")
        self.assertEqual(self.get("paths", "pattern"), "*.log # nao e comentario")

    def test_kept_behaviour(self):
        self.assertEqual(self.get("PATHS", "ROOT"), "/var/www")
        p = run(self.write("good.ini", GOOD), "server", "nope")
        self.assertEqual((p.returncode, p.stdout), (1, ""))

    def bad(self, text, line):
        path = self.write("bad.ini", text)
        p = run(path, "a", "x")
        self.assertEqual(p.returncode, 2, (text, p.stdout, p.stderr))
        self.assertIn(":%d:" % line, p.stderr, (text, p.stderr))
        self.assertEqual(p.stdout, "")

    def test_errors(self):
        self.bad("[a]\nx = 1\nthis line is junk\n", 3)
        self.bad("[a]\nx = 1\n[broken\n", 3)
        self.bad("[a]\n\n; c\nx = \"open\n", 4)
        self.bad("[a]\nx = \"q\" tail\n", 2)
        self.bad("[a]\nx = \"bad \\q escape\"\n", 2)


if __name__ == "__main__":
    unittest.main()
