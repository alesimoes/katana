import asyncio
import inspect
import time
import unittest

from retry import retry


def failing(n, exc=OSError):
    calls = []

    def fn(x=1):
        """doc"""
        calls.append(x)
        if len(calls) <= n:
            raise exc("fail %d" % len(calls))
        return x * 2
    return fn, calls


class T(unittest.TestCase):
    def test_success_after_failures(self):
        fn, calls = failing(2)
        waits = []
        self.assertEqual(retry(times=4, delay=1, factor=3, sleep=waits.append)(fn)(5), 10)
        self.assertEqual((len(calls), waits), (3, [1, 3]))

    def test_last_error_and_cap(self):
        fn, calls = failing(99)
        waits = []
        with self.assertRaises(OSError) as cm:
            retry(times=5, delay=1, factor=10, max_delay=20, sleep=waits.append)(fn)()
        self.assertEqual(str(cm.exception), "fail 5")
        self.assertEqual(waits, [1, 10, 20, 20])

    def test_other_exceptions_pass(self):
        fn, calls = failing(9, KeyError)
        with self.assertRaises(KeyError):
            retry(on=(OSError, ValueError), sleep=lambda s: None)(fn)()
        self.assertEqual(len(calls), 1)

    def test_never_retried(self):
        for exc in (KeyboardInterrupt, SystemExit, asyncio.CancelledError):
            fn, calls = failing(9, exc)
            with self.assertRaises(exc):
                retry(on=BaseException, sleep=lambda s: None)(fn)()
            self.assertEqual(len(calls), 1, exc)

    def test_metadata_and_methods(self):
        class A:
            n = 0

            @retry(sleep=lambda s: None)
            def m(self, a, *, b=2):
                """doc m"""
                self.n += 1
                if self.n < 3:
                    raise ValueError
                return a + b
        self.assertEqual(A().m(1, b=5), 6)
        self.assertEqual((A.m.__name__, A.m.__doc__), ("m", "doc m"))
        self.assertEqual(list(inspect.signature(A.m).parameters), ["self", "a", "b"])

    def test_bad_arguments(self):
        for kw in ({"times": 0}, {"delay": -1}, {"factor": -1}, {"max_delay": -0.5}):
            with self.assertRaises(ValueError, msg=kw):
                retry(**kw)

    def test_state_not_shared(self):
        waits = []
        f = retry(times=2, delay=1, sleep=waits.append)(failing(99)[0])
        for _ in range(2):
            with self.assertRaises(OSError):
                f()
        self.assertEqual(waits, [1, 1])

    def test_async(self):
        for kind in ("plain", "async"):
            waits, n = [], []

            async def asleep(s):
                waits.append(s)

            @retry(times=3, delay=1, sleep=asleep if kind == "async" else waits.append)
            async def f(x):
                n.append(x)
                if len(n) < 3:
                    raise OSError
                return x
            self.assertTrue(inspect.iscoroutinefunction(f))
            self.assertEqual(asyncio.run(f(7)), 7)
            self.assertEqual(waits, [1, 2.0])

    def test_async_does_not_block(self):
        async def main():
            n = [0] * 20

            @retry(times=2, delay=0.2)
            async def f(i):
                n[i] += 1
                if n[i] < 2:
                    raise OSError
                return i
            t = time.monotonic()
            r = await asyncio.gather(*(f(i) for i in range(20)))
            return r, time.monotonic() - t
        r, dt = asyncio.run(main())
        self.assertEqual(r, list(range(20)))
        self.assertLess(dt, 2.5)

    def test_cancel(self):
        async def main():
            @retry(times=5, delay=60, on=BaseException)
            async def f():
                raise OSError
            t = asyncio.create_task(f())
            await asyncio.sleep(0.05)
            t.cancel()
            with self.assertRaises(asyncio.CancelledError):
                await t
        asyncio.run(main())


if __name__ == "__main__":
    unittest.main()
