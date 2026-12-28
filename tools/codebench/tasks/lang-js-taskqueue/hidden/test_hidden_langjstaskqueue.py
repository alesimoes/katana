import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def sh(cmd, **k):
    return subprocess.run(cmd, cwd=HERE, capture_output=True, text=True, timeout=600, **k)


class T(unittest.TestCase):
    def test_queue(self):
        p = sh(["node", "--unhandled-rejections=strict", "--test", "check.test.mjs"])
        self.assertEqual(p.returncode, 0, (p.stdout + p.stderr)[-3000:])


if __name__ == "__main__":
    unittest.main()
