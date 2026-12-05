"""Reads the device exports (CSV with header event_id,device,ts,tz,dst,value)."""
import csv
import glob
import os

FIELDS = ["event_id", "device", "ts", "tz", "dst", "value"]


class BadRecord(Exception):
    def __init__(self, source, line, reason):
        super().__init__("%s:%d: %s" % (source, line, reason))
        self.source, self.line, self.reason = source, line, reason


def files(folder, pattern):
    return sorted(glob.glob(os.path.join(folder, pattern)))


def records(path):
    with open(path, newline="", encoding="utf-8") as f:
        rd = csv.DictReader(f)
        missing = [c for c in FIELDS if c not in (rd.fieldnames or [])]
        if missing:
            raise BadRecord(path, 1, "missing columns %s" % ",".join(missing))
        for i, row in enumerate(rd, start=2):
            yield path, i, {k: (row.get(k) or "").strip() for k in FIELDS}
