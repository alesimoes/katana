import platform

from bench_lib import need


def setup(work):
    need("gcc", "aarch64-linux-gnu-gcc")
    if platform.machine() != "x86_64":
        raise RuntimeError("needs an x86_64 machine")
    return {}
