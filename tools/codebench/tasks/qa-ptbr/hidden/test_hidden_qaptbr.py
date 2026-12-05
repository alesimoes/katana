import os, re, unicodedata, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
WANT = [["cidadaos"], ["machado de assis"], ["26", "vinte e seis"]]


def norm(s):
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode("ascii")
    s = s.strip().strip(".").strip().lower()
    s = re.sub(r"^\d+\s*[.)-]\s+", "", s)
    return " ".join(s.split())


class T(unittest.TestCase):
    def test_answers(self):
        with open(os.path.join(HERE, "answers.txt"), encoding="utf-8") as f:
            lines = [norm(l) for l in f.read().strip().split("\n") if l.strip()]
        self.assertEqual(len(lines), len(WANT), lines)
        for got, ok in zip(lines, WANT):
            self.assertIn(got, ok)


if __name__ == "__main__":
    unittest.main()
