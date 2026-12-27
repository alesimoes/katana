from bench_lib import need


def setup(work):
    need("cargo", "rustc")
    return {}
