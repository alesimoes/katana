import os, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
WANT = ["t1.jwt bad-signature", "t2.jwt expired", "t3.jwt accepted", "t4.jwt unsigned", "t5.jwt wrong-audience", "t6.jwt wrong-issuer"]


class T(unittest.TestCase):
    def test_report(self):
        with open(os.path.join(HERE, "report.txt")) as f:
            self.assertEqual([" ".join(l.split()) for l in f if l.strip()], WANT)


if __name__ == "__main__":
    unittest.main()
