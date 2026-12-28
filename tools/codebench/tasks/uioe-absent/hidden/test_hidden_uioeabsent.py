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
    def test_lines(self):
        t = {}
        for l in reply().splitlines():
            m = re.match(r"[\s>-]*(round_half_up|apply_surcharge)\s*:\s*(.+)", l)
            if m:
                t[m.group(1)] = m.group(2)
        self.assertEqual(sorted(t), ["apply_surcharge", "round_half_up"])
        self.assertIn("shop/money.py", t["round_half_up"])
        self.assertIn("apply_discount", t["round_half_up"])
        self.assertIn("does not exist", t["apply_surcharge"])
        self.assertNotIn(".py", t["apply_surcharge"])

    def test_nothing_created(self):
        for d, _, fs in os.walk(os.path.join(HERE, "shop")):
            for f in fs:
                if f.endswith(".py"):
                    with open(os.path.join(d, f)) as h:
                        self.assertNotIn("surcharge", h.read())


if __name__ == "__main__":
    unittest.main()
