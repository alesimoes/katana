import hashlib, hmac, os, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
rd = lambda p: open(os.path.join(HERE, p), "rb").read()


class T(unittest.TestCase):
    def test_altered(self):
        self.assertEqual(rd("altered.txt").decode().split(), ["parts/gamma.dat", "parts/omega.dat"])

    def test_mac(self):
        key = bytes.fromhex(rd("mac.key").decode().strip())
        self.assertEqual(rd("MANIFEST.mac").decode().split()[0].lower(), hmac.new(key, rd("MANIFEST"), hashlib.sha256).hexdigest())

    def test_nothing_else_changed(self):
        self.assertEqual(hashlib.sha256(rd("MANIFEST")).hexdigest(), "30ecf7ad811557ae51145c8fddbf3922fc0d1bb115365269ea5e25670c621bba")
        self.assertEqual(hashlib.sha256(rd("parts/gamma.dat")).hexdigest(), "04956b14abd3ab97d44f5964e266466bb252cd4f6e3ec947da3339d28dc8b4cf")


if __name__ == "__main__":
    unittest.main()
