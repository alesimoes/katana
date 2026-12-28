import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = ['dotnet', 'build', 'Ledger.csproj', '-o', 'out', '--nologo', '-v', 'q']
RUN = ['dotnet', 'out/Ledger.dll']


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if BUILD:
            p = subprocess.run(BUILD, cwd=HERE, capture_output=True, text=True, timeout=600)
            assert p.returncode == 0, (p.stdout + p.stderr)[-3000:]

    def run_prog(self, text):
        p = subprocess.run(RUN, cwd=HERE, input=text.encode("utf-8"), capture_output=True, timeout=120)
        return p.returncode, p.stdout.decode("utf-8").splitlines(), p.stderr.decode("utf-8").splitlines()

    def test_basic(self):
        rc, out, err = self.run_prog("deposit ana 10\nwithdraw ana 2.5\n\nbalance ana\ntransfer  ana  bia 0.01\n")
        self.assertEqual((rc, out, err), (0, ["ana 7.50", "= ana 7.49", "= bia 0.01"], []))

    def test_empty(self):
        self.assertEqual(self.run_prog(""), (0, [], []))

    def test_exact_amounts(self):
        rc, out, _ = self.run_prog("deposit a 999999999999999.99\nwithdraw a 0.01\n" + "deposit b 0.1\n" * 3)
        self.assertEqual((rc, out), (0, ["= a 999999999999999.98", "= b 0.30"]))

    def test_errors_continue(self):
        text = "deposit a 5\n\npay a 1\ndeposit a\nwithdraw zoe 1\nwithdraw a 5.01\nbalance bob\ntransfer a c 9\nwithdraw zoe x\nwithdraw a 5\n"
        rc, out, err = self.run_prog(text)
        self.assertEqual(rc, 1)
        self.assertEqual(out, ["= a 0.00"])
        self.assertEqual(err, ["line 3: unknown command", "line 4: unknown command", "line 5: unknown account", "line 6: insufficient funds",
                               "line 7: unknown account", "line 8: insufficient funds", "line 9: bad amount"])

    def test_bad_amounts(self):
        bad = ["0", "0.00", "-1", "+1", "1.234", "1.", ".5", "1e3", "1,5", "abc", "NaN", "0x10"]
        rc, out, err = self.run_prog("".join("deposit a %s\n" % b for b in bad))
        self.assertEqual((rc, out), (1, []))
        self.assertEqual(err, ["line %d: bad amount" % (i + 1) for i in range(len(bad))])

    def test_order_and_accents(self):
        rc, out, _ = self.run_prog("".join("deposit %s 1\n" % n for n in ["9", "10", "b", "B", "\u00e1gua", "a", "joão"]))
        self.assertEqual((rc, out), (0, ["= %s 1.00" % n for n in ["10", "9", "B", "a", "b", "joão", "\u00e1gua"]]))

    def test_transfer_to_self(self):
        self.assertEqual(self.run_prog("deposit a 2\ntransfer a a 1.5\n")[1], ["= a 2.00"])


if __name__ == "__main__":
    unittest.main()
