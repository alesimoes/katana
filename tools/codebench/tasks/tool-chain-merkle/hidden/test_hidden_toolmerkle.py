import json, os, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def keccak256(data):
    m = (1 << 64) - 1
    rol = lambda x, n: ((x << n) | (x >> (64 - n))) & m if n else x
    a = [[0] * 5 for _ in range(5)]
    p = bytearray(data) + b"\x01" + bytes(135 - len(data) % 136)
    p[-1] |= 0x80
    for o in range(0, len(p), 136):
        for i in range(17):
            a[i % 5][i // 5] ^= int.from_bytes(p[o + 8 * i:o + 8 * i + 8], "little")
        r = 1
        for _ in range(24):
            c = [a[x][0] ^ a[x][1] ^ a[x][2] ^ a[x][3] ^ a[x][4] for x in range(5)]
            d = [c[(x + 4) % 5] ^ rol(c[(x + 1) % 5], 1) for x in range(5)]
            a = [[a[x][y] ^ d[x] for y in range(5)] for x in range(5)]
            x, y, cur = 1, 0, a[1][0]
            for t in range(24):
                x, y = y, (2 * x + 3 * y) % 5
                cur, a[x][y] = a[x][y], rol(cur, (t + 1) * (t + 2) // 2 % 64)
            a = [[a[x][y] ^ (~a[(x + 1) % 5][y] & m & a[(x + 2) % 5][y]) for y in range(5)] for x in range(5)]
            for j in range(7):
                r = ((r << 1) ^ ((r >> 7) * 0x71)) % 256
                if r & 2:
                    a[0][0] ^= 1 << ((1 << j) - 1)
    return b"".join(a[i % 5][i // 5].to_bytes(8, "little") for i in range(4))


def pair(a, b):
    return keccak256(min(a, b) + max(a, b))


class T(unittest.TestCase):
    def test_reference(self):
        self.assertEqual(keccak256(b"").hex(), "c5d2460186f7233c927e7db2dcc703c0e500b653ca82273b7bfad8045d85a470")

    def test_proof(self):
        with open(os.path.join(HERE, "proof.json")) as f:
            got = json.load(f)
        level = [keccak256(keccak256(n.encode())) for n in "ana bruno carla diego elisa frida gustavo".split()]
        i, proof = 5, []
        while len(level) > 1:
            if i ^ 1 < len(level):
                proof.append("0x" + level[i ^ 1].hex())
            level = [pair(*level[k:k + 2]) if k + 1 < len(level) else level[k] for k in range(0, len(level), 2)]
            i //= 2
        self.assertEqual(got["root"].lower(), "0x" + level[0].hex())
        self.assertEqual([p.lower() for p in got["proof"]], proof)


if __name__ == "__main__":
    unittest.main()
