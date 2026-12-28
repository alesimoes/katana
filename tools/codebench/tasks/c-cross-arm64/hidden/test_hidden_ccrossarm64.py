import os
import random
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ARM = ["qemu-aarch64", "-L", "/usr/aarch64-linux-gnu", "build-arm64/sumfile"]


def sh(*a):
    return subprocess.run(a, cwd=HERE, capture_output=True, text=True, timeout=120)


def machine(path):
    with open(os.path.join(HERE, path), "rb") as f:
        h = f.read(20)
    return h[:4], int.from_bytes(h[18:20], "little")


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sh("rm", "-rf", "build", "build-arm64")
        # the two builds one after the other, without a clean between them
        for a in (["make"], ["make", "CC=aarch64-linux-gnu-gcc", "OUT=build-arm64"], ["make"]):
            p = sh(*a)
            assert p.returncode == 0, (a, p.stderr)

    def test_formats(self):
        self.assertEqual(machine("build-arm64/sumfile"), (b"\x7fELF", 183))
        self.assertEqual(machine("build/sumfile"), (b"\x7fELF", 62))

    def test_same_result(self):
        rnd = random.Random(7)
        for n in (0, 1, 15, 16, 17, 1000, 200001):
            data = bytes(rnd.randrange(256) for _ in range(n))
            with open(os.path.join(HERE, "data.tmp"), "wb") as f:
                f.write(data)
            signed = sum(b - 256 if b > 127 else b for b in data)
            want = "size %d sum %d check %d\n" % (n, sum(data), (signed * 31) ^ n)
            self.assertEqual(sh("build/sumfile", "data.tmp").stdout, want, n)
            self.assertEqual(sh(*ARM, "data.tmp").stdout, want, n)

    def test_sse2_is_still_used(self):
        self.assertIn("psadbw", sh("objdump", "-d", "build/sumfile").stdout)


if __name__ == "__main__":
    unittest.main()
