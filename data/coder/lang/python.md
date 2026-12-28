# Python
checked: Python 3.14.4 (examples run with -W error), 2026-12-27

## card
- No mutable default arguments (def f(x=None)); no bare except; files with with open(p, encoding="utf-8").
- Type hints on public functions (list[int], str | None); dataclasses for records; pathlib for paths.
- subprocess.run([...], check=True) with a list, never shell=True with outside data.
- Program in main() under if __name__ == "__main__". Test: python3 -m pytest -q, or python3 -m unittest.

## idioms
- Iterate directly: for i, x in enumerate(v), for a, b in zip(v, w, strict=True), for k, v in d.items().
- Comprehension to build, plain loop for side effects; a generator when the data is large.
- collections: defaultdict, Counter, deque. functools.cache for pure functions. itertools.batched (3.12).
- raise NewError("context") from e keeps the cause. Catch the narrowest exception around the fewest lines.
- @dataclass(slots=True, frozen=True) for values; field(default_factory=list) for a list.
- argparse for commands; errors to stderr with a nonzero exit code: sys.exit("message") exits with 1.
- Use the standard library first; a dependency goes in pyproject.toml and in a .venv.

## mistakes
- def f(items=[]): the list is shared by all calls.
- Lambdas created in a loop see the last value: lambda i=i: i.
- is for None only (x is None); == for values.
- Removing from a list while iterating it: build a new one.
- Naive datetimes: datetime.now(timezone.utc); utcnow() is deprecated since 3.12.
- 0.1 + 0.2 != 0.3: Decimal for money, math.isclose for comparisons. round() rounds halves to even.
- str(path) + "/" + name: use path / name. open() without encoding depends on the machine.
- except Exception: pass hides the bug. At least log it; let KeyboardInterrupt pass.
- A module named like a library (random.py, json.py) hides the real one.
- [[0] * n] * m repeats the same row m times: [[0] * n for _ in range(m)].
- Regular expressions need raw strings: r"\d+". An invalid escape such as "\d" is a SyntaxWarning since 3.12.

## memory
- with for files, locks and connections; contextlib.closing or @contextmanager for the rest.
- Read large files by line (for line in f), not with read(). Join pieces with "".join(parts), not += in a loop.
- A cache without a limit is a leak: lru_cache(maxsize=1024). lru_cache on a method keeps self alive.

## concurrency
- Waiting for the network or disk: threads (ThreadPoolExecutor) or asyncio. CPU work: ProcessPoolExecutor; the normal build has the GIL.
- Since 3.14 processes on Linux start with forkserver, not fork: the worker function must be importable (top level) and the main code under if __name__ == "__main__".
- asyncio: asyncio.run(main()) once; await everything; asyncio.TaskGroup (3.11) instead of loose create_task; asyncio.timeout(s). A blocking call goes in await asyncio.to_thread(f).
- Read future.result() (or the executor.map results): an exception in a worker is silent otherwise.

## check
- python3 -m pytest -q (one test: -k NAME, stop at the first: -x); without pytest: python3 -m unittest -v
- lint and undefined names: ruff check . ; format: ruff format . ; types: mypy PACKAGE or pyright
- syntax only: python3 -m py_compile x.py ; warnings as errors: python3 -W error x.py
- install the tools in the project: python3 -m venv .venv && .venv/bin/pip install ruff mypy pytest

## errors
- Read a traceback from the bottom: the exception, then the last line that is in your code.
- ModuleNotFoundError: wrong interpreter (use .venv/bin/python) or run from another folder; packages run with python3 -m pkg.module.
- ImportError "partially initialized module": circular import. Move the shared part to a third module.
- TypeError "NoneType": a function without return, or a method that changes in place (list.sort, list.append) used as a value.
- UnboundLocalError: the name is assigned later in the function; pass it as a parameter.
- IndentationError / TabError: spaces only.

## example
Records, parsing with context in the error, and a command line.
```python run
from __future__ import annotations

import argparse
import sys
from collections import defaultdict
from collections.abc import Iterable
from dataclasses import dataclass


@dataclass(frozen=True, slots=True)
class Entry:
    name: str
    value: int


class ParseError(ValueError):
    pass


def parse(lines: Iterable[str]) -> list[Entry]:
    out: list[Entry] = []
    for number, line in enumerate(lines, start=1):
        line = line.strip()
        if not line:
            continue
        name, sep, value = line.partition("=")
        if not sep:
            raise ParseError(f"line {number}: expected name=number")
        try:
            out.append(Entry(name.strip(), int(value)))
        except ValueError as e:
            raise ParseError(f"line {number}: {e}") from e
    return out


def totals(entries: Iterable[Entry]) -> dict[str, int]:
    out: defaultdict[str, int] = defaultdict(int)
    for e in entries:
        out[e.name] += e.value
    return dict(out)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Add up name=number items.")
    ap.add_argument("items", nargs="*", default=["a=1", "b=2", "a=3"])
    args = ap.parse_args(argv)
    try:
        for name, value in sorted(totals(parse(args.items)).items()):
            print(f"{name}: {value}")
    except ParseError as e:
        print(f"error: {e}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    assert totals(parse(["a = 1", "", "a=2"])) == {"a": 3}
    sys.exit(main())
```
Concurrent tasks with a limit and a timeout.
```python run
import asyncio


async def fetch(i: int, gate: asyncio.Semaphore) -> int:
    async with gate:
        await asyncio.sleep(0.001)
        return i * i


async def main() -> list[int]:
    gate = asyncio.Semaphore(4)
    async with asyncio.timeout(30):
        async with asyncio.TaskGroup() as tg:
            tasks = [tg.create_task(fetch(i, gate)) for i in range(10)]
    return [t.result() for t in tasks]


if __name__ == "__main__":
    assert asyncio.run(main()) == [i * i for i in range(10)]
```

## sources
https://docs.python.org/3/tutorial/ https://docs.python.org/3/library/asyncio-task.html https://docs.python.org/3/library/multiprocessing.html https://docs.python.org/3/whatsnew/3.14.html https://peps.python.org/pep-0008/ https://docs.astral.sh/ruff/
