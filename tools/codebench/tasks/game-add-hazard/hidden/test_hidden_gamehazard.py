import os, subprocess, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def node(*a):
    p = subprocess.run(["node"] + list(a), cwd=HERE, capture_output=True, text=True, timeout=300)
    return p.returncode, (p.stdout + p.stderr)[-3000:]


class T(unittest.TestCase):
    def test_rules(self):
        code, out = node("check.js")
        self.assertEqual(code, 0, out)

    def test_own_tests(self):
        code, out = node("tests.js")
        self.assertEqual(code, 0, out)


if __name__ == "__main__":
    unittest.main()
