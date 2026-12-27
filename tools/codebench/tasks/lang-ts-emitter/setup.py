import shutil


def setup(work):
    if not shutil.which("tsc"):
        raise RuntimeError("the TypeScript compiler (tsc) is not installed")
    return dict(vars={})
