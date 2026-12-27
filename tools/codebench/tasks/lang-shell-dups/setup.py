import shutil


def setup(work):
    if not shutil.which("bash"):
        raise RuntimeError("bash is not installed")
    return dict(vars={})
