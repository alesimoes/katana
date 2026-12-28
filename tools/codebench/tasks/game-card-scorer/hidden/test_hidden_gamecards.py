import os, sys, unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from poker import category, winners

ORDER = [  # from the weakest to the strongest; hands on the same line tie
    ("2c 3d 4h 5s 7c", "2d 3h 4s 5c 7d"), ("2c 3d 4h 6s 7c",), ("Kc Qd Jh 9s 2c",), ("Ac Qd Jh 9s 2c",), ("Ac Kd 4h 3s 2c",),
    ("2c 2d Ah Ks Qc",), ("3c 3d 2h 4s 5c",), ("Ac Ad 2h 3s 4c",), ("Ac Ad Kh 3s 4c", "Ah As Kd 4d 3c"),
    ("3c 3d 2h 2s Ac",), ("Jc Jd 9h 9s 2c",), ("Jc Jd Th Ts 2c",), ("Jc Jd Th Ts 3c",), ("2c 2d 2h Ks Ac",), ("3c 3d 3h 2s 4c",),
    ("Ac 2d 3h 4s 5c", "5h 4d 3c 2s Ah"), ("2c 3d 4h 5s 6c",), ("Tc Jd Qh Ks Ac",), ("2c 3c 4c 5c 7c", "2d 3d 4d 5d 7d"), ("Ac 9c 8c 7c 5c",), ("Ac 9c 8c 7c 6c",),
    ("2c 2d 2h As Ac",), ("3c 3d 3h 2s 2c",), ("2c 2d 2h 2s Ac",), ("3c 3d 3h 3s 2c",), ("3c 3d 3h 3s 4c",), ("Ac 2c 3c 4c 5c",), ("2c 3c 4c 5c 6c",), ("Ts Js Qs Ks As", "As Ks Qs Js Ts")]


class T(unittest.TestCase):
    def test_every_pair(self):
        for i, a in enumerate(ORDER):
            for j, b in enumerate(ORDER):
                for x in a:
                    for y in b:
                        self.assertEqual(list(winners([x, y])), [0, 1] if i == j else [1] if i < j else [0], (x, y))

    def test_several(self):
        self.assertEqual(list(winners(["2c 2d Ah Ks Qc", "Ac Ad Kh 3s 4c", "2c 3d 4h 5s 7c", "Ah As Kd 4d 3c"])), [1, 3])
        self.assertEqual(list(winners(["2c 3d 4h 5s 7c"])), [0])

    def test_names(self):
        for hand, name in (("2c 3d 4h 5s 7c", "high card"), ("2c 2d Ah Ks Qc", "pair"), ("3c 3d 2h 2s Ac", "two pair"), ("2c 2d 2h Ks Ac", "three of a kind"), ("Ac 2d 3h 4s 5c", "straight"),
                           ("Qc Kd Ah 2s 3c", "high card"), ("2c 3c 4c 5c 7c", "flush"), ("2c 2d 2h As Ac", "full house"), ("2c 2d 2h 2s Ac", "four of a kind"), ("Ts Js Qs Ks As", "straight flush")):
            self.assertEqual(category(hand), name, hand)

    def test_bad(self):
        for hand in ("", "2c 3c 4c 5c", "2c 3c 4c 5c 6c 7c", "1c 3c 4c 5c 6c", "2x 3c 4c 5c 6c", "2c 2c 4c 5c 6c", "10c 3c 4c 5c 6c", "2C 3c 4c 5c 6c"):
            with self.assertRaises(ValueError, msg=hand):
                category(hand)
            with self.assertRaises(ValueError, msg=hand):
                winners(["2c 3d 4h 5s 7c", hand])
        with self.assertRaises(ValueError):
            winners([])


if __name__ == "__main__":
    unittest.main()
