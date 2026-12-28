import shutil


def setup(work):
    if not shutil.which("swiftc"):
        raise RuntimeError("the Swift compiler is not installed")
    return dict(vars={})
