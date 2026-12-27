import shutil


def setup(work):
    if not shutil.which("gcc"):
        raise RuntimeError("gcc is not installed")
    return dict(vars={})
