"""Invoice numbers: INV-<year>-<4 digits>, one counter per year, kept in a small JSON file."""
import json
import os


class Sequence:
    def __init__(self, path=None):
        self.path = path
        self.counters = {}
        if path and os.path.exists(path):
            with open(path, encoding="utf-8") as f:
                self.counters = json.load(f)

    def next(self, year):
        n = self.counters.get(str(year), 0) + 1
        self.counters[str(year)] = n
        if self.path:
            tmp = self.path + ".tmp"
            with open(tmp, "w", encoding="utf-8") as f:
                json.dump(self.counters, f)
            os.replace(tmp, self.path)
        return "INV-%d-%04d" % (year, n)
