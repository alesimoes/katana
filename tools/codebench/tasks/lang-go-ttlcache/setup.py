import shutil


def setup(work):
    if not shutil.which("go"):
        raise RuntimeError("Go is not installed")
    return dict(vars={})
