import shutil


def setup(work):
    if not shutil.which("g++"):
        raise RuntimeError("g++ is not installed")
    return dict(vars={})
