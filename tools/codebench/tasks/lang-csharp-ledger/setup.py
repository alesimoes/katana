import shutil


def setup(work):
    if not shutil.which("dotnet"):
        raise RuntimeError("the .NET SDK is not installed")
    return dict(vars={})
