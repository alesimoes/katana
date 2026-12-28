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
    def test_callers(self):
        got = set(re.findall(r"([\w/]+\.py):(?:\d+:)?([\w.]+)", reply()))
        self.assertEqual(got, {("shop/cart.py", "cart.total"), ("shop/quotes.py", "quote_line"), ("shop/invoices.py", "invoice_total")})


if __name__ == "__main__":
    unittest.main()
