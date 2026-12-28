import shutil


def setup(work):
    if not shutil.which("php"):
        raise RuntimeError("php is not installed")
    return dict(vars={})
