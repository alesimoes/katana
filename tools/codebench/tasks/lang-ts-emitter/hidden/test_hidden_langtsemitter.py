import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def sh(cmd, **k):
    return subprocess.run(cmd, cwd=HERE, capture_output=True, text=True, timeout=600, **k)


class T(unittest.TestCase):
    def test_source(self):
        src = open(os.path.join(HERE, "emitter.ts"), encoding="utf-8").read()
        for bad in (": any", "<any", "as any", "any[]", "@ts-ignore", "@ts-expect-error", "@ts-nocheck", "as unknown as"):
            self.assertNotIn(bad, src)

    def test_types_and_behaviour(self):
        p = sh(["tsc", "--strict", "--noUncheckedIndexedAccess", "--target", "es2022", "--module", "es2022", "--moduleResolution", "bundler",
                "--types", "", "--outDir", "ts_out", "driver.ts"])
        self.assertEqual(p.returncode, 0, (p.stdout + p.stderr)[-3000:])
        open(os.path.join(HERE, "ts_out", "package.json"), "w").write('{"type": "module"}')
        p = sh(["node", "ts_out/driver.js"])
        self.assertEqual(p.returncode, 0, p.stderr[-3000:])


if __name__ == "__main__":
    unittest.main()
