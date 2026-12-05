import os, subprocess, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def calc(*args, stdin=None):
    return subprocess.run(["./calc", *args], cwd=HERE, input=stdin, capture_output=True, text=True, timeout=20)


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["make", "clean"], cwd=HERE, capture_output=True)
        p = subprocess.run(["make"], cwd=HERE, capture_output=True, text=True, timeout=120)
        assert p.returncode == 0, p.stderr

    def val(self, e):
        p = calc(e)
        self.assertEqual(p.returncode, 0, (e, p.stderr))
        return float(p.stdout.strip())

    def test_unary_minus_vs_power(self):
        self.assertEqual(self.val("-2^2"), -4)
        self.assertEqual(self.val("(-2)^2"), 4)
        self.assertEqual(self.val("-3^2 + 10"), 1)
        self.assertEqual(self.val("--2"), 2)

    def test_right_assoc(self):
        self.assertEqual(self.val("2^3^2"), 512)
        self.assertEqual(self.val("2^-1"), 0.5)
        self.assertEqual(self.val("2^-1^2"), 0.5)
        self.assertEqual(self.val("(2^3)^2"), 64)

    def test_rest_kept(self):
        self.assertEqual(self.val("1 + 2 * 3"), 7)
        self.assertEqual(self.val("10 - 4 - 3"), 3)
        self.assertEqual(self.val("8 / 4 / 2"), 1)
        self.assertEqual(self.val("2 * 3 ^ 2"), 18)
        self.assertEqual(self.val("-(1 + 2) * 2"), -6)

    def test_div_zero(self):
        for e in ("1/0", "5 / (2 - 2)", "0/0"):
            p = calc(e)
            self.assertEqual(p.returncode, 1, e)
            self.assertIn("division by zero", p.stderr.lower())
            self.assertEqual(p.stdout.strip(), "")

    def test_syntax_error(self):
        p = calc("1 +")
        self.assertEqual(p.returncode, 1)
        self.assertIn("error", p.stderr)

    def test_stdin_lines(self):
        p = calc(stdin="-2^2\n1/0\n2^3^2\n")
        self.assertEqual(p.returncode, 1)
        self.assertEqual(p.stdout.split(), ["-4", "512"])


if __name__ == "__main__":
    unittest.main()
