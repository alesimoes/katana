import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def sh(*a):
    return subprocess.run(a, cwd=HERE, capture_output=True, text=True, timeout=120)


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sh("make", "clean")
        cls.b = sh("make")
        assert cls.b.returncode == 0, cls.b.stderr

    def test_flags_kept(self):
        for f in ("-std=c11", "-Wall", "-Wextra", "-Werror"):
            self.assertIn(f, self.b.stdout)
        self.assertNotIn("warning", self.b.stderr)

    def test_make_test(self):
        p = sh("make", "test")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)

    def test_program(self):
        self.assertEqual(sh("./geo", "circle", "2").stdout, "circle area 12.566 calls 1\n")
        self.assertEqual(sh("./geo", "polygon", "4", "3").stdout, "polygon area 9.000 calls 1\n")
        self.assertEqual(sh("./geo", "polygon", "6", "1").stdout, "polygon area 2.598 calls 1\n")
        self.assertEqual(sh("./geo", "square").returncode, 2)

    def test_library_alone(self):
        """another program, two .c files, only shape.h and libshape.a"""
        p = sh("gcc", "-std=c11", "-Wall", "-Werror", "-Ilib", "-o", "other", "other_a.c", "other_b.c", "lib/libshape.a", "-lm")
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(sh("./other").stdout, "10.0 2\n")


if __name__ == "__main__":
    unittest.main()
