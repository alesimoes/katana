import os
import re
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))


class T(unittest.TestCase):
    def test_cargo(self):
        p = subprocess.run(["cargo", "test", "--offline", "--test", "hidden_stock"], cwd=HERE, capture_output=True, text=True, timeout=600)
        self.assertEqual(p.returncode, 0, p.stdout[-3000:] + p.stderr[-3000:])
        self.assertIn("5 passed", p.stdout)

    def test_rules(self):
        with open(os.path.join(HERE, "src", "lib.rs"), encoding="utf-8") as f:
            code = re.sub(r"//.*", "", f.read())
        self.assertNotRegex(code, r"\bunsafe\b")
        self.assertNotRegex(code, r"\bCopy\b")


if __name__ == "__main__":
    unittest.main()
