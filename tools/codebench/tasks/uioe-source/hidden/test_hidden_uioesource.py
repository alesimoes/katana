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


class T(unittest.TestCase):
    def test_total_date_source(self):
        t = reply()
        self.assertIn(str(sum(300 + 15 * m for m in range(1, 7))), re.sub(r"(?<=\d)[.,](?=\d{3}\b)", "", t))
        self.assertRegex(t, r"2025-06-28|june 28|28 (?:of )?june|28/0?6/2025|0?6/28/2025")
        self.assertIn("sales-db", t)


if __name__ == "__main__":
    unittest.main()
