import shutil


def setup(work):
    if not shutil.which("cargo"):
        raise RuntimeError("cargo is not installed")
    return dict(vars={})
