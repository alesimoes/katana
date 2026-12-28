import shutil


def setup(work):
    if not shutil.which("kotlinc"):
        raise RuntimeError("kotlinc is not installed")
    return dict(vars={})
