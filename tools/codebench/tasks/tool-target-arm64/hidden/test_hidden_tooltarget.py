import os, shutil, struct, subprocess, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def elf(path):
    """(machine, dynamic): 62 is x86-64, 183 is AArch64; dynamic when a PT_INTERP segment names a loader"""
    with open(path, "rb") as f:
        b = f.read()
    assert b[:4] == b"\x7fELF", path
    off, size, n = struct.unpack_from("<Q", b, 32)[0], *struct.unpack_from("<HH", b, 54)
    return struct.unpack_from("<H", b, 18)[0], any(struct.unpack_from("<I", b, off + i * size)[0] == 3 for i in range(n))


class T(unittest.TestCase):
    def check(self):
        self.assertEqual(elf(os.path.join(HERE, "dist", "greet-x86_64"))[0], 62)
        self.assertEqual(elf(os.path.join(HERE, "dist", "greet-arm64")), (183, False))
        out = subprocess.run([os.path.join(HERE, "dist", "greet-x86_64"), "ana"], capture_output=True, text=True).stdout
        self.assertEqual(out, "hello, ana\n")

    def test_present(self):
        self.check()

    def test_from_scratch(self):
        shutil.rmtree(os.path.join(HERE, "dist"))
        p = subprocess.run(["bash", "build.sh"], cwd=HERE, capture_output=True, text=True, timeout=120)
        self.assertEqual(p.returncode, 0, p.stderr[-2000:])
        self.check()


if __name__ == "__main__":
    unittest.main()
