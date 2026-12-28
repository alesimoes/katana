import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def sh(cmd, **k):
    return subprocess.run(cmd, cwd=HERE, capture_output=True, text=True, timeout=600, **k)


class T(unittest.TestCase):
    def test_cache(self):
        p = sh(["g++", "-std=c++20", "-Wall", "-Wextra", "-Wshadow", "-Werror", "-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover",
                "driver.cpp", "other.cpp", "-o", "driver_test"])
        self.assertEqual(p.returncode, 0, p.stderr[-3000:])
        p = sh(["./driver_test"])
        self.assertEqual((p.returncode, p.stdout), (0, ""), p.stderr[-3000:])


if __name__ == "__main__":
    unittest.main()
