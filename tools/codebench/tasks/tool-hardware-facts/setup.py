import glob, os, platform


def setup(work):
    if platform.system() != "Linux" or platform.machine() != "x86_64" or not glob.glob("/sys/devices/system/cpu/cpu0/cache/index0/size"):
        raise RuntimeError("needs Linux on x86_64 with cache data in /sys")
    return {}
