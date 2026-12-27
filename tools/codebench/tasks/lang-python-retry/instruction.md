Write `retry.py` (Python 3.11 or newer, standard library only) with a decorator factory:

`retry(times=3, delay=0.1, factor=2.0, max_delay=30.0, on=Exception, sleep=None)`

- It retries the function when it raises `on` (an exception class or a tuple of them). `times` is the total number of attempts. Any other exception, and `KeyboardInterrupt`, `SystemExit` and `asyncio.CancelledError` in every case, pass at once.
- Wait before attempt 2: `delay`; each next wait is multiplied by `factor` and never passes `max_delay`. No wait after the last attempt.
- When the attempts end, the last exception itself is raised (not a wrapper).
- It works on plain functions, on methods and on `async def` functions; an async function is still a coroutine function after decorating and waits without blocking the event loop.
- `sleep` replaces the waiting function (called with the seconds; for async functions it may be a plain or an async function). The default is `time.sleep` / `asyncio.sleep`.
- Name, docstring and signature of the function are kept. Concurrent calls of the same function do not share state.
- `times < 1`, or a negative `delay`, `factor` or `max_delay`, raise `ValueError` when `retry(...)` is called.
- Type hints on the public function.
