import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def sh(cmd, **k):
    return subprocess.run(cmd, cwd=HERE, capture_output=True, text=True, timeout=600, **k)


class T(unittest.TestCase):
    def test_source(self):
        src = open(os.path.join(HERE, "RateLimiter.swift"), encoding="utf-8").read()
        for bad in ("@unchecked", "nonisolated(unsafe)", "DispatchSemaphore", "usleep", "Thread.sleep"):
            self.assertNotIn(bad, src)

    def test_limiter(self):
        p = sh(["swiftc", "-swift-version", "6", "-parse-as-library", "-warnings-as-errors", "RateLimiter.swift", "driver.swift", "-o", "driver_test"])
        self.assertEqual(p.returncode, 0, (p.stdout + p.stderr)[-3000:])
        p = sh(["./driver_test"])
        self.assertEqual((p.returncode, p.stdout.strip()), (0, "ok"), p.stderr[-3000:])


if __name__ == "__main__":
    unittest.main()
