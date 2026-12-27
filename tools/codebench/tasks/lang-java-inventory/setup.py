import shutil


def setup(work):
    if not shutil.which("javac"):
        raise RuntimeError("a JDK is not installed")
    return dict(vars={})
