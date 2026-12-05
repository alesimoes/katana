import os, subprocess, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def expected(text, w):
    rows = [l.split("\t") for l in text.split("\n") if l != ""]
    ncol = max(len(r) for r in rows)
    rows = [r + [""] * (ncol - len(r)) for r in rows]
    widths = [min(w, max(len(r[c]) for r in rows)) for c in range(ncol)]
    out = []
    for r in rows:
        parts = []
        for c, s in enumerate(r):
            if len(s) > w:
                s = s[:w - 1] + "~"
            elif c < ncol - 1:
                s = s + " " * (widths[c] - len(s))
            parts.append(s)
        out.append(" | ".join(parts))
    return "\n".join(out) + "\n"


def tabfmt(text, w):
    p = subprocess.run(["./tabfmt", "-w", str(w)], cwd=HERE, input=text.encode(), capture_output=True, timeout=20)
    return p.returncode, p.stdout


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["make", "clean"], cwd=HERE, capture_output=True)
        p = subprocess.run(["make"], cwd=HERE, capture_output=True, text=True, timeout=120)
        assert p.returncode == 0, p.stderr

    def check(self, text, w):
        rc, out = tabfmt(text, w)
        self.assertEqual(rc, 0)
        got = out.decode("utf-8")          # falha se o corte partiu um caractere
        self.assertEqual(got, expected(text, w))

    def test_sample(self):
        with open(os.path.join(HERE, "samples", "clientes.tsv"), encoding="utf-8") as f:
            text = f.read()
        self.check(text, 8)
        self.check(text, 20)

    def test_cut_inside_multibyte(self):
        self.check("ação rápida\tx\nçççççç\ty\n", 4)
        self.check("日本語のテキスト\t1\nabc\t2\n", 5)
        self.check("emoji 😀😀😀😀\tz\n", 8)

    def test_ascii_unchanged(self):
        self.check("id\tname\n1\tAlice Wonderland\n22\tBob\n", 10)

    def test_last_column_cut(self):
        self.check("a\tcoração partido\nb\tpé\n", 6)


if __name__ == "__main__":
    unittest.main()
