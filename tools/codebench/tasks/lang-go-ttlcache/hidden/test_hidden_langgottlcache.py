import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def sh(cmd, **k):
    return subprocess.run(cmd, cwd=HERE, capture_output=True, text=True, timeout=600, **k)


class T(unittest.TestCase):
    def test_format_and_vet(self):
        p = sh(["gofmt", "-l", "."])
        self.assertEqual((p.returncode, p.stdout), (0, ""), p.stderr)
        p = sh(["go", "vet", "./..."])
        self.assertEqual(p.returncode, 0, p.stderr[-3000:])

    def test_hidden(self):
        p = sh(["go", "test", "-race", "-count=1", "./..."])
        self.assertEqual(p.returncode, 0, (p.stdout + p.stderr)[-3000:])


if __name__ == "__main__":
    unittest.main()
