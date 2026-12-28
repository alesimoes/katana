"""Retry a function, sync or async, with exponential backoff."""
from __future__ import annotations

import asyncio
import functools
import inspect
import time
from collections.abc import Callable, Iterator
from typing import Any, TypeVar

F = TypeVar("F", bound=Callable[..., Any])

_NEVER = (KeyboardInterrupt, SystemExit, asyncio.CancelledError)


def retry(
    times: int = 3,
    delay: float = 0.1,
    factor: float = 2.0,
    max_delay: float = 30.0,
    on: type[BaseException] | tuple[type[BaseException], ...] = Exception,
    sleep: Callable[[float], Any] | None = None,
) -> Callable[[F], F]:
    """Call the function up to ``times`` times while it raises ``on``."""
    if times < 1:
        raise ValueError("times must be at least 1")
    if delay < 0 or factor < 0 or max_delay < 0:
        raise ValueError("delay, factor and max_delay must not be negative")

    def waits() -> Iterator[float]:
        wait = delay
        for _ in range(times - 1):
            yield min(wait, max_delay)
            wait = min(wait * factor, max_delay)

    def decorate(fn: F) -> F:
        if inspect.iscoroutinefunction(fn):

            @functools.wraps(fn)
            async def run_async(*args: Any, **kwargs: Any) -> Any:
                for wait in waits():
                    try:
                        return await fn(*args, **kwargs)
                    except _NEVER:
                        raise
                    except on:
                        pass
                    result = (sleep or asyncio.sleep)(wait)
                    if inspect.isawaitable(result):
                        await result
                return await fn(*args, **kwargs)

            return run_async  # type: ignore[return-value]

        @functools.wraps(fn)
        def run(*args: Any, **kwargs: Any) -> Any:
            for wait in waits():
                try:
                    return fn(*args, **kwargs)
                except _NEVER:
                    raise
                except on:
                    pass
                (sleep or time.sleep)(wait)
            return fn(*args, **kwargs)

        return run  # type: ignore[return-value]

    return decorate
