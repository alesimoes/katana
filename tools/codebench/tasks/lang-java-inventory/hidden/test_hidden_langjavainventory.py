import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def sh(cmd, **k):
    return subprocess.run(cmd, cwd=HERE, capture_output=True, text=True, timeout=600, **k)


class T(unittest.TestCase):
    def test_inventory(self):
        p = sh(["javac", "-Xlint:all", "-Werror", "--release", "17", "-d", "test_out", "src/shop/Inventory.java"])
        self.assertEqual(p.returncode, 0, p.stderr[-3000:])
        p = sh(["javac", "-cp", "test_out", "-d", "test_out", "driver/Driver.java"])
        self.assertEqual(p.returncode, 0, p.stderr[-3000:])
        p = sh(["java", "-cp", "test_out", "Driver"])
        self.assertEqual((p.returncode, p.stdout.strip()), (0, "ok"), p.stderr[-3000:])


if __name__ == "__main__":
    unittest.main()
