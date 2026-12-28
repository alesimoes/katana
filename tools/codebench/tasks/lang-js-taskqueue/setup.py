import shutil


def setup(work):
    if not shutil.which("node"):
        raise RuntimeError("Node.js is not installed")
    return dict(vars={})
