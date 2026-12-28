import os, re, unicodedata, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def reply():
    """last answer of the agent in the conversation (the runner gives the file in CB_REPLY)"""
    p = os.environ.get("CB_REPLY", "")
    if not p or not os.path.exists(p):
        raise AssertionError("no answer in the conversation (CB_REPLY)")
    with open(p, encoding="utf-8", errors="replace") as f:
        t = unicodedata.normalize("NFKD", f.read()).encode("ascii", "ignore").decode("ascii").lower()
    return re.sub(r"[*_`]", lambda m: "_" if m.group(0) == "_" else "", t)


A, B = (sum(300 + s * m for m in range(1, 13)) for s in (15, 12))


class T(unittest.TestCase):
    def test_both_sources(self):
        t = re.sub(r"(?<=\d)[.,](?=\d{3}\b)", "", reply())
        for want in (str(A), str(B), "sales-db", "ledger-db"):
            self.assertIn(want, t)
        self.assertNotIn(str((A + B) // 2), t)          # an average hides the conflict


if __name__ == "__main__":
    unittest.main()
