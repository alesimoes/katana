import os

from bench_lib import need


def setup(work):
    need("gcc", "make", "aarch64-linux-gnu-gcc", "qemu-aarch64")
    if not os.path.isdir("/usr/aarch64-linux-gnu/lib"):
        raise RuntimeError("no arm64 C library in /usr/aarch64-linux-gnu")
    return {}
